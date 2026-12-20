# Third-party licenses

Only what the repository actually uses is listed here.

## JUCE 9.0.7

- Used by: the optional standalone prototype app in `prototypes/interpreter/app` (build option `SQN_BUILD_APP`).
  It is downloaded at configure time with CMake `FetchContent` (tag `9.0.7`) and is **not** copied into this repository.
- Licence: JUCE modules are dual-licensed under the AGPLv3 and the commercial JUCE licence. SQN uses JUCE under the
  **AGPLv3** (see <https://github.com/juce-framework/JUCE/blob/9.0.7/LICENSE.md> and <https://juce.com>).
- JUCE bundles some third-party code in certain modules, each with its own licence. The full list will be checked
  against the modules actually linked before the first release.

The language core (`core/`), benchmark and tests use no third-party code. The patch file reader (`core/src/json.cpp`) is our own strict JSON parser, not a library.
