// LuzLink plugin (S14): target-focus detection (PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY + close unarmed gaze),
// optional vanilla TAUNT suppression (_MODIFY_PLAYER_UI_PROMPT_FOR_PED), verified _UI_PROMPT_* bridge with guaranteed
// _UI_PROMPT_DELETE cleanup (leave / context switch / onScriptGone), and action dispatch into Ghost subsystems.
// Script fiber only for all native calls!
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "game.h"
#include "luzlink/interaction.h"

namespace luzlink {

struct InteractionKeyState {
    InputKind inputKind = InputKind::Keyboard;
    bool swapHeld = false;
    bool reviveHeld = false;
    bool greetPressed = false;
    bool givePressed = false;
    bool pagePressed = false;
    bool companionPressed = false;
    bool altPressed = false;
    bool ltHeld = false;
    bool nativeSlot0Pressed = false;  // Gamepad (A) while native TALK/TAUNT menu is active
    bool nativeSlot1Pressed = false;  // Gamepad (X) while native TALK/TAUNT menu is active
};

struct InteractionTickOutput {
    InteractionAction triggeredAction = InteractionAction::None;
    std::vector<InteractionEvent> outgoingEvents;
};

class InteractionPlugin {
public:
    void load(const std::wstring& iniPath, bool german);
    void reset();
    void onLeave();

    // Guaranteed cleanup of every live _UI_PROMPT_* handle (safe from fiber exit & onScriptGone / Einfg).
    static void deleteAllPromptsSafe();

    // Settings persistence ([interaction] in LuzLink.ini).
    void setEnabled(bool on);
    void setStyle(InteractionStyle st);
    void setHideVanillaTaunt(bool on);
    void setKeepPillFallback(bool on);
    void setMaxRangeM(float m);
    void setVehicleContext(bool on);
    void setCompanionOrders(bool on);
    void setCoupleActions(bool on);
    void setHoldSwapMs(uint32_t ms);
    void setHoldReviveMs(uint32_t ms);

    const InteractionConfig& config() const { return resolver_.config(); }
    const InteractionFrame& frame() const { return resolver_.frame(); }
    const InteractionStats& stats() const { return resolver_.stats(); }
    bool companionHolding() const { return resolver_.companionHolding(); }
    bool holdingHands() const { return resolver_.holdingHands(); }
    void setHoldingHands(bool on) { resolver_.setHoldingHands(on); }
    bool kissing(uint32_t nowMs) const { return resolver_.kissing(nowMs); }
    void startKissWindow(uint32_t nowMs) { resolver_.startKissWindow(nowMs); }
    bool takeHoldHandsAutoBroken() { return resolver_.takeHoldHandsAutoBroken(); }

    // Script-fiber tick: polls native target entity, suppresses vanilla TALK/TAUNT on puppet, resolves context & actions.
    InteractionTickOutput tick(const InteractionInput& baseIn, const InteractionKeyState& keys, Entity puppetPed,
                               Vec3 puppetPos, uint32_t nowMs);

    // Build an outgoing Ev::Interaction (32) event (e.g. Greet, CompanionHold, ActionHint).
    bool makeOutgoing(InteractionOp op, uint8_t flags, uint8_t emoteId, uint32_t param, uint16_t value, uint32_t nowMs,
                      InteractionEvent& out);

    // Handle an incoming Ev::Interaction (32) event on the script fiber.
    bool onRemoteEvent(const InteractionEvent& ev, uint32_t nowMs, InteractionRemoteResult& out);
    void noteBadPacket() { resolver_.noteBadPacket(); }

private:
    bool queryNativeTarget(int playerId, Entity puppetPed) const;
    void applyVanillaPromptOverride(int playerId, Entity puppetPed, bool focused, bool hide);
    void restoreGlobalSuppressedPrompts(int playerId);
    void syncNativePrompts(Entity puppetPed, InteractionContext ctx, bool nativeUiActive);
    void pollNativePromptTriggers(InteractionTickOutput& out, uint32_t nowMs);
    void applyTriggeredSideEffects(InteractionAction act, uint32_t nowMs);

    std::wstring ini_;
    InteractionContextResolver resolver_;

    // Tracked vanilla TALK/TAUNT suppression state so we always restore cleanly on focus loss / leave / Einfg.
    bool tauntHidden_ = false;
    bool vanillaSuppressedActive_ = false;
    uint32_t silenceVanillaSpeechUntilMs_ = 0;
    uint32_t lastNativeTapMs_ = 0;
    Entity tauntPed_{};
    std::vector<uint32_t> pedSuppressedHashes_;
    std::vector<uint32_t> globalSuppressedHashes_;

    // Tracked native _UI_PROMPT_* handles (re-synced whenever variable slots or target entity change).
    InteractionContext promptCtx_ = InteractionContext::None;
    uint64_t promptSig_ = 0;
    Entity promptEntity_{};
    bool dumpedPromptsOnce_ = false;
    struct NativePromptSlot {
        int handle = 0;
        InteractionAction action = InteractionAction::None;
        bool isHold = false;
    };
    std::array<NativePromptSlot, kInteractionMaxSlotsPerPage> prompts_{};
};

}  // namespace luzlink
