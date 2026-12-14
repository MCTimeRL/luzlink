// LuzLink core (S13): pure C++20 Discord IPC framing, safe JSON parser/builder, presence derivation,
// Ask-to-Join request queue, and cold-start pending-discord-join.txt codec.
#include "luzlink/discord.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "luzlink/crypto.h"
#include "luzlink/invite.h"

namespace luzlink {

namespace {

void writeLe32(std::vector<uint8_t>& out, uint32_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

uint32_t readLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

bool validOp(uint32_t raw) { return raw <= static_cast<uint32_t>(DiscordOp::Pong); }

std::string trimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string sanitizeDisplayText(const std::string& s, size_t maxBytes) {
    std::string out;
    out.reserve(std::min(s.size(), maxBytes));
    for (unsigned char c : s) {
        if (c < 0x20 || c == 0x7F) continue;
        if (out.size() >= maxBytes) break;
        out.push_back(static_cast<char>(c));
    }
    return trimAscii(out);
}

void appendUtf8CodePoint(std::string& out, uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0x10FFFFu) {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

// Minimal, strict, non-throwing JSON scanner (depth-bounded, zero UB on hostile/truncated input).
class JsonCursor {
public:
    explicit JsonCursor(const std::string& src) : s_(src) {}

    void skipWs() {
        while (pos_ < s_.size() &&
               (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n')) {
            ++pos_;
        }
    }

    bool consume(char c) {
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    char peek() {
        skipWs();
        return pos_ < s_.size() ? s_[pos_] : '\0';
    }

    bool parseString(std::string& out) {
        skipWs();
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            const char c = s_[pos_++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') {
                out.push_back(c);
                continue;
            }
            if (pos_ >= s_.size()) return false;
            const char esc = s_[pos_++];
            switch (esc) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                if (pos_ + 4 > s_.size()) return false;
                uint32_t cp = 0;
                for (int i = 0; i < 4; ++i) {
                    const int h = hexVal(s_[pos_ + i]);
                    if (h < 0) return false;
                    cp = (cp << 4) | static_cast<uint32_t>(h);
                }
                pos_ += 4;
                if (cp >= 0xD800u && cp <= 0xDBFFu && pos_ + 6 <= s_.size() && s_[pos_] == '\\' &&
                    s_[pos_ + 1] == 'u') {
                    uint32_t lo = 0;
                    bool ok = true;
                    for (int i = 0; i < 4; ++i) {
                        const int h = hexVal(s_[pos_ + 2 + i]);
                        if (h < 0) ok = false;
                        else lo = (lo << 4) | static_cast<uint32_t>(h);
                    }
                    if (ok && lo >= 0xDC00u && lo <= 0xDFFFu) {
                        pos_ += 6;
                        cp = 0x10000u + (((cp - 0xD800u) << 10) | (lo - 0xDC00u));
                    }
                }
                appendUtf8CodePoint(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    bool parseInt(int64_t& out) {
        skipWs();
        if (pos_ >= s_.size()) return false;
        size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) return false;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        const std::string tok = s_.substr(start, pos_ - start);
        char* end = nullptr;
        out = std::strtoll(tok.c_str(), &end, 10);
        return end && *end == '\0';
    }

    bool skipValue(int depth) {
        if (depth > 16) return false;
        const char c = peek();
        if (c == '\0') return false;
        if (c == '"') {
            std::string dummy;
            return parseString(dummy);
        }
        if (c == '{') {
            ++pos_;
            if (consume('}')) return true;
            for (;;) {
                std::string k;
                if (!parseString(k) || !consume(':') || !skipValue(depth + 1)) return false;
                if (consume('}')) return true;
                if (!consume(',')) return false;
            }
        }
        if (c == '[') {
            ++pos_;
            if (consume(']')) return true;
            for (;;) {
                if (!skipValue(depth + 1)) return false;
                if (consume(']')) return true;
                if (!consume(',')) return false;
            }
        }
        if (s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            return true;
        }
        if (s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            return true;
        }
        if (s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            if (s_[pos_] == '-') ++pos_;
            if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) return false;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
            if (pos_ < s_.size() && s_[pos_] == '.') {
                ++pos_;
                if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) return false;
                while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
            }
            if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
                ++pos_;
                if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
                if (pos_ >= s_.size() || !std::isdigit(static_cast<unsigned char>(s_[pos_]))) return false;
                while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
            }
            return true;
        }
        return false;
    }

    bool parseUserObject(DiscordInbound& out, int depth) {
        if (depth > 16 || !consume('{')) return false;
        if (consume('}')) return true;
        for (;;) {
            std::string k;
            if (!parseString(k) || !consume(':')) return false;
            if (k == "id" && peek() == '"') {
                if (!parseString(out.userId)) return false;
            } else if (k == "username" && peek() == '"') {
                if (!parseString(out.username)) return false;
            } else if (k == "global_name" && peek() == '"') {
                if (!parseString(out.globalName)) return false;
            } else if (k == "avatar" && peek() == '"') {
                if (!parseString(out.avatar)) return false;
            } else {
                if (!skipValue(depth + 1)) return false;
            }
            if (consume('}')) return true;
            if (!consume(',')) return false;
        }
    }

    bool parseDataObject(DiscordInbound& out, int depth) {
        if (depth > 16) return false;
        if (peek() == 'n') return skipValue(depth + 1);
        if (!consume('{')) return false;
        if (consume('}')) return true;
        for (;;) {
            std::string k;
            if (!parseString(k) || !consume(':')) return false;
            if (k == "user" && peek() == '{') {
                if (!parseUserObject(out, depth + 1)) return false;
            } else if (k == "secret" && peek() == '"') {
                if (!parseString(out.secret)) return false;
            } else if (k == "message" && peek() == '"') {
                if (!parseString(out.errorMessage)) return false;
            } else if (k == "code" && (peek() == '-' || std::isdigit(static_cast<unsigned char>(peek())))) {
                int64_t code = 0;
                if (!parseInt(code)) return false;
                out.errorCode = static_cast<int>(code);
            } else {
                if (!skipValue(depth + 1)) return false;
            }
            if (consume('}')) return true;
            if (!consume(',')) return false;
        }
    }

    bool atEnd() {
        skipWs();
        return pos_ == s_.size();
    }

private:
    const std::string& s_;
    size_t pos_ = 0;
};

std::string starString(uint8_t stars) {
    const uint8_t clamped = std::min<uint8_t>(stars, 6u);
    std::string out;
    out.reserve(18);
    for (uint8_t i = 0; i < 6; ++i) out += (i < clamped) ? "\xE2\x98\x85" : "\xE2\x98\x86";  // ★ / ☆
    return out;
}

std::string roleName(int role) {
    if (role == 2) return "Jason";
    if (role == 1) return "Lucia";
    return {};
}

}  // namespace

bool DiscordPresence::operator==(const DiscordPresence& o) const {
    return clear == o.clear && statusDisplayType == o.statusDisplayType && details == o.details && state == o.state &&
           largeImage == o.largeImage && largeText == o.largeText && smallImage == o.smallImage &&
           smallText == o.smallText && startTimestamp == o.startTimestamp && hasParty == o.hasParty &&
           partyId == o.partyId && partySize == o.partySize && partyMax == o.partyMax &&
           partyPrivacy == o.partyPrivacy && joinSecret == o.joinSecret && buttonLabel == o.buttonLabel &&
           buttonUrl == o.buttonUrl;
}

std::vector<uint8_t> encodeDiscordIpcFrame(DiscordOp op, const std::string& json) {
    if (!validOp(static_cast<uint32_t>(op)) || json.size() > kDiscordMaxFrameBytes) return {};
    std::vector<uint8_t> out;
    out.reserve(8 + json.size());
    writeLe32(out, static_cast<uint32_t>(op));
    writeLe32(out, static_cast<uint32_t>(json.size()));
    out.insert(out.end(), json.begin(), json.end());
    return out;
}

bool peekDiscordIpcHeader(const uint8_t* header8, size_t len, DiscordOp& outOp, uint32_t& outPayloadLen) {
    if (!header8 || len < 8) return false;
    const uint32_t rawOp = readLe32(header8);
    const uint32_t payloadLen = readLe32(header8 + 4);
    if (!validOp(rawOp) || payloadLen > kDiscordMaxFrameBytes) return false;
    outOp = static_cast<DiscordOp>(rawOp);
    outPayloadLen = payloadLen;
    return true;
}

bool decodeDiscordIpcFrame(const uint8_t* data, size_t len, DiscordOp& outOp, std::string& outJson,
                           size_t& outConsumed) {
    outConsumed = 0;
    DiscordOp op = DiscordOp::Frame;
    uint32_t payloadLen = 0;
    if (!peekDiscordIpcHeader(data, len, op, payloadLen)) return false;
    if (len - 8 < payloadLen) return false;
    outOp = op;
    outJson.assign(reinterpret_cast<const char*>(data + 8), payloadLen);
    outConsumed = 8 + static_cast<size_t>(payloadLen);
    return true;
}

std::string jsonEscape(const std::string& utf8) {
    std::string out;
    out.reserve(utf8.size() + 8);
    for (unsigned char c : utf8) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\b': out += "\\b"; break;
        case '\f': out += "\\f"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char hex[8];
                std::snprintf(hex, sizeof(hex), "\\u%04x", static_cast<unsigned>(c));
                out += hex;
            } else {
                out.push_back(static_cast<char>(c));
            }
            break;
        }
    }
    return out;
}

