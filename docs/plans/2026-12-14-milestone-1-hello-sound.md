# Lattice Milestone 1 ("Hello sound") Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A Windows VST3 that loads in Reaper and plays a mono voice: VCO1
(all waveforms) → Ladder filter → VCA, with ENV 1 and ENV 2, built by
GitHub Actions.

**Architecture:**

- A JUCE-free C++ DSP library, `lattice_dsp`, holds all sound code. The
  voice runs at 4× oversampling and is decimated to the host rate.
- A thin JUCE plugin wraps the engine. It provides the parameters, state,
  MIDI conversion and a generic editor.
- A JUCE-free command-line tool, `lattice-render`, renders WAVs for
  listening.
- GitHub Actions has two jobs:
  - Linux: runs the tests.
  - Windows: builds the VST3, checks it with pluginval, and uploads it.

**Tech Stack:** C++20, CMake ≥ 3.25, JUCE 9.0.7, Catch2 v3.16.1 (both
fetched with FetchContent), GitHub Actions (`ubuntu-24.04`,
`windows-2022` with MSVC), pluginval.

**Spec:** `docs/specs/2026-12-14-lattice-synth-design.md`. Milestone 1 is
listed under "Build order". Later milestones get their own plans.

## Global Constraints

- **Platform and format:** Windows 10 x64, VST3, loaded in Reaper.
- **Naming:**
  - Product name "Lattice".
  - Never use "Arturia", "MatrixBrute" or "Brute" in product names,
    plugin metadata or UI text. Exceptions:
    - the parameter label "Brute Factor" (milestone 2),
    - references to the manual in docs and comments.
- **DSP code** (`dsp/`) must not include JUCE headers.
- **Parameter IDs** are stable once released. Never rename one. Only add
  new ones.
- **Every** automatable parameter change is smoothed, so there's no zipper
  noise. Continuous parameters use a 20 ms one-pole smoother.
- **No NaN or Inf output ever.** Output peak stays ≤ 4.0 (+12 dBFS) for
  any parameter combination.
- **Analog drift:**
  - VCO1 gets ±2 cents of slow random drift.
  - The drift is seeded and deterministic, so renders repeat exactly.
- **Envelope times** run from 2 ms to 10 s.

## Review Focus

1. **Reaper's varying block sizes**, including 0-sample and 1-sample
   blocks. Output must be identical whatever the block size, given the same
   MIDI at the same sample positions. Owned by Task 5,
   `block size independence`.
2. **Host sample rates** of 44.1, 48, 96 and 192 kHz, so the voice runs at
   up to 768 kHz. Pitch and filter cutoff must stay correct, and the filter
   must stay stable. Owned by Task 3 (`stable at 768k`) and Task 5
   (`pitch correct at common sample rates`).
3. **Long silences.** Filter and envelope state must not decay into
   denormals and spike CPU, and the output must reach true zero. Owned by
   Task 5, `silence settles to zero`.
4. **MIDI edge cases.**
   - A note-off with no matching note-on, or a repeated note-on, must not
     hang a note.
   - CC 123 (all notes off) and CC 120 (all sound off) must silence the
     voice. Reaper sends these when the transport stops.
   - Notes 0 and 127 must not break anything.
   - Owned by Task 5, `midi edge cases`.
5. **Saving and reopening a Reaper project** must restore every parameter
   exactly. Owned by Task 7, `state round trip`.

---

## File structure

```
CMakeLists.txt                      top level: options, FetchContent, subdirs
dsp/CMakeLists.txt                  lattice_dsp static library
dsp/include/lattice/Envelope.h      ADSR / DADSR, exponential segments
dsp/include/lattice/Vco.h           VCO1/2-style oscillator (saw/sq/tri/sub + enhancers)
dsp/include/lattice/LadderFilter.h  ZDF 4-pole ladder with modes/slope/drive
dsp/include/lattice/Oversampler.h   4x up/down sampler
dsp/include/lattice/Smoother.h      one-pole parameter smoother
dsp/include/lattice/Engine.h        EngineParams, MidiEvent, Engine (mono voice)
dsp/src/*.cpp                       one .cpp per header
tools/render/main.cpp               lattice-render CLI (JUCE-free, writes WAV)
plugin/CMakeLists.txt               juce_add_plugin
plugin/Parameters.h/.cpp            parameter IDs, APVTS layout, APVTS -> EngineParams
plugin/PluginProcessor.h/.cpp       AudioProcessor wrapping Engine
tests/CMakeLists.txt                lattice_tests (dsp), lattice_plugin_tests (JUCE)
tests/support/Analysis.h/.cpp       sine gen, Goertzel magnitude, FFT peak, RMS, dB helpers
tests/test_*.cpp                    one per unit
.github/workflows/ci.yml            linux-tests + windows-vst3 jobs
README.md                           install instructions for the owner
```

