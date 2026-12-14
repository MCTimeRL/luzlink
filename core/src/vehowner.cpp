#include "luzlink/vehowner.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace luzlink {

namespace {

bool validOp(uint8_t op) {
    return op >= static_cast<uint8_t>(VehOwnerOp::CarjackStart) &&
           op <= static_cast<uint8_t>(VehOwnerOp::PersonalVehDismiss);
}

bool validReaction(uint8_t r) { return r <= static_cast<uint8_t>(CarjackReaction::CopCombat); }

bool validDenyReason(uint8_t r) { return r <= static_cast<uint8_t>(CarjackDenyReason::Busy); }

bool validAccess(uint8_t a) { return a <= static_cast<uint8_t>(PersonalVehAccess::Locked); }

std::string trimAscii(std::string s) {
    size_t b = 0;
    while (b < s.size() && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    size_t e = s.size();
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    return s.substr(b, e - b);
}

bool parseHexU64(const std::string& s, uint64_t& out) {
    if (s.empty() || s.size() > 18) return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(s.c_str(), &end, 16);
    if (!end || *end != '\0') return false;
    out = static_cast<uint64_t>(v);
    return true;
}

bool parseHexU32(const std::string& s, uint32_t& out) {
    uint64_t v = 0;
    if (!parseHexU64(s, v) || v > 0xFFFFFFFFull) return false;
    out = static_cast<uint32_t>(v);
    return true;
}

bool parseDecInt(const std::string& s, int& out) {
    if (s.empty() || s.size() > 12) return false;
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    out = static_cast<int>(v);
    return true;
}

}  // namespace

std::vector<uint8_t> encodeEvent(const VehOwnerEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::VehicleAction));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.flags & kVehOwnFlagValidMask));
    w.u16(e.vehId);
    w.u16(e.driverId);
    w.u32(e.seq);
    w.u8(e.param);
    w.u8(static_cast<uint8_t>(e.reaction));
    w.u8(0);  // reserved0
    w.u8(0);  // reserved1
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, VehOwnerEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::VehicleAction)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint8_t flags = r.u8();
    const NetId vehId = r.u16();
    const NetId driverId = r.u16();
    const uint32_t seq = r.u32();
    const uint8_t param = r.u8();
    const uint8_t reactionRaw = r.u8();
    const uint8_t res0 = r.u8();
    const uint8_t res1 = r.u8();
    if (!r.ok() || !r.atEnd()) return false;

    if (!validOp(opRaw)) return false;
    if ((flags & ~kVehOwnFlagValidMask) != 0) return false;
    if (!validReaction(reactionRaw)) return false;
    if (res0 != 0 || res1 != 0) return false;

    const auto op = static_cast<VehOwnerOp>(opRaw);
    if (op == VehOwnerOp::CarjackStart || op == VehOwnerOp::CarjackAck) {
        if (vehId == 0) return false;
    }
    if (op == VehOwnerOp::PersonalVehSync) {
        if (!validAccess(param)) return false;
    } else if (op == VehOwnerOp::CarjackAck && (flags & kVehOwnFlagDenied) != 0) {
        if (!validDenyReason(param)) return false;
    } else {
        if (param != 0) return false;
    }

    out.op = op;
    out.flags = flags;
    out.vehId = vehId;
    out.driverId = driverId;
    out.seq = seq;
    out.param = param;
    out.reaction = static_cast<CarjackReaction>(reactionRaw);
    return true;
}

const char* vehOwnerOpName(VehOwnerOp op) {
    switch (op) {
    case VehOwnerOp::CarjackStart: return "CarjackStart";
    case VehOwnerOp::CarjackAck: return "CarjackAck";
    case VehOwnerOp::PersonalVehSync: return "PersonalVehSync";
    case VehOwnerOp::PersonalVehDismiss: return "PersonalVehDismiss";
    default: return "?";
    }
}

const char* personalVehAccessName(PersonalVehAccess a, bool german) {
    switch (a) {
    case PersonalVehAccess::Everyone: return german ? "Alle" : "Everyone";
    case PersonalVehAccess::PassengerOnly: return german ? "Nur Beifahrer" : "Passengers only";
    case PersonalVehAccess::Locked: return german ? "Gesperrt" : "Locked";
    default: return "?";
    }
}

const char* carjackReactionName(CarjackReaction r, bool german) {
    switch (r) {
    case CarjackReaction::None: return german ? "Keine" : "None";
    case CarjackReaction::Flee: return german ? "Flucht" : "Flee";
    case CarjackReaction::Combat: return german ? "Gegenwehr" : "Combat";
    case CarjackReaction::CopCombat: return german ? "Polizei-Gegenwehr" : "Cop combat";
    default: return "?";
    }
}

