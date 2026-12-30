# Pullup Selecta

A 16-pad, drums-only UK garage sampler and step sequencer, built with JUCE. It's a VST3, Audio Unit and standalone app for macOS (Apple Silicon and Intel) and a VST3 and standalone app for Windows (x64).

**Status: beta (1.17).** The sequencer, sampler, recording-to-kit, song mode, MIDI drag-out, multi-out, undo and state saving all work and are tested. Still to come before a paid launch: signed and notarised installers, a factory sample library, and send effects. See the project spec for the roadmap.

## Install

Download the zip for your system from the **Releases** page and follow `INSTALL.txt` inside it.

- **macOS 12 or later**, Apple Silicon or Intel: copy the `.vst3` to `/Library/Audio/Plug-Ins/VST3/`, the `.component` (Audio Unit, for Logic and GarageBand) to `/Library/Audio/Plug-Ins/Components/`, and the app to Applications. Until the builds are signed and notarised, run `xattr -dr com.apple.quarantine` on each copied file (INSTALL.txt has the exact commands).
- **Windows 10 or later**, 64-bit: copy the `.vst3` folder to `C:\Program Files\Common Files\VST3\`. SmartScreen may warn about the Standalone app until it's code-signed: choose **More info**, then **Run anyway**.
- Then rescan plugins in your DAW. Each version installs as its own plugin, so older projects keep opening with the version they were made in.

**Getting started:** press play in your DAW and pattern A plays the built-in kit. Up and down arrows change preset, Cmd-Z / Ctrl-Z undoes any change, and dropping a long recording anywhere on the plugin turns it into a kit.

## Building

- Building on a Mac: [docs/BUILDING-macOS.md](docs/BUILDING-macOS.md)
- Building on Windows: install Visual Studio 2022 or later with C++ and CMake 3.22 or later, then run `cmake -B build -A x64` and `cmake --build build --config Release`. JUCE downloads automatically.
- Playable browser prototype (Phase 0): <https://claude.ai/artifact/G9AXkujGeG5imP7BU6QC56>

## Versions

Every release is named with its version (**Pullup Selecta 1.1**, **1.2** and so on) and installs as its own plugin with its own ID, so versions sit side by side in your DAW instead of overwriting each other. Download them from the **Releases** page. [CHANGELOG.md](CHANGELOG.md) lists what changed in each version.

To cut a release, bump `project(PullupSelecta VERSION x.y.0)` in `CMakeLists.txt`, add a `## x.y` section to [CHANGELOG.md](CHANGELOG.md), and push to `phase-1-core`. The plugin name, plugin code (`Ps` + major + minor) and bundle ID all follow from the version. CI builds and tests on macOS (universal: Apple Silicon and Intel, VST3 + AU + Standalone) and Windows (x64), and runs the engine tests on Linux. A release step then checks whether `vx.y.0` already has a release. If it doesn't, it creates the release and tag on that commit, attaches the macOS zip and the Windows zip, and uses the changelog section as its notes. The macOS build and engine tests must pass; if only the Windows build fails, the release goes out with the macOS zip alone. Releases made by hand from the Releases page get the zips attached too.

## What's in it