bool isValidDiscordAppId(const std::string& appId) {
    if (appId.size() < 17 || appId.size() > 20) return false;
    for (unsigned char c : appId) {
        if (!std::isdigit(c)) return false;
    }
    return true;
}

bool isValidDiscordUserId(const std::string& userId) {
    if (userId.size() < 15 || userId.size() > 22) return false;
    for (unsigned char c : userId) {
        if (!std::isdigit(c)) return false;
    }
    return true;
}

std::string effectiveDiscordAppId(const DiscordConfig& cfg) {
    const std::string trimmed = trimAscii(cfg.appId);
    return isValidDiscordAppId(trimmed) ? trimmed : std::string(kDefaultDiscordAppId);
}

bool validateDiscordJoinSecret(const std::string& rawSecret, std::string& outCode) {
    outCode.clear();
    const std::string trimmed = trimAscii(rawSecret);
    if (trimmed.size() < 10 || trimmed.size() > 256) return false;
    // Reject any control characters, quotes, whitespace or shell metacharacters.
    for (unsigned char c : trimmed) {
        if (!(std::isalnum(c) || c == '-')) return false;
    }
    if (!looksLikeInvite(trimmed)) return false;
    Invite inv;
    if (!decodeInvite(trimmed, inv)) return false;
    if (isZero(inv.fp) || inv.addrs.empty()) return false;
    outCode = encodeInvite(inv);
    return !outCode.empty();
}

