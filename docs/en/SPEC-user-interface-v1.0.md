# Specification of the user interface v1.0 (Phase 2)

English translation of `docs/SPEC-oberflaeche-v1.0.md` as of commit aacec7b, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status:** Draft, review by Maxx pending.
**Applies to:** Plug-in (VST3, AU) and standalone app on macOS Apple Silicon. Windows stays a target but is deferred (19.12.2026).
**Sources:** `PLAN.md` (sections “Oberfläche: Patch-Canvas, Formeleditor, HiDPI”, “Bedienung für Einsteiger”, “Bedienung und Oberfläche”, “Dokumentation und Texte”, “Effekte und Standalone-App”, “Teststrategie und Abnahme”), `PLAN-phase2.md`, `UI-einfach.md` (state of Phase 1). Colours, fonts and shapes are in `SPEC-themes-v1.0.md`, not here.

This spec invents no product decisions. Where `PLAN.md` leaves something open, Maxx's ruling is in “Decisions”; the earlier proposals were approved on 20.12.2026.

The **column “Package”** names the work package from `PLAN-phase2.md` that implements the rule. Packages: 3 themes, 4 texts and language, 5 simple view, 6 formula editor, 7 curve display, 8 patch canvas, 9 window, 10 standalone app, 11 effects, 12 test window.

## 1. Basic rules for everything

| Rule | Why | Package |
| --- | --- | --- |
| No fixed colours, fonts or dimensions for the look in the code. Every component reads them from the current theme. | Otherwise a theme can never be switched completely, and every exception is a bug that you only find with the third theme. | 3 |
| Every text comes from the text table (German and English), never as `tr(de, en)` in the code. Texts from the error catalogue and from `functions.json` are not written a second time. | One source per text, so that interface, help and MCP do not contradict each other. | 4 |
| All views show the patch as the same graph. Every change runs as a command through `Session` (undo, redo, host gestures). | Simple view, slot list and canvas must never have different truths. One command path makes undo and MCP changes alike. | 5–8 |
| Terms as in the terminology table in `PLAN.md`. For the compute rate the interface says “Compute rate: fast/slow” (German “Rechenrate: schnell/langsam”), never “Takt”. | “Takt” is the German word for the musical bar; one word may only mean one thing. | 4 |
| Address the reader with “Du” in German; error messages in the order what, where, what to do, without blame. | Style rules from the review “Dokumentation und Texte”. | 4 |
| The window draws only while it is visible: 60 frames per second when focused, about 20 without focus, none at all when covered or minimised, and the audio thread then delivers no display data. **Changed (Maxx, 24.12.2026):** curves are drawn only as often as needed, not at a fixed 60 frames. | Drawing must not take computing time away from the sound, especially on the cheap notebook. | 7, 9 |
| All controls can be reached with Tab, have a visible focus frame, and arrow keys change knobs. Screen readers are not a goal of version 1. | Mouse only excludes people and makes testing harder. | 5, 9 |
| Tooltips: one sentence, about 80 characters at most, verb first, for knobs with unit and range. Everything a tooltip shows can also be read with the keyboard. | Not every host passes mouse movements through reliably. | 4, 5 |

## 2. Views and header

- **Simple (default):** preset choice, macros, sound knobs, effects, level meter, undo and redo. No formulas, no slots. At an empty start the template choice (section 3).
- **Expert:** slot list, formula editor with curve and function panel, knob list with macro connections. The canvas (section 6) is an extension of this view, not a third mode.
- **Header (always there):** name with the addition “formula synthesizer” (German “Formel-Synthesizer”), preset menu, undo and redo, view switch, theme choice, master knob, level meter with clip lamp, settings (language), **Panic** (see below). According to the review, CPU display, MIDI lamp and MCP indicator are planned but belong to later phases (MCP: Phase 4) and in Phase 2 only get space reserved in the header. **Changed (Maxx, 24.12.2026):** CPU display and MIDI lamp come later in the plug-in. **Changed (Maxx, 25.12.2026):** both are brought forward for the beta and are in the status line (section 15). **As built (state 29.12.2026):** since Phase 3 the preset menu is the preset browser: the preset name opens it, the arrows beside it load the previous and the next preset (`SPEC-preset-management-v0.1.md`, section 5). The header also has the button “Reference” (expert view only) and the zoom (section 8). The indicator of the AI access (MCP, Phase 4) is not in the header but in the status line (`SPEC-mcp-v0.1.md`).

**Panic (new, 21.12.2026; cause: the test person entered `1` as Amp, released notes never fall off and pile up).** Button “Panic” (German “Panik”) in the header, in the plug-in **and** the app, in the normal header with a label, in the compact one (below 960×600) as a symbol (filled rectangle, at least 18 points, a tooltip explains it). **Changed (Maxx, 24.12.2026):** the header shows the word “Panic” only from a width of 1200 points, below that the symbol (section 8). It acts on the audio thread without a lock (an atomic counter, never blocking, no memory allocation): all voices fade out in 2 ms (like CC 120), the sustain pedal goes up, held computer and on-screen keys of the app are released (so that nothing starts again), and the effect tails (chorus, delay, reverb) fade out linearly in about 30 ms and are then cleared. **Approved (Maxx, 21.12.2026):** Panic also clears the tails, unlike CC 120 (effects spec `SPEC-effects-v1.0.md`, section 5). **Reason:** whoever presses Panic wants silence; a reverb that rings on for 6 seconds would be a surprise. A remainder below −80 dB (the 5 Hz filter of the output stage, no reverb) still dies away over some 10 ms. Keyboard shortcut **only in the standalone app: Esc**, and only when no text field has the focus; in the plug-in there is no shortcut (the keys belong to the host). The button takes no keyboard focus (the space bar stays the hold pedal of the app).

**Hint about the cause (SQN-P040, a warning, not an error):** if the Amp formula reads nothing that changes after release (only numbers, constants, `note`, `vel`, `freq`, `sr`, `modwheel`, knobs and macros, no time, no `gate`, no `t_off`, no slots, no functions with memory), the status line shows in yellow “Amp does not fall after release: notes keep sounding for up to 30 s. Tip: multiply by gate or t_off.” with a help page. The check is deliberately cautious: an unknown name counts as “may fall”, there is no warning for factory presets and templates (tested).

**Why the switch Simple/Expert stays:** the beginner test (acceptance) measures the simple view. The expert view may show everything without making this test worse.

## 3. Simple view

