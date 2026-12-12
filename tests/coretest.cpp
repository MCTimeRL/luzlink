// luzlink-core's offline checks: build/Release/coretest.exe, exit code 0 when all pass.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "luzlink/interp.h"
#include "luzlink/recording.h"
#include "luzlink/simnet.h"
#include "luzlink/state.h"
#include "luzlink/wire.h"

using namespace luzlink;

static int g_failed, g_passed;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (cond) {                                                          \
            g_passed++;                                                      \
        } else {                                                             \
            g_failed++;                                                      \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                    \
    } while (0)
static bool near(float a, float b, float eps) { return std::fabs(a - b) <= eps; }
static bool near(Vec3 a, Vec3 b, float eps) { return length(a - b) <= eps; }

static void testMath() {
    CHECK(near(wrapAngle(3 * kPi), kPi, 1e-4f) || near(wrapAngle(3 * kPi), -kPi, 1e-4f));
    CHECK(near(wrapAngle(-0.5f), -0.5f, 1e-6f));
    // From just below +pi to just above -pi: the short way, through pi, not through 0.
    const float m = lerpAngle(kPi - 0.1f, -kPi + 0.1f, 0.5f);
    CHECK(near(std::fabs(m), kPi, 1e-4f));
    const Vec3 p0{0, 0, 0}, p1{10, 0, 0}, v{10, 0, 0};
    CHECK(near(hermite(p0, v, p1, v, 0, 1), p0, 1e-5f));
    CHECK(near(hermite(p0, v, p1, v, 1, 1), p1, 1e-5f));
    CHECK(near(hermite(p0, v, p1, v, 0.5f, 1), Vec3{5, 0, 0}, 1e-4f));  // constant speed stays linear
}

static PedState samplePed() {
    PedState s;
    s.timeMs = 123456;
    s.pos = {-1234.567f, 4321.125f, 31.04f};
    s.vel = {5.25f, -3.5f, 0.75f};
    s.heading = 2.5f;
    s.move = Move::Sprint;
    s.health = 87;
    s.seat = kNoSeat;
    s.vehicle = 0;
    s.model = 0x6B13B6B43F959856ull;
    return s;
}

static void testWire() {
    Writer w;
    const PedState s = samplePed();
    encode(s, w);
    CHECK(w.bytes().size() == 38);
    CHECK(peekType(w.bytes().data(), w.bytes().size()) == static_cast<uint8_t>(Msg::Ped));
    Reader r(w.bytes().data() + 1, w.bytes().size() - 1);
    PedState d;
    CHECK(decode(r, d));
    CHECK(r.atEnd());
    CHECK(d.timeMs == s.timeMs);
    CHECK(near(d.pos, s.pos, kPosStep));
    CHECK(near(d.vel, s.vel, kVelStep));
    CHECK(near(wrapAngle(d.heading - s.heading), 0, kHeadingStep));
    CHECK(d.move == s.move && d.health == s.health && d.seat == s.seat && d.model == s.model);

    // Every cut-off length fails cleanly.
    bool allFail = true;
    for (size_t n = 1; n < w.bytes().size(); n++) {
        Reader cut(w.bytes().data() + 1, n - 1);
        PedState x;
        if (decode(cut, x)) allFail = false;
    }
    CHECK(allFail);

    // Values out of range are refused.
    std::vector<uint8_t> bad = w.bytes();
    bad[1 + 4 + 12 + 6 + 2] = 200;  // move
    Reader rb(bad.data() + 1, bad.size() - 1);
    PedState x;
    CHECK(!decode(rb, x));
    PedState far = s;
    far.pos.x = 90000.f;
    Writer wf;
    encode(far, wf);
    Reader rf(wf.bytes().data() + 1, wf.bytes().size() - 1);
    CHECK(!decode(rf, x));
    CHECK(peekType(nullptr, 0) == 0);
    const uint8_t junk[] = {0x77, 1, 2};
    CHECK(peekType(junk, sizeof(junk)) == 0);

    VehicleState v;
    v.timeMs = 99;
    v.id = 7;
    v.model = 0xB160382E3F59FF92ull;
    v.pos = {100.5f, -200.25f, 10.f};
    v.vel = {30.f, 0.5f, -1.f};
    v.rot = {-3.5f, 1.25f, 179.99f};
    Writer wv;
    encode(v, wv);
    CHECK(wv.bytes().size() == 39);
    Reader rv(wv.bytes().data() + 1, wv.bytes().size() - 1);
    VehicleState dv;
    CHECK(decode(rv, dv));
    CHECK(dv.id == 7 && dv.model == v.model && near(dv.pos, v.pos, kPosStep) && near(dv.rot, v.rot, kRotStep * 2));
}

