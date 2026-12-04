# SnackVerb

A reverb plug-in with five flavours, a swell that blooms after every hit, and
a true reverse reverb that rises into the sound. VST3 and Standalone for
Windows (64-bit). Ableton Live is the main target, but any VST3 host works.
Windows is the only platform that's built, tested and released; the code
still builds on macOS and Linux from source, untested.

![SnackVerb](Assets/snackpack-logo.png)

**[Download SnackVerb for Windows](https://github.com/tinydancerserver-hub/SnackVerb/releases/latest/download/SnackVerb-Windows-x64-Setup.exe)**
(the latest version, 64-bit) · [all releases](../../releases)

## Flavours

| Flavour | What it is | Good for |
|---|---|---|
| **Crisp** | A bright, smooth metal plate | Vocals, snares |
| **Chewy** | A big, warm concert hall with a gentle chorus | Pads, keys, strings |
| **Crumbly** | A tight room full of early reflections | Drums, guitars, anything that needs a space |
| **Fizzy** | A hall that keeps rising an octave as it fades (shimmer) | Ambient, dreamy textures |
| **Stale** | A dark, crunchy, wobbly tape-and-sampler reverb | Beats, lo-fi |

All five are level-matched, so switching flavour changes the character, not
the volume. Switching while audio plays is smooth: the old flavour's tail
rings out under the new one.

## Controls

| Control | What it does |
|---|---|
| Mix | Dry/wet balance. **Mix Lock** keeps it when you change presets. |
| Size | How big the space is. |
| Decay | How long the tail lasts (0.2–30 s). |
| Pre-delay | A gap before the reverb starts, in ms or synced to tempo. |
| Bass / Treble | How fast the lows and highs die away compared with the mids. |
| Low Cut / High Cut | Filters on the reverb only, never on the dry signal. |
| Cuts 1–3 | Up to three narrow cuts on the reverb, set in the display's EQ view: e.g. take out 220 Hz mud without thinning the rest. |
| Pulse | Dips the reverb in time with the song, for tension and release. Set in the display's PULSE view (see below). |
| Modulation | Gentle movement in the tail. It stops long tails sounding metallic. |
| Diffusion | Smooth wash (high) or audible separate echoes (low). |
| Width | 0 % is mono, 100 % normal and 200 % extra wide. |
| Duck | Turns the reverb down while you're playing and lets it bloom in the gaps. |
| Freeze | Holds the current tail forever and ignores new input. |
| Shape | **Off**, **Swell** or **Reverse** (see below). Its time can be synced to tempo. |
| Output | Output level. |

Drag a knob up or down to change it, and hold Shift for fine control.
Double-click resets it. Right-click the window to zoom it (75–200 %), or drag
the corner.

### The display

Switch it between three views with **DECAY**, **EQ** and **PULSE** (top
right). Hold Shift while dragging for fine control in any of them.

- **DECAY** shows how the reverb fades in each band. Drag the lines to set
  the pre-delay (blue), the decay (the white dot) and, with Swell or Reverse
  on, the time (red). With Sync on, pre-delay and time snap to note lengths.
  Double-click a handle to reset it.
- **EQ** shows the reverb's spectrum, the Low Cut and High Cut (drag their
  grips) and three numbered cut points. Drag a point down to cut and sideways
  to pick the frequency; dragging a point that's off switches it on. Scroll on
  it to make the cut narrower or wider, and double-click to switch it on or
  off. The faint dotted line is roughly how Bass and Treble tilt the tail's
  tone; it moves with those knobs.