| Topic | Rule | Why | Package |
| --- | --- | --- | --- |
| **Bind a macro by right-click** | A right-click on a knob opens a menu with “Connect to macro” → M1 to M8 and “Disconnect from macro”. The knob shows a ring with the range that the macro sweeps. The ring can be dragged. A list in “Knobs” shows all connections. Macros can be renamed per preset. | Binding macros to knobs is the most important operation of the simple view; without it the eight macros stay empty. | 5 |
| **Macro has priority over automation** | If a knob is bound to a macro, the macro controls it and the knob's own host automation is ignored. The row shows a hint (tooltip on the knob, ring and range display): “Automation paused while M1 controls this.” (Maxx, 20.12.2026). The hint is also visible as a small line under the band (Knobs and Effects tab); if host automation tries to move a bound knob, the status line reports “K1: automation paused while M1 controls this.” (at most every 2 s per knob; detected lock-free by a counter in the audio thread). Cause: hand test 3.4, 21.12.2026, the hint was only in the tooltip. | Otherwise you would not know why an automated movement does nothing. | 5, 6 |
| **Macro on effect knobs** (Maxx, 21.12.2026) | In the tab “Effects”, a right-click on one of the 19 knobs opens the same menu as in the tab “Knobs”: “Connect to macro” → M1 to M8 (with the name of the macro) and “Disconnect from macro” (in the app also “MIDI learn”). A bound effect knob shows the same as a bound pool knob: on the right “← Name (m1)” (without a name “← M1”), under the row the range bar with two handles and a mark for the macro position, the locked slider (for switches and choices the locked choice), the display of the value currently read and the hint “Automation paused while M1 controls this.”. A new connection sweeps the whole range of the knob, an existing one keeps its range when the macro is changed. A switch is off below 0.5 of the range and on from 0.5. The tab grows by the height of one bar per bound knob. No learn mode for effect knobs (the macro learn function stays with the pool knobs). See `SPEC-effects-v1.0.md`, section 9b. | The same operation, so that nothing has to be learned again; a macro should also move reverb, delay and chorus (“Raum”, shown as “Room”; “Weite”, shown as “Depth”). | 5 |
| **Start of the oscillation** (Maxx, 24.12.2026) | Choice **same / varying** in the tab “Sound” of the expert view, under Unison, with a tooltip that names the price. One undo step, no host parameter. **Not in the simple view:** at 800×500 there is no room there for another row. |
| **Macro on the filter resonance** (Maxx, 24.12.2026) | A right-click on **Resonance** opens “Connect to macro” → M1 to M8 and “Disconnect from macro”, in both views. Tab “Sound” (expert): like a bound effect knob, on the right “← Name (m1)” (without a name “← M1”), below it the range bar with two handles and mark, the locked slider and the hint “Your own value counts again once disconnected.”. Simple view: in place of the slider are “← M1” (the name in the tooltip) and the range bar; the mark shows the effective resonance. The filter curve shows the effective value. Dice: if the filter slot is not locked, the roll removes the binding; if it is locked, binding, macro name and value stay. “Mutate” leaves a bound resonance alone. | The same operation as with the effects; a rolled resonance would have no effect under a binding | 5 |
| **Log feel of the cutoff frequencies** (Maxx, 21.12.2026) | The sliders “Low cut” and “High cut” in the tab “Effects” run logarithmically (the same distance per octave), like the host knobs; the value stays in Hz. | Without it almost the whole travel would be in the high range. | 5 |
| **Macro learn mode** | Right-click on the macro (expert view), “Connect a knob (learn)”, then move the knob: the two are connected. The mode ends with Esc or with the same choice. There is no separate “Learn” button under the macro any more (Maxx, 27.12.2026). The learn mode comes in Phase 2. | Second way from the review; for some people more natural than a menu. | 5 |
| **Template choice at an empty start** | A new instance first shows a choice: the ten formula templates, a few instrument types, “Empty”. Every template sounds immediately. The plug-in never opens with a silent patch. A loaded host state skips the choice. | An empty or silent plug-in looks broken. | 5 |
| **Slot on/off (bypass)** | In the header of each slot, to the right of the status dot, a switch (on/off symbol, at least 26 × 26, so more than 18 pt; also at 800 × 500). Off: the formula stays, the slot acts as if it were not there (neutral values: SPEC-formula-language-v1.0.md, “Slot off (bypass)”); header, formula and curve are dimmed (opacity 55 %), the switch and the row buttons stay fully readable. The state is also in the shape (ring with a dash = on, ring with a cross bar = off), not only in the brightness. The tooltip names the state and what a click does. A click is one undo step. In the canvas a switched-off node is drawn dimmed, its cables stay. The same switch is the host parameter “Slot n On” (by position). **Decided (Maxx, 21.12.2026):** switch, dimmed display, host parameter. *Approved (Maxx, 21.12.2026): opacity 55 % in the slot panel, 45 % in the canvas, place to the right of the status dot.* | Muting a slot as a trial without losing the formula is the most frequent action when building a sound. The dimming shows at a glance what is not sounding. | 2 |
| **Status display per slot** | A small dot per slot: green (fine), yellow (warning, sound runs), red (error, the last valid sound keeps running). A click shows the message in simple words with error ID and “Help”. The compute rate of the slot (fast/slow) is in the expert header of the slot, with the reason if it was raised. Colour is never used alone: dot, check mark (✓), triangle (!) and cross (✕) additionally distinguish the states. | Warnings from the math rules need a place, otherwise they stay invisible; colour alone is not enough with red-green weakness. | 5 |
| **Undo and redo** | Two buttons in the header, grey when there is nothing to do. Keys (Cmd/Ctrl+Z, Shift+Cmd/Ctrl+Z, Cmd/Ctrl+Y) only work in the plug-in window that has the focus. A burst of typing in the formula field is one step. A preset change and “Load patch” are one step. The help says that the history is per plug-in instance and not the host's. | Hosts often catch keys; buttons always work. | 5 |
| **When a change sounds** | A valid formula is applied after 400 ms without typing (display “applied”). Errors appear only after about 800 ms; before that only a neutral mark. Until then the last valid sound plays. | Unfinished text should not sound, and red errors while typing put beginners off. Implemented in package 4 (`SlotRow::kCommitPauseMs` and `kErrorDelayMs` in `src/plugin/SlotPanel.h`); the status line also shows nothing red during the wait. | 5, 6 |
| **One truth for constants** | The number in the text is the default value, the knob the current value, the curve handle moves the knob. If the knob differs, a dot stands beside the number; “apply value to formula” makes the text match. If you change the number in the text, the knob jumps to the new default. | Otherwise you do not know what is saved. | 5, 6, 7 |

## 4. Formula editor

All function, input, knob and constant data come from `core/reference/functions.json` (kinds `function`, `stateful`, `input`, `constant`, groups and roles there). The editor contains not a single function name and no descriptive text that does not come from this file. **Why:** one source for reference, tooltips, editor and MCP.

| Part | Rule | Package |
| --- | --- | --- |
| **Syntax colours** | An own colour per kind: function, stateful operator (`stateful`), input (`freq`, `s1` …), knob (`k1`–`k64`, `m1`–`m8`), constant, number, operator and bracket, comment. The colours are theme tokens (`syntax*`). Error position: red underline plus a symbol in the margin, not colour alone. | 3, 6 |
| **Completion** | After two letters a list appears of the matching functions, inputs, knobs and constants, **filtered by the role of the slot** (Note-Index without `freq` and `s1`–`s8`). Each line shows the one-liner from the reference. Arrow keys choose, Tab or Enter takes it and sets the brackets for functions, Esc closes. The list does not open in comments and not in the middle of numbers. | 6 |
| **Argument hint** | Inside an open bracket stands the signature (`sig` from the reference), e.g. `clamp(x, lo, hi)`, the argument due in bold. With nested brackets the innermost open one counts. | 6 |
| **Help on hover** | A function name shows signature, unit and one-liner after a short delay. **Cmd-click** (Windows: Ctrl-click) opens the help page of the function in the help layer in the window (for `k1`, `m1`, `s2` and so on it jumps instead, see “Jumping” below). Without a mouse: cursor on the name, the shortcut (F1) shows the same. | 6 |
| **Panel “Functions”** | Search field, list sorted by role and group. A click inserts at the caret, hovering shows the same line as the completion. Functions that do not apply to the role of the slot are greyed out with a reason. | 6 |
| **Implementation package 6** | Deviations and interpretation: (1) version 1 of the language has no comments; the colour `syntaxComment` stays for later, and there is no special rule “not in comments”. (2) The argument hint takes the innermost open bracket that belongs to a function; plain grouping brackets are skipped, so that `clamp(x * (1 + ` still shows `clamp`. (3) F1 opens the help page of the name at the caret (or of the call it stands in); whether the shortcut arrives in the host is shown by the Live test. (4) The completion offers `s1` to `s<n-1>` only for slots below, `k1`–`k64`, `m1`–`m8`, `morph1`–`morph4` one by one. (5) The panel “Functions” is a fourth tab to the right of “Sound”, “Knobs” and “Morph”. Recorded so that the spec describes the code. | 6 |
| **Errors** | As in Phase 1: plain text from the error catalogue, position as underline and “at character N”, error ID, button “Help”. | 6 |

### Legend on the slot (21.12.2026)

Every slot has in its header a switch “Legend” (at least 18 points high, in the compact layout too). It shows or hides a small panel under the formula for the **current role** of the slot. The panel follows a change of role immediately. Wishes of the test person (no synthesizer knowledge, likes math): they should see at every slot what the formula may read and what its value means, without opening the reference.

| Part | Rule | Why |
| --- | --- | --- |
| **Inputs** | One line per input that the role may read: name, one-liner, unit in square brackets (everything from `functions.json`, kinds `input`, column `roles`). `k1`–`k64` and `m1`–`m8` one line each. `s1` to `s(n−1)`: one line per slot **before** it with role, name and unit of its output; at the first slot and at the Note-Index slot (runs before all others) it says “none” with the reason. `morph1`–`morph4` and `xy` appear only if the node exists and its inputs are below this slot (the same rule as for the cables, `SQN-P037`). | The list is exactly what the checker allows: the same source as completion and reference |
| **Output** | Name of the role, unit and value range in bold, below it the text on what the value does and how it is limited. The texts are under `role_outputs` in `functions.json` (German and English); the catalogue and the reference page `reference/roles.md` are generated from them too. None of this is in the UI code | One source for reference, tooltips, editor and MCP |
| **Click on a name** | Writes the name into the formula at the cursor, like typing (one undo level after the typing pause). `k1–k64` inserts `k1`, `m1–m8` inserts `m1` | Fewer typing errors, and the test person learns the names |
| **Height** | The panel wraps lines and makes the slot row correspondingly higher; the list scrolls. Checked at 960×600 and 800×500, 100 % zoom, German and English | Nothing cut off |
| **Default** | Hidden. Gear menu “Always show legends” (stored in `settings.xml`, key `slot_legends`) sets the default for all slots and lifts earlier single choices. The switch on the slot then only applies to this session | **Approved (Maxx, 21.12.2026)** |
| **Further open points** | (1) Two columns in a wide window instead of one long list. (2) Constants (`pi`, `tau`, `phi`, `e`) are not in the panel, only in the reference. (3) The name of the role in the output uses the name from the role menu | **Approved (Maxx, 21.12.2026)** |

