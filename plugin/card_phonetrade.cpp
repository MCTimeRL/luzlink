// LuzLink card (S15): In-Game Smartphone Homescreen Tiles (LuzLink + LuzMenu), Native BuckMe Co-op Quick Banner,
// and full 3-Tab luzui Smartphone App (BuckMe Co-op, Waffen & Munition, Partner & Menüs).
// HARD RULE: Runs strictly on luzui's D2D1 render thread — ZERO game natives, ZERO VirtualQuery!
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "card.h"
#include "ui/feed.h"
#include "ui/style.h"
#include "viewport_proj.h"

namespace luzlink {

using namespace luz::ui;

namespace {

constexpr uint32_t kPresetAmounts[] = {100u, 500u, 1000u, 5000u, 10000u, 25000u, 50000u};
constexpr int kPresetAmountCount = static_cast<int>(sizeof(kPresetAmounts) / sizeof(kPresetAmounts[0]));

struct NotePreset {
    const char* en;
    const char* de;
};
constexpr NotePreset kNotePresets[] = {
    {"", ""},
    {"Heist cut", "Beute-Anteil"},
    {"Weapon cash", "Waffen-Geld"},
    {"Repair & mods", "Werkstatt & Tuning"},
    {"Backup funds", "Notgroschen"},
};
constexpr int kNotePresetCount = static_cast<int>(sizeof(kNotePresets) / sizeof(kNotePresets[0]));

bool ptInRect(float x, float y, const D2D1_RECT_F& r) {
    return r.right > r.left && r.bottom > r.top && x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

std::wstring fmtUsdW(int64_t amount, bool de) {
    const bool neg = amount < 0;
    const uint64_t v = static_cast<uint64_t>(neg ? -amount : amount);
    const std::wstring raw = std::to_wstring(v);
    std::wstring out;
    int grp = 0;
    for (auto it = raw.rbegin(); it != raw.rend(); ++it) {
        if (grp > 0 && (grp % 3) == 0) out.push_back(de ? L'.' : L',');
        out.push_back(*it);
        ++grp;
    }
    std::reverse(out.begin(), out.end());
    return (neg ? L"-$" : L"$") + out;
}

std::wstring fmtDistW(float distM, bool de) {
    if (distM < 0.f) return L"—";
    wchar_t b[32] = {};
    if (distM >= 1000.f) std::swprintf(b, 32, L"%.1f km", distM / 1000.f);
    else std::swprintf(b, 32, L"%.1f m", distM);
    std::wstring s = b;
    if (de) std::replace(s.begin(), s.end(), L'.', L',');
    return s;
}

std::wstring clipTextW(const std::wstring& s, size_t maxChars) {
    if (s.size() <= maxChars) return s;
    return s.substr(0, maxChars > 1 ? maxChars - 1 : 1) + L"…";
}

D2D1_COLOR_F buckMePurple() { return D2D1::ColorF(0x8E54FF); }
D2D1_COLOR_F cashGreen() { return D2D1::ColorF(0x36D17C); }
D2D1_COLOR_F fruitGlassBg() { return D2D1::ColorF(0x161922, 0.94f); }
D2D1_COLOR_F fruitCardBg() { return D2D1::ColorF(0x232734, 0.88f); }
D2D1_COLOR_F fruitHairline() { return D2D1::ColorF(1.f, 1.f, 1.f, 0.12f); }

std::wstring fmtGameClockW(uint8_t hour24, uint8_t minute, bool de) {
    const int h = static_cast<int>(hour24 % 24u);
    const int m = static_cast<int>(minute % 60u);
    wchar_t buf[32] = {};
    if (de) {
        std::swprintf(buf, 32, L"%d:%02d", h, m);
    } else {
        const bool pm = (h >= 12);
        int h12 = h % 12;
        if (h12 == 0) h12 = 12;
        std::swprintf(buf, 32, L"%d:%02d %s", h12, m, pm ? L"pm" : L"am");
    }
    return buf;
}

struct PhoneGlassBounds {
    float x0 = 0.f;
    float y0 = 0.f;
    float x1 = 0.f;
    float y1 = 0.f;
    bool live3D = false;
    bool fromProp = false;
};

PhoneGlassBounds resolvePhoneGlassBounds(const PhoneTradeView& pt, float w, float h, float s) {
    PhoneGlassBounds out{};
    float rx0 = pt.phoneX0 * w;
    float ry0 = pt.phoneY0 * h;
    float rx1 = pt.phoneX1 * w;
    float ry1 = pt.phoneY1 * h;

    if (pt.hasWorldQuad && pt.phoneQuadFromProp) {
        float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
        bool ok = true;
        for (int i = 0; i < 4; ++i) {
            float ux = 0.f, uy = 0.f;
            if (!projectLiveWorldPoint(pt.worldCorners[i], ux, uy, 0.25f)) {
                ok = false;
                break;
            }
            const float px = ux * w;
            const float py = uy * h;
            minX = std::min(minX, px);
            minY = std::min(minY, py);
            maxX = std::max(maxX, px);
            maxY = std::max(maxY, py);
        }
        if (ok) {
            const float qw = maxX - minX;
            const float qh = maxY - minY;
            if (qw >= 120.f * s && qw <= w * 0.60f && qh >= 220.f * s && qh <= h * 0.96f) {
                // Trim MV_Phone's slightly deeper top speaker bezel (~2%) and bottom mic chin (~6%)
                // so (x0..x1, y0..y1) lands squarely inside the lit glass viewport.
                rx0 = minX + qw * 0.015f;
                rx1 = maxX - qw * 0.015f;
                ry0 = minY + qh * 0.020f;
                ry1 = maxY - qh * 0.060f;
                out.live3D = true;
                out.fromProp = true;
            }
        }
    }

    // Clamp cleanly inside viewport and preserve crisp ~9:16 smartphone portrait glass proportions.
    rx0 = std::clamp(rx0, 16.f * s, std::max(16.f * s, w - 160.f * s));
    ry0 = std::clamp(ry0, 16.f * s, std::max(16.f * s, h - 260.f * s));
    rx1 = std::clamp(rx1, rx0 + 140.f * s, w - 16.f * s);
    ry1 = std::clamp(ry1, ry0 + 240.f * s, h - 16.f * s);

    float gw = rx1 - rx0;
    float gh = ry1 - ry0;
    if (!out.live3D) {
        const float minH = std::min(480.f * s, h - 48.f * s);
        const float maxH = std::min(h * 0.78f, h - 48.f * s);
        gh = std::clamp(gh, minH, std::max(minH, maxH));
        gw = std::clamp(gh * 0.5625f, 260.f * s, std::min(430.f * s, w * 0.36f));
        gh = std::clamp(gw / 0.5625f, minH, std::max(minH, maxH));
        const float cx = std::clamp((rx0 + rx1) * 0.5f, gw * 0.5f + 20.f * s, w - gw * 0.5f - 20.f * s);
        const float cy = std::clamp((ry0 + ry1) * 0.5f, gh * 0.5f + 20.f * s, h - gh * 0.5f - 20.f * s);
        out.x0 = cx - gw * 0.5f;
        out.x1 = cx + gw * 0.5f;
        out.y0 = cy - gh * 0.5f;
        out.y1 = cy + gh * 0.5f;
    } else {
        // Fit 9:16 screen glass symmetrically inside the projected prop face without overflowing bezel.
        const float fitW = std::min(gw, gh * 0.585f);
        const float cx = (rx0 + rx1) * 0.5f;
        out.x0 = cx - fitW * 0.5f;
        out.x1 = cx + fitW * 0.5f;
        out.y0 = ry0;
        out.y1 = ry1;
    }
    return out;
}

void drawLuzLinkGlyph(ID2D1DeviceContext* dc, luz::ui::Kit& kit, float cx, float cy, float r, float s) {
    // Soft deep-violet app badge matching GTA VI circular fruitOS aesthetic + two interlocked white link capsules.
    dc->FillEllipse(D2D1::Ellipse({cx, cy}, r, r), kit.solid(D2D1::ColorF(0x522CE0, 0.98f)));
    dc->FillEllipse(D2D1::Ellipse({cx, cy - r * 0.14f}, r * 0.84f, r * 0.72f),
                    kit.solid(D2D1::ColorF(0x8857FF, 0.32f)));
    dc->DrawEllipse(D2D1::Ellipse({cx, cy}, r - 0.5f * s, r - 0.5f * s),
                    kit.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.18f)), 1.0f * s);

