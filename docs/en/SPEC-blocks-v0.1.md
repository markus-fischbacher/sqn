# Specification of the block format v0.1 (`.sqnblock`)

English translation of `docs/SPEC-bausteine-v0.1.md` as of commit 3298a77, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status: approved by Maxx on 23.12.2026.** Maxx decided questions F1 to F10 on 23.12.2026. Document version 0.1, 23.12.2026. Built; Phase 3 has been closed since 25.12.2026 (`PLAN-phase3.md`; at closing, the hand tests for it in Live and Logic had not been done).

What is marked **(decided F_n_)** was decided by Maxx on 23.12.2026. Question and reason are in section 13. Everything else follows from `PLAN.md` or the approved specs.

## 1. What the format is for

A **block** is a finished, named formula with a description. You call it in a formula like a function: `heartbeat(k1, k2)`. That is already how it is written in `PLAN.md` and in the formula language.

Blocks are files and are not in the code. **Why:** The science pack grows without a new plug-in version, and you can put your own blocks into a folder.

The same files are used by the interface, dice, presets, help and the MCP server. *(As of 29.12.2026: the dice do not use blocks yet, `SPEC-dice-v0.1.md`, decision W7.)*

**Boundaries:**

- A block is **one expression**. It delivers one number per moment and fills at most one formula.
- A sound made of several slots (for example a water drop with pitch, volume and oscillator) is a **patch** (`.sqnpatch`). The files in `presets/templates/` (the eleven start templates and the whole sounds) are such patches.
- **One library for both (decided F2):** What needs several slots (for example a Shepard riser or Doppler) is listed as a “whole sound” in the same list, with tooltip and listen button. Loading it replaces the patch like a template, and undo brings back the old one. **Why:** You find everything in one place, and inserting a block never rebuilds slots unasked. Where the tooltip and category of a whole sound come from is set by the preset management spec.
- A **preset** is also a `.sqnpatch`. There is no second format for it (`SPEC-patch-format-v1.0.md`, section 1).

## 2. Rules for the file

| Rule | Why |
| --- | --- |
| UTF-8 JSON, extension `.sqnblock`, one block per file | Readable, comparable in git, like patches and themes |
| Read with the same strict JSON reader as patches (`json.h`) | One reader, checked and fuzzed once |
| Data only: no program code, no paths, no references to other files | A foreign file can thus execute nothing and read nothing |
| Texts always in German and English (`{"de": …, "en": …}`) | The interface has both languages |
| Numbers with a point | Rule of the formula language |

## 3. Structure

| Field | Required | Meaning and limits |
| --- | --- | --- |
| `format` | yes | `"sqn-block"` |
| `formatVersion` | yes | Version of this file format, now 1 |
| `languageVersion` | yes | Version of the formula language |
| `id` | yes | The function name in the formula. Lower-case letters, digits, `_`, starts with a letter, 2 to 24 characters. No name the language already uses (functions, inputs, constants, `k1`…, `m1`…, `s1`…, `morph1`…) |
| `version` | yes | Integer from 1. Goes up with **every** change to formula, knobs or roles |
| `name` | yes | Display name de/en, up to 32 characters each |
| `tooltip` | yes | **One sentence** de/en, up to 120 characters each, understandable without math |
| `category` | yes | One value from the fixed list: `template`, `chaos`, `physics`, `sequence`, `rhythm`, `fractal` (the rows of the science pack table) **(decided F3)** |
| `roles` | yes | Roles in which the block is offered and valid: `osc`, `pitch`, `amp`, `filter`, `shaper`, `gate`, `note_index` |
| `params` | yes | 0 to 8 arguments in the order of the call, see below |
| `formula` | yes | The expression. Limits as for a slot |
| `maxFrequencyHz` | yes | The highest frequency the result contains in the worst case of the knobs |
| `nonlinearity` | no | `none` (default) or `strong` (distorts, like `tanh`) **(decided F4)** |
| `insert` | no | Per role the finished formula text created on insertion, with `{id}` as placeholder for knobs. If missing, only the call is inserted |
| `preview` | yes | A small patch for listening and for the reference render: slots (`role`, `formula`, optionally `pitchSource`) and a note. `{call}` stands for the inserted formula |
| `author`, `licence` | no | Free text, up to 64 characters each |