## 5. Curve display per role

| Role | Shows | Unit of the axes |
| --- | --- | --- |
| Osc | one period of the waveform | turns (0–1) horizontally, level vertically |
| Pitch | course over the beat time | semitones vertically |
| Amp | course over the beat time | linear vertically |
| Filter, Shaper | transfer curve or effect on an example wave | linear |
| Gate | pulses | on/off |
| Note-Index | steps | step number |

The beat time is the time since the note began in beats, not “Takt” (the German word for bar). **Why per role:** there is no “the curve of the formula”; an oscillator is one period, an envelope runs over time.

- **Handles:** a constant that is a knob in the pool and can be assigned to a curve position gets a handle. Dragging moves the **knob**, not the text (section 3, “One truth”). While dragging it is a host gesture. Handle size: at least 12 logical points of hit area. **Dragging without jumps (26.12.2026):** if the mouse is beside the path that the handle takes over the knob range, the value follows the mouse in the direction of the path (dragging left at the very bottom steadily increases the release value); it does not jump to a distant place of the path unless the mouse is exactly on it. If the place itself jumps back and forth (for instance with the rate of an LFO), the handle works like a knob: up or right is more, the curve width is the whole range. **Stretched mouse travel (Maxx, 26.12.2026):** where the handle barely moves although the value keeps running (release from 20 to 100), the mouse gets more travel: the whole knob range needs at least three tenths of the curve width. The handle lags behind the mouse there. In slow movement the value changes per mouse step (half a percent of the curve width) by at most 5 % of the range.
- **Data:** from the audio thread through a lock-free queue, drawn at about 60 frames per second (section 1). No handle changes the audio thread directly. **Changed (Maxx, 24.12.2026):** only as often as needed, not a fixed 60.
- **Labels:** slot, role and unit are in the curve (“S2 · y(t)” as in the mockup).
- **Size in the slot:** formula field on the left, curve on the right, both 120 points high (previously 84). The curve is **half the row width** (row minus 16 points of margin), at least 150, at most 460 points (previously two fifths, 150 to 250); the formula field gets the rest less 6 points of gap. Long formulas wrap and scroll in the field; error mark and hover stay. At 800×500 the curve shrinks with the row, the row stays left of the scroll bar. **Decided (Maxx, 22.12.2026):** bigger curve, narrower formula field. **Why:** the envelope handles can be set more precisely in a bigger curve; the formula is usually short and needs the width less. Result (row 800×500 / 960×600 / 1400×900 measured in the test `slotBlockSizeTests`).

**Implementation package 7:** approved (Maxx, 20.12.2026). The live mark of the running voice came later (see below). (1) **Data:** the curve is computed on the message thread from the compiled formula (own evaluator, same bytecode and own math library), not from the audio thread. A preview depends only on the patch; so there is neither queue nor lock, and the audio thread stays untouched. A live mark of the running voice would need the queue and is not part of this package. (2) **Frames:** only what is visible is drawn (JUCE collects repaints into at most one frame per screen refresh, about 60 per second); a covered curve neither computes nor draws. (3) **Example note:** A4, 120 BPM, key held for three beats, then released; the time axis shows four beats. (4) **Filter:** frequency response in dB over Hz (logarithmic) for the cutoff formula at note start, a line at the example tone A4, faint line = one beat later. dB instead of “linear” because the resonance peak is otherwise not readable. (5) **Handles:** every knob that the formula reads and that moves the curve gets a handle at the place where the curve reacts most strongly (filter: one handle on the cutoff). If the knob is bound to a macro, the macro has priority: the handle is hollow, moves nothing and says why in the tooltip. A double-click sets the default value. (6) There is no delay memory in the preview (a `delay` returns 0); morph outputs are 0.

**Live markers, state until 21.12.2026 (decision Maxx: animate the curves); the time curves are replaced by the live recording below, Osc/Shaper/Filter glow, switch and polyphony still apply.** (1) **Time curves** (Pitch, Amp, Gate, Note-Index): a glowing dot with a short tail (8 points, 30 ms apart) runs along at the real place of the voice. While held it stops at beat 3 (there the release of the example curve begins), after note-off it moves into the release part. The y of the dot is the curve value at this place from the data the display already has; the audio thread computes nothing. (2) **Curves over a period or a level** (Osc, Shaper): no dot, the whole curve glows while a voice sounds, brightness following the Amp level of the loudest voice. (3) **Several voices:** one dot per sounding voice, at most 4, the newest brightest; unison voices of one note count as one. Voices that are just fading out because of voice stealing are missing. (4) Colours and glow only from theme tokens; glow “Off” gives a plain dot without halo. (5) Switch in the gear menu “Animate curves”, default on, global in `settings.xml` (`animateCurves`). (6) **Data path:** per `process()` call the audio thread writes for each voice the time since note-on, since note-off, Amp level, gate, note and start counter into a fixed buffer without a lock (`core/include/sqn/live.h`, one writer, the reader retries on overlap). The UI thread reads at 30 Hz, only while the curve is visible and the switch is on; only the curve is redrawn.

**Live recording (decision Maxx 21.12.2026, “way A”: preview and recording at once).** For the time curves (Pitch, Amp, Gate, Note-Index) this replaces the dot that followed the preview. The old dot stopped at beat 3 even if the key was held longer, and a voice that ends earlier was not visible. (1) **Preview:** stays fully visible as before, the whole formula over the time axis, computed from the formula (data path unchanged, message thread). (2) **Live line (ECG):** while a voice sounds, a second line in the theme colour “accent” draws the **real** value of this slot of the newest voice: from note-on at the left, to the right in real time, with the glowing dot at the tip. At the right edge it scrolls like an ECG (window = length of the axis), the preview stays still. Gate is limited to 0 to 1 and Note-Index is drawn rounded to whole numbers (as the engine takes them), Amp and Pitch raw. (3) **Further voices** (up to 3): only dots at their real value and real time, the newest brightest. (4) **End:** when the voice ends (silence after the release, 30 s after the release or the end of a voice-stealing fade), the line stays, and at that place stands a small mark “End”. The finished line stays dimmed until the next note or two seconds. (5) **Note-off mark:** the dashed line with a handle at the top shows where the preview releases the key (default beat 3). It can be dragged along the time axis (quarter beats, 0.25 to 16 beats); the axis is hold time plus 1 beat of release room long and grows with it. While dragging, the axis stands still, the preview is recomputed at every movement. A double-click on the mark resets to 3 beats. The hold time is **one** global setting for all curves (`settings.xml`, `curveHoldBeats`). (6) **Data path:** `LiveVoice` additionally carries for each slot the output value at the **last sample** of the `process()` call (8 values, `slot[]`; slots that sleep or are only read by a morph node keep their last value), and `LiveState` carries a small list “voice ended” (voice id and time since note-on, the last 8, newest first, plus a total counter). Still one writer, without lock, without memory allocation (`core/include/sqn/live.h`); the sound does not change. The UI thread reads at 30 Hz (60 Hz while a voice sounds) into a fixed ring per curve (1024 points), only while the curve is visible and “Animate curves” is on; when off, the line is gone and the timer stopped. (7) **Tooltips** explain preview and live line, the mark has its own tooltip. (8) Colours only from theme tokens (line `accent`, note-off mark `warn`), glow according to the glow setting.

*Approved (Maxx, 21.12.2026):* (a) The hold time applies **globally** to all curves (not per slot). (b) Largest hold time 16 beats, smallest 0.25, grid quarter beat. (c) ECG window = length of the axis (hold time + 1 beat). (d) Value = **last sample** of the block, not the mean (the mean lags half a block). (e) The finished line stays for two seconds. (f) The time of the live line runs in seconds and is converted into beats with 120 BPM like the preview (at a different host tempo the two diverge).

