# SnackVerb

A CPU-light stereo reverb plug-in (VST3) from The Snack Pack, built for Ableton Live on Windows. It's written in C++20 with JUCE 8.

**Status:** milestones 1–3 are done: the project scaffold, the reverb core, and the reverse modes (Swell and True Reverse). Factory presets, a preset manager and a Windows installer are in place too. The rack-style GUI is still to come, so for now the plug-in uses JUCE's generic parameter editor.

## What's inside

Signal path: input → pre-delay → low/high cut → early reflections → 8-line modulated FDN late tail → reverse stage → stereo width → equal-power dry/wet mix.

| Control | Range |
| --- | --- |
| Mix | 0–100 % |
| Pre-delay | 0–250 ms |
| Size | 0–100 % |
| Decay (RT60) | 0.1–20 s |
| Damping | 0–100 % |
| Low cut | 20–1000 Hz |
| High cut | 1–20 kHz |
| Width | 0–150 % |
| Modulation | 0–100 % |
| Reverse mode | Off / Swell / True Reverse |
| Reverse window | 1/8, 1/4, 1/2, 1 bar (sync) or 50–2000 ms |
| Quality | Eco (4 lines, no modulation, 4 early taps) / High (8 lines, modulated, 8 taps) |

### Reverse modes

- **Swell** adds no latency. When the dry input has a hit, the reverb tail is ducked over 10 ms and then swells back up along a reversed-decay curve. The Reverse window sets the rise time.
- **True Reverse** records the reverb tail in windows that overlap by 50 %, and plays each window backwards with a Hann crossfade. The windows' gains always sum to 1, and every window starts and ends at zero gain, so there are no clicks at the boundaries. The plug-in reports a latency of one window and delays the dry signal by the same amount, so Ableton's delay compensation keeps the dry hit on the grid. A reversed swell then lands within one window either side of the hit.
- **Latency stays fixed during playback.** In sync mode, a tempo change while the transport is running doesn't change the window or the latency. The new tempo is picked up when the transport stops, or right away if you change a reverse control. Changing the mode or window gives a short 5 ms fade out and back in instead of a click. The longest window is 4 s (1 bar at 60 BPM).

### Decay accuracy

The Decay control is the RT60, the time the tail takes to fall by 60 dB. With Damping at 0, the measured RT60 (a T30 fit on the energy decay curve) is within 5 % of the setting. That holds for both quality modes, for any size and modulation amount, and for decays from 0.5 to 10 s, and a unit test enforces it. Two things make this work. At Damping 0 the loop filter is completely flat. The modulated delay lines use allpass interpolation, which, unlike linear interpolation, doesn't eat high frequencies on every pass. Raising Damping shortens only the high-frequency decay.

### Presets

There are 11 factory presets compiled into the plug-in: Hall, Room, Plate, Reverse Swell, Reverse Hit, Cathedral, Vocal Space, Drum Room, Ambient Wash, Snare Rewind and Eco Hall. Their sources are the XML files in `Presets/Factory/`.

User presets are XML files in `Documents\SnackVerb\Presets`. `snackverb::PresetManager` (`Source/presets/`), reached through `SnackVerbProcessor::getPresetManager()`, is the API the GUI will use:

- list factory, user or all presets
- load by name, by file, or step to the next or previous preset
- save the current settings as a user preset (a preset with the same name is overwritten)
- delete a user preset

The current preset name is saved with the DAW session. If a preset doesn't include a parameter, for example one added in a later version, that parameter loads at its default.

The installer also copies the factory XML files to `Documents\SnackVerb\Presets\Factory`, where a Load dialog can browse them. The user preset list skips that folder, because those presets are already compiled in.

How it keeps CPU low:

- All buffers are allocated in `prepareToPlay`. A unit test replaces the global allocator to prove that `processBlock` never allocates.
- Denormals are flushed with `ScopedNoDenormals`.
- Smoothing is cheap. Mix and width use per-sample linear ramps. Filter cutoffs, size, decay, damping and modulation depth are smoothed once per block, and the delay lengths are ramped linearly in 32-sample sub-blocks, so the loop never calls a transcendental function per sample.
- Idle detection: once the input has been silent long enough to flush the pre-delay and early reflections, and the tail is below −90 dBFS, the wet path is skipped. The plug-in reports its tail length to the host.

## Layout

