# SQN formula language – Specification v1.0

English translation of `docs/SPEC-formelsprache-v1.0.md` as of commit 9a1dd54, with the editorial corrections of 29.12.2026. The German version is authoritative.

2026-12-20 · Markus Fischbacher

**Version:** 1.1.2 (21.12.2026), extended by the later dated entries below (1.1.1 approved by Maxx on 20.12.2026). This specification describes language version 1.

### Editorial correction (29.12.2026)

Statements brought in line with the code (version statement, references to sections, finished work packages, “Delete slot”). No rule changed.

### Weights of the cost rule (28.12.2026)

Decision E12 (`PLAN-phase5.md`): The voice limit is relaxed after the beta. The weights of the functions that have become fast are smaller (section “Compute cost and voice count”). Grammar, sound and budget stay; **no patch gets fewer voices**. Up to the limit of the beta, everything sounds as before.

### Oscillation start (24.12.2026)

Decided by Maxx on 24.12.2026, after listening: one setting per patch, “Oscillation start: same / varying”, default “same”. The grammar, all inputs and all hashes stay: **no existing patch changes**. Rules in the section “Filter, unison and output stage”, below the table; file format 5 (SPEC-patchformat).

### Changes in 1.1.2 (21.12.2026)

Slot off (bypass), requested by Maxx on 21.12.2026. The grammar, all inputs and all hashes stay: **no existing patch changes**, because a slot without the field `bypass` is on. New section “Slot off (bypass)” below, new optional slot field `bypass` (SPEC-patchformat, without a version jump) and 8 new host parameters “Slot 1 On” to “Slot 8 On” (appended at the end).

### Changes in 1.1.1 (20.12.2026)

Mod wheel and sustain pedal (Phase 2, package 15), decided by Maxx on 20.12.2026. The grammar and all previous inputs do not change: **no existing patch changes, no hash changes**. A patch that does not use the new name sounds bit-identical as before (without pedal and without wheel in play there is no new computation step that changes a number).

- New input `modwheel` (modulation wheel, MIDI CC 1, 0 to 1, smoothed). **The name is not `mod`**, because `mod(x, y)` is already a function and names of inputs and functions share one namespace (see section “Decisions (Maxx, 20.12.2026): mod wheel and sustain, 1.1.1”, item 1).
- New section “Mod wheel and sustain pedal (1.1.1)” with all rules: state “held by pedal” per voice, behaviour in Poly, Mono and Legato, voice stealing, unison, CC 120, 121 and 123, block independence.
- The input `gate` stays 1 as long as the pedal holds a released key. No existing patch therefore needs a change for the pedal to work.
- No new error IDs, no new host parameter (the parameter list stays frozen), patch format unchanged.
- The procedural test “block independence” also applies to wheel and pedal.

### Changes in 1.1.0 (20.12.2026)

Morph nodes and XY pad (Phase 2, package 1, part A), approved by Markus Fischbacher. The grammar and all previous functions and inputs do not change: **no existing patch changes, no hash changes**. New are names that a formula can read, and nodes in the patch.

- New section “Morph nodes and XY pad (1.1.0)” with all rules and at the end the **decisions of Maxx**.
- New inputs `morph1` to `morph4` (output of a morph node), `xy` (output of the XY pad), `xy_x` and `xy_y` (position of the pad, 0 to 1, smoothed).
- Two morph methods: output crossfade and parameter morph. **Warp is not part of 1.1** (decision Phase 2).
- Cost rule: The voice count never depends on the knob position, both inputs count in full (section “Compute cost” in the new rule).
- Error IDs `SQN-P036` to `SQN-P039`. Patch format: see `SPEC-patchformat-v1.0.md` (document version 1.1.0).
- The plan demands “equal power **and** phase alignment”; math review finding 11 resolves the contradiction (same shape: linear, different formulas: equal power, switchable). This specification follows finding 11.

### Changes in 1.0.8 (20.12.2026)

The limiter of the output stage can be switched, decided by Maxx on 20.12.2026. The language itself does not change, no patch and no hash changes.

- New patch setting `limiter` (1 = on, 0 = off, **default on**). It is a setting of the patch like `oversample`, **not** a host parameter (the list of host parameters stays frozen). Files without the field load with the limiter on, so all previous patches and presets behave as before. On saving, `limiter` is only written when it is **off**; files with the limiter on stay the same byte for byte.
- Off: the limiter stage is skipped entirely. DC filter, master, patch level and the NaN/infinity protection stay; the output can go above 0 dBFS, but always stays finite.
- Switching during operation crossfades over about 10 ms (section “Filter, unison and output stage”, row Limiter), so that nothing clicks.
- User interface: switch “Limiter” (on/off) in the Sound tab; it is a command like every setting and can be undone.

### Changes in 1.0.7 (20.12.2026)

The role Note-Index, the scale table and two corrections to the fade-out of a replaced voice (package 4, step c), decided on behalf of Markus Fischbacher. The formula language itself (grammar, functions) does not change, no patch changes, the hashes of kick, bass and pad stay the same.

- New section “Note-Index and scales (1.0.7)”: the role delivers a step, the scale turns it into semitones, the result acts on `freq`. Two new patch settings `scale` and `scale_root` (additive: files without them load with Chromatic and C).
- New error ID `SQN-P035`: a Note-Index slot must not read `freq` or other slots.
- The fade-out of a replaced voice (voice stealing, mono retrigger, lowering the voice count) is now **after** the 120 Hz crossover and the pan, not before, and follows a cosine curve instead of a straight line (section “Voice modes”). Before, with the pad with unison width, the voice was cut off while the crossover still had a tail (step of about −33 dBFS), and the straight line had a small kink at the end.
- A correction to the engine: knobs and macros that are set with `setKnob`/`setMacro` from another thread never arrived in the audio thread (only events within the block). They are now taken over at the start of every `process()` call, as described in the header of `engine.h`.

### Changes in 1.0.6 (20.12.2026)

The cost rule now has its concrete model (package 3), decided on behalf of Markus Fischbacher. The language itself does not change, no patch changes, no hash changes.

- The section “Compute cost and voice count” is rewritten: unit, budget, weights, surcharges, voice count, rejection and the limits of the model.
- The voice ceiling scales with the sample rate of the host (section “Sample rate”); the rejection stays fixed at 48 kHz.
- Two new error IDs: `SQN-P033` (patch too compute-intensive, is rejected) and `SQN-P034` (yellow: voice count lowered).
- The weights are in a table in the core (`core/src/cost.cpp`) and come from measurements on the real engine, no longer from the model of Phase 0. The Phase 0 model underestimated, because its measurement counted identical subexpressions, which the compiler merges, only once.

### Changes in 1.0.5 (20.12.2026)

Rules for filter, unison, output stage and the automatic default oversampling (package 4, step b), on behalf of Markus Fischbacher. The language itself does not change. No patch of the templates changes, except that `pad` has a new reference hash because of the new unison start phases and the 120 Hz crossover (see `core/README.md`).

- New section “Filter, unison and output stage (1.0.5)”: filter type (low-pass, high-pass, band-pass), resonance, unison with mono bass below 120 Hz, DC filter, master and limiter.
- New section “Automatic oversampling factor (1.0.5)”: If a Shaper slot does not set a factor, the compiler chooses 1x, 2x or 4x by a fixed rule. An explicitly set factor always applies.
- `t` and `t_off` are now exact at the raised rate in oversampling slots, no longer a held copy. `gate`, `freq`, `beat` and control-rate slots remain held copies (see “Aliasing above the passband”).

### Changes in 1.0.4 (20.12.2026)

Rules for voice modes, pitch bend, tuning and patch swap (package 4, step a), decided on behalf of Markus Fischbacher. The language itself does not change, no patch changes.

- New section “Voice modes and inputs (1.0.4)”: what `t`, `t_off`, `gate`, `note`, `vel` and `freq` mean in Poly, Mono and Legato.
- `freq` now changes within a block (pitch bend, glide). A Shaper slot that uses `freq` in `tanh` or `clamp` gets ADAA for it, as with every changing input.
- `mtof` and `ftom` read the tuning A4 of the engine at run time and are never computed in advance (not even with a constant argument).
- The patch swap is exempt from block independence (section “Block independence and patch swap”).

### Changes in 1.0.3 (20.12.2026)

Stable error IDs and the error catalog, decided on behalf of Markus Fischbacher (package 2, step d). The language itself does not change, no patch changes.

- All errors of the core now have IDs in the format `SQN-P` plus three digits (`SQN-P014`). The old identifiers E101 to E125 are dropped (mapping in the new section “Error IDs”). Because some old identifiers covered several different cases, there are now 32 instead of 19 identifiers.
- The error catalog is in one file (`core/errors/errors.json`). The help pages (`docs/help/de/errors/`, `docs/help/en/errors/`) and the table in the core are generated from it. A test checks that every example triggers its ID.
- The core delivers only ID, position and values for the placeholders. The texts in German and English come from the catalog.
- The limit of 4096 characters has its own ID (`SQN-P018`), separate from “too many parts” (`SQN-P019`).

### Changes in 1.0.2 (20.12.2026)

Rules for the stateful operators, decided by Markus Fischbacher. No patch changes, because so far no formula uses these operators. Details in the new section “Stateful operators”.

- `integ` starts at exactly 0, `integ(1)` is the time since the note start.
- `delay`: at most 0.1 s in audio-rate slots (Osc, Shaper), 1 s in control-rate slots, at every sample rate. The memory is computed for the highest supported sample rate (192 kHz), so that a patch never depends on the current sample rate.
- `smooth`: time constant, starts at the first input value. `hold`: classic sample-and-hold on a rising edge.
- Legato: stateful operators keep running. Error IDs: `SQN-P026` (more than 16) and `SQN-P032` (delay limit), since 1.0.3.
- The limit of 16 operators is measured (section “Limits”): The cost rule must count them.

### Changes in 1.0.1 (19.12.2026)

Clarifications on the function library, decided by Markus Fischbacher. No patch changes, because so far no formula uses these functions.

- `ramp` is removed from the language. `clamp` and `smoothstep` cover the purpose.
- `saw` starts at 0 (section “Clarifications on the function library”).
- A4 for `mtof` and `ftom` is a setting of the plugin, default 440 Hz.
- Fixed: `sign(0)`, `frac` for negative numbers, `gauss`, `smoothstep` with `b ≤ a`, `x` in the Shaper, shape of `tri` and `sqr`.

**Status:** Approved on 19.12.2026 by Markus Fischbacher. All decisions made.

## Purpose and scope

This specification defines language version 1 of the SQN formula language: characters, grammar, inputs, functions, units per role and the computation rules from the math review. It is the Phase 0 result on which parser, validator and bytecode build, and has been approved since 19.12.2026.

- **Sources:** PLAN.md (sections formula language, engine and role slots, mathematics review, host review, editorial review) and CLAUDE.md, as of 19.12.2026.
- **State of the decisions:** All proposals of the draft (formerly marked as assumptions) are confirmed on 19.12.2026 and apply as rules. The section “Decisions” lists them. All decisions are made.
- **Why now:** Every later change to the language breaks saved patches and needs a migration. That is why everything that concerns patches is fixed before the first code.
- **Language of the final version:** The German version is authoritative (decided on 19.12.2026). An English translation is only made when needed, at the latest before the first public release; it is this file, `en/SPEC-formula-language-v1.0.md`.

## Terminology table

One term per thing, the same in user interface, help, documentation, MCP and code. The table removes the duplications that the editorial review found (knob, pool knob, constant, parameter; block, node, slot; “Takt” for three things). 