**Dim the preview while the live line is visible.** *Decided (Maxx, 22.12.2026):* while a time curve shows a live line (ECG) (voice sounds or the finished line is still there), the computed preview (line, halo, ghost line) is strongly dimmed so that the live line stands out. When the live line ends (voice ended and hold time of the finished line over), the preview returns to normal. Handles, note-off mark, axes and the live line itself stay unchanged (handles are fully visible and draggable). With “Animate curves” off there is no live line, so no dimming either. The preview is dimmed to **25 % opacity** and fades out and back in over **150 ms** (*proposal*, values still to be confirmed). Fading back begins only when no live line is left, so that notes played in quick succession do not flicker. Only a UI timer, no work in the audio thread; colours only from theme tokens.

*Approved (Maxx, 21.12.2026):* (a) **Filter:** the filter curve has frequency on the x axis, not time; a running dot would be misleading. It therefore glows as a whole like Osc and Shaper (in the decision the filter was listed with the time curves). (b) **Shaper dot at the input level x** is dropped: the input is only in the voice buffer and could only be had with extra copying in the audio thread; there is only the glow. (c) **Time axis:** the curve shows 4 beats at 120 BPM; the dot runs in real seconds (2 beats per second), not at the host tempo. A voice held longer than 1.5 s stands at beat 3; an early release jumps to beat 3. (d) **Glow without glow:** with glow “Off” the curve only gets brighter when sounding (no halo). (e) The tooltip of the curve names the live mark when the animation is on.

Package: 7.

## 6. Patch canvas, stages a to c

Decision 20.12.2026: in Phase 2 only a to c. Auto layout (“Arrange”), mini curve in the node, dragging a node onto a cable and the right-click menu have been there since 25.12.2026 (below); the block library has been there since Phase 3 (section 12). **Why:** the canvas is the largest single item; the stages keep the gate reachable.

| Stage | Content | Package |
| --- | --- | --- |
| **a) Show the graph** | Nodes for all slots, cables for every chaining. Nodes stand from left to right in the order of the slot number. The node shows number, role, name, status dot and the inputs/outputs. A double-click opens the formula editor of the slot. The canvas reads the same graph as the slot list. | 8 |
| **b) Cables with type check** | Cables are dragged from output to input. While dragging only matching inputs light up. Forward only: when dragging from slot m, the inputs of all slots with number m or smaller are greyed out, a hint names the reason (“A slot reads only slots with a smaller number.”). A wrong connection is impossible, not just forbidden. Remove a cable: select it, Delete or Backspace. Everything is one undo step. | 8 |
| **c) Drag nodes, zoom, pan** | Nodes can be moved freely; the slot number stays visible, and the left-to-right order is a hint, not a constraint. The position is saved in the patch. Two-finger scrolling pans, pinching or Cmd/Ctrl plus wheel zooms, space plus drag pans. Buttons “Show all” and “Zoom to selection”. Nothing requires the middle mouse button. | 8 |

**Signal dots: rule (Maxx, 23.12.2026):** “Only let canvas dots move when something sounds. And only where there really is a signal flow.” The dots of a cable move when all of the following holds, otherwise they stand still at fixed places (the cable looks as before, only at rest). (1) **Something sounds:** at least one voice, release included. (2) **The source delivers something:** a slot delivers if its output in a voice is above the threshold in magnitude. A switched-off slot is not a source of its own; only a switched-off shaper passes the audio before it through, then its cable shows that audio. A morph node or the pad delivers if an input with a weight above 0 delivers (position 0 = only A, 1 = only B, the corners of the pad likewise); an input with weight 0 has no flow. Macro, pad position and the cables to the position input of a morph node are control values that are read: they move even at value 0 (a connected macro then sets the minimum of the knob). The same applies to switched-on slots with role Pitch, Filter and Note-Index: there too 0 is a setting (filter 0 = cutoff at the played note). (3) **The target takes part:** a path leads from it to the output (also via `x` of a shaper), not through a switched-off slot that ignores the input. The cable from the sound into the output moves only while the level (Amp) of a voice is above the threshold and a switched-on gate is open. **Values (approved by Maxx on 23.12.2026):** threshold 0.0001 (−80 dB) for slot outputs and level; a value stays valid for another 150 ms, so that the zero crossings of an oscillator do not flicker (the dots run on for the same time when the host no longer lets the plug-in compute). **Limits:** the weights come from the positions in the patch (which follow host automation); if a morph node has a control formula, it is **not** evaluated for this; then both inputs count as taking part. A slot that only a morph node or the pad reads is not reported by the engine (`live.h`); an Osc or Shaper there counts as delivering while it is switched on. With “Animate curves” off the dots always stand still; themes without `signalDots` have none.

**Implementation package 8 (21.12.2026, stages a to c):** (1) **Place:** own tab “Canvas”; it takes the whole width and replaces the slot list while open (the tab bar stays, to get back). A double-click on a slot switches to the slot list and puts the cursor into its formula. (2) **Nodes:** the slots, the existing morph nodes, the XY pad, the eight macros and the output. **Cables** are what the patch really reads: `sN`, `mN`, `morphN`, `xy`, `xy_x`/`xy_y` in a formula, the pitch source of an Osc, the inputs of a morph node and the corners of the pad, plus (since 25.12.2026) the `x` of a shaper (below); derived (not changeable in the canvas) are macro → knob → formula, what a control formula reads, and the cables to the output. (3) **Dragging:** only from an output (right) to an input (left). Matching inputs light up, the others turn grey, the reason is shown below; dropping onto a grey input does nothing. Rules: forward only, pitch input only Pitch slots, morph node and pad only the same unit, Note-Index reads only macros and the pad position, the pad first needs all four corners (tab “Morph”). (4) **Cables and formula editing** (approved (Maxx, 21.12.2026)): a new read cable appends ` + sN` to the formula of the target (an empty or `0` formula becomes `sN`); Delete on a cable takes the term out, or the number becomes `0` if the read is in the middle of an expression, so that the formula stays valid; an input of a morph node or pad corner is replaced, not disconnected (Delete on the node deletes a morph node). Everything is one undo step. (5) **View:** two-finger scrolling pans, Cmd/Ctrl + wheel and pinching zoom (0.35 to 2.5, the point under the pointer stays), space + drag and dragging on the empty area pan; “Show all” and “Zoom to selection” in the header of the canvas. Zoom and section do not belong to the patch. (6) **Timer:** the signal dots (theme `signalDots`) are only served while the canvas is visible and “Animate curves” is on; when they move is described under “Signal dots”. (7) The position is in the patch (`SPEC-patch-format-v1.0.md` 3b), a drag is one undo step.

**Knobs in the canvas (Maxx, 28.12.2026):** a click on a node shows its controls on the node, the same controls as in the tabs: slot (formula, curve, the knobs of this formula, for the filter type and resonance), macro, morph node, XY pad, effect, output (voices, unison, limiter, scale). A double-click jumps to them in their tab. A click beside it or Esc closes. Every effect that is on has a node, even without a macro; its Dry/Wet value is then shown there.

**Cables of the settings and cable routing (25.12.2026):** (1) If a macro turns the **filter resonance**, the filter slot has an input **Reso** and the cable leads there. If it turns **effect knobs**, for each affected effect a node **Chorus**, **Delay** or **Reverb** stands behind the output, with one input per bound knob, labelled as in the tab “Effects”. The cables are derived: display only (control style), the tooltip names the target. The effect nodes stand by themselves, cannot be dragged and are not in the patch file. If the effect is off, no dots move on its cables (except to the on switch). (2) **Cable routing:** a cable stays the usual curve as long as nothing is in the way. Otherwise it runs in free lanes at right angles with rounded corners around the nodes, if possible without occupying the lane of another signal. The routing is purely computational (`graph_route.cpp`), integer and the same on Mac and Windows; a test over all factory presets and templates requires that no cable runs through a node. While a node is dragged, its cables follow as curves.

**Arrange (wish of Maxx, 25.12.2026):** button “Arrange” in the header of the canvas (also in the right-click menu; there is no key of its own). A click is **one** undo step and changes only positions: sound, slot numbers and order stay, the file format too. It never runs by itself. Rules: columns follow the signal and the slot numbers (never a backward cable; slots that do not read each other may stand one below the other), the order within a column follows the neighbours (few crossings, short cables), macros stand left of what they turn, unconnected ones at the bottom. SQN tries several variants: first, no overlaps and backward cables count, and not more crossings than in the basic arrangement, then a variant that fits completely into the picture (zoom at least 0.55), then the largest display (up to zoom 1.25). The basic arrangement is one of the variants. “Show all” and “Zoom to selection” never shrink below 0.55, so that the text stays readable; what then does not fit is outside and is panned to. Afterwards “Show all”. The same input and the same window size give the same result on Mac and Windows (`graph_arrange.cpp`, integer); pressing twice changes nothing.

