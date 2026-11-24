# Pullup Selecta

A 16-pad UK garage drum sampler and step sequencer, built with JUCE. It's a free VST3 for macOS (Apple Silicon first) and Windows.

**Status: Phase 1 (core plugin).** The sequencer, sampler, presets and state saving all work and are tested. The full Phase 2 feature set (Chop Composer, Ghost Notes, Rewind, drop macros, swing heatmap, send effects, sidechain duck, kit bank, undo, MIDI drag-out) is still to come. See the project spec for the roadmap.

- Building on a Mac: [docs/BUILDING-macOS.md](docs/BUILDING-macOS.md)
- Playable browser prototype (Phase 0): <https://claude.ai/artifact/G9AXkujGeG5imP7BU6QC56>

## What's in Phase 1

- **16 pads** in two banks, each loading one sample of up to 30 seconds (WAV, AIFF, FLAC, MP3, OGG) by drag and drop or the Load button. Longer files keep their first 30 seconds; the region picker comes in Phase 2.
- **Host-synced, sample-accurate sequencing** at 840 ticks per beat, so triplets, quintuplets and septuplets land exactly. It has an internal clock for the standalone app or when the host is stopped.
- **8 pattern slots**, lengths of 4 to 64 steps, and pattern switches queued to the end of the current pattern.
- **Per-pad resolution**: 1/4, 1/8, 1/16, 1/32, plus 1/8, 1/16 and 1/32 triplets, quintuplets and septuplets. Each pad can also have its own **row loop length** for polymeter.
- **Per-step settings**: velocity, accent, probability, ratchet (×1 to ×8), pitch, gate, nudge, condition (A:B, Fill, Not fill, First, Not first) and slice. **Parameter locks** cover tune, start, decay, cutoff, resonance and drive.
- **Groove**: 10 templates plus the loaded preset's own swing, an amount control (0–150%), seeded humanize, and a **Skip** control that morphs a 4x4 kick toward 2-step.
- **Fill**: hold it for an automatic snare roll into the next bar, or to play your own Fill steps.
- **Sound per pad**: tune, start and end, reverse, one-shot or gated playback, attack and decay, low-, high- or band-pass filter, drive, MPC60, SP-1200 and S950 style character modes, choke groups, slicing (even or by transients), level, pan and accent boost.
- **Bus compressor** and master level.
- **68 pattern presets** in 9 families, each with its origin, tempo, swing and density. Loading one can set the tempo and swing as well.
- **Step brightness follows velocity**, so ghost notes read faint.
- **State is saved with your project**, including any samples you've loaded (embedded as 16-bit PCM).

## MIDI map

| Notes | Action |
| --- | --- |
| C1–D#2 (36–51) | Trigger pads 1–16 |
| C3–G3 (60–67) | Queue patterns 1–8 |
| C4 (72) | Hold Fill |

## Editing in the plugin

- Click a step to turn it on or off. **Right-click** (or Alt-click) a step to select it and open the Step tab.
- With a step selected, turning Tune, Start, Decay, Cutoff, Resonance or Drive on the Pad tab **locks** that value to the step. The knob label turns gold, and the step shows a dot.
- Click a pad name to select it and hear it.
- Drop an audio file onto a row to load it onto that pad.

## Project layout

```
Source/engine/    Plain C++ (no JUCE): pattern model, presets, groove, sequencer, sampler, placeholder kit
Source/plugin/    JUCE processor (host sync, MIDI, state) and editor
tests/            Engine tests and processor tests
tools/            gen_presets.js regenerates Source/engine/PresetData.inc from the prototype's preset table
docs/             Build guides
```

The engine has no JUCE dependency, so its timing and sound logic can be tested on any machine:

```sh
cmake -B build -DPS_BUILD_PLUGIN=OFF && cmake --build build && ctest --test-dir build
```

## Known limitations in Phase 1

- The editor and audio thread share the pattern data under a lock that the audio thread only *tries* to take. If you edit at the exact moment a block is processed, that block's sequencing is skipped, which can drop a hit. Phase 2 moves to lock-free pattern updates.
- Replacing a pad's sample can free the old audio on the audio thread. Phase 2 moves that release to a background thread.
- No undo yet, no region picker for files longer than 30 seconds, and the placeholder sounds are synthesized stand-ins until the real kit lands.
- Only the VST3 and standalone builds are set up. AU is an option (`-DPS_BUILD_AU=ON`), and CLAP is planned once tested in Bitwig.

## Licensing

No licence has been chosen for Pullup Selecta's own code yet.

Pullup Selecta is built on **JUCE**, which is dual-licensed under the **AGPLv3** and the commercial **JUCE licence** ([JUCE 9 EULA](https://juce.com/legal/juce-9-licence/)). Releasing the plugin under the AGPLv3, with its source published, is one route for a free release. Distributing it without publishing the source under AGPLv3 terms means using JUCE under the JUCE licence, and depending on how it's released **a commercial JUCE licence may be required**. Check the EULA and the [JUCE licensing FAQ](https://juce.com/get-juce/#licensing-faq) before the first public release, and get legal advice if you're unsure.
