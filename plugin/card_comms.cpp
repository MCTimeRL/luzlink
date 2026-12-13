// LuzLink card, S10: the partner widget (S10.8) and the chat lines with their input (S10.5), drawn while the card is
// closed. Render thread only, except openChat (any thread).
#include <windows.h>

#include <algorithm>
#include <cmath>

#include "card.h"
#include "ui/style.h"
#include "viewport_proj.h"

namespace luzlink {

using namespace luz::ui;

namespace {

constexpr uint32_t kLineShownMs = 12000, kLineFadeMs = 2000;
constexpr int kLinesClosed = 6, kLinesOpen = 10;

// The partner's colour by lead, as on the blip: Lucia orange, Jason blue.
D2D1_COLOR_F roleColour(int lead) {
    return lead == 2 ? D2D1::ColorF(0x4DA3FF) : lead == 1 ? D2D1::ColorF(0xFF9F45) : rgba(kViolet);
}

std::wstring clipboardLine() {
    std::wstring out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h))) {
            const size_t max = GlobalSize(h) / sizeof(wchar_t);
            for (size_t i = 0; i < max && i < kChatMaxChars * 2 && w[i]; i++) out.push_back(w[i]);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

}  // namespace

void Card::openChat() {
    if (want_.load(std::memory_order_acquire)) return;
    {
        std::lock_guard<std::mutex> l(keysLock_);
        keys_.clear();
    }
    chatResetPending_.store(true, std::memory_order_release);
    chatWant_.store(true, std::memory_order_release);
    bridge_->chatOpen.store(true, std::memory_order_release);
    wake();
}

void Card::closeChat() {
    chatWant_ = false;
    bridge_->chatOpen = false;
    chatFresh_ = true;
}

void Card::chatKeyPressed(const Key& k) {
    if (chatFresh_) chat_.clear(), chatFresh_ = false;
    if (k.vk == VK_ESCAPE || k.vk == VK_GAMEPAD_B) {
        closeChat();
        return;
    }
    if (k.vk == VK_RETURN) {
        const std::string line = cleanChat(chat_);
        if (!line.empty()) bridge_->push({Cmd::Chat, line, 0});
        closeChat();
        return;
    }
    if (k.ctrl && k.vk == 'V') {
        chat_ += utf8(clipboardLine());
        chat_ = cleanChat(chat_);
        return;
    }
    if ((k.ctrl && k.vk == 'A') || (k.ctrl && k.vk == VK_BACK)) {
        chat_.clear();
        return;
    }
    if (k.vk == VK_BACK) {
        utf8Pop(chat_);
        return;
    }
    // Half a surrogate pair cannot be typed on its own.
    if (!k.ctrl && k.ch >= 32 && k.ch != 127 && !(k.ch >= 0xD800 && k.ch <= 0xDFFF) && utf8Length(chat_) < kChatMaxChars)
        chat_ += utf8(std::wstring(1, k.ch));
}

