# Changelog

Each version installs as its own plugin, named with its version (for example **Pullup Selecta 1.1**), so you can keep several versions installed and load them side by side. Every release bumps the minor version. A patch number (1.1.1) marks a rebuild of the same version and replaces it in place.

Downloads: the repo's **Releases** page has a zip for each version, containing the VST3 and the standalone app.

## 1.3 — submenus, more jungle and drum and bass, preset history

Plugin name `Pullup Selecta 1.3` · plugin code `Ps13` · bundle ID `com.omnicoaudio.pullupselecta.v1-3`

- **Submenus.** The preset menu has one submenu per family. The Fill menu keeps the random modes at the top and puts every fill under Style > Level submenus.
- **Jungle and drum and bass, expanded.** They're now two families with 20 presets between them (up from 5). Jungle: hardcore breakbeat, Amen, ragga, darkside, Think break, atmospheric, jungle revival, minimal jungle and breakcore. Drum and bass: two-step, techstep, neurofunk, jump-up, liquid, rollers, drumfunk, dancefloor, minimal, halftime and sambass. Some use two-bar patterns. There are 83 presets in total.
- **Where each style came from.** Research agents gathered the origin of every preset, who popularised it and a key record, with sources. The preset message and tooltip show this, and [docs/PRESETS.md](docs/PRESETS.md) lists every style with its sources and a confidence rating.
- Projects now save their preset by name, so adding presets never mislabels an older project. Projects saved by 1.0-1.2 are mapped through the old list order.

## 1.2 — load a whole kit at once

Plugin name `Pullup Selecta 1.2` · plugin code `Ps12` · bundle ID `com.omnicoaudio.pullupselecta.v1-2`

- **Drop up to 16 samples at once.** They fill consecutive pads, starting from the row you drop them on, in filename order (numbers sort naturally, so "2 Snare" comes before "10 Ride"). Several files dropped outside the rows fill the set from pad 1.
- **Drop a folder** to load the audio files inside it, such as a sample-pack folder. Files that aren't audio are skipped.
- **Load sample…** now accepts several files or a folder.
- A summary shows what loaded where, how many files didn't fit, and any that couldn't be read or were trimmed to 30 seconds.

## 1.1 — drums only, fill library

Plugin name `Pullup Selecta 1.1` · plugin code `Ps11` · bundle ID `com.omnicoaudio.pullupselecta.v1-1`

- **Drums-only kit.** Bank B is now Kick 2, Snare 2, Tom Hi, Tom Lo, Conga, Cowbell, Ride and Crash. The Vox, Chord, Bass, Sub and Riser pads are gone. Presets were remapped, and the complex ones use Bank B.
- **Fill library:** 30 fills (UK garage, house and drum and bass; simple, medium and complex), with crash landings, pitched tom runs and high-pass filter sweeps.
- **Fill controls.** Tap Fill to arm a fill that ends on the next bar line. Choose a specific fill, a random one by style, or the pattern's own Fill steps. Auto fill can play one every 4, 8 or 16 bars. MIDI C4 arms a fill.
- **Patterns are A–H**, so they can't be mistaken for bars. Bar 1–4 buttons next to Length choose which bar to edit; the playing bar is tinted, and Follow keeps the view on it.
- **Waveform colour follows loudness:** sage for quiet parts, bone in the middle, coral for peaks.
- The window title shows the version, and the "·" separators display correctly.
- Your DAW treats 1.0 and 1.1 as different plugins, so a project made with 1.0 keeps using 1.0 for as long as 1.0 stays installed. 1.1 can read 1.0's saved data (Kick 2, Snare 2 and Perc 2 carry over, the melodic pads are dropped), ready for a future pattern import and export feature.

## 1.0 — first plugin build

Plugin name `Pullup Selecta` (no version in the name) · plugin code `PlSe`

- Phase 1 core: host-synced sequencer, 16-pad sampler with the original melodic Bank B, 68 presets, a hold-to-play snare-roll fill, and patterns 1–8.
- It installs as `Pullup Selecta.vst3`. Keep it to compare with later versions, or delete it from `~/Library/Audio/Plug-Ins/VST3/`.
