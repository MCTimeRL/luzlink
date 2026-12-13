#include "luzlink/phonetrade.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "luzlink/wire.h"

namespace luzlink {

namespace {

uint32_t elapsedMs(uint32_t now, uint32_t then) {
    return static_cast<uint32_t>(now - then);
}

uint32_t crc32Bytes(const uint8_t* data, size_t n) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            crc = (crc & 1u) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

bool validOp(uint8_t v) {
    return v >= static_cast<uint8_t>(PhoneTradeOp::Offer) && v <= static_cast<uint8_t>(PhoneTradeOp::StatusSync);
}

bool validKind(uint8_t v) {
    return v <= static_cast<uint8_t>(PhoneTradeKind::Ammo);
}

bool validReason(uint8_t v) {
    return v <= static_cast<uint8_t>(PhoneTradeReason::CancelledBySender);
}

bool validCashKind(PhoneTradeKind k) {
    return k == PhoneTradeKind::BuckMeBank || k == PhoneTradeKind::PocketCash;
}

bool validateOfferPayload(const PhoneTradeKind kind, uint32_t cashAmount, const PhoneWeaponPayload& weapon,
                          uint32_t ammoTypeHash, uint16_t ammoCount, uint32_t maxCash) {
    switch (kind) {
    case PhoneTradeKind::BuckMeBank:
    case PhoneTradeKind::PocketCash:
        return cashAmount > 0 && cashAmount <= maxCash && cashAmount <= kPhoneTradeMaxCashCap;
    case PhoneTradeKind::Weapon:
        if (weapon.weaponHash == 0) return false;
        if (weapon.attachments.size() > kPhoneTradeMaxAttachments) return false;
        if (weapon.reserveAmmo > kPhoneTradeMaxAmmoQty || weapon.clipAmmo > kPhoneTradeMaxAmmoQty) return false;
        for (uint32_t c : weapon.attachments) {
            if (c == 0) return false;
        }
        return true;
    case PhoneTradeKind::Ammo:
        return ammoTypeHash != 0 && ammoCount > 0 && ammoCount <= kPhoneTradeMaxAmmoQty;
    default:
        return false;
    }
}

void writeWeaponPayload(Writer& w, const PhoneWeaponPayload& wp) {
    w.u32(wp.weaponHash);
    w.u32(wp.ammoTypeHash);
    w.u16(wp.reserveAmmo);
    w.u16(wp.clipAmmo);
    w.u8(wp.tintIndex);
    const uint8_t n = static_cast<uint8_t>(std::min(wp.attachments.size(), kPhoneTradeMaxAttachments));
    w.u8(n);
    for (uint8_t i = 0; i < n; ++i) w.u32(wp.attachments[i]);
}

bool readWeaponPayload(Reader& r, PhoneWeaponPayload& wp) {
    wp = PhoneWeaponPayload{};
    wp.weaponHash = r.u32();
    wp.ammoTypeHash = r.u32();
    wp.reserveAmmo = r.u16();
    wp.clipAmmo = r.u16();
    wp.tintIndex = r.u8();
    const uint8_t n = r.u8();
    if (!r.ok() || n > kPhoneTradeMaxAttachments) return false;
    wp.attachments.resize(n);
    for (uint8_t i = 0; i < n; ++i) wp.attachments[i] = r.u32();
    return r.ok();
}

}  // namespace

const char* phoneTradeOpName(PhoneTradeOp op) {
    switch (op) {
    case PhoneTradeOp::Offer: return "Offer";
    case PhoneTradeOp::Accept: return "Accept";
    case PhoneTradeOp::Decline: return "Decline";
    case PhoneTradeOp::Cancel: return "Cancel";
    case PhoneTradeOp::StatusSync: return "StatusSync";
    default: return "?";
    }
}

const char* phoneTradeKindName(PhoneTradeKind k, bool german) {
    switch (k) {
    case PhoneTradeKind::BuckMeBank: return german ? "BuckMe-Überweisung" : "BuckMe Transfer";
    case PhoneTradeKind::PocketCash: return german ? "Bargeld" : "Cash";
    case PhoneTradeKind::Weapon: return german ? "Waffe" : "Weapon";
    case PhoneTradeKind::Ammo: return german ? "Munition" : "Ammo";
    default: return "?";
    }
}

const char* phoneTradeReasonText(PhoneTradeReason r, bool german) {
    switch (r) {
    case PhoneTradeReason::None: return german ? "OK" : "OK";
    case PhoneTradeReason::Disabled: return german ? "Handy-Handel deaktiviert" : "Phone trade disabled";
    case PhoneTradeReason::RateLimited: return german ? "Zu viele Anfragen, kurz warten" : "Rate limited";
    case PhoneTradeReason::DuplicateTx: return german ? "Doppelte Transaktion blockiert" : "Duplicate transaction";
    case PhoneTradeReason::InvalidPayload: return german ? "Ungültige Handelsdaten" : "Invalid trade payload";
    case PhoneTradeReason::TooFar: return german ? "Partner zu weit entfernt" : "Partner too far away";
    case PhoneTradeReason::InsufficientFunds: return german ? "Nicht genug Guthaben" : "Insufficient funds";
    case PhoneTradeReason::ItemNotOwned: return german ? "Waffe/Munition nicht im Inventar" : "Item not owned";
    case PhoneTradeReason::EscrowFull: return german ? "Zu viele offene Transfers" : "Too many pending transfers";
    case PhoneTradeReason::Timeout: return german ? "Zeitüberschreitung (zurückgebucht)" : "Timed out (rolled back)";
    case PhoneTradeReason::UserDeclined: return german ? "Vom Partner abgelehnt" : "Declined by partner";
    case PhoneTradeReason::ApplyFailed: return german ? "Übergabe beim Empfänger fehlgeschlagen" : "Receiver apply failed";
    case PhoneTradeReason::Disconnected: return german ? "Verbindung getrennt (zurückgebucht)" : "Disconnected (rolled back)";
    case PhoneTradeReason::ZeroBankPocketFallback:
        return german ? "BuckMe-Konto noch nicht aktiv — bar gutgeschrieben" : "BuckMe not initialized — credited as cash";
    case PhoneTradeReason::CancelledBySender: return german ? "Vom Sender abgebrochen" : "Cancelled by sender";
    default: return "?";
    }
}

std::string sanitizePhoneNote(const std::string& raw) {
    std::string out;
    out.reserve(std::min(raw.size(), kPhoneTradeMaxNoteBytes));
    for (unsigned char c : raw) {
        if (c < 0x20u || c == 0x7Fu) continue;  // strip ASCII control characters
        if (out.size() >= kPhoneTradeMaxNoteBytes) break;
        out.push_back(static_cast<char>(c));
    }
    // Trim incomplete trailing UTF-8 continuation sequence if truncated mid-codepoint.
    while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0u) == 0x80u) {
        out.pop_back();
    }
    if (!out.empty()) {
        const unsigned char last = static_cast<unsigned char>(out.back());
        if ((last & 0xE0u) == 0xC0u || (last & 0xF0u) == 0xE0u || (last & 0xF8u) == 0xF0u) {
            out.pop_back();
        }
    }
    return out;
}

