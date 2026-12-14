#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include "lattice/Engine.h"
#include "support/Analysis.h"
using namespace lattice;

namespace {
struct Timed {
    double timeS;
    MidiEvent e;
};
Timed on(double t, int note, float vel = 1.0f) { return {t, {0, MidiEvent::Type::NoteOn, note, vel}}; }
Timed off(double t, int note) { return {t, {0, MidiEvent::Type::NoteOff, note, 0.0f}}; }

// Renders through the public API, splitting events into blocks. Returns the left channel and
// checks that left == right. zeroBlocks inserts an empty process() call before every block.
std::vector<float> render(const EngineParams& p, std::vector<Timed> events, double seconds,
                          double sr = 48000.0, int block = 512, bool zeroBlocks = false) {
    Engine eng;
    eng.prepare(sr, block);
    const long total = std::lround(seconds * sr);
    std::vector<float> left(static_cast<size_t>(total)), right(static_cast<size_t>(total));
    std::sort(events.begin(), events.end(), [](auto& a, auto& b) { return a.timeS < b.timeS; });
    size_t next = 0;
    for (long start = 0; start < total; start += block) {
        const int n = static_cast<int>(std::min<long>(block, total - start));
        std::vector<MidiEvent> blockEvents;
        while (next < events.size() && std::lround(events[next].timeS * sr) < start + n) {
            MidiEvent e = events[next].e;
            e.sampleOffset = static_cast<int>(std::max<long>(0, std::lround(events[next].timeS * sr) - start));
            blockEvents.push_back(e);
            ++next;
        }
        eng.setParams(p);
        if (zeroBlocks) eng.process(nullptr, 0, nullptr, nullptr, 0);
        eng.process(blockEvents.data(), static_cast<int>(blockEvents.size()), &left[static_cast<size_t>(start)],
                    &right[static_cast<size_t>(start)], n);
    }
    REQUIRE(left == right);
    return left;
}
std::vector<float> slice(const std::vector<float>& x, double fromS, double toS, double sr = 48000.0) {
    return {x.begin() + std::lround(fromS * sr), x.begin() + std::lround(toS * sr)};
}
double rmsDb(const std::vector<float>& x) { return test::toDb(test::rms(x)); }
} // namespace

TEST_CASE("engine: silent without notes") {
    auto x = render(EngineParams{}, {}, 1.0);
    REQUIRE(std::all_of(x.begin(), x.end(), [](float s) { return s == 0.0f; }));
}

TEST_CASE("engine: A4 plays 440 Hz") {
    auto x = render(EngineParams{}, {on(0, 69)}, 1.0);
    REQUIRE(test::peakFrequency(slice(x, 0.1, 1.0), 48000.0) == Catch::Approx(440.0).epsilon(0.005));
}

TEST_CASE("engine: pitch correct at common sample rates") {
    for (double sr : {44100.0, 96000.0, 192000.0}) {
        auto x = render(EngineParams{}, {on(0, 69)}, 1.0, sr);
        INFO("sr " << sr);
        REQUIRE(test::peakFrequency(slice(x, 0.1, 1.0, sr), sr) == Catch::Approx(440.0).epsilon(0.005));
    }
}

TEST_CASE("engine: note off releases to silence") {
    EngineParams p;
    p.env2R = 0.1f;
    auto x = render(p, {on(0, 60), off(0.5, 60)}, 1.0);
    REQUIRE(rmsDb(slice(x, 0.7, 0.8)) < -90.0);
}

TEST_CASE("engine: last-note priority returns to held note") {
    auto x = render(EngineParams{}, {on(0, 60), on(0.2, 64), off(0.4, 64)}, 1.5);
    REQUIRE(test::peakFrequency(slice(x, 0.5, 1.5), 48000.0) == Catch::Approx(261.63).epsilon(0.005));
}

TEST_CASE("engine: legato on does not retrigger") {
    EngineParams p;
    p.env2A = 0.002f;
    p.env2D = 0.05f;
    p.env2S = 0.0f;
    p.legato = true;
    auto x = render(p, {on(0, 60), on(0.5, 64)}, 0.7);
    REQUIRE(rmsDb(slice(x, 0.5, 0.6)) < -60.0);
}

TEST_CASE("engine: legato off retriggers") {
    EngineParams p;
    p.env2A = 0.002f;
    p.env2D = 0.05f;
    p.env2S = 0.0f;
    p.legato = false;
    auto x = render(p, {on(0, 60), on(0.5, 64)}, 0.7);
    REQUIRE(rmsDb(slice(x, 0.5, 0.6)) > -30.0);
}

TEST_CASE("engine: pitch bend") {
    Timed bend{0.0, {0, MidiEvent::Type::PitchBend, 0, 1.0f}};
    auto x = render(EngineParams{}, {bend, on(0, 69)}, 1.0);
    REQUIRE(test::peakFrequency(slice(x, 0.2, 1.0), 48000.0) == Catch::Approx(493.88).epsilon(0.005));
}

