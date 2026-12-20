# Third-party licenses

Only what the repository actually uses is listed here.

## JUCE 9.0.7

- Used by: the optional standalone prototype app in `prototypes/interpreter/app` (build option `SQN_BUILD_APP`).
  It is downloaded at configure time with CMake `FetchContent` (tag `9.0.7`) and is **not** copied into this repository.
- Licence: JUCE modules are dual-licensed under the AGPLv3 and the commercial JUCE licence. SQN uses JUCE under the
  **AGPLv3** (see <https://github.com/juce-framework/JUCE/blob/9.0.7/LICENSE.md> and <https://juce.com>).
- JUCE bundles some third-party code in certain modules, each with its own licence. The full list will be checked
  against the modules actually linked before the first release.

## Steinberg VST3 SDK 3.8.0 (test tool only)

- Used by: CI job "Product macOS arm64" builds the SDK's `validator` program from the tag `v3.8.0_build_66`
  (<https://github.com/steinbergmedia/vst3sdk>) and runs it on our VST3. The SDK is fetched at CI time, **not** copied into the repository.
- Licence: MIT since version 3.8 (see `LICENSE.txt` in the SDK; GPLv3 and the proprietary Steinberg licence are no longer offered).
- It is a build/test tool and is **not shipped**. (JUCE itself bundles a trimmed copy of SDK 3.8.0 inside its VST3 wrapper, covered by the JUCE entry above.)
  Using the name "VST" is optional under the MIT licence; if the VST3 logo is ever shown, Steinberg's trademark rules apply.

## pluginval (test tool only)

- A separate GPLv3 program (Tracktion), downloaded in CI and run as a program, never linked or shipped.

The language core (`core/`), benchmark and tests use no third-party code. The patch file reader (`core/src/json.cpp`) is our own strict JSON parser, not a library.