bool phoneTradeDistanceOk(PhoneTradeKind kind, float maxHandoverDistM, float partnerDistM, bool sameVehicle) {
    if (kind == PhoneTradeKind::BuckMeBank) return true;  // BuckMe always works map-wide
    if (sameVehicle) return true;                         // same vehicle always permits handover
    if (!std::isfinite(maxHandoverDistM) || maxHandoverDistM <= 0.0f) return true;  // configured as "everywhere"
    if (!std::isfinite(partnerDistM) || partnerDistM < 0.0f) return false;
    return partnerDistM <= maxHandoverDistM;
}

std::string phoneWeaponDisplayName(uint32_t hash, bool german) {
    struct Entry {
        uint32_t hash;
        const char* en;
        const char* de;
    };
    static constexpr Entry kKnown[] = {
        {0x1B06D571u, "Pistol", "Pistole"},
        {0x5EF9FEC4u, "Combat Pistol", "Gefechtspistole"},
        {0x99AEBC3Bu, "Heavy Pistol", "Schwere Pistole"},
        {0x22D8FE39u, "AP Pistol", "AP-Pistole"},
        {0x13532244u, "Micro SMG", "Mikro-MP"},
        {0x2BE6766Bu, "SMG", "Maschinenpistole"},
        {0x1D073A89u, "Pump Shotgun", "Pump-Schrotflinte"},
        {0x7846A318u, "Sawed-Off Shotgun", "Abgesägte Schrotflinte"},
        {0xBFEFFF6Du, "Assault Rifle", "Sturmgewehr"},
        {0x83BF0278u, "Carbine Rifle", "Karabinergewehr"},
        {0x05FC3C11u, "Sniper Rifle", "Scharfschützengewehr"},
        {0x0C472FE2u, "Heavy Sniper", "Schweres Scharfschützengewehr"},
        {0x99B507EAu, "Knife", "Messer"},
    };
    for (const auto& e : kKnown) {
        if (e.hash == hash) return german ? e.de : e.en;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s 0x%08X", german ? "Waffe" : "Weapon", hash);
    return buf;
}

std::string phoneAmmoDisplayName(uint32_t ammoTypeHash, bool german) {
    struct Entry {
        uint32_t hash;
        const char* en;
        const char* de;
    };
    static constexpr Entry kKnown[] = {
        {0x743D4F54u, "Pistol Ammo", "Pistolen-Munition"},
        {0x6C7D23B8u, "SMG Ammo", "MP-Munition"},
        {0x8218416Du, "Rifle Ammo", "Gewehr-Munition"},
        {0x90083D3Bu, "Shotgun Shells", "Schrot-Munition"},
        {0x4C98087Bu, "Sniper Ammo", "Scharfschützen-Munition"},
        {0x6AE59C7Au, "MG Ammo", "MG-Munition"},
    };
    for (const auto& e : kKnown) {
        if (e.hash == ammoTypeHash) return german ? e.de : e.en;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%s 0x%08X", german ? "Munition" : "Ammo", ammoTypeHash);
    return buf;
}

// ---- Wire codec (Ev::PhoneTrade = 34) --------------------------------------------------------------------------

std::vector<uint8_t> encodeEvent(const PhoneTradeEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::PhoneTrade));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.kind));
    w.u8(static_cast<uint8_t>(e.reason));
    w.u8(e.flags & kPhoneFlagValidMask);
    w.u64(e.txId);

    if (e.op == PhoneTradeOp::Offer) {
        if (e.kind == PhoneTradeKind::BuckMeBank || e.kind == PhoneTradeKind::PocketCash) {
            w.u32(e.cashAmount);
            w.str(sanitizePhoneNote(e.note));
        } else if (e.kind == PhoneTradeKind::Weapon) {
            writeWeaponPayload(w, e.weapon);
            w.str(sanitizePhoneNote(e.note));
        } else if (e.kind == PhoneTradeKind::Ammo) {
            w.u32(e.ammoTypeHash);
            w.u16(e.ammoCount);
            w.str(sanitizePhoneNote(e.note));
        }
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, PhoneTradeEvent& out) {
    out = PhoneTradeEvent{};
    if (message.size() < 14u || message.size() > kPhoneTradeWireMaxBytes) return false;
    Reader r(message.data(), message.size());
    if (r.u8() != static_cast<uint8_t>(Msg::Event)) return false;
    if (r.u8() != static_cast<uint8_t>(Ev::PhoneTrade)) return false;

    const uint8_t opRaw = r.u8();
    const uint8_t kindRaw = r.u8();
    const uint8_t reasonRaw = r.u8();
    const uint8_t flagsRaw = r.u8();
    const uint64_t txId = r.u64();
    if (!r.ok() || !validOp(opRaw) || !validKind(kindRaw) || !validReason(reasonRaw)) return false;
    if ((flagsRaw & ~kPhoneFlagValidMask) != 0) return false;

    out.op = static_cast<PhoneTradeOp>(opRaw);
    out.kind = static_cast<PhoneTradeKind>(kindRaw);
    out.reason = static_cast<PhoneTradeReason>(reasonRaw);
    out.flags = flagsRaw;
    out.txId = txId;

    if (out.op != PhoneTradeOp::StatusSync && out.txId == 0) return false;

    auto noteValidOnWire = [](const std::string& s) {
        if (s.size() > kPhoneTradeMaxNoteBytes) return false;
        for (unsigned char c : s) {
            if (c < 0x20u || c == 0x7Fu) return false;
        }
        return true;
    };

    if (out.op == PhoneTradeOp::Offer) {
        if (out.kind == PhoneTradeKind::BuckMeBank || out.kind == PhoneTradeKind::PocketCash) {
            out.cashAmount = r.u32();
            out.note = r.str();
            if (!r.ok() || !r.atEnd()) return false;
            if (!noteValidOnWire(out.note)) return false;
            if (!validateOfferPayload(out.kind, out.cashAmount, out.weapon, 0, 0, kPhoneTradeMaxCashCap)) return false;
            return true;
        }
        if (out.kind == PhoneTradeKind::Weapon) {
            if (!readWeaponPayload(r, out.weapon)) return false;
            out.note = r.str();
            if (!r.ok() || !r.atEnd()) return false;
            if (!noteValidOnWire(out.note)) return false;
            if (!validateOfferPayload(out.kind, 0, out.weapon, 0, 0, kPhoneTradeMaxCashCap)) return false;
            return true;
        }
        if (out.kind == PhoneTradeKind::Ammo) {
            out.ammoTypeHash = r.u32();
            out.ammoCount = r.u16();
            out.note = r.str();
            if (!r.ok() || !r.atEnd()) return false;
            if (!noteValidOnWire(out.note)) return false;
            if (!validateOfferPayload(out.kind, 0, out.weapon, out.ammoTypeHash, out.ammoCount, kPhoneTradeMaxCashCap))
                return false;
            return true;
        }
        return false;  // Offer with Kind::None is invalid
    }

    return r.ok() && r.atEnd();
}