bool extractSecretFromDiscordUri(const std::string& uriOrArg, std::string& outCode) {
    outCode.clear();
    const std::string trimmed = trimAscii(uriOrArg);
    if (trimmed.empty() || trimmed.size() > 1024) return false;
    // First try direct invite validation.
    if (validateDiscordJoinSecret(trimmed, outCode)) return true;
    // Then scan for embedded LZ-... token (e.g. discord-1359482071638294528://join?secret=LZ-...).
    const std::string token = codeIn(trimmed);
    if (token.empty()) return false;
    return validateDiscordJoinSecret(token, outCode);
}

std::string deriveDiscordPartyId(const std::string& sessionSalt) {
    const std::string input = "luzlink-s13-party:" + (sessionSalt.empty() ? std::string("solo") : sessionSalt);
    const auto hash = crypto::sha256(reinterpret_cast<const uint8_t*>(input.data()), input.size());
    static const char kHex[] = "0123456789abcdef";
    std::string id = "lzp_";
    id.reserve(28);
    for (size_t i = 0; i < 12; ++i) {
        id.push_back(kHex[(hash[i] >> 4) & 0xFu]);
        id.push_back(kHex[hash[i] & 0xFu]);
    }
    return id;
}

bool parseDiscordMessage(const std::string& json, DiscordInbound& out) {
    out = DiscordInbound{};
    if (json.empty() || json.size() > kDiscordMaxFrameBytes) return false;
    JsonCursor cur(json);
    if (!cur.consume('{')) return false;
    if (!cur.consume('}')) {
        for (;;) {
            std::string k;
            if (!cur.parseString(k) || !cur.consume(':')) return false;
            if (k == "cmd" && cur.peek() == '"') {
                if (!cur.parseString(out.cmd)) return false;
            } else if (k == "evt" && cur.peek() == '"') {
                if (!cur.parseString(out.evt)) return false;
            } else if (k == "nonce" && cur.peek() == '"') {
                if (!cur.parseString(out.nonce)) return false;
            } else if (k == "data") {
                if (!cur.parseDataObject(out, 1)) return false;
            } else {
                if (!cur.skipValue(1)) return false;
            }
            if (cur.consume('}')) break;
            if (!cur.consume(',')) return false;
        }
    }
    if (!cur.atEnd()) return false;

    out.userId = sanitizeDisplayText(out.userId, 32);
    out.username = sanitizeDisplayText(out.username, 64);
    out.globalName = sanitizeDisplayText(out.globalName, 64);
    out.avatar = sanitizeDisplayText(out.avatar, 96);
    out.errorMessage = sanitizeDisplayText(out.errorMessage, 192);

    if (out.evt == "ERROR") {
        out.kind = DiscordEventKind::Error;
    } else if (out.evt == "READY") {
        out.kind = DiscordEventKind::Ready;
    } else if (out.evt == "ACTIVITY_JOIN") {
        out.kind = DiscordEventKind::ActivityJoin;
        out.secretValid = validateDiscordJoinSecret(out.secret, out.validInvite);
    } else if (out.evt == "ACTIVITY_JOIN_REQUEST") {
        out.kind = DiscordEventKind::ActivityJoinRequest;
    } else if (!out.cmd.empty()) {
        out.kind = DiscordEventKind::Ack;
    }
    return true;
}

