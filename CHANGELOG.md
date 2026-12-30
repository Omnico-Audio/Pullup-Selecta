# Changelog

Each version installs as its own plugin, named with its version (for example **Pullup Selecta 1.1**), so you can keep several versions installed and load them side by side. Every release bumps the minor version. A patch number (1.1.1) marks a rebuild of the same version and replaces it in place.

Downloads: the repo's **Releases** page has a zip for each version, containing the VST3 and the standalone app.

## 1.17 — Launch readiness: stability, undo, a better built-in kit, AU and Intel Macs

Plugin name `Pullup Selecta 1.17` · plugin code `Ps1h` · bundle ID `com.omnicoaudio.pullupselecta.v1-17`

Fixes and changes from a four-part review (code against the Selecta brief, release readiness, user experience, and the market).

**Stability**
- **Opening a project while it plays can no longer crash.** Only the audio thread touches the sounding voices now; other threads ask them to fade out.
- **Sample memory is never freed on the audio thread.** A sample or layer that leaves a pad is kept until no voice uses it, then freed on the message thread. The event-map preview works the same way.
- **No allocation when a sliced pad plays** (slice points are worked out in place).
- **Saving and loading hold the pattern lock only to swap data in.** Encoding and decoding the audio, migrating old projects and rebuilding the recording analysis all happen outside it, so a save during playback no longer stalls the audio.
- **MIDI out:** a block that missed the pattern lock no longer sends the previous block's notes again. Live pad hits are echoed only when they actually played. If 256 notes are already waiting for a note-off, a new note isn't started, so nothing hangs.
- **Every way a sound ends now fades:** a stolen voice fades out over 5 ms in a spare slot instead of cutting off. Stop, opening a project, and the DAW's all-notes-off (CC 123) or all-sound-off (CC 120) fade the kit out. A sound's output is fixed when it starts, so changing OUT never jumps a sounding hit. The fill sweep's high-pass fades in and out over 10 ms, and the preview fades between sounds and at its end.
- **Repeatable randomness:** probability and random fill picks depend only on the seed and the position. Two runs, starting from bar 3, or Drag MIDI all make the same choices. Round robin restarts and Random layers replay the same way each time the transport starts. Humanize drift restarts wherever playback starts.
- **The Standalone clock counts whole samples,** so its position never drifts in a long session.
- **The saved format is now version 3.** Projects from 1.14 and earlier open with the new settings at their defaults, and song repeats are kept to 1–32.

**First run and workflow**
- **Undo and redo** for every change to the patterns and pad settings, one step per gesture: Cmd-Z / Ctrl-Z, Shift-Cmd-Z / Ctrl-Y, or Undo and Redo on the tab row. Loading a sound isn't undone, but its settings are. Up to 100 steps; opening a project starts a fresh history.
- **The arrow keys no longer overwrite your work by accident.** Up and down still change preset, and that can be undone. Left and right now move between bars.
- **Copy, paste, duplicate and clear patterns, or clear a bar:** right-click a pattern letter.
- **The window fits any screen.** It never grows taller than your display; the view scrolls instead. **Interface size** is 75–150% (UI on the tab row), remembered across versions.
- **A better built-in kit:**
  - The kick has more weight: a 52 Hz body and a band-passed click.
  - The snare has two body tones (180 and 330 Hz) and a crack and tail kept to about 2–5 kHz. It was thin, hissy noise centred around 12 kHz.
  - The clap is band-passed like a real clap, and the shaker is softer.
  - Default pad levels are balanced like a mix: kick 95%, snare 85%, hats about 40%, shaker 30%.
  - Projects that use the built-in sounds play the new ones; levels you saved are kept.
  - Pads filled from a recording with Fit to role on start at an even 80% (Fit to role has already balanced them), and switching back to the synth kit brings back its balance.