| German | English | Meaning | Do not use for |
|---|---|---|---|
| Formel | formula | The text in a slot that delivers one number per moment | Block |
| Ausdruck | expression | A part of a formula that has a value (`k1 * sin(ph)`) | — |
| Formelsprache | formula language | The rules by which formulas are written | Script, code |
| Sprachversion | language version | Integer in the patch that says by which version a formula is read | Format version of the patch |
| Slot | slot | One of the 8 places of the engine, with a formula and a role | Node, block |
| Rolle | role | The job of a slot, which determines what its number means: Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index | Type |
| Baustein | block | Ready-made, named formula with metadata, called in a formula like a function (`heartbeat()`) | Slot, node |
| Funktion | function | Built-in calculation rule of the language (`sin`, `clamp`, `mtof`) | Block |
| Operator mit Zustand | stateful operator | Built-in function with memory per voice (integrator, delay, smoothing) | — |
| Eingang | input | Predefined name with a value that every formula can read (`t`, `beat`, `note`) | Variable, parameter |
| Konstante | constant | Number that you type into a formula | Knob |
| Regler | knob | One of the 64 automatable pool knobs `k1` to `k64` that a formula reads; a typed number does not turn into a knob by itself | Pool knob, parameter, constant |
| Macro | macro | One of the 8 knobs `m1` to `m8` that every formula can use as a source | Knob |
| Parameter | parameter | What the DAW sees and automates (knobs, macros, XY, fixed parameters) | Knob, constant |
| Slot-Ausgang | slot output | Value of another slot, read as `s1` to `s8` | Cable |
| Verkettung | chaining | A slot reads the output of a slot with a smaller number | Feedback |
| Knoten | node | Element in the patch canvas (slot, morph, macro, output) | Slot, block |
| Morph-Knoten | morph node | Node in the patch that blends two slots steplessly (`morph1` to `morph4`) | Slot, block |
| XY-Pad | XY pad | Node in the patch that mixes four inputs (A to D) according to the position of the pad | Morph node |
| Morph-Position | morph position | Value 0 to 1 of a morph node: 0 = only input A, 1 = only input B | Macro |
| Crossfade | crossfade | Blending the **outputs** of two slots; both compute | Parameter morph |
| Parameter-Morph | parameter morph | Blending the **knob values** of two slots of the same shape; only one formula computes | Crossfade |
| Kabel | cable | Visible connection between nodes in the canvas | — |
| Rechenrate schnell / langsam | compute rate fast / slow | In the user interface for audio rate and control rate | Bar |
| Audio-Rate, Control-Rate | audio rate, control rate | Technical terms in documentation and code for the same thing | — |
| Beat | beat | Position in the song in beats (quarter notes), input `beat` | Bar, “Schlag” (German word) |
| Takt | bar | Musical bar, input `bar` | Compute rate, beat counter |
| Phase | phase | Where an oscillation is right now, in turns from 0 to 1 | Angle, degrees |
| Umdrehung | turn | Unit of phase: 1 turn is one full oscillation | Radians |
| Halbton | semitone | Unit for pitch and pitch interval | — |
| Notennummer | note number | MIDI pitch, 69 = A4 = 440 Hz, also with decimals | Note index |
| Notenindex | note index | Step in a scale or chord, integer | Note number |
| Stimme | voice | A sounding note with its own time and its own state | A unison voice is also a voice |
| Prüfer | validator | Part of the compiler that checks limits, chaining and rates | Parser |
| Programm | program | Fully translated, immutable bytecode that moves into the audio thread | Patch |
| Fehlerkennung | error ID | Identifier of a message in the error catalog, for example `SQN-P012` | — |
| Statusanzeige | status indicator | Green, yellow or red per slot | — |
| Totale Funktion | total function | Delivers a finite number for every input | — |
| Kreisabstand | wrapped distance | Distance on a circle, always from −0.5 to 0.5 | — |
| Klemmen | clamp | Limit a value to a range | Truncate |

## Syntax and semantics

A formula is exactly one expression without loops, recursion, assignments or own functions. Because of this, the computation effort per sample is known before playing, and neither you nor an MCP client can slow down the audio thread.

### Path of a formula

1. You type the text in the formula editor (UI thread).
2. The parser builds a syntax tree from it. An error shows identifier, position and a suggested correction.
3. The validator checks limits, names, chaining (only smaller slot numbers) and rates.
4. The compiler translates into bytecode. New numbers get no knob.
5. The finished program moves lock-free into the audio thread. In case of an error, the old program keeps sounding.

### Characters and numbers

- **Character set:** ASCII only, so that no dead keys or AltGr are needed (host review). Spaces and line breaks are arbitrary.
- **Brackets:** Only round brackets `( )`. Square and curly brackets are errors.
- **Numbers:** Always a decimal point, never a comma (`0.5`). The comma only separates arguments. Exponent notation `1e-3` is allowed. A number needs a digit before the point (`0.5`, not `.5`), the error message suggests the correction.
- **Names:** Lowercase letters, digits and `_`, case matters. All names of inputs and functions are reserved.
- **Comments:** None in version 1. They can be added later without migration.

### Grammar

```
formula    = expr
expr       = compare
compare    = additive [ ("<" | "<=" | ">" | ">=" | "==" | "!=") additive ]
additive   = term { ("+" | "-") term }
term       = unary { ("*" | "/" | "%") unary }
unary      = ["-" | "+"] power
power      = primary [ "^" unary ]
primary    = number | name | call | "(" expr ")"
call       = name "(" [ expr { "," expr } ] ")"
```

### Operator precedence

| Level (highest first) | Operators | Rule |
|---|---|---|
| 1 | `^` | Right-associative: `2^3^2` = `2^(3^2)` = 512 |
| 2 | Sign `-` `+` | `-2^2` = `-(2^2)` = −4, as in mathematics |
| 3 | `*` `/` `%` | Left-associative. `%` is the same as `mod()` (remainder with rounding down) |
| 4 | `+` `-` | Left-associative |
| 5 | `<` `<=` `>` `>=` `==` `!=` | Deliver 1 or 0, cannot be chained |

Comparisons are needed because the plan provides for piecewise formulas (roller coaster) and thresholds, but names no condition. Decided: `select(c, a, b)` delivers a if c ≥ 0.5, otherwise b. Both branches are always computed, so that the effort stays fixed.

### Inputs

| Name | Meaning | Unit | Precision |
|---|---|---|---|
| `t` | Time since note start | Seconds | double |
| `t_off` | Time since release, 0 while held | Seconds | double |
| `gate` | Key held | 1 or 0 | — |
| `beat` | Song position (internal counter when the transport is stopped) | Beats | double |
| `beat_frac` | Fractional part of `beat` | 0 to 1 | single |
| `bar` | Position in the bar | 0 to bar length in beats. Time signature from the DAW if all mandatory DAWs report it reliably, otherwise set in the plugin | single |
| `note` | Played note | Note number | single |
| `freq` | Base frequency including pitch bend | Hz | single |
| `vel` | Velocity | 0 to 1 | single |
| `sr` | Sample rate of the slot after oversampling | Hz | — |
| `ph` | Phase, only in Osc slots | Turns 0 to 1 | double |
| `x` | Input signal, only in Shaper slots. Output of the next Osc or Shaper slot below, 0 if there is none | −1 to 1 | single |
| `k1`–`k64` | Knobs | Range per knob | single |
| `m1`–`m8` | Macros | 0 to 1 | single |
| `s1`–`s8` | Slot outputs, only smaller slot numbers | Unit of the role of the source slot | single |
| `morph1`–`morph4` | Output of a morph node, only if its level is smaller than the reading slot (section “Morph nodes and XY pad”) | Unit of the role of the node inputs | single |
| `xy` | Output of the XY pad, same rule as `morph1` | as for `morph1` | single |
| `xy_x`, `xy_y` | Position of the XY pad, smoothed (not the raw host value) | 0 to 1 | single |
| `modwheel` | Modulation wheel (MIDI CC 1), smoothed, the same for all voices (section “Mod wheel and sustain pedal”) | 0 to 1 | single |
| `pi`, `tau`, `phi`, `e` | Constants | — | double |

### Function library (core)

Every function is total: It delivers a finite number for every input (rules in the section “Computation rules and the 15 pitfalls”). Name, roles, unit, range, example and sentence in German and English are in the metadata from which reference, tooltips and MCP are generated.

| Group | Functions |
|---|---|
| Basic arithmetic | `abs` `sign` `min` `max` `clamp(x, lo, hi)` `floor` `ceil` `round` `frac` `mod(x, y)` `select(c, a, b)` |
| Power and log | `pow(x, y)` and `^`, `exp` `exp2` `log` `log2` `sqrt` |
| Trigonometry in turns | `sin1` `cos1` (one turn = one period) |
| Trigonometry in radians | `sin` `cos` `tan` `arcsin` `arccos` `arctan` `tanh` |
| Waves in turns | `tri` `saw` `sqr(ph, width)` `wrapdist(x, c)` (wrapped distance) |
| Curves | `smoothstep(a, b, x)` `gauss(d, width)` |
| Music | `mtof(n)` (note number to Hz, A4 is a plugin setting, default 440 Hz), `ftom(f)`, `db(x)` (dB to linear) |
| Stateful | `integ(x)` (integrator, replacement for `∫ x dt`), `delay(x, sec)`, `smooth(x, sec)`, `hold(x, trig)` |
| Blocks | Called like functions, e.g. `heartbeat(...)`, arguments according to metadata |

`round` rounds half values away from zero. This has to be fixed, because otherwise `round(0.5)` delivers 0 or 1 depending on the library.

#### Clarifications on the function library (1.0.1)

| Function | Rule | Why |
|---|---|---|
| `sign(x)` | −1, 0 or 1; `sign(0)` = 0 | The usual definition, and 0 stays neutral |
| `frac(x)` | `x − floor(x)`, always 0 to 1; `frac(−0.25)` = 0.75 | Like `mod(x, 1)`, so that both deliver the same |
| `tri(x)` | Input in turns. 0 at 0, +1 at 0.25, 0 at 0.5, −1 at 0.75 | Same phase position as `sin1`, and it follows `arcsin(sin)` from the plan |
| `saw(x)` | `2·frac(x + 0.5) − 1`. 0 at phase 0, rises to +1 just before 0.5, jumps to −1, rises back to 0 | No jump at the note start, same phase position as `sin1` and `tri` |
| `sqr(x, width)` | +1 while `frac(x)` is smaller than `width`, otherwise −1; `width` is limited to 0 to 1 | Adjustable pulse width, 0.5 is a normal square |
| `gauss(d, width)` | `exp(−0.5·(d/width)²)`, peak 1, `width` is the standard deviation. `width` 0 follows the division rule | The usual bell curve, the peak stays at 1 |
| `smoothstep(a, b, x)` | With `a == b` a hard step at `a`, with `b < a` the falling curve (division rule) | Never an error or NaN, and both directions are usable |
| `mtof`, `ftom` | A4 is a setting of the plugin (name “Tuning A4”), default 440 Hz, not an input of the formula | One tuning applies to the whole instrument, not to a single formula |

`tri`, `saw` and `sqr` are simple (naive) curves and not band-limited. Band-limited waves exist as built-in functions since language version 2 (`SPEC-formelsprache-v2.0.md`, 23.12.2026).

### Chaining and rates

- Slot n reads only `s1` to `s(n−1)`. A reference to its own or a higher slot is a validator error.
- Osc and Shaper compute at audio rate, all other roles at control rate. The control rate is a fixed block size, about 32 samples.
- If an audio-rate slot reads a control-rate slot, it is linearly interpolated over the block. Without interpolation, audible steps occur.
- If a block reports a higher frequency than the rate of the slot can carry, the validator raises the slot to audio rate and shows a yellow warning (finding 8).

**Pitch to Osc:** Every Osc slot selects a Pitch slot as its source. Its semitones are added to the note, converted to Hz and integrated up to the phase `ph`. Without a selection, the note plus pitch bend applies.

**Computation precision:** The interpreter computes in single precision (faster, SIMD). Time, beat and phase are double precision. The measurement in Phase 0 confirms this.

### Limits

These limits apply per slot (decided on 19.12.2026):

- At most 256 nodes in the syntax tree, nesting depth 32, 32 intermediate values and 4096 characters.
- At most 16 stateful operators per slot (error `SQN-P026`), because each one takes memory per voice. Measured on the product code (32 voices, 16 operators in every slot, 25 percent budget): 1.2 times the budget with a realistic slot mix, 1.5 times with 8 Osc slots and 3.0 to 3.1 times with 1 Osc plus 7 Shapers. So the limit of 16 does not protect the compute budget. The cost rule therefore counts stateful operators.
- A call with the wrong number of arguments or an unknown name is a parser error with a suggestion of the closest matching name.