TEST_CASE("engine: velocity scaling") {
    EngineParams p;
    p.env2Velo = 1.0f;
    double loud = rmsDb(slice(render(p, {on(0, 60, 1.0f)}, 0.5), 0.1, 0.5));
    double soft = rmsDb(slice(render(p, {on(0, 60, 0.5f)}, 0.5), 0.1, 0.5));
    REQUIRE(loud - soft == Catch::Approx(6.02).margin(1.0));
    p.env2Velo = 0.0f;
    double a = rmsDb(slice(render(p, {on(0, 60, 1.0f)}, 0.5), 0.1, 0.5));
    double b = rmsDb(slice(render(p, {on(0, 60, 0.5f)}, 0.5), 0.1, 0.5));
    REQUIRE(a - b == Catch::Approx(0.0).margin(0.5));
}

TEST_CASE("engine: env1 opens filter") {
    EngineParams p;
    p.ladderCutoffHz = 200.0f;
    p.env1S = 1.0f;
    auto closed = slice(render(p, {on(0, 45)}, 0.6), 0.1, 0.6);
    p.ladderEnv1Amt = 1.0f;
    auto open = slice(render(p, {on(0, 45)}, 0.6), 0.1, 0.6);
    double rise = test::toDb(test::magnitudeAt(open, 1100.0, 48000.0) / test::magnitudeAt(closed, 1100.0, 48000.0));
    REQUIRE(rise >= 20.0);
}

TEST_CASE("engine: block size independence") {
    EngineParams p;
    p.ladderCutoffHz = 900.0f;
    p.ladderRes = 0.6f;
    p.ladderEnv1Amt = 0.5f;
    p.env1D = 0.2f;
    p.env1S = 0.3f;
    p.vco1.ultra = 0.5f;
    std::vector<Timed> ev{on(0.0101, 60), on(0.2003, 67, 0.7f), off(0.3, 67), off(0.5, 60), on(0.61, 48)};
    auto ref = render(p, ev, 1.0, 48000.0, 512);
    for (int block : {1, 7, 64, 4096}) {
        INFO("block " << block);
        REQUIRE(render(p, ev, 1.0, 48000.0, block) == ref);
    }
    REQUIRE(render(p, ev, 1.0, 48000.0, 512, true) == ref);
}

TEST_CASE("engine: silence settles to zero") {
    EngineParams p;
    p.ladderRes = 1.0f;
    p.ladderCutoffHz = 300.0f;
    auto x = render(p, {on(0, 60), off(0.1, 60)}, 10.1);
    auto last = slice(x, 9.1, 10.1);
    REQUIRE(std::all_of(last.begin(), last.end(), [](float s) { return s == 0.0f; }));
}

TEST_CASE("engine: midi edge cases") {
    EngineParams p;
    SECTION("note-off for a note never pressed") {
        auto x = render(p, {off(0.1, 61)}, 0.5);
        REQUIRE(std::all_of(x.begin(), x.end(), [](float s) { return s == 0.0f; }));
    }
    SECTION("same note twice, released once") {
        auto x = render(p, {on(0, 60), on(0.1, 60), off(0.2, 60)}, 1.0);
        REQUIRE(rmsDb(slice(x, 0.6, 1.0)) < -90.0);
    }
    SECTION("all notes off") {
        Timed allOff{0.3, {0, MidiEvent::Type::AllNotesOff, 0, 0.0f}};
        auto x = render(p, {on(0, 60), on(0.05, 64), on(0.1, 67), allOff}, 1.0);
        REQUIRE(rmsDb(slice(x, 0.7, 1.0)) < -90.0);
    }
    SECTION("extreme notes") {
        p.vco1Coarse = 24;
        auto x = render(p, {on(0, 0), off(0.2, 0), on(0.3, 127)}, 0.6);
        REQUIRE(std::all_of(x.begin(), x.end(), [](float s) { return std::isfinite(s) && std::fabs(s) <= 4.0f; }));
    }
}

