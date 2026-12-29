# Command layer (package 5)

This is the contract that the UI, the dice and the MCP server build on. UI, dice and MCP never touch the patch
directly. Every change is a `Command`; validation, undo and redo exist once, here.

Code: `core/include/sqn/{document,commands,session}.h`, `core/src/{document,commands,session}.cpp`.
Tests: `core/tests/commands_test.cpp`, `core/tests/error_catalog_test.cpp` (error examples).
JUCE-free. Nothing here runs on the audio thread.

## Threading

| Thread | May do |
| --- | --- |
| Message thread | Everything in `Session`: `execute`, `undo`, `redo`, `load`, gestures, listeners. The single writer. |
| Audio thread | Only `PatchExchange::takePending()` / `retire()` (engine.h). It never sees a `Document`. |
| MCP / background | Must queue work to the message thread and wait there; never call `Session` directly. |

`Session` is not thread safe on purpose. A command executes completely (validate, apply, compile, publish, notify)
before `execute` returns.

## Document model (`document.h`)

A `Document` is a plain value: `name`, `meta`, `slots` (up to 8, in order), `knobs[64]`, `macros[8]`, `morphs[4]`, `xy`, `settings[]`, `bindings`, the
macro bindings (`macroBindings`, `fxMacroBindings`, `resonanceMacro`), `blocks` (copies of the called blocks), `canvas` (node positions)
and the dice fields `dice` and `locks`.
No pointers, copy is cheap (about 80 short strings). `operator==` compares content only, not the id counters.

* **Slot** (`SlotDoc`): stable `SlotId`, optional `name`, `role`, `formula` (as typed), `pitchSource` (a `SlotId`, 0 =
  none), `oversample` (0 = automatic, 1/2/4/8), `adaa`, `bypass` (slot off). Commands address slots by id, never by index, so moving a slot never
  re-targets a later command. Ids are never reused (the counter only grows, also across undo).
* **Knobs and macros** (`ParamDoc`): `value`, `def` (reset target), `name` (at most 14 characters, UTF-8). Their id is
  their index (`k1` = 0, `m1` = 0) and never changes. Knob values are finite and within ±1e6, macros within 0..1.
* **Settings**: `Setting` enum + one row in the table in `document.cpp` (name, min, max, default, integer). Today: unison,
  unison detune, unison width, filter resonance and start of the oscillation (`StartPhase`, 0 same / 1 varying), which go into the compiled
  `Patch`; polyphony, voice mode, glide time, pitch bend range, A4, filter type, master gain, limiter ceiling, patch gain, scale, scale root and
  limiter on/off; and the 19 effect settings (ranges in `effects.cpp`). To add one: an enumerator before `Count`, a table
  row, and a mapping line in `toPatchDef()` or `applyEngineSettings()`. Commands, undo, validation and notification
  need no change. `Session::setSynth(Synth*)` keeps a synth in sync with the engine settings (once at attach, then
  after every change of settings, undo, redo, load).
* **Constant bindings** (`ConstBinding`): stable `ConstId`, slot, `ordinal` (the n-th numeric literal in the formula,
  0-based, left to right) and a knob. At compile time that literal is replaced by `k<n>` (`effectiveFormula`).
  A knob drives at most one constant and a constant has at most one knob. Editing a formula does not touch bindings. If
  the literal is gone the binding is *dangling*: ignored by the compiler, listed in `CompileStatus::danglingBindings`.
  Re-matching constants after an edit (package 6) is a command or batch on top of this, not a hidden side effect.
* **Morph nodes and the pad** (`MorphDoc`, `XyDoc`): inputs are `NodeInputDoc` (a `SlotId` or the number of a lower morph node), so moving slots breaks nothing. The position is a `ParamDoc` with the fixed range 0..1 (morph default 0, pad default 0.5) and a host parameter of its own. `validateDocument` checks that every input exists and that a node reads only lower nodes (SQN-C025/C026); a parameter morph has no mix (`mix` stays `Auto`). A node with compile errors is no document error (`Session::status().nodes`).
* `toPatchDef()`, `fromPatchDef()`: conversion to and from the engine's `PatchDef` (presets, tests).

## Commands (`commands.h`)

`Command` is a `std::variant` of small value structs. Replaying `CommandResult::resolved` always gives the same result
(allocated ids are filled in).

