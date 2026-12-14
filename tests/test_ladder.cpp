#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include "lattice/LadderFilter.h"
#include "support/Analysis.h"
using namespace lattice;

namespace {
constexpr double SR = 192000.0;
struct Setup {
    LadderMode mode = LadderMode::LP;
    bool slope24 = true;
    float fc = 1000.0f, res = 0.0f, drive = 0.0f;
};
LadderFilter make(const Setup& s, double sr = SR) {
    LadderFilter f;
    f.setSampleRate(sr);
    f.setMode(s.mode, s.slope24);
    f.setCutoff(s.fc);
    f.setResonance(s.res);
    f.setDrive(s.drive);
    f.reset();
    return f;
}
// Steady-state output for a sine input: 0.1 s settle, then 0.5 s kept.
std::vector<float> run(const Setup& s, double freq, float amp) {
    auto f = make(s);
    auto in = test::sine(freq, SR, static_cast<int>(0.6 * SR), amp);
    std::vector<float> out;
    for (size_t i = 0; i < in.size(); ++i) {
        float y = f.process(in[i]);
        if (i >= static_cast<size_t>(0.1 * SR)) out.push_back(y);
    }
    return out;
}
double gainDb(const Setup& s, double freq) {
    auto out = run(s, freq, 0.01f);
    return test::toDb(test::magnitudeAt(out, freq, SR) / 0.01);
}
} // namespace

TEST_CASE("ladder: LP24 is -12 dB at cutoff and flat well below") {
    Setup s;
    REQUIRE(gainDb(s, 1000.0) == Catch::Approx(-12.0).margin(1.5));
    REQUIRE(gainDb(s, 100.0) == Catch::Approx(0.0).margin(1.0));
}

TEST_CASE("ladder: LP24 slope ~24 dB/oct") {
    Setup s;
    double d = gainDb(s, 4000.0) - gainDb(s, 8000.0);
    REQUIRE(d >= 20.0);
    REQUIRE(d <= 26.0);
}

TEST_CASE("ladder: LP12 slope ~12 dB/oct") {
    Setup s;
    s.slope24 = false;
    double d = gainDb(s, 4000.0) - gainDb(s, 8000.0);
    REQUIRE(d >= 9.0);
    REQUIRE(d <= 14.0);
}

TEST_CASE("ladder: HP24 rejects low frequencies") {
    Setup s;
    s.mode = LadderMode::HP;
    REQUIRE(gainDb(s, 125.0) <= gainDb(s, 8000.0) - 40.0);
}

TEST_CASE("ladder: BP peaks near cutoff") {
    Setup s;
    s.mode = LadderMode::BP;
    s.res = 0.5f;
    double peak = gainDb(s, 1000.0);
    REQUIRE(peak > gainDb(s, 125.0) + 12.0);
    REQUIRE(peak > gainDb(s, 8000.0) + 12.0);
}

TEST_CASE("ladder: resonance is gain-compensated") {
    Setup s;
    s.fc = 2000.0f;
    double flat = gainDb(s, 100.0);
    s.res = 0.8f;
    REQUIRE(gainDb(s, 100.0) == Catch::Approx(flat).margin(3.0));
}

TEST_CASE("ladder: self-oscillates at cutoff") {
    Setup s;
    s.fc = 440.0f;
    s.res = 1.0f;
    auto f = make(s);
    std::vector<float> out;
    for (int i = 0; i < static_cast<int>(2.0 * SR); ++i) {
        float y = f.process(i == 0 ? 0.01f : 0.0f);
        if (i >= static_cast<int>(1.0 * SR)) out.push_back(y);
    }
    REQUIRE(test::peakFrequency(out, SR) == Catch::Approx(440.0).epsilon(0.03));
    REQUIRE(test::rms(out) > 0.05);
}

TEST_CASE("ladder: drive saturates") {
    // 0.25 is a typical mixer level; at amplitude 1.0 even drive 0 already clips hard.
    Setup s;
    s.fc = 20000.0f;
    auto clean = run(s, 200.0, 0.25f);
    s.drive = 1.0f;
    auto driven = run(s, 200.0, 0.25f);
    auto rel3 = [](const std::vector<float>& x) {
        return test::toDb(test::magnitudeAt(x, 600.0, SR) / test::magnitudeAt(x, 200.0, SR));
    };
    REQUIRE(rel3(driven) >= rel3(clean) + 20.0);
}

TEST_CASE("ladder: stable at 768k and at extremes") {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
    for (double sr : {768000.0, 176400.0}) {
        for (float fc : {10.0f, 24000.0f}) {
            for (auto mode : {LadderMode::LP, LadderMode::BP, LadderMode::HP}) {
                Setup s{mode, true, fc, 1.0f, 1.0f};
                auto f = make(s, sr);
                bool finite = true;
                float peak = 0.0f;
                for (int i = 0; i < static_cast<int>(sr); ++i) {
                    float y = f.process(noise(rng));
                    finite = finite && std::isfinite(y);
                    peak = std::max(peak, std::fabs(y));
                }
                REQUIRE(finite);
                REQUIRE(peak <= 4.0f);
            }
        }
    }
}

TEST_CASE("ladder: HP passband does not rise with resonance") {
    Setup s;
    s.mode = LadderMode::HP;
    double flat = gainDb(s, 10000.0);
    s.res = 0.8f;
    REQUIRE(gainDb(s, 10000.0) == Catch::Approx(flat).margin(3.0));
}

