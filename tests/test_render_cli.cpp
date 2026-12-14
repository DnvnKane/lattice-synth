#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#include "support/Analysis.h"

#ifndef LATTICE_RENDER_PATH
#error "LATTICE_RENDER_PATH must point at the lattice-render binary"
#endif

namespace {
namespace fs = std::filesystem;

int run(const std::string& args) {
    std::string cmd = std::string("\"") + LATTICE_RENDER_PATH + "\" " + args;
#ifndef _WIN32
    cmd += " 2>/dev/null";
#endif
    int rc = std::system(cmd.c_str());
#ifdef _WIN32
    return rc;
#else
    return WIFEXITED(rc) ? WEXITSTATUS(rc) : -1;
#endif
}

std::vector<char> readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), {}};
}

template <typename T> T at(const std::vector<char>& b, size_t off) {
    T v;
    std::memcpy(&v, b.data() + off, sizeof(T));
    return v;
}
} // namespace

TEST_CASE("render cli: renders a note to a valid float WAV") {
    auto out = fs::temp_directory_path() / "lattice_render_a.wav";
    fs::remove(out);
    REQUIRE(run("--out \"" + out.string() + "\" --notes 57:0:1:1 --seconds 1.5") == 0);
    auto b = readAll(out);
    REQUIRE(b.size() > 44);
    REQUIRE(std::string(b.data(), 4) == "RIFF");
    REQUIRE(std::string(b.data() + 8, 4) == "WAVE");
    REQUIRE(at<uint16_t>(b, 20) == 3);      // IEEE float
    REQUIRE(at<uint16_t>(b, 22) == 2);      // channels
    REQUIRE(at<uint32_t>(b, 24) == 48000);  // sample rate
    REQUIRE(at<uint16_t>(b, 34) == 32);     // bits
    REQUIRE(std::string(b.data() + 36, 4) == "data");
    const uint32_t bytes = at<uint32_t>(b, 40);
    REQUIRE(bytes == 48000u * 3u / 2u * 2u * 4u);
    std::vector<float> left;
    for (size_t off = 44; off + 8 <= 44 + bytes; off += 8) left.push_back(at<float>(b, off));
    std::vector<float> body(left.begin() + 4800, left.begin() + 48000);
    REQUIRE(lattice::test::peakFrequency(body, 48000.0) == Catch::Approx(220.0).epsilon(0.005));
}

TEST_CASE("render cli: output is deterministic") {
    auto a = fs::temp_directory_path() / "lattice_render_b1.wav";
    auto b = fs::temp_directory_path() / "lattice_render_b2.wav";
    const std::string args = " --notes 48:0:0.5:0.8,55:0.25:0.5:1 --seconds 1 --param ladder_cutoff_hz=800 --param vco1_ultra=0.5";
    REQUIRE(run("--out \"" + a.string() + "\"" + args) == 0);
    REQUIRE(run("--out \"" + b.string() + "\"" + args) == 0);
    REQUIRE(readAll(a) == readAll(b));
}

TEST_CASE("render cli: unknown parameter exits with code 2") {
    auto out = fs::temp_directory_path() / "lattice_render_c.wav";
    REQUIRE(run("--out \"" + out.string() + "\" --param nope=1") == 2);
}