    const float lw = r * 0.62f;
    const float lh = r * 0.38f;
    const float stroke = std::max(2.0f * s, r * 0.14f);
    const D2D1_RECT_F a = D2D1::RectF(cx - lw * 0.86f, cy - lh * 0.72f, cx + lw * 0.22f, cy + lh * 0.42f);
    const D2D1_RECT_F b = D2D1::RectF(cx - lw * 0.22f, cy - lh * 0.42f, cx + lw * 0.86f, cy + lh * 0.72f);
    dc->DrawRoundedRectangle(D2D1::RoundedRect(a, lh * 0.5f, lh * 0.5f), kit.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.96f)),
                             stroke);
    dc->DrawRoundedRectangle(D2D1::RoundedRect(b, lh * 0.5f, lh * 0.5f), kit.solid(D2D1::ColorF(0x63F0DF, 0.96f)),
                             stroke);
}

void drawLuzMenuGlyph(ID2D1DeviceContext* dc, luz::ui::Kit& kit, float cx, float cy, float r, float s) {
    dc->FillEllipse(D2D1::Ellipse({cx, cy}, r, r), kit.solid(D2D1::ColorF(0x16687A, 0.98f)));
    dc->FillEllipse(D2D1::Ellipse({cx, cy - r * 0.14f}, r * 0.84f, r * 0.72f),
                    kit.solid(D2D1::ColorF(0x4EE5EC, 0.24f)));
    dc->DrawEllipse(D2D1::Ellipse({cx, cy}, r - 0.5f * s, r - 0.5f * s),
                    kit.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.18f)), 1.0f * s);

    const float halfW = r * 0.46f;
    const float stroke = std::max(1.8f * s, r * 0.12f);
    const float knobR = std::max(2.2f * s, r * 0.14f);
    auto* whiteBrush = kit.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.95f));
    const float ys[3] = {cy - r * 0.30f, cy, cy + r * 0.30f};
    const float kx[3] = {cx - halfW * 0.38f, cx + halfW * 0.34f, cx - halfW * 0.14f};
    for (int i = 0; i < 3; ++i) {
        dc->DrawLine({cx - halfW, ys[i]}, {cx + halfW, ys[i]}, whiteBrush, stroke);
        dc->FillEllipse(D2D1::Ellipse({kx[i], ys[i]}, knobR, knobR), whiteBrush);
    }
}

}  // namespace

void Card::tickPhoneTrade(double t) {
    const auto& pt = view_->phoneTrade;
    const bool suppress = isOpen_ || chatWant_.load(std::memory_order_acquire) || pauseMapHideHud_ ||
                          feed().card == 1 || feed().card == 2;
    const bool showApp = pt.enabled && pt.appOpen && !suppress;
    const bool showBuckMe = pt.enabled && !showApp && pt.buckMeActive && pt.buckMePrompt && !suppress;
    const bool showDock =
        pt.enabled && !showApp && !showBuckMe && pt.homeScreenActive && pt.tilesInjected && !suppress;
    const bool anyUi = showApp || showBuckMe || showDock;

    const bool prevActive = phoneUiActive_.exchange(anyUi, std::memory_order_acq_rel);
    if (anyUi && !prevActive) wake();

    if (pt.appOpen && phoneTab_ != pt.activeTab) {
        phoneTab_ = std::min<uint8_t>(pt.activeTab, 2);
    }

    const int tab1Total = static_cast<int>(pt.incomingOffers.size() + pt.outgoingEscrows.size() +
                                           pt.localWeapons.size() + pt.localAmmo.size());
    if (tab1Total <= 0) phoneTab1Sel_ = 0;
    else phoneTab1Sel_ = std::clamp(phoneTab1Sel_, 0, tab1Total - 1);

    if (!anyUi) {
        phoneHoverSlot_ = -1;
        phoneLmbWasDown_ = false;
        return;
    }

    POINT cur{};
    bool haveCur = false;
    if (HWND fg = GetForegroundWindow()) {
        if (GetCursorPos(&cur) && ScreenToClient(fg, &cur)) haveCur = true;
    }
    const float mx = haveCur ? static_cast<float>(cur.x) : -1e6f;
    const float my = haveCur ? static_cast<float>(cur.y) : -1e6f;

    if (showDock && haveCur) {
        if (ptInRect(mx, my, phoneRectTileLuzLink_)) phoneHoverSlot_ = 14;
        else if (pt.luzMenuTile && pt.luzMenuAvailable && ptInRect(mx, my, phoneRectTileLuzMenu_)) phoneHoverSlot_ = 15;
        else phoneHoverSlot_ = -1;
    } else {
        phoneHoverSlot_ = -1;
    }

    const bool lmbDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool lmbPressed = lmbDown && !phoneLmbWasDown_;
    phoneLmbWasDown_ = lmbDown;

    if (!haveCur || !lmbPressed || (t - lastPhoneClickAt_) < 0.22) return;

    if (showDock) {
        if (ptInRect(mx, my, phoneRectTileLuzLink_)) {
            lastPhoneClickAt_ = t;
            bridge_->push({Cmd::PhoneTradeOpenApp, "", pt.incomingOffers.empty() ? 0 : 1});
            return;
        }
        if (pt.luzMenuTile && pt.luzMenuAvailable && ptInRect(mx, my, phoneRectTileLuzMenu_)) {
            lastPhoneClickAt_ = t;
            bridge_->push({Cmd::PhoneTradeToggleLuzMenu, "", 0});
            return;
        }
    } else if (showBuckMe) {
        if (ptInRect(mx, my, phoneRectBuckMeBanner_)) {
            lastPhoneClickAt_ = t;
            bridge_->push({Cmd::PhoneTradeOpenApp, "", 0});
            return;
        }
    } else if (showApp) {
        for (int i = 0; i < 3; ++i) {
            if (ptInRect(mx, my, phoneRectTabs_[i])) {
                lastPhoneClickAt_ = t;
                phoneTab_ = static_cast<uint8_t>(i);
                bridge_->push({Cmd::PhoneTradeSetTab, "", i});
                return;
            }
        }
        if (phoneTab_ == 0) {
            if (ptInRect(mx, my, phoneRectBankCard_)) {
                lastPhoneClickAt_ = t;
                phoneUseBank_ = true;
                phoneTab0Row_ = 0;
                return;
            }
            if (ptInRect(mx, my, phoneRectPocketCard_)) {
                lastPhoneClickAt_ = t;
                phoneUseBank_ = false;
                phoneTab0Row_ = 0;
                return;
            }
            if (ptInRect(mx, my, phoneRectRows_[0])) {
                lastPhoneClickAt_ = t;
                phoneTab0Row_ = 0;
                phoneUseBank_ = !phoneUseBank_;
                return;
            }
            if (ptInRect(mx, my, phoneRectRows_[1])) {
                lastPhoneClickAt_ = t;
                phoneTab0Row_ = 1;
                const float midX = (phoneRectRows_[1].left + phoneRectRows_[1].right) * 0.5f;
                const int dir = (mx < midX) ? -1 : 1;
                phoneAmountIdx_ = (phoneAmountIdx_ + dir + kPresetAmountCount) % kPresetAmountCount;
                return;
            }
            if (ptInRect(mx, my, phoneRectRows_[2])) {
                lastPhoneClickAt_ = t;
                phoneTab0Row_ = 2;
                phoneNoteIdx_ = (phoneNoteIdx_ + 1) % kNotePresetCount;
                return;
            }
        } else if (phoneTab_ == 1) {
            for (int i = 0; i < 8; ++i) {
                if (ptInRect(mx, my, phoneRectListItems_[i])) {
                    lastPhoneClickAt_ = t;
                    const int clickedIdx = phoneTab1Scroll_ + i;
                    if (clickedIdx >= 0 && clickedIdx < tab1Total) {
                        if (phoneTab1Sel_ == clickedIdx) {
                            phoneKeyPressed({VK_RETURN, 0, false});
                        } else {
                            phoneTab1Sel_ = clickedIdx;
                        }
                    }
                    return;
                }
            }
        } else if (phoneTab_ == 2) {
            for (int i = 0; i < 5; ++i) {
                if (ptInRect(mx, my, phoneRectMenuItems_[i])) {
                    lastPhoneClickAt_ = t;
                    phoneTab2Sel_ = i;
                    phoneKeyPressed({VK_RETURN, 0, false});
                    return;
                }
            }
        }
        if (ptInRect(mx, my, phoneRectPrimaryBtn_)) {
            lastPhoneClickAt_ = t;
            if (phoneTab_ == 0) phoneTab0Row_ = 3;
            phoneKeyPressed({VK_RETURN, 0, false});
            return;
        }
        if (ptInRect(mx, my, phoneRectSecondaryBtn_)) {
            lastPhoneClickAt_ = t;
            phoneKeyPressed({VK_DELETE, 0, false});
            return;
        }
    }
}

