#include "luzlink/comms.h"
#include "luzlink/interp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace luzlink {

namespace {

// The code point at S[I] and its length; 0 length when the bytes are not valid UTF-8 (overlong, surrogate, cut).
size_t decodeUtf8(std::string_view s, size_t i, uint32_t& cp) {
    const auto at = [&](size_t k) { return static_cast<uint8_t>(s[k]); };
    const uint8_t b = at(i);
    size_t n = 0;
    uint32_t lowest = 0;
    if (b < 0x80) return cp = b, 1;
    if ((b & 0xE0) == 0xC0) n = 2, cp = b & 0x1Fu, lowest = 0x80;
    else if ((b & 0xF0) == 0xE0) n = 3, cp = b & 0x0Fu, lowest = 0x800;
    else if ((b & 0xF8) == 0xF0) n = 4, cp = b & 0x07u, lowest = 0x10000;
    else return 0;
    if (i + n > s.size()) return 0;
    for (size_t k = 1; k < n; k++) {
        if ((at(i + k) & 0xC0) != 0x80) return 0;
        cp = (cp << 6) | (at(i + k) & 0x3Fu);
    }
    if (cp < lowest || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0;
    return n;
}

bool isSpace(uint32_t cp) {
    return cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0xA0 || cp == 0x2028 || cp == 0x2029 ||
           cp == 0x3000 || (cp >= 0x2000 && cp <= 0x200A);
}

// Characters that would break the line, hide text or turn its direction.
bool isUnwanted(uint32_t cp) {
    return cp < 0x20 || (cp >= 0x7F && cp <= 0x9F) || cp == 0xAD || cp == 0x200B || cp == 0x200E || cp == 0x200F ||
           (cp >= 0x202A && cp <= 0x202E) || (cp >= 0x2060 && cp <= 0x2069) || cp == 0xFEFF ||
           (cp >= 0xFFF9 && cp <= 0xFFFF) || (cp >= 0xE0000 && cp <= 0xE007F);
}

bool newer(uint32_t seq, uint32_t than) { return static_cast<int32_t>(seq - than) > 0; }

bool inWorld(float v) { return std::isfinite(v) && std::fabs(v) <= kWorldLimit; }

}  // namespace

// ---------------------------------------------------------------------------------------------------- text

std::string cleanChat(std::string_view in, size_t maxChars) {
    std::string out;
    size_t chars = 0;
    bool space = false;
    for (size_t i = 0; i < in.size() && chars < maxChars;) {
        uint32_t cp = 0;
        const size_t n = decodeUtf8(in, i, cp);
        if (!n) {
            i++;
            continue;
        }
        const size_t from = i;
        i += n;
        if (isSpace(cp)) {
            space = !out.empty();
            continue;
        }
        if (isUnwanted(cp)) continue;
        if (space) {
            if (chars + 2 > maxChars) break;  // no room for the space and one more
            out += ' ';
            chars++;
            space = false;
        }
        out.append(in.substr(from, n));
        chars++;
    }
    return out;
}

size_t utf8Length(std::string_view s) {
    size_t n = 0;
    for (const char c : s)
        if ((static_cast<uint8_t>(c) & 0xC0) != 0x80) n++;
    return n;
}

void utf8Pop(std::string& s) {
    while (!s.empty() && (static_cast<uint8_t>(s.back()) & 0xC0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}

// ---------------------------------------------------------------------------------------------------- wire

std::vector<uint8_t> encodeEvent(const CommsEvent& e) {
    if (e.kind != CommsKind::Chat && e.kind != CommsKind::WaypointSet && e.kind != CommsKind::WaypointClear &&
        e.kind != CommsKind::Ping3D)
        return {};
    uint8_t wireFlags = 0;
    if (e.kind == CommsKind::WaypointClear) {
        wireFlags = static_cast<uint8_t>(e.flags & kCommsKeepAdopted);
    } else if (e.kind == CommsKind::Ping3D) {
        if (static_cast<uint8_t>(e.pingKind) > static_cast<uint8_t>(PingKind::Danger)) return {};
        if (!inWorld(e.pos.x) || !inWorld(e.pos.y) || !inWorld(e.pos.z)) return {};
        if (e.targetNetId != 0) wireFlags |= kPingFlagEntity;
        if (e.pingKind == PingKind::Danger || (e.flags & kPingFlagDanger) != 0) wireFlags |= kPingFlagDanger;
    }
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Comms));
    w.u8(static_cast<uint8_t>(e.kind));
    w.u8(wireFlags);
    w.u32(e.seq);
    w.u32(e.timeMs);
    if (e.kind == CommsKind::Chat) {
        const std::string text = cleanChat(e.text);
        if (text.empty()) return {};
        w.u16(static_cast<uint16_t>(text.size()));
        w.put(text.data(), text.size());
    } else if (e.kind == CommsKind::WaypointSet) {
        if (!inWorld(e.pos.x) || !inWorld(e.pos.y) || !inWorld(e.pos.z)) return {};
        for (const float v : {e.pos.x, e.pos.y, e.pos.z})
            w.i32(static_cast<int32_t>(std::lround(v / kPosStep)));
    } else if (e.kind == CommsKind::Ping3D) {
        for (const float v : {e.pos.x, e.pos.y, e.pos.z})
            w.i32(static_cast<int32_t>(std::lround(v / kPosStep)));
        w.u16(e.targetNetId);
        w.u8(static_cast<uint8_t>(e.pingKind));
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, CommsEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Comms)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    CommsEvent e;
    const uint8_t kind = r.u8();
    e.flags = r.u8();
    e.seq = r.u32();
    e.timeMs = r.u32();
    if (!r.ok()) return false;
    switch (kind) {
    case static_cast<uint8_t>(CommsKind::Chat): {
        e.kind = CommsKind::Chat;
        const uint16_t n = r.u16();
        if (!r.ok() || n == 0 || n > kChatMaxBytes || e.flags) return false;
        const uint8_t* p = r.view(n);
        if (!p) return false;
        e.text = cleanChat({reinterpret_cast<const char*>(p), n});
        if (e.text.empty()) return false;
        break;
    }
    case static_cast<uint8_t>(CommsKind::WaypointSet): {
        e.kind = CommsKind::WaypointSet;
        if (e.flags) return false;
        e.pos.x = static_cast<float>(r.i32()) * kPosStep;
        e.pos.y = static_cast<float>(r.i32()) * kPosStep;
        e.pos.z = static_cast<float>(r.i32()) * kPosStep;
        if (!inWorld(e.pos.x) || !inWorld(e.pos.y) || !inWorld(e.pos.z)) return false;
        break;
    }
    case static_cast<uint8_t>(CommsKind::WaypointClear):
        e.kind = CommsKind::WaypointClear;
        if (e.flags & ~kCommsKeepAdopted) return false;
        break;
    case static_cast<uint8_t>(CommsKind::Ping3D): {
        e.kind = CommsKind::Ping3D;
        if (e.flags & ~kPingFlagsMask) return false;
        e.pos.x = static_cast<float>(r.i32()) * kPosStep;
        e.pos.y = static_cast<float>(r.i32()) * kPosStep;
        e.pos.z = static_cast<float>(r.i32()) * kPosStep;
        e.targetNetId = r.u16();
        const uint8_t pk = r.u8();
        if (!r.ok() || !inWorld(e.pos.x) || !inWorld(e.pos.y) || !inWorld(e.pos.z)) return false;
        if (pk > static_cast<uint8_t>(PingKind::Danger)) return false;
        const bool hasEntityFlag = (e.flags & kPingFlagEntity) != 0;
        if (hasEntityFlag != (e.targetNetId != 0)) return false;
        e.pingKind = static_cast<PingKind>(pk);
        if ((e.flags & kPingFlagDanger) != 0) e.pingKind = PingKind::Danger;
        break;
    }
    default:
        return false;
    }
    if (!r.ok() || !r.atEnd()) return false;
    out = std::move(e);
    return true;
}

// ---------------------------------------------------------------------------------------------------- chat

void RateLimiter::refill(uint32_t now) {
    if (!started_ || tokens_ >= burst_ || !refillMs_) return;
    const uint32_t n = (now - last_) / refillMs_;
    if (!n) return;
    tokens_ = n >= burst_ - tokens_ ? burst_ : tokens_ + n;
    last_ += n * refillMs_;
}

bool RateLimiter::take(uint32_t now) {
    refill(now);
    if (!tokens_) return false;
    if (tokens_ >= burst_) last_ = now, started_ = true;  // the refill clock starts with the first one taken
    tokens_--;
    return true;
}

uint32_t RateLimiter::waitMs(uint32_t now) const {
    if (tokens_ || !started_) return 0;
    const uint32_t elapsed = now - last_;
    return elapsed >= refillMs_ ? 0 : refillMs_ - elapsed;
}

void CommsChannel::newPeer() {
    havePeerSeq_ = false;
    peerSeq_ = 0;
    send_.reset();
    recv_.reset();
    pingSend_.reset();
    pingRecv_.reset();
    localPing_ = {};
    peerPing_ = {};
}

void CommsChannel::reset() {
    newPeer();
    history_.clear();
    stats_ = {};
}

void CommsChannel::push(ChatLine line) {
    history_.push_back(std::move(line));
    while (history_.size() > kHistory) history_.pop_front();
}

void CommsChannel::stamp(CommsEvent& e, uint32_t now) {
    e.seq = ++seq_;
    e.timeMs = now;
    if (e.kind == CommsKind::WaypointSet || e.kind == CommsKind::WaypointClear) stats_.waypointSent++;
}

ChatResult CommsChannel::say(std::string_view text, const std::string& name, uint32_t now, CommsEvent& out) {
    std::string clean = cleanChat(text);
    if (clean.empty()) return ChatResult::Empty;
    if (!send_.take(now)) {
        stats_.chatLimitedOut++;
        return ChatResult::TooFast;
    }
    out = {};
    out.kind = CommsKind::Chat;
    out.text = clean;
    stamp(out, now);
    stats_.chatSent++;
    push({true, name, std::move(clean), now});
    return ChatResult::Ok;
}

bool CommsChannel::placePing(Vec3 pos, uint16_t targetNetId, PingKind kind, uint32_t now, CommsEvent& out) {
    if (!inWorld(pos.x) || !inWorld(pos.y) || !inWorld(pos.z)) return false;
    if (static_cast<uint8_t>(kind) > static_cast<uint8_t>(PingKind::Danger)) return false;
    if (!pingSend_.take(now)) {
        stats_.pingLimitedOut++;
        return false;
    }
    // Quick double-tap near the previous ping (or same shared entity) automatically escalates to Danger!
    PingKind effective = kind;
    if (effective != PingKind::Danger && localPing_.active) {
        const int32_t dt = timeDiff(now, localPing_.createdAtMs);
        const bool sameEntity = targetNetId != 0 && targetNetId == localPing_.targetNetId;
        const bool sameSpot = length(pos - localPing_.pos) <= kPingDoubleTapDistM;
        if (dt >= 0 && dt <= static_cast<int32_t>(kPingDoubleTapMs) && (sameEntity || sameSpot)) {
            effective = PingKind::Danger;
        }
    }
    out = {};
    out.kind = CommsKind::Ping3D;
    out.pos = pos;
    out.targetNetId = targetNetId;
    out.pingKind = effective;
    out.flags = static_cast<uint8_t>((targetNetId != 0 ? kPingFlagEntity : 0u) |
                                     (effective == PingKind::Danger ? kPingFlagDanger : 0u));
    stamp(out, now);
    stats_.pingSent++;

    localPing_.active = true;
    localPing_.mine = true;
    localPing_.seq = out.seq;
    localPing_.pos = pos;
    localPing_.targetNetId = targetNetId;
    localPing_.kind = effective;
    localPing_.createdAtMs = now;
    localPing_.ttlMs = kPingTtlMs;
    return true;
}

bool CommsChannel::accept(const CommsEvent& e, const std::string& name, uint32_t now) {
    if (havePeerSeq_ && !newer(e.seq, peerSeq_)) {
        stats_.stale++;
        return false;
    }
    havePeerSeq_ = true;
    peerSeq_ = e.seq;
    if (e.kind == CommsKind::Chat) {
        if (!recv_.take(now)) {
            stats_.chatLimitedIn++;
            return false;
        }
        stats_.chatRecv++;
        push({false, name, e.text, now});
    } else if (e.kind == CommsKind::Ping3D) {
        if (!pingRecv_.take(now)) {
            stats_.pingLimitedIn++;
            return false;
        }
        stats_.pingRecv++;
        peerPing_.active = true;
        peerPing_.mine = false;
        peerPing_.seq = e.seq;
        peerPing_.pos = e.pos;
        peerPing_.targetNetId = e.targetNetId;
        peerPing_.kind = e.pingKind;
        peerPing_.createdAtMs = now;
        peerPing_.ttlMs = kPingTtlMs;
    } else {
        stats_.waypointRecv++;
    }
    return true;
}

void CommsChannel::tickPings(uint32_t now) {
    if (localPing_.active && timeDiff(now, localPing_.createdAtMs) >= static_cast<int32_t>(localPing_.ttlMs)) {
        localPing_ = {};
    }
    if (peerPing_.active && timeDiff(now, peerPing_.createdAtMs) >= static_cast<int32_t>(peerPing_.ttlMs)) {
        peerPing_ = {};
    }
}

// ---------------------------------------------------------------------------------------------------- waypoint

void WaypointSync::configure(WaypointMode mode, bool host) {
    if (mode != mode_) pending_ = false;
    mode_ = mode;
    host_ = host;
}

void WaypointSync::reset() {
    haveKnown_ = shared_ = pending_ = changed_ = false;
    known_ = peer_ = target_ = {};
}

bool WaypointSync::same(const WaypointSample& a, const WaypointSample& b) {
    if (a.active != b.active) return false;
    return !a.active || lengthXY(a.pos - b.pos) < kSameM;
}

bool WaypointSync::onLocal(const WaypointSample& s, Vec3 playerPos, uint32_t now, CommsEvent& out) {
    out = {};
    if (mode_ == WaypointMode::Off) {
        haveKnown_ = false;
        if (!shared_) return false;
        shared_ = false;  // sharing was switched off: take the marker back
        out.kind = CommsKind::WaypointClear;
        out.flags = kCommsKeepAdopted;
        return true;
    }
    if (pending_) {  // the partner's waypoint is being adopted: it is not a change of ours
        if (same(s, target_)) {
            pending_ = false;
            haveKnown_ = true;
            known_ = s;
            return false;
        }
        if (now - pendingSince_ < kApplyMs && same(s, known_)) return false;
        pending_ = false;
    }
    const bool first = !haveKnown_;
    if (first) {
        haveKnown_ = true;
        known_ = {};
    }
    if (same(s, known_)) return false;
    const WaypointSample before = known_;
    known_ = s;
    if (s.active) {
        out.kind = CommsKind::WaypointSet;
        out.pos = s.pos;
    } else {
        out.kind = CommsKind::WaypointClear;
        if (lengthXY(playerPos - before.pos) < kArrivedM) out.flags = kCommsKeepAdopted;
    }
    shared_ = s.active;
    if (!first && !out.flags) changed_ = true, changedAt_ = now;
    return true;
}

WaypointOrder WaypointSync::onRemote(const CommsEvent& e, uint32_t now) {
    WaypointOrder o;
    if (e.kind != CommsKind::WaypointSet && e.kind != CommsKind::WaypointClear) return o;
    const bool set = e.kind == CommsKind::WaypointSet;
    peer_.active = set;
    peer_.pos = set ? e.pos : Vec3{};
    if (mode_ == WaypointMode::Off) return o;
    if (mode_ == WaypointMode::Marker) {
        o.action = set ? WaypointAction::ShowMarker : WaypointAction::HideMarker;
        o.pos = peer_.pos;
        return o;
    }
    if (host_ && changed_ && now - changedAt_ < kHostWinsMs) return o;  // both at once: ours stays
    if (!set && (e.flags & kCommsKeepAdopted)) return o;
    const WaypointSample& current = pending_ ? target_ : known_;
    if (same(current, peer_)) return o;
    target_ = peer_;
    pending_ = true;
    pendingSince_ = now;
    o.action = set ? WaypointAction::SetOwn : WaypointAction::ClearOwn;
    o.pos = peer_.pos;
    return o;
}

// ---------------------------------------------------------------------------------------------------- partner blip

void BlipPlanner::reset() {
    distant_ = entityFailed_ = placed_ = false;
    last_ = {};
    lastAt_ = 0;
}

BlipDecision BlipPlanner::plan(const BlipInput& in) {
    BlipDecision d;
    if (!in.enabled || !in.connected) {
        distant_ = placed_ = false;
        return d;
    }
    if (in.havePos) {
        const float m = lengthXY(in.peerPos - in.localPos);
        if (m > kCoordBeyondM) distant_ = true;
        else if (m < kEntityWithinM) distant_ = false;
    }
    if (!entityFailed_ && in.puppet && in.puppetShown && !in.farAway && !distant_) {
        placed_ = false;
        d.mode = BlipMode::Entity;
        d.entity = in.puppet;
        return d;
    }
    if (!in.havePos || (in.farAway && !in.farEnabled)) {
        placed_ = false;
        return d;
    }
    d.mode = BlipMode::Coord;
    d.move = !placed_ || (in.now - lastAt_ >= kMoveEveryMs && length(in.peerPos - last_) >= kMoveStepM);
    if (d.move) {
        placed_ = true;
        last_ = in.peerPos;
        lastAt_ = in.now;
    }
    d.pos = last_;
    return d;
}

// ---------------------------------------------------------------------------------------------------- HUD

float bearingTo(Vec3 from, float heading, Vec3 target) {
    const Vec3 d = target - from;
    if (!(lengthXY(d) > 0.01f) || !std::isfinite(heading)) return 0.f;
    const float s = std::sin(heading), c = std::cos(heading);
    const float ahead = -d.x * s + d.y * c;
    const float right = d.x * c + d.y * s;
    return std::atan2(right, ahead);
}

std::string distanceText(float metres, bool german) {
    if (!(metres >= 0.f) || !std::isfinite(metres) || metres > 1e7f) return "?";
    char b[32];
    if (metres < 999.5f) std::snprintf(b, sizeof(b), "%.0f m", metres);
    else if (metres < 9950.f) std::snprintf(b, sizeof(b), "%.1f km", metres / 1000.f);
    else std::snprintf(b, sizeof(b), "%.0f km", metres / 1000.f);
    std::string s = b;
    if (german)
        if (const size_t dot = s.find('.'); dot != std::string::npos) s[dot] = ',';
    return s;
}

EdgeArrow computeEdgeArrow(bool onScreen, float screenX, float screenY, float bearingRad, float marginNorm) {
    EdgeArrow out{};
    if (!std::isfinite(bearingRad) || !std::isfinite(marginNorm)) return out;
    const float margin = std::clamp(marginNorm, 0.02f, 0.25f);
    if (onScreen && std::isfinite(screenX) && std::isfinite(screenY) &&
        screenX >= 0.03f && screenX <= 0.97f && screenY >= 0.03f && screenY <= 0.97f) {
        return out;  // visible on screen: no edge arrow needed
    }
    // Screen direction vector from bearingRad: 0 = up (0, -1), +pi/2 = right (+1, 0), pi = down (0, +1).
    float dx = std::sin(bearingRad);
    float dy = -std::cos(bearingRad);
    const float len = std::sqrt(dx * dx + dy * dy);
    if (!(len > 1e-4f)) return out;
    dx /= len;
    dy /= len;

    // Intersect ray (0.5, 0.5) + t * (dx, dy) with inner box [margin, 1 - margin]^2.
    const float half = 0.5f - margin;
    float tX = std::fabs(dx) > 1e-4f ? half / std::fabs(dx) : 1e6f;
    float tY = std::fabs(dy) > 1e-4f ? half / std::fabs(dy) : 1e6f;
    const float t = std::min(tX, tY);

    out.visible = true;
    out.x = std::clamp(0.5f + dx * t, margin, 1.f - margin);
    out.y = std::clamp(0.5f + dy * t, margin, 1.f - margin);
    out.angleRad = std::atan2(dx, -dy);  // 0 = up, +pi/2 = right, pi = down, -pi/2 = left
    return out;
}

}  // namespace luzlink