| Command | Effect | Inverse |
| --- | --- | --- |
| `SetPatchName` | patch name | same, old name |
| `SetSetting` | a patch setting (integer settings are rounded); `Limiter` (0/1) and `StartPhase` (0 same / 1 varying, patch file format 5) are among them, patch settings without a host parameter | same, old value |
| `AddSlot` (`index` -1 = end) | inserts a slot, allocates an id | `ReplaceSlots` |
| `RemoveSlot` | removes slot and its bindings | `ReplaceSlots` |
| `MoveSlot` | moves a slot to an index | `MoveSlot` back |
| `SetFormula` | formula text; errors in the text are fine | same, old text |
| `SetRole` | role; the slot's own options that no longer fit are cleared | `ReplaceSlots` |
| `SetSlotOption` (`PitchSource`, `Oversample`, `Adaa`, `Bypass`) | one slot option | same, old value |
| `SetSlotName` | slot label | same, old name |
| `SetParam` | knob, macro, morph position (`ParamKind::Morph`, index 0..3) or pad position (`XyX`, `XyY`, index 0) | same, old value |
| `SetMorph` (`index` 0..3) | a morph node as a whole (inputs, method, mix, control formula; `present = false` removes it) | `SetMorph`, old node |
| `SetXy` | the pad as a whole (corners, mix, position) | `SetXy`, old pad |
| `SetParamDefault` | reset target | same, old default |
| `RenameParam` | knob or macro name | same, old name |
| `ResetParam` | value := default | `SetParam` |
| `SetParamRange` | range of a pool knob, with value and default (see "Ranges") | `SetParamRange` |
| `RebindConstants` | re-matches the constant bindings of a slot after its formula changed (see "Constants") | `Batch` |
| `BindConstant` / `UnbindConstant` | bind a literal to a knob / release it | each other. An explicit `id` in `BindConstant` means "restore", it skips the ordinal check (the binding may be dangling) |
| `BindMacro` (`knob`, `macro`, `lo`, `hi`) / `UnbindMacro` (`knob`) | a pool knob reads `lo + m * (hi - lo)` from macro `m` (its own value is ignored while bound); replaces an earlier binding of the knob, `UnbindMacro` without a binding is a no-op. Needs a recompile (`ChangeBindings`); the macro value itself stays on the fast path. Errors: `SQN-C012` (knob or macro number), `SQN-C010`/`SQN-C011` (`lo`/`hi` not finite or beyond ±1e6) | each other (`BindMacro` with the old values, or `UnbindMacro`) |
| `BindEffectMacro` (`fx`, `macro`, `lo`, `hi`) / `UnbindEffectMacro` (`fx`) | the same for an effect control (`fx` = `sqn::Fx`, 0 = Chorus On): it reads `fxMacroValue(fx, lo, hi, m)` from macro `m` (linear `lo + m * (hi - lo)`, geometric for the two Hz controls, rounded for switches and choices); its own setting and host automation are ignored while bound. At most one per control; replaces an earlier one; unbind without a binding is a no-op. Values only (`ChangeEffects`): no recompile, the binding goes to the Synth by atomics. Errors: `SQN-C012` (fx or macro number), `SQN-C010`/`SQN-C011` (`lo`/`hi` not finite or outside the control's range). Patch file: SPEC-patchformat 3a, format 3 | each other |
| `BindResonanceMacro` (`macro`, `lo`, `hi`) / `UnbindResonanceMacro` | the filter resonance reads `lo + m * (hi - lo)` from macro `m` (`lo`, `hi` in 0..1; the setting `filter_resonance` keeps its own value, ignored while bound). Replaces an earlier binding; unbind without one is a no-op. Needs a recompile (`ChangeSettings \| ChangeBindings`); moving the macro afterwards stays on the fast path and reaches held notes (10 ms smoothing). Errors: `SQN-C012` (macro number), `SQN-C010`/`SQN-C011` (`lo`/`hi`). Patch file format 5. `bindSettingMacro` / `unbindSettingMacro` build the right command for any setting that `takesMacro` (effect controls and the resonance) | each other |
| `ReplaceSlots` | replaces slots and bindings as a whole (also the universal inverse of slot structure changes) | `ReplaceSlots` |
| `SetPatch` | loads or dices a whole patch, one undo step | `SetPatch` (old document) |
| `Batch` | a group, all or nothing, in order. At most 1024 commands, 4 levels deep | reversed inverses |
| `SetNodePos` | position of a canvas node (see "Canvas") | `SetNodePos` |
| `SetDiceLocks`, `SetDiceInfo` | the dice locks / the origin of the last throw | the same, old value |
| `SetBlocks` | the block copies of the patch as a whole | `SetBlocks` |

`applyCommand(doc, cmd)` is the pure function (usable for dry runs and tests); `Session::execute` adds history,
publishing and notification.

## Validation and error model

Every command is validated before it changes anything and is applied atomically (on a copy). It returns a
`CommandResult`:

* `ok == false`: nothing changed; `errors` holds catalogued `Diagnostic`s with `SQN-Cnnn` IDs (language-neutral: ID +
  placeholder values, texts come from the catalogue, `docs/help/{de,en}/errors/`).
* `ok && !changed`: the command is valid but a no-op (same value). No history entry, no publish, no notification.
* `ok && changed`: applied. `resolved` and `inverse` are filled in.

What is *invalid* (rejected): an unknown slot or constant, indices out of range, more than 8 slots, names that are
too long or contain control characters or invalid UTF-8, NaN/infinite/out-of-range values, an invalid oversampling
or a pitch source that is not a Pitch slot to the left, a formula text above 16 KiB, bindings that collide, groups that
are too large, and chain breaks (see below).

What is *not* invalid: formula content. A formula with a syntax error or a read of a slot to its right (SQN-P021) is
stored; see "Broken formulas".

Slot references: formulas read slots by position (`s1`..`s8`), so `AddSlot`, `MoveSlot` and `RemoveSlot` **rewrite
every `sN` in all formulas** so each keeps pointing at the same slot, inside the same command (one undo step; the
inverse restores the exact original texts). Only the digit of `sN` changes, the rest of the text stays as typed
(`remapSlotReads`). Pitch sources are ids and need no rewrite. `RemoveSlot` of a slot that other formulas read is
rejected with `SQN-C021`, naming the reading slots. Chain rule: `AddSlot`, `RemoveSlot`, `MoveSlot` and `ReplaceSlots`
are also rejected with `SQN-C007` if a formula that was fine before would then read a slot to its right.

| ID | Meaning |
| --- | --- |
| C001 | slot not found |
| C002 | position out of range |
| C003 | more than 8 slots |
| C004 | oversampling is not 1, 2, 4 or 8 |
| C005 | option does not fit the role |
| C006 | pitch source is not a Pitch slot to the left |
| C007 | chain break: formula would read to its right |
| C008, C009 | name too long / bad characters |
| C010, C011 | value not finite / out of range |
| C012 | knob or macro number does not exist |
| C013 | formula text too long (stored limit) |
| C014 | constant binding not found |
| C015 | no such constant in the formula |
| C016, C017 | knob / constant already bound |
| C018 | command issued from inside a listener notification |
| C019 | whole patch is inconsistent (duplicate ids, ...) |
| C020 | group too large or too deep |
| C021 | slot is read by other formulas, cannot be deleted |

File format errors are `SQN-F001`..`F016` (`errors_files.json`, listed in the patch format spec).

IDs are stable forever (same rules as SQN-P). Source: `core/errors/errors_commands.json`; regenerate with
`core/tools/gen_errors.py`. Every ID has an example that the catalogue test runs.

## Broken formulas

The document always stores what the user typed. After each change the session compiles the document:

1. Clean compile: the patch is published. `status().ok()`.
2. A slot has errors: that slot falls back to its **last formula that compiled** (or `0` if it never had one), the
   rest compiles and is published. `status().slots` lists the slot id, the errors (positions refer to the text as
   typed, also when bound constants are in front) and `usingFallback`. The other slots keep changing normally.
3. The patch cannot compile even then (no Osc slot, two Amp slots, ...): **nothing is published**, the audio keeps the
   previous patch. `status().patch` has the errors, `status().published == false`.

The status is state of the session, not part of the history: undo and redo recompile from the document.

## History

* Each executed, changed command is one undo step (`Entry`: resolved commands + inverses).
* **Gestures**: `beginGesture()` / `endGesture()` (nestable) turn everything in between into one step. Commands still
  apply and publish at once, so a knob drag is audible. Inside a gesture, repeated `SetParam`, `SetSetting` and
  `SetFormula` on the same target (and `SetNodePos` of the same node) merge (the oldest inverse is kept), so a 1000-event drag stores one command.
  Invalid and no-op commands inside a gesture record nothing; an empty gesture adds no step.
* A new command clears the redo stack. `undo()`, `redo()` and `load()` end an open gesture first.
* **Depth: 200 steps** (`kDefaultHistoryDepth`, per `Session`, constructor argument). Reason: a long editing session of
  one patch; an entry is two formula texts (a few KiB at most), so 200 steps stay well below 2 MiB, only a `SetPatch` step
  holds a whole document (about 40 KiB at most). Older steps are dropped silently.
* `load(Document)` (file, preset) is not a command: it validates, clears history and compiles and publishes
  **synchronously**, so the first audio block already uses it. Dice results are `SetPatch` commands (undoable).
* `revision()` counts every content change (execute, undo, redo, load). MCP clients name the revision they build on.
* `patchRevision()` is the revision at which the patch was last replaced as a whole (load, SetPatch, undo or redo of one). The editor drops text that was typed before it, so it never lands in the new sound.

## Snapshots to the audio thread

After every changed command, undo, redo and load that needs it the session compiles the document (`compilePatch(toPatchDef(doc))`,
message thread) and calls `PatchExchange::publish`. The audio thread picks it up at the start of the next block
(engine.h), nothing is allocated or locked there. `SetPatch`, `load()` and their undo and redo publish as a **whole patch**: held
notes restart with it (core README, "Patch swap"); settings and values then go to the Synth before the publish. A compile happens per change, except changes of values only (knobs and macros with a Synth attached, see Parameter pool; positions, effect settings) and changes with no effect on the sound (canvas, dice).

## Cost rule in the status

`Session::status().cost` is `{costPerVoice, maxVoices, limited}` of the published patch (cost.h, README "Cost rule"). `limited` means the patch
allows fewer voices than the Polyphony setting; then `status().limitNote` is the yellow `SQN-P034` ("SQN plays at most N voices at the same time"; N
is `args[0]`). It is not a slot error and not an error at all: the patch plays, with fewer voices. A change of `limited` or `maxVoices` sets
`ChangeStatus`. A patch whose single voice is over the budget is rejected with `SQN-P033` on the slot with the largest share: it is a
slot problem like a formula error (`usingFallback`, the last good formula stays).

## Where a document came from (presets)

`Document::source` (`PatchSource`, may be null) is bookkeeping like the id counters: not content, not saved, ignored by
`operator==`. It holds the preset that is the origin, the original that "changed" and "back to original" compare with, the
A/B letter and the DAW program number. It travels inside `SetPatch`, so undo and redo restore it; a `SetPatch` that only
changes the source still counts as a change. `load()` gives a document without one its own original;
`executeFromHost` records host moves so that they do not mark the preset as changed; `setSource()` changes it without a
history step (after saving or renaming). The rules on top are in `preset_session.h`.

## Listeners

`Session::addListener(Listener*)`. After the document, snapshot and status are up to date, each listener gets
`ChangeInfo { revision, cause (Command/Undo/Redo/Load/Host), mask }`; the mask (`ChangeName`, `ChangeSlots`, `ChangeKnobs`,
`ChangeMacros`, `ChangeSettings`, `ChangeBindings`, `ChangeStatus`, `ChangeMorphs`, `ChangeNodes`, `ChangeEffects`, `ChangeLayout`,
`ChangeDice`) says what to re-read. Listeners run on the message
thread. Calling `execute`/`undo`/`redo`/`load` from inside a notification returns `SQN-C018` and does nothing; queue it
(`beginGesture`/`endGesture` are ignored there).

## Rules for new commands

1. A value struct in `commands.h`, added to the `Command` variant, `changeMask`, and (if it is a continuous edit)
   `coalesceKey`.
2. A handler in `commands.cpp` that looks things up (returns a catalogued error), mutates, and sets `inverse`
   (and `resolved` if it allocates ids or normalises its input). Value and structure rules belong in
   `validateDocument`, which runs after every command, so the same rules cover `SetPatch`, `ReplaceSlots` and files.
3. New error IDs go into `errors_commands.json` with DE and EN texts and an example (`runCommandGen` in
   `error_catalog_test.cpp`); never renumber.
4. The random-sequence test in `commands_test.cpp` must produce the command (`randomCommand`).

## Parameter pool (package 6)

**Fast path.** With a `Synth` attached (`Session::setSynth`), a change that only touches knob or macro values, names or
ranges does **not** recompile: the session writes the 72 values into the Synth's lock-free live block (`Synth::setKnob`,
`setMacro`, atomics). The audio thread copies them at the start of every `process()` call (like the other settings),
so host automation is block-quantised. A `MidiEvent` of type `Knob`/`Macro` is the sample-accurate way (offline render,
later MCP); with it the output does not depend on how `process()` is split (tested). A knob never set reads the value
compiled into the patch. Without a Synth every change is still published (tests, dry runs). No smoothing in the engine:
a formula may use `smooth()`.

