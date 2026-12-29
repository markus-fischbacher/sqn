# sqn_core: language core of Sine Qua Non (formula synthesizer)

JUCE-free C++20 library: formula parser and checker, bytecode compiler, two executors (per-sample reference and
block/SIMD-friendly), own deterministic math, oversampling and ADAA, and a small voice engine. Taken over from the
Phase 0 prototype (`prototypes/interpreter/`, history kept) without behaviour change. Language spec:
[`docs/SPEC-formelsprache-v1.0.md`](../docs/SPEC-formelsprache-v1.0.md), language version 2 in
[`docs/SPEC-formelsprache-v2.0.md`](../docs/SPEC-formelsprache-v2.0.md) (German, authoritative).

## Layout

| Path | Content |
| --- | --- |
| `include/sqn/` | public headers, included as `#include "sqn/engine.h"` |
| `src/` | implementation (`formula`, `exec`, `engine`, `cost`, `scale`, `patches`, `document`, `commands`, `session`, patch file, canvas graph, effects, dice, blocks, presets, themes and more) |
| `tests/` | `sqn_patch_change_tests`: whole-patch changes under held notes, edits that never wait (patch swap below); `sqn_cost_tests` (cost rule), `sqn_core_tests` (ctest): unit, fuzz, determinism, no-allocation, executor equality, block-size independence; `sqn_voices_tests`: voices, modes, glide, pitch bend, tuning, beat counter, events; `sqn_sound_tests`: filter response, unison, output stage, limiter, automatic oversampling; `sqn_sustain_tests`: mod wheel and sustain pedal (CC 1, 64, 120, 121, 123), pedal state per voice, Mono/Legato stack, steal order, block independence; `sqn_noteindex_tests`: scale table, Note-Index pitch rules, block independence; `sqn_measure_tests`: level, DC, clicks, sample rates, block sizes, aliasing sweep, reference renders (`tests/renders/`); `sqn_effects_tests`: chorus, delay, reverb (bypass, block sizes, fuzz, tails, switching clicks, tempo sync, levels, patch file, cost); `sqn_rtsan_tests`: process() in a real-time scope (RealtimeSanitizer with `-DSQN_RTSAN=ON`, clang >= 20) |
| `bench/` | `sqn_bench`: CPU benchmark, aliasing measurement, render hashes |
| `tools/` | `sqn_levels` (preset level normalization), `design_halfband.py` (halfband filter design), `gen_errors.py` (error catalogue generator), `sqn_render` (offline render CLI: patch + note script to WAV + report) with `render_lib.h` (renderer, BS.1770 loudness, true peak, WAV writer; also used by the measurement tests), `sqn_dice_net_run` + `dice_net_report.py` (the 10 000 throws through the dice safety net), `sqn_dice_hoermappe` |
| `errors/` | `errors.json`: the one source of all error IDs and texts (DE + EN) |
| `include/sqn/mcp/`, `src/mcp/` | the MCP server without JUCE (library `sqn_mcp`, `docs/SPEC-mcp-v0.1.md`): HTTP, protocol, tools, token, sockets; `sqn_mcp_tests`, `sqn_mcp_tool_tests`, `sqn_mcp_fuzz_run`; tool texts in `reference/mcp_tools.json` (`tools/gen_mcp_tools.py`) |
| `fuzz/` | fuzzing: seeded generator run (`sqn_fuzz_run`, ctest) and libFuzzer harness |

Main targets: `sqn_core` (static library, alias `sqn::core`), `sqn_core_tests`, `sqn_bench`; `CMakeLists.txt` has all test and tool targets.

## Build, test, bench

Standalone, or via `add_subdirectory(core)` from the root project (call `enable_testing()` in the root so ctest sees the tests):

```sh
cmake -S core -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
build/sqn_bench --voices 1 --blocks 10 --mode block --math sqn   # render hashes
build/sqn_bench --quick                                          # about 20 s
build/sqn_bench --files list.tsv --voices 1,4,8,16,32           # block time of whole sounds; lines "label<TAB>file.sqnpatch"
build/sqn_sweep_tests --full                                     # every shipped sound at all sample rates and block sizes
build/sqn_bench --functions                                      # ns per call of every function (audio rate)
```

Operators with state (`integ`, `delay`, `smooth`, `hold`, at most 16 per slot, error SQN-P026; delay memory per patch SQN-P032): state lives per voice and slot
(`OpState`, reset by every note start), delay rings (0.1 s audio rate, 1 s control rate, sized at 192 kHz) are allocated with the compiled patch (`Patch::delayMem`), never on the audio thread.
`sqn_bench --functions` also prints their cost and the 16-per-slot worst case.

