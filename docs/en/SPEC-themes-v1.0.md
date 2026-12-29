# Specification of the theme format v1.0 (Phase 2, package 3)

English translation of `docs/SPEC-themes-v1.0.md` as of commit 9a1dd54, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status:** Approved (Maxx, 20.12.2026), implemented in Phase 2, package 3 (deviations and additions: section “Implementation” at the end).
**Editorial correction (29.12.2026):** Statements brought in line with the code, no rule changed.
**Format version:** 1.
**Sources:** `PLAN.md` (section “Themes”, review “Operation and user interface”), the three mockups `look-a-neon-cyber.html`, `look-b-industrial.html`, `look-c-oszilloskop.html` and `src/plugin/Ui.h` (today's colours).

## 1. What the format is for

A theme is a JSON file with named values (**design tokens**), not code. **Why data instead of code:** This way a theme cannot execute anything (no security risk), can be changed without a build and can be placed in the user folder. **Why tokens instead of free colours per component:** A few names with a clear meaning give a coherent look; whoever changes “panel” changes all panels.

Rules for the code (package 3): Every component reads its values only from the current theme. A central theme manager announces every change, everything redraws. The colours in `src/plugin/Ui.h` (`ui::col`) are removed; after that Neon Cyber is only a built-in file.

The mockups consist of about 35 values per theme. The evaluation of the three files gives the tokens below (40, because syntax colours and grid are added). Values that are not in the mockups (syntax colours, individual colours of Industrial and Oscilloscope, grid 24, `nodeHead`, `wireEnds`) are approved by Maxx on 20.12.2026 and may be fine-tuned on screen in package 3.

## 2. File structure

```json
{
  "format": 1,
  "id": "neon-cyber",
  "name": { "de": "Neon Cyber", "en": "Neon Cyber" },
  "author": "Klirrwerk",
  "colors":   { "bg": "#0A0A14", "...": "..." },
  "syntax":   { "function": "#22E6FF", "...": "..." },
  "geometry": { "radiusControl": 5, "...": "..." },
  "fonts":    { "ui": "Space Grotesk", "mono": "JetBrains Mono", "sizeBody": 12, "sizeLabel": 10 },
  "style":    { "background": "dots", "nodeHead": "filled", "wireEnds": "round", "signalDots": true, "decoration": "none" },
  "glow":     { "strength": 1.0, "radius": 3, "halo": 0.16, "selection": 0.35 }
}
```

- `format`: format version (number). `id`: unique, only `a-z 0-9 -`. `name`: display name, German and English (if one language is missing, the other applies).
- Colours: `"#RRGGBB"` or `"#RRGGBBAA"` (alpha last). Lengths: numbers in **logical points** (they scale with HiDPI and zoom). JSON has no comments; a field `"note"` is allowed and is ignored.
- Unknown fields are ignored (message `SQN-T006`), so that later format versions do not break old files.

## 3. Tokens

### 3.1 Colours (`colors`)

| Token | Type | Meaning | Neon Cyber | Industrial | Oscilloscope |
| --- | --- | --- | --- | --- | --- |
| `bg` | colour | Window background, canvas area | `#0A0A14` | `#121212` | `#040906` |
| `panel` | colour | Header, side columns, slot blocks | `#10102A` | `#1A1A1A` | `#050C07` |
| `field` | colour | Input fields, formula field | `#0F0F28` | `#111111` | `#040906` |
| `curveBg` | colour | Background of the curve display | `#0B0B1E` | `#0E0E0E` | `#030705` |
| `raised` | colour | Buttons, knob body, node head (filled) | `#1A1A42` | `#2A2A2A` | `#0A170D` |
| `line` | colour | Dividers, frames, knob ring. **Decoration only**, never carries information on its own | `#2C2C5E` | `#3E3E3E` | `#1E5130` |
| `text` | colour | Main text | `#ECECFF` | `#F4F4F4` | `#CFFFDC` |
| `dim` | colour | Secondary text, labels, units | `#9C9CCB` | `#A8A8A8` | `#72BB88` |
| `accent` | colour | Selection, focus, knob value, chosen button | `#22E6FF` | `#FFC400` | `#4DFF88` |
| `onAccent` | colour | Text and symbols on `accent` | `#04141A` | `#111111` | `#040906` |
| `signalAudio` | colour | Cable and port for audio | `#22E6FF` | `#FFC400` | `#4DFF88` |
| `signalPitch` | colour | Cable and port for pitch | `#FF2BD6` | `#FF4A1C` | `#FFB02E` |
| `signalControl` | colour | Cable and port for control | `#B6FF3C` | `#F4F4F4` | `#5FD4FF` |
| `handle` | colour | Handles of the curve (fill is `bg`, edge is this) | `#FF2BD6` | `#FF4A1C` | `#FFB02E` |
| `good` | colour | Status “all right” | `#B6FF3C` | `#6FD36B` | `#4DFF88` |
| `warn` | colour | Status “warning” | `#FFD23F` | `#FFC400` | `#FFB02E` |
| `error` | colour | Status “error”, error underline | `#FF6B8A` | `#FF4A1C` | `#FF6B5F` |

Origin: The values come from the mockups; where a value is missing there (section 1), it was added. `warn` and `error` of Neon Cyber come from `Ui.h`. The assignment of the signal colours to audio, pitch, control is derived from their use in the mockups. Industrial has only two accent colours; the third signal colour is white, which is unproblematic because the signal type can be recognised by line style and port shape anyway.

**Contrast (measured against `bg`, WCAG formula):** text at least 16.9 : 1, `dim` 7.5 to 8.8 : 1, all signal colours at least 5.6 : 1, `onAccent` on `accent` at least 11.8 : 1. So all three themes meet the rule “text 4.5 : 1, displays and handles 3 : 1”. `line` has only 1.5 to 2.2 : 1 and is therefore exempt as pure decoration.

### 3.2 Syntax colours (`syntax`)

Not in the mockups. All values are chosen from the palette of the theme, each value at least 4.5 : 1 on `field`.

| Token | Meaning | Neon Cyber | Industrial | Oscilloscope |
| --- | --- | --- | --- | --- |
| `function` | Functions (`sin`, `clamp` …) | `#22E6FF` | `#FFC400` | `#4DFF88` |
| `stateful` | Stateful operators | `#FF2BD6` | `#FF4A1C` | `#FFB02E` |
| `input` | Inputs (`freq`, `s1` …, `ph`, `t`) | `#B6FF3C` | `#F4F4F4` | `#5FD4FF` |
| `knob` | Knobs and macros (`k1`, `m1`) | `#FFD23F` | `#FFC400` | `#FFB02E` |
| `constant` | Constants (`pi`, `tau`) | `#FF2BD6` | `#FF4A1C` | `#5FD4FF` |
| `number` | Numbers | `#B6FF3C` | `#F4F4F4` | `#CFFFDC` |
| `operator` | Operators and brackets | `#9C9CCB` | `#A8A8A8` | `#72BB88` |
| `comment` | Comments | `#9C9CCB` | `#A8A8A8` | `#72BB88` |

Syntax colours are never used on their own: functions stand in the same text as their brackets; errors carry an underline and a margin symbol (see `SPEC-user-interface-v1.0.md`).

### 3.3 Dimensions (`geometry`)

| Token | Type | Meaning | Neon Cyber | Industrial | Oscilloscope |
| --- | --- | --- | --- | --- | --- |
| `radiusControl` | number ≥ 0 | Corners of buttons, fields | 5 | 1 | 0 |
| `radiusNode` | number ≥ 0 | Corners of canvas nodes | 10 | 2 | 0 |
| `borderWidth` | number > 0 | Frame thickness of buttons, fields, nodes | 1 | 2 | 1 |
| `curveWidth` | number > 0 | Line thickness of the curves | 2.5 | 3 | 1.6 |
| `wireWidth` | number > 0 | Cable thickness | 2.5 | 4.5 | 2.1 |
| `gridSize` | number > 0 | Spacing of dots or lines in the background | 24 | 24 | 24 |
| `gridColor` | colour | Colour of the dots or lines | `#2C2C5E` | `#242424` | `#4DFF8814` |

Limits: radii 0–24, thicknesses 0.5–12, `gridSize` 8–96. Values outside are set to the limit (message `SQN-T004`). **Why limits:** A typo such as `wireWidth: 400` must not make the canvas unusable. The values for `curveWidth` and `wireWidth` were read off the mockups and have to be checked on screen during the build.

### 3.4 Fonts (`fonts`)

| Token | Type | Meaning | Neon Cyber | Industrial | Oscilloscope |
| --- | --- | --- | --- | --- | --- |
| `ui` | font name | Labels, buttons, headings | Space Grotesk | Barlow Condensed | Share Tech Mono |
| `mono` | font name | Formulas, numbers, units, small text | JetBrains Mono | IBM Plex Mono | Share Tech Mono |
| `sizeBody` | number 9–20 | Base size in logical points | 12 | 12 | 12 |
| `sizeLabel` | number 8–16 | Knob labels, units | 10 | 10 | 10 |

Only names from the bundled list (section 7) are allowed. **Why:** Foreign fonts could be missing on another computer, and the licence of every bundled font is checked.

### 3.5 Style switches (`style`)

Five switches cover the differences that colours do not explain.

| Switch | Values | Neon Cyber | Industrial | Oscilloscope |
| --- | --- | --- | --- | --- |
| `background` | `dots`, `grid`, `none` | `dots` | `grid` | `grid` |
| `nodeHead` | `filled`, `outline` | `filled` (`raised`) | `filled` (`accent`, text `onAccent`) | `outline` |
| `wireEnds` | `round`, `square`, `plug` | `round` | `square` | `round` |
| `signalDots` | `true`, `false` | `true` | `false` | `true` |
| `decoration` | `none`, `hazardStripes` | `none` | `hazardStripes` | `none` |

Meaning: `signalDots` are the dots that show the signal on a cable. They only move when something sounds, and only on cables with a signal flow, otherwise they stand still (Maxx, 23.12.2026; rule in `SPEC-user-interface` section 6). `hazardStripes` are the yellow and black warning stripes (in the mockup below the selected node, `accent` and `#111`). The assignment of `nodeHead` and `wireEnds` per theme is derived from the character in `PLAN.md`, the mockups show them only partly.

### 3.6 Glow (`glow`)

| Token | Type | Meaning | Neon Cyber | Industrial | Oscilloscope |
| --- | --- | --- | --- | --- | --- |
| `strength` | number 0–1 | Overall strength; 0 = off | 1.0 | 0 | 1.0 |
| `radius` | number 0–12 | Blur radius of the curves and cables in points | 3 | 0 | 3 |
| `halo` | number 0–1 | Opacity of the wide halo behind cables | 0.16 | 0 | 0.16 |
| `selection` | number 0–1 | Opacity of the glow around the selected node | 0.35 | 0 | 0.30 |

**Why caches:** Glow costs graphics performance, especially with HiDPI. Blurred areas are rendered once into an image and only regenerated when size, theme or scaling change; when switching monitors (new pixel density) they are rebuilt. **Off switch:** A user setting (global, not in the theme) “Glow: Off / Weak / Full” multiplies `strength` by 0, 0.5 or 1. If the user switches it off, nothing is drawn any more and nothing is cached. The user's choice always wins over the theme.

## 4. Themes that ship with SQN

| Theme | File | Character |
| --- | --- | --- |
| Neon Cyber (default) | `neon-cyber.json` | Dark blue violet with cyan, magenta, lime, glowing cables, rounded nodes |
| Industrial | `industrial.json` | Black, warning yellow, red, hazard stripes, yellow node heads, thick cables |
| Oscilloscope | `oszilloskop.json` | Phosphor green with amber, grid, thin lines, glowing curves |

The three are built into the plugin (not needed on disk) and cannot be overwritten. A user file with the same `id` appears with the addition “(custom)” and never replaces the built-in theme. **Why:** Neon Cyber must always exist, because it is the fallback.

The choice: dropdown in the header (live preview on hover is optional, not in Phase 2). It applies **globally** to plugin and standalone app and not per preset, stored in the user setting (like the language). A preset carries no look.

## 5. User folder and your own themes

- **macOS:** `~/Library/Klirrwerk/SQN/Themes/`. The folder is created at the first start and holds a file `README.txt` and `_vorlage.json` (copy of Neon Cyber to change).
- **Windows** (deferred): `%APPDATA%\Klirrwerk\SQN\Themes\`.
- Files `*.json` directly in this folder, not in subfolders. At most 64 files and 256 KB per file are read (everything above is skipped). **Why:** A huge file placed there by chance must not delay the opening of the plugin window.
- **Take over changes at once** (decision `PLAN.md`): The theme manager checks the folder about once a second while the window is visible (timestamp and size), and reloads changed files. While you save a file it is sometimes half written; an invalid file on a reload therefore keeps the theme that was valid so far (section 6), instead of jumping to the fallback.
- The folder is only read, never written (except for the one-time creation). No theme can read files outside the folder; there are no references to images or font files.

## 6. Validation and fallback rules

Principle: **A broken theme must never crash the plugin and never make it unusable.** Validation runs in the parser, not while drawing; drawing only sees validated values. Every message is in the error catalog with an ID and a help page (bilingual, everyday language, order what, where, what to do). IDs `SQN-T001` ff.: the range must be free in the catalog (check when implementing).

| ID | Case | Consequence |
| --- | --- | --- |
| `SQN-T001` | File not readable, no valid JSON, larger than 256 KB, not an object | The theme is **not offered**. If it is the active one, the theme valid so far stays, but at start-up Neon Cyber is used. Message with file name and line. |
| `SQN-T002` | `format` is missing or higher than known | The theme is not offered. Message: “This theme is for a newer version of SQN.” |
| `SQN-T003` | Required fields `id` or `name` missing or invalid, duplicate `id` | Not offered; with a duplicate `id` the first file by file name wins, the second gets the message. |
| `SQN-T004` | A single token is missing, has the wrong type, is not a valid colour or lies outside the limits | **Only this token** takes the value of Neon Cyber (numbers outside the limits are set to the limit). The theme is offered and carries a warning sign. The message names the token. |
| `SQN-T005` | `fonts` names a font that is not bundled | This token takes the font of Neon Cyber. The message names the allowed names. |
| `SQN-T006` | Unknown field, unknown value of a style switch | An unknown field is ignored (note). An unknown switch value takes the value of Neon Cyber. |
| `SQN-T007` | Contrast too low (text or syntax colour below 4.5 : 1 on `field`/`bg`/`panel`, `signal*`, `handle`, `accent` below 3 : 1 on `bg`) | The theme is **applied anyway** and carries a warning sign with a list of the pairs. `line` is exempt. **Why not reject:** The validator reports, but does not decide on taste. |
| `SQN-T008` | A shipped theme itself is invalid at start-up (programming error) | Hard-coded emergency values for Neon Cyber in the code, so that even then a readable window appears; a test in CI prevents it from coming to that. |

- **Where the message is:** In the theme selection next to the affected theme (warning sign, a click shows the text with “Help”) and in the status line when switching. Never as a modal dialog that blocks the host.
- **Fallback:** Always Neon Cyber. If the active theme fails at start-up (file deleted, invalid), the plugin starts with Neon Cyber, shows the message once and **does not change the remembered choice**: If the file comes back, it becomes active again.
- **Tests (package 3):** Fuzz and table tests with empty, truncated, nested, too large and wrongly typed files, never a crash, never an unvalidated value in the drawing code. A test checks that every shipped theme has all tokens and meets the contrast rule.

## 7. Fonts and licences

All five fonts from the mockups are bundled in the plugin (binary data in the program, no installation on the computer). **All five were checked at the source on 20.12.2026 and are under the SIL Open Font License 1.1 (OFL).** Checked were: the licence file in the repository of the font, the licence detection of GitHub (SPDX `OFL-1.1`), for the Google Fonts fonts the entry `license: "OFL"` in `google/fonts`, and the licence statement in the font files themselves. The licence text including the copyright notice is in the source code next to the fonts (`src/plugin/fonts/licenses/`) and is listed in `THIRD_PARTY_LICENSES.md` with source and version; it must be enclosed with the installer and the About dialog before the first release (`PLAN.md`, review “Law and licences”).

| Font | Used by | Weights (from the mockups) | Licence | Check status (20.12.2026) |
| --- | --- | --- | --- | --- |
| Space Grotesk 2.000 | Neon Cyber, `ui` | 400, 500, 700 | OFL 1.1 | checked, bundled (source: `floriankarsten/space-grotesk`) |
| JetBrains Mono 2.305 | Neon Cyber, `mono` | 400, 500, 600 | OFL 1.1 | checked, bundled (source: `JetBrains/JetBrainsMono`) |
| Barlow Condensed 1.422 | Industrial, `ui` | 500, 600, 700 | OFL 1.1 | checked, bundled (source: `jpt/barlow`) |
| IBM Plex Mono 2.005 | Industrial, `mono` | 400, 500, 600 | OFL 1.1 (Reserved Font Name “Plex”) | checked, bundled (source: `IBM/plex`) |
| Share Tech Mono 1.003 | Oscilloscope, `ui` and `mono` | Regular only (the mockups show 600/700 as artificially emboldened type; the plugin leaves that out) | OFL 1.1 (Reserved Font Name “Share”) | checked, bundled (source: `google/fonts`, `ofl/sharetechmono`) |

OFL points to tick off during the check: embedding in software is allowed; deliver the licence text and copyright notice; the font must not be sold on its own; if the font file is changed, a possibly reserved name (“Reserved Font Name”) applies, therefore bundle unchanged and, if needed, only create subsets with a permitted renaming; compatibility of the OFL with the AGPL of the program (fonts are data, not parts of the program). Cost: the 13 bundled weights are about 2.1 MB together (measured). Each font gets an entry in the licence list (name, version, source, licence, check date).

Your own themes may only use these five names.

## Decisions (Maxx, 20.12.2026)

All eight recommendations from the draft are adopted. Approved on 20.12.2026; the values may be fine-tuned on screen in the implementing package.

1. **Signal colours:** assignment as in 3.1; Industrial gets white as the third signal colour.
2. **Node head and cable ends** per theme as in 3.5.
3. **Folder location:** `~/Library/Klirrwerk/SQN/Themes/`, the same parent folder also for the language setting and MIDI learn assignments of the app.
4. **Live preview** when hovering over the theme selection: not in Phase 2.
5. **Contrast check** only warns; the three shipped themes must pass it in CI.
6. **Fonts:** bundle only the weights used in the mockups (table in section 7).
7. **Syntax colours** as in 3.2; go through them with Maxx on the real editor (package 6).
8. **IDs `SQN-T001`–`T008`** are added to the error catalog, provided the range is free (check when implementing).

## Implementation (package 3, 20.12.2026)

What is different or more precise in the build than in the draft, and why:

1. **Number of tokens:** There are 45, not 40 (17 colours, 8 syntax colours, 7 dimensions, 4 font values, 5 switches, 4 glow values). The number 40 in the draft was an estimate.
2. **Files that start with `_` or `.` are not read.** Otherwise `_vorlage.json` (copy of Neon Cyber) would appear as a second “Neon Cyber (custom)”, and macOS side files (`._x.json`) would be reported as broken themes. The `README.txt` in the folder says so.
3. **Keys of the selection:** Built-in themes are named after their `id`, user themes `user:<id>`. So a user file with the `id` `neon-cyber` can never replace the built-in theme (draft, section 4). Key and file name are stored; if a file follows a changed `id`, the stored choice follows too.
4. **Contrast check:** In addition to the pairs from section 6, `SQN-T007` checks `onAccent` on `accent` (text on the accent, 4.5 : 1), because button and node texts stand on it. The measured value of `text` on `bg` for Neon Cyber is 16.89 : 1 (the draft rounds to 16.9). Ratios in the message are **rounded down** to one decimal place, so that a failed pair never appears as “4.5”.
5. **Messages of the IDs:** `SQN-T001` names the line of the JSON error (line 0 = file too large or not readable). `SQN-T003` also applies to the duplicate `id` (field “id”). If a whole section is missing, `SQN-T004` reports each of its tokens individually.
6. **File missing or broken at start-up:** Neon Cyber with the message of the file (`SQN-T001`/`T002`/`T003`); the choice stays stored. While running, the theme valid so far stays (also if the file is deleted), with a message.
7. **Messages with help:** The status line shows them for 12 seconds in the warning colour with the button “Help”; the menu of the theme selection lists all messages of all themes under “Notes on themes”, a click shows them again. Themes with messages carry a warning sign in the menu.
8. **Settings file:** `~/Library/Klirrwerk/SQN/settings.xml` (keys `theme`, `themeFile`, `glow`; package 4 adds the language). The environment variable `SQN_USER_DIR` replaces the folder `Klirrwerk/SQN` (tests, screenshots).
9. **Fonts:** The bundled fonts have no italic weights; italic text of the help pages appears upright. `sizeBody` scales all font sizes of the user interface (base size 12 = factor 1), `sizeLabel` determines the size of small labels.
10. **Glow:** The cache (`GlowCache` in `src/plugin/ThemeDraw.h`) is finished and in use on the level meter and clip lamp; the off switch (“Off / Weak / Full”) is in the theme menu. Curves and cables (packages 7 and 8) use the same class. The values `halo` and `selection` and the style switches `nodeHead`, `wireEnds`, `signalDots` as well as the dimensions `curveWidth` and `wireWidth` are loaded and validated, but are only drawn by the canvas and the curve display (nothing to draw yet). Background pattern (`background`) and warning stripes (`decoration`) are already visible. *(As of 29.12.2026: the canvas and the curve view are built and draw these values.)*
11. **Header:** The theme button shows the name only from a width of 1200 points (until 24.12.2026: 1100; there was no room left there for the master slider), below that only “Theme” (the header is full at 800 points; the compact layout comes in package 9). *(As of 29.12.2026: in the compact layout, below 960×600, the button shows only its symbol.)*
12. **Tests:** `sqn_theme_tests` (core: format, token fallback values, fuzz, catalog, contrast of the three shipped themes), `sqn_error_catalog_tests` (examples T001–T007), `sqn_ui_tests_de/en` (everything per theme, switching in the running window, user themes, fallback rules, glow, fonts), `sqn_no_hardcoded_colours` (source text check).