// ---- Persistent Escrow Ledger Codec ("LZPT" v1 + CRC32) --------------------------------------------------------

namespace {
constexpr uint8_t kLedgerMagic[4] = {'L', 'Z', 'P', 'T'};
constexpr uint8_t kLedgerVersion = 1u;
}  // namespace

std::vector<uint8_t> encodeEscrowLedger(const std::vector<EscrowEntry>& entries) {
    Writer body;
    body.put(kLedgerMagic, 4);
    body.u8(kLedgerVersion);
    uint8_t count = 0;
    for (const auto& e : entries) {
        if (e.state == EscrowState::InFlight && count < kPhoneTradeMaxPending) ++count;
    }
    body.u8(count);
    uint8_t written = 0;
    for (const auto& e : entries) {
        if (e.state != EscrowState::InFlight || written >= count) continue;
        ++written;
        body.u64(e.txId);
        body.u8(static_cast<uint8_t>(e.kind));
        body.u32(e.cashAmount);
        body.u32(e.ammoTypeHash);
        body.u16(e.ammoCount);
        writeWeaponPayload(body, e.weapon);
        body.str(sanitizePhoneNote(e.note));
    }
    const uint32_t crc = crc32Bytes(body.bytes().data(), body.bytes().size());
    body.u32(crc);
    return body.bytes();
}

