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

D2D1_COLOR_F buckMePurple() { return D2D1::ColorF(0x9C5BFF); }
D2D1_COLOR_F buckMeDeep() { return D2D1::ColorF(0x5E2CA5); }
D2D1_COLOR_F cashGreen() { return D2D1::ColorF(0x3CD67F); }

}  // namespace

void Card::tickPhoneTrade(double t) {
    const auto& pt = view_->phoneTrade;
    const bool suppress = isOpen_ || chatWant_.load(std::memory_order_acquire) || pauseMapHideHud_ ||
                          feed().card == 1 || feed().card == 2;
    const bool showApp = pt.enabled && pt.appOpen && !suppress;
    const bool showBuckMe = pt.enabled && !showApp && pt.buckMeActive && pt.buckMePrompt && !suppress;
    const bool showDock = pt.enabled && !showApp && !showBuckMe && pt.phoneActive && !suppress;
    const bool anyUi = showApp || showBuckMe || showDock;

    const bool prevActive = phoneUiActive_.exchange(anyUi, std::memory_order_acq_rel);
    if (anyUi && !prevActive) wake();

    if (pt.appOpen && phoneTab_ != pt.activeTab) {
        phoneTab_ = std::min<uint8_t>(pt.activeTab, 2);
    }

    // Clamp Tab 1 list selection cleanly to current live counts.
    const int tab1Total = static_cast<int>(pt.incomingOffers.size() + pt.outgoingEscrows.size() +
                                           pt.localWeapons.size() + pt.localAmmo.size());
    if (tab1Total <= 0) phoneTab1Sel_ = 0;
    else phoneTab1Sel_ = std::clamp(phoneTab1Sel_, 0, tab1Total - 1);

    // Mouse click handling for in-phone tiles, BuckMe banner & smartphone app controls (zero game natives!).
    const bool lmbDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool lmbPressed = lmbDown && !phoneLmbWasDown_;
    phoneLmbWasDown_ = lmbDown;

    if (!anyUi || !lmbPressed || (t - lastPhoneClickAt_) < 0.25) return;

    POINT cur{};
    HWND fg = GetForegroundWindow();
    if (!fg || !GetCursorPos(&cur) || !ScreenToClient(fg, &cur)) return;
    const float mx = static_cast<float>(cur.x);
    const float my = static_cast<float>(cur.y);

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
        if (ptInRect(mx, my, phoneRectPrimaryBtn_)) {
            lastPhoneClickAt_ = t;
            if (phoneTab_ == 0) phoneTab0Row_ = 3;  // Send button always corresponds to row 3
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
    phoneRectPrimaryBtn_ = {};
    phoneRectSecondaryBtn_ = {};

    const auto& pt = view_->phoneTrade;
    const bool suppress = isOpen_ || chatWant_.load(std::memory_order_acquire) || pauseMapHideHud_ ||
                          feed().card == 1 || feed().card == 2;
    if (!pt.enabled || suppress || w <= 0.f || h <= 0.f) return;

    const float s = kit_.scale();

    // Anchor cleanly onto the right-bottom GTA VI smartphone display rect with aspect-safe portrait proportions.
    const float rawH = std::clamp((pt.phoneY1 - pt.phoneY0) * h, 420.f * s, h * 0.72f);
    const float phoneW = std::clamp(rawH * 0.56f, 290.f * s, 390.f * s);
    const float phoneH = std::clamp(rawH, 460.f * s, h - 80.f * s);
    const float px1 = std::min(w - 28.f * s, pt.phoneX1 * w);
    const float px0 = std::max(28.f * s, px1 - phoneW);
    const float py1 = std::min(h - 28.f * s, pt.phoneY1 * h);
    const float py0 = std::max(28.f * s, py1 - phoneH);

    // ---- Mode B: Native BuckMe Quick Trigger Banner (UiPaymentApp 0xAFA5C049 active!) ----
    if (!pt.appOpen && pt.buckMeActive && pt.buckMePrompt) {
        const float bh = 70.f * s;
        const float bx0 = px0 + 10.f * s, bx1 = px1 - 10.f * s;
        const float by1 = py1 - 16.f * s, by0 = by1 - bh;
        phoneRectBuckMeBanner_ = D2D1::RectF(bx0, by0, bx1, by1);

        const auto box = D2D1::RoundedRect(phoneRectBuckMeBanner_, 16.f * s, 16.f * s);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x1D1136, 0.94f)));
        g.dc->DrawRoundedRectangle(box, kit_.solid(withA(buckMePurple(), 0.90f)), 2.0f * s);
        paintLuzAccentBar(g, bx0 + 14.f * s, by0 + 2.f * s, bx1 - 14.f * s, 2.5f * s, 1.f, false);

        const std::wstring title = tr(L"BuckMe Co-op Transfer", L"BuckMe Koop-Überweisung");
        const std::wstring partner = view_->peerName.empty() ? tr(L"Partner", L"Partner") : wide(view_->peerName);
        const std::wstring sub = pt.partnerConnected
            ? (tr(L"Send to ", L"An ") + clipTextW(partner, 14) + tr(L"  ·  Bank ", L"  ·  Konto ") +
               fmtUsdW(pt.bankCash, de_))
            : tr(L"Open LuzLink Phone App  ·  Bank & Cash", L"LuzLink Handy-App öffnen  ·  Konto & Bar");

        kit_.textMid(g, title, heading(16.f, s), bx0 + 16.f * s, by0 + 24.f * s, white(0.98f));
        kit_.textMid(g, sub, font(kUi, 13.5f * s), bx0 + 16.f * s, by0 + 48.f * s, withA(rgba(kAqua), 0.92f));

        // Keycap [L] pill on right.
        const auto kp = D2D1::RoundedRect(D2D1::RectF(bx1 - 42.f * s, by0 + 20.f * s, bx1 - 12.f * s, by0 + 50.f * s),
                                          9.f * s, 9.f * s);
        g.dc->FillRoundedRectangle(kp, kit_.solid(withA(buckMePurple(), 0.35f)));
        g.dc->DrawRoundedRectangle(kp, kit_.solid(withA(buckMePurple(), 0.95f)), 1.4f * s);
        kit_.textMid(g, L"L", heading(15.f, s), bx1 - 27.f * s, by0 + 35.f * s, white(1.f), 1);
        return;
    }

    // ---- Mode A: 2-Tile In-Phone Homescreen Dock (LuzLink + optional LuzMenu) ----
    if (!pt.appOpen && pt.phoneActive) {
        if (!pt.nativeTiles) {
            // Safe 1-line context prompt fallback when native_tiles=0.
            const float bh = 36.f * s;
            const float bx0 = px0 + 14.f * s, bx1 = px1 - 14.f * s;
            const float by1 = py1 - 18.f * s, by0 = by1 - bh;
            phoneRectTileLuzLink_ = D2D1::RectF(bx0, by0, bx1, by1);
            const auto pill = D2D1::RoundedRect(phoneRectTileLuzLink_, 12.f * s, 12.f * s);
            g.dc->FillRoundedRectangle(pill, kit_.solid(D2D1::ColorF(0x141122, 0.90f)));
            g.dc->DrawRoundedRectangle(pill, kit_.solid(withA(rgba(kAqua), 0.72f)), 1.4f * s);
            const std::wstring txt = pt.unreadBadgeCount > 0
                ? (tr(L"L  ·  LuzLink Phone (", L"L  ·  LuzLink Handy (") + std::to_wstring(pt.unreadBadgeCount) + L")")
                : tr(L"L  ·  LuzLink Phone App", L"L  ·  LuzLink Handy-App");
            kit_.textMid(g, txt, font(kUi, 14.5f * s), (bx0 + bx1) * 0.5f, (by0 + by1) * 0.5f, white(0.95f), 1);
            return;
        }

        const bool showLm = pt.luzMenuTile && pt.luzMenuAvailable;
        const float tileSize = 62.f * s;
        const float tileGap = 18.f * s;
        const float labelH = 22.f * s;
        const float dockW = (showLm ? (tileSize * 2.f + tileGap) : tileSize) + 34.f * s;
        const float dockH = tileSize + labelH + 22.f * s;
        const float dx0 = px0 + (phoneW - dockW) * 0.5f;
        const float dy1 = py1 - 18.f * s;
        const float dy0 = dy1 - dockH;

        const auto dockBg = D2D1::RoundedRect(D2D1::RectF(dx0, dy0, dx0 + dockW, dy1), 20.f * s, 20.f * s);
        g.dc->FillRoundedRectangle(dockBg, kit_.solid(D2D1::ColorF(0x120E20, 0.86f)));
        g.dc->DrawRoundedRectangle(dockBg, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.25f)), 1.4f * s);

        // Tile 1: LuzLink Smartphone App
        const float t1x = dx0 + 17.f * s;
        const float t1y = dy0 + 11.f * s;
        phoneRectTileLuzLink_ = D2D1::RectF(t1x, t1y, t1x + tileSize, t1y + tileSize + labelH);
        const auto t1r = D2D1::RoundedRect(D2D1::RectF(t1x, t1y, t1x + tileSize, t1y + tileSize), 15.f * s, 15.f * s);
        g.dc->FillRoundedRectangle(t1r, kit_.solid(D2D1::ColorF(0x281548, 0.96f)));
        g.dc->DrawRoundedRectangle(t1r, kit_.solid(rgba(kPink)), 2.0f * s);
        paintLuzAccentBar(g, t1x + 8.f * s, t1y + 4.f * s, t1x + tileSize - 8.f * s, 3.0f * s, 1.f, false);
        kit_.textMid(g, L"LL", heading(23.f, s), t1x + tileSize * 0.5f, t1y + tileSize * 0.44f, white(1.f), 1);
        kit_.textMid(g, L"[L]", font(kUi, 11.5f * s), t1x + tileSize * 0.5f, t1y + tileSize * 0.78f,
                     withA(rgba(kAqua), 0.92f), 1);
        kit_.textMid(g, L"LuzLink", font(kUi, 12.5f * s), t1x + tileSize * 0.5f, t1y + tileSize + 12.f * s,
                     white(0.95f), 1);

        // Live pulsing red notification badge when incoming offers or unread transfers exist!
        const uint32_t badgeCount = pt.unreadBadgeCount + static_cast<uint32_t>(pt.incomingOffers.size());
        if (badgeCount > 0) {
            const float pulse = 1.0f + 0.08f * static_cast<float>(std::sin(t * 5.0));
            const float br = 11.5f * s * pulse;
            const float bcx = t1x + tileSize - 3.f * s;
            const float bcy = t1y + 3.f * s;
            g.dc->FillEllipse(D2D1::Ellipse({bcx, bcy}, br, br), kit_.solid(D2D1::ColorF(0xF03850, 0.98f)));
            g.dc->DrawEllipse(D2D1::Ellipse({bcx, bcy}, br, br), kit_.solid(white(0.9f)), 1.4f * s);
            const std::wstring bTxt = badgeCount > 9 ? L"9+" : std::to_wstring(badgeCount);
            kit_.textMid(g, bTxt, heading(11.5f, s), bcx, bcy, white(1.f), 1);
        }

        // Tile 2: LuzMenu (shown only when LuzMenu.asi is loaded & exports luzMenuToggle)
        if (showLm) {
            const float t2x = t1x + tileSize + tileGap;
            const float t2y = t1y;
            phoneRectTileLuzMenu_ = D2D1::RectF(t2x, t2y, t2x + tileSize, t2y + tileSize + labelH);
            const auto t2r = D2D1::RoundedRect(D2D1::RectF(t2x, t2y, t2x + tileSize, t2y + tileSize), 15.f * s, 15.f * s);
            g.dc->FillRoundedRectangle(t2r, kit_.solid(D2D1::ColorF(0x14243B, 0.96f)));
            g.dc->DrawRoundedRectangle(t2r, kit_.solid(rgba(kAqua)), 2.0f * s);
            kit_.textMid(g, L"LM", heading(23.f, s), t2x + tileSize * 0.5f, t2y + tileSize * 0.44f, white(1.f), 1);
            kit_.textMid(g, L"[M]", font(kUi, 11.5f * s), t2x + tileSize * 0.5f, t2y + tileSize * 0.78f,
                         withA(rgba(kPink), 0.92f), 1);
            kit_.textMid(g, L"LuzMenu", font(kUi, 12.5f * s), t2x + tileSize * 0.5f, t2y + tileSize + 12.f * s,
                         white(0.95f), 1);
        }
        return;
    }

    if (!pt.appOpen) return;

    // ---- Mode C: Full 3-Tab luzui Smartphone App anchored inside the phone display viewport ----
    const auto frame = D2D1::RoundedRect(D2D1::RectF(px0, py0, px1, py1), 24.f * s, 24.f * s);
    g.dc->FillRoundedRectangle(frame, kit_.solid(D2D1::ColorF(0x110E20, 0.96f)));
    g.dc->DrawRoundedRectangle(frame, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.30f)), 2.0f * s);
    paintLuzAccentBar(g, px0 + 22.f * s, py0 + 2.5f * s, px1 - 22.f * s, 3.0f * s, 1.f, false);

    // Status bar
    const float pad = 14.f * s;
    const float innerX0 = px0 + pad;
    const float innerX1 = px1 - pad;
    const float innerW = innerX1 - innerX0;
    const float statusY = py0 + 18.f * s;
    kit_.textMid(g, L"LUZLINK OS", heading(13.f, s), innerX0, statusY, withA(rgba(kAqua), 0.92f));
    const std::wstring netBadge = pt.partnerConnected
        ? (L"5G  ·  " + std::to_wstring(static_cast<int>(view_->rttMs + 0.5f)) + L" ms")
        : tr(L"OFFLINE", L"GETRENNT");
    kit_.textMid(g, netBadge, font(kUi, 12.5f * s), innerX1, statusY,
                 pt.partnerConnected ? cashGreen() : muted(), 2);

    // 3 App Tabs
    const float tabY0 = py0 + 34.f * s;
    const float tabH = 30.f * s;
    const float tabGap = 6.f * s;
    const float tabW = (innerW - tabGap * 2.f) / 3.f;
    const wchar_t* tabLabels[3] = {
        tr(L"BuckMe", L"BuckMe").c_str(),
        tr(L"Weapons", L"Waffen").c_str(),
        tr(L"Menus", L"Menüs").c_str(),
    };
    // Avoid dangling pointer to temporary std::wstring!
    const std::wstring tabStrs[3] = {
        tr(L"BuckMe", L"BuckMe"),
        pt.incomingOffers.empty() ? tr(L"Weapons", L"Waffen")
                                  : (tr(L"Weapons (", L"Waffen (") + std::to_wstring(pt.incomingOffers.size()) + L")"),
        tr(L"Menus", L"Menüs"),
    };
    (void)tabLabels;
    for (int i = 0; i < 3; ++i) {
        const float tx0 = innerX0 + static_cast<float>(i) * (tabW + tabGap);
        phoneRectTabs_[i] = D2D1::RectF(tx0, tabY0, tx0 + tabW, tabY0 + tabH);
        const bool sel = (phoneTab_ == static_cast<uint8_t>(i));
        const auto trRect = D2D1::RoundedRect(phoneRectTabs_[i], 10.f * s, 10.f * s);
        const D2D1_COLOR_F bg = sel ? withA(i == 0 ? buckMePurple() : rgba(kAqua), 0.30f)
                                    : D2D1::ColorF(0x1C1732, 0.78f);
        const D2D1_COLOR_F br = sel ? (i == 0 ? buckMePurple() : rgba(kAqua)) : D2D1::ColorF(0xF5DFFF, 0.16f);
        g.dc->FillRoundedRectangle(trRect, kit_.solid(bg));
        g.dc->DrawRoundedRectangle(trRect, kit_.solid(br), sel ? 1.6f * s : 1.0f * s);
        kit_.textMid(g, tabStrs[i], heading(12.5f, s), tx0 + tabW * 0.5f, tabY0 + tabH * 0.5f,
                     sel ? white(1.f) : muted(), 1);
    }

    const float bodyY0 = tabY0 + tabH + 10.f * s;
    const float footerH = 44.f * s;
    const float bodyY1 = py1 - footerH - 8.f * s;

    // ---- TAB 0: BuckMe Co-op & Bargeld ----
    if (phoneTab_ == 0) {
        // Dual balance cards
        const float cardH = 54.f * s;
        const float halfW = (innerW - 8.f * s) * 0.5f;
        const auto bankRect = D2D1::RoundedRect(D2D1::RectF(innerX0, bodyY0, innerX0 + halfW, bodyY0 + cardH),
                                                12.f * s, 12.f * s);
        g.dc->FillRoundedRectangle(bankRect, kit_.solid(D2D1::ColorF(0x21143B, 0.90f)));
        g.dc->DrawRoundedRectangle(bankRect, kit_.solid(withA(buckMePurple(), phoneUseBank_ ? 0.95f : 0.35f)),
                                   phoneUseBank_ ? 1.8f * s : 1.0f * s);
        kit_.textMid(g, tr(L"BUCKME BANK", L"BUCKME KONTO"), heading(10.5f, s), innerX0 + 10.f * s,
                     bodyY0 + 16.f * s, withA(buckMePurple(), 0.95f));
        kit_.textMid(g, pt.hasBank ? fmtUsdW(pt.bankCash, de_) : L"$0*", heading(16.5f, s), innerX0 + 10.f * s,
                     bodyY0 + 38.f * s, white(0.98f));

        const float pxCard = innerX0 + halfW + 8.f * s;
        const auto pockRect = D2D1::RoundedRect(D2D1::RectF(pxCard, bodyY0, innerX1, bodyY0 + cardH), 12.f * s, 12.f * s);
        g.dc->FillRoundedRectangle(pockRect, kit_.solid(D2D1::ColorF(0x112722, 0.90f)));
        g.dc->DrawRoundedRectangle(pockRect, kit_.solid(withA(cashGreen(), !phoneUseBank_ ? 0.95f : 0.35f)),
                                   !phoneUseBank_ ? 1.8f * s : 1.0f * s);
        kit_.textMid(g, tr(L"POCKET CASH", L"BARGELD"), heading(10.5f, s), pxCard + 10.f * s, bodyY0 + 16.f * s,
                     cashGreen());
        kit_.textMid(g, pt.hasPocket ? fmtUsdW(pt.pocketCash, de_) : L"—", heading(16.5f, s), pxCard + 10.f * s,
                     bodyY0 + 38.f * s, white(0.98f));

        // 4 interactive rows: Channel, Amount, Memo, Send
        const float rowY0 = bodyY0 + cardH + 10.f * s;
        const float rowH = 34.f * s;
        const float rowGap = 6.f * s;

        auto drawOptRow = [&](int idx, const std::wstring& lbl, const std::wstring& val, D2D1_COLOR_F accentCol) {
            const float ry = rowY0 + static_cast<float>(idx) * (rowH + rowGap);
            const bool hl = (phoneTab0Row_ == idx);
            const auto rr = D2D1::RoundedRect(D2D1::RectF(innerX0, ry, innerX1, ry + rowH), 10.f * s, 10.f * s);
            g.dc->FillRoundedRectangle(rr, kit_.solid(hl ? withA(accentCol, 0.22f) : D2D1::ColorF(0x1A152E, 0.85f)));
            g.dc->DrawRoundedRectangle(rr, kit_.solid(hl ? accentCol : D2D1::ColorF(0xF5DFFF, 0.14f)),
                                       hl ? 1.6f * s : 1.0f * s);
            kit_.textMid(g, lbl, font(kUi, 13.f * s), innerX0 + 10.f * s, ry + rowH * 0.5f, muted());
            kit_.textMid(g, val, heading(13.5f, s), innerX1 - 10.f * s, ry + rowH * 0.5f, white(0.98f), 2);
        };

        const PhoneTradeKind curKind = phoneUseBank_ ? PhoneTradeKind::BuckMeBank : PhoneTradeKind::PocketCash;
        const bool distOk = phoneTradeDistanceOk(curKind, pt.maxHandoverDistM, pt.partnerDistM, pt.sameVehicle);
        const std::wstring chVal = phoneUseBank_
            ? tr(L"BuckMe (Map-wide)", L"BuckMe (Kartenweit)")
            : (distOk ? tr(L"Pocket (In range)", L"Bargeld (Nah)") : tr(L"Pocket (Too far)", L"Bargeld (Zu weit)"));
        drawOptRow(0, tr(L"Channel", L"Konto"), chVal, phoneUseBank_ ? buckMePurple() : cashGreen());

        const uint32_t amt = std::min(kPresetAmounts[phoneAmountIdx_], pt.maxCashTx);
        drawOptRow(1, tr(L"Amount", L"Betrag"), L"◀  " + fmtUsdW(amt, de_) + L"  ▶", rgba(kAqua));

        const std::wstring noteLbl = wide(de_ ? kNotePresets[phoneNoteIdx_].de : kNotePresets[phoneNoteIdx_].en);
        drawOptRow(2, tr(L"Memo", L"Zweck"), noteLbl.empty() ? tr(L"(None)", L"(Ohne)") : noteLbl, rgba(kPink));

        // Send button (row 3)
        const float sendY = rowY0 + 3.f * (rowH + rowGap) + 2.f * s;
        const float sendH = 38.f * s;
        phoneRectPrimaryBtn_ = D2D1::RectF(innerX0, sendY, innerX1, sendY + sendH);
        const bool sendHl = (phoneTab0Row_ == 3);
        const bool canSend = pt.partnerConnected && distOk;
        const D2D1_COLOR_F btnCol = phoneUseBank_ ? buckMePurple() : cashGreen();
        const auto srr = D2D1::RoundedRect(phoneRectPrimaryBtn_, 12.f * s, 12.f * s);
        g.dc->FillRoundedRectangle(srr, kit_.solid(withA(btnCol, canSend ? (sendHl ? 0.55f : 0.34f) : 0.14f)));
        g.dc->DrawRoundedRectangle(srr, kit_.solid(withA(btnCol, sendHl ? 1.0f : 0.65f)), sendHl ? 2.0f * s : 1.2f * s);
        const std::wstring sendTxt = pt.partnerConnected
            ? (tr(L"Send ", L"Senden: ") + fmtUsdW(amt, de_))
            : tr(L"Connect to partner first", L"Zuerst mit Partner verbinden");
        kit_.textMid(g, sendTxt, heading(14.5f, s), (innerX0 + innerX1) * 0.5f, sendY + sendH * 0.5f,
                     white(canSend ? 1.f : 0.55f), 1);

        // Recent History strip
        const float histY0 = sendY + sendH + 12.f * s;
        if (histY0 + 24.f * s < bodyY1) {
            kit_.textMid(g, tr(L"RECENT TRANSFERS", L"LETZTE BUCHUNGEN"), heading(11.f, s), innerX0, histY0, muted());
            float hy = histY0 + 18.f * s;
            int shown = 0;
            for (const auto& hItem : pt.history) {
                if (hy + 18.f * s > bodyY1 || shown >= 4) break;
                const std::wstring sign = hItem.outgoing ? L"-" : L"+";
                std::wstring leftTxt;
                if (hItem.kind == PhoneTradeKind::BuckMeBank || hItem.kind == PhoneTradeKind::PocketCash) {
                    leftTxt = sign + fmtUsdW(hItem.cashAmount, de_) + L"  " +
                              wide(phoneTradeKindName(hItem.kind, de_));
                } else {
                    leftTxt = (hItem.outgoing ? L"→ " : L"← ") + wide(phoneWeaponDisplayName(hItem.itemHash, de_));
                }
                const std::wstring rightTxt = hItem.ok
                    ? (hItem.pocketFallback ? tr(L"Pocket*", L"Bar*") : tr(L"OK", L"OK"))
                    : tr(L"Refunded", L"Zurück");
                kit_.textMid(g, clipTextW(leftTxt, 24), font(kUi, 12.5f * s), innerX0, hy,
                             hItem.ok ? white(0.88f) : muted());
                kit_.textMid(g, rightTxt, font(kUi, 12.f * s), innerX1, hy,
                             hItem.ok ? cashGreen() : amber(), 2);
                hy += 20.f * s;
                ++shown;
            }
            if (shown == 0) {
                kit_.textMid(g, tr(L"No transfers yet", L"Noch keine Übertragungen"), font(kUi, 12.5f * s), innerX0,
                             hy, muted());
            }
        }
    } else if (phoneTab_ == 1) {
        // ---- TAB 1: Weapons, Attachments & Ammo ----
        const bool distOk = phoneTradeDistanceOk(PhoneTradeKind::Weapon, pt.maxHandoverDistM, pt.partnerDistM,
                                                 pt.sameVehicle);
        const std::wstring rangeLine = !pt.partnerConnected
            ? tr(L"Partner offline", L"Partner nicht verbunden")
            : (pt.maxHandoverDistM <= 0.f
                   ? tr(L"Handover: Everywhere active", L"Übergabe: Überall aktiv")
                   : (pt.sameVehicle
                          ? tr(L"Same vehicle — Handover ready", L"Im selben Fahrzeug — bereit")
                          : (tr(L"Distance: ", L"Distanz: ") + fmtDistW(pt.partnerDistM, de_) +
                             (distOk ? tr(L" (Ready)", L" (Bereit)") : tr(L" (Too far)", L" (Zu weit)")))));
        kit_.textMid(g, rangeLine, font(kUi, 12.5f * s), innerX0, bodyY0 + 8.f * s,
                     (pt.partnerConnected && distOk) ? cashGreen() : amber());

        const int nIn = static_cast<int>(pt.incomingOffers.size());
        const int nOut = static_cast<int>(pt.outgoingEscrows.size());
        const int nWeap = static_cast<int>(pt.localWeapons.size());
        const int nAmmo = static_cast<int>(pt.localAmmo.size());
        const int total = nIn + nOut + nWeap + nAmmo;

        float y = bodyY0 + 24.f * s;
        const float itemH = 38.f * s;
        const float itemGap = 5.f * s;
        const float listBottom = bodyY1 - 44.f * s;
        const int maxVis = std::max(1, static_cast<int>((listBottom - y) / (itemH + itemGap)));
        const int scroll = std::max(0, std::min(phoneTab1Sel_ - maxVis / 2, std::max(0, total - maxVis)));

        if (total == 0) {
            kit_.textMid(g, tr(L"No weapons or ammo found", L"Keine Waffen oder Munition gefunden"),
                         font(kUi, 13.5f * s), innerX0, y + 16.f * s, muted());
        } else {
            for (int i = scroll; i < total && (i - scroll) < maxVis; ++i) {
                const bool sel = (i == phoneTab1Sel_);
                const auto rr = D2D1::RoundedRect(D2D1::RectF(innerX0, y, innerX1, y + itemH), 10.f * s, 10.f * s);
                int idx = i;
                std::wstring title, sub;
                D2D1_COLOR_F edge = rgba(kAqua);

                if (idx < nIn) {
                    const auto& off = pt.incomingOffers[static_cast<size_t>(idx)];
                    edge = cashGreen();
                    if (off.kind == PhoneTradeKind::Weapon) {
                        title = tr(L"OFFER: ", L"ANGEBOT: ") + wide(phoneWeaponDisplayName(off.weapon.weaponHash, de_));
                        sub = L"+" + std::to_wstring(off.weapon.attachments.size()) +
                              tr(L" mods · ", L" Aufsätze · ") +
                              std::to_wstring(off.weapon.clipAmmo + off.weapon.reserveAmmo) +
                              tr(L" ammo", L" Schuss");
                    } else {
                        title = tr(L"OFFER: ", L"ANGEBOT: ") + std::to_wstring(off.ammoCount) + L"x " +
                                wide(phoneAmmoDisplayName(off.ammoTypeHash, de_));
                        sub = tr(L"Press Enter to accept · Del to decline", L"Enter: Annehmen · Entf: Ablehnen");
                    }
                } else if ((idx -= nIn) < nOut) {
                    const auto& esc = pt.outgoingEscrows[static_cast<size_t>(idx)];
                    edge = amber();
                    title = tr(L"PENDING: ", L"WARTET: ") +
                            wide(esc.kind == PhoneTradeKind::Weapon
                                     ? phoneWeaponDisplayName(esc.weapon.weaponHash, de_)
                                     : phoneAmmoDisplayName(esc.ammoTypeHash, de_));
                    sub = tr(L"Escrowed — Enter to cancel & refund", L"Treuhand — Enter zum Abbrechen");
                } else if ((idx -= nOut) < nWeap) {
                    const auto& weap = pt.localWeapons[static_cast<size_t>(idx)];
                    edge = weap.equipped ? rgba(kPink) : rgba(kAqua);
                    title = (weap.equipped ? L"★ " : L"") + wide(weap.displayName);
                    sub = L"+" + std::to_wstring(weap.attachments.size()) + tr(L" mods · ", L" Aufsätze · ") +
                          std::to_wstring(weap.clipAmmo) + L"/" + std::to_wstring(weap.reserveAmmo);
                } else {
                    idx -= nWeap;
                    const auto& am = pt.localAmmo[static_cast<size_t>(idx)];
                    edge = buckMePurple();
                    title = wide(am.displayName);
                    sub = std::to_wstring(am.count) + tr(L" owned · Enter sends 30", L" vorrätig · Enter gibt 30");
                }

                g.dc->FillRoundedRectangle(rr, kit_.solid(sel ? withA(edge, 0.24f) : D2D1::ColorF(0x1A152E, 0.84f)));
                g.dc->DrawRoundedRectangle(rr, kit_.solid(sel ? edge : D2D1::ColorF(0xF5DFFF, 0.14f)),
                                           sel ? 1.6f * s : 1.0f * s);
                kit_.textMid(g, clipTextW(title, 26), heading(13.f, s), innerX0 + 10.f * s, y + 13.f * s, white(0.96f));
                kit_.textMid(g, clipTextW(sub, 34), font(kUi, 11.5f * s), innerX0 + 10.f * s, y + 28.f * s, muted());
                y += itemH + itemGap;
            }
        }

        // Bottom primary/secondary action buttons for Tab 1
        const float btnY0 = bodyY1 - 36.f * s;
        const float btnH = 34.f * s;
        if (nIn > 0 && phoneTab1Sel_ < nIn) {
            const float bw = (innerW - 8.f * s) * 0.5f;
            phoneRectPrimaryBtn_ = D2D1::RectF(innerX0, btnY0, innerX0 + bw, btnY0 + btnH);
            phoneRectSecondaryBtn_ = D2D1::RectF(innerX0 + bw + 8.f * s, btnY0, innerX1, btnY0 + btnH);
            const auto rAcc = D2D1::RoundedRect(phoneRectPrimaryBtn_, 10.f * s, 10.f * s);
            const auto rDec = D2D1::RoundedRect(phoneRectSecondaryBtn_, 10.f * s, 10.f * s);
            g.dc->FillRoundedRectangle(rAcc, kit_.solid(withA(cashGreen(), 0.36f)));
            g.dc->DrawRoundedRectangle(rAcc, kit_.solid(cashGreen()), 1.5f * s);
            kit_.textMid(g, tr(L"Accept (Enter)", L"Annehmen"), heading(13.f, s), innerX0 + bw * 0.5f,
                         btnY0 + btnH * 0.5f, white(1.f), 1);
            g.dc->FillRoundedRectangle(rDec, kit_.solid(withA(toneColor(Tone::Error), 0.30f)));
            g.dc->DrawRoundedRectangle(rDec, kit_.solid(toneColor(Tone::Error)), 1.5f * s);
            kit_.textMid(g, tr(L"Decline (Del)", L"Ablehnen"), heading(13.f, s), innerX0 + bw + 8.f * s + bw * 0.5f,
                         btnY0 + btnH * 0.5f, white(1.f), 1);
        } else if (total > 0) {
            phoneRectPrimaryBtn_ = D2D1::RectF(innerX0, btnY0, innerX1, btnY0 + btnH);
            const auto rBtn = D2D1::RoundedRect(phoneRectPrimaryBtn_, 10.f * s, 10.f * s);
            const bool isCancel = (phoneTab1Sel_ >= nIn && phoneTab1Sel_ < nIn + nOut);
            const D2D1_COLOR_F bc = isCancel ? amber() : rgba(kAqua);
            g.dc->FillRoundedRectangle(rBtn, kit_.solid(withA(bc, 0.30f)));
            g.dc->DrawRoundedRectangle(rBtn, kit_.solid(bc), 1.5f * s);
            kit_.textMid(g, isCancel ? tr(L"Cancel escrow & refund", L"Abbrechen & zurückholen")
                                     : tr(L"Offer selected to partner (Enter)", L"Auswahl an Partner übergeben"),
                         heading(13.f, s), (innerX0 + innerX1) * 0.5f, btnY0 + btnH * 0.5f, white(1.f), 1);
        }
    } else {
        // ---- TAB 2: Partner, LuzLink F4 & LuzMenu F2 ----
        const float infoH = 66.f * s;
        const auto infoBox = D2D1::RoundedRect(D2D1::RectF(innerX0, bodyY0, innerX1, bodyY0 + infoH), 12.f * s, 12.f * s);
        g.dc->FillRoundedRectangle(infoBox, kit_.solid(D2D1::ColorF(0x1A152E, 0.90f)));
        g.dc->DrawRoundedRectangle(infoBox, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.20f)), 1.2f * s);
        const std::wstring pName = pt.partnerConnected
            ? (view_->peerName.empty() ? wide(view_->peerLead) : wide(view_->peerName))
            : tr(L"Not connected", L"Nicht verbunden");
        kit_.textMid(g, pName, heading(15.5f, s), innerX0 + 12.f * s, bodyY0 + 21.f * s, white(0.98f));
        std::wstring pSub = pt.partnerConnected
            ? (tr(L"Dist ", L"Distanz ") + fmtDistW(pt.partnerDistM, de_) + L"  ·  " +
               (pt.peerBuckMeOpen ? tr(L"In BuckMe", L"In BuckMe")
                                  : (pt.peerPhoneOpen ? tr(L"On phone", L"Am Handy") : tr(L"Active", L"Aktiv"))))
            : tr(L"Start Host / Join via F4 menu", L"Host / Beitreten über F4-Menü starten");
        kit_.textMid(g, pSub, font(kUi, 12.5f * s), innerX0 + 12.f * s, bodyY0 + 45.f * s,
                     pt.partnerConnected ? withA(rgba(kAqua), 0.95f) : muted());

        const std::wstring menuItems[5] = {
            tr(L"Open LuzLink Menu (F4)", L"LuzLink Vollmenü öffnen (F4)"),
            pt.luzMenuAvailable ? tr(L"Open LuzMenu (F2)", L"LuzMenu öffnen (F2)")
                                : tr(L"LuzMenu (not loaded)", L"LuzMenu (nicht geladen)"),
            tr(L"Fly to partner", L"Zum Partner fliegen"),
            tr(L"Swap character (Lucia/Jason)", L"Charakter tauschen (Lucia/Jason)"),
            tr(L"Close Smartphone App", L"Handy-App schließen"),
        };
        float my = bodyY0 + infoH + 12.f * s;
        const float mh = 36.f * s;
        const float mg = 6.f * s;
        for (int i = 0; i < 5; ++i) {
            const bool sel = (phoneTab2Sel_ == i);
            const bool enabled = (i == 0 || i == 4) || (i == 1 && pt.luzMenuAvailable) ||
                                 ((i == 2 || i == 3) && pt.partnerConnected);
            const D2D1_RECT_F mr = D2D1::RectF(innerX0, my, innerX1, my + mh);
            if (sel) phoneRectPrimaryBtn_ = mr;
            const auto rr = D2D1::RoundedRect(mr, 10.f * s, 10.f * s);
            const D2D1_COLOR_F ac = (i == 0) ? rgba(kPink) : (i == 1) ? rgba(kAqua) : buckMePurple();
            g.dc->FillRoundedRectangle(rr, kit_.solid(sel ? withA(ac, 0.28f) : D2D1::ColorF(0x1A152E, 0.84f)));
            g.dc->DrawRoundedRectangle(rr, kit_.solid(sel ? ac : D2D1::ColorF(0xF5DFFF, 0.14f)),
                                       sel ? 1.6f * s : 1.0f * s);
            kit_.textMid(g, menuItems[i], heading(13.5f, s), innerX0 + 12.f * s, my + mh * 0.5f,
                         white(enabled ? 0.98f : 0.42f));
            my += mh + mg;
        }
    }

    // Footer: live status toast + compact controls hint
    const float footY = py1 - footerH;
    g.dc->DrawLine({innerX0, footY}, {innerX1, footY}, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.14f)), 1.0f * s);
    if (!pt.lastStatusText.empty()) {
        kit_.textMid(g, clipTextW(wide(pt.lastStatusText), 38), font(kUi, 11.5f * s), innerX0, footY + 14.f * s,
                     pt.lastStatusError ? toneColor(Tone::Error) : cashGreen());
    }
    const std::wstring hint = tr(L"Q/E Tab · ↑↓ Select · Enter OK · Esc Back",
                                 L"Q/E Tab · ↑↓ Wählen · Enter OK · Esc Zurück");
    kit_.textMid(g, hint, font(kUi, 11.f * s), (innerX0 + innerX1) * 0.5f, footY + 32.f * s, muted(), 1);
}

}  // namespace luzlink