- **Easier to read:**
  - Muted text is lighter (#807F74, 5:1 contrast, up from 3.7:1).
  - The smallest labels are now 11 px.
  - Anything switched on gets a faint brass panel as well as brass text, so on and off differ by more than colour.
  - The shaker row is lavender (#C3B1E1), so it no longer looks like the clap.
- **Tooltips on every control,** including all the knobs, the macros, the Kit bars, and the Pad, Step and Mix tabs.
- Two preset descriptions no longer promise sounds the drums-only kit doesn't play.

**Release pipeline**
- **Audio Unit** for Logic and GarageBand, and a **universal macOS build** (Apple Silicon and Intel). The macOS zip is now `PullupSelecta-x.y-macOS.zip`.
- **Windows:** the C++ runtime is linked statically, so the plugin loads without the Visual C++ redistributable.
- **CI runs auval and pluginval** on every build. For now they're reported in the log rather than blocking a release.
- **CI housekeeping:**
  - The recording analyser's own tests now run.
  - Jobs time out after 90 minutes.
  - A newer push cancels older runs on other branches.
  - `wip-*` branches don't build.
- **Every zip now includes `INSTALL.txt`, `NOTICE.txt` and `EULA.txt`:**
  - `INSTALL.txt`: install steps and system requirements.
  - `NOTICE.txt`: JUCE, the VST3 SDK's MIT licence, trademarks, and a privacy note.
  - `EULA.txt`: a draft licence agreement, to be reviewed by a lawyer before sale.
- **Hardened runtime is on,** ready for signing and notarisation.
- **A bug-report template** for GitHub issues.
- **README:** a new Install section, and current status and limitations.

## 1.16 — Song mode, MIDI drag-out, 16-bar patterns, round robin and velocity layers

Plugin name `Pullup Selecta 1.16` · plugin code `Ps1g` · bundle ID `com.omnicoaudio.pullupselecta.v1-16`

- **Patterns up to 16 bars** (256 steps), up from 4. New lengths are 96, 128, 192 and 256 steps. Growing a pattern repeats the beat into the new bars, as before, and the Bar buttons go up to 16.
- **Song mode.** A new **Song** tab (next to Macros and Kit):
  - Chain up to 32 parts, each a pattern played 1–32 times. The song loops at the end.
  - **+ Add** appends the pattern you're editing (4 times). Click a part to change its pattern or repeats, move it, duplicate it or delete it. The part playing is lit.
  - In a DAW the song follows the DAW's position, so starting playback, looping or jumping anywhere plays the part that belongs there. Editing the song while it plays realigns it on the next block.
  - Saved with the project.
- **MIDI drag-out.** **Drag MIDI: pattern** and **Drag MIDI: song** (Song tab): drag either onto a MIDI track to drop one pass of the pattern or song, as it plays (groove, humanize, conditions and probability included), at the current tempo. Click either to save a .mid file instead. Notes use the MIDI map (pad 1 = C1), with gate lengths on gated pads.
- **Round robin and velocity layers.** Up to 8 sounds per pad (the pad's own plus 7 layers). Set them on the Mix tab:
  - **Layers ▾**: add files of your own, or use 1–3 more choices from the recording for a pad filled from one. Choices from the recording go through the same Fit to role chain, and they refresh when the pad is refitted.
  - **Variation**: One sound, Round robin (in turn), Velocity layers (sorted soft to hard by loudness, with velocity split evenly between them) or Random.
  - Layers are saved with the project, and they follow the pad's character mode (MPC60 and so on). Loading a new sample onto a pad clears its layers.

## 1.15 — Multi-out, automation, timing feel, club punch

Plugin name `Pullup Selecta 1.15` · plugin code `Ps1f` · bundle ID `com.omnicoaudio.pullupselecta.v1-15`

- **Multi-out.** Eight stereo outputs: Main plus outputs 2–8, which start off so nothing changes until you turn them on in your DAW. Each Kit row has an **OUT** menu, and **Outputs** routes every pad at once: all on Main, by group (kicks 2, snares and claps 3, hats 4, shaker 5, rim 6, toms and perc 7, textures 8), or pads 1–8 on outputs 1–8. Extra outputs carry the dry pad, with master level but no bus compressor or fill sweep. A pad sent to an output that's off plays on Main. Routing is saved with the project.
- **80 automatable pad controls.** Tune, decay, level, pan and mute for all 16 pads are DAW parameters ("Pad 1 Tune" and so on), so they can be automated or mapped to a controller. Changes made in the plugin, by a preset or by a kit are sent to the DAW, and DAW automation moves the plugin's own controls. Saved pad settings win when a project opens.
- **Timing feel follows the research** (Nodal Selecta, `docs/research/04-perception-rules.md`):
  - Humanize is now slow, correlated (1/f pink) drift per lane plus a small white jitter, replacing up to 12 ms of uniform random jitter. Amounts per lane at 50%: kick 0 (it's the clock), snare 2 ms drift + 1 ms jitter, hats 3 + 1.5, shaker 4 + 2, rim and perc 3 + 2. Hats and shaker share half their drift, like one hand. Every offset is capped at 15% of a 16th, and never more than 20 ms (18.75 ms at 120 BPM). Velocity drifts the same way, by about ±8 at 50%.
  - Drift restarts every 4 loops, so it never builds up, and the same seed replays the same performance (Re-roll gives a new one).
  - Humanize defaults to 50%, the research defaults; 100% doubles them, still capped.
  - Swing adapts to tempo: it's capped so the short 16th stays at least 3/4 of a straight one. That's about 66% at 100 BPM or below, 62.5% at 120 and 58% from 135, sliding smoothly in between.
- **Club punch in Fit to role.** New Kit row with Fit to role, SPAN, **PUNCH**, **SUB** and **KEY**:
  - **PUNCH** (default 50%) is transient shaping. At 100% the attack gets up to +6 dB on kicks and snares (+4 rim and toms, +3 hats, +2 shaker and tones), and the tail is tightened by up to 3 dB.
  - **SUB** (default 40%) adds a sine under recorded kicks, at the kick's own fundamental (found by autocorrelation, kept between 38 and 75 Hz), with a short pitch drop and a 220 ms decay.
  - **Levels by hit loudness.** Each sound is levelled by its loudest 30 ms, roughly K-weighted, instead of its overall RMS. At SPAN 24 the targets are kick −9 dB, snare −11, rim and toms −15, tones −17, hats −19, shaker −21, textures −27. SPAN scales the spread.
  - **KEY** (off by default) tunes recorded kicks, toms and tones to the nearest note of a chosen major or minor key, at most a semitone, when their pitch is clear. The status line lists what moved.
  - **Layering.** Shift-click a choice number to layer that sound under the pad's own: onsets lined up, 4 dB down, shown as `+n`. Shift-click it again to remove it.
  - Compression and the −1 dBFS ceiling are unchanged.
- The licence change from 1.14 (JUCE licence, no AGPL) carries on.

## 1.14 — JUCE licence instead of AGPL

Plugin name `Pullup Selecta 1.14` · plugin code `Ps1e` · bundle ID `com.omnicoaudio.pullupselecta.v1-14`

- **Licence.** The AGPL-3.0 from 1.13 is withdrawn. Pullup Selecta uses JUCE under the commercial JUCE licence (JUCE 9 EULA). `LICENSE` is removed and release zips no longer include it. Nothing else changes.

## 1.13 — Licence, Windows build, MIDI out declared

Plugin name `Pullup Selecta 1.13` · plugin code `Ps1d` · bundle ID `com.omnicoaudio.pullupselecta.v1-13`

- **Licence.** Pullup Selecta is now licensed under the AGPL-3.0-or-later, as Mobius Selecta is. The full text is in `LICENSE`, and every release zip includes a copy.
- **Windows build.** Each release now has a Windows (x64) zip with the VST3 and the standalone app, built and tested by CI alongside the macOS build. If the Windows build fails, the macOS zip is still released on its own.
- **MIDI out is declared to hosts.** Since 1.11 the plugin has sent its hits as MIDI notes, but it told hosts it produced no MIDI, so some could hide its MIDI output. It now says it does. A plugin test checks this.
- Sources compile as UTF-8 on Windows, so labels such as `·` and `‹ ›` display correctly.

No change to sound, patterns or saved projects.

## 1.12 — Nodal-style Kit, Fit to role, drop anywhere

Plugin name `Pullup Selecta 1.12` · plugin code `Ps1c` · bundle ID `com.omnicoaudio.pullupselecta.v1-12`

- **Drop a recording anywhere.** A recording longer than 30 seconds, dropped anywhere on the plugin, is analysed and fills all 16 pads straight away, as in Nodal Selecta. Shorter files still load onto the pad they're dropped on.
- **Kit tab, as in Nodal Selecta.** The header has [Synth kit] and [From recording] (where the pads' sounds come from), Load recording, Analyse again, [Bank A]/[Bank B], [Fit to role] and the SPAN, SENSITIVITY and VARIETY bars. Below are the drop zone, a status line and the map of the recording, then one row per pad of the chosen bank:
  - click its name to hear it
  - choices 1-8 from the recording (1 = best match)
  - its type: click to pick it again as another type
  - TUNE, DECAY, LEVEL and PAN bars: drag, Shift for fine, double-click to reset
- **Fit to role** (on by default) shapes each sound from a recording toward its pad's role, following the level-matching spec from Sample Chopper:
  - **Filter.** Kick: high-pass 25 Hz, low-pass 3 kHz, +3 dB at 80 Hz. Snare and clap: high-pass 90 Hz, +2 dB at 220 Hz, low-pass 11 kHz. Hats: high-pass 2.2 kHz. Rim: high-pass 250 Hz, +3 dB at 1.6 kHz, low-pass 9 kHz. Toms, block and conga: high-pass 60 Hz, low-pass 9 kHz. Shaker and ride: high-pass 1.2 kHz, low-pass 14 kHz. Cowbell: high-pass 150 Hz, low-pass 10 kHz. Crash and textures: 80 Hz to 6 kHz, 8 dB down so they sit behind the kit.
  - **Level.** Each sound goes to its spectral-slope target, with **SPAN** (0-60 dB, default 24) setting how far the brightest sounds sit under the lowest.
  - **Compression.** 3:1 from 8 dB under the sound's peak (3 ms attack, 80 ms release), so the loudest moments come down a little and the attack stays. Nothing peaks above -1 dBFS.
  - Turning it off gives the plain level match used before.
- **Less memory.** Each sound taken from a recording keeps at most 3.5 seconds, or 10 seconds for textures, ending with a short fade.
- **Kick colour** is now `#F4FF7A`.

## 1.11 — MIDI out

Plugin name `Pullup Selecta 1.11` · plugin code `Ps1b` · bundle ID `com.omnicoaudio.pullupselecta.v1-11`

- **MIDI out, so your DAW can record the pattern.** Every hit Pullup Selecta plays is also sent out as a MIDI note on channel 1, with the same note map as MIDI input: pad 1 (Kick) = C1 (36) up to pad 16 = D#2 (51). The note velocity is the hit's velocity after groove, humanize and accents. Notes end at half a step, or at the step's gate length on gated pads. Pads you play live from a MIDI keyboard are sent out too. Stopping the DAW ends every note, so nothing hangs.
- **[MIDI out]** in the top bar turns it on (the default) or off.
- **Live MIDI velocity:** pads played from a keyboard now use the velocity you play instead of a fixed 110.

## 1.10 — new logo

Plugin name `Pullup Selecta 1.10` · plugin code `Ps1a` · bundle ID `com.omnicoaudio.pullupselecta.v1-10`

- **New logo** at the top left: the labyrinth mark, coloured with a fade from Pullup's brass at the rim to white at the centre. It's stored in `assets/logo.png` and built into the plugin.

## 1.9 — Rate, Kit tab, Nodal Selecta's top bar

Plugin name `Pullup Selecta 1.9` · plugin code `Ps19` · bundle ID `com.omnicoaudio.pullupselecta.v1-9`

- **RATE (in a DAW).** Play, BPM and the host readout are gone from the plugin's top bar; your DAW starts and stops Pullup Selecta and sets its tempo. In their place, RATE plays the sequence at the DAW's tempo times 1/0.25, 1/0.5, 1/1 (normal, the default), 1/2, 1/3, 1/4, 1/5, 1/6, 1/7 or 1/8. It scales the DAW's beat position too, so it stays in time with the DAW's bars: at 1/3, one Pullup bar spans three DAW bars counted from the start of the song, wherever you start playback. Rate is automatable, and the status line shows RATE and the resulting BPM while the DAW plays.
- **The Standalone** keeps [ PLAY ], its own BPM and Space to play and stop.
- **Keys stay with your DAW.** In a DAW the plugin no longer grabs the keyboard, and Space always goes to the DAW. The arrow keys still change preset after you click in the plugin.
- **Kit tab, as in Nodal Selecta.** Below the grid, **[Macros]** and **[Kit]** tabs replace the macro row. The Kit tab holds everything for building a kit from a long recording, which used to sit on the Core tab inside the Sound drawer: Load recording, Analyse again, Sensitivity and Variety, then the dashed **[+] Drop a long recording** box (WAV, AIFF, FLAC, MP3 or OGG up to about 30 minutes) with a thin progress line, a status line, the map of every sound found, and the choice chips and Fill buttons. Dropping a recording on the box analyses it straight away; dropping a long file anywhere else still asks first.
- **Top bar, as in Nodal Selecta.** Name and version, then RATE (Play and BPM in the Standalone); the pattern letters and Bus comp sit on the right. Pattern length, bar pages and Follow (now called **Follow bar**, since it makes the grid follow the playing bar) moved to a row under the grid, below the key.

## 1.8 — same layout as Nodal Selecta

Plugin name `Pullup Selecta 1.8` · plugin code `Ps18` · bundle ID `com.omnicoaudio.pullupselecta.v1-8`

The basic controls are now where they are in Nodal Selecta, so moving between the two plugins doesn't mean relearning where things live. Each plugin keeps its own features.

- **Top row:** name and version, then `[ PLAY ]`, which turns brass while playing, then BPM. The pattern letters and the length, bar, Follow and Bus comp controls stay on this row.
- **Preset row:** `[‹]` preset `[›]`, then the preset's description, then the actions on the right: Write, Mutate, Tempo & swing, Fill, fill choice, Auto fill, groove and Re-roll.
- **Status line** under the preset row: live **BAR**, **STEP** and **HITS** readouts (plus **LOCKED** and **CORE** when they apply), then the latest message. Messages used to appear under the grid.
- **Lane buttons** in Nodal's order next to each drum's resolution: **‹ ›** step through other sounds for that pad from the core recording, **L** locks the lane so Mutate leaves it alone (new, saved with the project), then **M** and **S**. The lane label column is about 300 px wide, as in Nodal.
- **Keys:** Space plays and stops; the left/right and up/down arrow keys change preset.
- **Under the grid:** the key on the left, Bank B and Sound on the right.
- **Controls:** dim until hovered, white for the main actions, brass when switched on, matching Nodal's button colours. The macro bars have Nodal's rounded track and thin thumb.
- **Core tab:** Nodal's dashed **[+] Drop a long recording** box, which you can also click, with a thin progress line while analysing. Numbered **choice chips (1-8)** let you jump straight to any of the selected pad's choices.

## 1.7 — Matrix Pastel look

Plugin name `Pullup Selecta 1.7` · plugin code `Ps17` · bundle ID `com.omnicoaudio.pullupselecta.v1-7`

- **New, more minimal dark look (Matrix Pastel, brass accent).**
  - A warm near-black background, monospaced type throughout, and no panels or borders: controls are bracketed words such as `[Write]` and `[Fill]`.
  - Each drum row has a soft pastel colour (coral, apricot, pale brass, olive, aqua, powder blue, sage, dusty rose, with a shifted set for Bank B).
  - Brass is the one accent. It marks the current pattern letter, active toggles, the playhead, the selected step and the macro bars.
- **Hits are squares sized by velocity.** A dotted trail in the row's colour shows how long each sound rings: the sample's length after its end point, slices, tuning, decay or gate, cut short by its choke group. Empty steps are tiny squares, brighter on each beat.
- **Macros** (Groove amount, Humanize, Skip, Master) are now thin brass bars, with the label and value above each one.
- All controls from 1.6 are unchanged; only the look is new.

## 1.6 — arrow keys change presets again

Plugin name `Pullup Selecta 1.6` · plugin code `Ps16` · bundle ID `com.omnicoaudio.pullupselecta.v1-6`

- **Up and down arrow keys step through the presets** from anywhere in the plugin window: up goes to the previous preset, down to the next. Since presets moved into submenus in 1.4, the keys only did anything while the preset menu itself had focus, and then they stepped through its menu items instead. The plugin now handles them itself and takes keyboard focus when it opens or when you click in it.

## 1.5 — new look, and build a kit from a long recording

Plugin name `Pullup Selecta 1.5` · plugin code `Ps15` · bundle ID `com.omnicoaudio.pullupselecta.v1-5`

- **New look.** A dark, neon interface:
  - Each drum row is a line in its own colour.
  - Every step is a small hexagon node, and hits are larger glowing hexagons that grow with velocity.
  - A honeycomb tail after each hit shows how long the sound actually rings: sample length after the end point, slices, tuning, decay or gate, cut short by a choke group.
  - The pattern buttons are hexagons and the step numbers sit above the grid.
  - Groove amount, Humanize, Skip and Master are now four dials in cards along the bottom.
  - The pad, step, mix and Core controls live in a **Sound** drawer under the grid. Open it from the Sound button; it also opens when you right-click a step or start a core recording. The window grows when the drawer opens.
  - Row colours are now fixed per pad, so the Mix tab's colour menu is gone.
- **Core recording (new Core tab).** Load or drop a long recording (a walk in the woods, washing up, a bath; 30 minutes or more is fine). Pullup Selecta finds every sound in it and sorts each one by length, loudness and frequency into Kick, Snare, Hat, Rim, Tom/Bell, Shaker, Tone or Texture. The analysis engine comes from Sample Chopper and runs at roughly 275× real time, reading the file in chunks.
- **Fill the pads from it.** **Fill all 16**, **Fill Bank A** or **Fill Bank B** puts the best match for each pad's role on it: Kick and Kick 2 get low hits; Snare, Clap and Snare 2 get mid hits; Rim gets a click; the hats get high hits (the shorter one on the closed hat); Block, the toms and Conga get pitched hits (the higher tom on Tom Hi); Cowbell gets a tone; Shaker and Ride get shakers; Crash gets a texture. A variety setting keeps pads from sounding alike. Each sound is levelled by where its energy sits in the spectrum, so low sounds sit louder than bright ones.
- **Alternatives and Retake.** Each pad keeps up to 8 ranked choices from the recording: step through them with ◀ ▶. **Retake as…** picks the pad again as a different type, for example a texture instead of a shaker.
- **Event map.** The whole recording is drawn with every sound marked in its type's colour, and numbered tags show which pad uses which sound. Click a sound to hear it, drag it onto any pad row, or double-click it to put it on the selected pad. The mouse wheel zooms, dragging empty space scrolls, and the type chips (with counts) show one type at a time. Hover a sound to see why it got its type.
- **Long files dropped on the plugin** now ask whether to build a kit from the recording or load its first 30 seconds onto one pad.
- **Saved with your project.** The analysis is stored, so reopening a project doesn't rescan the recording. The recording itself has to stay where it was to load new sounds from it; the sounds already on pads are saved in the project either way.
- **Tooltips now show.** Hovering over a control shows its explanation, as intended since 1.0.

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