bool decodeEscrowLedger(const std::vector<uint8_t>& bytes, std::vector<EscrowEntry>& out) {
    out.clear();
    if (bytes.size() < 10u || bytes.size() > 8192u) return false;
    const size_t bodyLen = bytes.size() - 4u;
    uint32_t storedCrc = 0;
    Reader crcReader(bytes.data() + bodyLen, 4u);
    storedCrc = crcReader.u32();
    if (!crcReader.ok() || storedCrc != crc32Bytes(bytes.data(), bodyLen)) return false;

    Reader r(bytes.data(), bodyLen);
    uint8_t magic[4] = {};
    if (!r.get(magic, 4) || magic[0] != kLedgerMagic[0] || magic[1] != kLedgerMagic[1] ||
        magic[2] != kLedgerMagic[2] || magic[3] != kLedgerMagic[3]) {
        return false;
    }
    if (r.u8() != kLedgerVersion) return false;
    const uint8_t count = r.u8();
    if (!r.ok() || count > kPhoneTradeMaxPending) return false;

    std::vector<EscrowEntry> parsed;
    parsed.reserve(count);
    for (uint8_t i = 0; i < count; ++i) {
        EscrowEntry e{};
        e.txId = r.u64();
        const uint8_t kRaw = r.u8();
        e.cashAmount = r.u32();
        e.ammoTypeHash = r.u32();
        e.ammoCount = r.u16();
        if (!readWeaponPayload(r, e.weapon)) return false;
        e.note = r.str();
        if (!r.ok() || e.txId == 0 || !validKind(kRaw) || e.note.size() > kPhoneTradeMaxNoteBytes) return false;
        e.kind = static_cast<PhoneTradeKind>(kRaw);
        e.state = EscrowState::InFlight;
        e.note = sanitizePhoneNote(e.note);
        if (!validateOfferPayload(e.kind, e.cashAmount, e.weapon, e.ammoTypeHash, e.ammoCount, kPhoneTradeMaxCashCap)) {
            return false;
        }
        parsed.push_back(std::move(e));
    }
    if (!r.ok() || !r.atEnd()) return false;
    out = std::move(parsed);
    return true;
}

// ---- PhoneTradeEngine ------------------------------------------------------------------------------------------

void PhoneTradeEngine::reset(uint64_t sessionSalt) {
    stats_ = PhoneTradeStats{};
    salt_ = sessionSalt ? sessionSalt : 0x5150C0DE12345678ull;
    nextSeq_ = 1;
    lastSendMs_ = 0;
    haveSend_ = false;
    sendWindow_.clear();
    outgoing_.clear();
    incoming_.clear();
    seen_.clear();
    history_.clear();
    unreadBadges_ = 0;
    peerPhoneOpen_ = false;
    peerBuckMeOpen_ = false;
    ledgerDirty_ = false;
}

void PhoneTradeEngine::configure(const PhoneTradeConfig& cfg) {
    cfg_ = cfg;
    if (!std::isfinite(cfg_.maxHandoverDistM) || cfg_.maxHandoverDistM < 0.0f) cfg_.maxHandoverDistM = 0.0f;
    cfg_.escrowTimeoutSec = std::clamp(cfg_.escrowTimeoutSec, kPhoneTradeMinTimeoutSec, kPhoneTradeMaxTimeoutSec);
    cfg_.maxCashTx = std::clamp(cfg_.maxCashTx, 1u, kPhoneTradeMaxCashCap);
}

std::vector<PhoneTradeAction> PhoneTradeEngine::recoverFromLedger(const std::vector<uint8_t>& ledgerBytes,
                                                                  uint32_t nowMs) {
    std::vector<PhoneTradeAction> actions;
    std::vector<EscrowEntry> recovered;
    if (!decodeEscrowLedger(ledgerBytes, recovered)) return actions;
    for (const auto& e : recovered) {
        actions.push_back(makeRollback(e, PhoneTradeReason::Disconnected));
        ++stats_.ledgerRecoveries;
        ++stats_.rollbacks;
        PhoneTradeHistoryItem h{};
        h.txId = e.txId;
        h.kind = e.kind;
        h.reason = PhoneTradeReason::Disconnected;
        h.outgoing = true;
        h.ok = false;
        h.atMs = nowMs;
        h.cashAmount = e.cashAmount;
        h.itemHash = e.kind == PhoneTradeKind::Weapon ? e.weapon.weaponHash : e.ammoTypeHash;
        h.qty = e.kind == PhoneTradeKind::Ammo ? e.ammoCount : e.weapon.reserveAmmo;
        h.note = e.note;
        pushHistory(h);
    }
    if (!actions.empty()) ledgerDirty_ = true;
    return actions;
}

std::vector<uint8_t> PhoneTradeEngine::serializeActiveLedger() const {
    return encodeEscrowLedger(outgoing_);
}

bool PhoneTradeEngine::rateAllow(uint32_t nowMs) {
    if (haveSend_ && elapsedMs(nowMs, lastSendMs_) < kPhoneTradeRateMinGapMs) return false;
    while (!sendWindow_.empty() && elapsedMs(nowMs, sendWindow_.front()) >= kPhoneTradeRateWindowMs) {
        sendWindow_.pop_front();
    }
    if (sendWindow_.size() >= kPhoneTradeMaxPerWindow) return false;
    haveSend_ = true;
    lastSendMs_ = nowMs;
    sendWindow_.push_back(nowMs);
    return true;
}

bool PhoneTradeEngine::isSeenTx(uint64_t txId) const {
    for (const auto& s : seen_) {
        if (s.txId == txId) return true;
    }
    return false;
}

bool PhoneTradeEngine::findSeenTx(uint64_t txId, bool& accepted, bool& pocketFallback) const {
    for (const auto& s : seen_) {
        if (s.txId == txId) {
            accepted = s.accepted;
            pocketFallback = s.pocketFallback;
            return true;
        }
    }
    return false;
}