---

### Task 1: Project scaffold, test helpers, Envelope, Linux CI

**Files:**

- Create:
  - `CMakeLists.txt`
  - `dsp/CMakeLists.txt`
  - `dsp/include/lattice/Envelope.h`
  - `dsp/src/Envelope.cpp`
  - `dsp/include/lattice/Smoother.h`
  - `tests/CMakeLists.txt`
  - `tests/support/Analysis.h`
  - `tests/support/Analysis.cpp`
  - `.github/workflows/ci.yml` (Linux job only for now)
  - `.gitignore` (ignores `build*/`)
- Test:
  - `tests/test_envelope.cpp`
  - `tests/test_analysis.cpp`

**Interfaces:**

- Produces:

```cpp
namespace lattice {
class Envelope {
public:
    enum class Stage { Idle, Delay, Attack, Decay, Sustain, Release };
    void setSampleRate(double sr);
    // times in seconds, clamped to [0.002, 10]; delayS may be 0 (clamped to [0, 10]); sustain 0..1
    void setParams(float delayS, float attackS, float decayS, float sustain, float releaseS);
    void gateOn();     // starts Delay (or Attack if delay==0) FROM THE CURRENT LEVEL (no reset to 0)
    void gateOff();    // -> Release from current level (no-op when Idle)
    void reset();      // -> Idle, level 0
    float process();   // one sample, returns level 0..1
    Stage stage() const;
    float level() const;
};
class Smoother {        // header-only
public:
    void setSampleRate(double sr, float timeS = 0.02f);
    void setTarget(float v);
    void snap(float v);  // jump immediately (used on prepare / first block)
    float next();
    float current() const;
};
}
// tests/support/Analysis.h, namespace lattice::test
std::vector<float> sine(double freq, double sr, int n, float amp = 1.0f);
double magnitudeAt(const std::vector<float>& x, double freq, double sr); // Goertzel, Hann-windowed, amplitude-normalised
double peakFrequency(const std::vector<float>& x, double sr);           // FFT + parabolic interp
double rms(const std::vector<float>& x, size_t from = 0, size_t to = SIZE_MAX);
double toDb(double linear);
double largestNonHarmonicDb(const std::vector<float>& x, double f0, double sr, double maxFreq);
    // largest spectral peak not within ±2 bins of any k*f0, relative to the f0 magnitude, in dB
```

- [ ] **Step 1: Write the top-level `CMakeLists.txt`.**
  - Project `Lattice` version 0.1.0, C++20.
  - Options:
    - `LATTICE_BUILD_TESTS`, default ON,
    - `LATTICE_BUILD_PLUGIN`, default ON,
    - `LATTICE_BUILD_TOOLS`, default ON.
  - Fetch Catch2 `v3.16.1` with FetchContent, only when tests are on.
  - Add `dsp`, and add `tests` only when tests are on.
  - `dsp/CMakeLists.txt` builds the static library `lattice_dsp`:
    - public include directory `dsp/include`,
    - warnings `-Wall -Wextra` (or `/W4` on MSVC),
    - no JUCE dependency.

- [ ] **Step 2: Write the failing tests.** These go in
  `tests/test_analysis.cpp` (which sanity-checks the helpers) and
  `tests/test_envelope.cpp`.

```cpp
TEST_CASE("analysis: peakFrequency finds a 1 kHz sine") {
    auto x = test::sine(1000.0, 48000.0, 48000);
    REQUIRE(test::peakFrequency(x, 48000.0) == Catch::Approx(1000.0).epsilon(0.001));
    REQUIRE(test::magnitudeAt(x, 1000.0, 48000.0) == Catch::Approx(1.0).margin(0.02));
}
TEST_CASE("envelope: attack reaches 1.0 in attack time") {      // sr 48000, A=0.1 D=0.1 S=0.5 R=0.1
    // count samples until level() >= 0.999 after gateOn: within ±10% of 4800
}
TEST_CASE("envelope: decay reaches within 1% of sustain in decay time") { // ±10%
}
TEST_CASE("envelope: release reaches within 1% of 0 in release time and goes Idle") {
    // after release time * 1.5: stage()==Idle and level()==0.0f exactly
}
TEST_CASE("envelope: retrigger starts from current level, no jump") {
    // gateOn, run 0.05 s (mid-attack), gateOff, run 0.01 s, gateOn: |level after - level before| < 0.01
}
TEST_CASE("envelope: delay stage holds 0 for delay time") {  // D=0.2: level stays 0 for 0.2 s ±1 ms, then rises
}
TEST_CASE("envelope: times clamp to 2 ms .. 10 s") {
    // attack 0 behaves as 0.002 (reaches 1.0 within 96±10 samples at 48k); attack 100 behaves as 10 s
}
TEST_CASE("smoother: reaches 99% of a step in ~5 time constants of 20 ms") {
    // sr 48000: after 4800 samples current() within 1% of target
}
```

