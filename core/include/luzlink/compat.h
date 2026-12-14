// LuzLink core: do two players fit together? (S1.3, docs/handshake.md). Pure rules, tested offline: what blocks a
// connection (the host refuses) and what is only shown (the connection stands, the card warns).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/link.h"

namespace luzlink {

// LuzLink's own version, major << 16 | minor << 8 | patch, as LuzHook writes its own.
constexpr uint32_t kLinkVersion = 0x001301;  // 0.19.1: S1.11 Rooms & Friends Online, 5-tab F4 card, EntitySync 512/police combat, S14 V2, S15 PhoneTrade & LuzHook cash/outfit hardening (requires 0.19.x on both PCs)

std::string versionText(uint32_t v);  // "0.7.0"; "?" for 0

struct ModInfo {
    std::string name, version;
};

enum class Fit : uint8_t { Same, Warn, Block, Unknown };

// One line of the comparison (the card shows one per kind).
struct Check {
    enum class Kind : uint8_t { Game, Link, Hook, Leads, Mods, Story, Readiness };
    Kind kind;
    Fit fit;
    std::string mine, theirs;      // as shown: "0.7.0", "Jason", "4 mods"
    std::vector<std::string> diff;  // mods: one line each ("World Smith 1.2 / missing")
};

// Before the keys: what the host refuses. Refusal::None when the guest may join.
Link::Refusal admit(const PeerInfo& host, const PeerInfo& guest);

// After connecting: everything compared. MODEL 0 (unknown lead) is never a conflict; mod lists only once both came.
std::vector<Check> compare(const PeerInfo& me, const PeerInfo& peer, const std::vector<ModInfo>& myMods,
                           const std::vector<ModInfo>& peerMods, bool haveMods, const char* (*leadName)(uint64_t));

// S1.3* / S8.1*: appends a non-blocking Story-progress compatibility check derived from StoryDigest (Sub-Op 24).
void appendStoryCheck(std::vector<Check>& checks, bool known, bool match, uint64_t myDigest, uint64_t peerDigest,
                      bool guest);

// Appends a non-blocking Jason/Lucia story-switch readiness check exchanged via Ev::Profile::coopFlags.
void appendReadinessCheck(std::vector<Check>& checks, uint8_t myCoopFlags, uint8_t peerCoopFlags);

Fit worst(const std::vector<Check>& checks);

}  // namespace luzlink
