# Specification of the patch file format v1.0 (`.sqnpatch`)

English translation of `docs/SPEC-patchformat-v1.0.md` as of commit 9a1dd54, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status:** Phase 1 part: draft, decided by the main thread following Maxx's instruction (20.12.2026). Part 1.1.0 (morph, XY): approved by Maxx on 20.12.2026.
**Document version:** 1.4.2 (29.12.2026, editorial correction only: statements brought in line with the code, no rule changed); 1.4.1 (24.12.2026, setting `start_phase`, format 5, decided by Maxx after listening); 1.4.0 (24.12.2026, macro binding to the filter resonance, format 5, decided by Maxx after listening); 1.3.0 (23.12.2026, block copies in the patch, format 4, following the approved `SPEC-bausteine-v0.1.md`, sections 7 and 8); 1.2.2 (21.12.2026, macro binding to effect knobs, format 3, decided by Maxx); 1.2.1 (21.12.2026, section 3b node positions in the canvas, approved by Maxx on 21.12.2026); 1.2.0 (21.12.2026, effects, format 3, approved by Maxx on 21.12.2026 with `SPEC-effects-v1.0.md`); 1.1.0 (20.12.2026, for Phase 2, approved by Maxx on 20.12.2026). This is the version of this specification; the number `formatVersion` in the file is a different counter and is in section 5.
**Format version:** 1 (so far), **2** (only patches with morph nodes, XY or macro binding, section 3a) **3** (only patches with effects or with a macro binding to an effect knob, sections 3a and 5) **4** (only patches whose formulas call a block, section 3c) and **5** (only patches in which a macro controls the filter resonance or the start of the oscillation varies, sections 3 and 5). **Language version:** 1, or 2 only if a formula uses the new names (section 5, `SPEC-formelsprache-v2.0.md`).
Code: `core/include/sqn/patch_file.h`, `json.h`. Tests: `core/tests/patch_test.cpp`. Error catalog: `SQN-F001` to `SQN-F016` (blocks: `SQN-B`, `SQN-P042` to `P044`, `SQN-C028` to `C030`).

## 1. What the format is for

One file, one format, everywhere: the patch file, the state in VST3, in AU and in the standalone app, presets in the repository and what an MCP client reads and writes. **Why one:** Every second format would be a second source of errors and a second migration path.

## 2. Basic decisions and why

| Decision | Why |
| --- | --- |
| **UTF-8 JSON**, readably indented, fixed key order, one slot per line | Presets are in git: changes must be readable as a line diff. MCP clients and people can read and write patches without a tool. |
| File extension `.sqnpatch` | Unambiguous, can be associated by the operating system. |
| **Plugin state = the same bytes**, without its own header | Hosts store an opaque block. The JSON begins with `{` and contains format and version itself; an additional binary header (magic, length) would only create a second version statement. Additions for the plugin (e.g. window size) come later as optional fields that old versions ignore with a warning. |
| Settings **with a stable name**, not with a number | New settings (for example `master_gain_db`) need no new format version, and the order of the enumeration in the code may change. |
| **Own strict JSON reader** instead of a library | The input is not trustworthy (files, MCP, host). We need hard limits, duplicate keys as errors, checked UTF-8 and error positions for the error catalog. That is about 300 lines, is fuzzed with the rest of the core and brings no new licence into the project (nothing in `THIRD_PARTY_LICENSES.md`). |
| Numbers: **shortest form that reads back bit-identically**, always with a point | Save, load, save must be byte-identical, and the sound after loading bit-identical. The numbers are written and read independently of the language setting of the computer. |

## 3. Structure

Top level (fixed order when writing, any order when reading):

