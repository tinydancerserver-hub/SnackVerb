# SnackVerb

A CPU-light stereo reverb plug-in (VST3) from The Snack Pack, built for Ableton Live on Windows. It's written in C++20 with JUCE 8.

**Status:** milestones 1–4 are done: the project scaffold, the reverb core, the reverse modes (Swell and True Reverse), and the rack-style editor ported from the approved mockup. Factory presets, a preset manager and a Windows installer are in place too. The reverse modes are marked **experimental**: they work, but may still be retuned.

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
| Reverse mode (experimental) | Off / Swell / True Reverse |
| Reverse window | 1/8, 1/4, 1/2, 1 bar (sync) or 50–2000 ms |
| Quality | Eco (4 lines, no modulation, 4 early taps) / High (8 lines, modulated, 8 taps) |

### Reverse modes (experimental)

Both reverse modes carry an EXPERIMENTAL badge in the editor, and the host sees the parameter as "Reverse Mode (Experimental)" with choices "Swell (Experimental)" and "True Reverse (Experimental)". The parameter ID and values are unchanged, so existing sessions and presets still load.

- **Swell** adds no latency. When the dry input has a hit, the reverb tail is ducked over 10 ms and then swells back up along a reversed-decay curve. The Reverse window sets the rise time.
- **True Reverse** records the reverb tail in windows that overlap by 50 %, and plays each window backwards with a Hann crossfade. The windows' gains always sum to 1, and every window starts and ends at zero gain, so there are no clicks at the boundaries. The plug-in reports a latency of one window and delays the dry signal by the same amount, so Ableton's delay compensation keeps the dry hit on the grid. A reversed swell then lands within one window either side of the hit.
- **Latency stays fixed during playback.** In sync mode, a tempo change while the transport is running doesn't change the window or the latency. The new tempo is picked up when the transport stops, or right away if you change a reverse control. Changing the mode or window gives a short 5 ms fade out and back in instead of a click. The longest window is 4 s (1 bar at 60 BPM).

### Editor

The editor is a port of the browser mockup: a 960 × 600 rack unit with silver ears, a live display, and Main, Tone and Reverse panels.

- **Knobs:** drag up or right to increase (220 px covers the full range). Hold Shift for fine control (2000 px), double-click to reset to the default, or use the scroll wheel. A value bubble shows while dragging, and every control has a tooltip.
- **Preset bar:** ◀ and ▶ step through factory and then user presets. Click the name for a menu of all presets. A red `*` means the settings have changed since the preset was loaded or saved. **Save** writes a user preset to `Documents\SnackVerb\Presets`. **Load** opens a browser with factory and user columns, a ✕ to delete user presets, and **Import .xml…** to copy a preset file in.
- **Display:** the tail envelope on a 60 dB scale, so the slope reads as RT60. It shows the pre-delay gap, early reflections, damping (dashed trace), width and modulation, plus a wet output meter driven by the real output level. It swells in Swell mode and flips around the dry hit in True Reverse, with the window marked.
- **Reverse panel:** mode, window (1/8, 1/4, 1/2, 1 Bar or MS), the Window knob (active in MS mode), and the latency the plug-in reports to the host.
- **Size:** drag the bottom-right corner, or right-click the faceplate and pick 100, 125, 150 or 200 %. The size is saved with the session.

Editor CPU: the display repaints at 30 Hz, drops to 10 Hz once nothing has played or changed for 2 s, and stops completely while the editor is hidden or minimised. The faceplate and the display's grid and glass layers are cached as images. The benchmark below prints the per-frame cost of the display.

Fonts and logo are compiled into the plug-in (`Assets/`): [Luckiest Guy](https://fonts.google.com/specimen/Luckiest+Guy) (Apache License 2.0) for titles and [Fredoka](https://fonts.google.com/specimen/Fredoka) (SIL Open Font License 1.1) for everything else. The licence texts are in `Assets/fonts/`.

### Decay accuracy

The Decay control is the RT60, the time the tail takes to fall by 60 dB. With Damping at 0, the measured RT60 (a T30 fit on the energy decay curve) is within 5 % of the setting. That holds for both quality modes, for any size and modulation amount, and for decays from 0.5 to 10 s, and a unit test enforces it. Two things make this work. At Damping 0 the loop filter is completely flat. The modulated delay lines use allpass interpolation, which, unlike linear interpolation, doesn't eat high frequencies on every pass. Raising Damping shortens only the high-frequency decay.

### Presets

There are 11 factory presets compiled into the plug-in: Hall, Room, Plate, Reverse Swell, Reverse Hit, Cathedral, Vocal Space, Drum Room, Ambient Wash, Snare Rewind and Eco Hall. Their sources are the XML files in `Presets/Factory/`.

User presets are XML files in `Documents\SnackVerb\Presets`. `snackverb::PresetManager` (`Source/presets/`), reached through `SnackVerbProcessor::getPresetManager()`, is the API the editor uses:

- list factory, user or all presets
- load by name, by file, or step to the next or previous preset
- save the current settings as a user preset (a preset with the same name is overwritten)
- delete a user preset
- tell whether the current settings differ from the loaded preset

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
  PluginEditor.*          Editor window: scaling 100–200 %, LookAndFeel
  gui/                    Faceplate layout, knobs and buttons, display, preset bar and dialogs
  Parameters.*            Parameter IDs and layout (IDs are part of the saved state)
  dsp/                    JUCE-free DSP: PreDelay, Svf, EarlyReflections, FdnReverb,
                          SwellEnvelope, ReverseEngine, ReverseStage, SnackVerbEngine (full chain)
  presets/PresetManager.* Factory/user preset list, load, save, delete
Presets/Factory/          Factory preset XML (compiled in, and installed to Documents)
Assets/                   Logo and fonts compiled into the editor (font licences in Assets/fonts)
installer/SnackVerb.iss   Inno Setup script for the Windows installer
tests/
  EngineTests.cpp         Stability, impulse response, RT60, filters, idle detection
  ProcessorTests.cpp      Parameters, state round-trip, mono/stereo/odd block sizes
  ReverseTests.cpp        Latency, reversed-tail shape, swell envelope, click checks
  AllocationTests.cpp     No heap allocations in processBlock (all modes)
  PresetTests.cpp         Factory presets, user preset save/load/delete, session restore
  EditorTests.cpp         Editor scaling, off-screen rendering, experimental names, text entry
  Benchmark.cpp           Per-instance CPU cost at 48 kHz / 128 samples, plus display render cost
.github/workflows/        CI: Windows x64 build, tests, pluginval, installer; Linux build and tests
```

`mockup/` (on its own branch) holds the browser GUI mockup the editor was ported from.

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

JUCE is used under its free personal licence for now. Revisit this before selling the plug-in. The embedded fonts are Luckiest Guy (Apache License 2.0) and Fredoka (SIL Open Font License 1.1); both allow embedding in a commercial plug-in.
