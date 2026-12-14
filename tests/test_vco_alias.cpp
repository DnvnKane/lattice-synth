#include <catch2/catch_test_macros.hpp>
#include "lattice/Oversampler.h"
#include "lattice/Vco.h"
#include "support/Analysis.h"
using namespace lattice;

TEST_CASE("vco: aliasing after 4x decimation is low") {
    // If this fails, report the measured value; do not loosen the threshold.
    Vco v;
    v.setSampleRate(192000.0);
    v.setParams(VcoParams{});
    v.setDrift(0.0f, 1);
    v.reset();
    Oversampler4x os;
    std::vector<float> out;
    float block[4];
    for (int i = 0; i < 48000 + 4800; ++i) {
        for (float& s : block) s = v.process(1244.5f);
        float y = os.downsample(block);
        if (i >= 4800) out.push_back(y);
    }
    double db = test::largestNonHarmonicDb(out, 1244.5, 48000.0, 20000.0);
    INFO("largest non-harmonic component: " << db << " dB");
    REQUIRE(db < -60.0);
}

TEST_CASE("vco: metalizer aliasing after 4x decimation is low") {
    VcoParams p;
    p.saw = 0.0f;
    p.tri = 1.0f;
    p.metal = 1.0f;
    for (float f0 : {261.63f, 523.25f, 1046.5f}) {
        Vco v;
        v.setSampleRate(192000.0);
        v.setParams(p);
        v.setDrift(0.0f, 1);
        v.reset();
        Oversampler4x os;
        std::vector<float> out;
        float block[4];
        for (int i = 0; i < 48000 + 4800; ++i) {
            for (float& s : block) s = v.process(f0);
            float y = os.downsample(block);
            if (i >= 4800) out.push_back(y);
        }
        double db = test::largestNonHarmonicDb(out, f0, 48000.0, 20000.0);
        INFO("f0 " << f0 << ": largest non-harmonic component " << db << " dB");
        CHECK(db < -60.0);
    }
}