static PedState at(uint32_t t, Vec3 p, Vec3 v = {}) {
    PedState s;
    s.timeMs = t;
    s.pos = p;
    s.vel = v;
    s.move = Move::Run;
    return s;
}

static void testBuffer() {
    StateBuffer<PedState> b;
    PedState out;
    CHECK(b.sample(0, out) == Sample::Empty);
    CHECK(b.push(at(200, {2, 0, 0}, {10, 0, 0})));
    CHECK(b.push(at(100, {1, 0, 0}, {10, 0, 0})));  // late packet goes in order
    CHECK(!b.push(at(200, {9, 9, 9})));             // duplicate
    CHECK(b.size() == 2);
    CHECK(b.sample(150, out) == Sample::Interpolated);
    CHECK(near(out.pos, Vec3{1.5f, 0, 0}, 1e-3f));
    CHECK(b.sample(50, out) == Sample::Early && near(out.pos, Vec3{1, 0, 0}, 1e-6f));
    CHECK(b.sample(300, out) == Sample::Extrapolated && near(out.pos, Vec3{3, 0, 0}, 1e-3f));
    CHECK(b.sample(2000, out, 250) == Sample::Held);
    CHECK(near(out.pos, Vec3{4.5f, 0, 0}, 1e-3f) && length(out.vel) == 0 && out.move == Move::Still);
    // A teleport is not smoothed through.
    StateBuffer<PedState> t;
    t.push(at(0, {0, 0, 0}, {50, 0, 0}));
    t.push(at(100, {1000, 0, 0}, {0, 0, 0}));
    t.sample(25, out);
    CHECK(near(out.pos, Vec3{0, 0, 0}, 1e-3f));
    t.sample(75, out);
    CHECK(near(out.pos, Vec3{1000, 0, 0}, 1e-3f));
    // Capacity: the oldest go.
    StateBuffer<PedState> c;
    for (uint32_t i = 0; i < 100; i++) c.push(at(i * 10, {float(i), 0, 0}));
    CHECK(c.size() == StateBuffer<PedState>::kCapacity);
    CHECK(!c.push(at(0, {})));
    c.trim(990, 100);
    CHECK(c.size() <= 12);
    // Timer wrap-around.
    StateBuffer<PedState> wr;
    wr.push(at(0xFFFFFFF0u, {0, 0, 0}, {1, 0, 0}));
    wr.push(at(0x00000010u, {0.032f, 0, 0}, {1, 0, 0}));
    CHECK(wr.sample(0, out) == Sample::Interpolated && near(out.pos, Vec3{0.016f, 0, 0}, 1e-3f));
}

static void testPlayout() {
    // Sender clock 5000 ms ahead; one-way lag 40..70 ms.
    Playout p(100);
    SimNet net({"t", 40, 30, 0.f});
    uint32_t local = 1000;
    for (int i = 0; i < 300; i++, local += 33) {
        Writer w;
        w.u32(local + 5000);
        net.send(local, w.bytes());
        std::vector<uint8_t> pkt;
        while (net.receive(local, pkt)) {
            Reader r(pkt.data(), pkt.size());
            p.onReceive(r.u32(), local);
        }
    }
    CHECK(p.ready());
    // Drawn about delay + fastest lag behind the sender's clock.
    const int32_t behind = timeDiff(local + 5000, p.renderTime(local));
    CHECK(behind >= 130 && behind <= 180);
}