| Field | Type | Required | Meaning |
| --- | --- | --- | --- |
| `format` | text `"sqn-patch"` | yes | Recognises SQN files. |
| `formatVersion` | integer from 1 | yes | Version of this format. |
| `languageVersion` | integer from 1 | yes | By which formula language the formulas are read. |
| `name` | text, up to 64 characters | no (empty) | Patch name. |
| `meta` | object | no | Free text, is never executed: `author` (64), `description` (1024, may have line breaks), `licence` (64), `tags` (list, at most 16 texts of 32 characters each). Only what is not empty is written. |
| `settings` | object | no | Numbers by name: `unison`, `unison_detune_cents`, `unison_width`, `filter_resonance`, `polyphony`, `voice_mode`, `glide_time`, `pitch_bend_range`, `tuning_a4`, `filter_type`, `master_gain_db`, `limiter_ceiling_db`, `patch_gain_db` (level matching of the preset, −24 to +24 dB, default 0, not automatable), `scale`, `scale_root` (Note-Index, see SPEC formula language 1.0.7), `start_phase` (oscillation start: 0 = same, 1 = varying, default 0, only 0 or 1, not automatable, SPEC formula language; **only written if it is 1**, from format 5), the 19 effect settings (`chorus_on`, `chorus_mix`, `chorus_rate_hz`, `chorus_depth`, `delay_on`, `delay_mix`, `delay_sync`, `delay_time_ms`, `delay_note`, `delay_feedback`, `delay_pingpong`, `delay_lowcut_hz`, `delay_highcut_hz`, `reverb_on`, `reverb_mix`, `reverb_decay_s`, `reverb_damping`, `reverb_predelay_ms`, `reverb_quality`; ranges and default values in `SPEC-effekte-v1.0.md`, section 3; **only written if they differ from the default**, from format 3), `limiter` (output limiter, 1 = on, 0 = off, default 1, only 0 or 1, not automatable, see SPEC formula language 1.0.8; on saving it is **only written if it is off**, so that files with the limiter on stay unchanged), later more. If one is missing, its default value applies. Ranges as in the commands; integer settings must be integers. |
| `slots` | list, at most 8 | yes | One object per slot, in order from left (s1) to right. |
| `blocks` | object | no | Copies of the blocks used, see section 3c (from format 4). |
| `knobs` | object | no | Only knobs that are not “0, default 0, without name”. Keys `k1` to `k64`. |
| `macros` | object | no | Like `knobs`, keys `m1` to `m8`, values 0 to 1. |
| `morphs` | object | no | Morph nodes `morph1` to `morph4`, see section 3a (from format 2). |
| `xy` | object | no | XY pad: position and corners A to D, see section 3a (from format 2). |
| `macroBindings` | list | no | Knobs (from format 2), effect knobs (from format 3) and the filter resonance (from format 5) that a macro controls, see below at “Macro binding”. |
| `layout` | object | no | Positions of the nodes in the canvas, see section 3b (every format). |
| `bindings` | list | no | Constants that are bound to knobs. |

**Slot:** `id` (stable number 1 to 1,000,000,000, stays when moving, **required**, because bindings and pitch sources point to it), `role` (`osc`, `pitch`, `amp`, `filter`, `shaper`, `gate`, `note_index`; **required**), `formula` (text, **required**, also allowed with errors: they are reported at compile time, not on loading), `name` (only if not empty), `pitchSource` (slot `id`, Osc only, missing = 0), `oversample` (0 = automatic, 1, 2, 4, 8; missing = 0), `adaa` (`false`; missing = `true`), `bypass` (`true` = slot off; missing = `false`; the writer only writes it if the slot is off; optional field **without a format version jump**, older files load with all slots on, a wrong type is `SQN-F013`; meaning: SPEC-formelsprache “Slot off (bypass)”; **Decided (Maxx, 21.12.2026)**: field and name `bypass`).

**Knob/macro:** `{"value": x, "default": y, "min": a, "max": b, "name": "…"}`. The writer always writes `value` and `default`, `min` and `max` only for knobs with a range other than 0 to 1 (macros always have 0 to 1 and no `min`/`max`), `name` only if not empty. On reading, a missing one of `value`/`default` takes the value of the other, both missing = 0. **If `min` and `max` are missing for a knob** (hand-written file), SQN chooses a round range that contains value and default (as when taking over a number from the formula, `rangeFor`). Knob limits: −1,000,000 to 1,000,000, `min` < `max`, value and default lie within the range (otherwise `SQN-C011`/`SQN-C022`), name up to 14 characters. Exactly one name is stored; that the English user interface shows bundled names translated does not change the file (`SPEC-presetverwaltung` 3a). **Why the range is in the file:** The host sees knobs as 0..1 and maps linearly to `min`..`max`; without a range the same file would sound different in automation.

