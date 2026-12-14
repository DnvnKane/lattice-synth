# Lattice

Lattice is a monophonic analog-style synthesizer plugin (VST3) for personal use, modelled on the
architecture of a well-known 3-VCO, dual-filter, matrix-modulated analog monosynth. It is built
in milestones; see `docs/specs/` for the design and `docs/plans/` for the build plans.

Milestone 1 ("Hello sound"): VCO1 (saw, square/PWM, triangle/Metalizer, sub, Ultrasaw) → ladder
filter (LP/BP/HP, 12/24 dB, drive, resonance) → VCA, with two envelopes, mono legato, pitch bend.
The interface is the host's generic parameter view.

## Download

1. Open the repository's **Actions** tab on GitHub.
2. Click the latest run with a green tick.
3. Under **Artifacts**, download **Lattice-VST3-Windows** (a zip).

## Install (Windows 10, Reaper)

1. Unzip the download. It contains a folder named `Lattice.vst3`.
2. Move that folder to `C:\Program Files\Common Files\VST3\`, so the path is
   `C:\Program Files\Common Files\VST3\Lattice.vst3`.
3. In Reaper: **Options → Preferences → Plug-ins → VST**, then **Re-scan**.
4. Insert **Lattice** on a track as an instrument (Track → Insert virtual instrument on new track).

To update, replace the folder with a newer download and re-scan.

## Build locally

Requires CMake 3.25+ and a C++20 compiler. JUCE and Catch2 are downloaded automatically.

```bash
cmake -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

On Linux, install JUCE's dependencies first (see `.github/workflows/ci.yml`).

`lattice-render` renders the engine to a WAV without a host, e.g.:

```bash
build/tools/render/lattice-render --out test.wav --notes 45:0:1:1,52:1:1:0.8 --seconds 3 \
  --param ladder_cutoff_hz=600 --param ladder_res=0.7 --param ladder_env1_amt=0.5
```