## Offline render tool and measurement tests (package 10)

```sh
build/sqn_render --patch kick --script "0 C2 100 1; 0.5 G2 90 1" --sr 44100 --block 256 --out kick.wav   # report (JSON) on stdout
build/sqn_render --patch my.sqnpatch --random-blocks 7 --report r.json
cmake --build build --target approve_renders    # re-approve core/tests/renders/*.json on purpose (reference patches and the first five factory presets; the bank: sqn_bank_tests --approve)
cmake --build build --target normalize_presets  # measure presets/factory (C3, velocity 100, 2 s) and write patch_gain_db (preset level) to the level targets
```

Measured values, thresholds and reasons: [`docs/messwerte-phase1.md`](../docs/messwerte-phase1.md).

## Cost rule (package 3)

Spec (German, authoritative): [SPEC, "Rechenkosten und Stimmenzahl"](../docs/SPEC-formelsprache-v1.0.md). `cost.h` / `cost.cpp`.

`compilePatch()` estimates the cost of one voice from the compiled instructions (`cost::estimate`) and stores it in `Patch::costPerVoice`
and `Patch::maxVoices`. The estimate is a deterministic model (no clock, no machine data): **model ns per voice and output sample on
the reference machine (M3 Pro, 48 kHz)**. Budget: 32 voices at 48 kHz / 128 samples under 25 % of one core = 5208 ns per output sample for all
voices (`cost::kBudget`).

- `cost = 1.15 * (voice 5.0 + audio slots 2.2 + control slots 0.6 + filter 9.0 + unison crossover 7.5 + Note-Index 1.0 + morph nodes and pad + instruction weights)`. An audio-rate
  instruction counts its weight per sample, in a Shaper at oversampling N N times (plus the halfband chain 3.0 / 7.5 / 27.5 ns and 3.5 / 5.8 / 8.0 ns per
  audio-rate slot it reads at 2x / 4x / 8x). A control-rate instruction counts its per-tick weight divided by the control period (32).
- Weights per instruction: `opCost(Op)` in `cost.cpp` (audio, control). Stateful operators have +50 % over the measured probe (state and delay rings fall out of the cache).
- `maxVoices = floor(5208 / cost)` clamped to 1..32 (defined at 48 kHz; also the basis of the rejection, which never depends on the sample rate). The cap in force scales with the host rate: `cost::voicesAtRate(cost, sr) = floor(5208 * 48000 / sr / cost)`, 1..32 (96 kHz about half, 192 kHz about a quarter); the Synth computes it per `effectivePoly()` call (one division, no allocation), `Session::setSampleRate()` / `setSynth()` make `status().cost` report it. The Synth plays at most `min(polyphony, maxVoices)` voices (`Synth::effectivePolyphony()`, no
  allocation; a patch swap to a patch with a lower limit fades the oldest voices out in 2 ms). `Synth::setCostLimit(false)` switches the rule off
  (measurements). Unison voices count (a note takes at most `maxVoices` of them).
- One voice over the budget (`cost > 5208`): `compilePatch` fails with `SQN-P033` on the slot with the largest share; in a `Session` the slot keeps its last good formula.
  `PatchDef::skipCostRejection` is for measurements only.
- `Session::status().cost` = `{costPerVoice, maxVoices, limited}`; if `limited` (limit below the Polyphony setting) `status().limitNote` is the yellow `SQN-P034`
  ("Dein Patch ist rechenintensiv: SQN spielt höchstens N Stimmen gleichzeitig"). A change of `limited` or of the limit sets `ChangeStatus`.

Calibration (local, Apple M3 Pro, Release, `sqn_bench --cost`; the machine was shared with builds, so each value is the lowest of five medians of nine runs):

```sh
build/sqn_bench --cost-ops        # weight per instruction, audio and control, measured and the table value; ADAA; stateful operators
build/sqn_bench --cost-structure  # voice, slot, filter, crossover, oversampling chain
build/sqn_bench --cost-check      # estimate vs measured for 22 patches, max voices, load at the allowed voice count
build/sqn_bench --cost-nodes      # morph nodes and XY pad (not part of --cost)
```

The table is the calibration of 2026-12-19, with the weights and the engine of that day. On 2026-12-28 the weights of the branch-free functions were lowered after the SIMD work of 2026-12-24 (new numbers: [messwerte-phase5.md](../docs/messwerte-phase5.md), 1a).

