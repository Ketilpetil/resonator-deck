# Resonator Deck — VST3 / AU shimmer-reverb + resonatorbank (ALPHA)

> **Working title: "Resonator Deck" — a sibling of the TapeDeck plugin.**
>
> **This is an ALPHA version. Test it at your own risk.** Back up your
> sessions before using it on anything important.

Resonator Deck is a tape-deck-architecture resonator bank / shimmer reverb.
The input signal is sampled continuously into circular tape loops ("decks").
Each deck has a **write head** (always 1x) and a **read head** with free
varispeed (0.25x–4x + fine tune in cents) — the ratio between the heads gives
the pitch shift, the distance between the heads gives the delay time. Each deck
has its own **feedback loop** (read head → damping lowpass → tape saturation
(tanh soft-clip) → gain → back to the write head), so it rings like a
resonator. Several decks with different pitch ratios and gains form a
resonator bank or shimmer stack; canonical time offsets make a floating,
Górecki-like tape cloud.

The tape character (wow/flutter, hiss, saturation, "age"), the buffer handling
and the visual style are inherited from the **TapeDeck** plugin
(`tapedeck-vst`), which in turn shares its DSP core and "Soviet wave" GUI
language with the **Transformator** DAW.

## What it does

- **4 decks standard, configurable up to 8** — all parameters per deck,
  all host-automatable (VST3 parameter automation).
- Per deck: pitch ratio (varispeed 0.25–4x) + fine tune (cent),
  loop length / delay time (50 ms – 8 s), feedback gain (0–0.98, GUI warns
  above ~0.95 about self-oscillation), damping lowpass in the feedback loop,
  bandpass filter tuned to the deck's partial frequency (offset + Q),
  output gain, stereo pan, tape age (hiss + damping together), wow/flutter,
  and a per-deck **saturation** knob (clean resonance → distortion).
- **Crossfade zone at the heads** — the read and write heads never meet with
  a click; cubic Hermite interpolation at varispeed; the safe head distance is
  computed from the relative speed so the read head never chases the write
  head abruptly.
- **One LFO per deck**: target (volume, varispeed, loop length, feedback,
  damping, pan), rate (Hz or tempo-synced 1/4–1/32 incl. dotted and triplets),
  depth, wave (sine, triangle, exponential, random step), phase — with random
  start phase on MIDI note-on.
- **Globals**: mix (dry/wet), input/output gain, master damping lowpass in the
  feedback (prevents treble build-up in pitch-up decks), number of active
  decks.
- **Preset system with A/B and morphing** — 12 factory presets:
  *Harmonic Bloom, Bell Plate, Piano Drift, Membrane, Vowel, Golden Drift,
  Shimmer Octaves, Górecki Canon, Plate Wash, Hall Bloom, Spring Tape,
  Tape Cloud* — the last four lean toward conventional reverb/spring sounds.
- All modulation is click-free (smoothing on every parameter); feedback is
  clamped and soft-limited in the loop, so nothing self-oscillates hard.

## Install

Drag the plugin to the right folder, then rescan plugins in your DAW:

- **macOS**: copy `Resonator Deck.vst3` to `~/Library/Audio/Plug-Ins/VST3/`
  (if your DAW only scans `~/Library/Audio/Plug-Ins/VST/`, put it there
  too). The AU goes to `~/Library/Audio/Plug-Ins/Components/`. If macOS
  complains, run `xattr -cr "~/Library/Audio/Plug-Ins/VST3/Resonator Deck.vst3"`.
- **Linux (Ubuntu/Debian)**: copy `Resonator Deck.vst3` to `~/.vst3/` and
  `Resonator Deck.lv2` to `~/.lv2/`, then rescan in Ardour / Bitwig / Carla /
  REAPER.

## Build from source

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target ResonatorDeck_All -j      # VST3 (+AU on macOS) + Standalone
cmake --build build --target resonator_tests -j         # headless tests + audible test
./build/resonator_tests                                 # unit tests + CPU bench + renders
                                                        # build/ResonatorDeck_AudibleTest.wav
```

Formats built per platform: **macOS**: VST3 + AU + Standalone app.
**Linux**: VST3 + LV2 + Standalone. Requires JUCE 8 (fetched automatically,
or a local checkout at `../JUCE`).

The headless test target checks pitch ratio, stability at high feedback,
click-free head crossfade, runs a **CPU benchmark with 8 decks at 96 kHz**,
and renders an audible test file (impulse + A-minor arpeggio through all 8
presets) to `ResonatorDeck_AudibleTest.wav` — listen through it to hear each
preset.

## License & credits

- Freely distributable. Released under **GPL v3**.
- Built with **JUCE** (https://juce.com) under the GPL v3 (this project is
  open source).
- Tape character (wow/flutter, hiss, tanh saturation) and the "Soviet wave"
  GUI style are inherited from the TapeDeck plugin / Transformator DAW.
- The full design specification (including the preset tables and modulation
  recipes) is stored in [docs/DESIGN-SPEC.md](docs/DESIGN-SPEC.md).
- **Vibe-coded by Ketil Vestrum Einarsen with Mistral Large ("le chonk").**