const char* carjackDenyReasonName(CarjackDenyReason r) {
    switch (r) {
    case CarjackDenyReason::None: return "None";
    case CarjackDenyReason::NotOwned: return "NotOwned";
    case CarjackDenyReason::MissionPinned: return "MissionPinned";
    case CarjackDenyReason::PlayerDriver: return "PlayerDriver";
    case CarjackDenyReason::PersonalLocked: return "PersonalLocked";
    case CarjackDenyReason::NoNpcDriver: return "NoNpcDriver";
    case CarjackDenyReason::Busy: return "Busy";
    default: return "?";
    }
}

Description PersonalVehRecord::toDescription() const {
    Description d;
    d.kind = Thing::Vehicle;
    d.model = model;
    d.flags = kDescPersonalVehicle;
    d.baseItem = baseItem;
    d.presetHash = presetHash;
    d.dirt = dirt;
    d.windowTint = windowTint;
    d.plateType = plateType;
    d.plateText = plateText;
    d.modItems = modItems;
    sanitizeDescription(d);
    return d;
}

PersonalVehRecord PersonalVehRecord::fromDescription(const Description& d) {
    PersonalVehRecord rec;
    if (d.kind != Thing::Vehicle || d.model == 0) return rec;
    Description clean = d;
    sanitizeDescription(clean);
    rec.model = clean.model;
    rec.baseItem = clean.baseItem;
    rec.presetHash = clean.presetHash;
    rec.dirt = clean.dirt;
    rec.windowTint = clean.windowTint;
    rec.plateType = clean.plateType;
    rec.plateText = clean.plateText;
    rec.modItems = clean.modItems;
    return rec;
}

std::string serializePersonalVehRecord(const PersonalVehRecord& rec) {
    if (!rec.valid()) return {};
    Description clean = rec.toDescription();
    std::string out;
    char buf[96];
    out += "[personal_vehicle]\n";
    std::snprintf(buf, sizeof(buf), "model=%016llX\n", static_cast<unsigned long long>(clean.model));
    out += buf;
    std::snprintf(buf, sizeof(buf), "base_item=%08X\n", clean.baseItem);
    out += buf;
    std::snprintf(buf, sizeof(buf), "preset_hash=%08X\n", clean.presetHash);
    out += buf;
    std::snprintf(buf, sizeof(buf), "dirt=%u\n", unsigned(clean.dirt));
    out += buf;
    std::snprintf(buf, sizeof(buf), "window_tint=%d\n", int(clean.windowTint));
    out += buf;
    std::snprintf(buf, sizeof(buf), "plate_type=%08X\n", clean.plateType);
    out += buf;
    if (!clean.plateText.empty()) {
        out += "plate_text=" + clean.plateText + "\n";
    }
    out += "mods=";
    for (size_t i = 0; i < clean.modItems.size(); ++i) {
        if (i) out.push_back(',');
        std::snprintf(buf, sizeof(buf), "%08X", clean.modItems[i]);
        out += buf;
    }
    out.push_back('\n');
    return out;
}

bool parsePersonalVehRecord(const std::string& text, PersonalVehRecord& out) {
    if (text.empty() || text.size() > 8192) return false;
    PersonalVehRecord rec;
    std::istringstream iss(text);
    std::string line;
    bool sawModel = false;
    while (std::getline(iss, line)) {
        line = trimAscii(line);
        if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trimAscii(line.substr(0, eq));
        const std::string v = trimAscii(line.substr(eq + 1));
        if (k == "model") {
            uint64_t m = 0;
            if (!parseHexU64(v, m) || m == 0) return false;
            rec.model = m;
            sawModel = true;
        } else if (k == "base_item") {
            uint32_t b = 0;
            if (!parseHexU32(v, b)) return false;
            rec.baseItem = b;
        } else if (k == "preset_hash") {
            uint32_t ph = 0;
            if (!parseHexU32(v, ph)) return false;
            rec.presetHash = ph;
        } else if (k == "dirt") {
            int dv = 0;
            if (!parseDecInt(v, dv) || dv < 0 || dv > 255) return false;
            rec.dirt = static_cast<uint8_t>(dv);
        } else if (k == "window_tint") {
            int wt = -1;
            if (!parseDecInt(v, wt) || wt < -1 || wt > 127) return false;
            rec.windowTint = static_cast<int8_t>(wt);
        } else if (k == "plate_type") {
            uint32_t pt = 0;
            if (!parseHexU32(v, pt)) return false;
            rec.plateType = pt;
        } else if (k == "plate_text") {
            rec.plateText = v.substr(0, kMaxPlateTextLen);
        } else if (k == "mods") {
            rec.modItems.clear();
            if (!v.empty()) {
                size_t pos = 0;
                while (pos < v.size() && rec.modItems.size() < kMaxEntityVehicleMods) {
                    const size_t comma = v.find(',', pos);
                    const std::string tok =
                        trimAscii(comma == std::string::npos ? v.substr(pos) : v.substr(pos, comma - pos));
                    if (!tok.empty()) {
                        uint32_t h = 0;
                        if (!parseHexU32(tok, h)) return false;
                        if (h != 0) rec.modItems.push_back(h);
                    }
                    if (comma == std::string::npos) break;
                    pos = comma + 1;
                }
            }
        }
    }
    if (!sawModel) return false;
    out = PersonalVehRecord::fromDescription(rec.toDescription());
    return out.valid();
}

