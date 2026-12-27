# Third-party licenses

SQN itself is licensed under AGPL-3.0-only ([LICENSE](LICENSE)). This file lists what the shipped product (VST3, AU, standalone app) contains from
others, and the test tools that are not shipped. The Mac package (`tools/package-mac.sh`) and the Windows package (`tools/package_files.py`) carry the
full licence text of every shipped part in their `licenses/` folder, copied from the sources they were built from; packaging fails if one is missing.
The AudioUnitSDK is only in the Mac programs (there is no AU on Windows), so the Windows package leaves it out.

## Shipped: JUCE 9.0.7

- Fetched at configure time (CMake `FetchContent`, tag `9.0.7`), not copied into this repository.
- Licence: AGPLv3 or the commercial JUCE licence; SQN uses it under the **AGPLv3** (`LICENSE.md` in the JUCE sources; the AGPL text is our `LICENSE`).
- Modules in the product: `juce_core`, `juce_events`, `juce_data_structures`, `juce_graphics`, `juce_gui_basics`, `juce_gui_extra`,
  `juce_audio_basics`, `juce_audio_devices`, `juce_audio_formats`, `juce_audio_processors`, `juce_audio_processors_headless`, `juce_audio_utils`,
  `juce_audio_plugin_client`.

### Third-party code inside those modules (shipped)

Checked on 2026-12-24 against JUCE's own inventory (`JUCE.spdx.json`), the licence files in the JUCE 9.0.7 sources and the symbols of the built
macOS binaries. Paths are below `modules/`.

| Component | Version | Licence | Licence file in the JUCE sources |
| --- | --- | --- | --- |
| VST3 SDK (Steinberg) | 3.8.0 | MIT | `juce_audio_processors_headless/format_types/VST3_SDK/LICENSE.txt` |
| AudioUnitSDK (Apple; AU) | 1.1.0 | Apache-2.0 | `juce_audio_plugin_client/AU/AudioUnitSDK/LICENSE.txt` |
| PreSonus plug-in extensions (headers) | no version | public domain (statement in each header) | `juce_audio_processors_headless/format_types/pslextensions/` |
| zlib | 1.3.2 | Zlib | `juce_core/zip/zlib/LICENSE` |
| HarfBuzz | 15.0.0 | "Old MIT" (SPDX `MIT-Modern-Variant`) | `juce_graphics/fonts/harfbuzz/COPYING` |
| SheenBidi | 2.9.0 | Apache-2.0 | `juce_graphics/unicode/sheenbidi/LICENSE` |
| LunaSVG | 3.5.0 | MIT | `juce_graphics/drawables/lunasvg/LICENSE` |
| PlutoVG | 1.3.2 | MIT | `juce_graphics/drawables/lunasvg/plutovg/LICENSE` |
| FreeType rasterizer and math files inside PlutoVG | from FreeType 2 | FreeType License (FTL) | `juce_graphics/drawables/lunasvg/plutovg/source/FTL.TXT` |
| stb_image, stb_image_write, stb_truetype inside PlutoVG | | MIT or public domain | at the end of `.../plutovg/source/plutovg-stb-*.h` |
| libpng | 1.6.58 | PNG Reference Library License 2 | `juce_graphics/image_formats/pnglib/LICENSE` |
| libjpeg (Independent JPEG Group) | 10 | IJG | `juce_graphics/image_formats/jpglib/README`, "LEGAL ISSUES" |
| libwebp | 1.6.0 | BSD-3-Clause, patent grant | `juce_graphics/image_formats/libwebp/COPYING`, `PATENTS` |
| FLAC | 1.5.0 | BSD-3-Clause | `juce_audio_formats/codecs/flac/Flac Licence.txt` |
| libogg | 1.3.6 | BSD-3-Clause | `juce_audio_formats/codecs/ogg/COPYING` |
| libvorbis | 1.3.7 | BSD-3-Clause | `juce_audio_formats/codecs/vorbis/COPYING` |
| Opus | 1.6.1 | BSD-3-Clause | `juce_audio_formats/codecs/opus/opus/COPYING`, `LICENSE_PLEASE_READ.txt` |
| opusfile | 0.12-59-g6dfd29e | BSD-3-Clause | `juce_audio_formats/codecs/opus/opusfile/COPYING` |
| libopusenc | 0.3 | BSD-3-Clause | `juce_audio_formats/codecs/opus/libopusenc/COPYING` |