std::string buildHandshakeJson(const std::string& appId) {
    const std::string safeId = isValidDiscordAppId(appId) ? appId : std::string(kDefaultDiscordAppId);
    return "{\"v\":1,\"client_id\":\"" + jsonEscape(safeId) + "\"}";
}

std::string buildSubscribeJson(const std::string& evt, const std::string& nonce) {
    return "{\"cmd\":\"SUBSCRIBE\",\"evt\":\"" + jsonEscape(evt) + "\",\"nonce\":\"" + jsonEscape(nonce) + "\"}";
}

std::string buildJoinReplyJson(bool accept, const std::string& userId, const std::string& nonce) {
    const char* cmd = accept ? "SEND_ACTIVITY_JOIN_INVITE" : "CLOSE_ACTIVITY_REQUEST";
    return std::string("{\"cmd\":\"") + cmd + "\",\"args\":{\"user_id\":\"" + jsonEscape(userId) +
           "\"},\"nonce\":\"" + jsonEscape(nonce) + "\"}";
}

std::string buildSetActivityJson(uint32_t pid, const DiscordPresence& p, const std::string& nonce) {
    std::string out = "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(pid) + ",\"activity\":";
    if (p.clear) {
        out += "null";
    } else {
        out += "{\"type\":0,\"status_display_type\":" + std::to_string(std::min<uint8_t>(p.statusDisplayType, 2u));
        if (!p.details.empty()) out += ",\"details\":\"" + jsonEscape(p.details) + "\"";
        if (!p.state.empty()) out += ",\"state\":\"" + jsonEscape(p.state) + "\"";
        if (p.startTimestamp > 0) {
            out += ",\"timestamps\":{\"start\":" + std::to_string(p.startTimestamp) + "}";
        }
        const bool hasLarge = !p.largeImage.empty() || !p.largeText.empty();
        const bool hasSmall = !p.smallImage.empty() || !p.smallText.empty();
        if (hasLarge || hasSmall) {
            out += ",\"assets\":{";
            bool first = true;
            auto addStr = [&](const char* key, const std::string& val) {
                if (val.empty()) return;
                if (!first) out += ",";
                first = false;
                out += "\"";
                out += key;
                out += "\":\"";
                out += jsonEscape(val);
                out += "\"";
            };
            addStr("large_image", p.largeImage);
            addStr("large_text", p.largeText);
            addStr("small_image", p.smallImage);
            addStr("small_text", p.smallText);
            out += "}";
        }
        if (p.hasParty && !p.partyId.empty() && p.partyMax >= p.partySize && p.partySize > 0) {
            out += ",\"party\":{\"id\":\"" + jsonEscape(p.partyId) + "\",\"size\":[" +
                   std::to_string(p.partySize) + "," + std::to_string(p.partyMax) + "],\"privacy\":" +
                   std::to_string(p.partyPrivacy) + "}";
        }
        // Discord enforces mutual exclusion between `secrets` and `buttons`.
        if (!p.joinSecret.empty()) {
            out += ",\"secrets\":{\"join\":\"" + jsonEscape(p.joinSecret) + "\"}";
        } else if (!p.buttonLabel.empty() && !p.buttonUrl.empty()) {
            out += ",\"buttons\":[{\"label\":\"" + jsonEscape(p.buttonLabel) + "\",\"url\":\"" +
                   jsonEscape(p.buttonUrl) + "\"}]";
        }
        out += ",\"instance\":true}";
    }
    out += "},\"nonce\":\"" + jsonEscape(nonce) + "\"}";
    return out;
}