**Why these limits:** They limit the translation time of parser and compiler, not the compute load. The measurement of the worst case showed that depth costs no compute time and a formula with 256 nodes needs at most about 8 intermediate values. The compute load is controlled by the cost rule in the next section.

### Stateful operators (1.0.2)

`integ(x)`, `delay(x, sec)`, `smooth(x, sec)` and `hold(x, trig)` have a memory, namely per voice and per slot. They are never computed in advance, not even with constant arguments. In `select` both branches are computed, so the state in the branch not chosen also keeps running. The time step is 1 divided by the rate of the slot (audio rate, rate after oversampling or spacing of the control ticks), therefore a formula sounds the same at every sample rate.

| Rule | Definition | Why |
|---|---|---|
| Note start | Every new note starts with empty state: `integ` at 0, `delay` empty, `smooth` and `hold` without history. A voice that is choked keeps its state during the 2 ms fade-out, the new note gets fresh state | Every note sounds the same, no matter what was played before |
| `integ(x)` | Sum of `x` times time step, limited to ±10,000, state in double precision. The output is the sum before adding the current `x`, so it starts at exactly 0 and `integ(1)` is the time since the note start | The value is the area under the curve since the note start, and it matches `t` |
| `delay(x, sec)` | `x` from `sec` seconds ago, with interpolation between the samples. `sec` is limited to 0 to 0.1 s in audio-rate slots and 0 to 1 s in control-rate slots, at every sample rate. At the beginning it delivers 0 until enough samples are there | The limit in seconds keeps patches the same across sample rates. Longer than 0.1 s needs too much memory per voice at audio rate |
| Memory of `delay` | The ring is computed for the highest supported sample rate (192 kHz) times the oversampling factor, not for the current rate. Per voice and patch at most 262,144 values (1 MiB) are allowed, otherwise error `SQN-P032`. That is 13 delays in Osc slots, 3 in a 4x Shaper, 1 in an 8x Shaper, or all 128 delays of a patch in control-rate slots. A patch is therefore equally valid at every sample rate. There is memory for 64 voices (32 sounding plus up to 32 fading out); patches with delay limit the voice count to 32. At most 64 MiB per plugin instance | The audio thread must never request memory, and a patch must not become invalid only because of the sample rate of the host. There are no more than 32 sounding voices in the product, every note that displaces a voice leaves a fading one behind for 2 ms |
| `smooth(x, sec)` | First-order low-pass. `sec` is the time constant: After `sec` seconds the output has reached 63 % of a step, after 3 times `sec` about 95 %. `sec` less than or equal to 0 passes `x` through unchanged. The output starts at the first input value | The 63 % rule is the usual meaning of a time constant. Starting at the first value prevents gliding up from 0 at the note start |
| `hold(x, trig)` | Classic sample-and-hold: When `trig` rises through 0.5, `x` is taken over and held until the next rising edge. Before the first edge the value is 0. If `trig` is already high in the first sample, that counts as an edge | Same threshold as for `select`, and the value stays calm between the edges |
| Legato | Without a new attack all states keep running (implemented in 1.0.4, see “Voice modes and inputs”) | A legato transition is not a new note, so there is no restart |
| Error IDs | `SQN-P026` (more than 16 operators in one slot) and `SQN-P032` (delay memory of the patch too large) | Since 1.0.3 in the format `SQN-P012`, see “Error IDs” |

### Voice modes and inputs (1.0.4)

The engine knows three modes. Settings (plugin, not formula): mode, glide time in seconds (0 to 10, 0 = off), pitch bend range in semitones (0 to 24, default 2), tuning A4 (400 to 480 Hz, default 440), voice count (1 to 32, default 16). All settings apply from the next block, never in the middle of a block.

| Input | Poly | Mono | Legato |
|---|---|---|---|
| `t` | Seconds since the key press of the voice | as Poly: every new key restarts the voice, `t` starts at 0 | keeps **running** on an overlapping key press, new at 0 only if no key was held before |
| `t_off` | 0 while held, then seconds since release | as Poly (the replaced voice fades out in 2 ms) | stays 0 on an overlapping key press and when falling back to a still held key, counts only after the last key is released |
| `gate` | 1 while the key is held | 1 while any key is held, restart of the voice on every change | stays 1 while any key is held, also on change |
| `note`, `vel` | Key and velocity | those of the currently sounding key | `note` changes **immediately** to the new key on transition (`freq` glides), `vel` keeps the value of the note that started the voice (no jump in Amp formulas, no click) |
| `freq` | Base frequency with pitch bend | as Poly | glides to the new pitch in the glide time |
| State (`integ`, `delay`, `smooth`, `hold`) | empty on every key press | empty on every key press (new voice) | keeps running on transition, empty only on the first key press after silence |

- **Mono:** one voice (with unison, all unison voices count as one), last key wins. Held keys lie on a stack. If the sounding key is released and another is still held, that one sounds (retriggered, with its own velocity). If a non-sounding key is released, it only leaves the stack. If the last key is released, the release phase begins (`gate` = 0). No glide.
- **Legato:** like Mono, but a key press while a key is held (and falling back to a held key) does not start a new note. The voice keeps playing and glides to the new pitch in the glide time (constant time, linear in semitones, independent of the interval). The first key press after silence does not glide. If a voice is only still ringing out (key released), a new key press starts a new voice, because there is nothing to tie to.
- **Poly:** every key gets its own voices, the oldest yield at the voice limit with a 2 ms fade-out (exactly 2 ms in samples, independent of the block size). Glide does not apply.
- **End of a released voice (E11, 27.12.2026):** A released voice ends when its Amp has been below 0.00001 for `32/48000` seconds (about 0.67 ms; 32 samples at 48 kHz, 64 at 96 kHz), at the earliest 10 ms after release, at the latest after 30 seconds. **Why in seconds:** With a fixed sample count it ended earlier at high rates, and a sound whose Amp closes between two steps lost its ring-out at 96 kHz.
- **Voice reserve (E10, 27.12.2026):** The plugin has 64 voices: 32 sounding plus up to 32 fading out. If all are taken and a new note needs one, the oldest fading voice is cut off immediately (without the rest of its fade-out); a sounding voice is never hit by this. **Why:** Every fading voice keeps computing for 2 ms. Without a fixed limit, with very many key presses at the same instant so many pile up that a block takes longer to compute than it lasts. The cut can click, but only occurs if within about 2 ms (10 ms when swapping whole patches) more voices are displaced than have room beside the sounding ones (so with 32 sounding, more than 32).
- **Fade-out (1.0.7):** The gain is `0.5 + 0.5·cos(π·k/L)` with `k` = number of samples already faded and `L` = length in samples (96 at 48 kHz): 1 at the first sample, slope 0 at both ends (no kink). It acts on the **output of the voice**, after unison crossover and pan. Reason: The 120 Hz crossover has a few milliseconds of tail; if one faded before it and freed the voice at the end of the fade-out, this tail would be cut off (step of about −33 dBFS with the pad). Voices that are not faded out stay bit-identical (the factor 1.0 changes no number).
- **Mode changes** apply from the next block. The key stack is emptied on a change. Voices that were held before are released by their own key as in Poly.
- **Pitch bend** (−1 to +1 times range) is smoothed with about 5 ms so that it does not crackle. `freq` contains it; an Osc slot with a Pitch slot as source also gets it (note + bend + semitones of the Pitch slot). The bend applies to all voices alike.
- **Tuning A4:** `freq` is `A4 · 2^((Note + Bend − 69) / 12)`, and `mtof`/`ftom` use the same A4. If you change A4 while playing, the pitch jumps immediately (no smoothing, because it is a setting and not a playing gesture).
- **Beat counter:** `beat` is the song position of the host while the transport runs. If the transport is stopped, an internal counter keeps running at the last known tempo (without a known tempo 120 BPM) and locks onto the host position as soon as the transport starts or the position jumps. The record flag of the host is never used. **Exception standalone app** (Maxx, 21.12.2026): The app has no host, its own transport is the only one. There “Stop” freezes `beat`, `beat_frac` and `bar` until “Start” (sets to 0) is pressed; the app opens with a running transport. In the plugin the rule above still applies. The language version stays 1: This changes no formula meaning and no patch format, only the transport behaviour of the app (the version rule requires a migration only for changed formula semantics). `bar` runs from 0 to the numerator of the time signature (default 4).

#### Block independence and patch swap

The sound must not depend on how the host splits time into blocks: the same sequence of notes gives bit-identical output with block size 1, 128 or 2048 (test with random blocks). This applies to notes (sample-accurate within the block), pitch bend, mod wheel, sustain pedal, glide, modes, voice stealing and beat counter. **The patch swap is exempt:** it happens at the start of the next `process()` call. The reason: A swap comes from a change in the user interface, not from the timeline of the host, and there is no “right” sample at which an operation would have to take place. When a project is loaded, the patch is set before the first block, therefore a bounce stays identical. Running voices keep their old patch to the end, new notes use the new one.

### Mod wheel and sustain pedal (1.1.1)

Two playing aids that almost every keyboard has. Both come as MIDI controllers (CC) from the host or the device. They are **not host parameters** (the list is frozen) and are not in the patch: They are a playing gesture, like the keys themselves.

#### Mod wheel: input `modwheel`

| Part | Definition | Why |
|---|---|---|
| Source | MIDI CC 1, value 0 to 127, mapped to 0 to 1 (`Wert / 127`). **Only the MSB**; CC 33 (LSB) is ignored in 1.1.1 | 127 steps are enough, because the smoothing blurs the steps (next row). Hardly any device sends the LSB. Whoever needs more gets it later, without a patch changing |
| Smoothing | First-order low-pass, **10 ms time constant, computed per output sample**, with the same formula as the morph controls: `s += (target − s) · (1 − e^(−1/(0.010 · sr)))` | A wheel jumps in steps of 1/127. Without smoothing you hear every step as a fine crackle (“zipper noise”) when the wheel controls a filter or a volume. Computed per sample, the sound stays independent of the block size |
| Scope | **Global**: one value for all voices and all MIDI channels (omni). There is **one** smoothing state, not one per voice | One hand, one wheel. New voices immediately see the current smoothed value, without starting at 0 (otherwise every note would sound different at the attack when the wheel is at the top). Channel separation belongs to MPE and comes later |
| Value range | 0 to 1, always finite | A formula may rely on this range, as with `vel` |
| Start value | **0** when loading the plugin, at `prepareToPlay` (sample rate or block size change) and after CC 121 “Reset controllers” | A wheel has no state the plugin could know before the first CC arrives. 0 is the rest position of most wheels |
| Patch change | The wheel keeps its value (no reset) | The wheel is in your hand, not in the patch. A preset change in the middle of playing must not suddenly change the sound |
| Roles | **All roles** may read `modwheel`, also Pitch and Note-Index (inputs of the Pitch role forbid only `freq`, `ph`, `x`, `s1`…`s8`; those of Note-Index likewise, see row “Inputs”) | The wheel is a pure playing value without dependency on other slots, therefore there is no reason for a restriction |
| Rate | In audio-rate slots per sample, in control-rate slots the value at the tick (like the other smoothed inputs) | The compute rate of a slot follows its role, not the input |
| Cost | Like a knob (one load), no surcharge | The value is computed once per sample for all voices |

#### Sustain pedal (CC 64)

**Pedal state:** Value 64 to 127 = down, 0 to 63 = up (threshold exactly 64, as the MIDI standard names it). The pedal is **global** (all channels). There are only these two states, no half pedal. At plugin start and after `prepareToPlay` it is up.

**Why a third voice state?** Without pedal a voice has two states: held (key down) and released (release running). The pedal turns “key released” into “not really released yet”. Therefore there are now three states:

| State | Key | Pedal | `gate` | `t_off` |
|---|---|---|---|---|
| held | down | any | 1 | 0 |
| **held by pedal** | up | down | **1** | **0** |
| released | up | up (or was already up at release) | 0 | counts up |

