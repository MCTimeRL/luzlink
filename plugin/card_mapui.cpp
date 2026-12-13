// LuzLink card (S16): Interactive Pause-Map Hover/1-Click Overlay (S16.3), Pause-Map HUD Guard (S16.4),
// and compact Minimap Passenger / Live-Follow Navigation Pill (S16.2).
// HARD RULE: Runs strictly on luzui's render thread — ZERO game natives, ZERO VirtualQuery!
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <string>

#include "card.h"
#include "ui/style.h"

namespace luzlink {

using namespace luz::ui;

namespace {

D2D1_COLOR_F mapRoleColour(int lead) {
    return lead == 2 ? D2D1::ColorF(0x4DA3FF) : lead == 1 ? D2D1::ColorF(0xFF9F45) : rgba(kViolet);
}

std::wstring partnerDisplayName(const View& v, bool de) {
    std::wstring n = wide(v.peerName.empty() ? v.peerLead : v.peerName);
    if (n.empty()) n = de ? L"Mitspieler" : L"Partner";
    if (n.size() > 18) n = n.substr(0, 17) + L"…";
    return n;
}

}  // namespace

void Card::tickMapUi(double t) {
    const auto& cfg = view_->mapUiCfg;
    const auto& hud = view_->mapUiHud;

    const uint64_t lastFiberNow = bridge_->lastFiberTickMs.load(std::memory_order_acquire);
    const uint64_t nowTick64 = GetTickCount64();
    const bool fiberPaused = (lastFiberNow != 0 && nowTick64 > lastFiberNow && (nowTick64 - lastFiberNow) > 300);

    if (t >= nextMapProbe_) {
        nextMapProbe_ = t + 0.066;  // ~15 Hz passive read-only SEH poll (0.00 ms script-fiber cost)
        const uint32_t nowMs = static_cast<uint32_t>(nowTick64);
        mapProbeSnap_ = mapProbe_.sample(cfg.enabled && cfg.pauseMapRe, cfg.diagProbe, fiberPaused, nowMs);

        if (view_->session && view_->state == 2 && cfg.enabled && fiberPaused && mapProbeSnap_.mapOpen) {
            mapHover_ = resolvePauseMapHover(mapProbeSnap_, hud.partnerBlipHandle, hud.markerBlipHandle,
                                             hud.partnerPosValid, hud.partnerPos, hud.peerWpActive, hud.peerWpPos);
        } else {
            mapHover_ = MapHoverTarget::None;
        }
        bridge_->publishMapProbe(mapProbeSnap_, mapHover_);
    }

    pauseMapHideHud_ = (fiberPaused && cfg.enabled && cfg.hideHudOnMap && mapProbeSnap_.mapOpen);
    const bool hoverClickable = view_->session && view_->state == 2 && cfg.enabled && cfg.clickableDots &&
                                fiberPaused && mapProbeSnap_.mapOpen && mapHover_ != MapHoverTarget::None &&
                                !isOpen_ && !chatWant_.load(std::memory_order_acquire);
    bridge_->mapUiHoverActive.store(hoverClickable, std::memory_order_release);

    const bool lmbDown = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool lmbPressed = lmbDown && !mapLmbWasDown_;
    mapLmbWasDown_ = lmbDown;
    const bool padAPressed = bridge_->mapUiGamepadAPulse.exchange(false, std::memory_order_acq_rel);

    if (hoverClickable && (lmbPressed || padAPressed) && (t - lastMapClickAt_) >= 0.35) {
        lastMapClickAt_ = t;
        if (mapHover_ == MapHoverTarget::PartnerDot && cfg.followPartnerWp) {
            bridge_->push({Cmd::MapUiFollowPartner, "", 1});
            mapClickFeedbackAt_ = t;
            mapClickFeedback_ = tr(L"Waypoint set on partner — live tracking active",
                                   L"Wegpunkt auf Partner gesetzt — folgt live");
        } else if (mapHover_ == MapHoverTarget::PartnerWaypointDot) {
            bridge_->push({Cmd::MapUiAdoptPeerWp, "", 1});
            mapClickFeedbackAt_ = t;
            mapClickFeedback_ = tr(L"Partner route adopted", L"Partner-Route übernommen");
        }
    }
}

void Card::paintPauseMapOverlay(Gfx& g, float w, float h, double t) {
    if (isOpen_ || !view_->session || view_->state != 2) return;
    const auto& cfg = view_->mapUiCfg;
    const auto& hud = view_->mapUiHud;
    if (!cfg.enabled || !cfg.hoverCard || !mapProbeSnap_.mapOpen) return;

    const bool showFeedback = (t - mapClickFeedbackAt_) < 2.5 && !mapClickFeedback_.empty();
    if (mapHover_ == MapHoverTarget::None && !showFeedback) return;

    const float s = kit_.scale();
    const std::wstring who = partnerDisplayName(*view_, de_);
    const D2D1_COLOR_F role = mapRoleColour(view_->peerRole);
    const wchar_t* badge = view_->peerRole == 2 ? L"J" : view_->peerRole == 1 ? L"L" : L"?";

    std::wstring title, sub, hint;
    if (showFeedback) {
        title = who;
        sub = mapClickFeedback_;
        hint = tr(L"Close map to activate GPS route", L"Karte schließen, um GPS-Route zu starten");
    } else if (mapHover_ == MapHoverTarget::PartnerDot) {
        const std::wstring dist = view_->partnerDistanceM >= 0.f ? wide(distanceText(view_->partnerDistanceM, de_)) : L"?";
        title = who + L"  ·  " + dist;
        if (view_->partnerInVehicle) sub = tr(L"In a vehicle", L"Im Fahrzeug");
        else if (view_->downedPeerPhase == DownedPhase::Downed) sub = tr(L"Downed — needs revive", L"Am Boden — Hilfe nötig");
        else if (view_->peerPaused) sub = tr(L"Paused", L"Pausiert");
        else sub = tr(L"On foot", L"Zu Fuß");
        if (hud.peerWpActive && view_->commsWaypointM >= 0.f) {
            sub += tr(L"  ·  own destination ", L"  ·  eigenes Ziel ") + wide(distanceText(view_->commsWaypointM, de_));
        }
        if (hud.followActive) {
            hint = tr(L"Live tracking active (stops on arrival)", L"Live-Verfolgung aktiv (stoppt bei Ankunft)");
        } else if (cfg.clickableDots && cfg.followPartnerWp) {
            hint = tr(L"Left-click / A  ·  Set waypoint on partner (live follow)",
                      L"Linksklick / A  ·  Wegpunkt auf Partner (folgt live)");
        }
    } else if (mapHover_ == MapHoverTarget::PartnerWaypointDot) {
        const std::wstring dist = view_->commsWaypointM >= 0.f ? wide(distanceText(view_->commsWaypointM, de_)) : L"?";
        title = tr(L"Waypoint of ", L"Wegpunkt von ") + who + L"  ·  " + dist;
        sub = tr(L"Independent destination — your own waypoint stays intact",
                 L"Unabhängiges Ziel — dein eigener Wegpunkt bleibt erhalten");
        if (cfg.clickableDots) {
            hint = tr(L"Left-click / A  ·  Adopt partner route", L"Linksklick / A  ·  Partner-Route übernehmen");
        }
    }

    const Font fTitle = heading(19, s);
    const Font fSub = font(kUi, 15 * s);
    const Font fHint = font(kUi, 15 * s);
    const float wTitle = kit_.size(g, title, fTitle).width + 64 * s;
    const float wSub = kit_.size(g, sub, fSub).width + 36 * s;
    const float wHint = hint.empty() ? 0.f : (kit_.size(g, hint, fHint).width + 36 * s);
    const float boxW = std::clamp(std::max({310.f * s, wTitle, wSub, wHint}), 310.f * s, 540.f * s);
    const float boxH = (hint.empty() ? 68.f : 96.f) * s;

    // Anchor beside mouse cursor if inside foreground window; otherwise sleek bottom-right above map legend.
    float x = w - boxW - 36 * s;
    float y = h - boxH - 96 * s;
    POINT pt{};
    HWND fg = GetForegroundWindow();
    if (fg && GetCursorPos(&pt) && ScreenToClient(fg, &pt)) {
        if (pt.x > 0 && pt.y > 0 && static_cast<float>(pt.x) < w && static_cast<float>(pt.y) < h) {
            x = static_cast<float>(pt.x) + 22 * s;
            y = static_cast<float>(pt.y) + 18 * s;
            if (x + boxW + 24 * s > w) x = static_cast<float>(pt.x) - boxW - 22 * s;
            if (y + boxH + 24 * s > h) y = static_cast<float>(pt.y) - boxH - 18 * s;
            x = std::clamp(x, 24 * s, std::max(24 * s, w - boxW - 24 * s));
            y = std::clamp(y, 24 * s, std::max(24 * s, h - boxH - 24 * s));
        }
    }

    const auto box = D2D1::RoundedRect(D2D1::RectF(x, y, x + boxW, y + boxH), 16 * s, 16 * s);
    g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x141122, 0.92f)));
    const D2D1_COLOR_F border = showFeedback ? toneColor(Tone::Success) : role;
    g.dc->DrawRoundedRectangle(box, kit_.solid(withA(border, 0.85f)), 2.0f * s);

    const float row1Y = y + 24 * s;
    g.dc->FillEllipse(D2D1::Ellipse({x + 24 * s, row1Y}, 12 * s, 12 * s), kit_.solid(role));
    kit_.textMid(g, badge, heading(15, s), x + 24 * s, row1Y, D2D1::ColorF(0x141122, 1.f), 1);
    kit_.textMid(g, title, fTitle, x + 44 * s, row1Y, white(1.f));
    kit_.textMid(g, sub, fSub, x + 18 * s, y + 48 * s, muted());
    if (!hint.empty()) {
        kit_.textMid(g, hint, fHint, x + 18 * s, y + 74 * s, withA(border, 0.96f));
    }
}