- [ ] **Step 3: Run the tests and check they fail.**
  - Run:
    `cmake -B build -DLATTICE_BUILD_PLUGIN=OFF -DLATTICE_BUILD_TOOLS=OFF && cmake --build build -j && ctest --test-dir build --output-on-failure`
  - Expected: the build fails, because `Envelope.h` is missing or its
    symbols are undefined.

- [ ] **Step 4: Implement `Envelope`, `Smoother` and the `Analysis`
  helpers.**
  - **Attack** is an RC charge towards a target of 1.5, stopping at 1.0.
    It's concave like an analog envelope. The coefficient is chosen so that
    reaching 1.0 takes `attackS`.
  - **Decay and release** are exponential towards their target. The
    coefficient is `exp(-ln(100) / (t * sr))`, so they get within 1% in
    `t`.
  - **Release** snaps to exactly 0 and goes to Idle once the level is below
    1e-5. This prevents denormals.
  - The **FFT** in the helpers is a plain radix-2 FFT on Hann-windowed,
    zero-padded data. Tests may be slow; there's no need for a library.

- [ ] **Step 5: Run the tests and check they pass.**
  - Same command as Step 3.
  - Expected: all tests pass.

- [ ] **Step 6: Add the Linux CI job.**
  - In `.github/workflows/ci.yml`, job `linux-tests` on `ubuntu-24.04`.
  - It runs on every push and pull request.
  - It configures with `-DLATTICE_BUILD_PLUGIN=OFF`, builds, then runs
    `ctest --output-on-failure`.

- [ ] **Step 7: Commit.**

```bash
git add CMakeLists.txt dsp tests .github .gitignore
git commit -m "Scaffold project with envelope, smoother and test helpers"
```

---

### Task 2: VCO (VCO1-style oscillator)

**Files:**

- Create:
  - `dsp/include/lattice/Vco.h`
  - `dsp/src/Vco.cpp`
- Test:
  - `tests/test_vco.cpp`

**Interfaces:**

- Consumes:
  - `test::*` helpers from Task 1.
- Produces:

```cpp
namespace lattice {
struct VcoParams {               // all 0..1 unless noted; levels are linear gains
    float saw = 1, square = 0, tri = 0, sub = 0;
    float subWave = 0;           // 0 = sine, 1 = hard-clipped sine (buzzy)
    float ultra = 0;             // Ultrasaw amount
    float pw = 0;                // 0 = 50% duty, 1 = 5% duty
    float metal = 0;             // Metalizer (triangle wavefolder) amount
};
class Vco {
public:
    void setSampleRate(double sr);              // the OVERSAMPLED rate the voice runs at
    void setParams(const VcoParams& p);
    void setDrift(float cents, uint32_t seed);  // slow random walk, |drift| <= cents
    void reset(float phase = 0.0f);
    float process(float freqHz);                // one sample
};
}
```

- [ ] **Step 1: Write the failing tests.** All run at `sr = 192000`. An
  `ultra = 0` and `drift(0, 1)` setup is used unless a test says otherwise.

```cpp
TEST_CASE("vco: saw pitch is exact")            // 220 Hz -> peakFrequency 220 ±0.1%
TEST_CASE("vco: square pitch and duty")         // pw=0: magnitude of 2nd harmonic < -40 dB re fundamental (50% duty kills even harmonics)
TEST_CASE("vco: pw=1 gives ~5% duty")           // fraction of samples above 0 within 0.05 ±0.01 at 100 Hz
TEST_CASE("vco: sub is one octave down")        // saw=0, sub=1, 220 Hz -> peakFrequency 110 ±0.1%
TEST_CASE("vco: subWave adds harmonics")        // sub=1: 3rd harmonic of 110 Hz rises by >= 20 dB from subWave 0 to 1
TEST_CASE("vco: metalizer adds harmonics")      // tri=1: energy above 5*f0 rises by >= 20 dB from metal 0 to 1
TEST_CASE("vco: ultrasaw widens spectrum around harmonics") // ultra=1 vs 0: output differs (rms diff > 0.05) and pitch unchanged ±0.5%
TEST_CASE("vco: output bounded")                // all levels 1, metal 1, ultra 1, any freq 20..12000: |x| <= 4
TEST_CASE("vco: drift is bounded and deterministic") // drift(2, 42): two instances give identical output; peakFrequency over 10 s within ±2 cents
TEST_CASE("vco: aliasing after 4x decimation is low")
    // Runs only once Task 4 exists: tag [.oversampled] until then.
    // saw=1, f0=1244.5 Hz at 192k, decimate with Oversampler4x to 48k,
    // largestNonHarmonicDb(x, f0, 48000, 20000) < -60.
    // If this fails, report the measured value to the reviewer; do not loosen the threshold.
```

