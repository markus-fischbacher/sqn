# Sine Qua Non (SQN), formula synthesizer

SQN is a synthesizer whose sound is described by formulas. Each voice is built from a small chain of formula slots
(oscillator, pitch, amplitude, filter, shaper, gate, note index), compiled to bytecode and played in real time.
You type `sin1(ph) * exp(-t * 5.0)` and hear it. The UI is German or English, the formula language has a
[built-in reference](docs/help/en/reference/index.md) (also in German: [Referenz](docs/help/de/reference/index.md)),
which is also the tooltip text under the mouse in the formula field.

**Status: first beta, 0.3.0-beta.1** (the instrument, morphing, the simple view, the dice, the building blocks, the preset browser and the optional AI access are built).
Pre-release builds are under [Releases](https://github.com/markus-fischbacher/sqn/releases); each one says which system it is for.
Sounds and file formats can still change. Start at a low volume: a synthesizer can suddenly get very loud.

## System requirements

- **macOS 11 (Big Sur) or newer on Apple Silicon (M1 and later) only.** No Intel Macs, no Rosetta, no Universal Binary.
- Formats: VST3, AU (Audio Unit) and a standalone app.
- Tested host: **Ableton Live** (VST3, AU). **Logic Pro** (AU) was last tested by hand with an earlier build (23 December 2026), not with this version; Apple's `auval` passes. Other hosts may work but are not tested.
- Windows (VST3, app) is planned but **not supported yet**; the preview builds are unsigned and barely tested. Linux is only built in CI, not tested and not supported.

## Installing a build (unsigned)

Mac builds are not notarized by Apple (ad-hoc signed only) and the Windows preview is unsigned. macOS therefore blocks the first start.

**Installer (`.pkg`, easiest):** double-click it, close the macOS message, then **System Settings → Privacy & Security → Open Anyway**. It installs for all users; in Live switch on **Use VST3 Plug-In System Folders**.

**ZIP:**

1. Unzip the download and remove macOS' quarantine flag in Terminal: `xattr -dr com.apple.quarantine "<the unzipped folder>"`.
2. Copy `Sine Qua Non.vst3` to `~/Library/Audio/Plug-Ins/VST3/`, `Sine Qua Non.component` to `~/Library/Audio/Plug-Ins/Components/` and `Sine Qua Non.app` to `/Applications`.
3. Restart the host. If macOS still blocks the app: **System Settings → Privacy & Security**, scroll down to the message about "Sine Qua Non" and choose **Open Anyway**.

All steps, updating and uninstalling: [installation note](docs/m3/installation.en.md) ([Deutsch](docs/m3/installation.md)).

Host notes:

- **Ableton Live** does not scan your user VST3 folder by itself: in the plug-in settings switch on **Use VST3 Plug-In Custom Folder**, choose
  `~/Library/Audio/Plug-Ins/VST3` with **Browse**, then **Rescan**.
- Live may not list every SQN parameter for automation by default. Press **Konfigurieren** (Configure) in the plug-in's title bar, then touch a knob in SQN to add it to Live's parameter list.
- **Logic Pro** loads the AU. If Logic does not list it, run *Reset & Rescan Selection* in the Plug-in Manager.

## Repository layout

| Path | Content |
| --- | --- |
| `docs/` | Planning documents and the specs (German, authoritative; in English: formula language [1.0](docs/en/SPEC-formula-language-v1.0.md) and [2.0](docs/en/SPEC-formula-language-v2.0.md), [patch format](docs/en/SPEC-patch-format-v1.0.md), [themes](docs/en/SPEC-themes-v1.0.md), [effects](docs/en/SPEC-effects-v1.0.md), [user interface](docs/en/SPEC-user-interface-v1.0.md), [presets](docs/en/SPEC-preset-management-v0.1.md), [dice](docs/en/SPEC-dice-v0.1.md), [blocks](docs/en/SPEC-blocks-v0.1.md), [MCP server](docs/en/SPEC-mcp-v0.1.md)), help pages (`docs/help/{de,en}`: guides written by hand; error catalogue, function reference, blocks and whole sounds generated) |
| `core/` | JUCE-free language core: formula compiler, interpreter, own math, engine, tests, benchmark ([README](core/README.md)) |
| `src/plugin/`, `cmake/` | Product plug-in and standalone app, shared CMake helpers, frozen IDs in `cmake/SqnIds.cmake` |
| `presets/`, `packaging/` | Factory bank and templates; files that go into the Mac and Windows packages |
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

Use `ditto`, not `cp`, so the signature survives (host notes: see "Installing a build").

`tools/package-mac.sh` builds the Mac beta package (release without developer tools, ZIP with licence texts, SHA-256) into `dist/`; it installs and
uploads nothing. `tools/package-installer-mac.sh` turns that ZIP into the installer (`.pkg`). The function reference pages are generated: edit `core/reference/functions.json`, then run `python3 core/tools/gen_reference.py` (ctest checks that they are up to date). The language core and its benchmark can also be built alone, see [core/README.md](core/README.md).

## Licence

Copyright © 2026 Klirrwerk.

SPDX-License-Identifier: `AGPL-3.0-only`. See [LICENSE](LICENSE) and [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
The factory preset bank (`presets/factory`) is under the same licence.

## Built with AI

AI helps build this project: code, tests and documentation are written with the help of Claude (Anthropic). Decisions, listening tests and
approvals are made by a human. The synthesizer itself contains no AI and sends nothing by itself. AI access (MCP) is off by default; when you switch
it on, SQN listens only on this computer (`127.0.0.1`), and what your AI program reads goes to that program's provider.

## Contributing

Outside contributions are not accepted yet, see [CONTRIBUTING.md](CONTRIBUTING.md). Bug reports are welcome.
To report a security problem, see [SECURITY.md](SECURITY.md).