For every formula, a voice held by the pedal looks **exactly like a pressed key**. That is intentional: The voice keeps sounding like a held tone, without a patch having to know anything about the pedal. The transition from “held by pedal” to “released” happens in the sample in which the pedal arrives up, and is then a completely normal release (`gate` to 0, `t_off` starts at 0).

**Rules:**

1. **Releasing a key with pedal down:** The voice goes into “held by pedal”. Nothing changes in the sound.
2. **Releasing a key with pedal up:** as before, the voice is released. **Important:** Whether the pedal was down at release is decided by the moment of release. If the pedal is pressed only later, an already released voice does not come back (it fades out in release). This matches every piano.
3. **Pedal up:** All voices in “held by pedal” are released in the same sample. Keys that are still physically down stay held.
4. **Pedal down:** Nothing else. The currently held keys hold their voices beyond release from now on.
5. **Poly, striking the same key again while its voice is held by the pedal:** The held voice of this key is **released normally** (release, no choking, no 2 ms fade-out), and the key gets a **new voice**. Recommendation and reason: A restart of the same voice would have to reset its phase and the state of `integ`/`delay` in the middle of the tone and would click. A new voice is the same as any other key press and therefore already tested. Releasing the old one prevents voices from piling up with fast repeated notes and held pedal: At most one pedal-held voice per key (and unison group).
6. **Voice stealing (voice limit reached):** The order of whom a new note displaces is: (a) voices already in release (as before, if the core orders differently today, the existing behaviour applies first and the implementation reports the deviation), (b) voices “held by pedal”, the oldest first, (c) really played voices, the oldest first. **Reason:** A voice whose key is already up is missed less than one you are still pressing. The fade-out stays 2 ms.
7. **Unison:** All unison voices of a note are one unit. They go into “held by pedal” together and come out together, and they count individually towards the voice limit as before (rule 6 therefore displaces them individually, the oldest first, as with every voice stealing).
8. **Mono:** A pedal-held key **stays on the key stack** as if it were still pressed (state “held by pedal” of the key). The last key still wins. The voice does not leave the release phase as long as a key is pressed **or** held by the pedal. Pedal up: all keys held by the pedal leave the stack. If after that no key is physically down any more, the release begins (`gate` 0). If one is still down and it is not the sounding one, the sound jumps back to it (as with normal release of the topmost key, retriggered with its velocity). Striking the same key again means, as always in Mono: voice restarts (no special case, the key is then only once, at the very top, on the stack).
9. **Legato:** Like Mono, and a key held by the pedal counts as held for “overlapping key press”. With the pedal pressed, **every** new key press therefore ties to the sounding voice and glides (`t` keeps running, `gate` stays 1, state of `integ` and `delay` keeps running). That is the expected effect of a pedal in Legato mode; after pedal up the sound falls back to a still pressed key or releases.
10. **CC 123 “All notes off”:** All held and pedal-held voices are released normally (release, no hard cut). The pedal state is set to “up” in the process. A CC 64 with value 64 or more arriving later presses the pedal again. **Reason:** Hosts send CC 123 on transport stop so that nothing hangs; a pedal that stayed “down” would leave the next notes standing forever.
11. **CC 120 “All sound off”:** All voices are replaced with a 2 ms fade-out (as with voice stealing), pedal up. **Reason:** This is the “panic” command, it is to silence immediately without clicking.
12. **CC 121 “Reset controllers”:** Pedal up (so rule 3: pedal-held voices are released), `modwheel` to 0 (is smoothed softly, does not jump), pitch bend to 0 (also already smoothed). Held keys stay held. This is written in the plan (“all notes off and controller reset”) and is closely connected with the pedal.
13. **Transport stop and start:** no effect on pedal and wheel. Hosts send CC 123 and CC 64 with value 0 themselves if needed (see rule 10). Without this message the pedal stays where it is: The state belongs to playing, not to the timeline.
14. **Patch swap and mode change:** The pedal state stays. *(From Phase 3 on, `SPEC-preset-management-v0.1.md`, 9.1, applies instead for swapping whole patches, decided 23.12.2026.)* On patch swap, running voices keep their old patch to the end (rule from “Block independence and patch swap”), so also pedal-held ones. On mode change the key stack is emptied (old rule) and pedal-held **voices** stay held until the pedal is up; pedal-held keys in the stack are dropped with the stack, their voices are treated as “released by their own key” and therefore stay held by the pedal if it is down.
15. **Polyphony limit and cost:** Pedal-held voices are completely normal sounding voices and count towards the limit (voice count 1 to 32) and the cost. The voice count never depends on the pedal. A patch with a very long release and the pedal pressed occupies the voices until the pedal is up or they are displaced (rule 6).

#### Timing accuracy and block independence

- **Sample-accurate:** CC 1, 64, 120, 121 and 123 come with a time (offset in the block) like notes and take effect in exactly that sample. The pedal therefore also switches in the middle of a block, not only at the start of the block.
- **Same time:** Several events in the same sample run **in the order in which the host delivers them**. A note-off before a pedal-down in the same sample releases the voice, the reverse holds it. The core does not re-sort, otherwise the result would depend on the host.
- **Deterministic offline:** `modwheel` (smoothing per sample) and the pedal state are pure functions of event list and sample rate. The same sequence delivers bit-identical output with block size 1, 128 or 2048 and on bounce. The test with random blocks covers CC 1, 64, 120, 121 and 123.
- **Start of a bounce:** The plugin starts with wheel 0 and pedal up (see above). If the wheel or pedal in the project is already set before the start position, it is up to the host to send the state before the start (“chase”). The plugin does not guess it.
- **Standalone app:** Events from a MIDI device apply as in the plugin. Because not every user has a wheel or pedal, see section “Decisions (Maxx, 20.12.2026): mod wheel and sustain, 1.1.1”, item 5.
- **By MIDI channel:** CC 1 and 64 apply to all channels alike (omni). Incoming MIDI data are **checked and limited** by the core (values 0 to 127, other controllers ignored, as before): The fuzz test `checkEvents` is extended by these controllers.

### Filter, unison and output stage (1.0.5)

These are settings of patch and plugin, not formulas. The role Filter still delivers only the cutoff in semitones relative to the note.

| Part | Definition | Why |
|---|---|---|
| Filter type | Low-pass, high-pass or band-pass, a setting of the patch (default low-pass). State variable filter in the form of Zavalishin (TPT) | This form stays stable even when the cutoff changes quickly, and the three responses come from the same filter |
| Cutoff | Note times 2^(semitones/12), lower limit 20 Hz, upper limit 0.45 times sample rate. Pitch bend and glide act along, the unison detune does not | The filter follows the played pitch. Above 0.45 times sample rate the computation becomes inaccurate |
| Resonance | 0 to 1, the damping is `k = 2 − 2·min(resonance, 0.98)`, so quality Q = 1/k from 0.5 to 25. At 0 gain 0.5 (−6 dB) at the cutoff, Butterworth (−3 dB) at 0.293, at 1 quality 25 | There is no self-oscillation, the poles stay in the stable range for every cutoff. NaN and infinity never reach the output |
| Resonance on the macro (Maxx, 24.12.2026) | A macro can control the resonance: `min + m · (max − min)`, smoothed with 10 ms, also with held notes. The fixed resonance, in contrast, only affects newly struck notes. File: `SPEC-patchformat-v1.0.md`, format 5 | Turn up while playing; without smoothing, jumps of the automation would click |
| Gain at the cutoff | Low-pass and high-pass 1/k, band-pass exactly 1 | The band-pass is normalised to 1 at the cutoff, so that it does not get louder with the quality |
| Sample rate | The cutoff is at the same place at 44.1, 48 and 96 kHz (deviation at the cutoff below 0.001 dB, one octave beside it at most 0.3 dB against the analog curve) | The same patch sounds the same at every sample rate. The filter computes pre-warped (bilinear), therefore the cutoff is exact |
| Unison | 1 to 8 voices per note, detune 0 to 100 cents (total spread −x to +x), width 0 to 1. The voices count towards the limit. Level `1/√N`. Pan with constant power (−3 dB in the middle). Adjustable on the patch or on the synth (applies to new notes) | More than 8 voices cost compute time without sounding better |
| Start phases | Every unison voice has a fixed start phase from a table (voice 0 at 0). The same note sounds the same in every run and at every key press | Evenly distributed phases cancel out at detune 0 (8 voices spaced 1/8 turn give zero). The table is irregular and searched so that N voices for N = 2 to 8 come within at most 2.6 dB of `√N` |
| Mono bass | With width > 0 a crossover (Linkwitz-Riley, 4th order, 24 dB per octave, corner frequency 120 Hz) splits every voice. The part below goes equally loud into both channels, only the part above is distributed | Otherwise bass becomes weaker or cancels out in mono playback. Measured: side signal at 58 Hz and lower below −30 dB, at 77 Hz −19 dB, at 120 Hz −6 dB (corner frequency); the middle deviates at most 0.2 dB from that without width |
| DC filter | First-order high-pass at 5 Hz, **once on the sum** after all voices and before the limiter | It is linear, the sum of the results per voice would be the same, but with 2 instead of up to 64 filters. It sits before the limiter so that DC offset does not eat headroom |
| Master | In dB, −90 or less = silence, at most +12, default −6.02 dB (factor 0.5, headroom for the voice sum). Soft over about 10 ms so that it does not click | The user interface needs a master control, and a jump in level would click |
| Limiter | Soft knee without look-ahead (no latency): below half the ceiling nothing happens, above it `tanh` bends softly towards the ceiling, which is never exceeded. Ceiling adjustable from −24 to 0 dBFS, **preliminary default 0.891 = −1 dBFS** (value from the plan). **Switchable (1.0.8):** patch setting `limiter`, default on. Off = the stage is skipped, the output can go above 0 dBFS. On switching, a fraction (0 to 1) changes linearly in about 10 ms, computed on per sample (independent of the block size); in between, the output is the mix of unlimited and limited signal. The change takes effect at the start of the next `process()` call | It catches accidents and makes nothing louder. **Maxx sets the final level targets after the listening test** (package 9) |
| Protection | The sum is limited per sample to ±1e30, NaN becomes 0. Then master, DC filter, limiter (if on), and a final check lets only finite values through, also with the limiter switched off | Many huge voices can overflow float to infinity; the limit keeps the filter state finite and the result independent of the block size |

**Oscillation start: same / varying** (patch setting `start_phase`, default 0 = same; decided by Maxx on 24.12.2026). *Same* is the behaviour of the table above. *Varying* adds on every new key press per voice an offset (0 to just below 1 turn) to the start phase, **the same for all Osc slots of this voice** (their relation to each other stays) and its own per unison voice (in addition to the table).

| Question | Rule | Why |
|---|---|---|
| Where does the offset come from? | From the own random generator (SPEC v2 2.2) with **played key, unison voice and position of the key press in the song** (rounded to 1/960 beat). No clock time, no global state | Playback and offline bounce at the same place sound the same, at every block size |
| Clip moved in the song | It sounds slightly different, at the new place again the same every time | The position goes in. A repeated loop sounds the same in every pass |
| DAW stopped | The internal beat counter keeps running: Every key press is different, but not deliberately repeatable | Rule “with a stopped transport the internal counter counts” |
| Standalone app with stopped transport | The counter stands still; in addition the number of key presses since the start of audio output goes in | Otherwise the same key would start the same every time |
| What does not change? | `t`, `phasor()`, `noise()`, `randstep()` and the other random functions (they still depend only on slot, call, key and unison voice). Legato and glide: no jump, the voice keeps running | Only `ph` is “the oscillation” of the oscillator |
| Attack without click | With *varying* the volume never rises from 0 to 1 faster than in one control period (about 0.7 ms). An Amp formula that rises there anyway stays unchanged | A wave that starts in the middle of the oscillation would arrive with a jump with `gate` as Amp |
| Price | Wide sounds (unison) start with different loudness (with 7 voices sawtooth several dB from key press to key press) | The fixed table had been chosen precisely so that nothing fluctuates |

### Note-Index and scales (1.0.7)