void Card::phoneKeyPressed(const Key& k) {
    const auto& pt = view_->phoneTrade;
    if (!pt.enabled || !pt.appOpen) return;

    const uint32_t vk = k.vk;
    // Close smartphone app: Esc / Backspace / Gamepad B.
    if (vk == VK_ESCAPE || vk == VK_BACK || vk == VK_GAMEPAD_B) {
        bridge_->push({Cmd::PhoneTradeCloseApp, "", 0});
        return;
    }

    // Switch app tabs: Q / E / Tab / LB / RB.
    if (vk == 'Q' || vk == VK_GAMEPAD_LEFT_SHOULDER) {
        phoneTab_ = static_cast<uint8_t>((phoneTab_ + 2) % 3);
        bridge_->push({Cmd::PhoneTradeSetTab, "", phoneTab_});
        return;
    }
    if (vk == 'E' || vk == VK_TAB || vk == VK_GAMEPAD_RIGHT_SHOULDER) {
        phoneTab_ = static_cast<uint8_t>((phoneTab_ + 1) % 3);
        bridge_->push({Cmd::PhoneTradeSetTab, "", phoneTab_});
        return;
    }

    const bool up = (vk == VK_UP || vk == 'W' || vk == VK_GAMEPAD_DPAD_UP);
    const bool down = (vk == VK_DOWN || vk == 'S' || vk == VK_GAMEPAD_DPAD_DOWN);
    const bool left = (vk == VK_LEFT || vk == 'A' || vk == VK_GAMEPAD_DPAD_LEFT);
    const bool right = (vk == VK_RIGHT || vk == 'D' || vk == VK_GAMEPAD_DPAD_RIGHT);
    const bool confirm = (vk == VK_RETURN || vk == VK_SPACE || vk == VK_GAMEPAD_A);
    const bool secondary = (vk == VK_DELETE || vk == 'X' || vk == VK_GAMEPAD_X);

    if (phoneTab_ == 0) {
        // Tab 0: BuckMe Co-op (0: Channel, 1: Amount, 2: Memo, 3: Send button).
        if (up) phoneTab0Row_ = (phoneTab0Row_ + 3) % 4;
        else if (down) phoneTab0Row_ = (phoneTab0Row_ + 1) % 4;
        else if (left || right) {
            const int dir = right ? 1 : -1;
            if (phoneTab0Row_ == 0) phoneUseBank_ = !phoneUseBank_;
            else if (phoneTab0Row_ == 1) phoneAmountIdx_ = (phoneAmountIdx_ + dir + kPresetAmountCount) % kPresetAmountCount;
            else if (phoneTab0Row_ == 2) phoneNoteIdx_ = (phoneNoteIdx_ + dir + kNotePresetCount) % kNotePresetCount;
        } else if (confirm) {
            if (phoneTab0Row_ == 0) {
                phoneUseBank_ = !phoneUseBank_;
            } else if (phoneTab0Row_ == 1) {
                phoneAmountIdx_ = (phoneAmountIdx_ + 1) % kPresetAmountCount;
            } else if (phoneTab0Row_ == 2) {
                phoneNoteIdx_ = (phoneNoteIdx_ + 1) % kNotePresetCount;
            } else {
                const uint32_t amt = std::min(kPresetAmounts[phoneAmountIdx_], pt.maxCashTx);
                const std::string note = de_ ? kNotePresets[phoneNoteIdx_].de : kNotePresets[phoneNoteIdx_].en;
                bridge_->push({phoneUseBank_ ? Cmd::PhoneTradeSendBuckMe : Cmd::PhoneTradeSendPocket, note,
                               static_cast<int>(amt)});
            }
        }
        return;
    }

    if (phoneTab_ == 1) {
        // Tab 1: Incoming offers -> Outgoing escrows -> Local weapons -> Local ammo.
        const int nIn = static_cast<int>(pt.incomingOffers.size());
        const int nOut = static_cast<int>(pt.outgoingEscrows.size());
        const int nWeap = static_cast<int>(pt.localWeapons.size());
        const int nAmmo = static_cast<int>(pt.localAmmo.size());
        const int total = nIn + nOut + nWeap + nAmmo;
        if (total <= 0) return;

        if (up) phoneTab1Sel_ = (phoneTab1Sel_ - 1 + total) % total;
        else if (down) phoneTab1Sel_ = (phoneTab1Sel_ + 1) % total;
        else if (confirm || secondary) {
            int idx = std::clamp(phoneTab1Sel_, 0, total - 1);
            if (idx < nIn) {
                const auto& off = pt.incomingOffers[static_cast<size_t>(idx)];
                bridge_->push({secondary ? Cmd::PhoneTradeDeclineOffer : Cmd::PhoneTradeAcceptOffer,
                               std::to_string(off.txId), 0});
                return;
            }
            idx -= nIn;
            if (idx < nOut) {
                const auto& esc = pt.outgoingEscrows[static_cast<size_t>(idx)];
                bridge_->push({Cmd::PhoneTradeCancelOutgoing, std::to_string(esc.txId), 0});
                return;
            }
            idx -= nOut;
            if (idx < nWeap) {
                if (confirm) {
                    const auto& w = pt.localWeapons[static_cast<size_t>(idx)];
                    bridge_->push({Cmd::PhoneTradeSendWeapon, std::to_string(w.weaponHash), 0});
                }
                return;
            }
            idx -= nWeap;
            if (idx < nAmmo && confirm) {
                const auto& am = pt.localAmmo[static_cast<size_t>(idx)];
                const uint16_t sendQty = static_cast<uint16_t>(std::min<uint16_t>(am.count, 30u));
                if (sendQty > 0) {
                    bridge_->push({Cmd::PhoneTradeSendAmmo, std::to_string(am.ammoTypeHash), static_cast<int>(sendQty)});
                }
            }
        }
        return;
    }

    if (phoneTab_ == 2) {
        // Tab 2: Partner & Menus (0 F4 Menu, 1 LuzMenu F2, 2 Fly to partner, 3 Swap leads, 4 Close).
        constexpr int kMenuRows = 5;
        if (up) phoneTab2Sel_ = (phoneTab2Sel_ - 1 + kMenuRows) % kMenuRows;
        else if (down) phoneTab2Sel_ = (phoneTab2Sel_ + 1) % kMenuRows;
        else if (confirm) {
            switch (phoneTab2Sel_) {
            case 0:
                bridge_->push({Cmd::PhoneTradeCloseApp, "", 0});
                toggle();
                break;
            case 1:
                bridge_->push({Cmd::PhoneTradeToggleLuzMenu, "", 0});
                break;
            case 2:
                if (view_->session && view_->state == 2) bridge_->push({Cmd::Fly, "", 0});
                break;
            case 3:
                if (view_->session && view_->state == 2) bridge_->push({Cmd::Swap, "", 0});
                break;
            case 4:
                bridge_->push({Cmd::PhoneTradeCloseApp, "", 0});
                break;
            default: break;
            }
        }
    }
}

