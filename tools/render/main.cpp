// lattice-render: renders the Lattice engine to a WAV file, without a host.
//   lattice-render --out FILE.wav [--sr 48000] [--seconds 2] [--notes NOTE:START:LEN:VEL,...]
//                  [--param name=value ...]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include "WavWriter.h"
#include "lattice/Engine.h"

using namespace lattice;

namespace {
using Setter = std::function<void(EngineParams&, float)>;

std::map<std::string, Setter> paramTable() {
    std::map<std::string, Setter> t;
    auto f = [&](const char* name, float EngineParams::*m) { t[name] = [m](EngineParams& p, float v) { p.*m = v; }; };
    auto vco = [&](const char* name, float VcoParams::*m) { t[name] = [m](EngineParams& p, float v) { p.vco1.*m = v; }; };
    t["vco1_coarse"] = [](EngineParams& p, float v) { p.vco1Coarse = static_cast<int>(std::lround(v)); };
    f("vco1_fine", &EngineParams::vco1Fine);
    vco("vco1_saw", &VcoParams::saw);
    vco("vco1_square", &VcoParams::square);
    vco("vco1_tri", &VcoParams::tri);
    vco("vco1_sub", &VcoParams::sub);
    vco("vco1_sub_wave", &VcoParams::subWave);
    vco("vco1_ultra", &VcoParams::ultra);
    vco("vco1_pw", &VcoParams::pw);
    vco("vco1_metal", &VcoParams::metal);
    f("mix_vco1", &EngineParams::mixVco1);
    f("ladder_cutoff_hz", &EngineParams::ladderCutoffHz);
    f("ladder_res", &EngineParams::ladderRes);
    f("ladder_drive", &EngineParams::ladderDrive);
    f("ladder_env1_amt", &EngineParams::ladderEnv1Amt);
    t["ladder_mode"] = [](EngineParams& p, float v) { p.ladderMode = static_cast<LadderMode>(std::clamp(static_cast<int>(v), 0, 2)); };
    t["ladder_slope24"] = [](EngineParams& p, float v) { p.ladderSlope24 = v >= 0.5f; };
    f("ladder_out", &EngineParams::ladderOut);
    f("env1_a", &EngineParams::env1A);
    f("env1_d", &EngineParams::env1D);
    f("env1_s", &EngineParams::env1S);
    f("env1_r", &EngineParams::env1R);
    f("env1_velo", &EngineParams::env1Velo);
    f("env2_a", &EngineParams::env2A);
    f("env2_d", &EngineParams::env2D);
    f("env2_s", &EngineParams::env2S);
    f("env2_r", &EngineParams::env2R);
    f("env2_velo", &EngineParams::env2Velo);
    t["legato"] = [](EngineParams& p, float v) { p.legato = v >= 0.5f; };
    f("bend_range_semis", &EngineParams::bendRangeSemis);
    f("master_volume", &EngineParams::masterVolume);
    return t;
}

struct Note {
    int note;
    double start, length;
    float velocity;
};

int usage(const char* msg) {
    std::fprintf(stderr, "lattice-render: %s\n", msg);
    std::fprintf(stderr, "usage: lattice-render --out FILE.wav [--sr 48000] [--seconds 2] "
                         "[--notes NOTE:START:LEN:VEL,...] [--param name=value ...]\n");
    return 2;
}
} // namespace

int main(int argc, char** argv) {
    std::string out;
    double sr = 48000.0, seconds = 2.0;
    std::vector<Note> notes;
    EngineParams params;
    const auto table = paramTable();

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> const char* { return i + 1 < argc ? argv[++i] : nullptr; };
        if (a == "--out") {
            const char* v = value();
            if (!v) return usage("--out needs a path");
            out = v;
        } else if (a == "--sr") {
            const char* v = value();
            if (!v || (sr = std::atof(v)) < 8000.0) return usage("bad --sr");
        } else if (a == "--seconds") {
            const char* v = value();
            if (!v || (seconds = std::atof(v)) <= 0.0) return usage("bad --seconds");
        } else if (a == "--notes") {
            const char* v = value();
            if (!v) return usage("--notes needs a list");
            std::stringstream list(v);
            std::string item;
            while (std::getline(list, item, ',')) {
                Note n{};
                if (std::sscanf(item.c_str(), "%d:%lf:%lf:%f", &n.note, &n.start, &n.length, &n.velocity) != 4)
                    return usage(("bad note: " + item).c_str());
                notes.push_back(n);
            }
        } else if (a == "--param") {
            const char* v = value();
            if (!v) return usage("--param needs name=value");
            const std::string kv = v;
            const auto eq = kv.find('=');
            if (eq == std::string::npos) return usage(("bad --param: " + kv).c_str());
            const auto it = table.find(kv.substr(0, eq));
            if (it == table.end()) return usage(("unknown parameter: " + kv.substr(0, eq)).c_str());
            it->second(params, static_cast<float>(std::atof(kv.c_str() + eq + 1)));
        } else {
            return usage(("unknown option: " + a).c_str());
        }
    }
    if (out.empty()) return usage("--out is required");

    struct Timed {
        long sample;
        MidiEvent e;
    };
    std::vector<Timed> events;
    for (const auto& n : notes) {
        events.push_back({std::lround(n.start * sr), {0, MidiEvent::Type::NoteOn, n.note, n.velocity}});
        events.push_back({std::lround((n.start + n.length) * sr), {0, MidiEvent::Type::NoteOff, n.note, 0.0f}});
    }
    std::stable_sort(events.begin(), events.end(), [](const Timed& x, const Timed& y) { return x.sample < y.sample; });

    constexpr int kBlock = 512;
    Engine engine;
    engine.prepare(sr, kBlock);
    const long total = std::lround(seconds * sr);
    std::vector<float> left(static_cast<size_t>(total)), right(static_cast<size_t>(total));
    size_t next = 0;
    std::vector<MidiEvent> blockEvents;
    for (long start = 0; start < total; start += kBlock) {
        const int n = static_cast<int>(std::min<long>(kBlock, total - start));
        blockEvents.clear();
        while (next < events.size() && events[next].sample < start + n) {
            MidiEvent e = events[next].e;
            e.sampleOffset = static_cast<int>(std::max(0L, events[next].sample - start));
            blockEvents.push_back(e);
            ++next;
        }
        engine.setParams(params);
        engine.process(blockEvents.data(), static_cast<int>(blockEvents.size()), &left[static_cast<size_t>(start)],
                       &right[static_cast<size_t>(start)], n);
    }
    if (!writeWavStereoFloat(out, left, right, static_cast<uint32_t>(std::lround(sr)))) {
        std::fprintf(stderr, "lattice-render: could not write %s\n", out.c_str());
        return 1;
    }
    return 0;
}