DiscordPresence deriveDiscordPresence(const DiscordSnapshot& snap, const DiscordConfig& cfg) {
    DiscordPresence p;
    if (!cfg.enabled) {
        p.clear = true;
        return p;
    }
    const bool de = cfg.german;
    p.statusDisplayType = std::min<uint8_t>(cfg.statusDisplay, 2u);
    p.startTimestamp = snap.startUnixSec > 0 ? snap.startUnixSec : 0;
    p.largeImage = "gtavi_coop";
    p.largeText = de ? "LuzLink Koop v0.18 \xC2\xB7 Story-Modus" : "LuzLink Co-op v0.18 \xC2\xB7 Story Mode";

    if (cfg.showCharacter) {
        if (snap.myRole == 2) {
            p.smallImage = "char_jason";
            p.smallText = de ? "Spielt als Jason Duval" : "Playing as Jason Duval";
        } else if (snap.myRole == 1) {
            p.smallImage = "char_lucia";
            p.smallText = de ? "Spielt als Lucia Caminos" : "Playing as Lucia Caminos";
        }
    }

    std::string validInvite;
    const bool hasValidInvite = !snap.inviteCode.empty() && validateDiscordJoinSecret(snap.inviteCode, validInvite);

    if (!snap.inSession) {
        p.details = de ? "Grand Theft Auto VI \xC2\xB7 Story-Modus" : "Grand Theft Auto VI \xC2\xB7 Story Mode";
        p.state = de ? "Solo in Leonida (LuzLink bereit)" : "Solo in Leonida (LuzLink ready)";
        if (!cfg.allowJoin) {
            p.buttonLabel = de ? "LuzLink Story-Koop" : "LuzLink Story Co-op";
            p.buttonUrl = "https://github.com/luzhook/luzlink";
        }
        return p;
    }

    const std::string partySalt = !snap.sessionSalt.empty() ? snap.sessionSalt : (hasValidInvite ? validInvite : "host");
    p.hasParty = true;
    p.partyId = deriveDiscordPartyId(partySalt);
    p.partyMax = 2;
    p.partyPrivacy = 0;  // Strictly PRIVATE (invite or Ask-to-Join only!)

    if (!snap.connected) {
        p.partySize = 1;
        if (snap.isGuest) {
            p.details = de ? "Verbindet mit Koop-Sitzung" : "Connecting to co-op session";
            p.state = de ? "Anflug auf Vice City" : "Flying into Vice City";
        } else {
            p.details = de ? "Wartet auf Koop-Partner" : "Waiting for co-op partner";
            if (cfg.allowJoin && hasValidInvite) {
                p.state = de ? "Einladung aktiv \xC2\xB7 Bereit f\xC3\xBCr Koop" : "Invite active \xC2\xB7 Ready for co-op";
                p.joinSecret = validInvite;
            } else {
                p.state = de ? "Lobby offen in Vice City" : "Lobby open in Vice City";
            }
        }
        if (!cfg.allowJoin && p.joinSecret.empty()) {
            p.buttonLabel = de ? "LuzLink Story-Koop" : "LuzLink Story Co-op";
            p.buttonUrl = "https://github.com/luzhook/luzlink";
        }
        return p;
    }

    // Connected: 2 of 2 players (never publish joinSecret when full).
    p.partySize = 2;
    p.state = snap.partnerFar ? (de ? "Zu zweit in Leonida" : "Co-op across Leonida")
                              : (de ? "Zu zweit in Vice City" : "Co-op in Vice City");
    if (snap.peerPaused) {
        p.state += de ? " \xC2\xB7 Pausiert" : " \xC2\xB7 Paused";
    }

    if (!cfg.showActivity) {
        p.details = de ? "Koop-Sitzung in Leonida" : "Co-op session in Leonida";
    } else if (snap.localBeingRevived) {
        p.details = de ? "Wird gerade wiederbelebt" : "Being revived by partner";
    } else if (snap.localDowned) {
        p.details = de ? "Am Boden \xE2\x80\x94 wartet auf Wiederbelebung!" : "Downed \xE2\x80\x94 waiting for revive!";
    } else if (snap.revivingPeer) {
        p.details = de ? "Belebt Koop-Partner wieder" : "Reviving co-op partner";
    } else if (snap.peerDowned) {
        p.details = de ? "Partner am Boden \xE2\x80\x94 eilt zur Hilfe!" : "Partner downed \xE2\x80\x94 rushing to help!";
    } else if (snap.inCutscene) {
        p.largeImage = "gtavi_story";
        p.details = de ? "In Zwischensequenz" : "Watching story cutscene";
    } else if (snap.inMission) {
        p.largeImage = "gtavi_story";
        p.details = de ? "Story-Mission zu zweit" : "Co-op Story Mission";
    } else if (snap.inRobbery) {
        p.largeImage = "gtavi_heist";
        p.details = de ? "Raubt gemeinsam einen Laden aus" : "Co-op store robbery";
    } else if (snap.wantedStars > 0) {
        p.largeImage = "gtavi_chase";
        const std::string stars = starString(snap.wantedStars);
        p.details = (de ? "Auf der Flucht (" : "Police chase (") + stars + ")";
    } else if (snap.vehKind == DiscordVehKind::Heli) {
        p.details = de ? "Im Helikopter \xC3\xBC" "ber Vice City" : "Flying helicopter over Vice City";
    } else if (snap.vehKind == DiscordVehKind::Plane) {
        p.details = de ? "Im Flugzeug \xC3\xBC" "ber Leonida" : "Flying aircraft over Leonida";
    } else if (snap.vehKind == DiscordVehKind::Boat) {
        p.details = de ? "Im Boot vor Vice City unterwegs" : "Boating off Vice City";
    } else if (snap.sameVehicle && snap.driveBy) {
        p.details = de ? "Drive-by in Vice City" : "Drive-by in Vice City";
    } else if (snap.sameVehicle) {
        p.details = de ? "Zu zweit im selben Fahrzeug" : "Riding together in one vehicle";
    } else if (snap.inWorkshop) {
        p.details = de ? "Tunt in der Werkstatt" : "Customising in workshop";
    } else if (snap.inSafehouse) {
        p.details = de ? "Im Safehouse" : "At the safehouse";
    } else if (snap.inShop) {
        p.details = de ? "Beim Einkaufen" : "Shopping in Vice City";
    } else if (snap.inSideActivity) {
        p.details = de ? "Nebenaktivit\xC3\xA4t zu zweit" : "Co-op side activity";
    } else if (snap.inInterior) {
        p.details = de ? "Im Innenraum unterwegs" : "Exploring an interior";
    } else if (snap.partnerFar) {
        p.details = de ? "Getrennt in Leonida unterwegs" : "Roaming separately in Leonida";
    } else {
        std::string partnerLabel;
        if (cfg.showPartner) partnerLabel = sanitizeDisplayText(snap.peerName, 32);
        if (partnerLabel.empty()) partnerLabel = roleName(snap.peerRole);
        if (partnerLabel.empty()) partnerLabel = de ? "Partner" : "partner";
        p.details = (de ? "Freeroam mit " : "Freeroam with ") + partnerLabel;
    }

    if (!cfg.allowJoin) {
        p.buttonLabel = de ? "LuzLink Story-Koop" : "LuzLink Story Co-op";
        p.buttonUrl = "https://github.com/luzhook/luzlink";
    }
    return p;
}