Estimate vs measured at 32 voices (ns per voice and sample; ratio = estimate / measured; max = allowed voices; load = measured load at that many voices, budget 25 %):

| Case | estimate | measured | ratio | max | load |
| --- | ---: | ---: | ---: | ---: | ---: |
| worst: realistic mix, cheap, Shaper 4x | 357 | 240 | 1.49 | 14 | 16.0 % |
| worst: realistic mix, cheap, Shaper 8x | 626 | 411 | 1.52 | 8 | 15.9 % |
| worst: realistic mix, expensive, Shaper 4x | 3144 | 2478 | 1.27 | 1 | 12.2 % |
| worst: realistic mix, expensive, Shaper 8x | 5558 | 4432 | 1.25 | rejected | (1 voice 21.8 %) |
| worst: realistic mix, expensive, deepest nesting, 4x | 3255 | 2612 | 1.25 | 1 | 12.4 % |
| worst: 8 Osc slots, cheap | 380 | 273 | 1.39 | 13 | 16.9 % |
| worst: 8 Osc slots, expensive | 4648 | 3480 | 1.34 | 1 | 16.9 % |
| worst: 1 Osc + 7 Shaper, cheap, 4x | 2037 | 1269 | 1.60 | 2 | 12.3 % |
| worst: 1 Osc + 7 Shaper, expensive, 4x | 17569 | 14235 | 1.23 | rejected | (1 voice 70 %) |
| worst: 1 Osc + 7 Shaper, expensive, 8x | 34519 | 27745 | 1.24 | rejected | (1 voice 132 %) |
| worst: 16 stateful per slot, realistic mix | 386 | 211 | 1.83 | 13 | 13.1 % |
| worst: 16 stateful per slot, 8 Osc slots | 533 | 268 | 1.99 | 9 | 11.3 % |
| worst: 16 stateful per slot, 1 Osc + 7 Shaper 2x | 1024 | 531 | 1.93 | 5 | 12.6 % |
| kick | 57.0 | 38.2 | 1.49 | 32 | 5.9 % |
| bass | 55.1 | 43.6 | 1.26 | 32 | 6.7 % |
| pad (unison 4) | 40.8 | 33.6 | 1.21 | 32 | 5.2 % |
| pad, unison 8 | 40.8 | 33.4 | 1.22 | 32 | 5.1 % |
| bass, Shaper 8x | 141.6 | 113.0 | 1.25 | 32 | 17.4 % |
| FM: 2 Osc, 4x Shaper, filter, unison 4 | 121.7 | 99.5 | 1.22 | 32 | 15.3 % |
| 6 pow in Osc, 2x Shaper with 3 pow | 161.8 | 133.4 | 1.21 | 32 | 20.5 % |
| stateful: smooth + integ + delay | 111.3 | 62.5 | 1.78 | 32 | 9.6 % |
| 8x oversampled drive | 139.3 | 104.0 | 1.34 | 32 | 16.0 % |

Re-measured on 2026-12-20 (Phase 2, package 13; three runs of `--cost-check`, Release, Apple M3 Pro, not idle: Live and the window server were running, load average about 3): every measured value is within about 5 % of the table above (largest change: pow-heavy 133.4 -> 138.2 to 140.3 ns, 8 Osc expensive 3480 -> 3440 to 3547 ns), all 22 maximum voice counts are unchanged, the lowest ratio is 1.15 to 1.17. The weights stay as they are.

The estimate is above the measurement in all 22 cases (lowest ratio 1.21; against the highest of the five repeats still at least 1.16). Reference patches keep 32 voices.
The "load" column is measured at the allowed voice count and stays under the 25 % budget in all limited cases. The estimate is deliberately generous for patches that are
mostly cheap instructions (linear model; the engine overlaps cheap instructions better). The model is not adapted to slower machines in version 1 (SPEC); the sample rate is (voice cap only).

Finding during calibration: the Phase 0 per-instruction probes (`--worst-case`, "Cost per bytecode instruction") counted 64 wrapped leaves, but the compiler merges
identical sub-expressions, so only about 14 distinct instructions ran: unary functions were measured 2 to 3 times too cheap (`sin` 1.4 instead of 3.7 ns,
`tanh` 1.9 instead of 5.4). `sqn_bench --cost-ops` counts the executed instructions in the compiled program. The old table in `--worst-case` is left as it was.

## Noise, chaos and the phase counter (language version 2)