void Card::paintPhoneTrade(Gfx& g, float w, float h, double t) {
    phoneRectTileLuzLink_ = {};
    phoneRectTileLuzMenu_ = {};
    phoneRectBuckMeBanner_ = {};
    for (auto& r : phoneRectTabs_) r = {};
    for (auto& r : phoneRectRows_) r = {};
    phoneRectBankCard_ = {};
    phoneRectPocketCard_ = {};
    for (auto& r : phoneRectListItems_) r = {};
    for (auto& r : phoneRectMenuItems_) r = {};
    phoneRectPrimaryBtn_ = {};
    phoneRectSecondaryBtn_ = {};
    phoneTab1Scroll_ = 0;

    const auto& pt = view_->phoneTrade;
    const bool suppress = isOpen_ || chatWant_.load(std::memory_order_acquire) || pauseMapHideHud_ ||
                          feed().card == 1 || feed().card == 2;
    if (!pt.enabled || suppress || w <= 0.f || h <= 0.f) return;

    const float s = kit_.scale();
    const PhoneGlassBounds glass = resolvePhoneGlassBounds(pt, w, h, s);
    const float px0 = glass.x0;
    const float py0 = glass.y0;
    const float px1 = glass.x1;
    const float py1 = glass.y1;
    const float phoneW = px1 - px0;
    const float phoneH = py1 - py0;
    const float ps = std::clamp(phoneW / 340.f, 0.72f, 1.32f);

    // ---- Mode B: Native BuckMe Partner Quick Sheet (UiPaymentApp 0xAFA5C049 active!) ----
    if (!pt.appOpen && pt.buckMeActive && pt.buckMePrompt) {
        const float marginX = phoneW * 0.055f;
        const float bh = 68.f * ps;
        const float bx0 = px0 + marginX, bx1 = px1 - marginX;
        const float by1 = py1 - phoneH * 0.045f, by0 = by1 - bh;
        phoneRectBuckMeBanner_ = D2D1::RectF(bx0, by0, bx1, by1);

        const auto box = D2D1::RoundedRect(phoneRectBuckMeBanner_, 18.f * ps, 18.f * ps);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x2D1658, 0.94f)));
        g.dc->DrawRoundedRectangle(box, kit_.solid(withA(buckMePurple(), 0.78f)), 1.4f * ps);

        const float icR = 17.f * ps;
        const float icX = bx0 + 12.f * ps + icR;
        const float icY = (by0 + by1) * 0.5f;
        g.dc->FillEllipse(D2D1::Ellipse({icX, icY}, icR, icR), kit_.solid(D2D1::ColorF(0x7E42F5, 0.98f)));
        kit_.textMid(g, L"B", font(kUiDisplay, 17.f * ps, DWRITE_FONT_WEIGHT_BOLD), icX, icY, white(1.f), 1);

        const std::wstring title = tr(L"BuckMe Co-op", L"BuckMe Koop");
        const std::wstring partner = view_->peerName.empty() ? tr(L"Partner", L"Partner") : wide(view_->peerName);
        const std::wstring balStr = pt.hasBank ? fmtUsdW(pt.bankCash, de_) : L"$0";
        const std::wstring sub = pt.partnerConnected
            ? (clipTextW(partner, 12) + L" · " + balStr)
            : (balStr + L" · " + tr(L"Tap or L", L"Tipp / L"));

        kit_.textMid(g, title, font(kUiDisplay, 14.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), bx0 + 54.f * ps,
                     by0 + 23.f * ps, white(0.98f));
        kit_.textMid(g, sub, font(kUi, 12.5f * ps), bx0 + 54.f * ps, by0 + 44.f * ps,
                     D2D1::ColorF(0xD8C6FF, 0.92f));

        const auto kp = D2D1::RoundedRect(D2D1::RectF(bx1 - 40.f * ps, by0 + 19.f * ps, bx1 - 12.f * ps, by0 + 49.f * ps),
                                          12.f * ps, 12.f * ps);
        g.dc->FillRoundedRectangle(kp, kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.14f)));
        g.dc->DrawRoundedRectangle(kp, kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.28f)), 1.0f * ps);
        kit_.textMid(g, L"L", font(kUiDisplay, 13.5f * ps, DWRITE_FONT_WEIGHT_BOLD), bx1 - 26.f * ps, by0 + 34.f * ps,
                     white(1.f), 1);
        return;
    }

    // ---- Mode A: Native Row-4 Circular fruitOS Grid Slots (Col 3 & Col 4 beside Reminders/Settings) ----
    if (!pt.appOpen && pt.homeScreenActive && pt.tilesInjected) {
        if (!pt.nativeTiles) {
            const float bh = 30.f * ps;
            const float bw = std::min(phoneW * 0.62f, 190.f * ps);
            const float bx0 = (px0 + px1 - bw) * 0.5f;
            const float by1 = py1 - phoneH * 0.05f;
            const float by0 = by1 - bh;
            phoneRectTileLuzLink_ = D2D1::RectF(bx0, by0, bx0 + bw, by1);
            const auto pill = D2D1::RoundedRect(phoneRectTileLuzLink_, bh * 0.5f, bh * 0.5f);
            g.dc->FillRoundedRectangle(pill, kit_.solid(D2D1::ColorF(0x1C1F28, 0.86f)));
            g.dc->DrawRoundedRectangle(pill, kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.22f)), 1.0f * ps);
            const std::wstring txt = pt.unreadBadgeCount > 0
                ? (L"LuzLink (" + std::to_wstring(pt.unreadBadgeCount) + L") · L")
                : L"LuzLink · L";
            kit_.textMid(g, txt, font(kUiDisplay, 12.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), (px0 + px1) * 0.5f,
                         (by0 + by1) * 0.5f, white(0.96f), 1);
            return;
        }

        // Exact 4x4 fruitOS circular grid coordinates matched to GTA VI's Row 4 (Reminders=Col1, Settings=Col2):
        // Col 3 center u = 0.602, Col 4 center u = 0.805, Row 4 center v = 0.700, circle radius = 0.079 * phoneW.
        const float r = std::clamp(phoneW * 0.079f, 18.f * s, 44.f * s);
        const float cy = py0 + phoneH * 0.700f;
        const float c3x = px0 + phoneW * 0.602f;
        const float c4x = px0 + phoneW * 0.805f;

        const int activeVirt = bridge_->phoneVirtualSlot.load(std::memory_order_acquire);
        const bool focusLl = (activeVirt == 14 || phoneHoverSlot_ == 14);
        const bool focusLm = (activeVirt == 15 || phoneHoverSlot_ == 15);

        // Soft ambient drop shadow behind circular icon matching fruitOS layer depth.
        g.dc->FillEllipse(D2D1::Ellipse({c3x, cy + 2.f * ps}, r * 1.03f, r * 1.03f),
                          kit_.solid(D2D1::ColorF(0.f, 0.f, 0.f, 0.28f)));
        phoneRectTileLuzLink_ = D2D1::RectF(c3x - r, cy - r, c3x + r, cy + r);
        drawLuzLinkGlyph(g.dc, kit_, c3x, cy, r, ps);
        if (focusLl) {
            g.dc->DrawEllipse(D2D1::Ellipse({c3x, cy}, r + 2.6f * ps, r + 2.6f * ps),
                              kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.96f)), 2.0f * ps);
        }

        // Native fruitOS upper-left coral notification dot when incoming offers / transfers await.
        const uint32_t badgeCount = pt.unreadBadgeCount + static_cast<uint32_t>(pt.incomingOffers.size());
        if (badgeCount > 0) {
            const float pulse = 1.0f + 0.06f * static_cast<float>(std::sin(t * 4.5));
            const float br = std::max(4.5f * ps, r * 0.25f) * pulse;
            const float bcx = c3x - r * 0.72f;
            const float bcy = cy - r * 0.72f;
            g.dc->FillEllipse(D2D1::Ellipse({bcx, bcy}, br, br), kit_.solid(D2D1::ColorF(0xFF3B30, 0.98f)));
            if (badgeCount > 1) {
                const std::wstring bTxt = badgeCount > 9 ? L"9+" : std::to_wstring(badgeCount);
                kit_.textMid(g, bTxt, font(kUiDisplay, br * 1.25f, DWRITE_FONT_WEIGHT_BOLD), bcx, bcy, white(1.f), 1);
            }
        }

        const bool showLm = pt.luzMenuTile && pt.luzMenuAvailable;
        if (showLm) {
            g.dc->FillEllipse(D2D1::Ellipse({c4x, cy + 2.f * ps}, r * 1.03f, r * 1.03f),
                              kit_.solid(D2D1::ColorF(0.f, 0.f, 0.f, 0.28f)));
            phoneRectTileLuzMenu_ = D2D1::RectF(c4x - r, cy - r, c4x + r, cy + r);
            drawLuzMenuGlyph(g.dc, kit_, c4x, cy, r, ps);
            if (focusLm) {
                g.dc->DrawEllipse(D2D1::Ellipse({c4x, cy}, r + 2.6f * ps, r + 2.6f * ps),
                                  kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.96f)), 2.0f * ps);
            }
        }

        // Authentic GTA VI centered bottom pill ("WhatUp"-style capsule) only when Slot 14 or 15 has focus/hover.
        if (focusLl || (focusLm && showLm)) {
            const std::wstring focusLbl = focusLm ? L"LuzMenu · M" : L"LuzLink · L";
            const float pillW = std::clamp(phoneW * 0.36f, 88.f * ps, 148.f * ps);
            const float pillH = std::clamp(phoneH * 0.050f, 24.f * ps, 34.f * ps);
            const float pillX = (px0 + px1 - pillW) * 0.5f;
            const float pillY = py0 + phoneH * 0.855f - pillH * 0.5f;
            const auto pill = D2D1::RoundedRect(D2D1::RectF(pillX, pillY, pillX + pillW, pillY + pillH), pillH * 0.5f,
                                                pillH * 0.5f);
            g.dc->FillRoundedRectangle(pill, kit_.solid(D2D1::ColorF(0x1C1E24, 0.84f)));
            g.dc->DrawRoundedRectangle(pill, kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.24f)), 1.0f * ps);
            kit_.textMid(g, focusLbl, font(kUiDisplay, 13.f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD),
                         (px0 + px1) * 0.5f, pillY + pillH * 0.5f, white(0.98f), 1);
        }
        return;
    }

    if (!pt.appOpen) return;

    // ---- Mode C: Native fruitOS & BuckMe Mobile App strictly inside the 3D Smartphone Display ----
    const D2D1_RECT_F glassRect = D2D1::RectF(px0, py0, px1, py1);
    const float cornerR = std::clamp(phoneW * 0.085f, 18.f * ps, 34.f * ps);
    const auto frame = D2D1::RoundedRect(glassRect, cornerR, cornerR);
    g.dc->FillRoundedRectangle(frame, kit_.solid(fruitGlassBg()));
    g.dc->DrawRoundedRectangle(frame, kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.20f)), 1.4f * ps);

    g.dc->PushAxisAlignedClip(glassRect, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    // Subtle top atmospheric fruitOS glass glow (violet for BuckMe tab, cool ocean slate for Weapons/Link).
    const D2D1_COLOR_F headerWash =
        (phoneTab_ == 0) ? D2D1::ColorF(0x5B28BA, 0.24f) : D2D1::ColorF(0x204868, 0.22f);
    g.dc->FillRoundedRectangle(
        D2D1::RoundedRect(D2D1::RectF(px0 + 1.f, py0 + 1.f, px1 - 1.f, py0 + phoneH * 0.24f), cornerR, cornerR),
        kit_.solid(headerWash));

    const float padX = std::max(12.f * ps, phoneW * 0.055f);
    const float innerX0 = px0 + padX;
    const float innerX1 = px1 - padX;
    const float innerW = innerX1 - innerX0;

    // Top fruitOS status bar (real game clock left, 5G / link status pill right).
    const float statusY = py0 + std::max(16.f * ps, phoneH * 0.040f);
    kit_.textMid(g, fmtGameClockW(pt.clockHour, pt.clockMinute, de_),
                 font(kUiDisplay, 13.f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), innerX0 + 2.f * ps, statusY,
                 white(0.96f));
    const std::wstring netBadge = pt.partnerConnected
        ? (L"5G · " + std::to_wstring(static_cast<int>(view_->rttMs + 0.5f)) + L" ms")
        : tr(L"Offline", L"Getrennt");
    kit_.textMid(g, netBadge, font(kUi, 11.5f * ps), innerX1 - 2.f * ps, statusY,
                 pt.partnerConnected ? cashGreen() : D2D1::ColorF(0xA4ACB8, 0.85f), 2);

    // App Title + live Partner Chip
    const float titleY = statusY + 24.f * ps;
    const std::wstring appTitle = (phoneTab_ == 0)
        ? L"BuckMe"
        : (phoneTab_ == 1 ? tr(L"Inventory", L"Inventar") : L"LuzLink");
    kit_.textMid(g, appTitle, font(kUiDisplay, 21.f * ps, DWRITE_FONT_WEIGHT_BOLD), innerX0, titleY, white(0.98f));

    if (pt.partnerConnected) {
        const std::wstring peerLbl =
            clipTextW(view_->peerName.empty() ? wide(view_->peerLead) : wide(view_->peerName), 11);
        kit_.textMid(g, L"● " + peerLbl, font(kUi, 12.f * ps), innerX1, titleY + 1.f * ps, cashGreen(), 2);
    }

    // iOS / fruitOS Frosted Segmented Tab Control
    const float segY0 = titleY + 18.f * ps;
    const float segH = 30.f * ps;
    const auto segTrack = D2D1::RoundedRect(D2D1::RectF(innerX0, segY0, innerX1, segY0 + segH), 11.f * ps, 11.f * ps);
    g.dc->FillRoundedRectangle(segTrack, kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.08f)));

    const std::wstring tabStrs[3] = {
        L"BuckMe",
        pt.incomingOffers.empty() ? tr(L"Stash", L"Waffen")
                                  : (tr(L"Stash (", L"Waffen (") + std::to_wstring(pt.incomingOffers.size()) + L")"),
        tr(L"Link", L"Menüs"),
    };
    const float segPad = 3.f * ps;
    const float segW = (innerW - segPad * 2.f) / 3.f;
    for (int i = 0; i < 3; ++i) {
        const float tx0 = innerX0 + segPad + static_cast<float>(i) * segW;
        phoneRectTabs_[i] = D2D1::RectF(tx0, segY0 + segPad, tx0 + segW, segY0 + segH - segPad);
        const bool sel = (phoneTab_ == static_cast<uint8_t>(i));
        if (sel) {
            const D2D1_COLOR_F pillFill =
                (i == 0) ? D2D1::ColorF(0x6D36DB, 0.92f) : D2D1::ColorF(1.f, 1.f, 1.f, 0.20f);
            g.dc->FillRoundedRectangle(D2D1::RoundedRect(phoneRectTabs_[i], 8.5f * ps, 8.5f * ps),
                                       kit_.solid(pillFill));
        }
        kit_.textMid(g, tabStrs[i], font(kUiDisplay, 12.f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), tx0 + segW * 0.5f,
                     segY0 + segH * 0.5f, sel ? white(1.f) : D2D1::ColorF(0xB8C0CF, 0.85f), 1);
    }

    const float bodyY0 = segY0 + segH + 10.f * ps;
    const float footerH = 44.f * ps;
    const float bodyY1 = py1 - footerH;

    // ---- TAB 0: BuckMe Co-op & Pocket Cash ----
    if (phoneTab_ == 0) {
        // Side-by-side frosted BuckMe Hero Card + Pocket Cash Card
        const float cardH = 56.f * ps;
        const float halfW = (innerW - 8.f * ps) * 0.5f;
        phoneRectBankCard_ = D2D1::RectF(innerX0, bodyY0, innerX0 + halfW, bodyY0 + cardH);
        const auto bankRect = D2D1::RoundedRect(phoneRectBankCard_, 14.f * ps, 14.f * ps);
        g.dc->FillRoundedRectangle(bankRect, kit_.solid(D2D1::ColorF(0x472094, phoneUseBank_ ? 0.92f : 0.45f)));
        g.dc->DrawRoundedRectangle(bankRect,
                                   kit_.solid(phoneUseBank_ ? D2D1::ColorF(0xB996FF, 0.95f) : fruitHairline()),
                                   phoneUseBank_ ? 1.6f * ps : 1.0f * ps);
        kit_.textMid(g, tr(L"BuckMe Bank", L"BuckMe Konto"), font(kUi, 11.f * ps), innerX0 + 10.f * ps,
                     bodyY0 + 16.f * ps, D2D1::ColorF(0xDCC9FF, 0.92f));
        kit_.textMid(g, pt.hasBank ? fmtUsdW(pt.bankCash, de_) : L"$0",
                     font(kUiDisplay, 16.5f * ps, DWRITE_FONT_WEIGHT_BOLD), innerX0 + 10.f * ps, bodyY0 + 38.f * ps,
                     white(0.98f));

        const float pxCard = innerX0 + halfW + 8.f * ps;
        phoneRectPocketCard_ = D2D1::RectF(pxCard, bodyY0, innerX1, bodyY0 + cardH);
        const auto pockRect = D2D1::RoundedRect(phoneRectPocketCard_, 14.f * ps, 14.f * ps);
        g.dc->FillRoundedRectangle(pockRect, kit_.solid(D2D1::ColorF(0x16392C, !phoneUseBank_ ? 0.92f : 0.48f)));
        g.dc->DrawRoundedRectangle(pockRect,
                                   kit_.solid(!phoneUseBank_ ? D2D1::ColorF(0x4AE395, 0.95f) : fruitHairline()),
                                   !phoneUseBank_ ? 1.6f * ps : 1.0f * ps);
        kit_.textMid(g, tr(L"Pocket Cash", L"Bargeld"), font(kUi, 11.f * ps), pxCard + 10.f * ps, bodyY0 + 16.f * ps,
                     D2D1::ColorF(0xA6F2CC, 0.92f));
        kit_.textMid(g, pt.hasPocket ? fmtUsdW(pt.pocketCash, de_) : L"—",
                     font(kUiDisplay, 16.5f * ps, DWRITE_FONT_WEIGHT_BOLD), pxCard + 10.f * ps, bodyY0 + 38.f * ps,
                     white(0.98f));

        // Frosted grouped Settings/Reminders-style card for Channel / Amount / Memo
        const float grpY0 = bodyY0 + cardH + 10.f * ps;
        const float rowH = 34.f * ps;
        const float grpH = rowH * 3.f;
        const auto grpRect = D2D1::RoundedRect(D2D1::RectF(innerX0, grpY0, innerX1, grpY0 + grpH), 14.f * ps, 14.f * ps);
        g.dc->FillRoundedRectangle(grpRect, kit_.solid(fruitCardBg()));
        g.dc->DrawRoundedRectangle(grpRect, kit_.solid(fruitHairline()), 1.0f * ps);

        const PhoneTradeKind curKind = phoneUseBank_ ? PhoneTradeKind::BuckMeBank : PhoneTradeKind::PocketCash;
        const bool distOk = phoneTradeDistanceOk(curKind, pt.maxHandoverDistM, pt.partnerDistM, pt.sameVehicle);
        const uint32_t amt = std::min(kPresetAmounts[phoneAmountIdx_], pt.maxCashTx);
        const std::wstring noteLbl = wide(de_ ? kNotePresets[phoneNoteIdx_].de : kNotePresets[phoneNoteIdx_].en);

        const std::wstring lbls[3] = {
            tr(L"Channel", L"Quelle"),
            tr(L"Amount", L"Betrag"),
            tr(L"Memo", L"Zweck"),
        };
        const std::wstring vals[3] = {
            phoneUseBank_ ? tr(L"BuckMe (Map)", L"BuckMe (Karte)")
                          : (distOk ? tr(L"Pocket (Near)", L"Bar (Nah)") : tr(L"Too far", L"Zu weit")),
            L"‹  " + fmtUsdW(amt, de_) + L"  ›",
            noteLbl.empty() ? tr(L"None", L"Ohne") : noteLbl,
        };

        for (int i = 0; i < 3; ++i) {
            const float ry = grpY0 + static_cast<float>(i) * rowH;
            phoneRectRows_[i] = D2D1::RectF(innerX0, ry, innerX1, ry + rowH);
            if (phoneTab0Row_ == i) {
                g.dc->FillRoundedRectangle(D2D1::RoundedRect(phoneRectRows_[i], 10.f * ps, 10.f * ps),
                                           kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.08f)));
            }
            if (i > 0) {
                g.dc->DrawLine({innerX0 + 12.f * ps, ry}, {innerX1 - 12.f * ps, ry}, kit_.solid(fruitHairline()),
                               0.8f * ps);
            }
            kit_.textMid(g, lbls[i], font(kUi, 12.5f * ps), innerX0 + 12.f * ps, ry + rowH * 0.5f,
                         D2D1::ColorF(0xB4BCCB, 0.90f));
            kit_.textMid(g, vals[i], font(kUiDisplay, 13.f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), innerX1 - 12.f * ps,
                         ry + rowH * 0.5f, white(0.98f), 2);
        }

        // Full-width iOS capsule action button
        const float sendY = grpY0 + grpH + 10.f * ps;
        const float sendH = 38.f * ps;
        phoneRectPrimaryBtn_ = D2D1::RectF(innerX0, sendY, innerX1, sendY + sendH);
        const bool sendHl = (phoneTab0Row_ == 3);
        const bool canSend = pt.partnerConnected && distOk;
        const D2D1_COLOR_F fillCol = !canSend
            ? D2D1::ColorF(1.f, 1.f, 1.f, 0.10f)
            : (phoneUseBank_ ? D2D1::ColorF(0x743BE0, 0.96f) : D2D1::ColorF(0x239E64, 0.96f));
        const auto srr = D2D1::RoundedRect(phoneRectPrimaryBtn_, sendH * 0.5f, sendH * 0.5f);
        g.dc->FillRoundedRectangle(srr, kit_.solid(fillCol));
        if (sendHl) {
            g.dc->DrawRoundedRectangle(srr, kit_.solid(white(0.82f)), 1.6f * ps);
        }
        const std::wstring sendTxt = pt.partnerConnected
            ? (tr(L"Send ", L"Senden · ") + fmtUsdW(amt, de_))
            : tr(L"Connect to partner first", L"Zuerst mit Partner verbinden");
        kit_.textMid(g, sendTxt, font(kUiDisplay, 13.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), (innerX0 + innerX1) * 0.5f,
                     sendY + sendH * 0.5f, white(canSend ? 1.f : 0.62f), 1);

        // Activity Feed
        const float histY0 = sendY + sendH + 12.f * ps;
        if (histY0 + 26.f * ps < bodyY1) {
            kit_.textMid(g, tr(L"Recent Activity", L"Letzte Buchungen"),
                         font(kUiDisplay, 12.f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), innerX0 + 2.f * ps, histY0,
                         D2D1::ColorF(0xA4ACB8, 0.85f));
            float hy = histY0 + 18.f * ps;
            int shown = 0;
            for (const auto& hItem : pt.history) {
                if (hy + 18.f * ps > bodyY1 || shown >= 4) break;
                const std::wstring sign = hItem.outgoing ? L"-" : L"+";
                std::wstring leftTxt;
                if (hItem.kind == PhoneTradeKind::BuckMeBank || hItem.kind == PhoneTradeKind::PocketCash) {
                    leftTxt = sign + fmtUsdW(hItem.cashAmount, de_) + L" · " + wide(phoneTradeKindName(hItem.kind, de_));
                } else {
                    leftTxt = (hItem.outgoing ? L"→ " : L"← ") + wide(phoneWeaponDisplayName(hItem.itemHash, de_));
                }
                const std::wstring rightTxt = hItem.ok
                    ? (hItem.pocketFallback ? tr(L"Pocket*", L"Bar*") : tr(L"Done", L"OK"))
                    : tr(L"Refund", L"Zurück");
                kit_.textMid(g, clipTextW(leftTxt, 23), font(kUi, 12.f * ps), innerX0 + 2.f * ps, hy,
                             hItem.ok ? white(0.90f) : muted());
                kit_.textMid(g, rightTxt, font(kUi, 11.5f * ps), innerX1 - 2.f * ps, hy,
                             hItem.ok ? cashGreen() : amber(), 2);
                hy += 19.f * ps;
                ++shown;
            }
            if (shown == 0) {
                kit_.textMid(g, tr(L"No transfers yet", L"Noch keine Buchungen"), font(kUi, 12.f * ps),
                             innerX0 + 2.f * ps, hy, D2D1::ColorF(0x8C95A6, 0.78f));
            }
        }
    } else if (phoneTab_ == 1) {
        // ---- TAB 1: Weapons, Attachments & Ammo ----
        const bool distOk = phoneTradeDistanceOk(PhoneTradeKind::Weapon, pt.maxHandoverDistM, pt.partnerDistM,
                                                 pt.sameVehicle);
        const std::wstring rangeLine = !pt.partnerConnected
            ? tr(L"Partner offline", L"Partner nicht verbunden")
            : (pt.maxHandoverDistM <= 0.f
                   ? tr(L"Handover · Everywhere", L"Übergabe · Überall")
                   : (pt.sameVehicle
                          ? tr(L"Same vehicle · Ready", L"Selbes Fahrzeug · Bereit")
                          : (fmtDistW(pt.partnerDistM, de_) +
                             (distOk ? tr(L" · Ready", L" · Bereit") : tr(L" · Too far", L" · Zu weit")))));
        kit_.textMid(g, rangeLine, font(kUi, 12.f * ps), innerX0 + 2.f * ps, bodyY0 + 6.f * ps,
                     (pt.partnerConnected && distOk) ? cashGreen() : amber());

        const int nIn = static_cast<int>(pt.incomingOffers.size());
        const int nOut = static_cast<int>(pt.outgoingEscrows.size());
        const int nWeap = static_cast<int>(pt.localWeapons.size());
        const int nAmmo = static_cast<int>(pt.localAmmo.size());
        const int total = nIn + nOut + nWeap + nAmmo;

        float y = bodyY0 + 22.f * ps;
        const float itemH = 38.f * ps;
        const float itemGap = 5.f * ps;
        const float listBottom = bodyY1 - 42.f * ps;
        const int maxVis = std::clamp(static_cast<int>((listBottom - y) / (itemH + itemGap)), 1, 8);
        const int scroll = std::max(0, std::min(phoneTab1Sel_ - maxVis / 2, std::max(0, total - maxVis)));
        phoneTab1Scroll_ = scroll;

        if (total == 0) {
            kit_.textMid(g, tr(L"No weapons or ammo found", L"Keine Waffen oder Munition"), font(kUi, 13.f * ps),
                         innerX0 + 2.f * ps, y + 16.f * ps, D2D1::ColorF(0x8C95A6, 0.85f));
        } else {
            for (int i = scroll; i < total && (i - scroll) < maxVis; ++i) {
                const int visIdx = i - scroll;
                const bool sel = (i == phoneTab1Sel_);
                const D2D1_RECT_F ir = D2D1::RectF(innerX0, y, innerX1, y + itemH);
                phoneRectListItems_[visIdx] = ir;
                const auto rr = D2D1::RoundedRect(ir, 12.f * ps, 12.f * ps);
                int idx = i;
                std::wstring title, sub;
                D2D1_COLOR_F accentCol = D2D1::ColorF(0x70A8FF);

                if (idx < nIn) {
                    const auto& off = pt.incomingOffers[static_cast<size_t>(idx)];
                    accentCol = cashGreen();
                    if (off.kind == PhoneTradeKind::Weapon) {
                        title = tr(L"Offer: ", L"Angebot: ") + wide(phoneWeaponDisplayName(off.weapon.weaponHash, de_));
                        sub = L"+" + std::to_wstring(off.weapon.attachments.size()) +
                              tr(L" mods · ", L" Aufsätze · ") +
                              std::to_wstring(off.weapon.clipAmmo + off.weapon.reserveAmmo);
                    } else {
                        title = tr(L"Offer: ", L"Angebot: ") + std::to_wstring(off.ammoCount) + L"x " +
                                wide(phoneAmmoDisplayName(off.ammoTypeHash, de_));
                        sub = tr(L"Tap / Enter accept · Del decline", L"Enter: Annehmen · Entf: Ablehnen");
                    }
                } else if ((idx -= nIn) < nOut) {
                    const auto& esc = pt.outgoingEscrows[static_cast<size_t>(idx)];
                    accentCol = amber();
                    title = tr(L"Pending: ", L"Wartet: ") +
                            wide(esc.kind == PhoneTradeKind::Weapon
                                     ? phoneWeaponDisplayName(esc.weapon.weaponHash, de_)
                                     : phoneAmmoDisplayName(esc.ammoTypeHash, de_));
                    sub = tr(L"Escrowed · Enter to cancel", L"Treuhand · Enter zum Abbruch");
                } else if ((idx -= nOut) < nWeap) {
                    const auto& weap = pt.localWeapons[static_cast<size_t>(idx)];
                    accentCol = weap.equipped ? buckMePurple() : D2D1::ColorF(0x52B8FF);
                    title = (weap.equipped ? L"● " : L"") + wide(weap.displayName);
                    sub = L"+" + std::to_wstring(weap.attachments.size()) + tr(L" mods · ", L" Aufsätze · ") +
                          std::to_wstring(weap.clipAmmo) + L"/" + std::to_wstring(weap.reserveAmmo);
                } else {
                    idx -= nWeap;
                    const auto& am = pt.localAmmo[static_cast<size_t>(idx)];
                    accentCol = buckMePurple();
                    title = wide(am.displayName);
                    sub = std::to_wstring(am.count) + tr(L" owned · sends 30", L" vorrätig · sendet 30");
                }

                g.dc->FillRoundedRectangle(rr, kit_.solid(sel ? withA(accentCol, 0.24f) : fruitCardBg()));
                g.dc->DrawRoundedRectangle(rr, kit_.solid(sel ? withA(accentCol, 0.90f) : fruitHairline()),
                                           sel ? 1.4f * ps : 0.9f * ps);
                kit_.textMid(g, clipTextW(title, 25), font(kUiDisplay, 12.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD),
                             innerX0 + 11.f * ps, y + 12.f * ps, white(0.96f));
                kit_.textMid(g, clipTextW(sub, 33), font(kUi, 11.f * ps), innerX0 + 11.f * ps, y + 27.f * ps,
                             D2D1::ColorF(0xA4ACB8, 0.88f));
                y += itemH + itemGap;
            }
        }

        const float btnY0 = bodyY1 - 36.f * ps;
        const float btnH = 34.f * ps;
        if (nIn > 0 && phoneTab1Sel_ < nIn) {
            const float bw = (innerW - 8.f * ps) * 0.5f;
            phoneRectPrimaryBtn_ = D2D1::RectF(innerX0, btnY0, innerX0 + bw, btnY0 + btnH);
            phoneRectSecondaryBtn_ = D2D1::RectF(innerX0 + bw + 8.f * ps, btnY0, innerX1, btnY0 + btnH);
            g.dc->FillRoundedRectangle(D2D1::RoundedRect(phoneRectPrimaryBtn_, btnH * 0.5f, btnH * 0.5f),
                                       kit_.solid(D2D1::ColorF(0x239E64, 0.92f)));
            kit_.textMid(g, tr(L"Accept", L"Annehmen"), font(kUiDisplay, 12.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD),
                         innerX0 + bw * 0.5f, btnY0 + btnH * 0.5f, white(1.f), 1);
            g.dc->FillRoundedRectangle(D2D1::RoundedRect(phoneRectSecondaryBtn_, btnH * 0.5f, btnH * 0.5f),
                                       kit_.solid(withA(toneColor(Tone::Error), 0.72f)));
            kit_.textMid(g, tr(L"Decline", L"Ablehnen"), font(kUiDisplay, 12.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD),
                         innerX0 + bw + 8.f * ps + bw * 0.5f, btnY0 + btnH * 0.5f, white(1.f), 1);
        } else if (total > 0) {
            phoneRectPrimaryBtn_ = D2D1::RectF(innerX0, btnY0, innerX1, btnY0 + btnH);
            const bool isCancel = (phoneTab1Sel_ >= nIn && phoneTab1Sel_ < nIn + nOut);
            g.dc->FillRoundedRectangle(D2D1::RoundedRect(phoneRectPrimaryBtn_, btnH * 0.5f, btnH * 0.5f),
                                       kit_.solid(isCancel ? amber(0.85f) : D2D1::ColorF(0x743BE0, 0.94f)));
            kit_.textMid(g, isCancel ? tr(L"Cancel & Refund", L"Abbrechen & Erstattung")
                                     : tr(L"Send to Partner", L"An Partner übergeben"),
                         font(kUiDisplay, 12.5f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD), (innerX0 + innerX1) * 0.5f,
                         btnY0 + btnH * 0.5f, white(1.f), 1);
        }
    } else {
        // ---- TAB 2: Partner & Shortcut Actions ----
        const float infoH = 60.f * ps;
        const auto infoBox = D2D1::RoundedRect(D2D1::RectF(innerX0, bodyY0, innerX1, bodyY0 + infoH), 14.f * ps, 14.f * ps);
        g.dc->FillRoundedRectangle(infoBox, kit_.solid(fruitCardBg()));
        g.dc->DrawRoundedRectangle(infoBox, kit_.solid(fruitHairline()), 1.0f * ps);
        const std::wstring pName = pt.partnerConnected
            ? (view_->peerName.empty() ? wide(view_->peerLead) : wide(view_->peerName))
            : tr(L"No Partner Connected", L"Kein Partner verbunden");
        kit_.textMid(g, clipTextW(pName, 20), font(kUiDisplay, 15.f * ps, DWRITE_FONT_WEIGHT_SEMI_BOLD),
                     innerX0 + 12.f * ps, bodyY0 + 20.f * ps, white(0.98f));
        const std::wstring pSub = pt.partnerConnected
            ? (fmtDistW(pt.partnerDistM, de_) + L" · " +
               (pt.peerBuckMeOpen ? L"BuckMe" : (pt.peerPhoneOpen ? tr(L"On phone", L"Am Handy") : tr(L"Active", L"Aktiv"))))
            : tr(L"Open F4 menu to host or join", L"F4-Menü für Host / Beitreten öffnen");
        kit_.textMid(g, pSub, font(kUi, 12.f * ps), innerX0 + 12.f * ps, bodyY0 + 42.f * ps,
                     pt.partnerConnected ? cashGreen() : D2D1::ColorF(0x8C95A6, 0.85f));

        const std::wstring menuItems[5] = {
            tr(L"LuzLink Co-op Menu (F4)", L"LuzLink Koop-Menü (F4)"),
            pt.luzMenuAvailable ? tr(L"LuzMenu (F2)", L"LuzMenu (F2)") : tr(L"LuzMenu (not installed)", L"LuzMenu (fehlt)"),
            tr(L"Fly to Partner", L"Zum Partner fliegen"),
            tr(L"Swap Lucia / Jason", L"Lucia / Jason tauschen"),
            tr(L"Close App", L"App schließen"),
        };
        const float grpY = bodyY0 + infoH + 10.f * ps;
        const float mh = 35.f * ps;
        const auto mGrp = D2D1::RoundedRect(D2D1::RectF(innerX0, grpY, innerX1, grpY + mh * 5.f), 14.f * ps, 14.f * ps);
        g.dc->FillRoundedRectangle(mGrp, kit_.solid(fruitCardBg()));
        g.dc->DrawRoundedRectangle(mGrp, kit_.solid(fruitHairline()), 1.0f * ps);

        for (int i = 0; i < 5; ++i) {
            const float my = grpY + static_cast<float>(i) * mh;
            const bool sel = (phoneTab2Sel_ == i);
            const bool enabled =
                (i == 0 || i == 4) || (i == 1 && pt.luzMenuAvailable) || ((i == 2 || i == 3) && pt.partnerConnected);
            const D2D1_RECT_F mr = D2D1::RectF(innerX0, my, innerX1, my + mh);
            phoneRectMenuItems_[i] = mr;
            if (sel) {
                phoneRectPrimaryBtn_ = mr;
                g.dc->FillRoundedRectangle(D2D1::RoundedRect(mr, 10.f * ps, 10.f * ps),
                                           kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.11f)));
            }
            if (i > 0) {
                g.dc->DrawLine({innerX0 + 12.f * ps, my}, {innerX1 - 12.f * ps, my}, kit_.solid(fruitHairline()),
                               0.8f * ps);
            }
            kit_.textMid(g, menuItems[i], font(kUi, 13.f * ps), innerX0 + 12.f * ps, my + mh * 0.5f,
                         white(enabled ? 0.96f : 0.40f));
            kit_.textMid(g, L"›", font(kUiDisplay, 15.f * ps), innerX1 - 12.f * ps, my + mh * 0.5f,
                         white(enabled ? 0.45f : 0.18f), 2);
        }
    }

    // Bottom status line + fruitOS Home Indicator Bar
    const float footY = py1 - footerH;
    if (!pt.lastStatusText.empty()) {
        kit_.textMid(g, clipTextW(wide(pt.lastStatusText), 34), font(kUi, 11.f * ps), (px0 + px1) * 0.5f,
                     footY + 10.f * ps, pt.lastStatusError ? toneColor(Tone::Error) : cashGreen(), 1);
    } else {
        const std::wstring hint = tr(L"Q/E Tab · Enter OK · Esc Back", L"Q/E Tab · Enter OK · Esc Zurück");
        kit_.textMid(g, hint, font(kUi, 10.5f * ps), (px0 + px1) * 0.5f, footY + 11.f * ps,
                     D2D1::ColorF(0x9099AA, 0.72f), 1);
    }

    const float homeW = phoneW * 0.36f;
    const float homeH = 4.f * ps;
    const float homeX0 = (px0 + px1 - homeW) * 0.5f;
    const float homeY0 = py1 - 13.f * ps;
    g.dc->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(homeX0, homeY0, homeX0 + homeW, homeY0 + homeH),
                                                 homeH * 0.5f, homeH * 0.5f),
                               kit_.solid(D2D1::ColorF(1.f, 1.f, 1.f, 0.42f)));

    g.dc->PopAxisAlignedClip();
}

}  // namespace luzlink
