#include "hud.h"

#include <cstdio>

namespace luzlink::hud {

namespace {

constexpr uint32_t kGlass = 0x0E1220D8;
constexpr uint32_t kText = 0xF2F4FFFF;
constexpr uint32_t kDim = 0x9AA3C0FF;
constexpr uint32_t kPink = 0xFF4FA3FF;  // the Luz neon
constexpr uint32_t kCyan = 0x3FE0FFFF;
constexpr uint32_t kRed = 0xFF5A5AFF;

const char* sampleName(Sample s) {
    switch (s) {
    case Sample::Interpolated: return "interpolated";
    case Sample::Extrapolated: return "extrapolated";
    case Sample::Held: return "held (no data)";
    case Sample::Early: return "early";
    default: return "waiting";
    }
}

// World to screen (0..1). The native's two outputs are pointers; 16-byte buffers in case it writes vectors.
bool toScreen(Vec3 p, float& x, float& y) {
    alignas(16) float bx[4] = {}, by[4] = {};
    const BOOL ok = GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(game::toGame(p), reinterpret_cast<uint64_t>(bx),
                                                                reinterpret_cast<uint64_t>(by));
    x = bx[0], y = by[0];
    return ok && x > 0 && x < 1 && y > 0 && y < 1;
}

}  // namespace

void draw(const Ghost::Status& s, bool panel, bool tag) {
    const uint32_t now = game::nowMs();
    const bool fresh = !s.message.empty() && now - s.messageAt < 4000;
    if (panel && (s.source != Ghost::Source::Off || s.recording || fresh)) {
        const float x = 0.012f, w = 0.25f, line = 0.022f;
        int lines = 1 + (s.source != Ghost::Source::Off ? 3 : 0) + (s.recording ? 1 : 0) + (fresh ? 1 : 0);
        drawRect(x, 0.012f, w, 0.012f + line * lines, kGlass);
        drawRect(x, 0.012f, 0.003f, 0.012f + line * lines, kPink);
        float y = 0.018f;
        char b[160];
        const char* src = s.source == Ghost::Source::Live ? "ghost" : s.source == Ghost::Source::File ? "playback" : "idle";
        snprintf(b, sizeof(b), "LuzLink  \xC2\xB7  %s", src);
        drawText(b, x + 0.01f, y, 0.018f, kText, 0);
        y += line;
        if (s.source != Ghost::Source::Off) {
            snprintf(b, sizeof(b), "%s  \xC2\xB7  line %s (%u\xC2\xB1%u ms, %.0f%% loss)", game::modeName(s.mode),
                     s.net->name, s.net->lagMs, s.net->jitterMs, s.net->loss * 100);
            drawText(b, x + 0.01f, y, 0.015f, kDim, 0);
            y += line;
            snprintf(b, sizeof(b), "%s  \xC2\xB7  %zu buffered  \xC2\xB7  lost %u/%u", sampleName(s.sample), s.buffered,
                     s.lost, s.sent);
            drawText(b, x + 0.01f, y, 0.015f, s.sample == Sample::Held ? kRed : kDim, 0);
            y += line;
            snprintf(b, sizeof(b), "puppet %s  \xC2\xB7  miss %.2f m", s.puppetAlive ? s.puppetName : "(none)", s.error);
            drawText(b, x + 0.01f, y, 0.015f, s.error > 1.f ? kRed : kCyan, 0);
            y += line;
        }
        if (s.recording) {
            snprintf(b, sizeof(b), "\xE2\x97\x8F REC  %u:%02u", s.recordedMs / 60000, (s.recordedMs / 1000) % 60);
            drawText(b, x + 0.01f, y, 0.016f, kRed, 0);
            y += line;
        }
        if (fresh) drawText(s.message.c_str(), x + 0.01f, y, 0.015f, kPink, 0);
    }
    if (tag && s.puppetAlive) {
        float sx, sy;
        if (toScreen(s.puppetPos + Vec3{0, 0, 1.1f}, sx, sy)) {
            drawRect(sx - 0.03f, sy - 0.004f, 0.06f, 0.024f, kGlass);
            drawText(s.puppetName, sx, sy, 0.016f, kPink, 1);
        }
    }
}

}  // namespace luzlink::hud