void Card::paintPartner(Gfx& g, float alpha) {
    if (alpha <= 0.01f) return;
    const float s = kit_.scale();
    const bool vitals = view_->peerVitalsValid;
    const bool armour = vitals && (view_->peerVitals.hasArmourSlot() || view_->peerVitals.hasArmour());
    const bool peerDown = view_->downedPeerPhase == DownedPhase::Downed ||
                          view_->downedPeerPhase == DownedPhase::BeingRevived;
    const bool dead = peerDown || (vitals && view_->peerVitals.dead());
    const bool hit = vitals && !dead && view_->peerDamagedAgeMs < 500;

    std::wstring name = wide(view_->peerName.empty() ? view_->peerLead : view_->peerName);
    if (name.empty()) name = tr(L"Partner", L"Mitspieler");
    if (name.size() > 18) name = name.substr(0, 17) + L"…";

    std::wstring status;
    auto add = [&](const std::wstring& part) { status += (status.empty() ? L"" : L"  ·  ") + part; };
    if (peerDown) {
        const uint32_t secLeft = (view_->downedPeerBleedMs + 999) / 1000;
        add(view_->downedPeerPhase == DownedPhase::BeingRevived
                ? tr(L"REVIVING", L"WIRD BELEBT")
                : (tr(L"DOWN (", L"AM BODEN (") + std::to_wstring(secLeft) + L" s)"));
    } else if (dead) add(tr(L"DOWN", L"AM BODEN"));
    if (view_->peerPaused) add(tr(L"paused", L"pausiert"));
    else if (view_->silentMs > 1500) add(tr(L"stutters", L"hakt"));
    if (view_->partnerInVehicle) add(tr(L"in a vehicle", L"im Fahrzeug"));
    if (view_->partnerFar) add(tr(L"far away", L"weit weg"));
    if (view_->commsPeerWaypoint && view_->commsWaypointM >= 0)
        add(tr(L"waypoint ", L"Ziel ") + wide(distanceText(view_->commsWaypointM, de_)));

    const std::wstring dist = view_->partnerDistanceM < 0 ? std::wstring(L"?")
                                                         : wide(distanceText(view_->partnerDistanceM, de_));
    const Font fn = heading(20, s), fd = font(kUi, 19 * s), fs = font(kUi, 16 * s);
    const float statusW = status.empty() ? 0 : kit_.size(g, status, fs).width + 32 * s;
    const float w = std::max({320 * s, statusW, kit_.size(g, name, fn).width + kit_.size(g, dist, fd).width + 120 * s});
    const float h = (vitals ? (armour ? 72.f : 62.f) : 46.f) * s + (status.empty() ? 0 : 22 * s);
    const float x = 28 * s, y = 28 * s + (view_->panel ? 86 * s : 0);
    const auto box = D2D1::RoundedRect(D2D1::RectF(x, y, x + w, y + h), 16 * s, 16 * s);
    g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.86f * alpha)));
    const D2D1_COLOR_F error = toneColor(Tone::Error);
    if (hit || dead) g.dc->FillRoundedRectangle(box, kit_.solid(withA(error, (hit ? 0.28f : 0.14f) * alpha)));
    g.dc->DrawRoundedRectangle(box, kit_.solid(hit || dead ? withA(error, 0.85f * alpha)
                                                           : D2D1::ColorF(0xF5DFFF, 0.22f * alpha)),
                               (hit ? 2.5f : 1.5f) * s);

    // Who: a badge with the lead's letter, the name; how far and which way at the right.
    const float rowY = y + 23 * s;
    const D2D1_COLOR_F role = roleColour(view_->peerRole);
    g.dc->FillEllipse(D2D1::Ellipse({x + 26 * s, rowY}, 13 * s, 13 * s), kit_.solid(withA(role, alpha)));
    const wchar_t* letter = view_->peerRole == 2 ? L"J" : view_->peerRole == 1 ? L"L" : L"?";
    kit_.textMid(g, letter, heading(17, s), x + 26 * s, rowY, D2D1::ColorF(0x171427, alpha), 1);
    kit_.textMid(g, name, fn, x + 48 * s, rowY, white(alpha));
    kit_.textMid(g, dist, fd, x + w - 40 * s, rowY, white(alpha), 2);
    if (view_->partnerDistanceM >= 0) {
        // An arrow that points at the partner: up is where the camera looks.
        const D2D1_POINT_2F c{x + w - 22 * s, rowY};
        D2D1_MATRIX_3X2_F old;
        g.dc->GetTransform(&old);
        g.dc->SetTransform(D2D1::Matrix3x2F::Rotation(view_->partnerBearing * 180.f / kPi, c) *
                           *static_cast<const D2D1::Matrix3x2F*>(&old));
        ID2D1SolidColorBrush* b = kit_.solid(withA(role, alpha));
        const D2D1_POINT_2F tip{c.x, c.y - 10 * s}, left{c.x - 7 * s, c.y + 8 * s}, right{c.x + 7 * s, c.y + 8 * s};
        const D2D1_POINT_2F notch{c.x, c.y + 3 * s};
        g.dc->DrawLine(tip, left, b, 3 * s);
        g.dc->DrawLine(left, notch, b, 3 * s);
        g.dc->DrawLine(notch, right, b, 3 * s);
        g.dc->DrawLine(right, tip, b, 3 * s);
        g.dc->SetTransform(old);
    }

    float below = y + 42 * s;
    if (vitals) {
        const float bx = x + 16 * s, bw = w - 32 * s;
        auto bar = [&](float top, float height, float ratio, D2D1_COLOR_F fill) {
            const auto track = D2D1::RoundedRect(D2D1::RectF(bx, top, bx + bw, top + height), height / 2, height / 2);
            g.dc->FillRoundedRectangle(track, kit_.solid(white(0.16f * alpha)));
            const float v = std::clamp(ratio, 0.f, 1.f);
            if (v > 0.01f)
                g.dc->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(bx, top, bx + bw * v, top + height), height / 2, height / 2),
                    kit_.solid(withA(fill, alpha)));
        };
        bar(below, 7 * s, view_->peerVitals.healthRatio(), vitalHealthColor(view_->peerVitals));
        below += 12 * s;
        if (armour) {
            bar(below, 5 * s, view_->peerVitals.armourRatio(), rgba(kAqua));
            below += 10 * s;
        }
    }
    if (!status.empty())
        kit_.textMid(g, status, fs, x + 16 * s, below + 9 * s, withA(dead ? error : muted(), alpha));
}