std::string serializePendingDiscordJoin(const std::string& inviteCode, int64_t nowUnixSec) {
    std::string clean;
    if (nowUnixSec <= 0 || !validateDiscordJoinSecret(inviteCode, clean)) return {};
    return "code=" + clean + "\nts=" + std::to_string(nowUnixSec) + "\nsource=discord-uri\n";
}

bool parsePendingDiscordJoin(const std::string& content, int64_t nowUnixSec, std::string& outInviteCode) {
    outInviteCode.clear();
    if (content.empty() || content.size() > 2048 || nowUnixSec <= 0) return false;
    std::string rawCode;
    int64_t ts = 0;
    size_t pos = 0;
    while (pos < content.size()) {
        size_t end = content.find('\n', pos);
        if (end == std::string::npos) end = content.size();
        std::string line = content.substr(pos, end - pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("code=", 0) == 0) {
            rawCode = trimAscii(line.substr(5));
        } else if (line.rfind("ts=", 0) == 0) {
            const std::string num = trimAscii(line.substr(3));
            if (!num.empty()) {
                char* e = nullptr;
                const int64_t v = std::strtoll(num.c_str(), &e, 10);
                if (e && *e == '\0') ts = v;
            }
        }
        pos = end + 1;
    }
    if (ts <= 0 || rawCode.empty()) return false;
    // Reject expired (> 180 s old) or implausibly far-future (> 60 s skew).
    if (nowUnixSec - ts > kDiscordPendingJoinTtlSec || ts - nowUnixSec > 60) return false;
    return validateDiscordJoinSecret(rawCode, outInviteCode);
}

// ---- DiscordController ---------------------------------------------------------------------------------------------

void DiscordController::configure(const DiscordConfig& cfg) {
    const bool appChanged = effectiveDiscordAppId(cfg) != effectiveDiscordAppId(cfg_);
    const bool wasEnabled = cfg_.enabled;
    cfg_ = cfg;
    if (appChanged || (wasEnabled && !cfg_.enabled)) {
        hasSentActivity_ = false;
    }
}

std::string DiscordController::nextNonce(const char* prefix) {
    return std::string(prefix) + "_" + std::to_string(nonceSeq_++);
}

void DiscordController::queueFrame(DiscordOp op, std::string json) {
    if (outbox_.size() < 64) outbox_.push_back(DiscordOutFrame{op, std::move(json)});
}

void DiscordController::queueJoinReply(bool accept, const std::string& userId) {
    if (!pipeConnected_ || !ready_ || !isValidDiscordUserId(userId)) return;
    queueFrame(DiscordOp::Frame, buildJoinReplyJson(accept, userId, nextNonce(accept ? "acc" : "dec")));
}

void DiscordController::onPipeConnected(int pipeIndex, uint32_t nowMs) {
    pipeConnected_ = true;
    ready_ = false;
    pipeIndex_ = pipeIndex;
    hasSentActivity_ = false;
    lastError_.clear();
    lastIoAtMs_ = nowMs;
    if (hasEverDisconnected_) ++reconnects_;
    queueFrame(DiscordOp::Handshake, buildHandshakeJson(effectiveDiscordAppId(cfg_)));
}

void DiscordController::onPipeDisconnected(uint32_t nowMs) {
    pipeConnected_ = false;
    ready_ = false;
    pipeIndex_ = -1;
    inviteReady_ = false;
    hasSentActivity_ = false;
    disconnectedAtMs_ = nowMs;
    hasEverDisconnected_ = true;
    requests_.clear();
}