**Ranges.** `ParamDoc::min/max` (default 0..1, macros fixed 0..1). `value` and `def` always lie inside (else SQN-C011).
`SetParamRange` clamps value and default into the new range (or takes explicit ones; its inverse does). The host sees
0..1 and maps linearly (`paramFromNorm`/`paramToNorm`). `fromPatchDef` picks a round range that fits each number.

**Constants.** `makeFormulaEdit(doc, slot, text)` = `Batch{SetFormula, RebindConstants}` = one undo step. Rule of
`RebindConstants`: (1) literals with the same value keep their binding (longest common sequence, in order); (2) between
two such anchors, equally many old and new literals mean "number edited": the binding stays and the knob takes the new
number as value and default (range grows if needed; text = default value, PLAN); (3) anything else is lost: the binding
becomes dangling with ordinal `kDanglingOrdinal + id` (never deleted, never hits another literal). Above 1024 literals
only equal counts are matched by position. `boundConstantWarnings(doc, cmd)` lists, before the command, the bound
constants it would lose (SQN-C024); the plugin shows it for automated knobs.

**Host values.** `Session::executeFromHost` applies a `SetParam`/`SetSetting` the host moved, without history
(`Cause::Host`). Host parameter list and IDs: `core/include/sqn/host_params.h` (frozen, `core/tests/host_param_ids.txt`).