**Cable to the `x` of a shaper (25.12.2026):** if the effective formula of a shaper reads `x`, a cable leads from the nearest Osc or Shaper slot below (the same rule as in the engine, `SPEC-formula-language-v1.0.md` “Variables”) into its formula input. A switched-off shaper passes `x` on, so it too has the cable. If the formula additionally reads the same slot as `sN`, there is still **one** cable (the normal one). The `x` cable looks like an audio cable but cannot be removed and takes no node: where `x` comes from is decided by the slot number. Menu, Delete and dragging say so. **Why:** without a cable a sounding path looked broken.

**Mini curve in the slot node (approved by Maxx on 25.12.2026):** below the ports each slot node shows the small shape of its preview curve, from the same data as the curve in the slot list (`curves.h`, no second computation). Colour and line style as for the cables: audio solid, pitch dashed, control dotted; Gate and Note-Index as steps; a substitute picture (formula error) paler. No axes, no handles, no running dots. Below 60 % zoom it is left out. The slot node is 22 higher for this; the ports stay where they were. **Old arrangements:** if another node stands right below a saved position, this node stays small and without a curve instead of covering something. “Arrange” always computes with the tall nodes. Only what is visible is computed, and only again when formulas or values change.

**Drag a node onto a cable (approved by Maxx on 25.12.2026):** if you drag a slot node so that a cable runs through its middle (inner half), the cable lights up and the line under the canvas says what happens on release. Releasing switches it in between (A → B becomes A → N → B); position and cables together are **one** undo step. Rule:
1. **N takes A:** if N does not do this yet (it does not read A, and it is not a shaper whose `x` is A), its formula gets `+ A`, as when dragging a cable by hand.
2. **B takes N instead of A:** in the formula of B **every** place where A stands is replaced (`s1 * 0.5 + s1` becomes `s2 * 0.5 + s2`): the one cable stands for all places. The message names B, old, new and the number of places. For the pitch input and the inputs of morph nodes and pad the choice is switched over.
3. **Forbidden** is the same as when dragging cables (forward only, matching type and unit). In addition: B already reads N, as `sN` or as `x` (a sum that nobody wanted would arise), the `x` cable of a shaper (an Osc or Shaper with a number in between would already be `x` itself; another slot cannot become `x`), and cables that only show something (macro on the knob, resonance, effects, output). Then the cable lights up dashed in the error colour, the line names the reason, and the node is only moved.
4. If N takes the signal as `x`, its formula gets nothing added; the cable A → N is then its `x` cable, and the message says so.
5. Without a cable under the middle the node is only moved as before.

**Right-click menu (approved by Maxx on 25.12.2026):** right-click, or **Shift+F10** for the selected one. Only functions that already exist: slot node: open formula, switch slot off and on, delete slot (with reconnecting, see “Delete slot”), disconnect incoming cable, zoom to selection; morph node: delete; cable and port: disconnect; empty area: add slot here. Always there: Arrange, Show all. An entry that does not work is grey, and below it stands the reason. There is no copying and pasting of slots, so no entry for it either.

**Delete slot (approved by Maxx on 25.12.2026):** “Delete slot” in the menu and **Delete**/Backspace on a selected slot node do the same: the opposite of “Drag a node onto a cable”. A → N → B becomes A → B. Everything is **one** undo step, the line under the canvas says what was connected and what was cut.
1. **What is A?** A source of the same signal type as the output of N that N takes. If there are several, in this order: (a) the name that stands at the very end of the formula as its own summand (`... + s1`; that is how a cable writes) or is the formula alone; (b) for a shaper its `x`; (c) the slot, morph node or pad named last in the formula. Macros and the pad position count only under (a): otherwise they are settings, not a signal.
2. **B takes A instead of N**, at every place, if that works under the cable rules. Otherwise the place is cut as with “Disconnect cable” (a summand disappears, otherwise `0`). This also applies if B already reads A: otherwise A would be there twice and therefore louder. Pitch input: A, if it is a Pitch slot, otherwise the played note again.
3. **The `x` of a shaper** that N was does not silently slide to the next slot below: it becomes A, or it is cut (`0`). A switched-off shaper has no formula that could be changed; the line says what it now passes through.
4. **Switched-off N:** the sound stays the same. A shaper passes `x` on (A is `x`), Amp and Gate leave `1`, the others `0`.
5. **Morph nodes and pad** need all inputs. The input becomes A (a slot or morph node of the same unit), otherwise **nothing is deleted** and the message names the node. A control formula is treated like a formula; if only `0` remains, the knob counts again. The slot numbers in control formulas move along (also when moving and inserting).
6. **Nothing is deleted** if the patch would then run worse, for example without an Osc slot, or if an Amp would never fall off again because of the cut (`exp(-s2)` would hold the note at full volume for up to 30 s; an Amp that only goes silent is no obstacle). If N was the audible (last Osc or Shaper) slot and the sound now does not come from A, the line says where it comes from.
7. **Limit:** whoever drags a node onto a cable and then deletes it has the old formulas again if the node had previously taken no other signal of the same kind, or if A was newly added when switching in.

**Places:** whoever has already moved or arranged nodes in the canvas keeps all other nodes where they were. Otherwise the nodes at their default places move up by themselves.

The **X** button in the slot list stays as before: it refuses while someone reads the slot.

**Signal types** (audio, pitch, control) never differ by colour alone:

| Signal type | Line style | Port shape |
| --- | --- | --- |
| Audio | solid | circle |
| Pitch | dashed | diamond |
| Control | dotted | square |

**Why:** about every twelfth man has a red-green weakness; glow effects make colours hard to tell apart. The mockups already show dashed lines.

## 7. Knobs

| Gesture | Effect |
| --- | --- |
| Drag | Change the value: rotary knobs vertically, sliders horizontally; while dragging the value is shown large beside the knob. One drag is one undo step and one host gesture |
| Shift while dragging | fine (one tenth). Applies to every rotary knob and slider, the XY dot, the ends of the macro bar, the handles and the release mark of the curves. Pressing or releasing Shift in the middle of a drag does not make the value jump; a Shift-click on the track of a slider does not jump (Maxx, 24.12.2026) |
| Double-click | ~~type in a value~~ default value; values are typed into the number field (Maxx, 24.12.2026) |
| Alt/Opt plus click | back to the default value |
| Mouse wheel | alone it scrolls the view; with Cmd/Ctrl it changes the value, with Shift fine. A turn or swipe gesture on a knob is **one** undo step and one host gesture (25.12.2026): it ends after 400 ms without a notch step, at the next other knob or command, when focus or mouse pointer leave the knob, at undo, redo, save, load and on closing. Held arrow keys likewise. The momentum of the trackpad (after lifting the fingers) changes nothing, it only scrolls. The tempo knob of the app (not in a scrolling area) reacts even without a key |
| Arrow keys (with focus) | change the value |
| Shift with arrow keys | fine (one tenth of the arrow step) |
| Right-click | menu: connect macro, MIDI learn (standalone, section 10), default value |

Stepped knobs always stay on their steps (the release mark on quarter beats).

**Why:** without fixed rules every knob behaves differently. The mouse wheel only with a key, so that scrolling in panels does not change knobs (Phase 1 leftover: combo boxes without mouse wheel, package 13). Every knob drag is a host gesture (`beginEdit`/`endEdit`), so that automation records losslessly. Packages: 5, 9.

### Names and IDs of knobs and macros (26.12.2026)

**Approved by Maxx, 26.12.2026.** Decided: formulas always contain the ID (`k1`, `m1`), the own name is only an alias. Formula language, patch format and host parameter IDs stay as they are.

| Place | Rule |
| --- | --- |
| Knob, macro (tabs “Knobs”, “Sound”, simple view) | Renamed: “Cutoff (k1)”, the ID smaller and pale. When space gets tight the name is shortened, never the ID. In the tab “Knobs” the name column of all rows widens if needed. Without an own name as before just “k1” or “M1”; a name that only repeats the ID does not count. A double-click changes only the alias |
| Tooltip of name and knob | names both for renamed ones |
| Canvas, macro node | name (shortened), below it “(m1)” |
| Messages (learn mode, paused automation, “number to knob”, curve handles) | “Cutoff (k1)” |
| Mouse on `k1`/`m1` in a formula | The help names name and value first (as the knob shows it); the visible knob is highlighted. Nothing scrolls or jumps |
| Completion | The beginning of the alias or of a word in it finds the knob (case-insensitive), shown as “k1 … Cutoff”, inserted is `k1`. Real names come first. Only used knobs, all macros |

