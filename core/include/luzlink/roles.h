// LuzLink core: who plays Jason, who plays Lucia (S1.5, docs/rollen.md). Pure rules and the swap handshake, tested
// offline; the plugin turns the decisions into the game (game::Lead, S2.1).
//
// - The host stays whom it plays. The guest is the other lead (joining as Jason into Jason's world makes you Lucia).
// - Nobody switches alone during a session: the plugin puts a player back on their lead.
// - A swap needs both: each asks (holds the key beside the other) within kAskMs. The host decides and sends Go; both
//   then take the other lead at once.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace luzlink {

enum class Lead : uint8_t { None = 0, Lucia = 1, Jason = 2 };

constexpr uint64_t kLuciaModel = 0x6B13B6B43F959856ull;  // player_story000_00 (T01)
constexpr uint64_t kJasonModel = 0xFBF1DAE41545B75Dull;  // player_story000_01 (T01)

Lead leadOfModel(uint64_t model);
uint64_t modelOfLead(Lead l);
Lead otherLead(Lead l);
const char* leadText(Lead l, bool german);

// Over the channel (Ev::Role).
struct RoleEvent {
    enum class Kind : uint8_t { Assign = 1, Ask = 2, Cancel = 3, Go = 4 } kind = Kind::Assign;
    Lead host = Lead::None, guest = Lead::None;  // Assign, Go: who is who from now on
    uint32_t serial = 0;                         // Go: counts up, so a late one is not done twice
};
std::vector<uint8_t> encodeEvent(const RoleEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, RoleEvent& out);

class Roles {
public:
    static constexpr uint32_t kAskMs = 20000;  // an ask waits this long for the other's

    struct Action {
        enum class Kind : uint8_t { Send, Become, Say } kind;
        RoleEvent event;  // Send
        Lead lead = Lead::None;  // Become
        std::string text;        // Say (English; the plugin may say it in German)
    };

    // A connection stands. The host passes the lead it plays now; the guest passes None (it waits for Assign).
    void start(bool host, Lead mine, uint32_t now);
    void stop();
    // The player asks to swap (held the key beside the other), or takes it back.
    void ask(uint32_t now);
    void cancel(uint32_t now);
    void onEvent(const RoleEvent& e, uint32_t now);
    void tick(uint32_t now);
    std::vector<Action>& actions() { return actions_; }

    bool active() const { return active_; }
    Lead mine() const { return mine_; }
    Lead theirs() const { return theirs_; }
    bool asked() const { return myAsk_ != 0; }       // mine is waiting for theirs
    bool peerAsked() const { return peerAsk_ != 0; }  // theirs is waiting for mine
    uint32_t askLeftMs(uint32_t now) const;           // how long the open ask still waits (0: none)
    uint32_t swaps() const { return serial_; }

private:
    void go(uint32_t now);
    void send(RoleEvent::Kind k);
    bool host_ = false, active_ = false;
    Lead mine_ = Lead::None, theirs_ = Lead::None;
    uint32_t myAsk_ = 0, peerAsk_ = 0;  // when asked (0: not), on this side's clock
    uint32_t serial_ = 0;
    std::vector<Action> actions_;
};

}  // namespace luzlink