- [ ] **Step 2: Run the tests and check they fail.**
  - Run:
    `cmake --build build -j && ctest --test-dir build -R vco --output-on-failure`
  - Expected: the build fails because `Vco.h` is missing.

- [ ] **Step 3: Implement `Vco`.**
  - Waveforms:
    - **Saw and square** use PolyBLEP.
    - **Triangle** is integrated from a band-limited square.
  - **Metalizer**: triangle × (1 + 7·metal), folded with a sine fold
    `sin(x·π/2)`. It's applied only when `metal > 0`.
  - **Ultrasaw**:
    - Two extra PolyBLEP saws whose phase offsets are swept by two
      internal slow LFOs, at 0.63 Hz and 1.07 Hz.
    - Offset depth `0.25·ultra` cycles.
    - Mix: `saw + ultra·0.5·(sawB + sawC)`.
  - **Sub**:
    - A sine at half the phase rate.
    - Shaped with `tanh(k·s) / tanh(k)`, where `k = 1 + 9·subWave`.
  - **Drift**: a random walk filtered to below 1 Hz from a seeded
    `std::mt19937`, scaled to ±cents.

- [ ] **Step 4: Run the tests and check they pass.**
  - Same command, excluding `[.oversampled]`.
  - Expected: all tests pass.

- [ ] **Step 5: Commit.** Message: `Add VCO with saw/square/triangle/sub, Ultrasaw, PWM, Metalizer`.

---

### Task 3: Ladder filter

**Files:**

- Create:
  - `dsp/include/lattice/LadderFilter.h`
  - `dsp/src/LadderFilter.cpp`
- Test:
  - `tests/test_ladder.cpp`

**Interfaces:**

- Produces:

```cpp
namespace lattice {
enum class LadderMode { LP, BP, HP };
class LadderFilter {
public:
    void setSampleRate(double sr);
    void setMode(LadderMode m, bool slope24);
    void setCutoff(float hz);      // clamped to [10, min(20000, 0.45*sr)]... see note
    void setResonance(float r);    // 0..1; ~0.9 reaches self-oscillation, 1.0 oscillates strongly
    void setDrive(float d);        // 0..1: input gain 1..10, output scaled by 1/sqrt(gain)
    void reset();
    float process(float x);
};
}
```

Note: the upper cutoff clamp is `min(20000 * 1.2, 0.45 * sr)`. At 192 kHz
the voice rate is 768 kHz, so the limit is 24 kHz. That lets a fully open
filter leave the whole audible band untouched.

- [ ] **Step 1: Write the failing tests.**
  - All run at `sr = 192000`.
  - Input amplitude is 0.01 unless stated, so the nonlinearity behaves
    linearly.
  - Responses are measured with `magnitudeAt` on 0.5 s of sine after a
    0.1 s settle.
  - In the tests below, `fc` means the cutoff.

```cpp
TEST_CASE("ladder: LP24 is -12 dB ±1.5 at cutoff and passes 0 dB ±1 at fc/10")   // fc=1000, res=0, drive=0
TEST_CASE("ladder: LP24 slope ~24 dB/oct")      // gain(4 fc) - gain(8 fc) between 20 and 26 dB
TEST_CASE("ladder: LP12 slope ~12 dB/oct")      // between 9 and 14 dB
TEST_CASE("ladder: HP24 rejects low frequencies") // gain(fc/8) <= gain(8 fc) - 40 dB
TEST_CASE("ladder: BP peaks near cutoff")       // BP, res 0.5: gain(fc) > gain(fc/8)+12 dB and > gain(8 fc)+12 dB
TEST_CASE("ladder: resonance is gain-compensated")
    // fc=2000, LP24: passband gain at 100 Hz with res=0.8 within 3 dB of res=0
TEST_CASE("ladder: self-oscillates at cutoff")
    // res=1, fc=440, input = single 0.01 impulse then zeros: after 1 s, peakFrequency 440 ±3%, rms > 0.05
TEST_CASE("ladder: drive saturates")
    // amplitude 1.0 sine at 200 Hz, fc 20000: 3rd harmonic at drive=1 is >= 20 dB above drive=0
TEST_CASE("ladder: stable at 768k and at extremes")
    // sr=768000 and sr=176400; fc in {10, 24000}, res 1, drive 1, input white noise amp 1 for 1 s:
    // no NaN/Inf, |y| <= 4
```

- [ ] **Step 2: Run the tests and check they fail.**
  - `ctest -R ladder`.
  - Expected: they fail.