**Binding:** `id`, `slot` (slot `id`), `ordinal` (the which-th number of the formula, from 0 left to right; **65536 + `id`** means: the number has disappeared from the formula, the binding stays “hanging”, so that no automation is lost silently), `knob` (text `"k1"` to `"k64"`).

**Macro binding (format 2, new with Phase 2 package 5):** `{"knob": "k3", "macro": "m1", "min": 0, "max": 1}`. The knob then reads `min + m · (max − min)` (`m` = value of the macro), its own value does not count as long as the binding exists. At most one binding per knob, one macro may control many knobs; `min` and `max` lie between −1,000,000 and 1,000,000 (in any order: `min` > `max` reverses the direction); wrong names are `SQN-F014`. The list is only written if it is not empty, sorted by knob. On reading, the order does not matter; a duplicate knob is `SQN-F014`. **Why format 2:** An older program would ignore the binding and play the knob with its own value: the sound would change (as with morph). **Why `min` and `max` in knob units:** The ring in the user interface shows the same range as the knob, and the file says what the knob really reads. **Why its own list and not in `knobs`:** The binding belongs to the patch (macros are named and bound per preset), not to the value of the knob; so `knobs` stays unchanged for host and automation.

**Macro binding to effect knobs (format 3, new with 1.2.2, Decided by Maxx on 21.12.2026):** An entry in the same list `macroBindings`, but with the field `"setting"` (the key from `settings`, effects spec, section 3) instead of `"knob"`: `{"setting": "delay_lowcut_hz", "macro": "m1", "min": 20, "max": 1000}`. `min` and `max` lie within the range of the control (otherwise `SQN-F014`) and may be swapped. The meaning is that of the knob binding: the effect knob reads `min + m · (max − min)` (for the two Hz knobs geometrically: `min · (max / min)^m`), rounded for switches and choices; its own value in `settings` does not count as long as the binding exists, but is kept. At most one binding per control; an entry has `setting` **or** `knob`, not both; unknown key, duplicate control, wrong macro: `SQN-F014`. The knob bindings are written first (sorted by knob), then the effect bindings (in the order of the effects table). **Why format 3 without its own counter:** The new field only appears in files that can use effects anyway; a program that knows format 3 also knows this field. A program with format 1 or 2 could not ignore the binding without the sound changing (the knob would play its own value), therefore the same applies as with the effects: **format 3, and in fact always as soon as such an entry occurs**, even if all effect settings are default; an older program then rejects the file with `SQN-F010` instead of sounding wrong. A new format number (4) was not necessary, because format 3 is not yet released (only previews) and is not loaded by any program that would read the file wrongly. An entry with `"setting"` in a file with format 1 or 2 is an error (`SQN-F014`).

**Macro binding to the filter resonance (format 5, Decided by Maxx on 24.12.2026, after listening):** An entry in `macroBindings` with `"setting": "filter_resonance"`: `{"setting": "filter_resonance", "macro": "m1", "min": 0.1, "max": 0.85}`. The resonance then reads `min + m · (max − min)` (straight line without a curve, `m` = value of the macro). `min` and `max` lie between 0 and 1 and may be swapped. The own value in `settings` does not count as long as the binding exists, but stays stored and applies again after unbinding. At most one such entry; outside the range, wrong macro, duplicate or in a file with format 2 to 4: `SQN-F014`. It is written after the knob bindings and before the effect bindings. **No new host parameter:** The DAW automates the macro. **Sound:** The value glides with 10 ms (like the morph positions), so that jumps do not click, and also acts on held notes. **Why format 5:** An older program would drop the binding and play its own resonance, the patch would sound different; therefore it rejects the file with `SQN-F010`. Every patch without this binding is written byte for byte as before and sounds bit-identical.

**Rule “missing = default”:** Everything optional is only written if it differs from the default. **Why:** shorter files, smaller diffs, and new optional fields do not change old files.

