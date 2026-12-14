# Lattice — a MatrixBrute-style synth plugin (design)

Date: 2026-12-14
Status: draft for approval
Source of hardware facts: Arturia MatrixBrute User Manual v2.0.3 (rev. 25 July 2023).
Section references like "§4.12" point into that manual.

## Intent

A VST3 instrument for personal use in Reaper on Windows 10, modelled on the
Arturia MatrixBrute. It exists so the owner can find out two things without
buying the hardware:

1. whether the MatrixBrute's sound fits the sound they're aiming for, and
2. whether its workflow (the 16×16 matrix and its sequencer) suits them.

The sound should be as close to the hardware as is practical without owning
one. The workflow should follow the hardware's grid, adapted to a mouse.

"Lattice" is a working name. Arturia's name, logo and panel art are not used.

## Goals

- The sound engine follows the MatrixBrute's architecture and character
  (below).
- A 16×16 clickable grid with the hardware's three modes:
  - **PRESET**: picking and saving presets.
  - **SEQ**: the 64-step sequencer, the arpeggiator and the Matrix
    Arpeggiator.
  - **MOD**: the modulation matrix.
  - Also LFO Draw mode, which uses the grid to draw a custom LFO wave.
- The sequencer follows Reaper's tempo and transport.
- Every sound parameter can be automated from Reaper, and the plugin's state
  is saved with the Reaper project.
- Ships as a Windows 64-bit `.vst3`.

## Non-goals

- A sample-accurate clone, or matching a specific hardware unit. Nobody has
  hardware to measure against.
- Selling or distributing it, or copy protection.
- AU, macOS, AAX or 32-bit builds.
- Matching the hardware's MIDI CC numbers.
- The hardware's rear-panel, CV, pedal and sync connections.
- Hardware-only behaviour:
  - auto-tune,
  - the knob pickup modes (Hook, Jump, Scaled),
  - Panel mode (hearing the physical knob positions instead of the preset).
- Importing the hardware's presets or patterns.
- A photorealistic panel.

## Anti-goals (failure even if it technically works)

- **Sounds like a generic VA synth.** Clean filters, a Brute Factor that's
  just a gain knob, or no drive character would defeat the purpose.
- **Aliasing or digital harshness** from the distortion stages that the
  hardware wouldn't have. Those stages are Brute Factor, Metalizer, filter
  drive and the clipped sub oscillator.
- **A grid that's slower to use than plain knobs.** The grid must show
  what's going on at a glance, and every edit must take one gesture.
- **Clicks, zipper noise when moving knobs, or CPU spikes** that make it
  unpleasant to play in Reaper.

## Constraints

- Windows 10 x64, Reaper, VST3.
- Development happens on a Linux machine in the cloud, with no Windows
  machine and no Reaper on it. So:
  - Windows binaries are built by GitHub Actions on a Windows runner (MSVC),
    from the owner's GitHub repository. The owner downloads them from the
    build's artifacts.
  - Sound is checked in the cloud with a headless render tool and automated
    tests.
  - Playing it in Reaper and listening are the owner's job.
- No hardware to measure, so the sound is tuned against:
  - the manual,
  - published analyses of the ladder and Steiner-Parker filter circuits,
  - public demo recordings of the hardware.

## Approaches considered

1. **C++ with JUCE, building VST3 (chosen).**
   - Highest fidelity ceiling.
   - Oversampled nonlinear stages at low CPU.
   - Custom interface.
   - Cost: needs a Windows build pipeline.
2. **Reaper JSFX.**
   - Nothing to compile, and edits can be heard straight away.
   - Higher CPU, so less oversampling and simpler models.
   - Basic interface.
   - Rejected because "as close as possible" depends on the expensive
     parts.
3. **Faust, compiled to VST3.**
   - Fast to write filters in.
   - Weak for a custom grid and sequencer interface.
   - Rejected because the grid workflow is a goal.

The owner picked option 1.

