# Building Pullup Selecta on an Apple Silicon Mac

This builds the VST3 plugin and a standalone app from source. Plan on about 20 minutes the first time, most of it waiting for downloads and the first compile.

## Quick route: download a release

Each version is published on the repo's **Releases** page, named with its version number, so you always know which one you have.

1. Open the repo on GitHub → **Releases** (right-hand side of the repo's front page) → the newest release, for example **Pullup Selecta 1.1** → download `PullupSelecta-1.1-macOS-arm64.zip`.
2. Unzip it. You get a folder, `Pullup Selecta 1.1`, holding `Pullup Selecta 1.1.vst3` and the standalone app.
3. Copy `Pullup Selecta 1.1.vst3` to `~/Library/Audio/Plug-Ins/VST3/` (in Finder: Go → Go to Folder…, then paste that path).
4. These builds aren't signed, so macOS quarantines them. In Terminal, run (change `1.1` to your version):

   ```sh
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Pullup\ Selecta\ 1.1.vst3
   ```

5. Rescan plugins in your DAW (see step 6 below) and load **Pullup Selecta 1.1**. The standalone app needs the same `xattr` command before it will open.

**Versions live side by side.** Each version is a separate plugin with its own name and ID, so installing 1.2 doesn't replace 1.1. Your DAW lists both, and projects keep using the version they were made with. To remove a version, delete its `.vst3` from `~/Library/Audio/Plug-Ins/VST3/`. The very first build, 1.0, is the one simply called `Pullup Selecta.vst3`.

Every push to any branch is also built and tested on GitHub Actions. Those test builds appear under **Actions** → a run → **Artifacts**, named with their version (for example `PullupSelecta-1.1-macOS-arm64`). Releases are the ones to use day to day.

To build it yourself instead, follow the steps below.

## 1. Install the tools (one time)

1. **Xcode command line tools.** These provide the C++ compiler. Open Terminal and run:

   ```sh
   xcode-select --install
   ```

   Click Install in the window that appears. If it says they're already installed, move on.

2. **Homebrew**, a package manager for Mac. If `brew --version` already prints a version, skip this. Otherwise follow the one-line install at [brew.sh](https://brew.sh), then run the two `echo ... >> ~/.zprofile` lines it prints at the end so `brew` is on your path.

3. **CMake and Git**:

   ```sh
   brew install cmake git
   ```

   Check with `cmake --version`. Version 3.22 or newer is needed.

## 2. Get the code

```sh
cd ~/Documents
git clone https://github.com/Omnico-Audio/pullup-selecta.git
cd pullup-selecta
git checkout phase-1-core
```

## 3. Configure

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
```

The first run downloads JUCE 9.0.6, which takes a few minutes. Later runs are quick.

Optional extras:

- `-DPS_BUILD_AU=ON` also builds an Audio Unit (useful for Logic or GarageBand).
- `-DPS_JUCE_DIR=/path/to/JUCE` uses a JUCE checkout you already have instead of downloading one.

## 4. Build

```sh
cmake --build build --config Release -j 8
```

The first build takes a few minutes. When it finishes:

- The **VST3** is copied automatically to `~/Library/Audio/Plug-Ins/VST3/Pullup Selecta 1.1.vst3` (the number follows the version you built).
- The **standalone app** is at `build/PullupSelecta_artefacts/Release/Standalone/Pullup Selecta 1.1.app`. Open it with `open "build/PullupSelecta_artefacts/Release/Standalone/Pullup Selecta 1.1.app"`. In the standalone app, press Play in the plugin to run its own clock.

## 5. Run the tests (optional)

```sh
ctest --test-dir build -C Release --output-on-failure
```

You should see the tests pass: `engine` (about 52,000 checks), `chopper` (the recording analyser) and `plugin` (about 600 checks).

## 6. Open it in your DAW

**Ableton Live**
1. Settings → Plug-ins → turn on **Use VST3 Plug-in System Folders**, then click **Rescan**.
2. In the browser, open Plug-ins → Omnico Audio → **Pullup Selecta**, and drag it onto a MIDI track.
3. Press play in Live. The plugin follows Live's tempo and position.

**FL Studio**
1. Options → Manage plugins → make sure the VST3 folder above is listed → **Find more plugins**.
2. Add Pullup Selecta to a Channel Rack slot.

**Bitwig Studio**
1. Settings → Locations → Plug-ins: the system VST3 folder is scanned by default. Rescan if needed.
2. Search for Pullup Selecta in the device browser.

## Updating after new commits

```sh
git pull
cmake --build build --config Release -j 8
```

Then rescan plugins in your DAW if it doesn't pick up the new build.

## Troubleshooting

- **`No CMAKE_CXX_COMPILER could be found`**: the command line tools aren't installed. Run `xcode-select --install` again.
- **The DAW doesn't list the plugin**: check that `~/Library/Audio/Plug-Ins/VST3/Pullup Selecta 1.1.vst3` (or your version) exists, then rescan. In Ableton, the VST3 system folder setting must be on.
- **"Pullup Selecta can't be opened" after copying the plugin from another Mac**: builds you make yourself aren't quarantined, but copied ones can be. Run `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Pullup\ Selecta\ 1.1.vst3`, using your version number.
- **The DAW still shows the old version**: each version has its own name, so look for the number in the plugin list (the window title shows it too). If you only see plain "Pullup Selecta", that's 1.0.
- **Start over**: delete the `build` folder and repeat steps 3 and 4.