**Dice:** In addition there are the optional fields `dice` (origin of the last roll) and `locks` (locks) at top level, see section 6a (every format).

## 3a. Morph nodes and XY pad (format 2, new in 1.1.0)

Rules of the nodes: `SPEC-formelsprache-v1.0.md`, section “Morph nodes and XY pad (1.1.0)”. Here only how they are in the file. All fields are optional; a patch without nodes has none of them.

**Source of an input** is an object `{"slot": 3}` (slot `id`, **not** the position, so that moving breaks nothing) or `{"morph": 1}` (node `morph1`).

**`morphs`:** Keys `morph1` to `morph4`, unknown keys are an error (`SQN-F014`, as with `knobs`: a typo would otherwise silently lose an automation). Per node:

| Field | Type | Required | Meaning |
| --- | --- | --- | --- |
| `a`, `b` | source | yes | The two inputs. |
| `method` | `"crossfade"` or `"params"` | no (`crossfade`) | Method. |
| `mix` | `"auto"`, `"linear"`, `"equal_power"` | no (`auto`) | Mix type; without effect with `params` and not written. |
| `pos` | knob object (like macro: `value`, `default`, `name`) | no (0, default 0) | Morph position 0 to 1; host parameters `morph1` to `morph4`. |
| `control` | text | no | Control formula (control rate, limits like a slot); replaces `pos`. Errors are reported at compile time, not on loading. |

**`xy`:** `x`, `y` (knob objects, default and value 0.5), `a`, `b`, `c`, `d` (sources, **either all four or none**, otherwise `SQN-F014`), `mix` as above. A pad without corners stores only the position (the formulas read `xy_x`, `xy_y`); this too is format 2, because an older program does not know these names.

**Check on loading** (`validateDocument`, errors `SQN-C025` and `SQN-C026`): source points to a slot or node that does not exist; a node reads itself or a node with a higher number. The rules that only the compiler checks (same unit, same shape, forward rule, `SQN-P036` to `SQN-P038`) are, like formula errors, **warnings of the slot/node, not a load error**: the patch loads, the node delivers 0. **Why:** The same as with formulas: a half-finished file should open and be repairable.

Example (heartbeat in slot 1, siren in slot 2, slot 3 reads the morph):

```json
{
  "format": "sqn-patch",
  "formatVersion": 2,
  "languageVersion": 1,
  "name": "heart-to-siren",
  "slots": [
    {"id": 1, "role": "osc", "formula": "sin(tau * ph)"},
    {"id": 2, "role": "osc", "formula": "tri(ph)"},
    {"id": 3, "role": "osc", "formula": "morph1"}
  ],
  "morphs": {
    "morph1": {"a": {"slot": 1}, "b": {"slot": 2}, "pos": {"value": 0.25, "default": 0, "name": "Morph"}}
  }
}
```

**Default values and “missing = default”:** If `method`, `mix`, `pos` or `control` is missing, the default applies and the writer does not write the field. A node is written as soon as it exists (it is defined by `a` and `b`, also at position 0).

## 3b. Node positions in the canvas (new in 1.2.1, package 8)

**Status:** Approved (Maxx, 21.12.2026). The decision itself (the position is stored in the patch) is in SPEC-oberflaeche, decision 4.

Field `layout` (optional): an object, one entry per node, each `[x, y]` in canvas units (not pixels; zoom and panning of the view do not belong to the patch). Keys: `slot<id>` (the slot `id`, **not** the position, so that moving the slots does not change the positions), `morph1` to `morph4`, `xy`, `m1` to `m8`, `out` (the output). Example:

```json
  "layout": {
    "slot1": [0, 96],
    "slot3": [328, 140],
    "out": [1320, 96]
  },
```