void VehOwnerSync::reset(uint32_t /*now*/) {
    stats_ = VehOwnerStats{};
    pending_ = VehOwnerDrain{};
    localPersonalVeh_ = 0;
    localAccess_ = cfg_.defaultAccess;
    peerPersonalVeh_ = 0;
    peerPersonalAccess_ = PersonalVehAccess::Everyone;
    nextSeq_ = 1;
    activeJackVeh_ = 0;
    activeJackSeq_ = 0;
    activeJackAt_ = 0;
    lastJackAt_ = 0;
    haveLastJack_ = false;
    yieldUntil_.clear();
}

void VehOwnerSync::setLocalPersonalVehicle(NetId vehId, PersonalVehAccess access, uint32_t /*now*/) {
    localPersonalVeh_ = vehId;
    localAccess_ = access;
    if (!cfg_.personalEnabled) return;
    VehOwnerEvent ev;
    ev.op = VehOwnerOp::PersonalVehSync;
    ev.vehId = vehId;
    ev.seq = nextSeq_++;
    ev.param = static_cast<uint8_t>(access);
    pending_.outgoing.push_back(ev);
    stats_.personalSyncSent++;
}

void VehOwnerSync::setLocalAccess(PersonalVehAccess access, uint32_t now) {
    localAccess_ = access;
    if (localPersonalVeh_ != 0) setLocalPersonalVehicle(localPersonalVeh_, access, now);
}

void VehOwnerSync::dismissLocalPersonalVehicle(uint32_t /*now*/) {
    if (localPersonalVeh_ == 0) return;
    const NetId prev = localPersonalVeh_;
    localPersonalVeh_ = 0;
    VehOwnerEvent ev;
    ev.op = VehOwnerOp::PersonalVehDismiss;
    ev.vehId = prev;
    ev.seq = nextSeq_++;
    pending_.outgoing.push_back(ev);
    stats_.personalSyncSent++;
}

bool VehOwnerSync::startCarjack(NetId vehId, NetId driverId, uint32_t now) {
    if (!cfg_.carjackSync || vehId == 0) return false;
    if (peerPersonalBlocksDriving(vehId)) {
        stats_.personalAccessBlocked++;
        pending_.carjackDenied = true;
        pending_.deniedVeh = vehId;
        pending_.denyReason = CarjackDenyReason::PersonalLocked;
        return false;
    }
    if (activeJackVeh_ != 0) return false;
    if (haveLastJack_ && timeDiff(now, lastJackAt_) < static_cast<int32_t>(cfg_.carjackCooldownMs)) return false;

    const uint32_t seq = nextSeq_++;
    activeJackVeh_ = vehId;
    activeJackSeq_ = seq;
    activeJackAt_ = now;
    lastJackAt_ = now;
    haveLastJack_ = true;

    VehOwnerEvent ev;
    ev.op = VehOwnerOp::CarjackStart;
    ev.vehId = vehId;
    ev.driverId = driverId;
    ev.seq = seq;
    pending_.outgoing.push_back(ev);
    stats_.carjacksStarted++;
    return true;
}

bool VehOwnerSync::isCarjackYielding(NetId vehId, uint32_t now) const {
    const auto it = yieldUntil_.find(vehId);
    if (it == yieldUntil_.end()) return false;
    return timeDiff(now, it->second) < 0;
}