void Card::paintMinimapNavPill(Gfx& g, float w, float h, float alpha) {
    (void)w;
    if (alpha <= 0.01f || pauseMapHideHud_) return;
    const auto& cfg = view_->mapUiCfg;
    const auto& hud = view_->mapUiHud;
    if (!cfg.enabled || !cfg.minimapPill) return;
    if (!hud.passengerAdopted && !hud.followActive) return;

    const float s = kit_.scale();
    const std::wstring who = partnerDisplayName(*view_, de_);
    const D2D1_COLOR_F role = mapRoleColour(view_->peerRole);

    std::wstring line1, line2;
    if (hud.passengerAdopted) {
        line1 = tr(L"Route from ", L"Route von ") + who;
        if (hud.driverRouteDistM >= 0.f) line1 += L"  ·  " + wide(distanceText(hud.driverRouteDistM, de_));
        if (hud.savedOwnPaused) {
            line2 = tr(L"Your destination paused (restores on exit)", L"Dein Ziel pausiert (kehrt beim Aussteigen zurück)");
        }
    } else if (hud.followActive) {
        line1 = tr(L"Following ", L"Folgt ") + who + tr(L" live", L" live");
        if (hud.followDistM >= 0.f) line1 += L"  ·  " + wide(distanceText(hud.followDistM, de_));
        line2 = tr(L"Stops automatically on arrival", L"Stoppt automatisch bei Ankunft");
    }

    const Font f1 = heading(16, s);
    const Font f2 = font(kUi, 14 * s);
    const float w1 = kit_.size(g, line1, f1).width + 44 * s;
    const float w2 = line2.empty() ? 0.f : (kit_.size(g, line2, f2).width + 32 * s);
    const float pw = std::clamp(std::max(w1, w2), 210.f * s, 420.f * s);
    const float ph = (line2.empty() ? 36.f : 56.f) * s;

    // Cleanly sits just above the bottom-left GTA VI minimap.
    const float px = 28 * s;
    const float py = std::max(28 * s, h - 252 * s - ph);
    const auto box = D2D1::RoundedRect(D2D1::RectF(px, py, px + pw, py + ph), 12 * s, 12 * s);
    g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x141122, 0.84f * alpha)));
    g.dc->DrawRoundedRectangle(box, kit_.solid(withA(role, 0.65f * alpha)), 1.5f * s);

    g.dc->FillEllipse(D2D1::Ellipse({px + 18 * s, py + 18 * s}, 5.5f * s, 5.5f * s), kit_.solid(withA(role, alpha)));
    kit_.textMid(g, line1, f1, px + 32 * s, py + 18 * s, white(alpha));
    if (!line2.empty()) {
        kit_.textMid(g, line2, f2, px + 16 * s, py + 39 * s, withA(muted(), alpha));
    }
}

}  // namespace luzlink