The role **Note-Index** selects the step in a scale (or a chord), relative to the played note. This is the role for arpeggios: a slot that counts (`mod(floor(beat * 4), 4)` gives 0 1 2 3 0 1 …), and a scale that turns the number into a tone. At most one Note-Index slot may be in the patch (otherwise `SQN-P028`, as with Amp, Filter and Gate).

| Part | Definition | Why |
|---|---|---|
| Value | An integer: the result of the formula, rounded (`round`, half away from zero), limited to −1000 to 1000. Then limited to the steps −64 to 64. NaN becomes 0 | A step is an integer. Without a limit an absurd number could push the tone into a range that does not exist |
| Rate | Slow (control rate). The rounded value is **held** at every tick, not interpolated between the ticks | A ramp between two steps would play the tones in between. The step jumps at the tick, accurate to about 0.7 ms |
| Inputs | Everything except `freq`, `ph`, `x` and `s1`…`s8`: so `t`, `t_off`, `gate`, `beat`, `beat_frac`, `bar`, `note`, `vel`, `sr`, knobs and macros. Otherwise error `SQN-P035` | The slot sets the pitch and therefore runs **before all other slots** (no matter at which position it is). `freq` depends on itself, and another slot is not yet computed at this time. The rule can be relaxed in a later version |
| Read by others | Other slots may read `sN` of the Note-Index slot (forward as always). They see the held integer, also in audio-rate slots (no interpolation) | For example an accent on step 0 in the Amp formula |
| Scale and root | Two settings of the patch: `scale` (number in the table below, default 0 = Chromatic) and `scale_root` (0 to 11, 0 = C). Both integers. The plugin reads no key from the DAW | Decided in the plan (“scale quantiser”): key and scale apply globally and are set in the plugin |
| Rule | The played note counts as step `d0` = the next scale tone **at or below** it (in the key of the root). Step `n` is the scale tone `d0 + n`; past the last tone of an octave it continues in the next octave, negative steps go down (remainder and division with rounding down, no mirroring at 0). The offset in semitones is (tone `d0 + n`) minus (tone `d0`). **Step 0 is always exactly the played note**, even if it is not in the scale (then it keeps its distance to the tone below) | A note in the key is exactly its step, the arpeggio tones stay in the key. That step 0 is the played note keeps single notes unchanged. Integers compute the same on every system |
| Effect | The offset in semitones is added to the pitch of the voice, **before** pitch bend and Pitch slot: `freq = A4 · 2^((Halbton + Versatz + Bend − 69)/12)`. `freq` therefore contains it for **all** slots, the filter keytracking computation included, and an Osc slot with a Pitch slot as source adds the semitones of the Pitch slot on top. The pitch stays between 0 and 127 (MIDI), `note` stays the played note | Pitch slot and bend are small movements around the step (vibrato, drop), the index selects the tone |
| Glide (Legato) | The offset is computed relative to the **new** note as soon as it is struck; the glide brings the pitch to the new note, the offset comes on top as a jump (steps always jump, also with glide) | A step is a stair step, not a glide. The scale belongs to the note that is currently in force |
| Cost | The compute cost comes from the instructions of the formula (control rate) plus 1.0 ns per voice and output sample for holding, scale lookup and `freq` per sample. The surcharge is not measured separately but a cautious value (the cost of the formula itself is in the model) | The estimator shall never be below the measurement |
| Open | Scale strength 0 to 100 % and glide between steps (plan “scale quantiser”), the continuous input type, kick-on-root, chord mode from held MIDI notes and own tone lists do **not** belong to Phase 1 | The tone list comes from a table (`core/include/sqn/scale.h`) that can later be exchanged |

Table of scales (number = value of `scale`; new entries are only added at the end, otherwise old patches change their sound): 0 Chromatic, 1 Major, 2 Natural minor, 3 Harmonic minor, 4 Dorian, 5 Phrygian, 6 Pentatonic major, 7 Pentatonic minor, 8 Major triad (0 4 7), 9 Minor triad (0 3 7). Chords are scales with fewer tones: step 3 of a triad is the root one octave higher.

### Automatic oversampling factor (1.0.5)

If a Shaper slot does not set a factor (default), the compiler chooses one from the finished formula. The rule is fixed and depends only on the formula, not on the patch, the sample rate or knob values.

| Formula in the Shaper slot | Factor | Why |
|---|---|---|
| No distortion: only `+ − × ÷`, or functions that act only on time, knobs or control-rate slots (`x * exp(-t * 5)`) | 1x | Nothing creates new overtones |
| Soft distortion (`tanh`, `clamp`, `min`, `max`, `abs`, `sin`, `cos`, `exp`, `pow`, `tri`, `smoothstep` and similar) on the signal, **and** the largest number in the formula is at most 4. A product of two audio signals (ring modulation) also counts as soft | 2x | Light distortion creates few overtones, 2x plus ADAA is enough (measured for k = 3) |
| Soft distortion with a number above 4, or a knob `k1`–`k64` or macro `m1`–`m8` in the formula (counts as 30, the highest allowed strength, because one can turn it up while playing) | 4x | This is the default from the plan for distorting Shapers: 4x plus ADAA |
| A discontinuity on the signal: `sign`, `round`, `floor`, `ceil`, `frac`, `mod`, `select`, comparisons, `saw`, `sqr`, `wrapdist`, `hold` | 4x | Jumps create infinitely many overtones, ADAA does not help there |

- “On the signal” means: an argument comes from an audio-rate source (`ph`, `x`, an Osc or Shaper slot). `tau` counts as 6.28.
- 8x is never chosen automatically, it is the quality option and has to be set.
- An explicitly set factor (1, 2, 4, 8) always applies, in both directions. Even if it sounds worse than the automatic one, the user decides.
- Only Shaper slots have oversampling, for all other roles it stays 1x (a set factor of 2, 4 or 8 is still the error `SQN-P031`).
- The user interface shows the chosen factor (marked “automatic” in the patch).
- **Why not from the knob values:** The factor shall never change while playing, otherwise turning a knob would change the latency of the path and the state of the filters and it clicks.

### Aliasing above the passband (1.0.5, open point from the prototype closed)

The half-band filters of the oversampling are designed for 48 kHz. Their passband ends at 0.4167 times the sample rate of the slot, that is **18.4 kHz at 44.1 kHz, 20.0 kHz at 48 kHz, 36.8 kHz at 88.2 kHz and 40.0 kHz at 96 kHz**. Above that the level is lowered towards half the sample rate, not suppressed completely: overtones between the end of the passband and half the sample rate can fold back into this narrow band. At 44.1 kHz this is the range 18.4 to 22.05 kHz. Decided: The coefficients stay, because the audible range up to 18 kHz is protected at every sample rate and a separate set per sample rate multiplies latency, hashes and tests. The aliasing measure of the measurement tests counts up to 20 kHz.

Held copies in oversampling slots: `gate`, `freq`, `beat`, `beat_frac`, `bar` and control-rate slots change slowly and are held equal for the samples of the factor. This is not audibly distinguishable from interpolation, because each of these quantities can only have jumps at the base sample rate. `t` and `t_off` are exact (see above).

### Error IDs (1.0.3)

Every message from parser, validator and patch validator has a fixed ID in the format `SQN-P012`. The **P** stands for “parser and validator” (formula text and patch). Other areas get their own letters later (for example M for the MCP server), each with three digits.

Rules so that IDs stay reliable:

- An ID is never reused and never renumbered, even if the error is dropped. A dropped entry is kept in the `retired` list of the catalog. A test (`gen_errors.py --check`) fails if a number is missing or assigned twice. Up to the first release (before the first beta) renumbering is still allowed, afterwards no longer.
- A message states, following the pattern from the plan: what happened, where, what to do. Every ID has a help page in German and English.
- The core returns only the ID, the location (position and length in bytes) and the values of the placeholders. The user interface, the help and the MCP server get the texts from the catalog.