void Card::paintChat(Gfx& g, float w, float h, double t) {
    const float fade = 1.f - amount_.load(std::memory_order_relaxed);  // gone under the open card
    if (fade <= 0.01f) return;
    const float s = kit_.scale();
    const bool open = chatWant_.load(std::memory_order_acquire);
    if (open && chatFresh_) chat_.clear(), chatFresh_ = false;

    const float x = 28 * s;
    const float width = std::min(620 * s, w * 0.42f);
    // Above the minimap, which sits bottom left.
    float bottom = h * 0.64f;

    Font f = font(kUi, 20 * s);
    f.wrap = true;
    f.maxWidth = width - 28 * s;
    f.maxHeight = 2000 * s;

    if (open) {
        const std::wstring typed = L"▸ " + wide(chat_) + (std::fmod(t, 1.0) < 0.6 ? L"|" : L" ");
        const float th = std::max(kit_.size(g, typed, f).height, 26 * s);
        const float bh = th + 40 * s;
        const auto box = D2D1::RoundedRect(D2D1::RectF(x, bottom - bh, x + width, bottom), 14 * s, 14 * s);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x0B0918, 0.93f * fade)));
        g.dc->DrawRoundedRectangle(box, kit_.solid(withA(rgba(kPink), 0.8f * fade)), 1.5f * s);
        kit_.text(g, typed, f, x + 14 * s, bottom - bh + 8 * s, white(fade));
        const Font tiny = font(kUi, 14 * s);
        kit_.textMid(g, tr(L"Enter send  ·  Esc cancel", L"Enter senden  ·  Esc abbrechen"), tiny, x + 14 * s,
                     bottom - 16 * s, withA(muted(), fade));
        kit_.textMid(g, std::to_wstring(utf8Length(chat_)) + L"/" + std::to_wstring(kChatMaxChars), tiny,
                     x + width - 14 * s, bottom - 16 * s, withA(muted(), fade), 2);
        bottom -= bh + 8 * s;
    }

    // The newest line at the bottom. Closed, a line stays for 12 s and fades at the end.
    int shown = 0;
    const int most = open ? kLinesOpen : kLinesClosed;
    for (auto it = view_->chat.rbegin(); it != view_->chat.rend() && shown < most; ++it, ++shown) {
        float a = fade;
        if (!open) {
            if (it->ageMs >= kLineShownMs) break;
            if (it->ageMs > kLineShownMs - kLineFadeMs)
                a *= static_cast<float>(kLineShownMs - it->ageMs) / kLineFadeMs;
        }
        const std::wstring line = wide(it->name) + L":  " + wide(it->text);
        const D2D1_SIZE_F sz = kit_.size(g, line, f);
        const float bh = sz.height + 10 * s;
        if (bottom - bh < h * 0.22f) break;  // never up into the HUD widget
        const auto box = D2D1::RoundedRect(D2D1::RectF(x, bottom - bh, x + std::min(width, sz.width + 30 * s), bottom),
                                           10 * s, 10 * s);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.78f * a)));
        g.dc->FillRectangle(D2D1::RectF(x + 3 * s, bottom - bh + 7 * s, x + 7 * s, bottom - 7 * s),
                            kit_.solid(withA(it->mine ? rgba(kAqua) : roleColour(view_->peerRole), a)));
        kit_.text(g, line, f, x + 14 * s, bottom - bh + 5 * s, white(a));
        bottom -= bh + 4 * s;
    }
}