- [ ] **Step 3: Implement `LadderFilter`.**
  - A zero-delay-feedback 4-pole ladder with a `tanh` at the input and in
    each stage, Huovilainen-style.
  - Solve the feedback with one Newton step, or with the "linearise around
    previous state" approach. Use `k = 4·1.1·r` for resonance.
  - **Gain compensation:** multiply the input by `(1 + 0.5·k)`.
  - **Modes**, mixed from the pole outputs `y0` (input after feedback)
    through `y4`:

    | Mode | Mix |
    |---|---|
    | LP24 | `y4` |
    | LP12 | `y2` |
    | HP24 | `y0 − 4y1 + 6y2 − 4y3 + y4` |
    | HP12 | `y0 − 2y1 + y2` |
    | BP24 | `4y2 − 8y3 + 4y4` |
    | BP12 | `2y1 − 2y2` |

  - **Denormals:** add 1e-20 of alternating-sign DC inside the feedback
    path.

- [ ] **Step 4: Run the tests and check they pass.**

- [ ] **Step 5: Commit.** Message: `Add zero-delay-feedback ladder filter with modes, slope and drive`.

---

### Task 4: 4× oversampler

**Files:**

- Create:
  - `dsp/include/lattice/Oversampler.h`
  - `dsp/src/Oversampler.cpp`
- Test:
  - `tests/test_oversampler.cpp`

**Interfaces:**

- Produces:

```cpp
namespace lattice {
class Oversampler4x {
public:
    void reset();
    int latencySamples() const;            // at the BASE rate, rounded up
    void upsample(float in, float out[4]); // base-rate sample -> 4 oversampled samples
    float downsample(const float in[4]);   // 4 oversampled samples -> 1 base-rate sample
};
}
```

- [ ] **Step 1: Write the failing tests.** The base rate is 48 kHz.

```cpp
TEST_CASE("oversampler: passband flat to 18 kHz")
    // up then down a sine at 1k, 10k, 18k: output amplitude within ±0.1 dB of input (after latency)
TEST_CASE("oversampler: decimation rejects >= 80 dB above 26 kHz")
    // feed downsample() a 192k-rate sine at 30k, 50k, 90k: base-rate output rms <= -80 dB re input
TEST_CASE("oversampler: latency is reported correctly")
    // impulse up+down: peak of output lands at latencySamples() (±1)
```

- [ ] **Step 2: Run the tests and check they fail.**

- [ ] **Step 3: Implement `Oversampler4x`.**
  - Two cascaded 2× half-band stages, each a polyphase linear-phase FIR.
  - Choose tap counts that meet the tests. Around 63 taps for the first
    stage and 19 for the second is a reasonable starting point.

- [ ] **Step 4: Run the tests and check they pass.** Also remove the
  `[.oversampled]` hidden tag from the VCO aliasing test and run it.
  - Expected: it passes. If it doesn't, follow that test's instruction and
    report the measured value.

- [ ] **Step 5: Commit.** Message: `Add 4x oversampler and enable VCO aliasing test`.

---

### Task 5: Engine (mono voice, MIDI, VCA, parameter smoothing)

**Files:**

- Create:
  - `dsp/include/lattice/Engine.h`
  - `dsp/src/Engine.cpp`
- Test:
  - `tests/test_engine.cpp`

**Interfaces:**

- Consumes:
  - `Envelope`, `Smoother`, `Vco`/`VcoParams`, `LadderFilter`/`LadderMode`
    and `Oversampler4x`, as defined above.
- Produces:

```cpp
namespace lattice {
struct EngineParams {
    // VCO1
    int   vco1Coarse = 0;        // semitones, -24..24
    float vco1Fine = 0.0f;       // semitones, -1..1
    VcoParams vco1{};
    float mixVco1 = 1.0f;        // 0..1
    // Ladder (VCF2)
    float ladderCutoffHz = 20000.0f;  // 20..20000
    float ladderRes = 0.0f, ladderDrive = 0.0f;
    float ladderEnv1Amt = 0.0f;  // -1..1, maps to ±8 octaves of cutoff shift at full envelope
    LadderMode ladderMode = LadderMode::LP; bool ladderSlope24 = true;
    float ladderOut = 1.0f;      // 0..1
    // Envelopes: seconds, sustain 0..1, velocity amounts 0..1
    float env1A = 0.002f, env1D = 0.3f, env1S = 1.0f, env1R = 0.1f, env1Velo = 0.0f;
    float env2A = 0.002f, env2D = 0.3f, env2S = 1.0f, env2R = 0.1f, env2Velo = 0.0f;
    // Play
    bool  legato = false;
    float bendRangeSemis = 2.0f; // 0..12
    float masterVolume = 0.7f;   // 0..1 linear
};
struct MidiEvent {
    enum class Type { NoteOn, NoteOff, PitchBend, AllNotesOff };
    int sampleOffset;            // within the block
    Type type;
    int note = 0;                // NoteOn/NoteOff
    float value = 0.0f;          // NoteOn: velocity 0..1; PitchBend: -1..1
};
class Engine {
public:
    void prepare(double hostSampleRate, int maxBlockSize);
    void setParams(const EngineParams& p);   // once per block, before process(); smoothed internally
    // events sorted by sampleOffset; any numSamples >= 0, even > maxBlockSize
    void process(const MidiEvent* events, int numEvents, float* outL, float* outR, int numSamples);
    int latencySamples() const;              // from Oversampler4x
};
}
```