| New ID | Old | Meaning |
|---|---|---|
| `SQN-P001` | E101 | Unknown character |
| `SQN-P002` | E101 | Single `=` or `!` |
| `SQN-P003` | E109 | Square or curly bracket |
| `SQN-P004` | E108 | Digits after the decimal point are missing (`1.`) |
| `SQN-P005` | E108 | Number starts with a point (`.5`) |
| `SQN-P006` | E108 | Number too large |
| `SQN-P007` | E102 | Formula is empty |
| `SQN-P008` | E102 | Unexpected comma |
| `SQN-P009` | E102 | Closing bracket is missing |
| `SQN-P010` | E102 | Closing bracket in the wrong place |
| `SQN-P011` | E102 | Formula ends too early |
| `SQN-P012` | E102 | Operator is missing |
| `SQN-P013` | E102 | Value is missing |
| `SQN-P014` | E103 | Unknown name |
| `SQN-P015` | E103 | Unknown function |
| `SQN-P016` | E104 | Wrong number of arguments |
| `SQN-P017` | E104 | Function without brackets |
| `SQN-P018` | E105 | Formula text longer than 4096 characters |
| `SQN-P019` | E105 | More than 256 parts |
| `SQN-P020` | E106 | Nesting deeper than 32 |
| `SQN-P021` | E107 | Slot reads a slot that is not below it |
| `SQN-P022` | E110 | Too many different values (safeguard, cannot be triggered with today's limits) |
| `SQN-P023` | E110 | Too many intermediate values (safeguard, cannot be triggered with today's limits) |
| `SQN-P024` | E111 | Chained comparisons |
| `SQN-P025` | E112 | `x` or `ph` in the wrong role |
| `SQN-P026` | E113 | More than 16 stateful operators in one slot |
| `SQN-P027` | E120 | Patch has 0 or more than 8 slots |
| `SQN-P028` | E121 | Role twice (Amp, Filter, Gate) |
| `SQN-P029` | E122 | No Osc slot |
| `SQN-P030` | E123 | Invalid pitch source |
| `SQN-P031` | E124 | Invalid oversampling |
| `SQN-P032` | E125 | Delay memory of the patch too large |
| `SQN-P035` | new | Note-Index slot reads `freq` or another slot (1.0.7) |

### Slot off (bypass, 1.1.2)

Every slot can be switched off without deleting its formula. A switched-off slot “is not there”: It delivers its **neutral value**, and everyone who reads it sees this value. **Why a neutral value instead of muting:** A switched-off filter or Shaper shall pass the signal unchanged, not be silent. If “off” delivered 0 everywhere, a patch with a switched-off Amp would be mute and a switched-off Shaper a hole in the signal path.

**Decided (Maxx, 21.12.2026):** the neutral value per role, the short crossfade and the dimmed display (user interface).

| Role | Neutral value (switched off) | What a reader `sN` sees |
| --- | --- | --- |
| Osc | contributes 0 (silent) | 0 |
| Pitch | 0 semitones (pure note, also as pitch source of an Osc) | 0 |
| Amp | 1 (volume unchanged) | 1 |
| Filter | signal passes through unchanged | 0 (semitones) |
| Shaper | y = x (the signal that runs into the Shaper) | x |
| Gate | 1 (open) | 1 |
| Note-Index | pure note (step 0) | 0 |

**Rules:**

1. **No click (Decided, Maxx, 21.12.2026: short crossfade).** On switching, the slot moves in a short crossfade between “running” and “neutral”. *Approved (Maxx, 21.12.2026): 8 ms, linear, one weight per slot and sample.* The weight is computed per sample, so the result does not depend on the block size. The crossfade runs in the audio thread without lock and without memory allocation. If voices still hold an older patch (held note), they also hear the switch.
2. **Cost (Approved, Maxx, 21.12.2026).** A slot that is off for the whole block is **not evaluated** (it costs almost nothing), and the cost rule (section “Compute cost and voice count”) does not count it: cost display and highest voice count drop accordingly. State in this slot (`integ`, `delay`, `smooth`, `hold`, phase of an Osc) stands still as long as it is off, and continues from there when switched on. A filter that is off sets its filter state to 0.
3. **Amp off and the end of a voice (Approved, Maxx, 21.12.2026).** A switched-off Amp behaves like a patch without an Amp slot: After the key is released the voice fades out in 2 ms (as today without Amp), instead of being ended by the Amp envelope. If the Amp is switched off while a voice is just ringing out, it ends likewise. Why: With the neutral value 1 nothing would otherwise ever become silent, and the voice would hang for 30 seconds.
4. **Reading (`sN`) and nodes.** A slot that reads a switched-off one gets the neutral value from the table. A crossfade morph node also reads the neutral value. A parameter morph computes the formula of slot A in the node itself; from slot B it only takes the knob values. Its result is therefore changed neither by the switch of slot A (Approved, Maxx, 21.12.2026) nor by that of slot B (Approved, Maxx, 23.12.2026).
5. **Switched off stays switched off when moving.** The switch belongs to the slot (it travels along, also on a role change), not to the position.
6. **Host parameters (Decided, Maxx, 21.12.2026):** “Slot 1 On” to “Slot 8 On” (`slot1_on` to `slot8_on`), one switch each, default on, appended at the end of the frozen list (after the effects). **Assignment by position (s1 to s8), not by slot `id`.** A position without a slot: the parameter is there and does nothing. When a patch is loaded or changed, the parameters take over the state of the patch. Automation switches the slot with the same crossfade, within one block, without lock in the audio thread; like other host values it does not land in the undo history. A switch in the user interface reports itself to the host as a gesture, so that automation can be recorded. MIDI learn is not needed.

### Compute cost and voice count

Fixed limits per slot cannot guarantee the compute budget. Measured in the worst case: A patch that exhausts all limits lies at 1.5 times the budget with a 4x Shaper if it only uses cheap operations, and at 15 to 86 times with expensive functions such as `sin`, `exp` or above all `pow` (with an 8x Shaper up to 172 times). The reference patches lie far below (kick, bass and pad need 5 to 7 % of one core at 32 voices).

Therefore the validator estimates the cost of a patch from its instructions before playing it, and derives the highest voice count from that.

**Budget (decided on 19.12.2026):** 32 voices at 48 kHz and 128 samples below 25 % of one core of the M3 Pro. Per output sample that is 25 % of 1/48,000 s = **5208 ns for all voices together**.

**Unit:** The estimate computes in “ns per voice and output sample on the M3 Pro at 48 kHz”. This is a model, not a measurement at run time: The same patch gives the same number on every computer. Why so: The patch shall get the same number of voices everywhere (a preset then sounds the same on the Mac and on the Windows notebook), and a value measured at run time would fluctuate as soon as the computer does something else on the side.

**Cost of one voice** = safety factor 1.15 × (base cost of the voice 5.0 + sum over all slots + filter 9.0 if a Filter slot is there + unison crossover 7.5 if unison is greater than 1 and width greater than 0). Every slot costs:

- **Audio-rate slot (Osc, Shaper):** 2.2 plus the sum of the weights of its instructions, per sample. A Shaper with oversampling factor N computes its instructions N times per output sample, so the sum counts N-fold. In addition there is the oversampling chain (2x 3.0 / 4x 7.5 / 8x 27.5) and, per audio-rate slot read, an own upsampling (3.5 / 5.8 / 8.0).
- **Control-rate slot (Pitch, Amp, Filter, Gate):** 0.6 plus the sum of the control weights of its instructions, divided by the control period of 32 samples. A control instruction costs somewhat more per evaluation than an audio instruction per sample (call overhead for few values), but is only evaluated every 32 samples.
- **Weights of the instructions** (audio rate, ns per voice and sample, measured on the real engine; all other functions in the table in the core): `+ - * min max`, comparisons, `select`, `clamp` 0.2 · `abs` 0.35 · `/` 0.8 · `floor` 0.5 · `mod` 1.0 · `log` 1.6 · `exp` 2.2 · `sin` 2.2 · `cos` 2.3 · `tanh` 3.2 (with ADAA 7.5) · `sin1`, `cos1` 4.0 to 4.3 · `tan` 8.3 · `pow` 9.5. `pow` is thus about 47 times a cheap step, as predicted in the plan.
- **Stateful operators** (`integ`, `delay`, `smooth`, `hold`): 2.3 / 3.2 / 7.0 / 0.5. These are the measured values plus half, because the state of every voice and the delay memories (up to 1 MiB per voice) often no longer fit into the processor cache and the run time then fluctuates more.
- **Unison:** Every unison voice counts as its own voice. The cost of one voice applies to a single voice of the pool, the unison crossover (7.5) is added. A note with 8 unison voices therefore needs 8 of the allowed voices; if the patch allows fewer than 8, the note gets as many unison voices as are allowed.

**Safety factor and calibration:** The estimate shall not be below the measurement, otherwise there would be dropouts after all. It is set on 22 cases of the real engine (the ten cases of `sqn_bench --worst-case`, three cases with 16 state operators per slot, the three reference patches with variants and five typical patches). It is compared with the lowest of five measured values (the mean of nine runs per measured value; the computer is never completely idle, disturbances only make the measurement slower). Result: The estimate lies above the measurement in all 22 cases, most closely at 1.21 times, in the worst cases up to 1.6 times. The numbers and the measurement are in `core/README.md`; `sqn_bench --cost` repeats them. **Addendum 28.12.2026:** Measurement on further patches shows that those that compute almost only `pow` or `tan` reach the estimate or lie up to 5 % above it; at their limit they need about the whole budget of 25 %. The functions with new weights are priced at least twice as high as measured (`messwerte-phase5.md`, 1a). A test (`sqn_cost_tests`) pins the model numbers, so that a change of a weight is a deliberate decision.

**Voice count:** Highest voice count of the patch = budget divided by the cost of one voice, rounded down, at least 1 and at most 32. Effects that are switched on take their share from the budget first (`SPEC-effects-v1.0.md`, section “8. Computing budget”). At most as many voices are played as the smaller value of the setting “Voices” and this limit. The setting itself stays unchanged; if the patch becomes cheaper or the setting smaller, it applies again. If a patch changes to one with a smaller limit, the oldest voices yield with the 2 ms fade-out (as with every lowering of the voice count). The adjustment needs no memory and no lock.

**Message:** If the limit is smaller than the setting, SQN shows the patch **yellow** with the message `SQN-P034` (“Your patch is demanding: SQN plays at most N voices at the same time”). The message is a warning, not an error: The patch sounds as it is, only fewer voices play at the same time. With it the session (`Session::status().cost`) reports the cost per voice, the limit and whether it takes effect.

**Sample rate:** The same voice count needs twice as much compute time per second at 96 kHz as at 48 kHz. Therefore the **upper limit of voices applies for the sample rate of the host**: budget × 48,000 / sample rate divided by the cost of one voice, rounded down, 1 to 32 (44.1 kHz: somewhat more than at 48 kHz, 96 kHz: about half, 192 kHz: about a quarter). The synth computes it when the sample rate is set, and during operation with only one division (no memory, no lock); the session reports the limit for the current rate. Why only the limit and not the rejection: Whether a patch is valid must **never** depend on the sample rate (same principle as for the delay rule). A valid patch (cost up to 5208 at 48 kHz) therefore has at least one voice at every rate, at very high rates often only a few.

**Rejection:** A patch is **only rejected if a single voice already exceeds the whole budget** (cost of one voice above 5208). This is `SQN-P033`. The slot with the largest share of the cost is marked; as with every formula error, the last version that worked stays there (or `0`), and the other slots keep running.

**Limits of the model in version 1:**

- The budget applies to the M3 Pro. A slower computer is not adjusted for: there a patch with the full allowed voice count can need more than 25 % of one core. The computer is not measured, so that the same number applies everywhere.
- The unison setting that a caller puts over the patch on the `Synth` with `setUnison` does not go into the estimate (the product does not use it; the value comes from the patch).
- Proposal for later (not built): a control “compute budget” in the settings (for example 25 % as default, adjustable up to 100 %) that scales the budget. That is one line in the core.

### Morph nodes and XY pad (1.1.0)

**Status:** Approved (Maxx, 20.12.2026). Sources: `PLAN.md` (sections “morph block and XY pad”, “chaining”, “automation”, math review finding 11) and `PLAN-phase2.md`. Where the plan is silent, the decisions are at the end of the section (“Decisions”).

A node belongs to the patch, not to a slot: There are still exactly 8 slots. A node reads outputs of slots (or other nodes) and delivers its own output, which a later formula reads under a name (like `s1`).

| Node | Count | Inputs | Control | Output (name) |
|---|---|---|---|---|
| Morph node | up to 4 | 2 (A, B) | morph position `p` from 0 to 1 | `morph1` to `morph4` |
| XY pad | 1 | 4 (A, B, C, D) | `xy_x`, `xy_y`, each 0 to 1 | `xy` |

The sound still comes from the **last** Osc or Shaper slot. A node is not a sound output: If a morph is to be audible, a later Osc or Shaper slot reads it (for example slot 4 with the formula `morph1`). This is the same pattern as in the Final Boss (slot 3 is `s1 + s2`).

#### Roles and units

All inputs of a node have the same **unit** (section “Units per role”): Osc and Shaper count as one group “audio” (both −1 to 1, audio rate), Pitch, Amp and Filter are each their own group. The output has the unit and the compute rate of the group. **Gate and Note-Index are not allowed.** Mixed groups are the error `SQN-P036`.

**Why:** A blend of semitones with volume would be pointless. A gate is a yes-no decision and a note index an integer: the mean of two steps would be a value that neither of the two slots wanted. For that there is `select` in the formula.

#### Method 1: Crossfade (both inputs compute)

The node forms `out = gA · A + gB · B` with the weights `gA`, `gB` from the smoothed morph position `p`. At the ends, `p = 0` is exactly “only A” and `p = 1` exactly “only B”.

| Mix type (`mix`) | Weights | When |
|---|---|---|
| `equal_power` | `gA = cos(p · π/2)`, `gB = sin(p · π/2)` | different formulas. `gA² + gB² = 1` at every point |
| `linear` | `gA = 1 − p`, `gB = p` | same shape, after phase alignment |
| `auto` (default) | `linear` with the same shape, otherwise `equal_power` | finding 11 |

**Why two types (in simple words):** Two **independent** sounds (heartbeat and siren) do not add in volume but in power, that is, in the square. A straight blend (`1 − p` and `p`) would therefore drop by about 3 dB in the middle. With cosine and sine the sum of the squares always stays 1, the volume the same. Two **almost identical** sounds (the same sine with a different width) lie on top of each other after phase alignment and add in volume: there equal power would raise the middle by up to 3 dB, the straight blend stays equally loud. `mix` can be changed in the node (plan: “The user can switch”). `sin` and `cos` come from the own math library (bit-identical on Mac and Windows).

**Same shape:** Two slots have the same shape if they have the same role and their syntax trees **differ only in numbers that have a knob** (section “Constants and knobs”). Numbers without a knob (all typed numbers that hang on no knob, also 0, 1, 2 and exponents) must be equal. The plan speaks of “the same block type”; this checkable definition applies also now that blocks exist (science pack, Phase 3).

**Phase alignment (only Osc slots whose phase `ph` the node reads):** A slot that is not needed sleeps (section “Ends”). When an Osc slot wakes up, it takes over the **phase of the other input** (for the XY pad: of the input with the largest weight that is currently computing). After that both keep running with their own pitch source. **Why:** Two sines of the same pitch that start shifted against each other cancel out in the middle of the blend with a shift of half a turn. Because the phase is stored in turns (0 to 1), the alignment is a simple copy of the number. If there is no other running Osc input (for example the other one is a Shaper), the phase starts as at a note start.

#### Method 2: Parameter morph (one formula computes)

`method = params`: Both slots must have the **same shape**, otherwise `SQN-P038`. The node computes **one** formula, that of slot A, but every knob constant has the value `valueA + (valueB − valueA) · p`. The values are the current values of the knobs of A and B (so also their automation). Role, oversampling and ADAA are determined by slot A; those of B do not count.

**Why:** This sounds smoothest (a wide soft heartbeat turns steadily into the narrow hard one) and costs no additional compute time. **Why linear in the knob values:** The knobs are linear in the user interface; a morph that runs differently from the knob would be hard to understand (decision 7).

A slot computes “what is read”: If besides the parameter morph another formula reads `s_A`, A additionally computes with its **own** knob values; B only computes if something else reads it.

#### Control and smoothing

- **Morph position:** An own automatable host parameter `morph1` to `morph4` (0 to 1, default 0, appended at the end of the frozen list). In addition the node can have a **control formula** (a formula with the same rules as a control-rate slot, result clamped to 0 to 1). If it is set, it **replaces** the parameter; the user interface then shows the knob dimmed. The formula may read `t`, `beat`, `note`, `vel`, `gate`, `k`, `m`, `xy_x`, `xy_y` (this way a note turns from heartbeat to siren) and `s`/`mo` following the forward rule. It runs per voice.
- **Roles of the names:** `xy_x` and `xy_y` can be read everywhere (every role), like macros. `morph1` to `morph4` and `xy` can be read like `s1` to `s8`: in every role except Note-Index (the role runs before everything else, as with `SQN-P035`).
- **Smoothing of all morph controls:** Morph position (from parameter **and** formula), `xy_x` and `xy_y` run through a first-order low-pass with a **10 ms time constant**, computed **per voice and per output sample**: `s += (target − s) · (1 − e^(−1/(0.010 · sr)))`. With a time constant the smoothing is the same at every sample rate; computed per sample, the sound stays independent of the block size (rule “block independence”). **Why at all:** A control that jumps in steps (DAW automation, control formula every 32 samples) changes the weights abruptly, and that clicks. At a note start the smoothing begins **at the target value**, not at 0 (otherwise every key press runs once through the whole morph). How the weights are computed internally (per sample or per control tick with interpolation) is set by package 2, as long as they are continuous and block-size independent.

#### Ends: only one input is computed

If the smoothed position is within **1e-4** of an end, it is **snapped** to the end (exactly 0 or 1, the weight of the other input is then exactly 0). The input with weight 0 **sleeps**: its formula does not run. For the XY pad this applies per axis, only the corners with weight above 0 compute (in a corner one, at the edge two, inside four). The input wakes up as soon as the weight is above 0; its first weight is at most 1.6e-4 (about −76 dB), which is not audible.

A slot sleeps **only** if it (a) is read exclusively by nodes (not by another slot, not via `x`, not as `pitchSource`) and (b) contains **no stateful operator** (`integ`, `delay`, `smooth`, `hold`). **Why (b):** A sleeping operator would on waking either have empty state (then `integ(1)` would no longer be the time since note start, and the same patch would sound different depending on the knob path) or would have to keep computing (then sleeping saves nothing). The rule keeps the sound independent of the knob path (decision 3).

#### XY pad

Four inputs in the corners (reading order: **A top left, B top right, C bottom left, D bottom right**), the position `(x, y)` mixes them bilinearly, `x` to the right, `y` upwards (0 to 1).

| Mix type | Weight of the corners A, B, C, D |
|---|---|
| `linear` | `(1−x)·y`, `x·y`, `(1−x)·(1−y)`, `x·(1−y)` (sum always 1) |
| `equal_power` | cosine and sine per axis as in the crossfade, then multiplied: `cos(x·π/2)·sin(y·π/2)` etc. (sum of the squares always 1) |

`mix` and `auto` apply as in the crossfade (`linear` if all four have the same shape). **Why so instead of the square root of the linear weights:** The root would have infinite slope at the ends, an input would arrive immediately at high volume on waking. Cosine and sine rise gently. A pad without inputs (only the position as inputs `xy_x`, `xy_y`) is allowed; the corners are either **all four** set or none. Inputs of the corners are slots or morph nodes (no parameter morph over four inputs in 1.1).

#### Chaining: forward only

Every node has a **level**: the largest slot number among its inputs (for nodes as input their level counts). A slot `n` may only read a node if its level is **smaller than n**, otherwise `SQN-P037`. A morph node may only read slots and morph nodes with a **smaller number**, the XY pad reads slots and morph nodes, but no node reads the XY pad. So there is no loop, no feedback (as required in version 1), and the order of computation stays the sorted list of the plan. When slots are moved, the validator checks the rule again.

#### Compute cost and voice count

- **The voice count never depends on the position.** The validator computes the **worst case**: In the crossfade both inputs count in full, in the XY pad all four, even if they sleep at one end. **Why:** If the voice count depended on the position, a control pulled to the middle would need more compute time than the budget allows, exactly the dropouts the cost rule is meant to prevent. The saving at the ends is real relief for the processor, but no reason for more voices.
- **Parameter morph:** Slot A counts once, B only if something else reads it, A a second time if something else reads it (see above).
- **The node itself:** a fixed surcharge per node and voice (mixing, smoothing, phase alignment), in the weights table in the core (`core/src/cost.cpp`) and **measured**, not estimated. Safety factor 1.15 and calibration apply unchanged. A control formula costs like a control-rate slot.
- **Warning:** If a morph lowers the voice limit below the setting, the yellow message `SQN-P034` applies as before; a patch is rejected (`SQN-P033`) if one voice in the worst case exceeds the whole budget.

#### NaN, infinity and errors

- Every input of the node is **limited to ±1e30 before mixing, NaN becomes 0** (like the sum in the output stage). **Why:** A slot can deliver up to the float limit; two such values added would be infinity, and infinity times weight 0 gives NaN.
- A control formula with NaN sets the position to the last valid value (0 at note start); infinity is clamped to 0 to 1. The weights are always finite and at most 1.
- If an input slot has a formula error, it delivers as before the last working version or 0, the node keeps computing. If a node itself has an error (`SQN-P036` to `SQN-P038`), it delivers 0 and the patch otherwise keeps running, as with every formula error.
- If a patch changes during operation, the rule “patch swap” applies (section “Block independence”): running voices keep the old node, new notes the new one. For the change of a whole patch the exception from “Mod wheel and sustain pedal (1.1.1)”, rule 14 applies.

#### New error IDs (decided; texts and help pages are in the catalog)

| ID | Meaning |
|---|---|
| `SQN-P036` | Node inputs have different units or a role that is not allowed (Gate, Note-Index) |
| `SQN-P037` | Slot reads a node whose level is not smaller (forward rule), or a node reads a later one |
| `SQN-P038` | Parameter morph: the slots do not have the same shape |
| `SQN-P039` | Control formula of the node invalid (error in the text; position stays as last) |

Document rules (input points to a slot that does not exist; deleting a slot that a node reads) have their own `SQN-C` numbers (`SQN-C025` to `SQN-C027`). A slot that a node reads cannot be deleted until the node no longer needs it. In the canvas, “Delete slot” from `SPEC-user-interface-v1.0.md` applies since 25.12.2026: if the input of the node can move to another source, the slot is deleted; otherwise nothing is deleted and the message names the node. **Why:** As with bindings, no automation and no morph shall be lost silently.

#### Decisions (Maxx, 20.12.2026)

All ten recommendations of the draft version are accepted, except that the names are different (item 2). Also decided: the host parameters `morph1` to `morph4`, the control formula, the ban on deleting slots that a node reads, and the error IDs `SQN-P036` to `SQN-P039`.

1. **Morph nodes:** 4 (`morph1` to `morph4`). More can be appended at the end later, fewer cannot.
2. **Names in formulas:** `morph1` to `morph4` (output of the node), `xy`, `xy_x`, `xy_y`. **Not** `mo1`: that would be easy to confuse with the macro `m1`, and completion in the editor makes the long name cheap. `morph1` in a formula always means the **output** of the node; the position is in the host parameter of the same name and cannot be read in formulas.
3. **Slots with state never sleep.** This applies only to the saving, not to the voice count.
4. **No node as a direct sound output:** A pass-through slot (`morph1`) costs almost nothing and leaves engine and output stage unchanged.
5. **Corner order of the XY pad:** reading order (A top left).
6. **Smoothing time:** fixed 10 ms; adjustable only if the listening test demands it.
7. **Parameter morph:** linear in the knob values; logarithmic later as an additional option.
8. **The control formula replaces the parameter.** Whoever wants both builds a macro (`m1`) into the formula.
9. **Gate and Note-Index are not morph inputs** (can be relaxed later).
10. **Raise the format version only when needed:** `formatVersion` 2 only if the patch contains a morph or an XY pad that differs from the default. See `SPEC-patchformat-v1.0.md`.

### Constants and knobs

A typed number does **not** turn into a knob by itself (decision Maxx, 24.12.2026: A formula with ten numbers would at once have ten nameless knobs). Knobs come from `k1` to `k64` in the formula, from blocks, from templates and from the dice. Numbers that already hang on a knob keep their fixed identifier in the patch: If the text changes, unchanged numbers keep their knob and their automation. The earlier rule (every number except 0, 1, 2 and exponents gets a knob, pinning possible) no longer applies.

**Turning a number into a knob (decision Maxx, 24.12.2026).** Right-click on a number in the formula of a slot (keyboard: Shift+F10 with the text cursor in the number). Rules:

1. The number is replaced in the text by `k<n>`; `n` is the smallest knob that no formula reads, that hangs on no macro and no number, is not locked and not changed (value 0, without name, range 0 to 1). It stays without a name.
2. Value and default are the number. Range as with every number that takes over a knob: 0 to 1 or 0 to 10ⁿ. If the host (it stores 0 to 1 of the range) would not give the number back bit-exactly, the upper end is the next power of two.
3. A minus in front stays in the formula (`-0.5` becomes `-k3`, the knob is at 0.5).
4. Formula and knob are **one** undo step. Identifiers on numbers behind it move along.
5. **The sound is bit-exactly the same**, and this is checked before the change (compiled programs of both versions). A test turns every number of every factory preset and every template into a knob and compares the output sample by sample.
6. If SQN itself would choose a different oversampling (Shaper) or a different mix (morph node, pad) because of the knob, the previous one is entered as fixed.
7. The entry is locked, with the reason below it: The place would be computed differently (powers 0 to 4 are multiplied out, and what depends on that), the number already has a knob, a morph node needs it fixed, the patch would play fewer voices, the number is too large. No free knob or a formula error: The entry can be selected, the message is in the status line.

### Version in the patch

Every patch stores one language version for all its formulas (initially 1). A new version brings a migration and tests with old patches.

## Computation rules and the 15 pitfalls

All 15 findings of the math review are fixed here as a binding rule of the language: ten from the template formulas, five from existing sections of the plan. They are settled before the first code, because later they can only be changed with a migration.

### General computation rules

| Rule | Definition | Why |
|---|---|---|
| Division | A denominator with magnitude below 1e-9 becomes ±1e-9 (sign of the denominator, at exactly 0 it becomes +1e-9) | Division by zero would deliver infinity |
| log | Argument at least 1e-30 | log(0) is minus infinity |
| sqrt | Argument at least 0 | The root of negative numbers is not a number |
| pow | Integer exponent: the sign of the base stays. Otherwise the magnitude of the base. Base exactly 0: `0^0` = 1, `0^y` = 0 for y > 0, `0^y` for y < 0 like division by 0 (about 1e9) | A negative base with a fractional exponent is not a number. A knob that moves to 0 (`pow(k1, 0)`, `k1^(-1)`) must never deliver infinity |
| arcsin, arccos | Argument clamped to −1 to 1 | Rounding otherwise delivers 1.0000001 and thus NaN |
| mod and `%` | x − y·floor(x/y), result always from 0 to y, also for negative x | C++ rounds towards zero, then negative values are wrong |
| Emergency brake | If a result is nevertheless NaN or infinite, it becomes 0, the slot turns yellow: “Formula delivers invalid values” | NaN must never reach the output |
| Denormal numbers | Flush-to-zero in the audio thread, also on Apple Silicon | Tiny numbers compute 10 to 100 times slower |
| Phase | Turns 0 to 1, double precision, reduced after every sample. FM integrates, PM adds | Large phase values lose precision |
| Integrator `integ` | Starts at 0 for every note, upper limit ±10,000, internal state in double precision (decided on 19.12.2026) | A DC offset would otherwise let it grow endlessly. Above about 10,000 the value becomes too coarse in single precision (resolution at 10,000 about 0.001) |
| Highest frequency | Every block declares it, distorters also the degree of nonlinearity | The validator can detect undersampling |
| ADAA | In addition to oversampling for tanh, clip and wavefolder, with a fallback for tiny differences | Oversampling alone is not enough with strong distortion. Default for a distorting Shaper slot: 4x oversampling plus ADAA. 2x is enough for light distortion, 8x exists as a quality option (exceeds the compute budget at 32 voices) |
| Math library | Own functions from +, −, ×, ÷, precision about relative 1e-7, tested against mpmath | System libraries differ in the last digits |

**Rule for pow:** If the exponent is an integer, pow computes normally with sign: `(-2)^3` = −8, `(-2)^2` = 4. With a fractional exponent the magnitude of the base applies: `(-8)^(1/3)` = 2. An exponent counts as integer if it is exactly an integer. Thus `^` behaves with integer exponents as in school mathematics and still never delivers NaN.

**Rule for pow(0, y)** (decided on 19.12.2026): `0^0` = 1, `0^y` = 0 for y > 0, and `0^y` for y < 0 counts like `1 / 0` with the division rule: The denominator becomes ±1e-9, the result is finite and lies at about 1e9, never infinite. This applies only to a base that is exactly 0. It matters when a knob moves to 0, for example with `pow(k1, 0)` or `k1^(-1)`.

**Rule for `integ(x)`** (decided on 19.12.2026): The integrator sums `x` over time and starts at 0 for every note. Its value is limited to ±10,000, its internal state is kept in double precision. Why: If `x` has a DC offset, the value would otherwise grow without end. And above about 10,000 a number in single precision becomes too coarse, because at 10,000 the resolution is only about 0.001.

### Findings in the template formulas

| No. | Formula | Problem in the computer | Rule of the language |
|---|---|---|---|
| 1 | Heartbeat (Gauss) | Repetition via the fractional part cuts off the bell at the edge of the period, this gives a jump | `wrapdist(x, c)` = (x − c) − round(x − c), periodic curves compute with it |
| 2 | Water drop (Minnaert) | Delivers only a frequency (about 3.26 Hz divided by the radius in m), no wave | Block with radius as a course over time, runs as a pitch curve, phase is integrated |
| 3 | Siren (cosine) | If r jumps, the cosine jumps in the middle of the oscillation, it clicks | Frequency change always via integrated phase, never via a changed r in the cosine |
| 4 | Arpeggio (arcsin(sin)) | Through rounding sin lies just above 1, arcsin delivers NaN. Steps come as 0.9999999 | arcsin clamps, steps are rounded instead of truncated, built-in `tri()` without trigonometry |
| 5 | Roller coaster (piecewise) | Negative scale indices such as −7 round towards zero in C++, the octave is wrong | Scale indices with floor division and floor remainder. The jump at the end of the cycle belongs to the template |
| 6 | Piano 2^((n−49)/12) | Repeated multiplication with 2^(1/12) accumulates rounding errors | `mtof()` computes directly with exp2, A4 adjustable |
| 7 | Distortion tanh(k·sin)/tanh(k) | With k near 0, 0/0 results. With k = 27 almost a square, aliasing with high tones | Below k = 0.001 linear, k limited upwards to 30 (decided on 19.12.2026), in addition ADAA. Default is 4x oversampling with ADAA |
| 8 | 1/x sine | Highest instantaneous frequency about 1,240 Hz at 140 BPM, control rate samples too coarsely | The block names its highest frequency, the validator warns or raises to audio rate |
| 9 | Gravitational wave (chirp) | (t_c − t)^(−3/8) becomes infinite at t_c | Distance limited downwards, phase closed-form proportional to −(t_c − t)^(5/8), no integrator |
| 10 | Final Boss | Template names only the heartbeat, beats and seconds mixed up | Heartbeat controls volume and drive of a distorted oscillator. `beat` and `t` are separate inputs |

### Corrections to existing places in the plan

| No. | Place | Problem | Rule |
|---|---|---|---|
| 11 | Morph crossfade | Equal power after phase alignment raises the middle by up to 3 dB | Same block type after phase alignment: linear. Different formulas: equal power. Switchable |
| 12 | Level with unison | 1/√N only holds for random start phases | With phase reset (kick, percussion) 1/N applies, the limiter is only a safety net |
| 13 | Quantiser | Computing in Hz and a hard threshold lead to fluttering | In semitones, glide exponential in semitones, dead zone about 0.1 semitone, y = x + s·(q(x) − x), scale period as a parameter (12) |
| 14 | Chaos blocks | Library functions deliver different sequences on every system | Only +, −, × in double precision. Lorenz with RK4 and a fixed time step, output scaled with fixed constants to −1 to 1. Logistic: r from 3.57 to 4, value between 1e-6 and 1 − 1e-6 |
| 15 | Feedback (later) | Feedback can become unstable | Limiter such as tanh in the loop, gain below 1, random test. In version 1 the validator forbids cycles |

### Units per role

| Role | Input | Output | Rate |
|---|---|---|---|
| Osc | `ph` in turns, 0 to 1 | −1 to 1 | fast |
| Pitch | — | Semitones relative to the note, Hz only via `mtof()` | slow |
| Amp | — | linear 0 to 1, `db()` as an aid. Must define the ring-out after release | slow |
| Filter | — | Cutoff in semitones relative to the played note (keytracking). For a fixed cutoff the formula subtracts `note`, e.g. `69 - note` for 440 Hz. Type (low-pass, high-pass, band-pass) and resonance are settings of the patch, see “Filter, unison and output stage” | slow |
| Shaper | `x` from −1 to 1 | −1 to 1 | fast |
| Gate | — | 0 or 1, threshold 0.5 with hysteresis, about 0.45 and 0.55 | slow |
| Note-Index | — | integer, rounded (half away from zero), step in the scale; acts on the pitch, see “Note-Index and scales (1.0.7)” | slow |

## Decisions

All ten questions are decided on 19.12.2026. The assumptions of the draft are all confirmed (see below).

### Decisions of 19.12.2026

- [x] **1. Determinism:** Math library, random and chaos blocks are bit-identical on Mac and Windows, the output of the whole patch may deviate by less than −100 dB. Every built-in function uses the own math library.
- [x] **2. pow with a negative base:** With an integer exponent the sign stays (`(-2)^3` = −8), otherwise the magnitude of the base applies.
- [x] **3. Conditions:** Comparison operators and `select(c, a, b)` belong to the language.
- [x] **4. Constants as knobs:** ~~All numbers except 0, 1, 2 and exponents get a knob.~~ Replaced (decision Maxx, 24.12.2026): A typed number does not turn into a knob by itself.
- [x] **5. Connection Pitch to Osc:** Every Osc slot selects a Pitch slot as source, without a selection the note plus pitch bend applies.
- [x] **6. Filter cutoff:** Semitones relative to the played note, `note` helps with fixed values.
- [x] **7. Time signature:** From the DAW if all mandatory DAWs report it reliably, otherwise set in the plugin. Checked in the host test in Phase 0. **Decided:** Live and Logic report the time signature (test 19.12.2026), it comes from the DAW. The setting in the plugin remains as a fallback for hosts that do not report it.
- [x] **8. Computation precision:** Single precision, only time, beat and phase double. Measurement in Phase 0.
- [x] **9. `sr` with oversampling:** `sr` is the sample rate of the slot after oversampling.
- [x] **10. Limit values:** The upper limit of k is decided: k ≤ 30, because the curve is almost a square from about k = 27 and aliasing grows only by 3 to 6 dB with every doubling of k. Default for a distorting Shaper slot is 4x oversampling with ADAA (2x for light distortion, 8x as a quality option). Integrator upper limit (±10,000), limits per slot and cost rule are decided on 19.12.2026 (see sections Limits and Compute cost).

### Confirmed on 19.12.2026 (formerly assumptions)

All ten proposals of the draft are confirmed and apply as rules of language version 1.

| Area | Rule |
|---|---|
| Numbers | Exponent notation allowed, digit before the point mandatory |
| Names | Lowercase letters, case matters, no comments in version 1 |
| Precedence | `-2^2` = −4, `^` right-associative, comparisons cannot be chained |
| Inputs | `t_off` is 0 while held, `vel` and `m1`–`m8` from 0 to 1, Shaper input is called `x` |
| Functions | `sin1`/`cos1` in turns, `gauss`, `delay`, `smooth`, `hold` as names, `round` away from zero (rules of the stateful operators: section “Stateful operators”) |
| Rates | Control rate about every 32 samples, linear interpolation at the edge to audio rate |
| Limits | 256 nodes, depth 32, 32 intermediate values, 4096 characters, at most 16 stateful operators per slot |
| Gate | Hysteresis at 0.45 and 0.55 |
| Terms | “Baustein” is “block” in English, error identifiers follow the pattern `SQN-P012` |
| Division | A denominator of exactly 0 becomes +1e-9 |

By the way: CLAUDE.md names “8 role slots” and lists seven roles. That is no contradiction (8 slots, 7 roles), but it should be worded more clearly there.

## Decisions (Maxx, 20.12.2026): mod wheel and sustain, 1.1.1

All nine recommendations are accepted (Maxx, 20.12.2026). The questions are below with their reasoning; in each case the *recommendation* applies as the rule.

1. **Name of the input: `modwheel` instead of `mod`?** There is already the function `mod(x, y)`, and names of inputs and functions are a common, reserved namespace. An input `mod` would hide the function or lead to errors (`mod(x, 1)` would be ambiguous). *Recommendation:* `modwheel` (unambiguous, fits `morph1`, `xy_x`). Alternatively `mw`, but nobody reads that. The draft uses `modwheel`.
2. **14 bit (CC 33 as fine part)?** *Recommendation:* no in 1.1.1. 127 steps with 10 ms smoothing sound smooth, and hardly any device sends the LSB. Adding it later works without a patch change.
3. **Input for the pedal itself (`pedal`, 0 or 1)?** The plan names the sustain pedal among the “formula inputs”, but this draft leaves `gate` at 1 while the pedal holds, and therefore needs none. *Recommendation:* not now. Whoever wants pedal-dependent sound (e.g. resonance with pedal) gets `pedal` later as a pure addition, without anything breaking. Say so if you want it now; it would be global, 0 or 1, unsmoothed. **Addendum (decision Maxx, 24.12.2026):** The pedal as a formula input is dropped.
4. **The same key again with the pedal down (Poly):** release the old voice normally and start a new voice (rule 5), or let both keep sounding? *Recommendation:* as in the draft. Letting both sound piles up voices with fast repetitions, and voice stealing (rule 6) would have to intervene more often. A restart of the same voice would click.
5. **Standalone without wheel and pedal:** The plan says nothing about this. The test person has no DAW and probably no controller hardware. *Recommendation:* In the on-screen keyboard a vertical slider “Mod” (0 to 1) next to the pitch wheel and a switch “Sustain” (toggle, keyboard shortcut space bar). Both send the same internal event as a MIDI device (and are not saved like the other settings of the app, because they are playing gestures). Belongs to package 10 (standalone app).
6. **Reset the pedal on transport stop?** Draft: no, only CC 123 and CC 121 reset it (rules 10 to 13). *Recommendation:* leave it so. Hosts that send nothing on stop would otherwise abruptly release a deliberately held pedal (live playing, pause in the song). If in the live test a host leaves hanging voices, it is measured and decided anew.
7. **Voice stealing order (rule 6):** fading, then pedal-held, then played voices. *Recommendation:* so. If the core orders differently today (check during implementation), the existing behaviour stays for “fading” and only (b) is added.
8. **Controller reset CC 121 (rule 12):** The plan names it in the host test, but the task names only CC 1, 64, 120, 123. *Recommendation:* include it (same mechanics, little effort, some hosts send it at start).
9. **Host test:** In Live (VST3) check that CC 1 and 64 really arrive as MIDI (VST3 maps controllers partly via a mapping interface; pitch bend is an example that already works). Important, because the host parameters are frozen and **no** parameter for wheel or pedal may be added. *Recommendation:* own entry in the hand test window (package 12) and in the live script.
