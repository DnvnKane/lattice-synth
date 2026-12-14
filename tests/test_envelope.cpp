#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cmath>
#include "lattice/Envelope.h"
#include "lattice/Smoother.h"
using namespace lattice;

namespace {
constexpr double SR = 48000.0;
Envelope make(float d, float a, float dc, float s, float r) {
    Envelope e;
    e.setSampleRate(SR);
    e.setParams(d, a, dc, s, r);
    return e;
}
long samplesUntil(Envelope& e, auto pred, long limit = 48000 * 30) {
    for (long n = 0; n < limit; ++n) {
        e.process();
        if (pred(e)) return n + 1;
    }
    return -1;
}
} // namespace

TEST_CASE("envelope: attack reaches 1.0 in attack time") {
    auto e = make(0, 0.1f, 0.1f, 0.5f, 0.1f);
    e.gateOn();
    long n = samplesUntil(e, [](Envelope& x) { return x.level() >= 0.999f; });
    REQUIRE(n == Catch::Approx(4800).epsilon(0.10));
}

TEST_CASE("envelope: decay reaches within 1% of sustain in decay time") {
    auto e = make(0, 0.1f, 0.1f, 0.5f, 0.1f);
    e.gateOn();
    samplesUntil(e, [](Envelope& x) { return x.stage() == Envelope::Stage::Decay; });
    long n = samplesUntil(e, [](Envelope& x) { return x.level() <= 0.5f + 0.01f * 0.5f; });
    REQUIRE(n == Catch::Approx(4800).epsilon(0.10));
}

TEST_CASE("envelope: release reaches within 1% of 0 in release time and goes Idle") {
    auto e = make(0, 0.002f, 0.1f, 1.0f, 0.1f);
    e.gateOn();
    for (int i = 0; i < 4800; ++i) e.process();
    REQUIRE(e.level() == Catch::Approx(1.0f).margin(0.001));
    e.gateOff();
    long n = samplesUntil(e, [](Envelope& x) { return x.level() <= 0.01f; });
    REQUIRE(n == Catch::Approx(4800).epsilon(0.10));
    for (int i = 0; i < 7200; ++i) e.process();
    REQUIRE(e.stage() == Envelope::Stage::Idle);
    REQUIRE(e.level() == 0.0f);
}

TEST_CASE("envelope: retrigger starts from current level, no jump") {
    auto e = make(0, 0.1f, 0.1f, 0.5f, 0.1f);
    e.gateOn();
    for (int i = 0; i < 2400; ++i) e.process();
    e.gateOff();
    for (int i = 0; i < 480; ++i) e.process();
    float before = e.level();
    e.gateOn();
    float after = e.process();
    REQUIRE(std::fabs(after - before) < 0.01f);
    REQUIRE(e.stage() == Envelope::Stage::Attack);
}

TEST_CASE("envelope: delay stage holds 0 for delay time") {
    auto e = make(0.2f, 0.01f, 0.1f, 0.5f, 0.1f);
    e.gateOn();
    for (int i = 0; i < 9600 - 48; ++i) {
        REQUIRE(e.process() == 0.0f);
    }
    for (int i = 0; i < 96; ++i) e.process();
    for (int i = 0; i < 48; ++i) e.process();
    REQUIRE(e.level() > 0.0f);
}

TEST_CASE("envelope: times clamp to 2 ms .. 10 s") {
    auto fast = make(0, 0.0f, 0.1f, 1.0f, 0.1f);
    fast.gateOn();
    long n = samplesUntil(fast, [](Envelope& x) { return x.level() >= 0.999f; });
    REQUIRE(n == Catch::Approx(96).epsilon(0.10));

    auto slow = make(0, 100.0f, 0.1f, 1.0f, 0.1f);
    slow.gateOn();
    long m = samplesUntil(slow, [](Envelope& x) { return x.level() >= 0.999f; });
    REQUIRE(m == Catch::Approx(480000).epsilon(0.10));
}

TEST_CASE("smoother: reaches 99% of a step in ~5 time constants of 20 ms") {
    Smoother s;
    s.setSampleRate(SR, 0.02f);
    s.snap(0.0f);
    s.setTarget(1.0f);
    for (int i = 0; i < 4800; ++i) s.next();
    REQUIRE(s.current() == Catch::Approx(1.0f).margin(0.01));
}