**Signal flow:**

1. VCO1 is scaled by `mixVco1`.
2. It goes through the ladder. Cutoff is
   `ladderCutoffHz · 2^(8 · ladderEnv1Amt · env1Level · veloScale1)`.
3. The result is scaled by `ladderOut`.
4. Then the VCA multiplies by `env2Level · veloScale2`.
5. The VCO, ladder and both envelopes all run at 4×.
6. The signal is decimated, scaled by `masterVolume`, and copied to both
   channels.

`veloScale = 1 − velo · (1 − velocity)`, following the manual §4.13: at a
Velo setting of 0, velocity has no effect.

**Note handling:**

- Mono, last-note priority, with a 16-note held stack.
- `legato = true`: the envelopes don't retrigger while another key is held.
- `legato = false`: every note-on retriggers.
- Releasing the sounding note while others are held returns to the most
  recently pressed held note. It retriggers only when `legato == false`.
- A pitch bend of ±1 means ±`bendRangeSemis`.
- `AllNotesOff` empties the stack and sends both envelopes to release.

- [ ] **Step 1: Write the failing tests.** Each renders through the public
  `process()` at 48 kHz unless stated.

```cpp
TEST_CASE("engine: silent without notes")                     // 1 s, all samples == 0.0f
TEST_CASE("engine: A4 plays 440 Hz")                          // note 69 vel 1: peakFrequency 440 ±0.5%
TEST_CASE("engine: pitch correct at common sample rates")     // 44100, 96000, 192000: same ±0.5%
TEST_CASE("engine: note off releases to silence")             // env2R 0.1: rms of [0.2 s..0.3 s after off] < -90 dBFS
TEST_CASE("engine: last-note priority returns to held note")  // 60 on, 64 on, 64 off -> pitch of note 60 ±0.5%
TEST_CASE("engine: legato on does not retrigger")
    // env2 A=0.002 D=0.05 S=0; legato=true: 60 at 0 s, 64 at 0.5 s (60 still held): rms(0.5..0.6 s) < -60 dBFS
TEST_CASE("engine: legato off retriggers")                    // same with legato=false: rms(0.5..0.6 s) > -30 dBFS
TEST_CASE("engine: pitch bend")                               // bend +1, range 2, note 69 -> 493.88 Hz ±0.5%
TEST_CASE("engine: velocity scaling")                         // env2Velo 1: vel 0.5 output rms 6 dB (±1) below vel 1; env2Velo 0: equal ±0.5 dB
TEST_CASE("engine: env1 opens filter")                        // cutoff 200 Hz, env1Amt 1, S=1: magnitude of 10th harmonic of 110 Hz >= 20 dB higher than env1Amt 0
TEST_CASE("engine: block size independence")
    // same events rendered with block sizes {1, 7, 64, 512, 4096} and a pass with interleaved 0-sample
    // process() calls: all outputs bit-identical
TEST_CASE("engine: silence settles to zero")
    // play 0.1 s then release, render 10 s more: last 1 s all samples == 0.0f
TEST_CASE("engine: midi edge cases")
    // note-off for a note never pressed: no crash, still silent; note 60 on twice then off once: releases (silent after release);
    // AllNotesOff while 3 notes held: silent after release time; notes 0 and 127: no NaN, |x| <= 4
TEST_CASE("engine: stability fuzz")
    // 300 random EngineParams (seeded mt19937, every field drawn across its full range), 0.1 s note each:
    // no NaN/Inf, |x| <= 4
TEST_CASE("engine: parameter change is smooth")
    // steady note, cutoff jumps 200 Hz -> 10 kHz between blocks: max |x[n]-x[n-1]| over the transition
    // <= 2x the max over the 0.1 s after it
```

- [ ] **Step 2: Run the tests and check they fail.**

- [ ] **Step 3: Implement `Engine`.**
  - Smooth the continuous parameters with `Smoother`, updating them once
    per oversampled sample.
  - Smooth cutoff in log-frequency.
  - Switch discrete parameters (mode, slope, legato) at the block boundary.
  - Seed the VCO drift with `setDrift(2.0f, 1)`.
  - `process` splits the block at event offsets and renders each segment
    sample by sample.

- [ ] **Step 4: Run the tests and check they pass.**

- [ ] **Step 5: Commit.** Message: `Add mono engine with MIDI handling, VCA and parameter smoothing`.

---

### Task 6: `lattice-render` command-line tool

**Files:**