* **No new format version.** The field does not change the sound; an older program ignores it with warning `SQN-F015` (section 6) and shows the nodes at their default places. A patch without `layout` is written byte for byte as before, **all bundled presets and archive files stay unchanged**.
* **If an entry is missing,** the node is at its default place (slots from left to right in the order of the number, macros above them, morph nodes and pad in their own column behind the slot they read last, output on the right). Only nodes that the user has moved are written. **Why:** small diffs, and a new slot gets a sensible place by itself.
* **Check on loading:** a key other than the above, a slot `id` that does not exist, a value that is not a list of two numbers, or a number with a magnitude above 100,000 is `SQN-F014` (or `SQN-F013` for a wrong type). **Why strict:** as with `knobs`: a typo should be noticed. The positions of slots that the user has deleted are not written (in memory they stay for undo).
* The position is part of the patch and therefore of the undo history (command `SetNodePos`, one step per drag).

## 3c. Block copies (format 4, new in 1.3.0)

Rules of the blocks: `SPEC-bausteine-v0.1.md`, sections 4, 7 and 8. Here only how the copy is in the file. It stands between `slots` and `knobs`, one block per line, sorted by name:

```json
  "blocks": {
    "heartbeat": {"version": 1, "params": ["rate", "width"], "formula": "gauss(wrapdist(t * rate, 0.1), width) + 0.7 * gauss(wrapdist(t * rate, 0.32), width * 1.2)", "maxFrequencyHz": 400, "roles": ["amp"]}
  },
```

| Field | Type | Required | Meaning |
| --- | --- | --- | --- |
| key | name of the block | yes | Lowercase letters, digits, `_`, begins with a letter, 2 to 24 characters. |
| `version` | integer from 1 | yes | Version of the block from which the copy comes. |
| `params` | list of at most 8 names | yes | The arguments in the order of the call. |
| `formula` | text, up to 4096 characters | yes | The formula of the block. |
| `maxFrequencyHz` | number 0 to 1,000,000 | yes | For the compute rate (block specification, section 4). |
| `roles` | list of roles as for `role` | no (all) | Roles in which the call is valid. With this SQN reports the wrong role even without the library. |

* **Computation is always with the copy,** never with the library. A changed or missing file in the library does not change the sound of a saved patch. On loading SQN fetches nothing from the library.
* **Only used copies are saved** (a slot formula calls the name). An unused copy in a file (changed by hand) is discarded already on loading, so that saving and loading give the same document. If no formula calls a block, the file is format 1 to 3 as before, **byte for byte**. In a file with format 1 to 3, `blocks` is an unknown field (`SQN-F015`).
* **Check on loading:** form and sizes (wrong type `SQN-F013`, missing field `SQN-F012`, value outside the limits or more than 32 blocks `SQN-F014`/`SQN-C`), additional fields `SQN-F015`. Whether the formula of the copy is valid is, as with every formula, only checked by the compiler: **The file loads, the slot with the call reports `SQN-P043`** (with the ID of the actual error), and the copy is kept on saving. The copy goes through the same check as a block file: parser, validator, limits of the slot, cost rule; it may read neither knobs, macros, other slots nor blocks.

## 4. Complete example (reference patch kick, this is how SQN writes it)

```json
{
  "format": "sqn-patch",
  "formatVersion": 1,
  "languageVersion": 1,
  "name": "kick",
  "settings": {
    "unison": 1,
    "unison_detune_cents": 0,
    "unison_width": 0,
    "filter_resonance": 0.2,
    "polyphony": 16,
    "voice_mode": 0,
    "glide_time": 0,
    "pitch_bend_range": 2,
    "tuning_a4": 440,
    "filter_type": 0,
    "master_gain_db": -6.020599913279624,
    "limiter_ceiling_db": -1,
    "patch_gain_db": 0,
    "scale": 0,
    "scale_root": 0
  },
  "slots": [
    {"id": 1, "role": "pitch", "formula": "k2 * exp(-(t * k3)^2)"},
    {"id": 2, "role": "amp", "formula": "exp(-t * k4) * (gate + (1 - gate) * exp(-t_off * 60))"},
    {"id": 3, "role": "osc", "formula": "sin(tau * ph)", "pitchSource": 1},
    {"id": 4, "role": "shaper", "formula": "tanh(k1 * s3) / tanh(k1)", "oversample": 2}
  ],
  "knobs": {
    "k1": {"value": 3, "default": 3, "min": 0, "max": 10},
    "k2": {"value": 36, "default": 36, "min": 0, "max": 100},
    "k3": {"value": 25, "default": 25, "min": 0, "max": 100},
    "k4": {"value": 7, "default": 7, "min": 0, "max": 10}
  },
  "macros": {},
  "bindings": []
}
```

