#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cmath>
#include "lattice/Oversampler.h"
#include "support/Analysis.h"
using namespace lattice;

namespace {
constexpr double BASE = 48000.0;
std::vector<float> roundTrip(const std::vector<float>& in) {
    Oversampler4x os;
    std::vector<float> out;
    float up[4];
    for (float x : in) {
        os.upsample(x, up);
        out.push_back(os.downsample(up));
    }
    return out;
}
} // namespace

TEST_CASE("oversampler: passband flat to 18 kHz") {
    for (double f : {1000.0, 10000.0, 18000.0}) {
        auto in = test::sine(f, BASE, 48000);
        auto out = roundTrip(in);
        std::vector<float> tail(out.begin() + 4800, out.end());
        double db = test::toDb(test::magnitudeAt(tail, f, BASE));
        INFO("freq " << f);
        REQUIRE(db == Catch::Approx(0.0).margin(0.1));
    }
}

TEST_CASE("oversampler: decimation rejects >= 80 dB above 26 kHz") {
    for (double f : {30000.0, 50000.0, 90000.0}) {
        auto in = test::sine(f, 4 * BASE, 4 * 48000);
        Oversampler4x os;
        std::vector<float> out;
        for (size_t i = 0; i + 4 <= in.size(); i += 4) out.push_back(os.downsample(&in[i]));
        INFO("freq " << f);
        REQUIRE(test::toDb(test::rms(out, 4800) / test::rms(in)) <= -80.0);
    }
}

TEST_CASE("oversampler: latency is reported correctly") {
    std::vector<float> in(256, 0.0f);
    in[10] = 1.0f;
    auto out = roundTrip(in);
    size_t peak = 0;
    for (size_t i = 0; i < out.size(); ++i)
        if (std::fabs(out[i]) > std::fabs(out[peak])) peak = i;
    Oversampler4x os;
    REQUIRE(static_cast<double>(peak) - 10.0 == Catch::Approx(os.latencySamples()).margin(1.0));
}

TEST_CASE("oversampler: downsample-only latency is reported correctly") {
    Oversampler4x os;
    std::vector<float> out;
    for (int n = 0; n < 256; ++n) {
        float block[4] = {0, 0, 0, 0};
        if (n == 10) block[0] = 1.0f;
        out.push_back(os.downsample(block));
    }
    size_t peak = 0;
    for (size_t i = 0; i < out.size(); ++i)
        if (std::fabs(out[i]) > std::fabs(out[peak])) peak = i;
    REQUIRE(static_cast<double>(peak) - 10.0 == Catch::Approx(os.downsampleLatency()).margin(1.0));
}
