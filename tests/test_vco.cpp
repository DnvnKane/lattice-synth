#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cmath>
#include "lattice/Vco.h"
#include "support/Analysis.h"
using namespace lattice;

namespace {
constexpr double SR = 192000.0;
std::vector<float> render(VcoParams p, float freq, double seconds, float drift = 0.0f, uint32_t seed = 1) {
    Vco v;
    v.setSampleRate(SR);
    v.setParams(p);
    v.setDrift(drift, seed);
    v.reset();
    std::vector<float> x(static_cast<size_t>(seconds * SR));
    for (auto& s : x) s = v.process(freq);
    return x;
}
VcoParams only(float VcoParams::*field) {
    VcoParams p;
    p.saw = 0;
    p.*field = 1;
    return p;
}
double energyAbove(const std::vector<float>& x, double hz) {
    size_t n = 0;
    auto mag = test::spectrum(x, n);
    double e = 0.0;
    for (size_t k = 0; k < mag.size(); ++k)
        if (k * SR / n > hz) e += mag[k] * mag[k];
    return e;
}
double cents(double f, double ref) { return 1200.0 * std::log2(f / ref); }
} // namespace

TEST_CASE("vco: saw pitch is exact") {
    auto x = render(VcoParams{}, 220.0f, 1.0);
    REQUIRE(test::peakFrequency(x, SR) == Catch::Approx(220.0).epsilon(0.001));
}

TEST_CASE("vco: square at pw 0 has no even harmonics") {
    auto x = render(only(&VcoParams::square), 220.0f, 1.0);
    double h1 = test::magnitudeAt(x, 220.0, SR), h2 = test::magnitudeAt(x, 440.0, SR);
    REQUIRE(test::toDb(h2 / h1) < -40.0);
    REQUIRE(test::peakFrequency(x, SR) == Catch::Approx(220.0).epsilon(0.001));
}

TEST_CASE("vco: pw=1 gives ~5% duty") {
    auto p = only(&VcoParams::square);
    p.pw = 1.0f;
    auto x = render(p, 100.0f, 1.0);
    size_t above = 0;
    for (float s : x) above += s > 0.0f;
    REQUIRE(static_cast<double>(above) / x.size() == Catch::Approx(0.05).margin(0.01));
}

TEST_CASE("vco: sub is one octave down") {
    auto x = render(only(&VcoParams::sub), 220.0f, 1.0);
    REQUIRE(test::peakFrequency(x, SR) == Catch::Approx(110.0).epsilon(0.001));
}

TEST_CASE("vco: subWave adds harmonics") {
    auto p = only(&VcoParams::sub);
    auto clean = render(p, 220.0f, 1.0);
    p.subWave = 1.0f;
    auto buzzy = render(p, 220.0f, 1.0);
    double before = test::toDb(test::magnitudeAt(clean, 330.0, SR));
    double after = test::toDb(test::magnitudeAt(buzzy, 330.0, SR));
    REQUIRE(after - before >= 20.0);
}

TEST_CASE("vco: metalizer adds harmonics") {
    auto p = only(&VcoParams::tri);
    auto plain = render(p, 220.0f, 1.0);
    p.metal = 1.0f;
    auto metal = render(p, 220.0f, 1.0);
    double rise = 10.0 * std::log10(energyAbove(metal, 1100.0) / energyAbove(plain, 1100.0));
    REQUIRE(rise >= 20.0);
}

TEST_CASE("vco: triangle at metal 0 is a triangle") {
    auto x = render(only(&VcoParams::tri), 220.0f, 1.0);
    // triangle: odd harmonics at 1/n^2 -> 3rd at -19.1 dB, no even harmonics
    double h1 = test::magnitudeAt(x, 220.0, SR);
    REQUIRE(test::toDb(test::magnitudeAt(x, 660.0, SR) / h1) == Catch::Approx(-19.1).margin(0.5));
    REQUIRE(test::toDb(test::magnitudeAt(x, 440.0, SR) / h1) < -40.0);
}

TEST_CASE("vco: ultrasaw changes the sound but not the pitch") {
    VcoParams p;
    auto plain = render(p, 220.0f, 1.0);
    p.ultra = 1.0f;
    auto ultra = render(p, 220.0f, 1.0);
    std::vector<float> diff(plain.size());
    for (size_t i = 0; i < diff.size(); ++i) diff[i] = ultra[i] - plain[i];
    REQUIRE(test::rms(diff) > 0.05);
    REQUIRE(test::peakFrequency(ultra, SR) == Catch::Approx(220.0).epsilon(0.005));
}

TEST_CASE("vco: output bounded") {
    VcoParams p{1, 1, 1, 1, 1, 1, 1, 1};
    for (float f : {20.0f, 100.0f, 1000.0f, 5000.0f, 12000.0f}) {
        auto x = render(p, f, 0.5);
        for (float s : x) {
            REQUIRE(std::isfinite(s));
            REQUIRE(std::fabs(s) <= 4.0f);
        }
    }
}

TEST_CASE("vco: drift is bounded and deterministic") {
    auto a = render(VcoParams{}, 220.0f, 10.0, 2.0f, 42);
    auto b = render(VcoParams{}, 220.0f, 10.0, 2.0f, 42);
    REQUIRE(a == b);
    auto still = render(VcoParams{}, 220.0f, 10.0, 0.0f, 42);
    REQUIRE(a != still);
    // pitch measured over 0.5 s windows stays within +-2 cents (+0.2 measurement slack)
    for (size_t start = 0; start + 96000 <= a.size(); start += 96000) {
        std::vector<float> w(a.begin() + static_cast<long>(start), a.begin() + static_cast<long>(start) + 96000);
        REQUIRE(std::fabs(cents(test::peakFrequency(w, SR), 220.0)) <= 2.2);
    }
}
