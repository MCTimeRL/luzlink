// LuzLink core: thrown and launched projectiles seen by both players (S5.4, docs/kampf.md).
//
// The thrower's game owns the projectile: it alone decides where it flies and when it blows up, and sends the blast
// as an S3.7 Explosion. The partner only sees a harmless prop flying the same way. Events travel reliably on
// Ev::ProjectileExplosion (18) with the sub-tags 5 (start) and 6 (update/end) that S3.7 reserved for S5.4.
// Pure core without game headers: tested offline in tests/coretest.cpp.
#pragma once
#include <cstdint>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/explosions.h"
#include "luzlink/state.h"
#include "luzlink/weapons.h"

namespace luzlink {

enum class ThrowKind : uint8_t {
    Lob = 1,     // thrown by hand or grenade launcher: falls
    Rocket = 2,  // flies straight
};
// The arc a weapon's projectile takes.
ThrowKind throwKindFor(uint32_t weapon);
// The speed assumed when the projectile itself was never seen (m/s).
float throwSpeedGuess(uint32_t weapon);

enum class ThrowState : uint8_t {
    Moving = 0,    // a correction of position and velocity
    Rest = 1,      // lies still (sticky bomb): the prop stays
    Exploded = 2,  // gone in a blast: remove the prop (the blast itself travels as S3.7)
    Gone = 3,      // gone without one: remove
};

struct ThrowEvent {
    ExplosionSubKind sub = ExplosionSubKind::ThrowStart;  // ThrowStart, or ThrowCancel carrying a ThrowState
    uint16_t throwId = 0;                                 // non-zero, per sender
    uint32_t timeMs = 0;                                  // sender clock
    // ThrowStart only:
    uint32_t weapon = 0;
    uint64_t model = 0;  // the projectile's model, 0 unknown
    ThrowKind kind = ThrowKind::Lob;
    bool estimated = false;  // the projectile was not seen: origin and velocity are guesses, no updates follow
    // sub 6 only:
    ThrowState state = ThrowState::Moving;
    // both:
    Vec3 pos{};
    Vec3 velocity{};  // m/s, |component| <= kMaxThrowSpeed
    bool operator==(const ThrowEvent&) const = default;
};
constexpr float kMaxThrowSpeed = 320.f;

std::vector<uint8_t> encodeEvent(const ThrowEvent& e);
// False for anything else, the S3.7 sub-tags included.
bool decodeEvent(const std::vector<uint8_t>& message, ThrowEvent& out);

// The sender's side: follows the projectiles the game reports for the local player and turns them into events.
class ThrowSender {
public:
    static constexpr size_t kMaxTracked = 8;
    static constexpr uint32_t kUpdateMs = 200;       // position corrections while moving
    static constexpr uint32_t kRestAfterMs = 400;    // still this long = at rest
    static constexpr float kRestStep = 0.05f;        // moved less than this between samples = still
    static constexpr float kWakeDistance = 0.25f;    // a resting one that moved this far is moving again
    static constexpr uint32_t kEstimateAfterMs = 300;  // a shot without a projectile after this long is guessed
    static constexpr uint32_t kMaxUpdatesPerSec = 16;  // corrections only; starts and ends always go

    // A projectile the game reports this tick (new or already followed). Returns true when it is new.
    bool observe(int handle, uint32_t weapon, uint64_t model, Vec3 pos, uint32_t now);
    // A thrown or launched weapon was fired (the shot counter): guessed later unless a projectile shows up.
    void shot(uint32_t weapon, Vec3 origin, Vec3 direction, uint32_t now);
    // Where a followed projectile is now.
    void update(int handle, Vec3 pos, uint32_t now, std::vector<ThrowEvent>& out);
    // A followed projectile is gone; EXPLODED when a blast was found where it last was.
    void gone(int handle, bool exploded, uint32_t now, std::vector<ThrowEvent>& out);
    // Emits the guesses whose time has come.
    void tick(uint32_t now, std::vector<ThrowEvent>& out);

    std::vector<int> handles() const;
    bool lastPosition(int handle, Vec3& out) const;
    uint32_t weaponOf(int handle) const;
    size_t active() const { return tracks_.size(); }
    // Something of ours is in flight, or was until a moment ago: the S3.7 scanner must not send its own guess of
    // where such a blast was (docs/kampf.md §4).
    bool blastClaimed(uint32_t now) const;
    void reset();

private:
    struct Track {
        int handle = 0;
        uint16_t id = 0;
        uint32_t weapon = 0;
        uint64_t model = 0;
        Vec3 pos{}, vel{};
        Vec3 restPos{};
        uint32_t at = 0, born = 0, lastSent = 0, stillSince = 0;
        bool started = false;  // ThrowStart sent
        bool resting = false;
    };
    struct Guess {
        uint32_t weapon = 0;
        Vec3 origin{}, direction{};
        uint32_t at = 0;
    };

    Track* find(int handle);
    const Track* find(int handle) const;
    uint16_t nextId();
    ThrowEvent startEvent(const Track& t, uint32_t now) const;
    ThrowEvent stateEvent(const Track& t, ThrowState s, uint32_t now) const;
    bool allowUpdate(uint32_t now);

    std::vector<Track> tracks_;
    std::vector<Guess> guesses_;
    std::vector<uint32_t> updates_;  // times of the last second's corrections
    uint32_t claimUntil_ = 0;
    bool claimed_ = false;
    uint16_t id_ = 0;
};

// The receiver's side: where every projectile of the partner is right now.
class ThrowReceiver {
public:
    static constexpr size_t kMaxRemote = 8;
    static constexpr float kMaxExtrapolate = 0.5f;           // s past the last correction
    static constexpr uint32_t kSilentMs = 4000;              // no correction this long: lost, remove
    static constexpr uint32_t kGuessFlightMs = 2500;         // life of an estimated one
    static constexpr uint32_t kRestLifeMs = 10 * 60 * 1000;  // a sticky bomb left behind

    struct Item {
        uint16_t throwId = 0;
        uint32_t weapon = 0;
        uint64_t model = 0;
        ThrowKind kind = ThrowKind::Lob;
        bool estimated = false, resting = false;
        Vec3 pos{}, velocity{};
        uint32_t anchorAt = 0;  // receiver clock of pos/velocity
    };

    bool onEvent(const ThrowEvent& e, uint32_t now);
    void tick(uint32_t now);
    const std::vector<Item>& items() const { return items_; }
    static Vec3 positionAt(const Item& it, uint32_t now);
    void reset() { items_.clear(); }

private:
    std::vector<Item> items_;
};

}  // namespace luzlink