void Card::paintPings(Gfx& g, float w, float h, double t, float alpha) {
    if (alpha <= 0.01f || !view_->commsPings) return;
    const float s = kit_.scale();

    auto drawOne = [&](const View::PingHudEntry& p) {
        if (!p.active) return;
        float fade = alpha;
        if (p.ttlMs > 1000 && p.ageMs > p.ttlMs - 1000) {
            const float rem = p.ageMs >= p.ttlMs ? 0.f : static_cast<float>(p.ttlMs - p.ageMs) / 1000.f;
            fade *= std::clamp(rem, 0.f, 1.f);
        }
        if (fade <= 0.01f) return;

        const bool danger = p.kind == PingKind::Danger;
        const D2D1_COLOR_F accentC =
            danger ? toneColor(Tone::Error) : (p.mine ? rgba(kAqua) : roleColour(view_->peerRole));
        const std::wstring dist = p.distanceM >= 0.f ? wide(distanceText(p.distanceM, de_)) : L"";

        float px = p.screenX, py = p.screenY;
        bool onScreen = p.onScreen;
        if (projectLiveWorldPoint(p.worldPos, px, py, 0.0f)) {
            onScreen = true;
        }
        if (onScreen) {
            const float cx = px * w, cy = py * h;
            const float pulse = static_cast<float>(std::fmod(t * (danger ? 2.2 : 1.35), 1.0));
            const float ringR = (10.f + pulse * 18.f) * s;
            const float ringA = (1.f - pulse) * 0.78f * fade;
            g.dc->DrawEllipse(D2D1::Ellipse({cx, cy}, ringR, ringR), kit_.solid(withA(accentC, ringA)), 2.2f * s);

            // Vertical drop pin + rotated diamond marker core.
            const float stemH = 26.f * s;
            const float headY = cy - stemH;
            g.dc->DrawLine({cx, cy}, {cx, headY + 9.f * s}, kit_.solid(withA(accentC, 0.9f * fade)), 2.f * s);
            g.dc->FillEllipse(D2D1::Ellipse({cx, cy}, 3.5f * s, 3.5f * s), kit_.solid(withA(accentC, fade)));

            D2D1_MATRIX_3X2_F old;
            g.dc->GetTransform(&old);
            g.dc->SetTransform(D2D1::Matrix3x2F::Rotation(45.f, {cx, headY}) *
                               *static_cast<const D2D1::Matrix3x2F*>(&old));
            const float r = 9.5f * s;
            const auto diamond = D2D1::RectF(cx - r, headY - r, cx + r, headY + r);
            g.dc->FillRectangle(diamond, kit_.solid(D2D1::ColorF(0x141124, 0.90f * fade)));
            g.dc->DrawRectangle(diamond, kit_.solid(withA(accentC, fade)), 2.f * s);
            g.dc->SetTransform(old);
            kit_.textMid(g, danger ? L"!" : (p.kind == PingKind::Entity ? L"◎" : L"•"), heading(15, s), cx, headY,
                         withA(danger ? toneColor(Tone::Error) : white(1.f), fade), 1);

            // Compact glass label directly above the diamond.
            std::wstring label;
            if (danger) label = tr(L"ALERT", L"GEFAHR");
            else if (p.kind == PingKind::Entity) label = tr(L"TARGET", L"ZIEL");
            else label = wide(p.sender.empty() ? (p.mine ? "Ping" : "Partner") : p.sender);
            if (!dist.empty()) label += L"  ·  " + dist;
            const Font fl = font(kUi, 16 * s);
            const float lw = kit_.size(g, label, fl).width + 26 * s, lh = 26 * s;
            const float lx = cx - lw / 2, ly = headY - 14 * s - lh;
            const auto box = D2D1::RoundedRect(D2D1::RectF(lx, ly, lx + lw, ly + lh), lh / 2, lh / 2);
            g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x141124, 0.84f * fade)));
            g.dc->DrawRoundedRectangle(box, kit_.solid(withA(accentC, 0.72f * fade)), 1.4f * s);
            kit_.textMid(g, label, fl, cx, ly + lh / 2, white(fade), 1);
        } else if (view_->hudEdgeArrows && p.edge.visible) {
            // S10.8*: off-screen ping edge compass arrow.
            const float cx = p.edge.x * w, cy = p.edge.y * h;
            const float r = 17.f * s;
            g.dc->FillEllipse(D2D1::Ellipse({cx, cy}, r, r), kit_.solid(D2D1::ColorF(0x141124, 0.86f * fade)));
            g.dc->DrawEllipse(D2D1::Ellipse({cx, cy}, r, r), kit_.solid(withA(accentC, 0.90f * fade)), 2.f * s);

            // Outer directional chevron pointing toward the off-screen ping.
            D2D1_MATRIX_3X2_F old;
            g.dc->GetTransform(&old);
            g.dc->SetTransform(D2D1::Matrix3x2F::Rotation(p.edge.angleRad * 180.f / kPi, {cx, cy}) *
                               *static_cast<const D2D1::Matrix3x2F*>(&old));
            ID2D1SolidColorBrush* br = kit_.solid(withA(accentC, fade));
            const D2D1_POINT_2F tip{cx, cy - r - 9.f * s};
            const D2D1_POINT_2F lPt{cx - 6.5f * s, cy - r - 1.f * s};
            const D2D1_POINT_2F rPt{cx + 6.5f * s, cy - r - 1.f * s};
            g.dc->DrawLine(tip, lPt, br, 2.5f * s);
            g.dc->DrawLine(tip, rPt, br, 2.5f * s);
            g.dc->SetTransform(old);

            kit_.textMid(g, danger ? L"!" : L"◆", heading(16, s), cx, cy, withA(accentC, fade), 1);
            if (!dist.empty()) {
                const Font fd = font(kUi, 14 * s);
                const float dy = cy > h * 0.85f ? cy - r - 16 * s : cy + r + 11 * s;
                kit_.textMid(g, dist, fd, cx, dy, white(fade), 1);
            }
        }
    };

    drawOne(view_->localPing);
    drawOne(view_->peerPing);
}

