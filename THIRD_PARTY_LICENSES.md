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

## Fonts (shipped inside the plug-in and the standalone app)

All five font families are licensed under the **SIL Open Font License, Version 1.1 (OFL)**. Each was verified on 2026-12-20 against the official source:
the licence file in the font's own repository (its text is in `src/plugin/fonts/licenses/OFL-<Family>.txt`), the GitHub licence detection of that
repository (SPDX `OFL-1.1`) and, for the Google Fonts families, the `license: "OFL"` entry in `google/fonts` (`ofl/<family>/METADATA.pb`). The licence
statements inside the font files (name table, ID 0, 13, 14) were read as well; the IBM Plex Mono files carry only the copyright line, and their licence
is the repository's `LICENSE.txt` (OFL 1.1).

The files are bundled **unmodified** (no subsetting, no renaming), because several fonts have a Reserved Font Name (Share, Plex). The fonts are data, not
program parts; the OFL allows embedding in software and requires that the licence text and the copyright notice travel with them (they are in the source
repository next to the font files; the installer and the about dialog of the first release must repeat them). The fonts are not sold on their own.

| Font | Styles bundled | Version | Copyright | Source |
| --- | --- | --- | --- | --- |
| Space Grotesk | Regular, Medium, Bold | 2.000 | Copyright 2020 The Space Grotesk Project Authors | <https://github.com/floriankarsten/space-grotesk> (`fonts/ttf/static`), licence <https://github.com/floriankarsten/space-grotesk/blob/master/OFL.txt> |
| JetBrains Mono | Regular, Medium, SemiBold | 2.305 | Copyright 2020 The JetBrains Mono Project Authors | <https://github.com/JetBrains/JetBrainsMono> (`fonts/ttf`), licence <https://github.com/JetBrains/JetBrainsMono/blob/master/OFL.txt> |
| Barlow Condensed | Medium, SemiBold, Bold | 1.422 | Copyright 2017 The Barlow Project Authors | <https://github.com/jpt/barlow> (`fonts/ttf`), licence <https://github.com/jpt/barlow/blob/master/OFL.txt> |
| IBM Plex Mono | Regular, Medium, SemiBold | 2.005 | Copyright 2017 IBM Corp., Reserved Font Name "Plex" | <https://github.com/IBM/plex> (`packages/plex-mono/fonts/complete/ttf`), licence <https://github.com/IBM/plex/blob/master/LICENSE.txt> |
| Share Tech Mono | Regular | 1.003 | Copyright (c) 2012 Carrois Type Design, Ralph du Carrois, Reserved Font Name "Share" | <https://github.com/google/fonts/tree/main/ofl/sharetechmono> (Google Fonts), licence <https://github.com/google/fonts/blob/main/ofl/sharetechmono/OFL.txt> |

The language core (`core/`), benchmark and tests use no third-party code. The patch file reader (`core/src/json.cpp`) is our own strict JSON parser, not a library.