- **PULSE** dips the reverb (never the dry signal) in time with the song.
  The line is one cycle over the beat grid, and the moving dot is where the
  song is now. Drag the red point up or down for how deep it dips, and
  sideways to move the dip off the beat. Under it:
  - **ON** and **SYNC**. With Sync on, the rate is a note length from 1/16
    to 4 bars, straight, dotted or triplet, and the dips land on the grid
    (they follow your DAW's song position, also in Reverse). With Sync off,
    it's a free rate in Hz.
  - **Shape**: Sine and Triangle swing smoothly, Pump dips at once and
    recovers slowly, Square gates, and Ramp sinks into the beat.
  - **Target**: Level (quieter), Tone (darker: it lowers the High Cut) or
    Both.

  Try automating the depth up through a build, then switch Pulse off on the
  drop so the whole tail blooms back.

### Swell

Every new hit pulls the reverb right down and then lets it swell back up over
the Shape time. Hits stay clean and punchy while the space fades in behind
them. Swell adds no latency.

### Reverse

A true reverse reverb: each sound gets a tail that rises *into* it and stops
the instant the sound arrives, using the current flavour and settings.

A reverb can't know a sound is coming before it arrives. So Reverse delays
the dry signal by the Shape time and tells the host about that latency. With
delay compensation (on by default in Ableton Live and most DAWs), the dry hit
stays exactly on the grid and the reversed swell plays just before it.

- The Shape time sets the length of the swell, at most **4 seconds**, and
  that's also the latency Reverse adds.
- Turning Reverse on or off, or changing its length, changes the plug-in's
  latency. SnackVerb fades out briefly, switches and fades back in. While
  the transport is playing, a tempo-synced length won't follow tempo
  changes. It updates when you stop, so the latency never jumps mid-song.
- When you change flavour, size or decay, the reversed reverb is
  re-rendered in the background and crossfades to the new sound.
- Decay sets how the swell rises. If Decay is longer than the Shape time,
  it's shortened to fit, so the swell always builds all the way up to the hit.

Because of the latency, Reverse is meant for mixing and production, not for
live monitoring.

## Presets

SnackVerb comes with 21 factory presets. Use the arrows to step through them,
or click the name to search and browse. **Save** stores your own presets in:

- Windows: `Documents\SnackVerb\Presets`
- macOS: `~/Documents/SnackVerb/Presets`
- Linux: `~/Documents/SnackVerb/Presets`

Presets are small `.snackverb` files you can share. Use **Import** in the
browser to add one.

## Installing

[Download the latest installer](https://github.com/tinydancerserver-hub/SnackVerb/releases/latest/download/SnackVerb-Windows-x64-Setup.exe)
(`SnackVerb-Windows-x64-Setup.exe`), or pick a version from the
[releases page](../../releases).

### Windows

Run `SnackVerb-Windows-x64-Setup.exe`. It installs the VST3 to
`C:\Program Files\Common Files\VST3` and, if you want it, the standalone app.

In Ableton Live: *Options → Preferences → Plug-ins*, turn on **Use VST3
Plug-in System Folders**, then **Rescan**. SnackVerb appears under
*Plug-ins → VST3 → The Snack Pack*.

There's no macOS or Linux installer. You can build those from source (below),
but they aren't tested.

## Building from source

You need CMake 3.25 or newer and a C++20 compiler. The first configure
downloads JUCE 8.0.15 and Catch2.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

- **Windows:** Visual Studio 2022. To build the installer, run
  [Inno Setup](https://jrsoftware.org/isinfo.php) on
  `installer/windows/SnackVerb.iss` with `/DBuildDir=<your build folder>`.
- **macOS** (not built in CI or tested): Xcode 15 or newer. Use `-G Xcode` if you like. A universal
  (arm64 + x86_64) binary is built by default. `installer/macos/build-pkg.sh`
  makes the `.pkg`.
- **Linux** (not built in CI or tested): install JUCE's dependencies first, for example on Debian or Ubuntu:
  `sudo apt install libasound2-dev libjack-jackd2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxinerama-dev libxrandr-dev libxrender-dev libgl1-mesa-dev`

CMake options:

| Option | Default | |
|---|---|---|
| `SNACKVERB_BUILD_TESTS` | `ON` | Unit tests and the CPU benchmark |
| `SNACKVERB_DSP_ONLY` | `OFF` | Build only the JUCE-free DSP library and its tests (quick, no JUCE download) |
| `SNACKVERB_COPY_AFTER_BUILD` | `OFF` | Copy the plug-ins into your system plug-in folders after building |

The built plug-ins are in `build/SnackVerb_artefacts/<config>/`.

## How it's built

- `Source/dsp`: the whole reverb engine apart from the reverse convolution,
  with no JUCE dependency. Crisp is a Dattorro-style plate. The other four
  flavours are a 16-line feedback delay network with a Hadamard mixing
  matrix, three-band decay control (bass/mid/treble decay set in seconds,
  not as filter settings), allpass-interpolated modulation, early
  reflections, an octave-up shimmer for Fizzy and a tape/sampler stage for
  Stale.
- `Source/plugin`: the JUCE plug-in, parameters, presets and Reverse.
  Reverse renders the current flavour's impulse response on a background
  thread, reverses it, and plays it through JUCE's partitioned convolution.
- `Source/gui`: the editor.
- `tests`: Catch2 tests and a CPU benchmark (`SnackVerbBenchmark`).
  - DSP tests: measured decay times per frequency band, stability over long
    runs and with frozen tails, level matching, block-size independence.
  - Plug-in tests: state save and restore, presets, reverse alignment and
    latency, the editor.
  - A check that the audio callback never allocates memory.

The audio thread never allocates, locks or waits.

## Licences

- SnackVerb is free software, licensed under the
  [GNU Affero General Public License v3](LICENSE) (AGPLv3). Copyright (C)
  2026 The Snack Pack. You can use, share and change it, as long as anything
  you share stays under the same licence with its source code available.
  There's no warranty.
- It's built with [JUCE](https://juce.com), used under JUCE's AGPLv3 option.
- Luckiest Guy font: Apache License 2.0 (`Assets/fonts/LuckiestGuy-LICENSE.txt`).
- Fredoka font: SIL Open Font License 1.1 (`Assets/fonts/Fredoka-OFL.txt`).
- VST is a trademark of Steinberg Media Technologies GmbH.