```
CMakeLists.txt            JUCE 8 (FetchContent), VST3 + Standalone targets
Source/
  PluginProcessor.*       APVTS, processBlock, latency/tail reporting, state save/restore
  PluginEditor.*          Placeholder editor (generic parameter UI)
  Parameters.*            Parameter IDs and layout (IDs are part of the saved state)
  dsp/                    JUCE-free DSP: PreDelay, Svf, EarlyReflections, FdnReverb,
                          SwellEnvelope, ReverseEngine, ReverseStage, SnackVerbEngine (full chain)
  presets/PresetManager.* Factory/user preset list, load, save, delete
Presets/Factory/          Factory preset XML (compiled in, and installed to Documents)
installer/SnackVerb.iss   Inno Setup script for the Windows installer
tests/
  EngineTests.cpp         Stability, impulse response, RT60, filters, idle detection
  ProcessorTests.cpp      Parameters, state round-trip, mono/stereo/odd block sizes
  ReverseTests.cpp        Latency, reversed-tail shape, swell envelope, click checks
  AllocationTests.cpp     No heap allocations in processBlock (all modes)
  PresetTests.cpp         Factory presets, user preset save/load/delete, session restore
  Benchmark.cpp           Per-instance CPU cost at 48 kHz / 128 samples
.github/workflows/        CI: Windows x64 build, tests, pluginval, installer; Linux build and tests
```

`mockup/` holds the browser GUI mockup and is maintained separately.

## Building on Windows

You need:

- Visual Studio 2022 with the **Desktop development with C++** workload
- CMake 3.25 or newer (the one bundled with Visual Studio works)
- Git (CMake uses it to download JUCE and Catch2 on the first configure)

From a **Developer PowerShell for VS 2022**:

```powershell
git clone <this repo> SnackVerb
cd SnackVerb
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
```

This produces:

- `build\SnackVerb_artefacts\Release\VST3\SnackVerb.vst3`, the plug-in
- `build\SnackVerb_artefacts\Release\Standalone\SnackVerb.exe`, a standalone app for quick testing

### Building the installer

Install [Inno Setup](https://jrsoftware.org/isinfo.php) 6.3 or newer. After the Release build above, run this from the repo root:

```powershell
& "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" installer\SnackVerb.iss
```

That writes `installer\Output\SnackVerb-<version>-Windows-x64-Setup.exe`, and CI uploads the same file as the `SnackVerb-Windows-x64-Installer` artifact. The installer:

- installs `SnackVerb.vst3` into `C:\Program Files\Common Files\VST3` by default, and the folder can be changed on the folder page
- copies the factory presets to `Documents\SnackVerb\Presets\Factory`
- registers an uninstaller under Apps and Features, kept in `C:\Program Files\The Snack Pack\SnackVerb` so it isn't dropped into the shared VST3 folder

Uninstalling removes the plug-in and the installed factory presets, but leaves your own presets alone. The installer needs administrator rights, so if a different admin account approves the UAC prompt, the presets go to that account's Documents folder. Builds aren't code-signed yet, so Windows SmartScreen may show a warning.

### Installing into Ableton Live

Run the installer, or copy `SnackVerb.vst3` (the whole folder) to `C:\Program Files\Common Files\VST3\`. In Live, open **Options → Preferences → Plug-Ins**, turn on **Use VST3 Plug-In System Folders**, and click **Rescan**. SnackVerb then shows up under **Plug-Ins → The Snack Pack**.

If you'd rather have the build copy the plug-in there automatically, configure with `-DSNACKVERB_COPY_AFTER_BUILD=ON` and build from an elevated (administrator) prompt.

### Tests and benchmark

```powershell
ctest --test-dir build -C Release --output-on-failure
build\tests\Release\SnackVerbBenchmark.exe 30
```

The benchmark argument is the number of seconds of audio to render per case. The benchmark exits non-zero if any case averages 1 % or more of one core. Pass `-DSNACKVERB_BUILD_TESTS=OFF` to build only the plug-in.

### Validating with pluginval

Download [pluginval](https://github.com/Tracktion/pluginval/releases) and run:

```powershell
pluginval.exe --strictness-level 10 --validate-in-process --validate build\SnackVerb_artefacts\Release\VST3\SnackVerb.vst3
```

## Building on Linux (development and CI)

```bash
sudo apt-get install ninja-build libasound2-dev libfreetype-dev libfontconfig1-dev \
  libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libxext-dev libgl1-mesa-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++
cmake --build build
ctest --test-dir build --output-on-failure
./build/tests/SnackVerbBenchmark
```

## Licence

JUCE is used under its free personal licence for now. Revisit this before selling the plug-in.
