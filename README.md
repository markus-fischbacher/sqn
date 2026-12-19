# Sine Qua Non (SQN), formula synthesizer

SQN is a synthesizer whose sound is described by formulas. Each voice is built from a small chain of formula slots
(oscillator, pitch, amplitude, filter, shaper, gate, note index), compiled to bytecode and played in real time.

**Status: Phase 0, prototypes and measurements. Not usable yet.** There is no release and no plugin to download.

## Targets

- macOS, **Apple Silicon only** (VST3 and AU, plus a standalone app)
- Windows (VST3)
- Linux: only built in CI, not tested and not supported

First hosts: Ableton Live and Logic Pro.

## Repository layout

| Path | Content |
| --- | --- |
| `docs/` | Planning documents and the formula language spec (German, authoritative) |
| `core/` | JUCE-free language core: formula compiler, interpreter, own math, engine, tests, benchmark ([README](core/README.md)) |
| `src/plugin/`, `cmake/` | Product plugin and standalone (Phase 1 scaffold), shared CMake helpers, frozen IDs in `cmake/SqnIds.cmake` |
| `prototypes/` | Phase 0 prototypes (historical), e.g. the [interpreter prototype](prototypes/interpreter/README.md) |

## Build

Needs CMake 3.22+, Ninja (or Xcode/Make) and a C++20 compiler. JUCE 9.0.7 is fetched by CMake.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Bundles land in `build/src/plugin/sqn_plugin_artefacts/Release/{VST3,AU,Standalone}/` as
`Sine Qua Non.vst3`, `Sine Qua Non.component` and `Sine Qua Non.app`. They are ad-hoc signed as the last build step.
macOS target: Apple Silicon only, minimum macOS 11.0. Nothing is installed automatically.

Install locally (user folders, no admin rights):

```sh
art=build/src/plugin/sqn_plugin_artefacts/Release
ditto "$art/VST3/Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/VST3/"Sine Qua Non.vst3"
ditto "$art/AU/Sine Qua Non.component" ~/Library/Audio/Plug-Ins/Components/"Sine Qua Non.component"
```

Ableton Live does not scan the VST3 user folder by default: enable the VST3 user folder in Live's plug-in settings first. Use `ditto`, not `cp`, so the signature survives. The language core and its benchmark can also be built alone, see [core/README.md](core/README.md).

## Licence

SPDX-License-Identifier: `AGPL-3.0-only`. See [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

## Contributing

Outside contributions are not accepted yet, see [CONTRIBUTING.md](CONTRIBUTING.md). Bug reports are welcome.
To report a security problem, see [SECURITY.md](SECURITY.md).