void VehOwnerSync::onEvent(const VehOwnerEvent& ev, const CarjackContext& ctx, uint32_t now) {
    switch (ev.op) {
    case VehOwnerOp::CarjackStart: {
        stats_.carjacksReceived++;
        auto sendDeny = [&](CarjackDenyReason reason) {
            VehOwnerEvent ack;
            ack.op = VehOwnerOp::CarjackAck;
            ack.flags = kVehOwnFlagDenied;
            ack.vehId = ev.vehId;
            ack.driverId = ev.driverId;
            ack.seq = ev.seq;
            ack.param = static_cast<uint8_t>(reason);
            pending_.outgoing.push_back(ack);
            stats_.carjacksDenied++;
            if (reason == CarjackDenyReason::PersonalLocked) stats_.personalAccessBlocked++;
        };

        if (!cfg_.carjackSync || !ctx.known || !ctx.mine) {
            sendDeny(CarjackDenyReason::NotOwned);
            return;
        }
        if (ctx.pinned) {
            sendDeny(CarjackDenyReason::MissionPinned);
            return;
        }
        if (ctx.driverIsPlayer) {
            sendDeny(CarjackDenyReason::PlayerDriver);
            return;
        }
        if (ctx.isPersonalVehicle && ownPersonalBlocksTakeover(ev.vehId)) {
            sendDeny(CarjackDenyReason::PersonalLocked);
            return;
        }
        if (!ctx.hasNpcDriver) {
            sendDeny(CarjackDenyReason::NoNpcDriver);
            return;
        }

        // Choose authentic NPC reaction & S3.4 crime severity.
        const CarjackReaction react = (ctx.driverIsCop || ctx.vehicleIsPolice) ? CarjackReaction::CopCombat
                                      : ctx.driverArmed                        ? CarjackReaction::Combat
                                                                               : CarjackReaction::Flee;
        const uint8_t crimeStars =
            cfg_.carjackWantedHook ? (ctx.vehicleIsPolice || ctx.driverIsCop ? 2u : 1u) : 0u;

        // Open driver-seat yield window so the thief's S3.1 Life::Ask succeeds immediately.
        yieldUntil_[ev.vehId] = now + cfg_.yieldGraceMs;

        CarjackEjectOrder order;
        order.vehId = ev.vehId;
        order.driverId = ctx.driverNetId != 0 ? ctx.driverNetId : ev.driverId;
        order.reaction = react;
        order.crimeStars = crimeStars;
        pending_.ejectOrders.push_back(order);
        stats_.npcDriversEjected++;
        if (crimeStars > 0) stats_.crimeHooksFired++;

        VehOwnerEvent ack;
        ack.op = VehOwnerOp::CarjackAck;
        ack.flags = crimeStars > 0 ? kVehOwnFlagReportCrime : 0u;
        ack.vehId = ev.vehId;
        ack.driverId = order.driverId;
        ack.seq = ev.seq;
        ack.param = 0;
        ack.reaction = react;
        pending_.outgoing.push_back(ack);
        stats_.carjacksGranted++;
        return;
    }

    case VehOwnerOp::CarjackAck: {
        if (activeJackVeh_ == 0 || ev.vehId != activeJackVeh_ || ev.seq != activeJackSeq_) return;
        activeJackVeh_ = 0;
        activeJackSeq_ = 0;
        if ((ev.flags & kVehOwnFlagDenied) != 0) {
            stats_.carjacksDenied++;
            pending_.carjackDenied = true;
            pending_.deniedVeh = ev.vehId;
            pending_.denyReason = static_cast<CarjackDenyReason>(ev.param);
            if (pending_.denyReason == CarjackDenyReason::PersonalLocked) stats_.personalAccessBlocked++;
            return;
        }
        stats_.carjacksCompleted++;
        pending_.requestOwnershipVeh = ev.vehId;
        pending_.thiefReaction = ev.reaction;
        return;
    }

    case VehOwnerOp::PersonalVehSync: {
        stats_.personalSyncRecv++;
        peerPersonalVeh_ = ev.vehId;
        peerPersonalAccess_ = static_cast<PersonalVehAccess>(ev.param);
        pending_.peerPersonalChanged = true;
        pending_.peerPersonalVeh = peerPersonalVeh_;
        pending_.peerPersonalAccess = peerPersonalAccess_;
        return;
    }

    case VehOwnerOp::PersonalVehDismiss: {
        stats_.personalSyncRecv++;
        if (peerPersonalVeh_ == ev.vehId || ev.vehId == 0) {
            peerPersonalVeh_ = 0;
            peerPersonalAccess_ = PersonalVehAccess::Everyone;
            pending_.peerPersonalChanged = true;
            pending_.peerPersonalVeh = 0;
            pending_.peerPersonalAccess = PersonalVehAccess::Everyone;
        }
        return;
    }
    }
}

VehOwnerDrain VehOwnerSync::tick(uint32_t now) {
    // Expire active carjack request if owner never responded.
    if (activeJackVeh_ != 0 && timeDiff(now, activeJackAt_) >= static_cast<int32_t>(cfg_.carjackTimeoutMs)) {
        activeJackVeh_ = 0;
        activeJackSeq_ = 0;
        stats_.carjacksTimedOut++;
        pending_.carjackTimedOut = true;
    }

    // Expire owner-side driver yield grace windows.
    for (auto it = yieldUntil_.begin(); it != yieldUntil_.end();) {
        if (timeDiff(now, it->second) >= 0) it = yieldUntil_.erase(it);
        else ++it;
    }

    VehOwnerDrain out = std::move(pending_);
    pending_ = VehOwnerDrain{};
    return out;
}

}  // namespace luzlink