**One spelling everywhere:** menus, range display (“← Brightness (m1)”), hints (“Automation paused while Brightness (m1) controls this.”), tooltips and status messages also call a named macro “Brightness (m1)”, never “M1 Brightness” any more. A macro without an own name is called “M1”. When space gets tight the name is shortened, never the ID. The narrow row of the simple view shows only “← M1” as before, the tooltip names both. Unchanged: host parameter names, MCP and diagnostics, morph and XY.

**Why:** whoever renames `k1` to “Cutoff” must see on screen that both are the same.

### Jumping between things that belong together (26.12.2026)

**Approved by Maxx, 26.12.2026.** Wanted: from the formula to the knob, from the macro to its knobs and so on.

| From | Gesture | Target |
| --- | --- | --- |
| Formula: `k1`, `m1`, `s2`, `morph1`, `xy_x`, `xy_y` | Cmd-click (Windows: Ctrl-click); right-click or Shift+F10 → “Go to k1” | knob, macro, formula of the slot, morph position, XY pad. All other names open their help as before; the help page of `k`, `m`, `s` is opened by F1 or the reference |
| Knob | right-click → “Go to” | every formula that reads it (also a number knob), and the macro that controls it |
| Macro (also macro node in the canvas) | right-click → “Go to” | formulas, knobs, effect knobs, resonance |
| Effect knob, resonance with macro | right-click → “Go to” | the macro |

Without a relation the entry is greyed out. The uses come from the words of the formula, not from a text search (`k1` is not `k10`).

**Arriving** is the same everywhere: open the view or tab (stay in the simple view if the target is there), scroll to it, give keyboard focus and mark it for about a second with a calm frame in the accent colour. A jump changes no value and nothing in undo; typed text is applied as after the typing pause.

**Open:** no shortcut of its own (whether Live or Logic lets one through has not been checked), no “back”.

## 8. Window

| Topic | Rule | Why | Package |
| --- | --- | --- | --- |
| Size | Default 960×600 logical points, minimum 800×500, freely resizable. On opening the size is limited to the monitor. | A cheap notebook has little room (about 1093×614 usable at 1366×768 and 125 %). | 9 |
| Compact layout | Below 960×600 (width or height) the layout changes: right column as tabs instead of side by side, header without labels (only symbols with tooltip), slot list in one column. The simple view is fully usable at the minimum 800×500; the expert view may scroll there. The switch has 20 points of hysteresis against flickering. | No control may lie outside. | 9 |
| HiDPI | 100, 150 and 200 percent: lines, curves, glow and text stay sharp, line widths from the theme tokens are logical points. In addition there is a zoom function in the header (75–200 %, stored globally). | Gate criterion. The mockups show “150 %” and “HiDPI” in the header. | 9 |
| Monitor change | If the window is dragged to a monitor with a different scaling (or the scaling is changed), glow caches, fonts and bitmaps are created anew, without the window jumping or staying blurred. | Gate criterion. Glow is a cache and depends on the pixel density. | 3, 9 |
| Help layer | The help opens inside the plug-in window, never as a window of its own. | Hosts can cover additional windows. Stays as in Phase 1. | 6 |

**Master in the header (decision Maxx, 24.12.2026):** the master slider is visible already at 960×600, also at 800×500. For this, name and value are at the top and the track below over the whole width. The header shows the theme name and the word “Panic” only from a width of 1200 points (before 1100; there was no room for the master there).

**Fixed bar (decision Maxx, 24.12.2026):** in the expert view “+ Add slot” and “Library” are in a 36 point high bar under the slot list and do not scroll along. After “+ Slot” the list scrolls to the new slot.

**Implementation package 9 (21.12.2026):** (1) **Two scalings, separate:** the **zoom setting** (75 to 200 % in steps of 25, button “100 %” in the header, menu; also Cmd/Ctrl + plus, minus, 0) is the editor's own scale (`setScaleFactor`); width and height of the editor stay logical points, the window is as big as points times zoom. The **HiDPI scaling of the operating system** (100, 150, 200 %) comes on top without the code knowing it: JUCE gives every drawing the pixel density. Only the zoom is stored, globally in `settings.xml` (key `zoom`, percent). (2) **Compact** below 960×600 (width or height, back only from 980×620): header without labels, undo, redo, reference and theme as drawn symbols (arrows, “f(x)”, three dots) with tooltip. The right column has been a tab field since Phase 1 and the slot list single-column; they do not change. Tab bar: font 13 points (compact 12), each tab as wide as its text; the tab “Knobs k1–k64” is now just called “Knobs”, because otherwise six tabs did not fit side by side (found on the pictures of this package; also at 960×600). The right column is at least 360 points wide. (3) **Monitor:** the usable area of the monitor the window is on (without menu bar, Dock, taskbar) limits the zoom so that 800×500 plus 40 points of window frame still fit in (a notebook with 1093×614 shows 200 % as 114 %, the status line says so), and the size of the editor to what fits. The chosen zoom stays stored and returns on a bigger monitor. The editor asks 30 times per second which monitor it is and what density it has, and adapts; glow caches rebuild themselves with the new density at the next drawing. (4) **Remember the size:** a plug-in window remembers the last size in logical points globally (`window_size`, “widthxheight”, a moment after the last change and on closing); on opening it is limited to the monitor; broken values are ignored. The standalone app instead stores position and size of its window (`app_window`, JUCE window state, also “maximised”) and checks at start that it lies on an existing monitor and fits. In the app the zoom is the scale of the content in the window; the window keeps its pixel size and grows only if 800×500 times zoom would not otherwise fit. (5) **Approved (Maxx, 21.12.2026):** zoom steps 75, 100, 125, 150, 175, 200; the frame of 40 points for title bar and host bar; minimum size of every control 18 points (13.5 pixels at 75 %), checked in a test; the header symbols; the tab “Knobs” without “k1–k64”; zoom keys Cmd/Ctrl + plus, minus, 0. (6) **Limits:** on Windows the VST3 frame sets the host scaling with the same `setScaleFactor`; it then overrides the own zoom (the Windows test is postponed). The test window of the developer build (package 12) is a small window of its own and follows only the HiDPI scaling, not the zoom.

## 9. Language choice

- **Choice:** “System” (default), “Deutsch”, “English” (language names in their own language, so that they can be found in any interface), in the plug-in settings (gear in the header). “System” takes the first language from the macOS settings; languages other than German go to English.
- **Applies globally:** a user setting on disk, for all instances and the standalone app, **not in the patch and not in the host state**. Two open instances switch together.
- **Change while running:** all texts update immediately without reopening. The help layer reloads the page in the new language.
- **Environment variable** `SQN_LANG=de|en` stays for tests and screenshots and has priority.
- **Why not in the patch:** a preset from an English-speaking colleague must not switch your interface. **Why a choice:** many producers have an English system and still want German (decision 20.12.2026).
- Package: 4. New texts go only into the table `src/plugin/texts.json` (from which `tools/gen_texts.py` generates the file `Texts.h`); the ctest `sqn_texts_generated` checks that every entry has both languages and the same placeholders and that no id is missing or unused.
- **Implementation:** instances in the same process switch together immediately. An instance in another process (a host that runs plug-ins in their own processes) takes over the choice at the next opening of the window.

## 10. Standalone app

From the same code as the plug-in. Packages: 10 (operation), 11 (effects), 12 (test window, developer build only). Decision: the Phase 2 test person uses the standalone app and has no DAW, so everything below must be finished before the test.