**Argument (`params`):**

| Field | Meaning |
| --- | --- |
| `id` | Name in the expression, rules as for `id` above |
| `type` | `knob` (gets a knob on insertion) or `signal` (an input signal like `x`, without a knob) |
| `name` | `knob` only: musical name de/en, up to **14 characters** each (as short as knob names, because DAWs cut them off) |
| `tooltip` | `knob` only: one sentence de/en |
| `min`, `max`, `default` | `knob` only: `min` < `max`, `default` in between, magnitude at most 1,000,000 (rules of the knobs) |
| `signal` | `signal` only: what is inserted without an input of your own, for example `"x"` |

**Why `insert`:** An Amp formula also has to contain the fade after letting go. The block `heartbeat` only delivers the pulses. Without the addition the note would sound on forever.

## 4. The formula in a block

- Allowed are the functions and operators of the language, the names from `params`, constants and the inputs `t`, `t_off`, `gate`, `beat`, `beat_frac`, `bar`, `note`, `freq`, `vel`, `sr`, `modwheel`, `ph`.
- **Forbidden** are `k…`, `m…`, `s…`, `morph…`, `xy…` and `x`. **Why:** A block must not depend on what happens to be in the patch. Everything external comes in as an argument.
- `ph`, `freq` and `x` (as an argument) limit the roles as in the language. If `roles` does not fit, the file is invalid.
- **No block calls a block** (in version 1). **Why:** No loops between files, and the size stays easy to check. **(decided F5)**
- When translating, the compiler puts the formula in place of the call. Every argument is computed only once. After that the normal limits apply to the **whole** slot: 256 parts, depth 32, 16 operators with memory, cost rule.
- Whether a block has memory (`integ`, `delay`, `smooth`, `hold`) is read by the checker from the formula. `PLAN.md` wants this stated in the metadata: the display field is calculated instead of typed, so that it is never wrong. **(decided F6)**

**Highest frequency, in simple words:** Slow roles compute only about 1500 times per second. A curve that wiggles faster than about half as often is sampled wrongly. If the block reports more, the slot computes at the compute rate “fast” and shows a yellow warning (rule of the formula language).

## 5. Where the files are

