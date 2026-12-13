// Pre-connect save reminder, Jason/Lucia story-switch readiness gate, experimental unlock & handshake tests.
#include "luzlink/preflight.h"

static void testPreflight() {
    // 1. First connect in a game session prompts once, preserves target, and subsequent connects proceed immediately.
    {
        PreflightGate g;
        PreflightConfig cfg;
        cfg.warnBeforeFirstConnect = true;
        g.configure(cfg);
        g.resetSession();
        g.observeProtagonistSwitch(true, true);

        CHECK(g.switchState() == SwitchUnlockState::Unlocked);
        CHECK(g.canProceed());
        CHECK(!g.forceSpawnedPuppet());
        CHECK(g.localCoopFlags() == (kCoopFlagPresent | kCoopFlagSwitchUnlocked));

        PendingConnect imm{};
        CHECK(!g.requestConnect(PendingConnectKind::Join, "LZ-TEST-CODE", imm));
        CHECK(g.gateOpen());
        CHECK(!g.sessionConfirmed());

        PendingConnect out{};
        CHECK(g.confirmAndProceed(out));
        CHECK(out.kind == PendingConnectKind::Join);
        CHECK(out.target == "LZ-TEST-CODE");
        CHECK(!g.gateOpen());
        CHECK(g.sessionConfirmed());

        // Second connect in the same session skips prompt immediately.
        CHECK(g.requestConnect(PendingConnectKind::Host, "", imm));
        CHECK(imm.kind == PendingConnectKind::Host);
        CHECK(!g.gateOpen());
    }

    // 2. Story switch locked blocks even when warnBeforeFirstConnect=false until experimental unlock is enabled.
    {
        PreflightGate g;
        PreflightConfig cfg;
        cfg.warnBeforeFirstConnect = false;
        g.configure(cfg);
        g.resetSession();
        g.observeProtagonistSwitch(true, false);

        CHECK(g.switchState() == SwitchUnlockState::Locked);
        CHECK(!g.canProceed());
        CHECK(!g.forceSpawnedPuppet());

        PendingConnect imm{};
        CHECK(!g.requestConnect(PendingConnectKind::Host, "", imm));
        CHECK(g.gateOpen());

        PendingConnect out{};
        CHECK(!g.confirmAndProceed(out));  // still blocked while locked!
        CHECK(g.gateOpen());

        // Tier 1: Safe experimental bypass requests mandatory backup & forces safe T32 spawned puppet.
        CHECK(g.setExperimentalUnlock(true, false));
        CHECK(g.switchState() == SwitchUnlockState::ExperimentalBypass);
        CHECK(g.canProceed());
        CHECK(g.forceSpawnedPuppet());
        CHECK(g.localCoopFlags() == (kCoopFlagPresent | kCoopFlagExperimentalUnlock));

        g.noteBackupResult(true, "18:05:12");
        CHECK(g.snapshot().backupDoneThisSession);
        CHECK(g.snapshot().lastBackupStamp == "18:05:12");

        // Tier 2: Expert RAM switch flag (backup already done this session -> returns false).
        CHECK(!g.setExperimentalUnlock(true, true));
        CHECK(g.switchState() == SwitchUnlockState::ExperimentalRamFlag);
        CHECK(g.forceSpawnedPuppet());
        CHECK((g.localCoopFlags() & kCoopFlagRamSwitchFlag) != 0);

        // Now confirmation proceeds cleanly.
        CHECK(g.confirmAndProceed(out));
        CHECK(out.kind == PendingConnectKind::Host);
        CHECK(!g.gateOpen());

        // Cancel clears pending state cleanly.
        cfg.warnBeforeFirstConnect = true;
        g.configure(cfg);
        g.resetSession();
        CHECK(!g.requestConnect(PendingConnectKind::DiscordPrepareInvite, "", imm));
        CHECK(g.gateOpen());
        g.cancelGate();
        CHECK(!g.gateOpen());
        CHECK(g.snapshot().pendingKind == PendingConnectKind::None);
    }

    // 3. Backward-compatible Ev::Profile coopFlags wire codec + Check::Kind::Readiness comparison.
    {
        ProfileEvent tx{"Jason", 0xFBF1DAE41545B75Dull, kLinkVersion, true, {{"LuzLink", "0.16.2"}},
                        static_cast<uint8_t>(kCoopFlagPresent | kCoopFlagExperimentalUnlock)};
        const auto wire = encodeEvent(tx);
        ProfileEvent rx{};
        CHECK(decodeEvent(wire, rx));
        CHECK(rx.name == "Jason");
        CHECK(rx.haveMods && rx.mods.size() == 1u);
        CHECK(rx.coopFlags == (kCoopFlagPresent | kCoopFlagExperimentalUnlock));

        // Legacy packet without trailing coopFlags byte still decodes cleanly with coopFlags == 0.
        ProfileEvent legacy{"Lucia", 0x6B13B6B43F959856ull, kLinkVersion, true, {{"LuzLink", "0.16.2"}}, 0};
        const auto legacyWire = encodeEvent(legacy);
        ProfileEvent legacyRx{};
        CHECK(decodeEvent(legacyWire, legacyRx));
        CHECK(legacyRx.coopFlags == 0);

        // Compatibility checks.
        std::vector<Check> sameChecks;
        const uint8_t natural = kCoopFlagPresent | kCoopFlagSwitchUnlocked;
        appendReadinessCheck(sameChecks, natural, natural);
        CHECK(sameChecks.size() == 1u && sameChecks[0].kind == Check::Kind::Readiness &&
              sameChecks[0].fit == Fit::Same);

        std::vector<Check> warnChecks;
        appendReadinessCheck(warnChecks, natural, kCoopFlagPresent | kCoopFlagExperimentalUnlock);
        CHECK(warnChecks.size() == 1u && warnChecks[0].fit == Fit::Warn && !warnChecks[0].diff.empty());

        std::vector<Check> unkChecks;
        appendReadinessCheck(unkChecks, 0, 0);
        CHECK(unkChecks.size() == 1u && unkChecks[0].fit == Fit::Unknown);
    }
}
