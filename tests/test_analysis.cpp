#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "support/Analysis.h"
using namespace lattice;

TEST_CASE("analysis: peakFrequency finds a 1 kHz sine") {
    auto x = test::sine(1000.0, 48000.0, 48000);
    REQUIRE(test::peakFrequency(x, 48000.0) == Catch::Approx(1000.0).epsilon(0.001));
    REQUIRE(test::magnitudeAt(x, 1000.0, 48000.0) == Catch::Approx(1.0).margin(0.02));
}

TEST_CASE("analysis: largestNonHarmonicDb sees an injected tone") {
    auto x = test::sine(1000.0, 48000.0, 48000);
    auto y = test::sine(3333.0, 48000.0, 48000, 0.01f);
    for (size_t i = 0; i < x.size(); ++i) x[i] += y[i];
    REQUIRE(test::largestNonHarmonicDb(x, 1000.0, 48000.0, 20000.0) == Catch::Approx(-40.0).margin(1.5));
}