| Place | Content |
| --- | --- |
| Built into the plug-in (source in the repository: `blocks/`) | Shipped blocks. Like the themes: not needed on disk, not overwritable |
| macOS: `~/Library/Klirrwerk/SQN/Blocks/` | Your own blocks (the same parent folder as `Themes/`; `SQN_USER_DIR` replaces it in tests) |
| Windows (deferred): `%APPDATA%\Klirrwerk\SQN\Blocks\` | likewise |

- Only `*.sqnblock` directly in the folder, no subfolders. Files starting with `_` or `.` are ignored.
- At most 256 files, at most 64 KiB each.
- The folder is read again when the library is opened, never written to (except for creating it the first time).
- **Same `id` twice:** The built-in block always wins. Between two files of your own the first by file name wins. The other one reports an error. **Why different from themes:** A name in a formula must have exactly one meaning.

## 6. Inserting into a slot

You choose a slot and click a block that fits its role.

1. **Find knobs.** For each `knob` argument SQN takes the lowest free knob. **Free** means: no formula and no control formula reads it, no constant and no macro is bound to it, and it is untouched (value 0, no name, range 0 to 1).
2. **Set the knobs:** range, value, default and name from the file. The name is in the language of your interface **(decided F7)**. If it is already taken, a number is added (“Width 2”).
3. **Write the formula:** the `insert` of the role or the bare call, with `k…` instead of the placeholders. The previous formula is replaced. Only the completion in the formula editor inserts the call at the cursor **(decided F8)**.
4. **All as one command** (`Batch`). One undo takes back formula, knobs and the copy from section 7 together.

**Conflicts:**

| Case | Behaviour |
| --- | --- |
| Too few free knobs | Nothing changes. Message: how many are missing |
| Role does not fit | The block is greyed out, with a reason |
| The slot becomes too large or too expensive | Nothing changes, message with the existing ID |
| The replaced formula had bound constants | Warning as today (`SQN-C024`), because automation would run into nothing |
| The patch holds another version of the same block | Question: “Switch all calls in the patch to the new version?” Yes or cancel **(decided F9)** |

Knobs that nobody reads any more after replacing keep value and name. **Why:** The DAW may have automation on them, and the plug-in does not know that for certain.

A call typed by hand takes no knobs. If you write `heartbeat(1.25, 0.035)`, the numbers stay numbers like any typed constant: they become knobs only on request (right-click). *(Corrected on 29.12.2026 following Maxx's decision of 24.12.2026 in `PLAN.md`: a typed number does not become a knob by itself.)*

## 7. Saved patches when a block changes

**Goal: a saved patch sounds the same after an update as before.** It must also not depend on whether your file is on another computer.

**(decided F1)** The patch carries a **copy** of every block it uses:

```json
"blocks": {
  "heartbeat": {"version": 1, "params": ["rate", "width"], "formula": "…", "maxFrequencyHz": 400, "roles": ["amp"]}
}
```

- `roles` are the roles of the block. The field is left out if all roles are allowed *(added on 29.12.2026)*.
- Computing is always done with the copy in the patch.
- If there is a newer version in the library, the slot shows a notice with “Update” (one command, undoable). Never by itself.
- If the block is missing from the library, the patch still sounds.
- This is **patch format 4**, written only if `blocks` occurs. Older versions then reject the file (`SQN-F010`) instead of sounding wrong. Same rule as for formats 2 and 3.
- At most 32 different blocks per patch. The limit of 1 MiB per patch stays.
- Unused copies are not saved.
- If the language later gets a built-in function with the name of a block, the migration renames the copy in the patch.

## 8. Security

A block file and the copy in the patch are **not trustworthy**.

- Strict reading with the limits from sections 3 and 5. Nesting at most 16 levels. Duplicate keys and invalid UTF-8 are errors.
- The copy in the patch goes through **the same check** as a file.
- The formula goes through parser, checker and cost rule like your own. A block cannot slow down the audio thread and cannot bypass the limiter.
- Texts: length limit, control characters are removed, never executed as a command or link. In MCP answers, texts from your own files and patches count as “untrusted” (`PLAN.md`, security review).
- Loading and checking happen on the message or background thread, never in the audio thread.
- Unknown fields are ignored with a warning, as with the patch.
- Loader and insertion are fuzzed.

## 9. Error IDs

New area `SQN-B` for block files (numbers from 4000 in the catalog, check when building that they are free). Built like `errors_themes.json`: what, where, what to do, de/en, help page.

| ID | Case | Consequence |
| --- | --- | --- |
| `SQN-B001` | File not readable, no valid JSON, too large | not offered |
| `SQN-B002` | `format` wrong or version newer than SQN | not offered |
| `SQN-B003` | Required field missing or of the wrong type | not offered |
| `SQN-B004` | `id` invalid, reserved or duplicate | not offered |
| `SQN-B005` | Knob data invalid (range, default, name too long) | not offered |
| `SQN-B006` | Formula, `insert` or `preview` has an error or reads something forbidden (with the `SQN-P` ID) | not offered |
| `SQN-B007` | Unknown field | **warning**, is offered |
| `SQN-B008` | Tooltip missing in one language or too long | not offered |

Errors when **using** a block belong to the formula and get the next free `SQN-P` numbers (implemented as `P042` to `P044`; `P041` belongs to language 2): call in the wrong role, copy in the patch invalid. An unknown name stays `SQN-P015`, the wrong number of arguments `SQN-P016`. Too few free knobs is a command error (`SQN-C`, next free number).

## 10. Reference render

The gate requires: **every block has a tooltip and a reference render.**

- `preview` sets what is played: default values of the knobs, one note, 2 seconds at 48 kHz.
- A test renders every shipped block with `sqn_render` and compares it with a stored report (checksum, level, loudness, no NaN). Allowed deviation between systems: below −100 dB.
- If a block sounds different on purpose, its `version` goes up and the reference is deliberately re-approved.
- The test fails if a file has no reference or is silent.
- The same `preview` feeds the **Listen** button (beginner review).
- Your own blocks have no stored reference, only the listen button.

## 11. Interface to UI, dice, presets and MCP

A module in the core (without JUCE), working name `BlockLibrary`:

| Call | Returns or does |
| --- | --- |
| `list(filter: role, category)` | ID, version, names, tooltip, roles, origin (shipped or your own) |
| `get(id)` | the whole checked definition |
| `makeInsertCommand(document, slot, id, knobNames, updateVersions)` | the `Batch` from section 6, or an error. `updateVersions`: the answer “yes” to the question about the other version |
| `newerVersion(document, slot)`, `makeUpdateCommand(document, id)` | the notice and the command for “Update” (section 7) *(added on 29.12.2026)* |
| `diagnostics()` | all messages from loading |

- The dice are to use `list` and `makeInsertCommand` as soon as they use blocks (from dice version 2, `SPEC-dice-v0.1.md`, W7). *(As of 29.12.2026: today they use none.)*
- Reference, tooltips and editor help for blocks come from these files (one source, as with `functions.json`).
- The **MCP server** (`SPEC-mcp-v0.1.md`, approved on 23.12.2026) calls the same four calls. It names blocks only by their `id`, never by path. Changes run as a command with a patch revision. The server itself is not specified here.

## 12. Three examples

The inserted formulas were computed on 23.12.2026 with `sqn_render` in test patches (they make sound). Only the new loader can check the files themselves. *(As of 29.12.2026: all three are in `blocks/`, and the loader checks them.)*

`heartbeat.sqnblock` (from the template “Heartbeat”; `wrapdist` is the distance on a circle, so that nothing jumps at the end of each round):

```json
{
  "format": "sqn-block", "formatVersion": 1, "languageVersion": 1,
  "id": "heartbeat", "version": 1,
  "name": {"de": "Herzschlag", "en": "Heartbeat"},
  "tooltip": {"de": "Zwei weiche Pulse wie ein Herz, der zweite etwas leiser.", "en": "Two soft pulses like a heart, the second a bit quieter."},
  "category": "template",
  "roles": ["amp"],
  "params": [
    {"id": "rate", "type": "knob", "name": {"de": "Schläge/s", "en": "Beats/s"},
     "tooltip": {"de": "Wie oft das Herz pro Sekunde schlägt.", "en": "How often the heart beats per second."}, "min": 0, "max": 4, "default": 1.25},
    {"id": "width", "type": "knob", "name": {"de": "Pulsbreite", "en": "Pulse width"},
     "tooltip": {"de": "Schmal klingt hart, breit klingt weich.", "en": "Narrow sounds hard, wide sounds soft."}, "min": 0.005, "max": 0.2, "default": 0.035}
  ],
  "formula": "gauss(wrapdist(t * rate, 0.1), width) + 0.7 * gauss(wrapdist(t * rate, 0.32), width * 1.2)",
  "maxFrequencyHz": 400,
  "insert": {"amp": "heartbeat({rate}, {width}) * (gate + (1 - gate) * exp(-t_off * 30))"},
  "preview": {"note": "C2", "slots": [{"role": "amp", "formula": "{call}"}, {"role": "osc", "formula": "sin(tau * ph)"}]},
  "author": "Klirrwerk"
}
```

`waterdrop.sqnblock` (only the pitch curve of the template; `12 * log2(…)` turns a frequency ratio into semitones):

```json
{
  "format": "sqn-block", "formatVersion": 1, "languageVersion": 1,
  "id": "waterdrop", "version": 1,
  "name": {"de": "Wassertropfen", "en": "Water drop"},
  "tooltip": {"de": "Die Tonhöhe steigt schnell an, wie bei einem Tropfen ins Wasser.", "en": "The pitch rises quickly, like a drop falling into water."},
  "category": "template",
  "roles": ["pitch"],
  "params": [
    {"id": "rise", "type": "knob", "name": {"de": "Steigtempo", "en": "Rise speed"},
     "tooltip": {"de": "Höher heißt: der Ton klettert schneller.", "en": "Higher means the tone climbs faster."}, "min": 0, "max": 40, "default": 6}
  ],
  "formula": "12 * log2(1 + rise * t)",
  "maxFrequencyHz": 20,
  "preview": {"note": "C5", "slots": [
    {"role": "pitch", "formula": "{call}"},
    {"role": "amp", "formula": "min(t * 400, 1) * exp(-t * 9) * (gate + (1 - gate) * exp(-t_off * 30))"},
    {"role": "osc", "formula": "sin(tau * ph)", "pitchSource": 1}
  ]},
  "author": "Klirrwerk"
}
```

`softclip.sqnblock` (from the template “Distortion”; dividing by `tanh(drive)` keeps the loudness the same):

```json
{
  "format": "sqn-block", "formatVersion": 1, "languageVersion": 1,
  "id": "softclip", "version": 1,
  "name": {"de": "Weiche Verzerrung", "en": "Soft clip"},
  "tooltip": {"de": "Macht den Klang dicker und rauer, ohne ihn viel lauter zu machen.", "en": "Makes the sound thicker and rougher without making it much louder."},
  "category": "template",
  "roles": ["shaper"],
  "params": [
    {"id": "input", "type": "signal", "signal": "x"},
    {"id": "drive", "type": "knob", "name": {"de": "Drive", "en": "Drive"},
     "tooltip": {"de": "Wie stark verzerrt wird.", "en": "How hard the sound is driven."}, "min": 0.1, "max": 30, "default": 6}
  ],
  "formula": "tanh(drive * input) / tanh(drive)",
  "maxFrequencyHz": 20000,
  "nonlinearity": "strong",
  "insert": {"shaper": "softclip(x, {drive})"},
  "preview": {"note": "C2", "slots": [
    {"role": "amp", "formula": "min(t * 300, 1) * (gate + (1 - gate) * exp(-t_off * 30))"},
    {"role": "osc", "formula": "sin(tau * ph)"},
    {"role": "shaper", "formula": "{call}"}
  ]},
  "author": "Klirrwerk"
}
```

## 13. Decisions (Maxx, 23.12.2026)

All questions were decided **as recommended**. The table shows what was up for choice and why.

| No. | Question | Options | Decided and reason |
| --- | --- | --- | --- |
| F1 | How does a patch stay stable when a block changes? | (a) copy in the patch; (b) only name and version, old versions stay in the plug-in forever; (c) resolve the call into text on insertion | (a). Also works with your own blocks on other computers. (b) fails there. (c) needs no format 4 but contradicts “call like a function” |
| F2 | May a block fill several slots? | (a) no, those are patches and templates; (b) yes; (c) no, but whole sounds are in the same library | (c). A function call delivers a number, and for whole sounds the patch format already exists. One shared list, so that nobody searches in two places |
| F3 | Categories | (a) the six from the science pack; (b) additionally `distortion`, `modulation`; (c) free text | (a), extend later. Free text gives “Chaos”, “chaos” and “Chaotic” |
| F4 | How is distortion declared? | (a) `none`/`strong`; (b) a “degree” number; (c) leave it out | (a). `tanh` has no finite degree, and the checker recognises distorters by itself already |
| F5 | May a block call other blocks? | (a) no; (b) yes, without cycles | (a) for version 1. Can be opened later without breaking old files |
| F6 | “Has memory” as a field in the file? | (a) calculated; (b) required field that is checked | (a). No field that can be wrong. Differs from the wording in `PLAN.md` |
| F7 | Language of the knob names in the patch | (a) language of the interface on insertion; (b) always English; (c) store both | (a). Knob names are a single text today. (c) would change the patch format |
| F8 | Does inserting replace or add to the formula? | (a) replace, undo helps; (b) insert at the cursor; (c) both | (c): a click in the library replaces, the completion in the editor inserts the call at the cursor |
| F9 | Two versions of the same block in one patch? | (a) no; (b) yes, `heartbeat@2` | (a). Otherwise the same name means two things |
| F10 | Licence of the shipped blocks | (a) AGPLv3 like the code; (b) freer (CC0); (c) like the preset bank | (b). Otherwise it is unclear whether a user's preset with a copied formula is free to use. **Open:** review by legal counsel before the first release |

## 14. Contradictions and gaps

- **Chaos, primes, Collatz, band-limited waves and noise cannot be written as block files.** The language has no loops, no tables and no state of its own apart from four operators. `PLAN.md` wants them as data nevertheless. They first need new built-in operators (language version 2). See `PLAN-phase3.md`.
- `noise()` is listed in the producer review under “must be in version 1” but is missing from language and code.
- The formula language already allows blocks in the function table. Parser and catalog do not know them yet.
- **As of 29.12.2026:** The points above are the state of 23.12.2026. Language version 2 is built (including `noise()` and band-limited waves), and parser and library know blocks.
