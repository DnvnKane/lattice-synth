#pragma once
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace lattice {

// Writes interleaved stereo 32-bit float WAV (format tag 3).
inline bool writeWavStereoFloat(const std::string& path, const std::vector<float>& left,
                                const std::vector<float>& right, uint32_t sampleRate) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    auto u32 = [&](uint32_t v) { f.write(reinterpret_cast<const char*>(&v), 4); };
    auto u16 = [&](uint16_t v) { f.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t frames = static_cast<uint32_t>(left.size());
    const uint32_t dataBytes = frames * 2u * 4u;
    f.write("RIFF", 4);
    u32(36u + dataBytes);
    f.write("WAVE", 4);
    f.write("fmt ", 4);
    u32(16);
    u16(3);              // IEEE float
    u16(2);              // channels
    u32(sampleRate);
    u32(sampleRate * 8u); // byte rate
    u16(8);              // block align
    u16(32);             // bits per sample
    f.write("data", 4);
    u32(dataBytes);
    for (uint32_t i = 0; i < frames; ++i) {
        f.write(reinterpret_cast<const char*>(&left[i]), 4);
        f.write(reinterpret_cast<const char*>(&right[i]), 4);
    }
    return static_cast<bool>(f);
}

} // namespace lattice