void PhoneTradeEngine::markSeenTx(uint64_t txId, bool accepted, bool pocketFallback) {
    if (txId == 0) return;
    for (auto& s : seen_) {
        if (s.txId == txId) {
            s.accepted = accepted;
            s.pocketFallback = pocketFallback;
            return;
        }
    }
    seen_.push_back({txId, accepted, pocketFallback});
    while (seen_.size() > kPhoneTradeSeenRing) seen_.pop_front();
}

void PhoneTradeEngine::pushHistory(const PhoneTradeHistoryItem& item) {
    history_.push_front(item);
    while (history_.size() > kPhoneTradeMaxHistory) history_.pop_back();
}

PhoneTradeAction PhoneTradeEngine::makeRollback(const EscrowEntry& e, PhoneTradeReason reason) const {
    PhoneTradeAction a{};
    a.txId = e.txId;
    a.kind = e.kind;
    a.reason = reason;
    a.cashAmount = e.cashAmount;
    a.weapon = e.weapon;
    a.ammoTypeHash = e.ammoTypeHash;
    a.ammoCount = e.ammoCount;
    a.note = e.note;
    if (validCashKind(e.kind)) a.type = PhoneTradeAction::Type::RollbackOutgoingCash;
    else if (e.kind == PhoneTradeKind::Weapon) a.type = PhoneTradeAction::Type::RollbackOutgoingWeapon;
    else if (e.kind == PhoneTradeKind::Ammo) a.type = PhoneTradeAction::Type::RollbackOutgoingAmmo;
    return a;
}

uint64_t PhoneTradeEngine::beginOutgoing(uint32_t nowMs, const PhoneTradeRequest& req, float partnerDistM,
                                         bool sameVehicle, PhoneTradeReason* outReason) {
    auto fail = [&](PhoneTradeReason r) -> uint64_t {
        if (outReason) *outReason = r;
        return 0;
    };
    if (!cfg_.enabled) return fail(PhoneTradeReason::Disabled);
    if (!validateOfferPayload(req.kind, req.cashAmount, req.weapon, req.ammoTypeHash, req.ammoCount, cfg_.maxCashTx)) {
        return fail(PhoneTradeReason::InvalidPayload);
    }
    if (!phoneTradeDistanceOk(req.kind, cfg_.maxHandoverDistM, partnerDistM, sameVehicle)) {
        return fail(PhoneTradeReason::TooFar);
    }
    if (outgoing_.size() >= kPhoneTradeMaxPending) return fail(PhoneTradeReason::EscrowFull);
    if (!rateAllow(nowMs)) return fail(PhoneTradeReason::RateLimited);

    uint64_t txId = (salt_ << 24) ^ static_cast<uint64_t>(nextSeq_++) ^ (static_cast<uint64_t>(nowMs) << 32);
    if (txId == 0) txId = 1;

    EscrowEntry entry{};
    entry.txId = txId;
    entry.kind = req.kind;
    entry.state = EscrowState::PendingDebit;
    entry.createdAtMs = nowMs;
    entry.cashAmount = req.cashAmount;
    entry.weapon = req.weapon;
    entry.ammoTypeHash = req.ammoTypeHash;
    entry.ammoCount = req.ammoCount;
    entry.note = sanitizePhoneNote(req.note);
    outgoing_.push_back(std::move(entry));

    if (outReason) *outReason = PhoneTradeReason::None;
    return txId;
}

bool PhoneTradeEngine::markOutgoingDebited(uint64_t txId, uint32_t nowMs, bool sameVehicle, PhoneTradeEvent& outOffer) {
    for (auto& e : outgoing_) {
        if (e.txId == txId && e.state == EscrowState::PendingDebit) {
            e.state = EscrowState::InFlight;
            e.createdAtMs = nowMs;
            outOffer = PhoneTradeEvent{};
            outOffer.op = PhoneTradeOp::Offer;
            outOffer.kind = e.kind;
            outOffer.reason = PhoneTradeReason::None;
            outOffer.flags = (validCashKind(e.kind) ? kPhoneFlagInstant : 0u) |
                             (sameVehicle ? kPhoneFlagSameVehicle : 0u);
            outOffer.txId = e.txId;
            outOffer.cashAmount = e.cashAmount;
            outOffer.weapon = e.weapon;
            outOffer.ammoTypeHash = e.ammoTypeHash;
            outOffer.ammoCount = e.ammoCount;
            outOffer.note = e.note;
            ++stats_.offersSent;
            ++stats_.eventsOut;
            ledgerDirty_ = true;
            return true;
        }
    }
    return false;
}

void PhoneTradeEngine::abortOutgoingDebit(uint64_t txId) {
    outgoing_.erase(
        std::remove_if(outgoing_.begin(), outgoing_.end(),
                       [txId](const EscrowEntry& e) { return e.txId == txId && e.state == EscrowState::PendingDebit; }),
        outgoing_.end());
}

