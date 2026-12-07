# Changelog

Each version installs as its own plugin, named with its version (for example **Pullup Selecta 1.1**), so you can keep several versions installed and load them side by side. Every release bumps the minor version. A patch number (1.1.1) marks a rebuild of the same version and replaces it in place.

Downloads: the repo's **Releases** page has a zip for each version, containing the VST3 and the standalone app.

## 1.4 — user presets, Mutate, cleaner slices

Plugin name `Pullup Selecta 1.4` · plugin code `Ps14` · bundle ID `com.omnicoaudio.pullupselecta.v1-4`

- **User presets.** The preset menu starts with a **User** submenu: **Init** (an empty pattern), your saved presets, then **Write**, **Duplicate to User**, **Rename** and **Delete**. The **Write** button sits next to the preset name. Factory presets are never overwritten: writing a factory pattern always asks for a new name. Writing over one of your own presets, or saving under a name that already exists, asks you to confirm first. Right-click the preset name for the same actions. User presets are files in `~/Library/Application Support/Omnico Audio/Pullup Selecta/User Presets`, so every installed version shares them.
- **Edited marker.** As soon as you change a pattern, its name gets an asterisk (`2-step garage*`). Saving suggests the name with the asterisk, which you can change.
- **Mutate.** Makes 3-5 small changes in the style of the pattern: velocity nudges, ghost notes beside texture hits, a hat or shaker roll, a chance setting, a hit moved by one step, or a busy row thinned. Anchors never move: kicks on the beat, the backbeat snare or clap, and accented hits. Mutate again for another variation, or Write to keep it.
- **Longer patterns repeat the beat.** Raising the step count copies the existing bars into the new ones instead of leaving them empty. Rows with their own loop length are left alone.
- **Bank B folds away** when the pattern doesn't use it, and the window gets shorter. Click the Bank B header to show or hide it. It opens on its own when a preset uses it or you drop samples onto pads 9-16.
- **Drag to set velocity.** Click and hold a hit, then drag up to make it louder or down to make it quieter (hold Shift for fine steps). The value shows above the hit while you drag. A plain click still turns a hit on or off. Hits are drawn larger and brighter the louder they are.
- **No clicks when a sound is cut short.** Every hit now ends with a short fade (8 ms by default) wherever it stops early: at its end point, a slice edge, the end of its decay, the end of a gated note, or when a choke group cuts it (closed hat cutting the open hat, for example). Slices also fade in. The Pad tab's **Fade** control (0-50 ms) sets it per pad.
- **Re-roll** (was Reseed) gives humanize a new set of timing and velocity nudges at the same amount. Its tooltip now says so.
- **Higher-contrast waveform**: deep sage for quiet tails, through gold, to bright coral at the peaks.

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
