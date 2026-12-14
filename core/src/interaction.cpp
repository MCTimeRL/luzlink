// LuzLink core (S14 V2): variable, context-aware target-focus interaction rule engine,
// distance-band adaptation (Close / Mid / Far), Kiss & Hold Hands state + auto-break guards,
// slot-driven hold/tap dispatch, rate limiter, and bounds-checked Ev::Interaction (32) wire codec.
// Pure C++20 — zero <windows.h>, zero game headers.
#include "luzlink/interaction.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "luzlink/wire.h"

namespace luzlink {

namespace {

constexpr size_t kInteractionWireSize = 15u;  // 2 (Msg::Event + Ev::Interaction) + 1 + 1 + 4 + 1 + 4 + 2
constexpr float kCloseBandMaxM = 2.8f;
constexpr float kMidBandMaxM = 9.0f;
constexpr float kHoldHandsMaxDistM = 3.8f;

std::string roleUpper(int role, const std::string& fallbackName) {
    if (role == 2) return "JASON";
    if (role == 1) return "LUCIA";
    if (!fallbackName.empty()) {
        std::string u = fallbackName.substr(0, 16);
        for (char& c : u) {
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        }
        return u;
    }
    return "PARTNER";
}

std::string formatDistBadge(const char* prefix, float distM) {
    char buf[48]{};
    if (distM >= 0.f && distM < 99.9f) {
        std::snprintf(buf, sizeof(buf), "%s · %.1f m", prefix, static_cast<double>(distM));
    } else {
        std::snprintf(buf, sizeof(buf), "%s", prefix);
    }
    return buf;
}

}  // namespace

const char* interactionOpName(InteractionOp op) {
    switch (op) {
    case InteractionOp::Greet: return "Greet";
    case InteractionOp::Ack: return "Ack";
    case InteractionOp::CompanionHold: return "CompanionHold";
    case InteractionOp::ActionHint: return "ActionHint";
    case InteractionOp::Kiss: return "Kiss";
    case InteractionOp::HoldHands: return "HoldHands";
    case InteractionOp::CallOver: return "CallOver";
    default: return "?";
    }
}

const char* interactionStyleName(InteractionStyle st, bool german) {
    switch (st) {
    case InteractionStyle::Auto: return german ? "Automatisch" : "Auto";
    case InteractionStyle::Native: return german ? "Nativ (_UI_PROMPT)" : "Native (_UI_PROMPT)";
    case InteractionStyle::Anchor: return german ? "Native-Anchor (luzui)" : "Native-Anchor (luzui)";
    default: return "?";
    }
}

const char* interactionContextName(InteractionContext ctx, bool german) {
    switch (ctx) {
    case InteractionContext::None: return german ? "Kein Fokus" : "None";
    case InteractionContext::PedFoot: return german ? "Partner zu Fuß" : "Partner on foot";
    case InteractionContext::PedDowned: return german ? "Partner am Boden" : "Partner downed";
    case InteractionContext::SharedVehicle: return german ? "Gemeinsames Auto" : "Shared vehicle";
    case InteractionContext::Companion: return german ? "Begleiter-Befehle" : "Companion orders";
    default: return "?";
    }
}

const char* interactionBandName(InteractionDistanceBand band, bool german) {
    switch (band) {
    case InteractionDistanceBand::Close: return german ? "NAH" : "CLOSE";
    case InteractionDistanceBand::Mid: return german ? "MITTEL" : "MID";
    case InteractionDistanceBand::Far: return german ? "FERN" : "FAR";
    default: return "?";
    }
}

const char* interactionActionName(InteractionAction act, bool german) {
    switch (act) {
    case InteractionAction::None: return "-";
    case InteractionAction::SwapLeads: return german ? "Charakter tauschen" : "Swap leads";
    case InteractionAction::Greet: return german ? "Grüßen / Spruch" : "Greet / Quip";
    case InteractionAction::GiveCash500: return german ? "500 $ geben" : "Give $500";
    case InteractionAction::NextPage: return german ? "Weitere Aktionen" : "More actions";
    case InteractionAction::GiveMedkit: return german ? "Medkit geben" : "Give medkit";
    case InteractionAction::GiveArmour: return german ? "Weste geben" : "Give armour";
    case InteractionAction::InviteActivity: return german ? "Zu Aktivität einladen" : "Invite to activity";
    case InteractionAction::PartnerGesture: return german ? "Geste / Winken" : "Wave / Gesture";
    case InteractionAction::RevivePartner: return german ? "Wiederbeleben" : "Revive partner";
    case InteractionAction::DriverSwap: return german ? "Fahrersitz tauschen" : "Swap driver seat";
    case InteractionAction::ToggleVehLock: return german ? "Türen sperren / öffnen" : "Lock / unlock doors";
    case InteractionAction::VehHazardPing: return german ? "Beifahrer-Ping" : "Co-op ping";
    case InteractionAction::CompanionHold: return german ? "Begleiter warten / folgen" : "Companion wait / follow";
    case InteractionAction::Kiss: return german ? "Küssen" : "Kiss";
    case InteractionAction::HoldHands: return german ? "Hände halten" : "Hold hands";
    case InteractionAction::CallOver: return german ? "Herwinken" : "Call over";
    case InteractionAction::FlyToPartner: return german ? "Zu Partner fliegen" : "Fly to partner";
    case InteractionAction::PingPartner: return german ? "3D-Ping" : "3D Ping";
    case InteractionAction::OpenBuckMe: return german ? "BuckMe / Handel" : "BuckMe / Trade";
    case InteractionAction::BoardTogether: return german ? "Ins Auto rufen" : "Call to car";
    case InteractionAction::RobberySignal: return german ? "Überfall / Beute" : "Robbery / Loot";
    default: return "?";
    }
}

const char* inputKindName(InputKind k, bool german) {
    return k == InputKind::Controller ? "Controller" : (german ? "Tastatur" : "Keyboard");
}

// ---- Wire codec (Ev::Interaction = 32, fixed 15 bytes <= 24 B) -----------------------------------------------------

std::vector<uint8_t> encodeEvent(const InteractionEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Interaction));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.flags & kIntFlagValidMask));
    w.u32(e.seq);
    w.u8(e.emoteId);
    w.u32(e.param);
    w.u16(e.value);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, InteractionEvent& out) {
    if (message.size() != kInteractionWireSize || message.size() > kInteractionWireMaxBytes) return false;
    if (eventKind(message) != static_cast<uint8_t>(Ev::Interaction)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t rawOp = r.u8();
    const uint8_t flags = r.u8();
    const uint32_t seq = r.u32();
    const uint8_t emoteId = r.u8();
    const uint32_t param = r.u32();
    const uint16_t value = r.u16();
    if (!r.ok() || !r.atEnd()) return false;
    if (rawOp < static_cast<uint8_t>(InteractionOp::Greet) ||
        rawOp > static_cast<uint8_t>(InteractionOp::CallOver)) {
        return false;
    }
    if ((flags & ~kIntFlagValidMask) != 0) return false;
    if (seq == 0) return false;
    if (emoteId > 15u) return false;

    out.op = static_cast<InteractionOp>(rawOp);
    out.flags = flags;
    out.seq = seq;
    out.emoteId = emoteId;
    out.param = param;
    out.value = value;
    return true;
}

// ---- InteractionRateLimiter ----------------------------------------------------------------------------------------

void InteractionRateLimiter::reset() {
    stamps_.fill(0);
    count_ = 0;
    lastAtMs_ = 0;
    hasLast_ = false;
}

bool InteractionRateLimiter::allow(uint32_t nowMs, uint32_t minGapMs, uint32_t windowMs, uint8_t maxInWindow) {
    if (hasLast_ && static_cast<uint32_t>(nowMs - lastAtMs_) < minGapMs) return false;

    uint8_t kept = 0;
    for (uint8_t i = 0; i < count_; ++i) {
        if (static_cast<uint32_t>(nowMs - stamps_[i]) < windowMs) {
            stamps_[kept++] = stamps_[i];
        }
    }
    count_ = kept;
    if (count_ >= maxInWindow || count_ >= stamps_.size()) return false;
    stamps_[count_++] = nowMs;
    lastAtMs_ = nowMs;
    hasLast_ = true;
    return true;
}

// ---- InteractionContextResolver ------------------------------------------------------------------------------------

void InteractionContextResolver::configure(const InteractionConfig& cfg) {
    cfg_ = cfg;
    cfg_.maxRangeM = std::clamp(cfg_.maxRangeM, 4.0f, 30.0f);
    cfg_.holdSwapMs = std::clamp(cfg_.holdSwapMs, 250u, 3000u);
    cfg_.holdReviveMs = std::clamp(cfg_.holdReviveMs, 500u, 5000u);
    stats_.enabled = cfg_.enabled;
    stats_.style = cfg_.style;
}

void InteractionContextResolver::reset() {
    frame_ = {};
    const bool en = cfg_.enabled;
    const InteractionStyle st = cfg_.style;
    stats_ = {};
    stats_.enabled = en;
    stats_.style = st;
    tapLimiter_.reset();
    wireLimiter_.reset();
    prevCtx_ = InteractionContext::None;
    page_ = 0;
    pageCount_ = 1;
    holdAction_ = InteractionAction::None;
    holdElapsedS_ = 0.f;
    holdCompleted_ = false;
    lastTickMs_ = 0;
    hasLastTick_ = false;
    nextSeq_ = 1;
    companionHolding_ = false;
    holdingHands_ = false;
    holdHandsAutoBroken_ = false;
    kissUntilMs_ = 0;
    seenSeqs_.fill(0);
    seenCursor_ = 0;
}

void InteractionContextResolver::abortHold() {
    if (holdAction_ != InteractionAction::None && holdElapsedS_ > 0.02f && !holdCompleted_) {
        ++stats_.holdsAborted;
    }
    holdAction_ = InteractionAction::None;
    holdElapsedS_ = 0.f;
    holdCompleted_ = false;
}

bool InteractionContextResolver::isDuplicateSeq(uint32_t seq) {
    if (seq == 0) return true;
    for (uint32_t s : seenSeqs_) {
        if (s == seq) return true;
    }
    seenSeqs_[seenCursor_] = seq;
    seenCursor_ = static_cast<uint8_t>((seenCursor_ + 1u) % seenSeqs_.size());
    return false;
}

InteractionDistanceBand InteractionContextResolver::classifyDistance(float distanceM) {
    if (distanceM <= kCloseBandMaxM) return InteractionDistanceBand::Close;
    if (distanceM <= kMidBandMaxM) return InteractionDistanceBand::Mid;
    return InteractionDistanceBand::Far;
}

bool InteractionContextResolver::shouldBreakHoldHands(const InteractionInput& in) {
    if (!in.inSession || !in.connected || in.flying || !in.peerAlive) return true;
    if (in.localDead || in.localDowned || in.peerDowned) return true;
    if (in.localArmed || in.localSprinting) return true;
    if (in.sameVehicle || in.localInVehicle || in.peerInVehicle) return true;
    if (in.distanceM < 0.f || in.distanceM > kHoldHandsMaxDistM) return true;
    return false;
}

InteractionContext InteractionContextResolver::resolveContext(const InteractionInput& in) const {
    if (!cfg_.enabled || !in.inSession || !in.connected || in.flying || in.paused || in.cardOpen || in.chatOpen ||
        in.localDead || in.localDowned) {
        return InteractionContext::None;
    }
    // Priority 1: Partner downed within 3.0 m (auto-active even without LT!).
    if (in.peerDowned && in.distanceM >= 0.f && in.distanceM <= kInteractionDownedRangeM) {
        return InteractionContext::PedDowned;
    }
    // Priority 2: Both riding inside the same shared vehicle (S4.2/S4.3).
    if (cfg_.vehicleContext && in.sameVehicle) {
        return InteractionContext::SharedVehicle;
    }
    // Priority 3: On-foot target focus — requires active lock-on / RMB / LT on the partner.
    // Golden Lock-on Rule: cover GTA VI's full native lock-on distance (up to max(cfg.maxRangeM + 0.5, 25 m))
    // so vanilla Talk / Taunt NEVER bleed through on your partner at mid or far range!
    const float effectiveMaxM = std::max(cfg_.maxRangeM + 0.5f, 25.0f);
    const bool validDist = (in.distanceM >= 0.f && in.distanceM <= effectiveMaxM);
    const bool onFootFocus = in.peerAlive && in.nativeFocus && !in.localArmed && validDist;
    if (onFootFocus) {
        if (in.peerIsCompanion && cfg_.companionOrders && page_ > 0) {
            return InteractionContext::Companion;
        }
        return InteractionContext::PedFoot;
    }
    return InteractionContext::None;
}

std::vector<InteractionContextResolver::CandidateAction> InteractionContextResolver::buildCandidates(
    const InteractionInput& in, InteractionContext ctx, InteractionDistanceBand band, uint32_t nowMs) const {
    std::vector<CandidateAction> out;
    out.reserve(12);

    auto add = [&](InteractionAction act, int priority, bool isHold, uint32_t holdMs, bool enabled, bool highlight,
                   std::string en, std::string de) {
        for (auto& existing : out) {
            if (existing.action == act) {
                if (priority > existing.priority) {
                    existing.priority = priority;
                    existing.isHold = isHold;
                    existing.holdMs = holdMs;
                    existing.enabled = enabled;
                    existing.highlight = highlight;
                    existing.labelEn = std::move(en);
                    existing.labelDe = std::move(de);
                }
                return;
            }
        }
        out.push_back(CandidateAction{act, priority, isHold, holdMs, enabled, highlight, std::move(en), std::move(de)});
    };

    if (ctx == InteractionContext::PedDowned) {
        add(InteractionAction::RevivePartner, 1000, true, cfg_.holdReviveMs, true, true,
            in.peerBeingRevived ? "Reviving partner..." : "Revive partner",
            in.peerBeingRevived ? "Wird wiederbelebt..." : "Wiederbeleben");
        if (in.localMedkits > 0) {
            add(InteractionAction::GiveMedkit, 900, false, 0, true, false,
                "Give medkit (" + std::to_string(in.localMedkits) + ")",
                "Medkit geben (" + std::to_string(in.localMedkits) + ")");
        }
        return out;
    }

    if (ctx == InteractionContext::SharedVehicle) {
        add(InteractionAction::DriverSwap, 1000, true, cfg_.holdSwapMs, true, false,
            "Swap driver seat", "Fahrersitz tauschen");
        if (in.localIsVehOwner) {
            add(InteractionAction::ToggleVehLock, 900, false, 0, true, false,
                in.vehLocked ? "Unlock doors" : "Lock doors",
                in.vehLocked ? "T\xC3\xBC" "ren entsperren" : "T\xC3\xBC" "ren sperren");
        }
        add(InteractionAction::VehHazardPing, 800, false, 0, true, false, "Co-op ping / horn", "Beifahrer-Ping");
        return out;
    }

    // Variable rule-based Co-op PedFoot / Companion candidates!
    const bool handsNow = holdingHands_ || in.holdingHands;
    const bool kissNow = kissing(nowMs) || in.kissing;
    const bool holdingComp = in.companionHolding || companionHolding_;

    // 1. Dynamic Urgent & Active-State Rules (bubble straight to Page 1!).
    if (handsNow) {
        add(InteractionAction::HoldHands, 980, false, 0, true, true, "Let go of hands", "H\xC3\xA4" "nde loslassen");
    }
    if (in.swapPeerAsked) {
        add(InteractionAction::SwapLeads, 970, true, cfg_.holdSwapMs, true, true, "Accept role swap",
            "Rollentausch annehmen");
    }
    if (in.peerHealthLow && in.localMedkits > 0 && in.distanceM <= 4.5f) {
        add(InteractionAction::GiveMedkit, 950, false, 0, true, true,
            "Heal / Medkit (" + std::to_string(in.localMedkits) + ")",
            "Medkit geben (" + std::to_string(in.localMedkits) + ")");
    }
    if (in.peerArmourLow && in.localArmourPacks > 0 && in.distanceM <= 4.5f) {
        add(InteractionAction::GiveArmour, 930, false, 0, true, true,
            "Give armour (" + std::to_string(in.localArmourPacks) + ")",
            "Weste geben (" + std::to_string(in.localArmourPacks) + ")");
    }
    if (in.inRobbery) {
        add(InteractionAction::RobberySignal, 920, false, 0, true, true, "Robbery / Split loot",
            "\xC3\x9C" "berfall / Beute");
    }
    if (in.localInVehicle != in.peerInVehicle) {
        add(InteractionAction::BoardTogether, 910, false, 0, true, true,
            in.localInVehicle ? "Call to car" : "Hop in together",
            in.localInVehicle ? "Ins Auto rufen" : "Mitfahren");
    }

    // 2. Distance-band tailored rules (Close <= 2.8 m, Mid 2.8..9 m, Far > 9 m).
    std::string swapEn = in.swapAsked ? "Cancel role swap" : "Swap leads";
    std::string swapDe = in.swapAsked ? "Tausch abbrechen" : "Charakter tauschen";

    if (band == InteractionDistanceBand::Close) {
        if (cfg_.coupleActions && !in.wantedActive && !in.inRobbery && !in.localInVehicle && !in.peerInVehicle) {
            add(InteractionAction::Kiss, 890, false, 0, !kissNow, false, kissNow ? "Kissing..." : "Kiss",
                kissNow ? "K\xC3\xBC" "sst..." : "K\xC3\xBC" "ssen");
            if (!handsNow) {
                add(InteractionAction::HoldHands, 880, false, 0, true, false, "Hold hands", "H\xC3\xA4" "nde halten");
            }
        }
        add(InteractionAction::SwapLeads, 850, true, cfg_.holdSwapMs, true, in.swapAsked, swapEn, swapDe);
        add(InteractionAction::Greet, 790, false, 0, true, false, "Greet / Quip", "Gr\xC3\xBC\xC3\x9F" "en / Spruch");
        add(InteractionAction::GiveCash500, 760, false, 0, in.canAfford500, false, "Give $500", "500 $ geben");
        if (in.peerIsCompanion && cfg_.companionOrders) {
            add(InteractionAction::CompanionHold, 750, false, 0, true, holdingComp,
                holdingComp ? "Follow me" : "Wait here", holdingComp ? "Mir folgen" : "Hier warten");
        }
        add(InteractionAction::GiveMedkit, 720, false, 0, in.localMedkits > 0, false,
            "Give medkit (" + std::to_string(in.localMedkits) + ")",
            "Medkit geben (" + std::to_string(in.localMedkits) + ")");
        if (in.localArmourPacks > 0) {
            add(InteractionAction::GiveArmour, 700, false, 0, true, false,
                "Give armour (" + std::to_string(in.localArmourPacks) + ")",
                "Weste geben (" + std::to_string(in.localArmourPacks) + ")");
        }
        if (in.phoneTradeReady) {
            add(InteractionAction::OpenBuckMe, 670, false, 0, true, false, "BuckMe / Trade", "BuckMe / Handel");
        }
        add(InteractionAction::InviteActivity, 640, false, 0, true, false,
            in.inMission ? "Invite to mission" : "Invite to activity",
            in.inMission ? "In Mission einladen" : "Zu Aktivit\xC3\xA4" "t einladen");
        add(InteractionAction::PartnerGesture, 600, false, 0, true, false, "Wave / Gesture", "Geste / Winken");
    } else if (band == InteractionDistanceBand::Mid) {
        add(InteractionAction::CallOver, 890, false, 0, true, false, "Call over / Wave", "Herwinken");
        add(InteractionAction::Greet, 870, false, 0, true, false, "Greet / Quip", "Gr\xC3\xBC\xC3\x9F" "en / Spruch");
        add(InteractionAction::SwapLeads, 850, true, cfg_.holdSwapMs, true, in.swapAsked, swapEn, swapDe);
        if (in.peerIsCompanion && cfg_.companionOrders) {
            add(InteractionAction::CompanionHold, 800, false, 0, true, holdingComp,
                holdingComp ? "Follow me" : "Wait here", holdingComp ? "Mir folgen" : "Hier warten");
        }
        add(InteractionAction::PingPartner, 760, false, 0, true, false, "3D Ping", "3D-Ping");
        add(InteractionAction::InviteActivity, 730, false, 0, true, false,
            in.inMission ? "Invite to mission" : "Invite to activity",
            in.inMission ? "In Mission einladen" : "Zu Aktivit\xC3\xA4" "t einladen");
        if (in.phoneTradeReady) {
            add(InteractionAction::OpenBuckMe, 700, false, 0, true, false, "BuckMe / Trade", "BuckMe / Handel");
        }
        add(InteractionAction::GiveCash500, 670, false, 0, in.canAfford500, false, "Give $500", "500 $ geben");
        add(InteractionAction::PartnerGesture, 620, false, 0, true, false, "Wave / Gesture", "Geste / Winken");
    } else {
        // Far (> 9.0 m up to 25+ m): long-range co-op coordination — zero vanilla Talk/Taunt bleed!
        add(InteractionAction::CallOver, 900, false, 0, true, false, "Call over", "Herrufen / Winken");
        add(InteractionAction::SwapLeads, 870, true, cfg_.holdSwapMs, true, in.swapAsked, swapEn, swapDe);
        add(InteractionAction::PingPartner, 830, false, 0, true, false, "3D Ping partner", "Partner anpingen");
        if (in.canFlyToPartner) {
            add(InteractionAction::FlyToPartner, 800, false, 0, true, false, "Fly to partner", "Zu Partner fliegen");
        }
        if (in.peerIsCompanion && cfg_.companionOrders) {
            add(InteractionAction::CompanionHold, 770, false, 0, true, holdingComp,
                holdingComp ? "Follow me" : "Wait here", holdingComp ? "Mir folgen" : "Hier warten");
        }
        add(InteractionAction::InviteActivity, 740, false, 0, true, false,
            in.inMission ? "Invite to mission" : "Invite to activity",
            in.inMission ? "In Mission einladen" : "Zu Aktivit\xC3\xA4" "t einladen");
        add(InteractionAction::Greet, 690, false, 0, true, false, "Wave across", "Zuwinken");
    }

    std::stable_sort(out.begin(), out.end(), [](const CandidateAction& a, const CandidateAction& b) {
        return a.priority > b.priority;
    });
    return out;
}

void InteractionContextResolver::buildSlotsFromCandidates(const InteractionInput& in, InteractionContext ctx,
                                                          InteractionDistanceBand band,
                                                          const std::vector<CandidateAction>& candidates) {
    frame_.slots.clear();
    frame_.subtitleEn.clear();
    frame_.subtitleDe.clear();

    auto holdProgressFor = [&](InteractionAction act) -> float {
        float p = (holdAction_ == act) ? frame_.activeHoldProgress : 0.f;
        if (act == InteractionAction::SwapLeads) p = std::max(p, in.externalSwapHold);
        if (act == InteractionAction::RevivePartner) p = std::max(p, in.externalReviveHold);
        return std::clamp(p, 0.f, 1.f);
    };

    auto pushSlot = [&](const CandidateAction& c, const char* kb, const char* pad) {
        if (frame_.slots.size() >= kInteractionMaxSlotsPerPage) return;
        InteractionSlot s;
        s.action = c.action;
        s.slotIndex = static_cast<uint8_t>(frame_.slots.size());
        s.isHold = c.isHold;
        s.holdMs = c.holdMs;
        s.holdProgress = c.isHold ? holdProgressFor(c.action) : 0.f;
        s.enabled = c.enabled;
        s.highlight = c.highlight;
        s.keyKb = kb;
        s.keyPad = pad;
        s.labelEn = c.labelEn;
        s.labelDe = c.labelDe;
        frame_.slots.push_back(std::move(s));
    };

    if (ctx == InteractionContext::PedDowned) {
        page_ = 0;
        pageCount_ = 1;
        frame_.page = 0;
        frame_.pageCount = 1;
        frame_.subtitleEn = "DOWNED";
        frame_.subtitleDe = "AM BODEN";
        if (!candidates.empty()) pushSlot(candidates[0], "E", "X");
        if (candidates.size() > 1) pushSlot(candidates[1], "G", "Y");
        return;
    }

    if (ctx == InteractionContext::SharedVehicle) {
        page_ = 0;
        pageCount_ = 1;
        frame_.page = 0;
        frame_.pageCount = 1;
        frame_.subtitleEn = "VEHICLE";
        frame_.subtitleDe = "FAHRZEUG";
        for (const auto& c : candidates) {
            if (c.action == InteractionAction::DriverSwap) pushSlot(c, "T", "Y");
            else if (c.action == InteractionAction::ToggleVehLock) pushSlot(c, "G", "X");
            else if (c.action == InteractionAction::VehHazardPing) pushSlot(c, "Q", "A");
            else pushSlot(c, "G", "X");
        }
        return;
    }

    // Dynamic pagination: 4 slots if all fit on 1 page; otherwise 3 action slots + 1 NextPage slot per page.
    const bool paginated = candidates.size() > kInteractionMaxSlotsPerPage;
    const size_t perPage = paginated ? (kInteractionMaxSlotsPerPage - 1u) : kInteractionMaxSlotsPerPage;
    const uint8_t pages =
        candidates.empty() ? 1u : static_cast<uint8_t>((candidates.size() + perPage - 1u) / perPage);
    pageCount_ = std::max<uint8_t>(1u, pages);
    if (page_ >= pageCount_) page_ = 0;
    frame_.page = page_;
    frame_.pageCount = pageCount_;

    // Context-aware live subtitle badge (shows why the menu adapted to current activity & range!).
    if (holdingHands_ || in.holdingHands) {
        frame_.subtitleEn = "HOLDING HANDS";
        frame_.subtitleDe = "H\xC3\x84" "NDE HALTEN";
    } else if (in.inRobbery) {
        frame_.subtitleEn = "ROBBERY";
        frame_.subtitleDe = "\xC3\x9C" "BERFALL";
    } else if (in.wantedActive) {
        frame_.subtitleEn = "WANTED";
        frame_.subtitleDe = "FAHNDUNG";
    } else if (in.inMission) {
        frame_.subtitleEn = "MISSION";
        frame_.subtitleDe = "MISSION";
    } else if (ctx == InteractionContext::Companion) {
        frame_.subtitleEn = "COMPANION";
        frame_.subtitleDe = "BEGLEITER";
    } else {
        frame_.subtitleEn = formatDistBadge(interactionBandName(band, false), in.distanceM);
        frame_.subtitleDe = formatDistBadge(interactionBandName(band, true), in.distanceM);
    }

    // Consistent per-slot bindings: Slot 0 = Q/A (native Row 0), Slot 1 = G/X (native Row 1),
    // Slot 2 = T/Y (native Row 2), Slot 3 = Tab/RB (NextPage or 4th action).
    static constexpr const char* kKbKeys[4] = {"Q", "G", "T", "Tab"};
    static constexpr const char* kPadKeys[4] = {"A", "X", "Y", "RB"};

    const size_t start = static_cast<size_t>(page_) * perPage;
    for (size_t i = 0; i < perPage && (start + i) < candidates.size(); ++i) {
        const auto& c = candidates[start + i];
        // Hold actions (SwapLeads) always display T/Y if they happen to sit in Slot 0/1 too, OR keep clean slot glyph!
        const char* kb = c.isHold ? "T" : kKbKeys[i];
        const char* pad = c.isHold ? "Y" : kPadKeys[i];
        pushSlot(c, kb, pad);
    }

    if (paginated) {
        const uint8_t nextP = static_cast<uint8_t>((page_ + 1u) % pageCount_);
        const std::string tag =
            " (" + std::to_string(static_cast<unsigned>(nextP + 1u)) + "/" + std::to_string(pageCount_) + ")";
        CandidateAction more;
        more.action = InteractionAction::NextPage;
        more.priority = 0;
        more.isHold = false;
        more.enabled = true;
        more.labelEn = (nextP == 0) ? ("Back" + tag) : ("More actions" + tag);
        more.labelDe = (nextP == 0) ? ("Zur\xC3\xBC" "ck" + tag) : ("Weitere" + tag);
        pushSlot(more, "Tab", "RB");
    }
}

InteractionAction InteractionContextResolver::tick(const InteractionInput& in, uint32_t nowMs) {
    float dt = 0.016f;
    if (hasLastTick_) {
        const uint32_t dMs = static_cast<uint32_t>(nowMs - lastTickMs_);
        dt = std::clamp(static_cast<float>(dMs) / 1000.f, 0.0f, 0.1f);
    }
    lastTickMs_ = nowMs;
    hasLastTick_ = true;

    // 0. Always check Hold-Hands auto-break guards even when not aiming!
    if (holdingHands_ && shouldBreakHoldHands(in)) {
        holdingHands_ = false;
        holdHandsAutoBroken_ = true;
    }

    frame_ = {};
    frame_.inputKind = in.inputKind;
    frame_.holdingHands = holdingHands_;
    frame_.kissing = kissing(nowMs);
    frame_.distanceM = in.distanceM;
    frame_.distanceBand = classifyDistance(in.distanceM);
    stats_.inputKind = in.inputKind;
    stats_.nativeFocusActive = in.nativeFocus;
    stats_.companionHolding = in.companionHolding || companionHolding_;
    stats_.holdingHands = holdingHands_;

    const InteractionContext ctx = resolveContext(in);
    if (ctx != prevCtx_) {
        const bool sameFootGroup =
            (prevCtx_ == InteractionContext::PedFoot && ctx == InteractionContext::Companion) ||
            (prevCtx_ == InteractionContext::Companion && ctx == InteractionContext::PedFoot);
        if (!sameFootGroup) {
            abortHold();
            page_ = 0;
            if (ctx != InteractionContext::None) ++stats_.focusHits;
        }
        prevCtx_ = ctx;
    }

    stats_.activeContext = ctx;
    stats_.activePage = page_;

    if (ctx == InteractionContext::None) {
        abortHold();
        return InteractionAction::None;
    }

    frame_.visible = true;
    frame_.nativeFocus = in.nativeFocus;
    frame_.compactVehicleBar = (ctx == InteractionContext::SharedVehicle);
    frame_.suppressHeadPill = cfg_.enabled && !cfg_.keepPillFallback;
    frame_.context = ctx;
    frame_.targetTitle = roleUpper(in.peerRole, in.peerName);

    // Build variable candidate list & active page slots FIRST so all input binds dynamically to visible slots!
    auto candidates = buildCandidates(in, ctx, frame_.distanceBand, nowMs);
    buildSlotsFromCandidates(in, ctx, frame_.distanceBand, candidates);

    InteractionAction triggered = InteractionAction::None;

    // 1. Page switch (Tab / RB) across any number of variable pages.
    if ((ctx == InteractionContext::PedFoot || ctx == InteractionContext::Companion) && pageCount_ > 1 &&
        in.keyPagePressed) {
        frame_.consumePage = true;
        if (tapLimiter_.allow(nowMs, 200u, kInteractionRateWindowMs, 6u)) {
            abortHold();
            page_ = static_cast<uint8_t>((page_ + 1u) % pageCount_);
            stats_.activePage = page_;
            ++stats_.pageSwitches;
            const InteractionContext newCtx = resolveContext(in);
            prevCtx_ = newCtx;
            frame_.context = newCtx;
            stats_.activeContext = newCtx;
            candidates = buildCandidates(in, newCtx, frame_.distanceBand, nowMs);
            buildSlotsFromCandidates(in, newCtx, frame_.distanceBand, candidates);
        }
    }

    // 2. Companion quick-order key (H) works on any page when companionOrders enabled.
    if ((ctx == InteractionContext::PedFoot || ctx == InteractionContext::Companion) && in.peerIsCompanion &&
        cfg_.companionOrders && in.keyCompanionPressed) {
        frame_.consumeCompanion = true;
        if (tapLimiter_.allow(nowMs)) {
            triggered = InteractionAction::CompanionHold;
            companionHolding_ = !companionHolding_;
            stats_.companionHolding = companionHolding_;
            ++stats_.actionsTriggered;
        } else {
            ++stats_.rateLimited;
        }
    }

    // 3. Slot-driven Hold & Tap dispatch (works dynamically regardless of which slot an action landed in!).
    if (triggered == InteractionAction::None) {
        auto findSlotByAction = [&](InteractionAction a) -> const InteractionSlot* {
            for (const auto& s : frame_.slots) {
                if (s.action == a) return &s;
            }
            return nullptr;
        };
        auto findSlotByKb = [&](const char* kb) -> const InteractionSlot* {
            for (const auto& s : frame_.slots) {
                if (s.keyKb == kb) return &s;
            }
            return nullptr;
        };

        auto runHold = [&](const InteractionSlot& sl) {
            if (sl.action == InteractionAction::RevivePartner) frame_.consumeRevive = true;
            else frame_.consumeSwap = true;
            if (holdAction_ != sl.action) {
                holdAction_ = sl.action;
                holdElapsedS_ = 0.f;
                holdCompleted_ = false;
            }
            holdElapsedS_ += dt;
            const float reqS = static_cast<float>(std::max<uint32_t>(100u, sl.holdMs)) / 1000.f;
            frame_.activeHoldAction = sl.action;
            frame_.activeHoldProgress = std::clamp(holdElapsedS_ / reqS, 0.f, 1.f);
            if (!holdCompleted_ && holdElapsedS_ >= reqS) {
                holdCompleted_ = true;
                triggered = sl.action;
                ++stats_.actionsTriggered;
            }
        };

        // Check active hold keys first.
        const InteractionSlot* revSlot = findSlotByAction(InteractionAction::RevivePartner);
        const InteractionSlot* swapSlot = findSlotByAction(InteractionAction::SwapLeads);
        const InteractionSlot* drvSlot = findSlotByAction(InteractionAction::DriverSwap);

        if (revSlot && revSlot->isHold && in.keyReviveHeld) {
            runHold(*revSlot);
        } else if (drvSlot && drvSlot->isHold && in.keySwapHeld) {
            runHold(*drvSlot);
        } else if (swapSlot && swapSlot->isHold && in.keySwapHeld) {
            runHold(*swapSlot);
        } else {
            abortHold();
            auto tryTapSlot = [&](const InteractionSlot* sl, bool& consumeFlag) -> bool {
                if (!sl || sl->isHold || sl->action == InteractionAction::None ||
                    sl->action == InteractionAction::NextPage) {
                    return false;
                }
                consumeFlag = true;
                if (!sl->enabled) return true;
                if (tapLimiter_.allow(nowMs)) {
                    triggered = sl->action;
                    ++stats_.actionsTriggered;
                    if (triggered == InteractionAction::CompanionHold) {
                        companionHolding_ = !companionHolding_;
                        stats_.companionHolding = companionHolding_;
                    } else if (triggered == InteractionAction::HoldHands) {
                        holdingHands_ = !holdingHands_;
                        stats_.holdingHands = holdingHands_;
                        frame_.holdingHands = holdingHands_;
                    } else if (triggered == InteractionAction::Kiss) {
                        startKissWindow(nowMs);
                        frame_.kissing = true;
                    }
                } else {
                    ++stats_.rateLimited;
                }
                return true;
            };

            if (in.keyGreetPressed) {
                if (const auto* s = findSlotByKb("Q")) (void)tryTapSlot(s, frame_.consumeGreet);
            } else if (in.keyGivePressed) {
                if (const auto* s = findSlotByKb("G")) (void)tryTapSlot(s, frame_.consumeGive);
            } else if (in.keyAltPressed) {
                if (const auto* s = findSlotByKb("T")) (void)tryTapSlot(s, frame_.consumeSwap);
            }
        }
    }

    // Refresh slot progress / dynamic labels (e.g., if HoldHands/CompanionHold/Kiss just toggled on this tick).
    candidates = buildCandidates(in, frame_.context, frame_.distanceBand, nowMs);
    buildSlotsFromCandidates(in, frame_.context, frame_.distanceBand, candidates);
    return triggered;
}

bool InteractionContextResolver::makeOutgoing(InteractionOp op, uint8_t flags, uint8_t emoteId, uint32_t param,
                                              uint16_t value, uint32_t nowMs, InteractionEvent& out) {
    if (op != InteractionOp::Ack && !wireLimiter_.allow(nowMs)) {
        ++stats_.rateLimited;
        return false;
    }
    out.op = op;
    out.flags = static_cast<uint8_t>(flags & kIntFlagValidMask);
    if (cfg_.german) out.flags |= kIntFlagGerman;
    out.seq = nextSeq_++;
    if (nextSeq_ == 0) nextSeq_ = 1;
    out.emoteId = static_cast<uint8_t>(emoteId & 0x0Fu);
    out.param = param;
    out.value = value;

    switch (op) {
    case InteractionOp::Greet: ++stats_.greetsSent; break;
    case InteractionOp::Ack: ++stats_.acksSent; break;
    case InteractionOp::CompanionHold: ++stats_.companionHoldsSent; break;
    case InteractionOp::ActionHint: ++stats_.hintsSent; break;
    case InteractionOp::Kiss: ++stats_.kissesSent; break;
    case InteractionOp::HoldHands: ++stats_.holdHandsSent; break;
    case InteractionOp::CallOver: ++stats_.callOversSent; break;
    default: break;
    }
    return true;
}

bool InteractionContextResolver::onRemoteEvent(const InteractionEvent& ev, uint32_t nowMs,
                                               InteractionRemoteResult& out) {
    out = {};
    if (isDuplicateSeq(ev.seq)) return false;
    out.valid = true;

    auto makeAck = [&](uint8_t extraFlags, uint8_t emote, uint16_t val) {
        out.sendAck = true;
        out.ackEvent.op = InteractionOp::Ack;
        out.ackEvent.flags = static_cast<uint8_t>(kIntFlagAccepted | extraFlags);
        out.ackEvent.seq = nextSeq_++;
        if (nextSeq_ == 0) nextSeq_ = 1;
        out.ackEvent.emoteId = emote;
        out.ackEvent.param = ev.seq;
        out.ackEvent.value = val;
        ++stats_.acksSent;
    };

    switch (ev.op) {
    case InteractionOp::Greet:
        ++stats_.greetsRecv;
        out.playGreetGesture = true;
        out.greetEmoteId = ev.emoteId;
        out.greetVoiceContext = ev.param;
        makeAck(0, ev.emoteId, 1);
        out.noticeEn = "Your partner greeted you";
        out.noticeDe = "Dein Mitspieler hat dich gegr\xC3\xBC\xC3\x9F" "t";
        out.noticeTone = 0;
        break;

    case InteractionOp::Ack:
        ++stats_.acksRecv;
        if ((ev.flags & kIntFlagHold) != 0) {
            if (ev.emoteId == 6u) {
                holdingHands_ = (ev.value != 0);
                stats_.holdingHands = holdingHands_;
            } else {
                companionHolding_ = (ev.value != 0);
                stats_.companionHolding = companionHolding_;
            }
        }
        break;

    case InteractionOp::CompanionHold:
        ++stats_.companionHoldsRecv;
        companionHolding_ = (ev.flags & kIntFlagHold) != 0;
        stats_.companionHolding = companionHolding_;
        out.companionHoldChanged = true;
        out.companionHoldValue = companionHolding_;
        makeAck(kIntFlagHold, 0, companionHolding_ ? 1u : 0u);
        out.noticeEn = companionHolding_ ? "Partner asked you to wait here" : "Partner asked you to follow";
        out.noticeDe = companionHolding_ ? "Partner: Hier warten" : "Partner: Mir folgen";
        out.noticeTone = 0;
        break;

    case InteractionOp::ActionHint:
        ++stats_.hintsRecv;
        if (ev.emoteId == 1) {
            out.noticeEn = "Partner sent you $" + std::to_string(ev.value);
            out.noticeDe = "Partner hat dir " + std::to_string(ev.value) + " $ gegeben";
            out.noticeTone = 1;
        } else if (ev.emoteId == 2) {
            out.noticeEn = "Partner handed you a medkit";
            out.noticeDe = "Partner hat dir ein Medkit gegeben";
            out.noticeTone = 1;
        } else if (ev.emoteId == 3) {
            out.noticeEn = "Partner handed you body armour";
            out.noticeDe = "Partner hat dir eine Schutzweste gegeben";
            out.noticeTone = 1;
        } else if (ev.emoteId == 4) {
            out.noticeEn = "Partner signaled: Get in the car!";
            out.noticeDe = "Partner ruft: Komm ins Auto!";
            out.noticeTone = 0;
        } else if (ev.emoteId == 5) {
            out.noticeEn = "Partner signaled: Ready for robbery!";
            out.noticeDe = "Partner: Bereit f\xC3\xBC" "r den \xC3\x9C" "berfall!";
            out.noticeTone = 2;
        } else {
            out.noticeEn = "Partner interacted with you";
            out.noticeDe = "Partner hat mit dir interagiert";
            out.noticeTone = 0;
        }
        break;

    case InteractionOp::Kiss:
        ++stats_.kissesRecv;
        startKissWindow(nowMs);
        out.playKiss = true;
        out.greetVoiceContext = ev.param;
        makeAck(0, 5, 1);
        out.noticeEn = "Your partner kissed you";
        out.noticeDe = "Dein Partner hat dich gek\xC3\xBC" "sst";
        out.noticeTone = 1;
        break;

    case InteractionOp::HoldHands:
        ++stats_.holdHandsRecv;
        holdingHands_ = (ev.flags & kIntFlagHold) != 0;
        stats_.holdingHands = holdingHands_;
        out.holdHandsChanged = true;
        out.holdHandsValue = holdingHands_;
        makeAck(kIntFlagHold, 6, holdingHands_ ? 1u : 0u);
        out.noticeEn = holdingHands_ ? "Holding hands with partner" : "Partner let go of your hand";
        out.noticeDe = holdingHands_ ? "Ihr haltet H\xC3\xA4" "ndchen" : "H\xC3\xA4" "nde losgelassen";
        out.noticeTone = holdingHands_ ? 1 : 0;
        break;

    case InteractionOp::CallOver:
        ++stats_.callOversRecv;
        out.callOverRequested = true;
        out.playGreetGesture = true;
        out.greetEmoteId = ev.emoteId;
        makeAck(0, 7, 1);
        out.noticeEn = "Your partner is waving you over";
        out.noticeDe = "Dein Partner winkt dich her";
        out.noticeTone = 0;
        break;

    default:
        out.valid = false;
        return false;
    }
    return true;
}

}  // namespace luzlink