void Card::paintEdgeArrows(Gfx& g, float w, float h, float alpha) {
    if (alpha <= 0.01f || !view_->hudEdgeArrows || !view_->partnerEdge.visible) return;
    const float s = kit_.scale();
    const float cx = view_->partnerEdge.x * w, cy = view_->partnerEdge.y * h;
    const bool peerDown = view_->downedPeerPhase == DownedPhase::Downed ||
                          view_->downedPeerPhase == DownedPhase::BeingRevived;
    const bool hit = view_->peerVitalsValid && !peerDown && view_->peerDamagedAgeMs < 500;
    const D2D1_COLOR_F col = (peerDown || hit) ? toneColor(Tone::Error) : roleColour(view_->peerRole);

    const float r = 18.f * s;
    g.dc->FillEllipse(D2D1::Ellipse({cx, cy}, r, r), kit_.solid(D2D1::ColorF(0x171427, 0.86f * alpha)));
    g.dc->DrawEllipse(D2D1::Ellipse({cx, cy}, r, r), kit_.solid(withA(col, 0.90f * alpha)), 2.f * s);

    // Rotated chevron outside the badge rim pointing cleanly along partnerEdge.angleRad.
    D2D1_MATRIX_3X2_F old;
    g.dc->GetTransform(&old);
    g.dc->SetTransform(D2D1::Matrix3x2F::Rotation(view_->partnerEdge.angleRad * 180.f / kPi, {cx, cy}) *
                       *static_cast<const D2D1::Matrix3x2F*>(&old));
    ID2D1SolidColorBrush* br = kit_.solid(withA(col, alpha));
    const D2D1_POINT_2F tip{cx, cy - r - 10.f * s};
    const D2D1_POINT_2F lPt{cx - 7.f * s, cy - r - 1.f * s};
    const D2D1_POINT_2F rPt{cx + 7.f * s, cy - r - 1.f * s};
    g.dc->DrawLine(tip, lPt, br, 2.8f * s);
    g.dc->DrawLine(tip, rPt, br, 2.8f * s);
    g.dc->SetTransform(old);

    const wchar_t* letter = view_->peerRole == 2 ? L"J" : view_->peerRole == 1 ? L"L" : L"P";
    kit_.textMid(g, letter, heading(17, s), cx, cy, withA(col, alpha), 1);

    if (view_->partnerDistanceM >= 0.f) {
        const std::wstring dist = wide(distanceText(view_->partnerDistanceM, de_));
        const Font fd = font(kUi, 14 * s);
        const float dw = kit_.size(g, dist, fd).width + 14 * s, dh = 20 * s;
        const float dy = cy > h * 0.84f ? cy - r - 16 * s : cy + r + 13 * s;
        const auto pill = D2D1::RoundedRect(D2D1::RectF(cx - dw / 2, dy - dh / 2, cx + dw / 2, dy + dh / 2), dh / 2, dh / 2);
        g.dc->FillRoundedRectangle(pill, kit_.solid(D2D1::ColorF(0x171427, 0.80f * alpha)));
        kit_.textMid(g, dist, fd, cx, dy, white(alpha), 1);
    }
}

}  // namespace luzlink
