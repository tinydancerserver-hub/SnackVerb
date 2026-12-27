# Changelog

SnackVerb follows [semantic versioning](https://semver.org):

- **Patch** (1.1.1): bug fixes only. No new controls, and existing sessions
  sound the same.
- **Minor** (1.2.0): new features that don't break anything. New controls
  start switched off, so existing sessions and presets sound the same.
- **Major** (2.0.0): changes that alter or break existing sessions or presets.

The version is set in one place, `project(SnackVerb VERSION ...)` in
`CMakeLists.txt`. To release: set the date on that version's heading below,
merge, then push the tag `v<version>` from `main`. CI checks that the tag
matches `CMakeLists.txt`, builds the Windows installer and publishes a GitHub
release with that version's notes from this file.

## [1.3.0] - 2026-12-26

### Added
- Click the Snack Pack logo to open [www.snackpackdjs.com](https://www.snackpackdjs.com).
  The link is in the right-click menu too, under the version.

## [1.2.0] - 2026-12-04

The first public release. It also includes 1.1.0 and 1.0.0, which weren't
released on their own: a complete rebuild of SnackVerb (1.0.0), and a display
with drag handles and three tone cuts (1.1.0). Details are in
[CHANGELOG.md](https://github.com/tinydancerserver-hub/SnackVerb/blob/main/CHANGELOG.md).

### Added
- **Pulse**: dips the reverb in time with the song, for tension and release
  (#9). Set it in the display's new **PULSE** view: drag the dip for depth
  and offset; pick the rate (1/16 to 4 bars, straight, dotted or triplet, or
  free in Hz), the shape (Sine, Triangle, Pump, Square, Ramp) and the target
  (Level, Tone or Both). The dips follow the DAW's song position, also in
  Reverse. Off by default, so existing sessions and presets sound the same.
- Two factory presets that use it: **Pumping Pad** and **Offbeat Room**.

## [1.1.0] - not released on its own: included in 1.2.0

### Added
- The display has two views, **DECAY** and **EQ** (#5, #6).
- DECAY: drag the pre-delay, decay and swell/reverse time straight on the
  curves. With Sync on, pre-delay and time snap to note lengths. Shift for
  fine control, double-click to reset.
- EQ: three narrow **tone cuts** on the reverb, e.g. to take out 220 Hz mud.
  Drag a point to set its frequency and depth, scroll for width,
  double-click to switch it on or off. Low Cut and High Cut can be dragged
  here too, and a faint line shows how Bass and Treble tilt the tail.
- A direct download link to the latest installer in the README.

### Changed
- Builds, tests and releases are Windows only. The macOS and Linux code is
  kept but not built or tested.
- The DECAY view no longer has a small spectrum strip: the spectrum is in the
  EQ view now.

## [1.0.0] - not released on its own: included in 1.2.0

The first release: a complete rebuild of SnackVerb.

### Added
- Five flavours: Crisp (plate), Chewy (hall), Crumbly (room), Fizzy
  (shimmer) and Stale (lo-fi).
- Swell, which fades the reverb in after each hit, and true Reverse, which
  rises into each hit, both with tempo sync.
- Tone, Motion, Duck and Freeze controls; a live display of the decay and
  spectrum.
- A preset browser with factory and user presets, and Mix Lock.
- A resizable window (75–200 %).
- A Windows installer (VST3 and Standalone).

### Fixed (before release)
- Reverse with Sync on stayed silent at tempos other than 120 BPM (#3).
- The Snack Pack logo didn't show (#4).
- The Pre-delay Sync button covered the Pre-delay title (#2).
