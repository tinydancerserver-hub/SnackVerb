# Contributing to SnackVerb

Thanks for helping! Bug reports, ideas and code are all welcome.

## Reporting bugs and asking for features

Use [Issues](https://github.com/tinydancerserver-hub/SnackVerb/issues/new/choose)
and pick **Bug report** or **Feature request**. For bugs, the DAW you use and
the SnackVerb version (right-click the SnackVerb window: it's at the bottom of the menu) matter most:
some problems only show up in one host.

Security problems go through the private form instead: see
[SECURITY.md](SECURITY.md).

## Building and testing

See [Building from source](../README.md#building-from-source) in the README.
Run the tests before sending a pull request:

```sh
ctest --test-dir build -C Release --output-on-failure
```

SnackVerb is released for **Windows only**, and CI builds, tests and runs
pluginval on Windows for every pull request. The macOS and Linux code is kept
but isn't built or tested, so please don't rely on it.

## Pull requests

- Keep each pull request to one change, and link the issue it's for.
- Add or update tests: the DSP has its own JUCE-free tests in `tests/dsp`,
  and the plug-in and editor are tested in `tests/plugin`.
- Real-time code must not allocate, lock or wait (the allocation test checks
  `processBlock`).
- **New controls start switched off**, so existing sessions and presets sound
  the same. New parameters get the next parameter version in
  `Source/plugin/Parameters.h`, and every factory preset gets the new
  parameter at its default.
- Add a line to `CHANGELOG.md` under the next version.
- If you can, try the change in a DAW and say which one in the pull request.

Pull requests are squash-merged.

## Versions and releases

SnackVerb follows semantic versioning; the rules and the release steps are at
the top of [CHANGELOG.md](../CHANGELOG.md).

## Code of conduct

Everyone taking part is expected to follow the
[code of conduct](CODE_OF_CONDUCT.md).

## Licence

SnackVerb is licensed under the AGPL-3.0. By contributing, you agree that
your contribution is licensed the same way.