| ID | Meaning |
| --- | --- |
| C022 | range invalid (min not below max) |
| C023 | the range of a macro, morph position or the pad is fixed 0..1 |
| C024 | warning: a bound constant would be lost |
| C025 | a morph node or the pad reads a slot or node that does not exist |
| C026 | a morph node reads itself or a node with a higher number (or the pad) |
| C027 | a slot cannot be removed: a morph node or the pad reads it |
| C028 | not enough free knobs for a block |
| C029 | the patch holds a different version of the block |
| C030 | too many blocks in the patch |

## Canvas (package 8, `core/include/sqn/graph.h`)

The patch canvas keeps no state of its own: `buildGraph(doc)` derives nodes and cables from the document on every call, and every change of
a cable or a node is a command with undo. **Nodes:** the slots (by `SlotId`), the morph nodes that exist, the XY pad, the eight macros, the
output, and an effect node for each effect that a macro drives. **Cables** are what the patch reads: a formula reads `sN`, `mN`, `morphN`, `xy`, `xy_x`/`xy_y` (editable "Read" cable); an Osc slot's
`pitchSource`; a morph node's inputs A and B; the four corners of the pad; a Shaper's `x` (`ShaperInput`: from `xSourceSlot`, the
nearest Osc or Shaper below, also for a bypassed Shaper; not drawn twice if the formula reads that slot as `sN`; cannot be cut or spliced); derived cables (not editable on the canvas): a macro that drives a
knob a formula reads, the filter resonance or an effect control, what a morph control formula reads, and the output (the last Osc/Shaper slot as sound, Amp/Filter/Gate/Note-Index as
voice controls). A read to the right of the reader is a formula error and not drawn: there are no backward cables.