bool PhoneTradeEngine::cancelOutgoing(uint64_t txId, uint32_t nowMs, PhoneTradeEvent& outCancel,
                                      PhoneTradeAction& outRollback) {
    for (auto it = outgoing_.begin(); it != outgoing_.end(); ++it) {
        if (it->txId == txId && it->state == EscrowState::InFlight) {
            const EscrowEntry e = *it;
            outgoing_.erase(it);
            outCancel = PhoneTradeEvent{};
            outCancel.op = PhoneTradeOp::Cancel;
            outCancel.kind = e.kind;
            outCancel.reason = PhoneTradeReason::CancelledBySender;
            outCancel.txId = e.txId;
            outRollback = makeRollback(e, PhoneTradeReason::CancelledBySender);
            ++stats_.eventsOut;
            ++stats_.rollbacks;
            ledgerDirty_ = true;
            PhoneTradeHistoryItem h{};
            h.txId = e.txId;
            h.kind = e.kind;
            h.reason = PhoneTradeReason::CancelledBySender;
            h.outgoing = true;
            h.ok = false;
            h.atMs = nowMs;
            h.cashAmount = e.cashAmount;
            h.itemHash = e.kind == PhoneTradeKind::Weapon ? e.weapon.weaponHash : e.ammoTypeHash;
            h.qty = e.kind == PhoneTradeKind::Ammo ? e.ammoCount : e.weapon.reserveAmmo;
            h.note = e.note;
            pushHistory(h);
            return true;
        }
    }
    return false;
}

void PhoneTradeEngine::onRemoteEvent(uint32_t nowMs, const PhoneTradeEvent& ev, float partnerDistM, bool sameVehicle,
                                     std::vector<PhoneTradeEvent>& outReplies,
                                     std::vector<PhoneTradeAction>& outActions) {
    ++stats_.eventsIn;

    if (ev.op == PhoneTradeOp::StatusSync) {
        peerPhoneOpen_ = (ev.flags & kPhoneFlagPhoneOpen) != 0;
        peerBuckMeOpen_ = (ev.flags & kPhoneFlagBuckMeOpen) != 0;
        return;
    }

    if (ev.op == PhoneTradeOp::Offer) {
        ++stats_.offersRecv;
        auto sendDecline = [&](PhoneTradeReason reason) {
            PhoneTradeEvent rep{};
            rep.op = PhoneTradeOp::Decline;
            rep.kind = ev.kind;
            rep.reason = reason;
            rep.txId = ev.txId;
            outReplies.push_back(rep);
            ++stats_.declinesOut;
            ++stats_.eventsOut;
        };

        if (!cfg_.enabled) {
            sendDecline(PhoneTradeReason::Disabled);
            return;
        }
        // Idempotent anti-dupe: if already processed, replay the cached result without double-crediting!
        bool prevAccepted = false;
        bool prevFallback = false;
        if (findSeenTx(ev.txId, prevAccepted, prevFallback)) {
            ++stats_.duplicatesBlocked;
            PhoneTradeEvent rep{};
            rep.op = prevAccepted ? PhoneTradeOp::Accept : PhoneTradeOp::Decline;
            rep.kind = ev.kind;
            rep.reason = prevAccepted ? (prevFallback ? PhoneTradeReason::ZeroBankPocketFallback : PhoneTradeReason::None)
                                      : PhoneTradeReason::DuplicateTx;
            rep.flags = prevFallback ? kPhoneFlagPocketFallback : 0u;
            rep.txId = ev.txId;
            outReplies.push_back(rep);
            ++stats_.eventsOut;
            return;
        }
        // Already queued in incoming_? Ignore duplicate wire offer.
        for (const auto& cur : incoming_) {
            if (cur.txId == ev.txId) {
                ++stats_.duplicatesBlocked;
                return;
            }
        }
        if (!validateOfferPayload(ev.kind, ev.cashAmount, ev.weapon, ev.ammoTypeHash, ev.ammoCount, cfg_.maxCashTx)) {
            sendDecline(PhoneTradeReason::InvalidPayload);
            return;
        }
        const bool effSameVeh = sameVehicle || ((ev.flags & kPhoneFlagSameVehicle) != 0);
        if (!phoneTradeDistanceOk(ev.kind, cfg_.maxHandoverDistM, partnerDistM, effSameVeh)) {
            sendDecline(PhoneTradeReason::TooFar);
            return;
        }
        if (incoming_.size() >= kPhoneTradeMaxPending) {
            sendDecline(PhoneTradeReason::EscrowFull);
            return;
        }

        IncomingOffer offer{};
        offer.txId = ev.txId;
        offer.kind = ev.kind;
        offer.flags = ev.flags;
        offer.receivedAtMs = nowMs;
        offer.cashAmount = ev.cashAmount;
        offer.weapon = ev.weapon;
        offer.ammoTypeHash = ev.ammoTypeHash;
        offer.ammoCount = ev.ammoCount;
        offer.note = ev.note;

        // Instant credit for BuckMeBank & PocketCash (as decided in /grill-me Q3!).
        if (validCashKind(ev.kind)) {
            offer.applying = true;
            incoming_.push_back(offer);
            PhoneTradeAction act{};
            act.type = PhoneTradeAction::Type::ApplyIncomingCash;
            act.txId = ev.txId;
            act.kind = ev.kind;
            act.cashAmount = ev.cashAmount;
            act.note = ev.note;
            outActions.push_back(std::move(act));
            ++unreadBadges_;
            return;
        }

        // Weapon & Ammo require receiver Accept/Decline inside the smartphone app!
        incoming_.push_back(std::move(offer));
        ++unreadBadges_;
        return;
    }

    if (ev.op == PhoneTradeOp::Accept) {
        for (auto it = outgoing_.begin(); it != outgoing_.end(); ++it) {
            if (it->txId == ev.txId && it->state == EscrowState::InFlight) {
                const EscrowEntry e = *it;
                outgoing_.erase(it);
                ++stats_.commitsOut;
                const bool pfb = (ev.flags & kPhoneFlagPocketFallback) != 0;
                if (pfb) ++stats_.pocketFallbacks;
                ledgerDirty_ = true;
                PhoneTradeHistoryItem h{};
                h.txId = e.txId;
                h.kind = e.kind;
                h.reason = pfb ? PhoneTradeReason::ZeroBankPocketFallback : PhoneTradeReason::None;
                h.outgoing = true;
                h.ok = true;
                h.pocketFallback = pfb;
                h.atMs = nowMs;
                h.cashAmount = e.cashAmount;
                h.itemHash = e.kind == PhoneTradeKind::Weapon ? e.weapon.weaponHash : e.ammoTypeHash;
                h.qty = e.kind == PhoneTradeKind::Ammo ? e.ammoCount : e.weapon.reserveAmmo;
                h.note = e.note;
                pushHistory(h);
                return;
            }
        }
        return;
    }

    if (ev.op == PhoneTradeOp::Decline) {
        ++stats_.declinesIn;
        for (auto it = outgoing_.begin(); it != outgoing_.end(); ++it) {
            if (it->txId == ev.txId && it->state == EscrowState::InFlight) {
                const EscrowEntry e = *it;
                outgoing_.erase(it);
                const PhoneTradeReason reason =
                    ev.reason != PhoneTradeReason::None ? ev.reason : PhoneTradeReason::UserDeclined;
                outActions.push_back(makeRollback(e, reason));
                ++stats_.rollbacks;
                ledgerDirty_ = true;
                PhoneTradeHistoryItem h{};
                h.txId = e.txId;
                h.kind = e.kind;
                h.reason = reason;
                h.outgoing = true;
                h.ok = false;
                h.atMs = nowMs;
                h.cashAmount = e.cashAmount;
                h.itemHash = e.kind == PhoneTradeKind::Weapon ? e.weapon.weaponHash : e.ammoTypeHash;
                h.qty = e.kind == PhoneTradeKind::Ammo ? e.ammoCount : e.weapon.reserveAmmo;
                h.note = e.note;
                pushHistory(h);
                return;
            }
        }
        return;
    }

    if (ev.op == PhoneTradeOp::Cancel) {
        incoming_.erase(
            std::remove_if(incoming_.begin(), incoming_.end(),
                           [&](const IncomingOffer& o) { return o.txId == ev.txId && !o.applying; }),
            incoming_.end());
        return;
    }
}