- **16 drum pads** in two banks. Bank A: kick, snare, rim, clap, closed and open hat, shaker, block. Bank B: kick 2, snare 2, high and low tom, conga, cowbell, ride, crash. Each holds a sample of up to 30 seconds, plus up to 7 layers (WAV, AIFF, FLAC, MP3, OGG) by drag and drop or the Load button. Longer files keep their first 30 seconds; the region picker comes in Phase 2.
- **Host-synced, sample-accurate sequencing** at 840 ticks per beat, so triplets, quintuplets and septuplets land exactly. It has an internal clock for the standalone app or when the host is stopped.
- **8 patterns (A–H)**, each 4 to 256 steps (up to 16 bars). The **Bar** buttons next to Length pick which bar you're editing; the bar under the playhead is tinted, and **Follow bar** keeps the view on it while playing. The left and right arrow keys move between bars. Switching patterns while playing waits for the end of the current one.
- **Per-pad resolution**: 1/4, 1/8, 1/16, 1/32, plus 1/8, 1/16 and 1/32 triplets, quintuplets and septuplets. Each pad can also have its own **row loop length** for polymeter.
- **Per-step settings**: velocity, accent, probability, ratchet (×1 to ×8), pitch, gate, nudge, condition (A:B, Fill, Not fill, First, Not first) and slice. **Parameter locks** cover tune, start, decay, cutoff, resonance and drive.
- **Groove**: 10 templates plus the loaded preset's own swing, an amount control (0–150%), seeded humanize, and a **Skip** control that morphs a 4x4 kick toward 2-step. Swing is capped by tempo (about 66% below 100 BPM, 62.5% at 120, 58% from 135) so the short 16th never gets too short. **Humanize** follows the family's timing research: slow, correlated (1/f) drift per lane plus a little jitter, with the kick kept on the grid, hats and shaker sharing half their drift, and every offset capped at 15% of a 16th (at most 20 ms). 50% gives the research defaults.
- **Fills**: a library of 30 fills (UK garage, house and drum and bass; simple, medium and complex), from rim stutters and open-hat lifts to tom descents, 8-bar snare builds and high-pass filter sweeps landing on a crash. Tap **Fill** to arm one; it ends on the next bar line. Pick a specific fill, a random one from a style, or your pattern's own Fill steps, and set **Auto fill** to play one every 4, 8 or 16 bars.
- **Sound per pad**: tune, start and end, reverse, one-shot or gated playback, attack and decay, low-, high- or band-pass filter, drive, MPC60, SP-1200 and S950 style character modes, choke groups, slicing (even or by transients), level, pan and accent boost.
- **Song mode** (Song tab): chain patterns, each played 1–32 times, into a song of up to 32 parts that loops. In a DAW the song follows the DAW's position, so starting playback anywhere plays the right part.
- **MIDI drag-out**: drag **Drag MIDI: pattern** or **Drag MIDI: song** onto a MIDI track to drop the part as it plays (groove and humanize included), or click to save a .mid file.
- **Round robin and velocity layers**: up to 8 sounds per pad, from files or from more choices in a recording (Mix tab, **Layers**), played in turn, by velocity (soft to hard by loudness) or at random.
- **Undo and redo** (Cmd-Z / Ctrl-Z, Shift-Cmd-Z / Ctrl-Y, or the buttons on the tab row) for every change to the patterns and pad settings, one step per gesture.
- **Pattern copy, paste, duplicate and clear**: right-click a pattern letter.
- **Interface size** 75–150% (UI on the tab row), remembered across versions. The window never grows past your screen; it scrolls instead.
- **Bus compressor** and master level.
- **Multi-out**: eight stereo outputs. Turn on outputs 2–8 in your DAW, then pick each pad's output with **OUT** on the Kit tab, or **Outputs** for all pads (by group, or pads 1–8 on outputs 1–8). Extra outputs carry the dry pad (no bus compressor or fill sweep). A pad sent to an output the DAW hasn't turned on plays on Main.
- **Automation**: every pad's tune, decay, level, pan and mute is a DAW parameter (80 in all), so they can be automated or mapped to a controller. Changes made in the plugin show up in the DAW, and the other way round.
- **83 pattern presets** in 10 families (UK garage, minimal garage, house, minimal and micro, breaks, bass music, jungle, drum and bass, global roots, experimental), each with its origin, who popularised it and a key record. The preset menu has a submenu per family. Loading a preset can set the tempo and swing as well. The research behind every style, with sources and confidence ratings, is in [docs/PRESETS.md](docs/PRESETS.md).
- **Step brightness follows velocity**, so ghost notes read faint. The waveform is coloured by loudness, from deep sage for quiet parts through gold to coral for the peaks. Every hit fades out (8 ms by default) wherever it's cut short, and slices fade in too, so nothing clicks.
- **The look:** Matrix Pastel, a minimal dark design in monospaced type with one brass accent. Each drum row has a pastel colour, hits are squares sized by velocity, and a dotted trail shows how long each sound rings. Pad, step, mix and Core controls sit in the **Sound** drawer under the grid.
- **MIDI out:** every hit is sent as a note (pad 1 = C1 ... pad 16 = D#2, channel 1), so a DAW can record the pattern on a MIDI track. Switch it with [MIDI out].
- **RATE** (in a DAW): play at the DAW's tempo times 1/0.25 to 1/8, in time with the DAW's bars. The Standalone has its own Play and BPM instead.
- **Core recording** (Kit tab): drop a long recording and Pullup Selecta finds every sound in it, sorts them by type and fills the pads. Each pad keeps ranked alternatives (◀ ▶), **Retake as…** re-picks a pad as another type, and the event map lets you click any sound to hear it or drag it onto a pad.
- **Fit to role** shapes each recorded sound for its job: role filters, **PUNCH** (transient shaping: up to 6 dB more attack on kicks and snares, a tighter tail), **SUB** (a sine under kicks at the kick's own pitch, with a short drop), levels set by how loud each hit is over its loudest 30 ms rather than its overall RMS, gentle compression and a −1 dBFS ceiling. **KEY** tunes kicks, toms and tones to the nearest note of the track's key, and **shift-clicking** a choice number layers that sound under the pad's own.
- **User presets**: a User submenu with Init, your own presets, Write, Duplicate, Rename and Delete. Edited patterns show an asterisk. Factory presets can't be overwritten.
- **Mutate** makes a few small, genre-safe changes to the pattern without moving its anchors (kicks on the beat, the backbeat, accents).
- **Bank B folds away** when a pattern doesn't use it; click its header to show it.
- **State is saved with your project**, including any samples you've loaded (embedded as 16-bit PCM).

## MIDI map

| Notes | Action |
| --- | --- |
| C1–D#2 (36–51) | Trigger pads 1–16 |
| C3–G3 (60–67) | Queue patterns A–H |
| C4 (72) | Arm a fill |

## Editing in the plugin

- Each lane has **‹ ›** (other sounds for that pad from the core recording), **L** (lock the lane against Mutate), **M** and **S**. Space plays and stops in the Standalone; up and down change preset (shared with Nodal Selecta), left and right change bar.
- Click a step to turn it on or off. **Click and drag a hit up or down** to change its velocity (Shift for fine steps); louder hits are drawn larger and brighter. **Right-click** (or Alt-click) a step to select it and open the Step tab.
- With a step selected, turning Tune, Start, Decay, Cutoff, Resonance or Drive on the Pad tab **locks** that value to the step. The knob label turns gold, and the step shows a dot.
- Click a pad name to select it and hear it.
- Raising the step count repeats the beat into the new bars.
- **Write** saves the pattern to your User presets. Right-click the preset name to write, duplicate, rename or delete. Right-clicking items inside the open menu isn't possible with the menus the plugin uses, so those actions also sit at the bottom of the User submenu.
- Drop an audio file onto a row to load it onto that pad. Drop **several files or a folder** (up to 16 samples) to fill consecutive pads from that row, in filename order. Dropped outside the rows, they fill the set from pad 1. **Load sample…** takes several files or a folder too.

## Project layout

```
Source/engine/    Plain C++ (no JUCE): pattern model, presets, fills, groove, sequencer, sampler, placeholder kit
Source/plugin/    JUCE processor (host sync, MIDI, state) and editor
tests/            Engine tests and processor tests
tools/            gen_presets.js regenerates Source/engine/PresetData.inc and docs/PRESETS.md from
                  presets_source.js and the research notes in tools/research/*.json;
                  EditorSnapshot renders the editor to a PNG (-DPS_BUILD_SNAPSHOT=ON)
docs/             Build guides
```

The engine has no JUCE dependency, so its timing and sound logic can be tested on any machine:

```sh
cmake -B build -DPS_BUILD_PLUGIN=OFF && cmake --build build && ctest --test-dir build
```

## Known limitations

- The editor and audio thread share the pattern data under a lock that the audio thread only *tries* to take. If you edit at the exact moment a block is processed, that block's new hits are skipped (sounds already playing carry on). Saving and loading hold the lock only to swap data in, so this is rare.
- Undo covers patterns and pad settings, not loading a sound.
- No region picker for files longer than 30 seconds, and the built-in kit is synthesised until the factory sample library lands.
- Builds aren't signed or notarised yet, so macOS and Windows warn on first use (see Install).
- Fills that call for reverb washes or stretched samples use what the plugin has today (filter sweeps, open-hat swells, crashes). Reverb arrives with the send effects in Phase 2.
- Projects saved before the drums-only kit are migrated on load: Kick 2, Snare 2 and Perc 2 (now Conga) keep their steps and samples; the old melodic pads are dropped.
- VST3, Audio Unit (macOS) and Standalone are built. CI runs auval and pluginval on every build and reports them in the log; they become release gates once they've settled. CLAP and AAX aren't planned yet.

## Licensing

Pullup Selecta is built on **JUCE**, used under the commercial JUCE licence ([JUCE 9 EULA](https://juce.com/legal/juce-9-licence/)) rather than the AGPLv3. The free Starter tier covers annual revenue or funding up to $20,000; above that, the EULA requires a paid tier (Indie up to $300,000, Pro beyond).

The source is published on GitHub so CI builds are free, but it is not released under an open-source licence: © Omnico Audio, all rights reserved. Each release zip includes `EULA.txt` (a draft until reviewed by a lawyer), `NOTICE.txt` (JUCE, the VST3 SDK's MIT licence, trademarks, privacy) and `INSTALL.txt`. Copies of the 1.13 release, which shipped with the AGPL text, stay under that licence for anyone who already has them; from 1.14 the AGPL no longer applies.