// A runner, sent at 30 Hz over a pretend line, drawn at 60 fps: how far is the puppet from the truth? PATH 0 is a
// circle (r 20 m, 8 m/s), PATH 1 a zigzag (6 m/s forward, sharp turns every 1.5 s).
static float pathError(int path, NetProfile prof, uint32_t delayMs, float* worstOut) {
    const float r = 20.f, w = 0.4f;
    auto truth = [&](uint32_t t) {
        if (path == 1) {
            const float s = t / 1000.f, ph = std::fmod(s, 3.f);
            const float tri = ph < 1.5f ? ph : 3.f - ph;  // 0..1.5..0
            return Vec3{6.f * s, 6.f * tri, 0};
        }
        const float a = w * t / 1000.f;
        return Vec3{r * std::cos(a), r * std::sin(a), 0};
    };
    // As the plugin measures it: from the position one send interval earlier (the game has no velocity getter).
    auto speed = [&](uint32_t t) { return (truth(t) - truth(t - 33)) * (1000.f / 33); };
    SimNet net(prof, 7);
    StateBuffer<PedState> buf;
    Playout play(delayMs);
    float sum = 0, worst = 0;
    int n = 0;
    uint32_t nextSend = 0;
    for (uint32_t t = 0; t < 20000; t += 16) {
        if (static_cast<int32_t>(t - nextSend) >= 0) {
            Writer wr;
            encode(at(t, truth(t), speed(t)), wr);
            net.send(t, wr.bytes());
            nextSend += 33;
        }
        std::vector<uint8_t> pkt;
        while (net.receive(t, pkt)) {
            Reader rd(pkt.data() + 1, pkt.size() - 1);
            PedState s;
            if (decode(rd, s)) {
                play.onReceive(s.timeMs, t);
                buf.push(s);
            }
        }
        if (!play.ready() || t < 2000) continue;
        const uint32_t rt = play.renderTime(t);
        PedState s;
        if (buf.sample(rt, s) == Sample::Empty) continue;
        const float e = length(s.pos - truth(rt));
        sum += e;
        worst = e > worst ? e : worst;
        n++;
        buf.trim(rt);
    }
    if (worstOut) *worstOut = worst;
    return n ? sum / n : 1e9f;
}

static void testEndToEnd() {
    struct Case {
        int path, profile;
        uint32_t delay;
        float mean, worst;
    } cases[] = {
        {0, 1, 60, 0.05f, 0.2f},  {0, 2, 100, 0.1f, 1.0f},  {0, 4, 250, 0.4f, 3.0f},
        {1, 1, 60, 0.15f, 0.6f},  {1, 2, 100, 0.25f, 1.2f}, {1, 4, 250, 0.6f, 3.0f},
    };
    for (const Case& c : cases) {
        float worst = 0;
        const float mean = pathError(c.path, kNetProfiles[c.profile], c.delay, &worst);
        std::printf("  %-6s %-7s delay %3u ms: mean %.3f m, worst %.3f m\n", c.path ? "zigzag" : "circle",
                    kNetProfiles[c.profile].name, c.delay, mean, worst);
        CHECK(mean < c.mean && worst < c.worst);
    }
}

static void testRecording() {
    Recording rec;
    for (uint32_t i = 0; i < 50; i++) {
        Writer w;
        encode(at(i * 33, {float(i), 2, 3}, {1, 0, 0}), w);
        rec.messages.push_back({1000 + i * 33, w.bytes()});
    }
    CHECK(rec.durationMs() == 49 * 33);
    const std::vector<uint8_t> bytes = serialize(rec);
    Recording back;
    CHECK(deserialize(bytes.data(), bytes.size(), back));
    CHECK(back.messages.size() == 50 && back.messages[49].localMs == 1000 + 49 * 33);
    CHECK(back.messages[10].message == rec.messages[10].message);
    std::vector<uint8_t> cut(bytes.begin(), bytes.end() - 5);
    CHECK(!deserialize(cut.data(), cut.size(), back));
    std::vector<uint8_t> wrong = bytes;
    wrong[0] = 'X';
    CHECK(!deserialize(wrong.data(), wrong.size(), back));

    const std::wstring path = (std::filesystem::temp_directory_path() / L"luzlink-coretest.lzlg").wstring();
    CHECK(saveRecording(path, rec));
    Recording file;
    CHECK(loadRecording(path, file) && file.messages.size() == 50);
    std::filesystem::remove(path);
}

int main() {
    testMath();
    testWire();
    testBuffer();
    testPlayout();
    testEndToEnd();
    testRecording();
    std::printf("coretest: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
