// LuzLink core (S14): target-focus interaction context resolver, hold-timer & abort guards,
// rate limiter and bounds-checked Ev::Interaction (32) wire codec. Pure C++20, zero game headers.
#include "luzlink/interaction.h"

#include <algorithm>
#include <cmath>

#include "luzlink/wire.h"

namespace luzlink {

namespace {

constexpr size_t kInteractionWireSize = 15u;  // 2 (Msg::Event + Ev::Interaction) + 1 + 1 + 4 + 1 + 4 + 2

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

}  // namespace

const char* interactionOpName(InteractionOp op) {
    switch (op) {
    case InteractionOp::Greet: return "Greet";
    case InteractionOp::Ack: return "Ack";
    case InteractionOp::CompanionHold: return "CompanionHold";
    case InteractionOp::ActionHint: return "ActionHint";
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
        rawOp > static_cast<uint8_t>(InteractionOp::ActionHint)) {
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
    cfg_.maxRangeM = std::clamp(cfg_.maxRangeM, 2.0f, 8.0f);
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
    holdAction_ = InteractionAction::None;
    holdElapsedS_ = 0.f;
    holdCompleted_ = false;
    lastTickMs_ = 0;
    hasLastTick_ = false;
    nextSeq_ = 1;
    companionHolding_ = false;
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
    // Priority 3: On-foot target focus — strictly requires active aim/lock-on (RMB / LT) on the partner!
    // No unsolicited popup just from walking nearby or looking near the partner.
    const bool validDist = (in.distanceM >= 0.f && in.distanceM <= cfg_.maxRangeM + 0.5f);
    const bool onFootFocus = in.peerAlive && in.nativeFocus && !in.localArmed && validDist;
    if (onFootFocus) {
        if (in.peerIsCompanion && cfg_.companionOrders && page_ == 1) {
            return InteractionContext::Companion;
        }
        return InteractionContext::PedFoot;
    }
    return InteractionContext::None;
}

void InteractionContextResolver::buildSlots(const InteractionInput& in, InteractionContext ctx) {
    frame_.slots.clear();
    frame_.pageCount = 1;
    frame_.subtitleEn.clear();
    frame_.subtitleDe.clear();

    auto push = [&](InteractionAction act, bool isHold, uint32_t holdMs, float progress, bool enabled, bool highlight,
                    const char* kb, const char* pad, std::string en, std::string de) {
        if (frame_.slots.size() >= kInteractionMaxSlotsPerPage) return;
        InteractionSlot s;
        s.action = act;
        s.slotIndex = static_cast<uint8_t>(frame_.slots.size());
        s.isHold = isHold;
        s.holdMs = holdMs;
        s.holdProgress = std::clamp(progress, 0.f, 1.f);
        s.enabled = enabled;
        s.highlight = highlight;
        s.keyKb = kb;
        s.keyPad = pad;
        s.labelEn = std::move(en);
        s.labelDe = std::move(de);
        frame_.slots.push_back(std::move(s));
    };

    if (ctx == InteractionContext::PedDowned) {
        page_ = 0;
        frame_.subtitleEn = "DOWNED";
        frame_.subtitleDe = "AM BODEN";
        const float revProg = std::max(in.externalReviveHold,
                                       holdAction_ == InteractionAction::RevivePartner ? frame_.activeHoldProgress : 0.f);
        push(InteractionAction::RevivePartner, true, cfg_.holdReviveMs, revProg, true, true, "E", "X",
             in.peerBeingRevived ? "Reviving partner..." : "Revive partner",
             in.peerBeingRevived ? "Wird wiederbelebt..." : "Wiederbeleben");
        if (in.localMedkits > 0) {
            push(InteractionAction::GiveMedkit, false, 0, 0.f, true, false, "G", "Y",
                 "Give medkit (" + std::to_string(in.localMedkits) + ")",
                 "Medkit geben (" + std::to_string(in.localMedkits) + ")");
        }
        return;
    }

    if (ctx == InteractionContext::SharedVehicle) {
        page_ = 0;
        frame_.subtitleEn = "VEHICLE";
        frame_.subtitleDe = "FAHRZEUG";
        const float drvProg = holdAction_ == InteractionAction::DriverSwap ? frame_.activeHoldProgress : 0.f;
        push(InteractionAction::DriverSwap, true, cfg_.holdSwapMs, drvProg, true, false, "T", "Y",
             "Swap driver seat", "Fahrersitz tauschen");
        if (in.localIsVehOwner) {
            push(InteractionAction::ToggleVehLock, false, 0, 0.f, true, false, "G", "X",
                 in.vehLocked ? "Unlock doors" : "Lock doors",
                 in.vehLocked ? "T\xC3\xBC" "ren entsperren" : "T\xC3\xBC" "ren sperren");
        }
        push(InteractionAction::VehHazardPing, false, 0, 0.f, true, false, "Q", "A",
             "Co-op ping / horn", "Beifahrer-Ping");
        return;
    }

    if (ctx == InteractionContext::PedFoot || ctx == InteractionContext::Companion) {
        frame_.pageCount = 2;
        if (page_ == 0) {
            const float swapProg = std::max(in.externalSwapHold,
                                            holdAction_ == InteractionAction::SwapLeads ? frame_.activeHoldProgress : 0.f);
            std::string swapEn = in.swapAsked ? "Cancel role swap"
                                 : in.swapPeerAsked ? "Accept role swap"
                                                    : "Swap leads";
            std::string swapDe = in.swapAsked ? "Tausch abbrechen"
                                 : in.swapPeerAsked ? "Rollentausch annehmen"
                                                    : "Charakter tauschen";
            push(InteractionAction::SwapLeads, true, cfg_.holdSwapMs, swapProg, true, in.swapPeerAsked, "T", "Y",
                 std::move(swapEn), std::move(swapDe));
            push(InteractionAction::Greet, false, 0, 0.f, true, false, "Q", "A",
                 "Greet / Quip", "Gr\xC3\xBC\xC3\x9F" "en / Spruch");
            push(InteractionAction::GiveCash500, false, 0, 0.f, in.canAfford500, false, "G", "X",
                 "Give $500", "500 $ geben");
            push(InteractionAction::NextPage, false, 0, 0.f, true, false, "Tab", "RB",
                 in.peerIsCompanion ? "More / Companion (2/2)" : "More / Items (2/2)",
                 in.peerIsCompanion ? "Weitere / Begleiter (2/2)" : "Weitere / Items (2/2)");
        } else {
            frame_.subtitleEn = ctx == InteractionContext::Companion ? "COMPANION" : "PAGE 2";
            frame_.subtitleDe = ctx == InteractionContext::Companion ? "BEGLEITER" : "SEITE 2";
            if (in.peerIsCompanion && cfg_.companionOrders) {
                const bool holding = in.companionHolding || companionHolding_;
                push(InteractionAction::CompanionHold, false, 0, 0.f, true, holding, "H", "X",
                     holding ? "Follow me" : "Wait here",
                     holding ? "Mir folgen" : "Hier warten");
            }
            push(InteractionAction::GiveMedkit, false, 0, 0.f, in.localMedkits > 0, false, "G", "A",
                 in.localMedkits > 0 ? ("Give medkit (" + std::to_string(in.localMedkits) + ")") : "Give medkit (0)",
                 in.localMedkits > 0 ? ("Medkit geben (" + std::to_string(in.localMedkits) + ")") : "Medkit geben (0)");
            push(InteractionAction::InviteActivity, false, 0, 0.f, true, false, "T", "Y",
                 "Invite to activity", "Zu Aktivit\xC3\xA4" "t einladen");
            if (frame_.slots.size() < kInteractionMaxSlotsPerPage) {
                push(InteractionAction::NextPage, false, 0, 0.f, true, false, "Tab", "RB",
                     "Back (1/2)", "Zur\xC3\xBC" "ck (1/2)");
            }
        }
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

    frame_ = {};
    frame_.inputKind = in.inputKind;
    stats_.inputKind = in.inputKind;
    stats_.nativeFocusActive = in.nativeFocus;
    stats_.companionHolding = in.companionHolding || companionHolding_;

    const InteractionContext ctx = resolveContext(in);
    if (ctx != prevCtx_) {
        // Context transition (except PedFoot <-> Companion page toggle) aborts holds & resets page.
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
    frame_.page = page_;
    frame_.targetTitle = roleUpper(in.peerRole, in.peerName);

    InteractionAction triggered = InteractionAction::None;

    // 1. Page switch (PedFoot / Companion only).
    if ((ctx == InteractionContext::PedFoot || ctx == InteractionContext::Companion) && in.keyPagePressed) {
        frame_.consumePage = true;
        if (tapLimiter_.allow(nowMs, 200u, kInteractionRateWindowMs, 6u)) {
            abortHold();
            page_ = static_cast<uint8_t>((page_ + 1u) % 2u);
            frame_.page = page_;
            stats_.activePage = page_;
            ++stats_.pageSwitches;
            const InteractionContext newCtx = resolveContext(in);
            prevCtx_ = newCtx;
            frame_.context = newCtx;
            stats_.activeContext = newCtx;
        }
    }

    // 2. Companion quick-order key (H) works on either page when companionOrders enabled.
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

    // 3. Context-specific hold & tap handling.
    if (triggered == InteractionAction::None) {
        if (ctx == InteractionContext::PedDowned) {
            if (in.keyReviveHeld) {
                frame_.consumeRevive = true;
                if (holdAction_ != InteractionAction::RevivePartner) {
                    holdAction_ = InteractionAction::RevivePartner;
                    holdElapsedS_ = 0.f;
                    holdCompleted_ = false;
                }
                holdElapsedS_ += dt;
                const float reqS = static_cast<float>(cfg_.holdReviveMs) / 1000.f;
                frame_.activeHoldAction = InteractionAction::RevivePartner;
                frame_.activeHoldProgress = std::clamp(holdElapsedS_ / std::max(0.1f, reqS), 0.f, 1.f);
                if (!holdCompleted_ && holdElapsedS_ >= reqS) {
                    holdCompleted_ = true;
                    triggered = InteractionAction::RevivePartner;
                    ++stats_.actionsTriggered;
                }
            } else {
                abortHold();
                if (in.keyGivePressed && in.localMedkits > 0) {
                    frame_.consumeGive = true;
                    if (tapLimiter_.allow(nowMs)) {
                        triggered = InteractionAction::GiveMedkit;
                        ++stats_.actionsTriggered;
                    } else {
                        ++stats_.rateLimited;
                    }
                }
            }
        } else if (ctx == InteractionContext::SharedVehicle) {
            if (in.keySwapHeld) {
                frame_.consumeSwap = true;
                if (holdAction_ != InteractionAction::DriverSwap) {
                    holdAction_ = InteractionAction::DriverSwap;
                    holdElapsedS_ = 0.f;
                    holdCompleted_ = false;
                }
                holdElapsedS_ += dt;
                const float reqS = static_cast<float>(cfg_.holdSwapMs) / 1000.f;
                frame_.activeHoldAction = InteractionAction::DriverSwap;
                frame_.activeHoldProgress = std::clamp(holdElapsedS_ / std::max(0.1f, reqS), 0.f, 1.f);
                if (!holdCompleted_ && holdElapsedS_ >= reqS) {
                    holdCompleted_ = true;
                    triggered = InteractionAction::DriverSwap;
                    ++stats_.actionsTriggered;
                }
            } else {
                abortHold();
                if (in.keyGivePressed && in.localIsVehOwner) {
                    frame_.consumeGive = true;
                    if (tapLimiter_.allow(nowMs)) {
                        triggered = InteractionAction::ToggleVehLock;
                        ++stats_.actionsTriggered;
                    } else {
                        ++stats_.rateLimited;
                    }
                } else if (in.keyGreetPressed) {
                    frame_.consumeGreet = true;
                    if (tapLimiter_.allow(nowMs)) {
                        triggered = InteractionAction::VehHazardPing;
                        ++stats_.actionsTriggered;
                    } else {
                        ++stats_.rateLimited;
                    }
                }
            }
        } else if (frame_.page == 0) {
            // PedFoot Page 1: SwapLeads (hold T/Y), Greet (tap Q/A), GiveCash500 (tap G/X)
            if (in.keySwapHeld) {
                frame_.consumeSwap = true;
                if (holdAction_ != InteractionAction::SwapLeads) {
                    holdAction_ = InteractionAction::SwapLeads;
                    holdElapsedS_ = 0.f;
                    holdCompleted_ = false;
                }
                holdElapsedS_ += dt;
                const float reqS = static_cast<float>(cfg_.holdSwapMs) / 1000.f;
                frame_.activeHoldAction = InteractionAction::SwapLeads;
                frame_.activeHoldProgress = std::clamp(holdElapsedS_ / std::max(0.1f, reqS), 0.f, 1.f);
                if (!holdCompleted_ && holdElapsedS_ >= reqS) {
                    holdCompleted_ = true;
                    triggered = InteractionAction::SwapLeads;
                    ++stats_.actionsTriggered;
                }
            } else {
                abortHold();
                if (in.keyGreetPressed) {
                    frame_.consumeGreet = true;
                    if (tapLimiter_.allow(nowMs)) {
                        triggered = InteractionAction::Greet;
                        ++stats_.actionsTriggered;
                    } else {
                        ++stats_.rateLimited;
                    }
                } else if (in.keyGivePressed) {
                    frame_.consumeGive = true;
                    if (in.canAfford500) {
                        if (tapLimiter_.allow(nowMs)) {
                            triggered = InteractionAction::GiveCash500;
                            ++stats_.actionsTriggered;
                        } else {
                            ++stats_.rateLimited;
                        }
                    }
                }
            }
        } else {
            // Page 2 (PedFoot / Companion): GiveMedkit (G/A), InviteActivity (T/Y), PartnerGesture (Q)
            abortHold();
            if (in.keyGivePressed && in.localMedkits > 0) {
                frame_.consumeGive = true;
                if (tapLimiter_.allow(nowMs)) {
                    triggered = InteractionAction::GiveMedkit;
                    ++stats_.actionsTriggered;
                } else {
                    ++stats_.rateLimited;
                }
            } else if (in.keySwapHeld || in.keyAltPressed) {
                frame_.consumeSwap = true;
                if (tapLimiter_.allow(nowMs)) {
                    triggered = InteractionAction::InviteActivity;
                    ++stats_.actionsTriggered;
                } else {
                    ++stats_.rateLimited;
                }
            } else if (in.keyGreetPressed) {
                frame_.consumeGreet = true;
                if (tapLimiter_.allow(nowMs)) {
                    triggered = InteractionAction::PartnerGesture;
                    ++stats_.actionsTriggered;
                } else {
                    ++stats_.rateLimited;
                }
            }
        }
    }

    buildSlots(in, frame_.context);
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
    default: break;
    }
    return true;
}

bool InteractionContextResolver::onRemoteEvent(const InteractionEvent& ev, uint32_t /*nowMs*/,
                                               InteractionRemoteResult& out) {
    out = {};
    if (isDuplicateSeq(ev.seq)) return false;
    out.valid = true;

    switch (ev.op) {
    case InteractionOp::Greet:
        ++stats_.greetsRecv;
        out.playGreetGesture = true;
        out.greetEmoteId = ev.emoteId;
        out.greetVoiceContext = ev.param;
        out.sendAck = true;
        out.ackEvent.op = InteractionOp::Ack;
        out.ackEvent.flags = kIntFlagAccepted;
        out.ackEvent.seq = nextSeq_++;
        if (nextSeq_ == 0) nextSeq_ = 1;
        out.ackEvent.emoteId = ev.emoteId;
        out.ackEvent.param = ev.seq;
        out.ackEvent.value = 1;
        ++stats_.acksSent;
        out.noticeEn = "Your partner greeted you";
        out.noticeDe = "Dein Mitspieler hat dich gegr\xC3\xBC\xC3\x9F" "t";
        out.noticeTone = 0;
        break;

    case InteractionOp::Ack:
        ++stats_.acksRecv;
        if ((ev.flags & kIntFlagHold) != 0) {
            companionHolding_ = (ev.value != 0);
            stats_.companionHolding = companionHolding_;
        }
        break;

    case InteractionOp::CompanionHold:
        ++stats_.companionHoldsRecv;
        companionHolding_ = (ev.flags & kIntFlagHold) != 0;
        stats_.companionHolding = companionHolding_;
        out.companionHoldChanged = true;
        out.companionHoldValue = companionHolding_;
        out.sendAck = true;
        out.ackEvent.op = InteractionOp::Ack;
        out.ackEvent.flags = static_cast<uint8_t>(kIntFlagAccepted | kIntFlagHold);
        out.ackEvent.seq = nextSeq_++;
        if (nextSeq_ == 0) nextSeq_ = 1;
        out.ackEvent.emoteId = 0;
        out.ackEvent.param = ev.seq;
        out.ackEvent.value = companionHolding_ ? 1u : 0u;
        ++stats_.acksSent;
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
        } else {
            out.noticeEn = "Partner interacted with you";
            out.noticeDe = "Partner hat mit dir interagiert";
            out.noticeTone = 0;
        }
        break;

    default:
        out.valid = false;
        return false;
    }
    return true;
}

}  // namespace luzlink
