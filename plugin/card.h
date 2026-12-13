// LuzLink plugin: the co-op card (F4) in the Luz design (luzui, as Luz on F3 and LuzMenu on F2), and while it is
// closed the status pill and the name tag over the partner. Tabs: Session (host, join, fly to the partner, leave,
// your addresses), Connection (state, ping, loss, rates, encryption, safety code, the channel test), Settings (name,
// port, what shows). One Luz card at a time (CardLock 3).
//
// Runs on luzui's render thread. It never calls the game: it reads the fiber's View and pushes Commands (view.h).
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <vector>

#include "ui/cardlock.h"
#include "ui/kit.h"
#include "ui/overlay.h"
#include "view.h"

namespace luzlink {

class Card final : public luz::ui::Painter {
public:
    // HOME: mods\Luz (the Luz look is read from settings\Luz.ini there).
    Card(std::wstring home, Bridge* bridge);

    // Any thread.
    void toggle();
    void close() { want_ = false, bridge_->open = false; }
    // A key while open: VK, the character it types (0 none), Ctrl held.
    void key(uint32_t vk, wchar_t ch, bool ctrl);

    bool active() override;
    void tick(double t) override;
    void paint(luz::ui::Gfx& g, float w, float h, double t) override;
    void onDeviceLost() override { kit_.drop(); }

private:
    enum class K : uint8_t {
        Header, Host, Join, Last, Fly, Leave, Address, Status, Partner, Ping, Loss, Rate, Events, Crypto, Code,
        Probe, Name, Port, Panel, Tags, Compat, Roles, Swap, Resume, Pace, Upload,
        DiagSync, DiagPuppet, DiagCheck, DiagStates, DiagEvents, DiagPerf, DiagAppearance, DiagNetLog, DiagSave, DiagSimLine,
        Body, RestoreBody, Vitals, HandsUp
    };
    struct Row {
        K k;
        std::wstring label, help;
        std::string data;  // Address: the address with port
        std::string kind;  // Address: LAN, Tailscale …
    };
    struct Key {
        uint32_t vk;
        wchar_t ch;
        bool ctrl;
    };

    std::wstring tr(const wchar_t* en, const wchar_t* de) const { return de_ ? de : en; }
    std::vector<Row> rows() const;
    bool selectable(const Row& r) const { return r.k != K::Header; }
    bool textRow(K k) const { return k == K::Join || k == K::Name || k == K::Port; }
    std::string* field(K k);
    void onKey(const Key& k, double t);
    void moveSel(int dir);
    void activate(const Row& r, double t);
    void say(const std::wstring& text, luz::ui::Tone tone, double t);
    std::wstring stateText() const;
    std::wstring refusalText() const;  // why the host said no, in a sentence (S1.3)
    const Check* checkOf(const Row& r) const;
    D2D1_COLOR_F fitColor(Fit f) const;
    D2D1_COLOR_F syncColor(SyncLevel l) const;
    D2D1_COLOR_F vitalHealthColor(const VitalsState& v) const;
    D2D1_COLOR_F stateColor() const;
    std::wstring rowValue(const Row& r) const;

    void paintCard(luz::ui::Gfx& g, float w, float h, double t, double dt);
    void paintStatus(luz::ui::Gfx& g, const luz::ui::Card& c);
    void paintField(luz::ui::Gfx& g, float right, float cy, const std::string& text, const std::wstring& empty,
                    bool chosen, bool hl, double t);
    void paintBar(luz::ui::Gfx& g, float right, float cy, float w, float v, D2D1_COLOR_F fill, bool hl);
    void paintHud(luz::ui::Gfx& g, float w, float h, double t, float alpha);

    std::wstring home_;
    Bridge* bridge_;
    bool de_ = false;

    // Between threads.
    std::atomic<bool> want_{false}, hud_{false};
    std::mutex keysLock_;
    std::vector<Key> keys_;

    // Render thread.
    View view_;
    luz::ui::Kit kit_;
    luz::ui::CardLock lock_{3};
    luz::ui::ListMotion list_;
    bool isOpen_ = false;
    float amount_ = 0, hudShown_ = 0;
    double openedAt_ = 0, last_ = 0, pageAt_ = -10, statusAt_ = -10, nextLook_ = 0;
    int pageDir_ = 1;
    int tab_ = 0, sel_ = 1;
    std::string join_, name_, port_;
    bool nameDirty_ = false, portDirty_ = false;
    std::wstring status_;
    luz::ui::Tone statusTone_ = luz::ui::Tone::Info;
    unsigned long long lookTime_ = 0;
};

}  // namespace luzlink
