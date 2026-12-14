// LuzLink core: the events that travel over the reliable channel (Msg::Event, docs/kanal.md §5). Each arrives exactly
// once and in order. Decoding is bounds-checked like every wire message.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/compat.h"
#include "luzlink/state.h"
#include "luzlink/wire.h"

namespace luzlink {

enum class Ev : uint8_t {
    Entity = 11,    // S3.1 lifecycle and ownership
    Speech = 12,    // S2.8: the sender's figure said something (the game's speech context): the puppet says it too
    Profile = 1,    // who the sender is: name, lead, version
    World = 2,      // the host's world changed (weather): WorldState
    Probe = 3,      // the channel test: please echo
    ProbeEcho = 4,  // the echo
    Comms = 22,     // S10: text chat, shared map waypoint, (reserved) 3D ping (comms.h)
    Notice = 5,     // a short message for the other player's feed
    Role = 6,       // who plays whom, and the swap (roles.h)
    Pause = 7,      // the sender's game stopped running scripts (pause menu, loading) or runs again (S1.7)
    Motion = 8,     // timestamped action boundary, same sample as the state stream
    Animation = 10, // S2.4 start, replacement or stop
    SyncCheck = 9,  // periodic state check for desync detection (diag.h, S1.9 + S12.6 base)
    Vitals = 13,    // S2.7 critical vital transitions: initial, died, respawned, armour broken (vitals.h)
    Appearance = 14,          // S2.6: outfit hash, equipped kits and dirt/wetness/sweat/blood (appearance.h)
    Damage = 15,              // S5.6/S5.7/S5.9: authoritative hits, NPC death confirmation & friendly fire (damage.h)
    Downed = 16,              // S5.8: downed/bleedout state, partner revive & co-op respawn (downed.h)
    VehicleAction = 17,       // S4.2/S4.3 (and S4.5/S4.6 reserved): passenger seat claim/release & driver swap (vehicles.h)
    ProjectileExplosion = 18, // S3.7 (and S5.4 reserved): authoritative explosions & TTL fires (explosions.h)
    Melee = 19,               // S5.5: melee strikes, shoves & stealth/melee takedowns (damage.h)
    Wanted = 20,              // S3.4: realistic proximity-based co-op wanted sync & crime reports (wanted.h)
    WorldProp = 21,           // S3.5/S3.6: door overrides/snapshots, pickup claim/grant & broken props (worldprops.h)
    Robbery = 23,             // S6.1/S6.3/S6.4/S6.5: store robberies, hostages, loot splits & hideout escape (robbery.h)
    Economy = 24,             // S7.1/S7.6/S7.7: cash transfers/grants, guest profile digest, properties/garages & inventory items (economy.h)
    Presence = 25,            // S9.2/S9.3/S9.5: interior portal transitions, parallel side activities & invites (presence.h)
    Resync = 26,              // S12.6: targeted desync self-healing (resync.h)
    SaveTransfer = 27,        // S8.1 isolated story slot
    MissionState = 28,        // S8.2/S8.8/S8.9/S8.10: host mission start/heartbeat/end, invite, objectives & save checkpoint (mission.h)
    Dialogue = 29,            // S8.6: mission/story dialogues, subtitles, phone calls & speech replay (dialogue.h)
    Cutscene = 30,            // S8.5 handoff / S8.7 scenes
    WorldState = 31,          // S3.9: host-to-guest runtime world state: IPLs, interior entity sets & story digest (worldstate.h)
    Interaction = 32,         // S14: target-focus interactions (Greet, Ack, CompanionHold, ActionHint; interaction.h)
    MapUi = 33,               // S16: dual waypoints, passenger nav, follow notify & pause-map UI (mapui.h)
    PhoneTrade = 34,          // S15: smartphone BuckMe/cash/weapon/ammo escrow trade bridge (phonetrade.h)
    Friend = 35,              // S1.11: friend list hello & the shared room secret (room.h)
};

struct ProfileEvent {
    std::string name;
    uint64_t model = 0;
    uint32_t version = 0;  // LuzLink's, major << 16 | minor << 8 | patch
    bool haveMods = false;  // false: an older LuzLink, which sends no list
    std::vector<ModInfo> mods;  // every switched-on mod, name and version (compat.h compares them)
    uint8_t coopFlags = 0;  // optional trailing readiness byte (kCoopFlag*, 0 = older peer / unknown)
};

// The channel test: COUNT probes of one run, each with an index; the last carries a large blob.
struct ProbeEvent {
    uint32_t run = 0, index = 0, count = 0;
    std::vector<uint8_t> blob;
};

struct NoticeEvent {
    std::string text;
};

struct MotionEvent { PedState ped; };
std::vector<uint8_t> encodeEvent(const MotionEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, MotionEvent& out);

struct PauseEvent {
    bool paused = false;
};

// S2.8: a line the sender's figure spoke, as the game's speech context hash (_GET_LAST_PLAYED_SPEECH_FOR_PED /
// _GET_PLAYING_SPEECH_CONTEXT) plus optional ped voice hash (GET_AMBIENT_VOICE_NAME_HASH). The puppet speaks the
// same context using that voice hash (falling back to its own voice when 0).
struct SpeechEvent {
    uint32_t context = 0;
    uint32_t timeMs = 0;  // the sender's clock: a line older than 2 s when it arrives is not said any more
    uint32_t voiceHash = 0;
};
std::vector<uint8_t> encodeEvent(const SpeechEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, SpeechEvent& out);

std::vector<uint8_t> encodeEvent(const ProfileEvent& e);
std::vector<uint8_t> encodeEvent(const WorldState& e);
std::vector<uint8_t> encodeEvent(const ProbeEvent& e, bool echo);
std::vector<uint8_t> encodeEvent(const NoticeEvent& e);
std::vector<uint8_t> encodeEvent(const PauseEvent& e);

// The event's kind (0 when it is no event), then the decoders for each.
uint8_t eventKind(const std::vector<uint8_t>& message);
bool decodeEvent(const std::vector<uint8_t>& message, ProfileEvent& out);
bool decodeEvent(const std::vector<uint8_t>& message, WorldState& out);
bool decodeEvent(const std::vector<uint8_t>& message, ProbeEvent& out);
bool decodeEvent(const std::vector<uint8_t>& message, NoticeEvent& out);
bool decodeEvent(const std::vector<uint8_t>& message, PauseEvent& out);

// The blob of probe I in a test run: a pattern the receiver can check byte for byte.
std::vector<uint8_t> probeBlob(uint32_t run, size_t size);

}  // namespace luzlink