**Signal types** by the role of the source: Osc and Shaper audio, Pitch pitch, Amp/Filter/Gate/Note-Index and macros control; a morph node has
the type of its inputs. Colour is never the only sign (line style and port shape: audio solid/circle, pitch dashed/diamond, control dotted/square).

**What is possible** (`checkConnection`, the UI only asks it): only from an output to an input; a Read input takes anything with a smaller slot number
(a node counts at its "place", the largest slot number among its inputs), macros and the pad position from anywhere; a Note-Index slot reads only macros
and the pad position; the pitch input takes only Pitch slots to the left; a morph input or pad corner takes a slot or lower morph node of the same unit
(Osc and Shaper are one unit, Pitch, Amp and Filter one each; Gate and Note-Index never) and must not make a reader of the node read its own place
(forward rule). The pad accepts cables only once it has its four corners (set in the Morph tab).

**Cable to edit** (`connectCommand`, `disconnectCommand`; proposal, to be confirmed by Maxx 21.12.2026):

| Cable | Add | Remove |
| --- | --- | --- |
| Read | the formula gets ` + <name>` (an empty or `0` formula becomes `<name>`; with comparison or logic operators it is put in brackets first); `makeFormulaEdit`, so bound constants keep their binding | every read of the name goes: a plain `+ s2` term disappears, any other read becomes `0` so the formula stays valid |
| Pitch source | `SetSlotOption(PitchSource)` | the same with 0 |
| Morph input, pad corner | `SetMorph` / `SetXy` with the input replaced | refused: the node needs all inputs (replace the cable instead). Delete on a selected morph node removes it (`SetMorph`, present = false) |
| Derived | not possible | refused with the reason |
| Shaper input (`x`) | not possible | refused with the reason (`DisconnectIssue::ShaperInput`) |

