# SnackVerb roadmap

Ideas and to-dos for after 1.0. Add your own planning notes to this folder.

## Release and distribution

- [ ] **Sign and notarise the macOS builds.** This needs an Apple Developer
      account ($99/year), a "Developer ID Application" certificate for the
      plug-ins and a "Developer ID Installer" certificate for the `.pkg`.
      Then add `codesign` / `notarytool` steps to `.github/workflows/build.yml`,
      with the certificates stored as GitHub secrets. That removes the
      Gatekeeper warning.
- [ ] **Sign the Windows installer** (optional; stops the SmartScreen warning).
- [x] **Licence:** AGPLv3 (see `LICENSE`), which also covers using JUCE for
      free. Anyone who gets an installer must be able to get the source:
      make the repo public, or send the source along with it.
- [ ] Publish tagged releases (`v1.0.0`, ...) from CI, with the installers attached.

## Sound and features

- [ ] Longer reverse windows (now capped at 4 s): needs a bigger render
      budget and more latency. Test how hosts handle 8 s+ of reported latency.
- [ ] A "Reverse + forward" option: the reversed swell, then the normal tail
      after the hit.
- [ ] Tempo-synced modulation and ducking release.
- [ ] More flavours? (e.g. spring tank, gated/"Popped" room.)
- [ ] An "Eco" mode for older laptops: one tank, no early reflections.
- [ ] CLAP format (JUCE 8 can build it with the clap-juce-extensions).
- [ ] LV2 for Linux hosts.

## Interface

- [x] Draggable pre-delay / decay / time handles on the display (#5), and
      three tone cuts in its EQ view (#6).
- [ ] Preset tags and favourites in the browser.
- [ ] Undo/redo for parameter changes.
- [ ] Light/dark theme toggle.

## Engineering

- [ ] A sanitizer (ASan/UBSan) job in CI. The build machine doesn't have
      enough memory to run one locally.
- [ ] Measure CPU per flavour on Apple silicon and older Windows machines
      (`SnackVerbBenchmark`).
- [ ] Automated screenshots of the editor in CI, for the README.

## Reference

The previous (pre-rebuild) code is kept in git tags:

- `archive/cursor-scaffold-reverb-core`: the earlier plug-in.
- `archive/cursor-gui-mockup`: the clickable React mockup of the GUI.

Check one out with `git checkout archive/cursor-gui-mockup`.