| Screen / function | Rule |
| --- | --- |
| **Start** | Opens without an audio device and without a MIDI device, without a crash, with the hint “No audio output selected” and a way to the settings. The app does not ask for the microphone (no audio input). At the first start the template choice (section 3) appears, and it sounds immediately. |
| **Audio and MIDI** | Driver, output, sample rate, buffer size, MIDI input. The choice is saved. A device change while running (unplugging headphones) works without a crash; the app reports it briefly in the status line. |
| **Keyboard** | On-screen keyboard at the bottom, can be shown or hidden. Computer keyboard as a keyboard (a switch, on by default in the app), octave with Y/X. Only in the app; in the plug-in the keyboard belongs to the host. |
| **Tempo** | Own tempo with Start, Stop and Tap in the header. Stop freezes `beat` until “Start” is pressed; the app opens with the transport running. **Decided (Maxx, 21.12.2026)**, reason see “Start and stop”. The display says “Beat”. |
| **MIDI learn** | Right-click a knob and choose “MIDI learn”, move it on the controller, the assignment is saved and can be removed again. Also applies to macros. |
| **Recording** | Button “Record” with time display, writes WAV 24 bit into a chosen folder. The file name is in the status line after stopping. |
| **Effects** | Chorus, delay, reverb, each with Dry/Wet and on/off, in the area “Sound” of the simple view. Order fixed, as in the plan. |
| **Settings** | Audio/MIDI, language (section 9), theme (global), folder for recordings, About dialog (version, commit, source code link, licences). |
| **Test window** (developer build only) | Small window of its own, always in front of the plug-in, shows the rows of the test protocol with “ok”/“nok” and a comment, writes back into the protocol file. Only built with a CMake switch, off in CI artifacts and releases. No overlay, because it would cover the interface under test. Package 12. |

### Implementation package 10 and proposals (21.12.2026)

The app is its own thin shell (`src/plugin/StandaloneApp.cpp`) over the same editor and processor as the plug-in; `SqnProcessor::setAppMode` switches the app parts on. Pure logic (key assignment, tap tempo, MIDI learn table, transport, WAV writer, recording) lies without JUCE in `src/app_logic` and has its own tests. Where the spec was silent, the following **approved (Maxx, 21.12.2026)** applies:

| Topic | Approved (Maxx, 21.12.2026) | Why |
| --- | --- | --- |
| Bar below the header | Tempo (20 to 300 BPM, knob and input), Start/Stop, Tap, beat display, Record with time, button “Audio and MIDI …”. (The MIDI lamp was here until 25.12.2026, now in the status line, section 15.) Without an audio output the button carries the text “No audio output selected” in the warning colour and leads to the settings | Everything needed for the basic flow is visibly in one place, the hint is at the same time the way |
| Start and stop | **Decided (Maxx, 21.12.2026):** the app opens with the transport running (the beat counter runs with the tempo from 0), so that arpeggio presets sound lively at once. “Stop” freezes `beat`: the display stands, beat-dependent formulas and the arpeggio pattern hold their place. “Start” sets the counter to 0 and lets it run. | The app has no DAW host; its own transport is the only transport. The rule “host stopped → internal counter keeps running” from `CLAUDE.md` applies to plug-ins in a host and therefore does not concern the app. A stop button that stops nothing would be misleading. In the plug-in nothing changes |
| Tap tempo | Mean of the last five taps, a pause over 2 s starts a new series, limits 20 to 300 BPM | usual, one outlier disturbs little |
| Tempo is not saved | At the next start 120 BPM applies again | it is a playing gesture, not part of the patch |
| Keyboard | Strip at the bottom with on-screen keyboard C2 to C7, pitch wheel (springs back), mod slider (stays), switch “Hold”, switch “Computer keyboard” and octave display. Can be hidden in the gear menu (saved). Mod and pitch are not saved | Decision from spec 1.1.1; visible so that the test person finds it |
| Computer keyboard | Besides the named keys also O and P (black keys above K and L). Y/X: octave, −4 to +4, the A key is C4 (note 60) in octave 0. The space bar toggles Hold (pedal state like CC 64). Keys with Cmd, Ctrl or Alt do not count (shortcuts stay shortcuts). A text field with focus keeps its keys. The switch is saved, on by default | prevents typing in formulas from playing notes and disturbing Cmd+Z |
| Hanging notes | The keys are checked 30 times per second against the real key state; if the window loses the focus, the notes end | no continuous tone after switching windows |
| MIDI learn | Right-click on macro, knob, morph position, master and glide: “MIDI learn” and “Remove MIDI assignment (controller n)”; Esc cancels. One controller controls one knob and one knob listens to one controller (a new assignment replaces the old one). Not learnable: CC 0, 6, 32, 38, 64 and 120 to 127. Channel does not matter. Value 0 to 127 becomes 0 to 1 of the host parameter; controller 1 (mod wheel) may at the same time still be the mod wheel. Stored globally in `settings.xml` (key `midi_learn`), not in the patch. Gear: “Clear all MIDI assignments”. A knob bound to a macro: the macro has priority (20.12.2026) | only host parameters can be controlled without rebuilding; the list is frozen |
| Recording | Button “Record” writes WAV 24 bit (integer, no dither) stereo, at the sample rate of the device, after the limiter (what you hear). Folder: the person's choice (gear or settings), otherwise `~/Musik/Sine Qua Non` (is created). Name `SQN JJJJ-MM-TT HH-MM-SS.wav` (year-month-day hour-minute-second). If the device changes its sample rate or the disk gets full, the recording ends with a message, the file stays valid. Closing the window ends the recording cleanly | the plan named “WAV with 32 bit floating point or 24 bit with dither as a choice” as a wish for later; here the simple version applies |
| Devices | There is never an audio input (0 channels, no microphone query). At the first start all present MIDI inputs are on; newly connected ones are switched on within a second. If the audio device disappears, the app looks every second for 20 s for the last chosen one. The choice is in `settings.xml` (`app_audio`) | the test person should not have to set anything |
| Patch | The app remembers the last patch (`app_patch`) and loads it at the next start (then without the template choice) | nothing is lost on quitting |
| About dialog | Gear menu “About Sine Qua Non …”: name with addition, version, commit, source code link, licence AGPL-3.0, note on font licences, icon, “© 2026 Klirrwerk”, privacy (“SQN sends nothing on its own …”) and trademarks *(wording confirmed by Maxx, 27.12.2026)* | Obligation from the table above |
| Texts of the JUCE selection dialog | Translated into German through a table in `texts.json` | the interface should not jump between the languages |
| Window of the app | Title “Sine Qua Non – Formel-Synthesizer”, minimum size 800×500 (content), size and position are saved (key `app_window`, package 9) | the test person should find the window as they left it |

## 11. Not in Phase 2

Warp morph, theme editor in the app, MCP indicator and activity log (Phase 4), dice (Phase 3), screen readers.

## 12. Library (Phase 3, package 4)

**State 23.12.2026: built, waiting for your approval of the look.** Rules on behaviour are in `SPEC-blocks-v0.1.md` (sections 5 to 7 and 10) and `SPEC-preset-management-v0.1.md` (section 2); here is only how it looks in the interface.

| Topic | How it is built |
| --- | --- |
| Entry | Button “Library” beside “+ Add slot” in a fixed bar under the slot list, always visible (decision Maxx, 24.12.2026; before at the end of the list), entry “Library …” in the preset menu and Cmd/Ctrl+B. Only in the expert view; the simple view has no library |
| Place | It lies over the slot column (left), the right column stays. “Close” or Esc closes it |
| Top | “For slot” (preselected: the slot whose formula was edited last, otherwise the first) and the category |
| List | By category, first blocks, then whole sounds. Per row name, kind, one sentence (wraps), “Listen” and “Insert” or “Load”. A click on the row also inserts. If a block does not fit the role, it is greyed out and the row says why |
| Help per row | “?” opens the help page of the block or whole sound; the start templates have none. For built-in blocks the formula stands under the written text |
| Insert | The library closes, the status line names block and slot; one step with undo. If knobs are missing or something else does not fit, it stays open and shows the message with ID |
| Other version in the patch | Question in the library: “Switch every call in the patch to the new version?” |
| Listen | A second engine of its own plays one note on top; patch, undo, host parameters and running notes stay untouched. Ends by itself, at the second click, with Panic, on closing. Not in the app's recording and not in an offline bounce |
| Newer version | An additional line at the bottom of the slot: “The library has a newer version of "…"” with “Update” |
| SQN-P044 | Yellow warning sign on the slot, message with “Help” in the line under the formula |
| Own folder | `Blocks/` beside `Themes/`, read on opening; “Open folder” at the bottom; unusable files are at the end of the list under “Notes” |
| Help | Completion, tooltip in the formula, F1 and “Reference > Blocks” are generated from the block files, the built-in pages additionally from `blocks/help.json` |

## 13. Dice (Phase 3, package 8)

**State 24.12.2026: built, waiting for your approval of the look.** Rules on behaviour are in `SPEC-dice-v0.1.md`; here is only how it looks in the interface.