bool PhoneTradeEngine::beginAcceptIncoming(uint64_t txId, uint32_t /*nowMs*/, PhoneTradeAction& outAction,
                                           PhoneTradeReason* outReason) {
    for (auto& o : incoming_) {
        if (o.txId == txId && !o.applying) {
            o.applying = true;
            outAction = PhoneTradeAction{};
            outAction.txId = o.txId;
            outAction.kind = o.kind;
            outAction.cashAmount = o.cashAmount;
            outAction.weapon = o.weapon;
            outAction.ammoTypeHash = o.ammoTypeHash;
            outAction.ammoCount = o.ammoCount;
            outAction.note = o.note;
            if (validCashKind(o.kind)) outAction.type = PhoneTradeAction::Type::ApplyIncomingCash;
            else if (o.kind == PhoneTradeKind::Weapon) outAction.type = PhoneTradeAction::Type::ApplyIncomingWeapon;
            else if (o.kind == PhoneTradeKind::Ammo) outAction.type = PhoneTradeAction::Type::ApplyIncomingAmmo;
            if (outReason) *outReason = PhoneTradeReason::None;
            return true;
        }
    }
    if (outReason) *outReason = PhoneTradeReason::InvalidPayload;
    return false;
}

bool PhoneTradeEngine::declineIncoming(uint64_t txId, uint32_t nowMs, PhoneTradeEvent& outDecline) {
    for (auto it = incoming_.begin(); it != incoming_.end(); ++it) {
        if (it->txId == txId && !it->applying) {
            const IncomingOffer o = *it;
            incoming_.erase(it);
            markSeenTx(o.txId, false, false);
            outDecline = PhoneTradeEvent{};
            outDecline.op = PhoneTradeOp::Decline;
            outDecline.kind = o.kind;
            outDecline.reason = PhoneTradeReason::UserDeclined;
            outDecline.txId = o.txId;
            ++stats_.declinesOut;
            ++stats_.eventsOut;
            if (unreadBadges_ > 0) --unreadBadges_;
            PhoneTradeHistoryItem h{};
            h.txId = o.txId;
            h.kind = o.kind;
            h.reason = PhoneTradeReason::UserDeclined;
            h.outgoing = false;
            h.ok = false;
            h.atMs = nowMs;
            h.cashAmount = o.cashAmount;
            h.itemHash = o.kind == PhoneTradeKind::Weapon ? o.weapon.weaponHash : o.ammoTypeHash;
            h.qty = o.kind == PhoneTradeKind::Ammo ? o.ammoCount : o.weapon.reserveAmmo;
            h.note = o.note;
            pushHistory(h);
            return true;
        }
    }
    return false;
}