All fields in use: see `core/tests/patch-archive/v1/rich.sqnpatch` (meta, names, bindings, macros, special numbers).

## 5. Versions and migration

* **Newer `formatVersion` than SQN knows:** error `SQN-F010`, nothing is loaded. **Why:** If SQN loaded the file anyway, something would be lost silently on the next save.
* **Older version:** The file is converted step by step on loading (version n → n+1), with its own function per step (`Migration` in `patch_file.h`). If a step does not exist: `SQN-F009`. If one fails: `SQN-F016`. The original file is never changed. The mechanism is tested with an invented version 0.
* **Migration 1 → 2 (new in 1.1.0):** Version 2 is version 1 **plus optional fields** (`morphs`, `xy`). The migration therefore changes **nothing**: It only raises the number, nothing is added or converted. Every patch of version 1 therefore loads unchanged and sounds bit-identical (test: all files in `patch-archive/v1/` with unchanged render hash).
* **Which version is written (changed in 1.1.0, decision 10 of the formula language specification):** no longer “always the current one”, but the **smallest version that expresses the patch**: format 2 only if `morphs`, `xy` or `macroBindings` occur (format 3 and 4: see below) (`xy` is only written if position or corners differ from the default), otherwise format 1. **Why:** (a) All previous presets and archive files stay the same byte for byte when saved again (the rule “save, load, save is byte-identical” still applies), and (b) a patch without morph can still be opened in older programs.
* **Why format 2 and not just an additional field:** The rule below (“additions do not raise it”) presupposes that an older program can ignore the field **without a change of sound**. A patch with morph would sound different in a 1.0 program (the node is missing), and on saving it would be lost. Therefore a 1.0 program reads format 2 as “newer than me” (`SQN-F010`, nothing is loaded). The data protection rule in section 7 then protects the bytes.
* **Migration 2 → 3 (new in 1.2.0, package 11):** Version 3 is version 2 **plus effect settings** in `settings`. The migration changes **nothing**, it only raises the number. Every patch of versions 1 and 2 loads unchanged; the effects are off, the sound is bit-identical.
* **Format 3 only with effects:** SQN writes version 3 exactly when **any** of the 19 effect settings differs from the default (also a control with the effect switched off). Otherwise it stays at 1 or 2. **Why:** A program without effects would omit the reverb and lose it on saving; therefore it reads format 3 as “newer than me” (`SQN-F010`). Patches without a changed effect setting stay the same byte for byte.
* **Migration 3 → 4 (new in 1.3.0):** Version 4 is version 3 **plus `blocks`**. The migration changes **nothing**.
* **Format 4 only with blocks:** SQN writes version 4 exactly when a slot formula calls a block whose copy is in the patch. An older program does not know the call and would lose the copy on saving; therefore it rejects the file with `SQN-F010`.
* **Migration 4 → 5 (new in 1.4.0):** Version 5 is version 4 **plus the entry `filter_resonance`** in `macroBindings` **and the setting `start_phase`** (1.4.1). The migration changes **nothing**.
* **Format 5 only when needed:** SQN writes version 5 exactly when a macro controls the filter resonance **or** `start_phase` is 1. An older program would otherwise play a patch with varying start with the same start; therefore it rejects the file with `SQN-F010`.
* **`languageVersion` 2** (language 2, `SPEC-formelsprache-v2.0.md`, section 9): is only written if a formula, a control formula or a **used** block copy calls one of the new names, otherwise it stays 1. In a file with `languageVersion` 1 the new names remain unknown, also in block copies (the slot reports `SQN-P043` with `SQN-P015`), until a new or changed formula uses them.
* **New `languageVersion`:** error `SQN-F011`.
* **When does `formatVersion` rise?** Only with a change that old programs would read wrongly (field renamed, meaning changed, new required field) **or that an older program cannot ignore without a change of sound** (morph, XY, since 1.1.0). **Additions** that do not change the sound (new optional field like meta, new setting with default value) do **not** raise it: older programs ignore them with a warning.
* **Archive:** `core/tests/patch-archive/v1/` contains the first version 1 files together with `manifest.txt` (file name and render hash). The test loads **every** file there. Files are never deleted or changed; a new format version gets a folder `v2/` and does not change `v1/`. `v2/` contains, with 1.1.0, the first morph and XY files together with `manifest.txt`; `v3/` contains, with 1.2.0, a kick with all three effects (`effects-all-on.sqnpatch`); the test loads every folder (`v1/` to `v5/` and `lang2/`) and checks the render hash (it only covers the voices; the effects are checked by `sqn_effects_tests`). `v4/` contains, with 1.3.0, a patch with the three bundled blocks (`blocks.sqnpatch`), `v5/`, with 1.4.0, an acid line with bound resonance (`macro-resonance.sqnpatch`), with 1.4.1 additionally a pad with varying start (`start-phase.sqnpatch`). `lang2/` contains patches with language version 2.