Operators `noise() pink() randstep(rate) logistic(r, rate) lorenz(freq) phasor(f)`, spec (German, authoritative): [SPEC v2](../docs/SPEC-formelsprache-v2.0.md). Code: `include/sqn/random_ops.h` (the only place with their arithmetic, used by both executors and the curve preview), seeds in `compilePatch` / `Synth::startNote`.

- **Golden values:** `tools/ref_operators_v2.py` is an independent Python reimplementation; it writes `tests/operators_v2_golden.inc` (ctest `sqn_operators_v2_golden` checks that they agree), `sqn_operators_v2_tests` compares bit for bit. `tools/design_pink.py` checks (and with `--fit` re-derives) the values of the pink filter.
- **Patches:** `languageVersion` 2 is written only while a formula or control formula calls one of the names. A version 1 file that already had such a call (a typo then) keeps it unknown until another formula uses one (`Document::version1Formulas`).
- **Memory:** `OpState` grew from 48 to 120 bytes (seed, counter, 7 doubles); 16 operators x 16 units per voice, preallocated with the voice pool.
- **Cost** (`sqn_bench --cost-ops`, Apple M3 Pro, worst arguments, four runs; table value = measurement + 50 %):

| Operator | audio, ns per voice and sample: measured / table | control, ns per tick: measured / table |
| --- | --- | --- |
| noise() | 0.77 / 1.2 | not allowed |
| pink() | 5.1 / 7.7 | not allowed |
| randstep | 1.2 / 1.9 | 2.1 / 3.2 |
| logistic | 2.9 / 4.4 | 2.3 / 3.5 |
| lorenz (2000 / 100 Hz) | 31.8 / 48 | 43.6 / 66 |
| phasor | 3.0 / 4.6 | 1.3 / 2.0 |

A patch whose only expensive part is `lorenz` keeps 32 voices with one or two calls, 22 with four, 11 with eight. `--cost-check` on the added patches: estimate / measured 1.45 to 1.74.

## Band-limited waves (language version 2)

Operators `blsaw(ph) blsqr(ph, width) bltri(ph)`, spec section 5. Code: `include/sqn/waves.h` (reading), `src/waves.cpp` (the tables).

- **Tables:** 28 per wave with 1 to 1024 harmonics, 4096 floats each, saw and triangle: 918 532 bytes, shared by all voices and plugin instances. Built by the first `compileFormula` that uses a wave (about 10 to 20 ms on an M3 Pro), never on the audio thread; a plugin scan and a patch without these waves pay nothing.
- **Damping (L12, confirmed by ear on 2026-12-24):** one line, `waves::dampedAbove` (and its copy in `tools/ref_operators_v2.py`, then regenerate the golden file). Listening material for the three variants: `tools/hoermappe_wellen.sh` writes `build/hoermappe-wellen/`.
- **Measured** (`sqn_waves_tests`, 48 kHz): strongest alias of a held note at most -92 dB, everything but the wanted harmonics while gliding 10 Hz to 12 kHz at most -85 dB (goal -60 dB).
- **Known from the spec:** between q = 1024 and 1280 (about 19.5 to 15.6 Hz) the two largest tables are crossfaded (L19); a hard phase jump does not count as a high tone, the last frequency is held for that one sample (L18); `blsqr` falls from `2 * width - 1` to 0 above the limit.
- **Cost** (`sqn_bench --cost-ops`, Apple M3 Pro, three runs, steady and jumping phase): blsaw 6.1, blsqr 9.1, bltri 6.1 ns per voice and sample; table values are 50 % higher.

## Voices, modes, host transport (package 4, step a)

`Synth` plays the compiled patch. Spec details (what `t`, `t_off`, `gate`, `freq` mean per mode): [SPEC, "Stimmen-Modi und Eingänge"](../docs/SPEC-formelsprache-v1.0.md).