bool PhoneTradeEngine::completeIncomingApply(uint64_t txId, uint32_t nowMs, bool ok, bool usedPocketFallback,
                                             PhoneTradeReason failReason, PhoneTradeEvent& outReply) {
    for (auto it = incoming_.begin(); it != incoming_.end(); ++it) {
        if (it->txId == txId && it->applying) {
            const IncomingOffer o = *it;
            incoming_.erase(it);
            markSeenTx(o.txId, ok, ok && usedPocketFallback);
            outReply = PhoneTradeEvent{};
            outReply.txId = o.txId;
            outReply.kind = o.kind;
            if (ok) {
                outReply.op = PhoneTradeOp::Accept;
                outReply.flags = usedPocketFallback ? kPhoneFlagPocketFallback : 0u;
                outReply.reason = usedPocketFallback ? PhoneTradeReason::ZeroBankPocketFallback : PhoneTradeReason::None;
                ++stats_.commitsIn;
                if (usedPocketFallback) ++stats_.pocketFallbacks;
            } else {
                outReply.op = PhoneTradeOp::Decline;
                outReply.reason = failReason != PhoneTradeReason::None ? failReason : PhoneTradeReason::ApplyFailed;
                ++stats_.declinesOut;
            }
            ++stats_.eventsOut;
            PhoneTradeHistoryItem h{};
            h.txId = o.txId;
            h.kind = o.kind;
            h.reason = outReply.reason;
            h.outgoing = false;
            h.ok = ok;
            h.pocketFallback = ok && usedPocketFallback;
            h.atMs = nowMs;
            h.cashAmount = o.cashAmount;
            h.itemHash = o.kind == PhoneTradeKind::Weapon ? o.weapon.weaponHash : o.ammoTypeHash;
            h.qty = o.kind == PhoneTradeKind::Ammo ? o.ammoCount : o.weapon.reserveAmmo;
            h.note = o.note;
            pushHistory(h);
            return true;
        }
    }
    return false;
}

void PhoneTradeEngine::tick(uint32_t nowMs, std::vector<PhoneTradeEvent>& outWire,
                            std::vector<PhoneTradeAction>& outRollbacks) {
    const uint32_t timeoutMs = cfg_.escrowTimeoutSec * 1000u;

    for (auto it = outgoing_.begin(); it != outgoing_.end();) {
        if (it->state == EscrowState::InFlight && elapsedMs(nowMs, it->createdAtMs) >= timeoutMs) {
            const EscrowEntry e = *it;
            it = outgoing_.erase(it);
            PhoneTradeEvent cancel{};
            cancel.op = PhoneTradeOp::Cancel;
            cancel.kind = e.kind;
            cancel.reason = PhoneTradeReason::Timeout;
            cancel.txId = e.txId;
            outWire.push_back(cancel);
            outRollbacks.push_back(makeRollback(e, PhoneTradeReason::Timeout));
            ++stats_.timeouts;
            ++stats_.rollbacks;
            ++stats_.eventsOut;
            ledgerDirty_ = true;
            PhoneTradeHistoryItem h{};
            h.txId = e.txId;
            h.kind = e.kind;
            h.reason = PhoneTradeReason::Timeout;
            h.outgoing = true;
            h.ok = false;
            h.atMs = nowMs;
            h.cashAmount = e.cashAmount;
            h.itemHash = e.kind == PhoneTradeKind::Weapon ? e.weapon.weaponHash : e.ammoTypeHash;
            h.qty = e.kind == PhoneTradeKind::Ammo ? e.ammoCount : e.weapon.reserveAmmo;
            h.note = e.note;
            pushHistory(h);
        } else {
            ++it;
        }
    }

    // Expire stale un-accepted incoming offers slightly after sender's timeout so UI never gets stuck.
    const uint32_t rxTimeoutMs = timeoutMs + 5000u;
    incoming_.erase(
        std::remove_if(incoming_.begin(), incoming_.end(),
                       [&](const IncomingOffer& o) {
                           return !o.applying && elapsedMs(nowMs, o.receivedAtMs) >= rxTimeoutMs;
                       }),
        incoming_.end());
}

void PhoneTradeEngine::onDisconnect(uint32_t nowMs, std::vector<PhoneTradeAction>& outRollbacks) {
    for (const auto& e : outgoing_) {
        if (e.state == EscrowState::InFlight) {
            outRollbacks.push_back(makeRollback(e, PhoneTradeReason::Disconnected));
            ++stats_.rollbacks;
            PhoneTradeHistoryItem h{};
            h.txId = e.txId;
            h.kind = e.kind;
            h.reason = PhoneTradeReason::Disconnected;
            h.outgoing = true;
            h.ok = false;
            h.atMs = nowMs;
            h.cashAmount = e.cashAmount;
            h.itemHash = e.kind == PhoneTradeKind::Weapon ? e.weapon.weaponHash : e.ammoTypeHash;
            h.qty = e.kind == PhoneTradeKind::Ammo ? e.ammoCount : e.weapon.reserveAmmo;
            h.note = e.note;
            pushHistory(h);
        }
    }
    if (!outgoing_.empty()) {
        outgoing_.clear();
        ledgerDirty_ = true;
    }
    incoming_.clear();
    peerPhoneOpen_ = false;
    peerBuckMeOpen_ = false;
}

}  // namespace luzlink
