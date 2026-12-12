// LuzLink plugin: the ghost (milestone M1). Your own movement, sent through the whole network path (wire format,
// a pretend line with lag, jitter and loss, buffer, playout) and played back on a puppet of the other lead, some
// seconds behind you. Tests everything a second player would see, without a second player.
//
// Or a recording: Shift+F9 records your ride to mods\Luz\LuzLink\ghost-<time>.lzlg, Shift+F10 plays the newest one
// back where it happened.
#pragma once
#include <cstdint>
#include <string>

#include "game.h"
#include "luzlink/interp.h"
#include "luzlink/recording.h"
#include "luzlink/simnet.h"

namespace luzlink {

class Ghost {
public:
    enum class Source : uint8_t { Off, Live, File };

    void load(const std::wstring& home);  // settings\LuzLink.ini, the recordings folder
    void tick();                          // every frame, script fiber

    // Key actions (from tick, queued by the keyboard handler).
    void toggleLive();
    void togglePlayback();
    void toggleRecording();
    void cycleMode();
    void cycleNet();

    struct Status {
        Source source;
        game::PuppetMode mode;
        const NetProfile* net;
        Sample sample;
        size_t buffered;
        float error;
        uint32_t lost, sent;
        bool recording;
        uint32_t recordedMs;
        uint32_t followMs;
        const char* puppetName;
        bool puppetAlive;
        Vec3 puppetPos;
        std::string message;  // the last thing worth telling, for a few seconds
        uint32_t messageAt;
    };
    const Status& status() const { return status_; }

private:
    void start(Source s);
    void stop();
    void say(const std::string& text);
    void sendLocal(uint32_t now);
    void feedFile(uint32_t now);
    void receive(uint32_t now);
    void draw(uint32_t now);

    std::wstring dir_, ini_;
    Source source_ = Source::Off;
    game::PuppetMode mode_ = game::PuppetMode::Velocity;
    int net_ = 2;
    uint32_t followMs_ = 2000;  // how far behind you the live ghost walks
    uint32_t sendEveryMs_ = 33;

    game::LocalReader reader_;
    game::Puppet puppet_;
    SimNet line_;
    StateBuffer<PedState> peds_;
    StateBuffer<VehicleState> vehicles_;
    Playout playout_;
    uint32_t nextSend_ = 0;

    bool recording_ = false;
    Recording rec_;
    uint32_t recStart_ = 0;

    Recording file_;
    size_t fileNext_ = 0;
    uint32_t fileStartLocal_ = 0, fileStartNow_ = 0;

    bool wantSpawn_ = false;
    Status status_{};
};

}  // namespace luzlink
