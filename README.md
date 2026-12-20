# Sine Qua Non (SQN), formula synthesizer

SQN is a synthesizer whose sound is described by formulas. Each voice is built from a small chain of formula slots
(oscillator, pitch, amplitude, filter, shaper, gate, note index), compiled to bytecode and played in real time.
You type `sin1(ph) * exp(-t * 5.0)` and hear it. The UI is German or English, the formula language has a
[built-in reference](docs/help/en/reference/index.md) (also in German: [Referenz](docs/help/de/reference/index.md)),
which is also the tooltip text under the mouse in the formula field.

**Status: pre-alpha, Phase 1 (the first playable instrument). There is no release and no download yet.**
Sounds and file formats can still change.

## System requirements

- **macOS 11 (Big Sur) or newer on Apple Silicon (M1 and later) only.** No Intel Macs, no Rosetta, no Universal Binary.
- Formats: VST3, AU (Audio Unit) and a standalone app.
- Tested hosts: **Ableton Live** and **Logic Pro** (Logic: AU). Other hosts may work but are not tested.
- Windows (VST3) is planned but **not supported yet**. Linux is only built in CI, not tested and not supported.

## Installing a build (unsigned)

Builds are not notarized by Apple (ad-hoc signed only) and, on Windows later, unsigned. macOS therefore blocks the first start:

1. Copy `Sine Qua Non.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `Sine Qua Non.component` to `~/Library/Audio/Plug-Ins/Components/` (use `ditto`, not a copy that drops the signature).
2. Start the host once. If macOS says the plug-in cannot be opened: **System Settings → Privacy & Security**, scroll down to the message about "Sine Qua Non" and choose **Open Anyway**.
3. If a downloaded file is quarantined and the message does not appear, remove the flag in Terminal: `xattr -dr com.apple.quarantine "Sine Qua Non.vst3"` (same for the `.component` and the `.app`).

Host notes:

- **Ableton Live** does not scan the VST3 user folder by default: enable the VST3 user folder in Live's plug-in settings, then rescan.
- Live may not list every SQN parameter for automation by default. Press **Konfigurieren** (Configure) in the plug-in's title bar, then touch a knob in SQN to add it to Live's parameter list.
- **Logic Pro** loads the AU. If Logic does not list it, run *Reset & Rescan Selection* in the Plug-in Manager.

## Repository layout

| Path | Content |
| --- | --- |
| `docs/` | Planning documents and the formula language spec (German, authoritative), help pages (`docs/help/{de,en}`: error catalogue, function reference; generated) |
| `core/` | JUCE-free language core: formula compiler, interpreter, own math, engine, tests, benchmark ([README](core/README.md)) |
| `src/plugin/`, `cmake/` | Product plugin and standalone (Phase 1 scaffold), shared CMake helpers, frozen IDs in `cmake/SqnIds.cmake` |
| `tools/live-test/` | Ableton Live remote test ([README](tools/live-test/README.md), derived from MidiBakery by the same author), German guide [docs/live-test.md](docs/live-test.md) |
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

Use `ditto`, not `cp`, so the signature survives (host notes: see "Installing a build"). The function reference pages are generated: edit `core/reference/functions.json`, then run `python3 core/tools/gen_reference.py` (ctest checks that they are up to date). The language core and its benchmark can also be built alone, see [core/README.md](core/README.md).

## Licence

SPDX-License-Identifier: `AGPL-3.0-only`. See [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

## Contributing

Outside contributions are not accepted yet, see [CONTRIBUTING.md](CONTRIBUTING.md). Bug reports are welcome.
To report a security problem, see [SECURITY.md](SECURITY.md).