**Delete a slot** (`planDeleteSlot`, `graph_delete.cpp`, the opposite of `planSplice`; rules: SPEC-oberflaeche section 6): returns one `Batch`
(formula edits, pitch sources, `SetMorph`, `SetXy`, then `RemoveSlot`) and a list of what was joined and cut, or why not (`NodeNeedsIt`,
`Refused` with the diagnostics when the patch would compile worse). `RemoveSlot` alone still refuses a slot that is read. `AddSlot`, `MoveSlot`
and `RemoveSlot` renumber `sN` in control formulas of morph nodes as well as in slot formulas.

**Node positions** (`SetNodePos`, `Document::canvas`, file field `layout`, SPEC-patchformat 3b): canvas units, one entry per node, `clear` removes it (the inverse of
the first move). A node without an entry sits at `defaultNodePos()`: slots left to right by number, a morph node or pad in a column of its own behind the slot it
reads last (the slots behind it move one column right), macros above, output right. The command has the mask `ChangeLayout`: nothing is compiled or published.
The canvas commits a drag as one command on mouse up (one undo step); a gesture merges repeated moves of one node (`coalesceKey`).

## Save and load (package 7)

`Session::save()` returns the document as `.sqnpatch` JSON, `Session::loadFromBytes(bytes, &warnings)` parses it strictly
(`parsePatch`, errors `SQN-F`/`SQN-C`, unknown fields are warnings `SQN-F015`) and then calls `load()`, so formulas are compiled
and published synchronously. Format: `docs/SPEC-patchformat-v1.0.md`. How the plugin uses it (`src/plugin/PluginProcessor.cpp`): `getStateInformation`
writes `saveState()` into the host block (`save()` plus the note that the guard is on); `setStateInformation` calls `loadState()` on the
message thread (empty block = keep the default patch); a failed load keeps the current patch and shows the error with its help page. The file dialog does the same
with file bytes. Presets: `presets/reference/*.sqnpatch` are exactly `serializePatch(fromPatchDef(...))` of the reference patches
(a test keeps them in sync); `core/tests/patch-archive/vN/` holds files that must load forever.

## Notes, and the dice (package 6)

* Names are not Unicode-normalised (accepted): control characters and invalid UTF-8 are rejected, nothing more.

**Dice** (`dice.h`, SPEC-wuerfel): a throw is one `SetPatch` (`diceCommand`), so it is one undo step. `SetDiceLocks` and `SetDiceInfo` set the locks and the
origin of the last throw (`Document::locks`, `Document::dice`, file fields `locks` and `dice`, SPEC-patchformat 6a). Their mask is `ChangeDice`: nothing is
compiled or published.

## The guard (SPEC-mcp 3.4)

`Document::ai` says which change of an AI a sound holds (null = none), with the parts the AI wrote. Like `source` it is bookkeeping: not saved in a
preset file, ignored by `operator==`, carried by every copy of the document and by the history steps. The session gives a
new mark to each change made with `setMcpMark(true)`. `guarded()` is true while there is a mark and `release()` has
not been called for it; the Synth is told before a changed patch is published. `saveState()` / `loadState()` (plug-in and
app state only) keep it.
A sound that replaces the current one but takes parts of it along (a new dice throw) gets its mark from
`aiAfterThrow()`.
`release()` also makes the sound the person's own: `personSound()` and `personPatchGain()` are what is heard then, and
proposals that were measured before expire (`releases()`).

**Turn a number into a knob** (`number_knob.h`): `planNumberKnob(doc, slot, n)` returns either a reason or one `Batch` (unbind and rebind the constant
bindings behind, `SetFormula`, `SetParamRange` with value and default, and, where SQN would otherwise choose differently, `SetSlotOption(Oversample)`,
`SetMorph`, `SetXy`). It compares the compiled programs before and after, so the sound is bit-identical by construction.