- Create:
  - `tools/render/main.cpp`
  - `tools/render/CMakeLists.txt`
  - `tools/render/WavWriter.h` (header-only, 32-bit float WAV)
- Modify:
  - `CMakeLists.txt` to add `tools` when `LATTICE_BUILD_TOOLS` is on.
- Test:
  - `tests/test_render_cli.cpp`, which runs the built binary through
    `std::system`. The binary's path comes in from CMake as a compile
    definition.

**Interfaces:**

- Consumes: `Engine`, `EngineParams` and `MidiEvent`.
- Produces this command line:
  `lattice-render --out FILE.wav [--sr 48000] [--seconds 2] [--notes NOTE:START:LEN:VEL,...] [--param name=value ...]`
  - `--param` names are the `EngineParams` field names written in
    snake_case, for example `ladder_cutoff_hz=800` or `vco1_saw=0.5`.
  - Unknown names exit with code 2 and an error message.

- [ ] **Step 1: Write the failing tests.**
  - Render `--notes 57:0:1:1 --seconds 1.5`. Check that the WAV exists,
    the header is valid (float, 2 channels, 48000 Hz), and its peak
    frequency is 220 ±0.5%.
  - Run it twice and check the files are byte-identical.
  - `--param nope=1` exits with code 2.

- [ ] **Step 2: Run the tests and check they fail.**

- [ ] **Step 3: Implement the tool.** Parse the arguments by hand, with no
  library. Render in blocks of 512.

- [ ] **Step 4: Run the tests and check they pass.**

- [ ] **Step 5: Commit.** Message: `Add lattice-render CLI`.

---

### Task 7: JUCE plugin (parameters, state, MIDI, generic editor)

**Files:**

- Create:
  - `plugin/CMakeLists.txt`
  - `plugin/Parameters.h`
  - `plugin/Parameters.cpp`
  - `plugin/PluginProcessor.h`
  - `plugin/PluginProcessor.cpp`
- Modify:
  - `CMakeLists.txt`: when `LATTICE_BUILD_PLUGIN` is on, fetch JUCE `9.0.7`
    and add `plugin`.
  - `tests/CMakeLists.txt`: add `lattice_plugin_tests`, only when the
    plugin is built.
  - `.github/workflows/ci.yml`: on Linux, install JUCE's dependencies, and
    build and run the plugin tests.
- Test:
  - `tests/test_plugin_state.cpp`

**Interfaces:**

- Consumes:
  - `Engine`, `EngineParams` and `MidiEvent`.
- Produces:
  - `juce::AudioProcessorValueTreeState::ParameterLayout lattice::createParameterLayout();`
  - `lattice::EngineParams lattice::readParams(const juce::AudioProcessorValueTreeState&);`
  - class `LatticeProcessor : juce::AudioProcessor`
  - The parameter IDs below, each as `juce::ParameterID{id, 1}`. These IDs
    are frozen.

| ID | Range / choices | Default |
|---|---|---|
| `vco1_coarse` | int −24..24 | 0 |
| `vco1_fine` | −1..1 st | 0 |
| `vco1_saw`, `vco1_square`, `vco1_tri`, `vco1_sub` | 0..1 | 1, 0, 0, 0 |
| `vco1_sub_wave`, `vco1_ultra`, `vco1_pw`, `vco1_metal` | 0..1 | 0 |
| `mix_vco1` | 0..1 | 1 |
| `ladder_cutoff` | 20..20000 Hz, skew so 1 kHz is at the middle | 20000 |
| `ladder_res`, `ladder_drive` | 0..1 | 0 |
| `ladder_env1_amt` | −1..1 | 0 |
| `ladder_mode` | choice LP/BP/HP | LP |
| `ladder_slope` | choice 12 dB/24 dB | 24 dB |
| `ladder_out` | 0..1 | 1 |
| `env1_attack`, `env1_decay`, `env1_release`, and the same for `env2_*` | 0.002..10 s, skew so 0.3 s is at the middle | 0.002 / 0.3 / 0.1 |
| `env1_sustain`, `env2_sustain` | 0..1 | 1 |
| `env1_velo`, `env2_velo` | 0..1 | 0 |
| `legato` | bool | false |
| `bend_range` | 0..12 st | 2 |
| `master_volume` | 0..1 | 0.7 |

**Plugin settings:**

- `juce_add_plugin(Lattice ...)` with:
  - `COMPANY_NAME "Lattice"`,
  - `PLUGIN_MANUFACTURER_CODE Ltcs`,
  - `PLUGIN_CODE Ltc1`,
  - `FORMATS VST3 Standalone`,
  - `IS_SYNTH TRUE`,
  - `NEEDS_MIDI_INPUT TRUE`,
  - `VST3_CATEGORIES Instrument Synth`,
  - `COPY_PLUGIN_AFTER_BUILD FALSE`.