## 6. Unknown fields

Unknown fields (typos, additions of newer version 1 programs) are **ignored and reported with warning `SQN-F015`**, the patch loads anyway. They are **not preserved**: at the next save they are missing. **Why not preserve them:** The document would have to carry along a JSON tree that commands, undo and comparison do not know; and because newer formats are rejected anyway, nothing is lost with this that an older program could understand. Own notes belong in `meta`. Unknown keys in `knobs`/`macros` (`k65`, `x1`) are, in contrast, an **error** (`SQN-F014`): a typo there would otherwise silently lose an automation.

## 6a. Dice: `dice` and `locks` (package 6)

Rules of the dice: `SPEC-wuerfel-v0.1.md`, sections 7 and 12. Here only how the two fields are in the file. Both are optional, stand at top level after `layout` and before `bindings`, one line each:

```json
  "dice": {"version": 1, "type": "bass", "seed": "7K3M9QXD", "mode": "new", "strengthNew": 50, "strengthMutate": 30},
  "locks": {"slots": [2, 5], "knobs": ["k3", "k14"]},
```

| Field | Type | Required | Meaning |
| --- | --- | --- | --- |
| `dice.version` | integer from 1 | yes | Dice version of the last roll. A higher one than one's own is not an error. |
| `dice.type` | `kick`, `bass`, `arp`, `pad`, `stab`, `fx` (`SPEC-wuerfel`, section 19) | yes | Position of the instrument type. |
| `dice.seed` | 8 characters | yes | Seed (Crockford Base32, without hyphen). |
| `dice.mode` | `new`, `mutate` | yes | “Roll new” or “Mutate”. |
| `dice.strengthNew`, `dice.strengthMutate` | integer 0 to 100 | no (50, 30) | Position of the two strength controls. |
| `locks.slots` | list of slot `id`s, at most 8 | no | Locked slots. |
| `locks.knobs` | list of `k1` to `k64` | no | Locked knobs. |

* **No new format version,** because the sound does not change (rule from section 5, as with `layout`). A patch without the fields is written byte for byte as before. An older program ignores them with `SQN-F015`; there the data is lost on saving.
* **Written:** `dice` only after a roll, `locks` only with content; empty lists are missing. The lock of a slot that has since been deleted is not written.
* **Check on loading:** wrong type `SQN-F013`, missing required field in `dice` `SQN-F012`, unknown type or mode, invalid seed, slot `id` that does not exist, duplicate entry or `k65`: `SQN-F014`. Additional fields `SQN-F015`.

## 7. Loading is input from outside

Everything that is loaded counts as not trustworthy (file, MCP, host state).

| Limit | Value | Why |
| --- | --- | --- |
| File size | **1 MiB** (`SQN-F001`) | The largest valid patch: 8 formulas of 16 KiB plus parameters and meta, even with all kinds of escapes about 200 KiB. 1 MiB is five times headroom and limits memory and time. |
| Nesting | **16 levels** (`SQN-F004`) | A patch needs 4. |
| Number of values | **20,000** (`SQN-F005`) | A patch has under 2000. Limits memory with malicious lists. |
| Number | at most 40 characters, finite (`SQN-F007`) | No `1e999`, no number with a thousand digits. |
| Recursion | none deeper than the nesting | No stack overflow. |