void DiscordController::onInboundFrame(DiscordOp op, const std::string& json, uint32_t nowMs) {
    lastIoAtMs_ = nowMs;
    if (op == DiscordOp::Ping) {
        queueFrame(DiscordOp::Pong, json);
        return;
    }
    if (op == DiscordOp::Close) {
        onPipeDisconnected(nowMs);
        return;
    }
    if (op != DiscordOp::Frame) return;

    DiscordInbound msg;
    if (!parseDiscordMessage(json, msg)) {
        ++errorsIn_;
        lastError_ = "Malformed Discord IPC JSON";
        return;
    }

    switch (msg.kind) {
    case DiscordEventKind::Ready:
        ready_ = true;
        discordUser_ = !msg.globalName.empty() ? msg.globalName : msg.username;
        hasSentActivity_ = false;
        // Subscribe immediately to both 1-click Direct-Join and Ask-to-Join events (S13.4).
        queueFrame(DiscordOp::Frame, buildSubscribeJson("ACTIVITY_JOIN", nextNonce("sub_join")));
        queueFrame(DiscordOp::Frame, buildSubscribeJson("ACTIVITY_JOIN_REQUEST", nextNonce("sub_req")));
        break;

    case DiscordEventKind::ActivityJoin:
        if (!msg.secretValid) {
            ++invalidSecrets_;
            lastError_ = "Rejected invalid ACTIVITY_JOIN secret";
            notices_.push_back({cfg_.german ? "Discord: Ung\xC3\xBCltiger Einladungscode abgewiesen."
                                            : "Discord: rejected invalid invite secret.",
                                2});
        } else {
            ++joinsReceived_;
            if (autoJoins_.size() < 8) autoJoins_.push_back(msg.validInvite);
            notices_.push_back({cfg_.german ? "Discord: Verbinde automatisch mit Koop-Einladung..."
                                            : "Discord: joining co-op invite automatically...",
                                1});
        }
        break;

    case DiscordEventKind::ActivityJoinRequest: {
        if (!isValidDiscordUserId(msg.userId)) {
            ++errorsIn_;
            return;
        }
        ++joinRequestsIn_;
        const std::string display = !msg.globalName.empty() ? msg.globalName : msg.username;
        if (!cfg_.allowJoin) {
            ++joinDeclined_;
            queueJoinReply(false, msg.userId);
            return;
        }
        if (cfg_.autoAcceptFriends) {
            ++joinAccepted_;
            queueJoinReply(true, msg.userId);
            notices_.push_back({(cfg_.german ? "Discord: Beitrittsanfrage von " : "Discord: auto-accepted ") +
                                    (display.empty() ? msg.userId : display) +
                                    (cfg_.german ? " automatisch angenommen." : "."),
                                1});
            return;
        }
        auto it = std::find_if(requests_.begin(), requests_.end(),
                               [&](const DiscordJoinRequest& r) { return r.userId == msg.userId; });
        if (it != requests_.end()) {
            it->receivedAtMs = nowMs;
            if (!msg.username.empty()) it->username = msg.username;
            if (!msg.globalName.empty()) it->globalName = msg.globalName;
        } else {
            if (requests_.size() >= kDiscordMaxJoinRequests) {
                const std::string dropped = requests_.front().userId;
                requests_.erase(requests_.begin());
                ++joinDeclined_;
                queueJoinReply(false, dropped);
            }
            requests_.push_back(DiscordJoinRequest{msg.userId, msg.username, msg.globalName, msg.avatar, nowMs});
        }
        notices_.push_back({(display.empty() ? msg.userId : display) +
                                (cfg_.german ? " m\xC3\xB6" "chte deinem GTA-VI-Koop beitreten (F4 -> Annehmen/Ablehnen)."
                                             : " wants to join your GTA VI co-op (F4 -> Accept/Decline)."),
                            0});
        break;
    }

    case DiscordEventKind::Error:
        ++errorsIn_;
        lastError_ = msg.errorMessage.empty() ? ("Discord error " + std::to_string(msg.errorCode)) : msg.errorMessage;
        break;

    default: break;
    }
}