## Design

### How it's built

- C++20, JUCE 9 (9.0.7, current stable), CMake, Catch2 v3 for tests.
- Build targets:
  - **VST3**, the deliverable.
  - **Standalone**, for quick checks.
  - **`lattice-render`**, a command-line tool. It loads a preset, plays a
    MIDI file or note list, and writes a WAV.
- GitHub Actions:
  - On every push, a Windows job builds `Lattice.vst3` and attaches it to
    the run as a zip artifact.
  - A Linux job runs the tests.
- To install, the owner unzips the download into
  `C:\Program Files\Common Files\VST3\` and rescans plugins in Reaper.
- The DSP and sequencer code is plain C++ with no JUCE dependency, so it can
  be tested on its own. JUCE wraps it for the plugin, parameters, state and
  interface.

### Signal path (§4.3–4.14)

```
VCO1 ─┐   Audio Mod (FM)
VCO2 ─┤   Sync                 ┌─ VCF1 Steiner ─┐  parallel
VCO3 ─┼─ Mixer: level + ───────┤                ├─ or VCF1→VCF2 ─ VCA ─ Analog FX ─ out (stereo)
Noise ┤   routing to VCF1/     └─ VCF2 Ladder ──┘  series
Ext in┘   VCF2/both/none
```

**VCO1 and VCO2** (exponential, §4.3.1–4.3.3)

- Coarse tuning: ±2 octaves in semitone steps.
- Fine tuning: ±1 semitone.
- Waveforms, each with its own level so they mix:
  - **Saw**, with **Ultrasaw**, which blends in two slightly time-shifted,
    slightly random copies of the saw.
  - **Square**, with **Pulse Width**.
  - **Triangle**, with **Metalizer**, a wavefolder.
- **Sub oscillator**, one octave down:
  - a level control,
  - a wave control that sweeps from a sine to a clipped, buzzier sine.
- Being exponential oscillators, they get slight slow random pitch drift.
  Default ±2 cents. Adjustable under Settings → Analog drift, and can be
  set to zero.
- Waveforms are generated with PolyBLEP/PolyBLAMP band-limiting. The
  Metalizer and the sub's clipping run inside the oversampled block.

**VCO3 / LFO3** (§4.3.4)

- Linear, so stable pitch, with no drift.
- Coarse tuning: ±2 octaves.
- Waveforms: reverse saw, square, triangle, sine.
- **Kbd Track**: on or off.
- **LFO Div**: 16, 32, 64 or 128. The same oscillator, divided down, is the
  modulation source **LFO3**.

**Noise** (§4.3.5)

- Blue, white, pink and red.

**External input**

- The plugin's stereo audio input, summed to mono.
- Feeds the mixer and the Env Follow modulation source.
- The hardware's audio gate feature (triggering the envelopes from the
  input) is left out. It may come in milestone 6.

**Audio Mod** (§4.4)

- **VCO1 > VCO2**: VCO1 modulates VCO2's frequency.
- **VCO1 < VCO3 > VCO2**: bipolar knob. Off at centre, with a small dead
  zone. Turn it either way to choose which oscillator VCO3 modulates.
- **VCF1 < VCO3 > VCF2**: bipolar knob. VCO3 modulates the cutoff of the
  filter it's turned towards.
- **VCO1 < Noise > VCF1**: bipolar knob. Noise modulates VCO1's pitch or
  VCF1's cutoff.
- All FM is exponential, as in an analog VCO.

**Sync** (§4.5)

- **VCO2 > VCO1**: VCO1 is hard-synced to VCO2.

**Mixer** (§4.10)

- A level for each of the five sources: VCO1, VCO2, VCO3, Noise, External.
- Each source has a routing button that cycles VCF1, VCF2, both, or none.
- In series routing, sources can only go to VCF1 or off.

**VCF1 — Steiner-Parker** (§4.12)

- Modes: LP, BP, HP, Notch.
- Controls:
  - Cutoff,
  - Resonance (self-oscillates),
  - Drive,
  - **Brute Factor**,
  - Env 1 Amt (bipolar),
  - output level ("Steiner Out").
- Keyboard tracking is deliberately loose, as on the hardware.
- Model: zero-delay-feedback Steiner-Parker (Sallen-Key-like) topology, with
  diode nonlinearities in the feedback path.

**VCF2 — Ladder** (§4.12)

- Modes: LP, BP, HP.
- Slope: 12 or 24 dB/octave.
- Controls: Cutoff, Resonance, Drive, **Brute Factor**, Env 1 Amt, output
  level ("Ladder Out").
- Gain-compensated: no volume dip as resonance rises.
- Model: zero-delay-feedback 4-pole ladder with a tanh per stage
  (Huovilainen style). The mode and slope come from mixing the pole outputs.

**Master Cutoff**

- Moves both filters' cutoffs together.

**Filter routing**

- Parallel, or VCF1 feeding VCF2 in series.

**Brute Factor** (one per filter)

- The filter's output is fed back to its input through a saturating stage.
  Low amounts thicken the low end. High amounts growl and become unstable.
- The Brute Factor, drive and filter stages run at 4× oversampling by
  default. Settings offers 2×, 4× or 8×.
- Tuned by ear against demo recordings.

**VCA**

- Driven by ENV 2.
- Velocity amount set by ENV 2's Velo slider.
- Modulation destination 12 (see the matrix).

**Analog Effects** (§4.14)

- One stage, emulating bucket-brigade (BBD) delays: limited bandwidth,
  companding noise, and clock-related darkening at long delay times.
- Five modes:

  | Mode | Behaviour |
  |---|---|
  | Stereo Delay | Two taps, left then right. About 100 ms and 200 ms at 12 o'clock; maximum about 0.5 s. |
  | Mono Delay | One centred tap. |
  | Chorus | Modulated delay, 5–50 ms. |
  | Flanger | Modulated delay, 0.5–10 ms. |
  | Reverb | Recirculating BBD delays with varied times. |

- Five controls:
  - Delay Time,
  - Regeneration,
  - Tone/Rate: a tone filter for the delays and reverb, the modulation rate
    for chorus and flanger,
  - Width/Depth: stereo width for the delays and reverb, modulation depth
    for chorus and flanger,
  - Dry/Wet.
- All five controls are modulation destinations.

### Voices and playing (§4.6–4.8)

**Voice modes**

- **Mono**.
- **Paraphonic**: up to three notes, one per VCO, sharing the filters and
  VCA.
- **Duo-Split**:
  - The upper part is VCF1, controlled by ENV1 and ENV2, and gets the pitch
    bend.
  - The lower part is VCF2, controlled by ENV3 through a hidden VCA, and
    gets the sequencer and arpeggiator.
  - Split point and lower-part octave are settable.
  - Glide can be switched on separately for each part.

**Legato**

- **On**: envelopes don't retrigger while a key is held.
- **Off**: every note retriggers.
- **Glide**: legato, plus glide only between held notes.

**Other playing controls**

- Note priority: Low, High or Last.
- **Key Hold**: holds the last note played.
- **Glide**:
  - on/off and a time control,
  - from barely noticeable to more than 5 seconds,
  - Time or Rate behaviour (§7.2): Time takes the same duration for any
    interval; Rate takes longer for wider intervals.
- **Bend range**: up to ±1 octave.
- **Mod wheel assignment**: Matrix, Master Cutoff, LFO1 vibrato rate, or
  LFO1 amount.
- **Macro knobs M1–M4**: modulation sources only.
- **Aftertouch**: channel pressure.

### Envelopes (§4.13)

- **ENV 1**: ADSR.
  - Hard-wired to both filters through each filter's Env 1 Amt.
  - **Velo/VCF**: velocity sensitivity.
- **ENV 2**: ADSR.
  - Hard-wired to the VCA.
  - **Velo/VCA**: velocity sensitivity.
- **ENV 3**: DADSR (a delay stage before the attack).
  - Does nothing until it's routed in the matrix.
  - Ignores velocity.
- Times run from 2 ms to more than 10 s.
- Curves are exponential, like an analog RC envelope.
- Each envelope has a gate light that fades during release.

### LFOs (§4.11)

- **LFO1** and **LFO2** run from about 0.055 Hz (one cycle every 18 seconds)
  to 100 Hz.
- Seven waveforms:
  - sine,
  - triangle,
  - square,
  - reverse saw,
  - saw,
  - sample & hold,
  - smooth random.
- An eighth option is a **custom drawn** wave (below).
- LFO1 has **Phase**: where the wave starts on each trigger.
- LFO2 has **Delay**: it starts late and fades in.
- **Seq-Sync**: rate follows the tempo, in straight, triplet or dotted note
  values.
- **Retrig**:
  - **Off**: free-running.
  - **Single**: one cycle after each note.
  - **Multi**: restarts on every note.
- The LFOs are bipolar, except the square wave.

### The 16×16 grid (§5)

A panel of 16 × 16 lit pads, with the three big mode buttons (PRESET, SEQ,
MOD), the Mod Amount knob and the sequencer controls around it. Row labels
are A–P and column labels are 1–16, as on the hardware. Colours follow the
hardware:

| Mode | Colour |
|---|---|
| PRESET | pink |
| SEQ | red |
| MOD | blue, with the selected pad in pink |

**MOD mode** (§5.2)

Rows are sources (§5.2.5):

| Row | Source |
|---|---|
| A | ENV 1 |
| B | ENV 2 |
| C | ENV 3 |
| D | Env Follow (level of the external input) |
| E | LFO 1 |
| F | LFO 2 |
| G | LFO 3 |
| H | Mod Wheel (only when the wheel is assigned to Matrix) |
| I | Kbd/Seq (current key or sequencer note) |
| J | Aftertouch |
| K | Velocity |
| L | Seq Mod |
| M | M1 |
| N | M2 |
| O | M3 |
| P | M4 |

Columns 1–12 are fixed destinations:

| Column | Destination |
|---|---|
| 1 | VCO1 Pitch |
| 2 | VCO1 Ultra |
| 3 | VCO1 PW |
| 4 | VCO1 Metal |
| 5 | VCO2 Pitch |
| 6 | VCO2 Ultra |
| 7 | VCO2 PW |
| 8 | VCO2 Metal |
| 9 | Steiner Cutoff |
| 10 | Ladder Cutoff |
| 11 | LFO1 Amount |
| 12 | VCA |

The manual's grid image cuts off after column 10. Columns 11 and 12 are
inferred from the hardware's list of 12 hard-wired CV destinations (§1),
which holds exactly these 12. Their order can be swapped if it turns out to
be wrong.

Columns 13–16 open four pages of four user-assignable destinations,
routes 13–28:

- A destination can be any sound parameter.
- A destination can also be **the amount of another route**, so one
  modulation can scale another (§5.2.4).
- The page-to-column limits in §5.2.4 come from holding hardware buttons,
  so they don't apply to the plugin.

Editing a route:

- Click a pad to select it. It turns pink, and the Mod Amount knob now
  edits it.
- Drag up or down on the selected pad, or turn the Mod Amount knob, to set
  the amount from −99 to +99.
- Pads with a route show blue, with brightness showing the amount.
  Negative amounts use a different colour so the sign is visible. That's a
  plugin addition; the hardware shows the sign only on the display.
- Double-click a pad to clear its route.
- A **Clear** button clears all routes. On the hardware this is Panel+MOD.
- To assign a destination to columns 13–16, right-click the column header
  and choose from a parameter menu. There's also a "learn" option: click
  learn, then move a knob. That replaces the hardware's "hold the button and
  move a knob".
- Hovering over a pad shows its source, destination and amount.

**SEQ mode — Sequencer** (§5.3.1–5.3.2, §6, §8)

- 64 steps, laid out as four blocks of 16 columns.
- Each block uses four rows (§5.3.2.3):
  - **Step**: trigger, tie, or disabled.
  - **Accent**.
  - **Slide**.
  - **Mod**: on or off. When on, the step has a −99…+99 value that feeds
    source row L.
- **Note pitch isn't on the grid**, as on the hardware:
  - Steps are recorded from MIDI input. Notes come from Reaper's MIDI
    keyboard or an external controller.
  - **Step record** (Record lit, transport stopped): each note played fills
    the current step and moves to the next. A rest button enters a rest.
    Selecting a step and then playing a note replaces that step.
  - **Real-time record** (Record lit, transport running): notes, accents,
    ties, legato and movements of the Mod knob are recorded.
  - Addition for mouse use: a small step inspector shows the selected
    step's note, and the note can be dragged up or down.
- Length: 1–64 steps, set with SEQ Length plus a pad.
- Playback controls:
  - **Rate**: 30–259.9 BPM. It follows Reaper's tempo when Host Sync is on,
    which replaces the hardware's MIDI Sync.
  - **Swing**: 50–75%.
  - **Gate**: 1–99.
  - **Step length**: 1/4, 1/8, 1/16 or 1/32, each straight, triplet or
    dotted.
  - **Direction**: forward, backward, forward-then-backward, or random.
  - **Transport**: play from the start, play/stop/continue, and
    step-backward/step-forward buttons.
- **Auto-play** (the small Sequencer button lit): pressing a key starts the
  pattern, and it plays until the key is released. The key transposes the
  pattern relative to middle C. Playing legato transposes while the pattern
  keeps going.
- Whole-pattern edits (§6.1): rotate, and extend-and-duplicate.
- Multi-step edits (§6.2): tie a range, disable a range, erase a range.
- Patterns:
  - A bank of 256 pattern slots (16 × 16). Hold **Patterns** and click a
    slot to load a pattern; hold **Save** and click a slot to save to it.
  - **Link** saves the pattern with the preset.
- **Seq/Arp sends notes**: an option to output the sequencer's notes as
  MIDI, so Reaper can record them.

**SEQ mode — Arpeggiator** (§5.3.3)

- Up to 16 held notes, each shown as a red pad.
- Orders: Up, Down, Up/Down, Random.
- Range: 1–4 octaves.
- Follows velocity.

**SEQ mode — Matrix Arpeggiator** (§5.3.4)

- Holds up to 4 notes, over 16 steps.
- Rows choose which held note plays and in which of 3 octaves.
- The red row sets the rhythm.
- A lower or upper approach note sounds one semitone below or above.
- Mod, Slide, Accent and Tie all work here too.

**PRESET mode** (§5.1)

- 16 banks (rows A–P) × 16 presets (columns 1–16).
- Click a pad to load that preset.
- Save + pad saves to that slot.
- Compare: hold PRESET and click a pad to audition a preset without losing
  the current edit.
- Init: resets to an initialised sound (Panel+PRESET on the hardware).
- The bank lives in `Documents\Lattice\` as files (JSON):
  - 256 preset files,
  - a separate 256-slot pattern bank.
- Reaper's own preset and project saving also works through the plugin
  state. The plugin state is the whole current sound plus its pattern.
- About 16 factory presets ship in bank A. The other slots start as the init
  sound.

**LFO Draw mode** (§4.11.2)

- Draws a custom 16-step LFO wave on the grid:
  - columns are steps,
  - row H is zero,
  - rows A–G are positive values,
  - rows I–O are negative values,
  - row P marks whether each step jumps or is smoothed.
- One custom wave for each of LFO1 and LFO2. Each is saved in the preset.

### Settings (plugin-wide, not per preset)

Saved globally, in the user's AppData folder:

- velocity curve,
- glide mode (Time or Rate),
- pitch-wheel dead zone,
- oversampling factor,
- analog drift amount,
- panel size,
- whether the sequencer sends MIDI notes,
- tempo when not synced to Reaper.

### Panel layout

- Sections are arranged in the hardware's general order:
  - VCOs and Audio Mod on the left,
  - mixer and filters in the middle,
  - envelopes and LFOs,
  - effects on the right,
  - the grid and the sequencer controls below.
- Original vector drawing, resizable 75–200%, dark and flat.

### Parameters and state

- Every sound control is a host-automatable parameter with a stable ID.
- The 28 route amounts (12 fixed columns plus 16 assignable) are also
  parameters, so they can be automated.
  - Route **existence** (which source drives which destination) is not a
    parameter. It's part of the preset data. 16 sources × 28 destinations
    is too many parameters for a host to handle comfortably.
- Sequencer, pattern and drawn-LFO data are saved in the plugin state.
- The state carries a version number.

### Testing and checking

Automated tests (Catch2, on Linux):

- **Oscillators**: aliasing is checked with an FFT on sweeps, and must stay
  below a set level.
- **Filters**: measured frequency response must match each model at test
  points. Each filter must self-oscillate at the right pitch. The ladder's
  gain compensation is checked.
- **Stability**: no NaN, denormal or runaway output, across extremes of
  Brute Factor, resonance and drive.
- **Matrix**: routing, amounts, and one route modulating another route's
  amount.
- **Sequencer**:
  - step timing at a given tempo and sample rate,
  - swing,
  - direction modes,
  - tie, slide and accent,
  - auto-play transposition,
  - step record from MIDI.
- **Arpeggiators**: the order of the notes each mode plays.
- **State**: saving then reloading renders identical audio.

Render checks:

- `lattice-render` renders reference WAVs of the factory presets. They're
  kept as test files and compared to catch accidental changes in the
  sound.

Owner's checks in Reaper:

- It loads and plays, parameters automate, and the sequencer follows the
  host.
- Projects save and reopen.
- Listening against MatrixBrute demos.

### Build order (milestones)

1. **Hello sound.**
   - CI builds a Windows VST3.
   - VCO1 (all waveforms), the ladder filter, ENV 1 and ENV 2, VCA, mono
     voice.
   - Generic sliders for the interface.
   - The owner confirms it loads and plays in Reaper.
2. **Full sound engine.**
   - All three VCOs, noise, external input, Audio Mod, sync, the mixer and
     its routing, the Steiner-Parker filter, filter routing, Brute Factor,
     oversampling, ENV 3, LFO 1–3, the analog effects, glide and legato.
   - Ladder: add the per-stage tanh saturation (Huovilainen style) described above. Milestone 1
     shipped with input-stage saturation only.
   - **The owner judges the sound here.** If it doesn't fit, they can stop.
3. **Modulation matrix.**
   - The matrix engine, the grid's MOD mode and the first custom panel.
4. **Sequencer.**
   - The grid's SEQ mode: the sequencer, step and real-time record,
     auto-play, host sync and patterns.
5. **Arpeggiators, presets and LFO Draw.**
   - The arpeggiator, the Matrix Arpeggiator, PRESET mode with Compare,
     LFO Draw and the factory bank.
6. **Polish.**
   - Paraphonic and Duo-Split modes, Settings, resizing, and tuning by ear
     from the owner's feedback.

## Left to the builder

- Exact DSP formulas and tuning constants within the models named above.
  This includes the Brute Factor curve, the Ultrasaw spread and the BBD
  character.
- Code structure, as long as the DSP doesn't depend on JUCE.
- Interface details beyond the layout and grid behaviour above.
- Factory preset sounds.
- If anything here conflicts with the manual, the manual wins. The only
  exceptions are the deliberate plugin adaptations listed above.