Further rules (strictly following RFC 8259):

* No comments, no trailing commas, no single quotes, no `NaN`/`Infinity`, no leading zeros, only `.` as decimal separator: `SQN-F002` with byte position.
* **UTF-8 is checked** (no overlong forms, no surrogates, nothing above U+10FFFF): `SQN-F003`. `\u` escapes must be valid pairs. Raw control characters in texts are forbidden, they are written as `\n`, `\t`, `\u00XX`. SQN writes invalid bytes in formulas as U+FFFD, never as an invalid file.
* **Duplicate keys** in the same object: error `SQN-F006`. **Why:** Two readers that decide for different entries would be a gap.
* **BOM:** A UTF-8 BOM at the start is ignored (Windows editors add it), SQN never writes one.
* Every value goes through the same rules as the commands (`validateDocument`): ranges, names, slot count, bindings. The first error is reported (`SQN-F` for the format, `SQN-C` for document rules). There are no exceptions to the outside; on an error the current patch stays unchanged.
* **Formulas are compiled synchronously on loading** (`Session::load`), before the first audio block runs. A formula with an error loads anyway; the slot falls back to `0` and `Session::status()` reports the error.

**Data protection on failed loading (rule):** If loading a state fails (damaged, or from a newer SQN version, `SQN-F010`/`F011`), the current patch stays unchanged, **but `Session::save()` returns the unloaded bytes unchanged** until the user really changes something (any command, undo/redo or a successful load). Automation from the host does not count. **Why:** Otherwise the next project save would store the default patch over the user's real patch, and a project made with a newer SQN version would lose its data when opened and saved in an older version. The error is logged. **Applies unchanged to format 2:** A 1.0 program that cannot load a morph file (`SQN-F010`) returns the original bytes on saving. The bytes are likewise kept if a format 2 file is invalid in the new fields (for example `{"slot": 99}` without slot 99).

## 8. Error IDs

| ID | Meaning |
| --- | --- |
| F001 | File too large |
| F002 | not valid JSON (byte position) |
| F003 | invalid UTF-8 |
| F004 | nested too deeply |
| F005 | too many values |
| F006 | duplicate key |
| F007 | number too large or too long |
| F008 | not an SQN patch file |
| F009 | format version invalid or no way to the current one |
| F010 | file newer than SQN (also: format 2 in a program that only knows format 1) |
| F011 | formula language newer than SQN |
| F012 | required field missing |
| F013 | wrong type |
| F014 | invalid value |
| F015 | unknown field (**warning**, patch loads) |
| F016 | migration failed |

Texts (DE/EN) and help pages: `core/errors/errors_files.json`, generated into `docs/help/{de,en}/errors/`.

## 9. Programming interface

```cpp
std::string serializePatch(const Document&);                 // deterministic
ParseResult parsePatch(std::string_view bytes);              // {ok, doc, errors, warnings}
CommandResult Session::loadFromBytes(std::string_view, std::vector<Diagnostic>* warnings = nullptr);
std::string Session::save() const;
CommandResult Session::loadState(std::string_view, std::vector<Diagnostic>* warnings = nullptr);  // plugin and app
std::string Session::saveState() const;
```

The plugin (`src/plugin/PluginProcessor.cpp`) calls `saveState()` in `getStateInformation` and `loadState()` in `setStateInformation` (message thread; an empty block = new instance, keep the default patch). Both work like `save()` and `loadFromBytes()`, except that the state also carries the field `ai_unreleased` while the guard against AI changes nobody has heard is on (`SPEC-mcp-v0.1.md`); patch and preset files never have it. After loading, the document listener pushes the loaded values into the host parameters, without an undo step. The file selection of the user interface reads bytes, calls `loadFromBytes` and shows the error together with the help page. Details: `core/docs/commands.md`.

## 10. Decisions that Maxx should check

1. Discard unknown fields instead of preserving them (section 6).
2. A single format for file and plugin state without a header (section 2).
3. Own JSON reader instead of a library.
4. The limits from section 7.