- **Mod wheel and sustain pedal** (SPEC 1.1.1): events `ModWheel` (CC 1) and `Sustain` (CC 64) carry the raw MIDI value 0..127 (clamped, NaN = 0), plus `AllSoundOff` (CC 120), `AllNotesOff` (CC 123) and `ResetControllers` (CC 121). `modwheel` is smoothed per sample (10 ms), one state for all voices; a voice the pedal holds keeps `gate` = 1 and `t_off` = 0 (`VoiceInfo::sustained`). Immediate API: `modWheel(v)`, `sustainPedal(v)`, `allSoundOff()`, `resetControllers()`. **Panic:** `requestPanic()` (any thread, atomic counter) does what CC 120 does and additionally fades the effects output out in 30 ms and clears the effect buffers (`EffectsChain::clear()`); CC 120 keeps the tails.
- **Settings** (any thread, atomics, no allocation; taken over once at the start of every `process()` call): `setVoiceMode(Poly|Mono|Legato)`, `setGlideTime(s)`, `setPitchBendRange(semitones)`, `setTuning(a4Hz)`, `setPolyphony(1..)`. Out-of-range values are clamped, NaN is ignored. Lowering the polyphony fades the oldest voices out at once (2 ms).
- **Events:** `process(l, r, n, const HostInfo*, const MidiEvent* events, int numEvents)`; events sorted by offset, applied at their exact sample (the block is split there). `noteOn/noteOff/allNotesOff/pitchBend` are the immediate form (same thread as `process()`). A NoteOn with velocity 0 is a NoteOff; notes are clamped to 0..127.
- **Voice limit:** the oldest voices yield (released ones first, then those only the pedal holds, then played ones) with a fade of exactly 2 ms in samples (96 at 48 kHz), independent of the block size.
- **Mono/Legato:** note stack with last-note priority; Legato glides `freq` (constant time, linear in semitones) and keeps `t`, `gate` and all operator state running. Only Legato glides.
- **Pitch bend:** smoothed with a one-pole filter (about 5 ms), settles exactly on the target. `freq = A4 * 2^((semis + bend - 69) / 12)`.
- **Tuning A4:** `ExecContext::a4` reaches `mtof`/`ftom` in both executors (so they are never constant-folded); `freq` uses the same value. Changing it while playing steps the pitch.
- **Transport:** `HostInfo` (tempo, position in beats, playing, time signature numerator). While the host plays its position wins (a jump of more than 1e-6 beat snaps the counter); when stopped, the internal counter runs on at the last known tempo (else 120 BPM). The host's recording flag is never used. `Synth::beatPosition()` reads the counter.
- **Inspection:** `voiceInfo(i)`, `pitchBendSemitones()` (tests, voice display).

## Filter, unison, output stage, default oversampling (package 4, step b)

Spec details (German, authoritative): [SPEC, "Filter, Unison und Ausgangsstufe" and "Automatischer Oversampling-Faktor"](../docs/SPEC-formelsprache-v1.0.md).