TEST_CASE("engine: stability fuzz") {
    std::mt19937 rng(1234);
    auto u = [&](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(rng); };
    Engine eng;
    eng.prepare(48000.0, 512);
    std::vector<float> l(4800), r(4800);
    bool ok = true;
    float peak = 0.0f;
    for (int i = 0; i < 300; ++i) {
        EngineParams p;
        p.vco1Coarse = static_cast<int>(u(-24, 24.99f));
        p.vco1Fine = u(-1, 1);
        p.vco1 = {u(0, 1), u(0, 1), u(0, 1), u(0, 1), u(0, 1), u(0, 1), u(0, 1), u(0, 1)};
        p.mixVco1 = u(0, 1);
        p.ladderCutoffHz = std::exp2(u(std::log2(20.0f), std::log2(20000.0f)));
        p.ladderRes = u(0, 1);
        p.ladderDrive = u(0, 1);
        p.ladderEnv1Amt = u(-1, 1);
        p.ladderMode = static_cast<LadderMode>(static_cast<int>(u(0, 2.99f)));
        p.ladderSlope24 = u(0, 1) > 0.5f;
        p.ladderOut = u(0, 1);
        p.env1A = u(0.002f, 0.05f); p.env1D = u(0.002f, 10); p.env1S = u(0, 1); p.env1R = u(0.002f, 10); p.env1Velo = u(0, 1);
        p.env2A = u(0.002f, 0.05f); p.env2D = u(0.002f, 10); p.env2S = u(0, 1); p.env2R = u(0.002f, 10); p.env2Velo = u(0, 1);
        p.legato = u(0, 1) > 0.5f;
        p.bendRangeSemis = u(0, 12);
        p.masterVolume = u(0, 1);
        MidiEvent ev[2] = {{0, MidiEvent::Type::PitchBend, 0, u(-1, 1)},
                           {0, MidiEvent::Type::NoteOn, static_cast<int>(u(0, 127.99f)), u(0, 1)}};
        eng.setParams(p);
        eng.process(ev, 2, l.data(), r.data(), 4800);
        for (float s : l) {
            ok = ok && std::isfinite(s);
            peak = std::max(peak, std::fabs(s));
        }
    }
    REQUIRE(ok);
    REQUIRE(peak <= 4.0f);
}

TEST_CASE("engine: parameter change is smooth") {
    // Near-sine tone (saw through a 200 Hz LP24), then master volume jumps 0.1 -> 1.0 between blocks.
    // Unsmoothed, the jump is a step of ~0.9x the waveform value; smoothed, sample-to-sample
    // differences stay near the steady-state slope of the sine.
    EngineParams p;
    p.ladderCutoffHz = 200.0f;
    p.masterVolume = 0.1f;
    Engine eng;
    eng.prepare(48000.0, 480);
    std::vector<float> x(48000 * 2), r(x.size());
    MidiEvent noteOn{0, MidiEvent::Type::NoteOn, 48, 1.0f};
    for (size_t start = 0; start < x.size(); start += 480) {
        if (start == 48000) p.masterVolume = 1.0f;
        eng.setParams(p);
        eng.process(start == 0 ? &noteOn : nullptr, start == 0 ? 1 : 0, &x[start], &r[start], 480);
    }
    auto maxStep = [&](size_t from, size_t to) {
        float m = 0.0f;
        for (size_t i = from + 1; i < to; ++i) m = std::max(m, std::fabs(x[i] - x[i - 1]));
        return m;
    };
    REQUIRE(maxStep(48000 - 1, 48000 + 2400) <= 2.0f * maxStep(48000 + 4800, 48000 + 9600));
}

namespace {
// Max sample-to-sample step right after a parameter change, against the steady-state step after it.
// Near-sine tone (saw through a 200 Hz LP24); `change` mutates the params at t = 1 s.
template <typename F> std::pair<float, float> stepAroundChange(EngineParams p, F change, float velocity = 1.0f) {
    p.ladderCutoffHz = 200.0f;
    Engine eng;
    eng.prepare(48000.0, 480);
    std::vector<float> x(48000 * 2), r(x.size());
    MidiEvent noteOn{0, MidiEvent::Type::NoteOn, 48, velocity};
    for (size_t start = 0; start < x.size(); start += 480) {
        if (start == 48000) change(p);
        eng.setParams(p);
        eng.process(start == 0 ? &noteOn : nullptr, start == 0 ? 1 : 0, &x[start], &r[start], 480);
    }
    auto maxStep = [&](size_t from, size_t to) {
        float m = 0.0f;
        for (size_t i = from + 1; i < to; ++i) m = std::max(m, std::fabs(x[i] - x[i - 1]));
        return m;
    };
    return {maxStep(48000 - 1, 48000 + 2400), maxStep(48000 + 4800, 48000 + 9600)};
}
} // namespace

TEST_CASE("engine: env2 sustain change is smooth") {
    EngineParams p;
    p.env2S = 1.0f;
    auto [atChange, steady] = stepAroundChange(p, [](EngineParams& q) { q.env2S = 0.1f; });
    REQUIRE(atChange <= 2.0f * std::max(steady, 1e-4f) * 10.0f); // steady is 10x quieter after the drop
}

TEST_CASE("engine: velo amount change is smooth") {
    EngineParams p;
    p.env2Velo = 0.0f;
    auto [atChange, steady] = stepAroundChange(p, [](EngineParams& q) { q.env2Velo = 1.0f; }, 0.3f);
    REQUIRE(atChange <= 2.0f * steady / 0.3f);
}

TEST_CASE("engine: reports downsample-only latency") {
    Engine eng;
    eng.prepare(48000.0, 512);
    Oversampler4x os;
    REQUIRE(eng.latencySamples() == os.downsampleLatency());
}