| Topic | How it is built |
| --- | --- |
| Expert | Seventh tab “Dice” in the right column: instrument and “?”, “Roll new” with strength, “Mutate” with strength, counter with “Unlock all” (only if something is locked), seed with “Copy”, “Previous roll” and “Next roll” |
| Simple | Two rows between the curves and the sound knobs: at the top instrument, the two buttons with strength, “<”, “>” and “?”; below “Keep:” with the five parts, counter, “Unlock all”, seed and “Copy” |
| Lock | On the slot left of “Legend”, on every knob in the tab “Knobs” on the right. Open, closed (accent colour) or dimmed closed (“Locked along by slot n”). In the narrowest window the role choice gets a little narrower for this |
| Progress | In the status line, from 0.3 s; once shown, it stays for at least 0.5 s |
| Heart | Button “Keep” under the history, in “Simple” beside “<” and “>”; grey while the sound is not a roll; afterwards “Kept” |
| Origin | Roll, mutation and history step forget the loaded preset (“Save” never overwrites it); “Undo” brings both back. The master stays |
| Help | “?” opens the page “Dice” |
| Standalone app, 800×500 | The two rows no longer fit on the screen (before everything fitted exactly). There they are **below** the sound knobs and reachable by scrolling; everything else stays in place. In the plug-in and in bigger windows they are between curves and knobs |

## 14. “No sound?” (Phase 3, question 10)

**State 24.12.2026: approved (Maxx, 24.12.2026):** the waiting times 4 s and 15 s (if the state has sounded before) and the threshold −60 dBFS. If notes are played and it stays silent, the status line says why in one sentence in yellow, with the button “Help” (page `guide/kein-ton.md` / `guide/no-sound.md`). There is no new window.

| Rule | Why |
| --- | --- |
| By itself the sentence only appears after a note has arrived, when nothing was audible for 4 s (below −60 dB, the bottom edge of the level meter). If the same state has sounded before, only after 15 s. Without playing nothing appears | No nagging during pauses, slow attacks or patterns |
| You can also ask yourself: click on the level meter, on the MIDI lamp, or gear “No sound?”. Then also “No note has arrived yet” or “There is sound” | Whether notes arrive SQN only says when asked |
| Every change to the patch or to settings takes the sentence away; the next silent note measures anew | A fixed cause must not stay on screen |
| Errors have priority. The warning SQN-P040 (Amp does not fall) steps back behind “No sound” | An error usually explains the silence itself; a silent note cannot “sound too long” |
| A cause is only named if it is measured: the engine reports up to which stage (oscillator, shaper, filter, gate, amp, master) the signal came, and whether a slot computed invalid numbers. Otherwise there is a reference to the help with a checklist | A wrong cause sends beginners to the wrong place |
| The sentences have no error ID (they are hints like “No audio output selected”) | Proposal; if every sentence should get an `SQN-…` ID, that is a small addendum |

Not possible and therefore not named: the number of voices never falls below 1, the limiter only limits (it cannot mute), a rejected patch already shows its error message.

## 15. CPU display and MIDI lamp (Maxx, 25.12.2026)

**State 25.12.2026: brought forward for the beta, the look is waiting for your approval.** Reason: whoever tests should see at a glance whether notes arrive and whether the computer keeps up. Both are in plug-in and app **on the right in the status line**, in both views and at every window size. In the header there is no room at 960×600 and 800×500 without displacing something. In the status line they take 142 points (MIDI lamp 48, CPU display 84, gaps 10). The space for the message on the number of voices is for this only reserved when there is one. So in the expert view an error message mostly has more room than before, in the simple view 142 points less. **Added (Maxx, 25.12.2026, `SPEC-mcp-v0.1.md`):** if the buttons of the AI access are in the same line and there is not enough room, the CPU display gives way first, then the MIDI lamp.

| Rule | Why |
| --- | --- |
| **MIDI lamp:** lights for 150 ms at note on, controller, pitch wheel and program change. Off is a ring, on a filled dot with a shine | Shape and not colour alone |
| Not counted: note off, CC 120 to 127, clock and everything else | A host sends “all notes off” when stopping, nobody played that. After release the note should still stand there |
| Not counted: the app's on-screen and computer keys and “Listen” | The lamp answers: does my keyboard or my DAW arrive at SQN? The own keys would say “yes” although nothing is connected |
| Tooltip: what came last, in words (note name with number, controller number and value, channel). C4 is note 60 | Live and Logic call the same note C3, so the number is given with it |
| Click on the lamp: “No sound?” | as before in the app |
| **CPU display:** share of the block time that SQN needs for one block (SQN only), smoothed (0.5 s), as a number with a bar below. A line in the bar holds the peak of the last 2.5 to 3 s. The number changes at most four times per second | A single block that is too slow already crackles; the average alone does not show it |
| From a peak of **70 %**: warning colour and a triangle, the tooltip says what helps | That is only SQN. In the same time the host, other plug-ins and the system must also compute. The plan expects less than 25 % for the heaviest reference patch |
| Offline rendering does not count. If the host calls nothing for 0.5 s, it shows 0 %. The first four blocks after the start do not count | A bounce has no real time; cold caches are not a permanent state |
| Tooltip: meaning in simple words, that a DAW shows something else, and at high load: fewer voices, less oversampling, simplify slots with compute rate “fast” | It is longer than the one sentence from section 1 because the number is otherwise misread |
| The audio thread only writes lock-free numbers (no memory, no lock, no text). The clock is `std::chrono::steady_clock`: on macOS it reads the commpage, on Windows `QueryPerformanceCounter`; both without lock. Drawing happens only when something visible changes. Every instance has its own values | Real-time rules from `CLAUDE.md` |
| “Save diagnostics” contains the CPU values and the last MIDI message (kind, number, channel) | For bug reports |

## 16. Quick tour and help in the browser (Phase 5, package 10)

**Approved by Maxx on 27.12.2026 (look and wording, all 13 points).** Basis: `PLAN.md`, “Die erste Minute”.

| Point | Ruling | Why |
| --- | --- | --- |
| Steps | Four: choose a sound, turn a macro, roll the dice, save. A card beside the part, a frame around it, “Skip” and “Next”, at the end “Done”. No “Back” | The four points from `PLAN.md`; as small as possible |
| Start | Once per person (setting `tour_seen`, set as soon as it appears), when an editor is visible and the template choice is done. Again only via gear, “Quick tour” | “Never again”, even if you only close the window |
| Not modal | Everything else stays usable. If a dialog, the help, the preset list, the library or the AI access lies over it, the card waits | Playing always works; the card covers no dialogs |
| Keyboard | The card never takes the focus by itself, a mouse click on its buttons does not either. Started from the menu, “Next” gets the focus if it already was in SQN. It stands first in the tab order. Esc ends it (in the app Esc at the same time still is Panic) | In the DAW the keys often belong to the host |
| Screen reader | The card is a group with a title; every step is announced | |
| Views | In “Expert” it switches to the tab “Sound” for the macro and to “Dice” for rolling | Otherwise it points at nothing |
| Help in the browser | Button in the help. Writes all pages of the interface language as **one** HTML file to `<settings folder>/Help/` and opens it at the page shown. The file loads nothing afterwards, external links stay text | SQN makes no network requests; a GitHub page would not match the installed version |

## Decisions (Maxx, 20.12.2026)

All eight recommendations from the draft were adopted. Approved on 20.12.2026; the values may be fine-tuned on screen in the implementing package.

1. **Macro learn mode** comes in Phase 2 (package 5), together with the menu.
2. **Zoom** in the header: 75–200 %, stored globally.
3. **Curve for Filter and Shaper:** the Shaper shows the transfer curve, the Filter the reaction to an example tone.
4. **Node positions** are saved in patch format 1.1.
5. **Computer keyboard in the app:** row A–L white, W E T Z U black, Y/X for the octave; the keys belong to the app only.
6. **Line style and port shape** per signal type as in section 6 (solid/circle, dashed/diamond, dotted/square).
7. **Header:** only the CPU display now, MIDI lamp in the app, MCP indicator only in Phase 4. **Changed (Maxx, 24.12.2026):** CPU display and MIDI lamp come later in the plug-in. **Changed (Maxx, 25.12.2026):** both now, in the status line (section 15).
8. **Function help by keyboard:** try F1, plus the symbol “?” in the tooltip; no shortcut of its own until the Live test shows it.
9. **Times of formula takeover:** 400 ms until applying, about 800 ms until an error appears. Implemented in package 4 (`src/plugin/SlotPanel.h`).