void DiscordController::tick(const DiscordSnapshot& snap, uint32_t pid, uint32_t nowMs) {
    if (!pipeConnected_ || !ready_) return;

    // Expire pending Ask-to-Join requests after 60 s (wrap-safe subtraction).
    bool expiredAny = false;
    for (auto it = requests_.begin(); it != requests_.end();) {
        const uint32_t age = static_cast<uint32_t>(nowMs - it->receivedAtMs);
        if (age >= kDiscordJoinRequestTtlMs) {
            const std::string uid = it->userId;
            it = requests_.erase(it);
            ++joinDeclined_;
            queueJoinReply(false, uid);
            expiredAny = true;
        } else {
            ++it;
        }
    }
    if (expiredAny) lastIoAtMs_ = nowMs;

    const DiscordPresence desired = deriveDiscordPresence(snap, cfg_);
    inviteReady_ = !desired.clear && !desired.joinSecret.empty();
    activeSummary_ = desired.clear ? std::string() : (desired.details + (desired.state.empty() ? "" : " | " + desired.state));

    if (!cfg_.enabled) {
        if (hasSentActivity_ && !lastSent_.clear) {
            requestClear(pid);
        }
        return;
    }

    // Immediate send on first presence or on clear/state change once 5 s rate limit has elapsed.
    const bool changed = !hasSentActivity_ || desired != lastSent_;
    if (changed) {
        const uint32_t elapsed = static_cast<uint32_t>(nowMs - lastActivitySentAtMs_);
        const bool due = !hasSentActivity_ || desired.clear || elapsed >= kDiscordUpdateIntervalMs;
        if (due) {
            queueFrame(DiscordOp::Frame, buildSetActivityJson(pid, desired, nextNonce("act")));
            lastSent_ = desired;
            hasSentActivity_ = true;
            lastActivitySentAtMs_ = nowMs;
            lastIoAtMs_ = nowMs;
            ++activitiesSent_;
            return;
        }
    }

    // OV-23: lightweight 15 s DiscordOp::Ping keepalive prevents Discord Desktop from closing idle pipes every 30 s.
    if (outbox_.empty() && static_cast<uint32_t>(nowMs - lastIoAtMs_) >= kDiscordKeepaliveMs) {
        queueFrame(DiscordOp::Ping, "{\"nonce\":\"" + nextNonce("ping") + "\"}");
        lastIoAtMs_ = nowMs;
        ++pingsSent_;
    }
}

void DiscordController::requestClear(uint32_t pid) {
    if (!pipeConnected_ || !ready_) return;
    DiscordPresence clearP;
    clearP.clear = true;
    queueFrame(DiscordOp::Frame, buildSetActivityJson(pid, clearP, nextNonce("clr")));
    lastSent_ = clearP;
    hasSentActivity_ = true;
    inviteReady_ = false;
    activeSummary_.clear();
}

bool DiscordController::respondJoinRequest(const std::string& userId, bool accept) {
    if (requests_.empty()) return false;
    auto it = requests_.begin();
    if (!userId.empty()) {
        it = std::find_if(requests_.begin(), requests_.end(),
                          [&](const DiscordJoinRequest& r) { return r.userId == userId; });
        if (it == requests_.end()) return false;
    }
    const std::string uid = it->userId;
    const std::string display = it->displayName();
    requests_.erase(it);
    if (accept) ++joinAccepted_;
    else ++joinDeclined_;
    queueJoinReply(accept, uid);
    notices_.push_back({(cfg_.german ? "Discord: Anfrage von " : "Discord: request from ") +
                            (display.empty() ? uid : display) +
                            (accept ? (cfg_.german ? " angenommen." : " accepted.")
                                    : (cfg_.german ? " abgelehnt." : " declined.")),
                        accept ? 1 : 0});
    return true;
}

std::vector<DiscordOutFrame> DiscordController::takeOutbound() {
    std::vector<DiscordOutFrame> out;
    out.swap(outbox_);
    return out;
}

std::vector<std::string> DiscordController::takeAutoJoins() {
    std::vector<std::string> out;
    out.swap(autoJoins_);
    return out;
}

std::vector<DiscordController::Notice> DiscordController::takeNotices() {
    std::vector<Notice> out;
    out.swap(notices_);
    return out;
}

bool DiscordController::shouldReconnect(uint32_t nowMs) const {
    if (!cfg_.enabled || pipeConnected_) return false;
    if (!hasEverDisconnected_) return true;
    return static_cast<uint32_t>(nowMs - disconnectedAtMs_) >= kDiscordReconnectMs;
}

DiscordStats DiscordController::stats() const {
    DiscordStats s;
    s.enabled = cfg_.enabled;
    s.connected = pipeConnected_;
    s.ready = ready_;
    s.pipeIndex = pipeIndex_;
    s.inviteReady = inviteReady_;
    s.allowJoin = cfg_.allowJoin;
    s.discordUser = discordUser_;
    s.activeSummary = activeSummary_;
    s.lastError = lastError_;
    s.activitiesSent = activitiesSent_;
    s.joinRequestsIn = joinRequestsIn_;
    s.joinAccepted = joinAccepted_;
    s.joinDeclined = joinDeclined_;
    s.joinsReceived = joinsReceived_;
    s.invalidSecrets = invalidSecrets_;
    s.errorsIn = errorsIn_;
    s.reconnects = reconnects_;
    s.pingsSent = pingsSent_;
    s.pendingRequests = static_cast<uint32_t>(requests_.size());
    return s;
}

}  // namespace luzlink