Acknowledgements these licences ask for:

- This software is based in part on the work of the Independent JPEG Group.
- Portions of this software are copyright © 2014 The FreeType Project (www.freetype.org). All rights reserved.

JUCE's source tree holds more third-party code that is **not** built into SQN (LV2 libraries, AAX SDK, ASIO SDK, Oboe, Box2D, CHOC, QuickJS,
OpenGL headers, Chromium's cubic bezier).

VST is a registered trademark of Steinberg Media Technologies GmbH. Using the name is optional under the MIT licence; if the VST3 logo is ever shown,
Steinberg's trademark rules apply.

## Test tools only (not shipped)

- **Steinberg VST3 SDK 3.8.0** (tag `v3.8.0_build_66`): the CI job "Product macOS arm64" fetches it and builds its `validator` program. MIT.
- **pluginval** (Tracktion): a separate GPLv3 program, downloaded in CI and run as a program, never linked or shipped.

## Fonts (shipped inside the plug-in and the standalone app)

All five font families are licensed under the **SIL Open Font License, Version 1.1 (OFL)**. Each was verified on 2026-12-20 against the official source:
the licence file in the font's own repository (its text is in `src/plugin/fonts/licenses/OFL-<Family>.txt`), the GitHub licence detection of that
repository (SPDX `OFL-1.1`) and, for the Google Fonts families, the `license: "OFL"` entry in `google/fonts` (`ofl/<family>/METADATA.pb`). The licence
statements inside the font files (name table, ID 0, 13, 14) were read as well; the IBM Plex Mono files carry only the copyright line, and their licence
is the repository's `LICENSE.txt` (OFL 1.1).

The files are bundled **unmodified** (no subsetting, no renaming), because several fonts have a Reserved Font Name (Share, Plex). The fonts are data, not
program parts; the OFL allows embedding in software and requires that the licence text and the copyright notice travel with them (they are in the source
repository next to the font files; the packages carry them in `licenses/`, the about dialog names the licence). The fonts are not sold on their own.

| Font | Styles bundled | Version | Copyright | Source |
| --- | --- | --- | --- | --- |
| Space Grotesk | Regular, Medium, Bold | 2.000 | Copyright 2020 The Space Grotesk Project Authors | <https://github.com/floriankarsten/space-grotesk> (`fonts/ttf/static`), licence <https://github.com/floriankarsten/space-grotesk/blob/master/OFL.txt> |
| JetBrains Mono | Regular, Medium, SemiBold | 2.305 | Copyright 2020 The JetBrains Mono Project Authors | <https://github.com/JetBrains/JetBrainsMono> (`fonts/ttf`), licence <https://github.com/JetBrains/JetBrainsMono/blob/master/OFL.txt> |
| Barlow Condensed | Medium, SemiBold, Bold | 1.422 | Copyright 2017 The Barlow Project Authors | <https://github.com/jpt/barlow> (`fonts/ttf`), licence <https://github.com/jpt/barlow/blob/master/OFL.txt> |
| IBM Plex Mono | Regular, Medium, SemiBold | 2.005 | Copyright 2017 IBM Corp., Reserved Font Name "Plex" | <https://github.com/IBM/plex> (`packages/plex-mono/fonts/complete/ttf`), licence <https://github.com/IBM/plex/blob/master/LICENSE.txt> |
| Share Tech Mono | Regular | 1.003 | Copyright (c) 2012 Carrois Type Design, Ralph du Carrois, Reserved Font Name "Share" | <https://github.com/google/fonts/tree/main/ofl/sharetechmono> (Google Fonts), licence <https://github.com/google/fonts/blob/main/ofl/sharetechmono/OFL.txt> |

The language core (`core/`), benchmark and tests use no third-party code. The patch file reader (`core/src/json.cpp`) is our own strict JSON parser, not a library.