- **Filter:** TPT state-variable filter (Zavalishin), type per patch (`PatchDef::filterType`: low-, high-, band-pass; band-pass is 1 at the cutoff). Cutoff from the Filter slot in semitones relative to the note, 20 Hz to 0.45 x sample rate, control-rate ramps. Resonance 0..1 gives damping `k = 2 - 2 min(res, 0.98)` (Q 0.5 to 25, never self-oscillating). Measured (`sqn_sound_tests`): gain at the cutoff is exactly 1/k (band-pass 1) at 44.1, 48 and 96 kHz (deviation < 0.001 dB), one octave either side within 0.3 dB of the analog response.
- **Unison:** 1 to 8 voices per note (count toward the polyphony), detune 0..100 cents (total spread), width 0..1, level 1/sqrt(N), constant-power pan. Values come from the patch or from `Synth::setUnison(voices, cents, width)` (atomic, taken over once per `process()`, for new notes; `useUnisonFromPatch()` gives control back). Start phases: fixed table per unison index (not random, not history dependent; the patch setting `start_phase` = 1 adds a shift that depends on key, unison voice and song position); evenly spaced phases would cancel at zero detune. With width > 0 each voice goes through a Linkwitz-Riley crossover at 120 Hz (4th order): the low part is added to both channels equally, only the high part is panned. Measured side/middle below 60 Hz: under -30 dB (-19 dB at 77 Hz, -6 dB at 120 Hz).
- **Output stage:** after the voice sum: master gain (`setMasterGainDb`, default -6.02 dB = 0.5, smoothed per sample over about 10 ms), one DC filter on the bus (5 Hz; the filter is linear, so this equals one per voice at 2 instead of up to 64 filters), soft limiter without look-ahead (`setLimiterCeilingDb`, default 0.891 = -1 dBFS; switchable with `setLimiterEnabled(bool)`, default on: a switch crossfades over about 10 ms per sample, off bypasses the stage, the NaN/infinity guard stays, SPEC 1.0.8; the final level targets are Maxx's decision after the listening test), final NaN/infinity guard. The per-sample clamp at +-1e30 before the filter stays: it keeps the DC filter state finite when many huge voices overflow float, and with it the output does not depend on the call split. The ceiling is a hard guarantee (clamp after the tanh).
- **Default oversampling:** a Shaper slot with `oversample = 0` (default) gets 1x, 2x or 4x from the formula (`autoOversampleLog2`): none = no distortion on the audio signal, 2x = smooth distortion with numbers <= 4, 4x = larger numbers, any knob/macro (counts as 30), or a jump (`sign`, `floor`, comparisons, ...). 8x only by hand; an explicit factor always wins. Reference patches set 2x explicitly, so their hashes do not depend on this.

### Oversampling pass band and aliasing above it (decided: keep the coefficients)

The halfband filters were designed at 48 kHz; the pass band ends at 0.4167 x the sample rate:

| Sample rate | 44.1 kHz | 48 kHz | 88.2 kHz | 96 kHz |
| --- | --- | --- | --- | --- |
| Pass band ends | 18.4 kHz | 20.0 kHz | 36.8 kHz | 40.0 kHz |

Above it the level falls towards half the sample rate but is not removed, so harmonics between the pass band end and Nyquist can fold back into that narrow band (at 44.1 kHz: 18.4 to 22.05 kHz). The audible range up to 18 kHz stays protected at every rate, so the coefficients stay (one set per rate would multiply latency, hashes and tests); the aliasing measurement counts up to 20 kHz. In an oversampled slot `t` and `t_off` are exact at the oversampled rate; `gate`, `freq`, `beat`, `beat_frac`, `bar` and control-rate slots are held copies (they can only change at the base rate anyway).

### Latency: oversampling filter delay (decided: keep 0)

The IIR halfband filters of an oversampled Shaper slot delay the signal a little (not strictly minimum phase). Measured round trip (up then down), impulse peak and group delay at DC:

| Factor | Peak | Group delay | at 44.1 kHz | at 48 kHz |
| --- | --- | --- | --- | --- |
| 2x | sample 3 | 2.70 samples | 0.061 ms | 0.056 ms |
| 4x | sample 4 | 3.76 samples | 0.085 ms | 0.078 ms |
| 8x | sample 5 | 4.16 samples | 0.094 ms | 0.087 ms |

Decision: the plugin latency stays **0** and no delay is reported. The delay is below 0.1 ms, and every note passes the same path. The filters are unchanged.

Reference render hashes (must be identical on every compiler and CPU, CI checks them): `kick 9e7f9d79ff714aef`,
`bass 75e6e0111cd59feb`, `pad 27947519231769cb`. Changing them is only allowed on purpose and must be documented.
`pad` changed in package 4 step b (was `daa0d0cbc3e857d5`) on purpose: its unison voices now start from the fixed phase table and are split by the 120 Hz crossover. `kick` and `bass` did not change (filter low-pass path, limiter, DC filter and master gain give the same bits as before).
Benchmark details: [prototype README](../prototypes/interpreter/README.md).

## Note-Index, scales, fade-out (package 4, step c)

Spec details (German, authoritative): [SPEC, "Note-Index und Skalen (1.0.7)"](../docs/SPEC-formelsprache-v1.0.md).

- **Role `Role::NoteIndex`:** at most one per patch (`Patch::noteSlot`). Control-rate, the value is rounded (half away from zero) at every tick and held, no interpolation. It runs before all other slots (it may read time, beat, `note`, `vel`, `gate`, knobs and macros, not `freq` and not other slots: SQN-P035), so its step is part of `freq` for every slot. Code: `Synth::runNoteIndex`, `computeFreq(v, n, step)` in `engine.cpp`. Without a Note-Index slot `freq` is bit-identical to before (hashes unchanged).
- **Scales:** `scale.h` / `scale.cpp`, a table of interval lists (chromatic, major, natural/harmonic minor, dorian, phrygian, both pentatonics, two triads); settings `scale` and `scale_root` in the document (patch file: by name, missing = chromatic/C). `scale::stepOffset(scale, root, note, step)` is integer-only.
- **Fade-out of a stolen voice:** raised cosine, applied to the voice output after the unison crossover and pan (`renderVoice`). Test: `sqn_measure_tests` clicks for every built-in preset, no exemptions.
- `Synth::process()` carries `[[clang::nonblocking]]` (macro `SQN_NONBLOCKING`, empty for compilers without the attribute): RealtimeSanitizer (`-DSQN_RTSAN=ON`, clang >= 20) checks the real function. clang's static check (`-Wfunction-effects`) is not enabled: it would need the attribute on every private helper.
- Tests: `sqn_noteindex_tests`.

## Morph nodes and the XY pad (Phase 2, package 2)

Spec (German, authoritative): [SPEC-formelsprache, "Morph-Knoten und XY-Pad (1.1.0)"](../docs/SPEC-formelsprache-v1.0.md) and [SPEC-patchformat, section 3a](../docs/SPEC-patchformat-v1.0.md). Code: `engine.cpp` (compile: `nodePrePass`, `buildNodes`), `engine_nodes.cpp` (run), `cost.cpp`, `patch_file.cpp`, `document.cpp`, `commands.cpp`, `session.cpp`.

- **Names a formula can read:** `morph1`..`morph4`, `xy`, `xy_x`, `xy_y` (`program.h`: `kInMorph0`, `kInXy`, `kInXyX`, `kInXyY`). A slot at index n may read a node only if all its inputs are below n (SQN-P037, like `s1`..`s8`); a Note-Index slot reads no node (SQN-P035) but may read `xy_x`, `xy_y`. Node errors (P036 units differ, P038 parameter morph with different forms, P039 control formula) are warnings of the node: the patch builds and the node outputs 0 (`PatchCompileResult::nodeErrors`, `CompileStatus::nodes`).
- **Run order:** lazily, per voice and chunk (`ensureSlot`, `runNode`): a slot runs when something needs it, after its inputs. Positions are smoothed per output sample (one-pole, 10 ms, starts at the target at the note start), so nothing depends on the block size.
- **Sleeping:** an input with weight exactly 0 for the whole chunk is skipped (`Synth::sleptSlotRuns()` counts it). Only audio-rate slots without state (no `integ`/`delay`/`smooth`/`hold`, no ADAA, no oversampling) sleep; a slot that has state always runs, because the skipped samples would change what it does later. This is stricter than the spec on purpose. A slot that wakes up and reads `ph` takes the phase of its partner at the first sample with weight > 0.
- **Document and commands:** `Document::morphs[4]`, `Document::xy`; `SetMorph`, `SetXy`, `SetParam` with `ParamKind::Morph/XyX/XyY`; errors SQN-C025..C027. See `docs/commands.md`.
- **File:** format 2 only when a morph node exists or the pad is not the default; everything else is still written as format 1, byte for byte as before. The files of `tests/patch-archive/v2/` stay loadable for good.
- **Host parameters:** `morph1`..`morph4` are appended after the 64 knobs (frozen list); `xy_x`, `xy_y` now drive the pad. `slot1_on`..`slot8_on` (the slot bypass switches, by position) are the last 8 of the 107.
- **Cost:** measured with `sqn_bench --cost-nodes` (Apple M3 Pro, Release, three runs): crossfade node +5.4..5.6 ns per voice and sample, pad with 4 inputs +24.9..25.7 (of which 2.7 for the pad position), parameter morph +2.5..2.7 over the plain slot, `xy_x` read by a slot +2.7. Model values (before the safety factor 1.15): `morphNode` 5.6, `xyNode` 23.1, `paramNode` 2.7, `xyPosition` 2.7. The worst case counts every input in full (a sleeping input is not counted as saved).
- Tests: `sqn_morph_tests`.

## Effects (Phase 2, package 11)

Spec (German, authoritative): [SPEC-effekte](../docs/SPEC-effekte-v1.0.md). Code: `include/sqn/effects.h`, `src/effects.cpp`; wired in `Synth::renderChunk` (after the voice mix, before the output stage), `document.cpp` (19 `Setting`s, from `fxInfo()`), `host_params.cpp` (19 host parameters appended at the end of the frozen list), `patch_file.cpp` (format 3).

- **Chain:** Chorus -> Delay -> Reverb, then master gain, DC filter, limiter. All state is per sample, so the output is identical for every block size (`sqn_effects_tests`: 1/7/64/333/4096, with and without host tempo). Settings are taken over once per `process()` call (atomics, like all settings) and smoothed per sample.
- **Off costs nothing:** with all three off, `EffectsChain::process` returns before it touches a sample. An effect that is switched off fades out in 50 ms and then stops; one that gets silence for longer than its tail goes idle and wakes on the first sample above 1e-7.
- **Safety:** input is sanitised (NaN -> 0, clamp +-1e30) while any effect runs; a non-finite value inside an effect zeroes the wet signal and resets the effect at the end of the chunk. Delay feedback is clamped to 0.95. No allocation after `prepare()`.
- **Tail:** `effectsTailSeconds()` (-80 dB, at most 10 s) feeds `getTailLengthSeconds()`.
- **Cost:** `cost::effectsNs()` is taken off the voice budget (`voicesAtRate(perVoice, sr, fixedNs)`); the patch rejection (`SQN-P033`) ignores it. Measured with `sqn_bench --cost-effects` (Apple M3 Pro, Release, two runs, ns per output sample at 48 kHz): chorus 26.7..28.4, delay 9.1..9.4 (ping-pong the same), reverb low 17.9..18.2, normal 48.4..49.4, high 120.4..121.0, all three with reverb normal 85.8. Model values (measurement times 1.15, rounded up, `cost::effectsModel()`): chorus 32, delay 11, ping-pong 11, reverb 21 / 57 / 140. The model is above the measurement in every case.
- **File:** the 19 effect settings are written only when they differ from the default; format 3 is written only when one does. Files without a changed effect setting stay byte for byte as before. Archive: `tests/patch-archive/v3/`.
- **Host parameters:** appended after the morph positions (positions 81..99, version hints 81..99); the plan said "behind the macros", which would renumber a frozen list.
- Tests: `sqn_effects_tests`, `sqn_host_tests`, `sqn_ui_tests`, fuzzers, `sqn_rtsan_tests`.

## Error IDs and catalogue

Every error has a stable ID. `SQN-Pnnn` (P = parser and checker, formula text and patch) is described here; the other areas have their own
catalogue files with the same rules (`errors_*.json`: C commands, F patch files, B blocks, D dice, M MCP, R presets, T themes). The core returns only the ID, the position and the placeholder values (`Diagnostic`); the English `message` is rendered from the catalogue for logs. IDs are never reused or renumbered after the first release (retired IDs stay in `errors.json`, `gen_errors.py` checks it).

`errors/errors.json` is the single source. `python3 core/tools/gen_errors.py` generates `include/sqn/error_catalog.h` and the help pages `docs/help/{de,en}/errors/`. Never edit generated files; ctest (`sqn_error_catalog_generated`) fails when they are stale, and `sqn_error_catalog_tests` checks that every example produces its ID and every ID has both help pages. To add an error: add an entry with a new number (and raise `next_free`), run the generator, emit it with `makeDiagnostic(ErrorId::..., pos, len, {args})`.

## Fuzzing

See [`fuzz/README.md`](fuzz/README.md).

## Determinism rules (why)

The same patch must sound the same on Mac and Windows (within -100 dB), so:

- `-ffp-contract=off`, no fast-math, no `-march=native` (a fused multiply-add rounds differently from multiply then add).
- All math functions come from `sqn/math.h` (own polynomials), never from the C library, whose results differ between systems.
- The audio path never allocates, locks or blocks; NaN/infinity never reach the output.
- Output does not depend on the host block size: the same notes, bend, mode switches and host positions give bit-identical output for any split into `process()` calls (tests: sizes 1 to 2048 and random). **One exception, on purpose: the patch swap** (`PatchExchange`) happens at the start of `process()`. A swap comes from an edit in the UI, not from the host timeline, so there is no right sample for it; on project load the patch is set before the first block, so bounces stay identical. What the swap does is described in "Patch swap" below.

## Patch swap (Phase 3, package 7a)

The newest published patch wins; `PatchExchange::publish(patch, wholePatch)` replaces one that was not picked up yet. Rule: `docs/SPEC-presetverwaltung-v0.1.md`, 9.1.

- **Edit** (`wholePatch == false`, formula typing): running voices keep their old patch until they end, new notes use the new one. The `Synth` keeps every old patch a voice still plays (`old_`, sized by the voice pool), so **a newer version never waits for an old note**.
- **Whole patch** (preset, template, file, state load, undo or redo of those): all voices, releasing ones included, fade out in 10 ms (raised cosine) and keys that are down or held by the pedal restart in the same sample with the new patch, its voice mode and voice count (the last pressed keys win; Mono/Legato rebuild the note stack). The fading voices keep the knob, macro, morph, pad and bypass values from before the change, so new values cannot make them jump, and note-offs no longer touch them. Effects ring on.
- The mark travels as a counter in the patch (`Patch::wholeSerial`), so a whole change that a later edit replaces before pickup is still a whole change. `Session` sets it for `SetPatch` and `load()` (and their undo/redo); if such a patch cannot be compiled, the next publishable one carries it.
- **Order for publishers:** set the new settings and values on the `Synth` first, then publish a whole patch; the audio thread takes the patch before it reads them.
- Old patches go back through `retire()` (64 places) and are deleted by the UI thread in `publish()` / `collectGarbage()` (the plugin also calls it from its 30 Hz timer). If the list is full, the patch stays in the `Synth` and is tried again.
- During the 10 ms the old and the new voices are computed together (up to twice the normal voice cost).