- Compile definitions:
  - `JUCE_WEB_BROWSER=0`,
  - `JUCE_USE_CURL=0`,
  - `JUCE_VST3_CAN_REPLACE_VST2=0`.
- Buses:
  - A **stereo input bus that is disabled by default**. It's reserved for
    the external input in milestone 2. Adding it now keeps Reaper's pin
    mapping stable later.
  - A stereo output.

**Processor behaviour:**

- `processBlock`:
  - Uses `juce::ScopedNoDenormals`.
  - Converts the `MidiBuffer` to `MidiEvent`s. CC 120 and CC 123 become
    `AllNotesOff`. A note-on with velocity 0 becomes a NoteOff.
  - Calls `setParams(readParams(apvts))`, then `engine.process`.
- `prepareToPlay` calls `setLatencySamples(engine.latencySamples())`.
- State is stored as the APVTS XML, with a `stateVersion="1"` attribute.
- The editor is `juce::GenericAudioProcessorEditor`.

- [ ] **Step 1: Write the failing tests.**

```cpp
TEST_CASE("plugin: state round trip")
    // set every parameter to a random legal value, getStateInformation, new processor, setStateInformation:
    // every parameter's value equal (exact for choices/bools/ints, 1e-6 for floats)
TEST_CASE("plugin: renders a note")
    // prepareToPlay(48000, 512), feed note-on 69 in a MidiBuffer, processBlock x 100: output non-silent, no NaN
TEST_CASE("plugin: parameter IDs are frozen")
    // the set of parameter IDs equals the literal list in the table above (catches accidental renames)
```

- [ ] **Step 2: Run the tests and check they fail.**
  - First install JUCE's Linux dependencies:
    `sudo apt-get install -y libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev`
  - Then run:
    `cmake -B build && cmake --build build -j && ctest --test-dir build -R plugin --output-on-failure`
  - Expected: the build fails because the plugin sources are missing.

- [ ] **Step 3: Implement the processor and parameters.**

- [ ] **Step 4: Run all the tests and check they pass.** Also check that
  the Linux VST3 builds: `cmake --build build --target Lattice_VST3`.

- [ ] **Step 5: Commit.** Message: `Add JUCE VST3 plugin wrapping the engine`.

---

### Task 8: Windows build, pluginval, artifact, README

**Files:**

- Modify:
  - `.github/workflows/ci.yml`
- Create:
  - `README.md`

**Interfaces:**

- Consumes the `Lattice_VST3` target from Task 7.
- Produces a downloadable artifact named `Lattice-VST3-Windows`. It's a zip
  containing the `Lattice.vst3` bundle folder.

- [ ] **Step 1: Add the `windows-vst3` job** on `windows-2022`.
  1. Configure:
     `cmake -B build -G "Visual Studio 17 2022" -A x64 -DLATTICE_BUILD_TESTS=OFF -DLATTICE_BUILD_TOOLS=OFF`.
  2. Build: `cmake --build build --config Release --target Lattice_VST3`.
  3. Download pluginval's `pluginval_Windows.zip` from the latest release
     of github.com/Tracktion/pluginval.
  4. Validate:
     `pluginval.exe --strictness-level 5 --validate-in-process --skip-gui-tests --validate build/plugin/Lattice_artefacts/Release/VST3/Lattice.vst3`.
  5. Upload `build/plugin/Lattice_artefacts/Release/VST3/Lattice.vst3` with
     `actions/upload-artifact@v4` as `Lattice-VST3-Windows`.

- [ ] **Step 2: Write `README.md`.** It has four sections:
  1. **What this is.** One paragraph, with no trademarked product name in
     the title.
  2. **Download.** Actions → latest green run → `Lattice-VST3-Windows`.
  3. **Install.**
     - Unzip so the folder is at
       `C:\Program Files\Common Files\VST3\Lattice.vst3`.
     - In Reaper: Options → Preferences → Plug-ins → VST → Re-scan.
     - Insert the plugin on a track as an instrument.
  4. **Build locally.** The CMake commands.

- [ ] **Step 3: Push and check CI.**
  - Run: `git push -u origin main`, then
    `gh run watch` (or poll `gh run list --limit 1`).
  - Expected:
    - both jobs green,
    - pluginval reports `SUCCESS`,
    - the artifact is listed on the run.
  - If pluginval fails, fix the cause in the plugin. Don't lower the
    strictness.

- [ ] **Step 4: Commit and push.** Message: `Add Windows VST3 CI build with pluginval and README`.

- [ ] **Step 5: Owner check (manual, by the owner in Reaper).** This is the
  milestone's exit gate. The owner confirms:
  - the plugin appears after a rescan,
  - notes play,
  - the generic sliders change the sound with no zipper noise,
  - automation records and plays back,
  - a saved project reopens with the same sound,
  - stopping the transport doesn't leave a stuck note.
