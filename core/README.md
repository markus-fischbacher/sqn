# sqn_core: language core of Sine Qua Non (formula synthesizer)

JUCE-free C++20 library: formula parser and checker, bytecode compiler, two executors (per-sample reference and
block/SIMD-friendly), own deterministic math, oversampling and ADAA, and a small voice engine. Taken over from the
Phase 0 prototype (`prototypes/interpreter/`, history kept) without behaviour change. Language spec:
[`docs/SPEC-formelsprache-v1.0.md`](../docs/SPEC-formelsprache-v1.0.md) (German, authoritative).

## Layout

| Path | Content |
| --- | --- |
| `include/sqn/` | public headers, included as `#include "sqn/engine.h"` |
| `src/` | implementation (`formula`, `exec`, `engine`, `patches`, `document`, `commands`, `session`) |
| `tests/` | `sqn_core_tests` (ctest): unit, fuzz, determinism, no-allocation, executor equality, block-size independence; `sqn_voices_tests`: voices, modes, glide, pitch bend, tuning, beat counter, events; `sqn_sound_tests`: filter response, unison, output stage, limiter, automatic oversampling; `sqn_measure_tests`: level, DC, clicks, sample rates, block sizes, aliasing sweep, reference renders (`tests/renders/`); `sqn_rtsan_tests`: process() in a real-time scope (RealtimeSanitizer with `-DSQN_RTSAN=ON`, clang >= 20) |
| `bench/` | `sqn_bench`: CPU benchmark, aliasing measurement, render hashes |
| `tools/` | `design_halfband.py` (halfband filter design), `gen_errors.py` (error catalogue generator), `sqn_render` (offline render CLI: patch + note script to WAV + report) with `render_lib.h` (renderer, BS.1770 loudness, true peak, WAV writer; also used by the measurement tests) |
| `errors/` | `errors.json`: the one source of all error IDs and texts (DE + EN) |
| `fuzz/` | fuzzing: seeded generator run (`sqn_fuzz_run`, ctest) and libFuzzer harness |

Targets: `sqn_core` (static library, alias `sqn::core`), `sqn_core_tests`, `sqn_bench`.

## Build, test, bench

Standalone, or via `add_subdirectory(core)` from the root project (call `enable_testing()` in the root so ctest sees the tests):

```sh
cmake -S core -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
build/sqn_bench --voices 1 --blocks 10 --mode block --math sqn   # render hashes
build/sqn_bench --quick                                          # about 20 s
build/sqn_bench --functions                                      # ns per call of every function (audio rate)
```

Operators with state (`integ`, `delay`, `smooth`, `hold`, at most 16 per slot, error SQN-P026; delay memory per patch SQN-P032): state lives per voice and slot
(`OpState`, reset by every note start), delay rings (0.1 s audio rate, 1 s control rate, sized at 192 kHz) are allocated with the compiled patch (`Patch::delayMem`), never on the audio thread.
`sqn_bench --functions` also prints their cost and the 16-per-slot worst case.

## Offline render tool and measurement tests (package 10)

```sh
build/sqn_render --patch kick --script "0 C2 100 1; 0.5 G2 90 1" --sr 44100 --block 256 --out kick.wav   # report (JSON) on stdout
build/sqn_render --patch my.sqnpatch --random-blocks 7 --report r.json
cmake --build build --target approve_renders    # re-approve core/tests/renders/*.json on purpose
```

Measured values, thresholds and reasons: [`docs/messwerte-phase1.md`](../docs/messwerte-phase1.md).

## Voices, modes, host transport (package 4, step a)

`Synth` plays the compiled patch. Spec details (what `t`, `t_off`, `gate`, `freq` mean per mode): [SPEC, "Stimmen-Modi und Eingänge"](../docs/SPEC-formelsprache-v1.0.md).

- **Settings** (any thread, atomics, no allocation; taken over once at the start of every `process()` call): `setVoiceMode(Poly|Mono|Legato)`, `setGlideTime(s)`, `setPitchBendRange(semitones)`, `setTuning(a4Hz)`, `setPolyphony(1..)`. Out-of-range values are clamped, NaN is ignored. Lowering the polyphony fades the oldest voices out at once (2 ms).
- **Events:** `process(l, r, n, const HostInfo*, const MidiEvent* events, int numEvents)`; events sorted by offset, applied at their exact sample (the block is split there). `noteOn/noteOff/allNotesOff/pitchBend` are the immediate form (same thread as `process()`). A NoteOn with velocity 0 is a NoteOff; notes are clamped to 0..127.
- **Voice limit:** the oldest voices yield with a fade of exactly 2 ms in samples (96 at 48 kHz), independent of the block size.
- **Mono/Legato:** note stack with last-note priority; Legato glides `freq` (constant time, linear in semitones) and keeps `t`, `gate` and all operator state running. Only Legato glides.
- **Pitch bend:** smoothed with a one-pole filter (about 5 ms), settles exactly on the target. `freq = A4 * 2^((semis + bend - 69) / 12)`.
- **Tuning A4:** `ExecContext::a4` reaches `mtof`/`ftom` in both executors (so they are never constant-folded); `freq` uses the same value. Changing it while playing steps the pitch.
- **Transport:** `HostInfo` (tempo, position in beats, playing, time signature numerator). While the host plays its position wins (a jump of more than 1e-6 beat snaps the counter); when stopped, the internal counter runs on at the last known tempo (else 120 BPM). The host's recording flag is never used. `Synth::beatPosition()` reads the counter.
- **Inspection:** `voiceInfo(i)`, `pitchBendSemitones()` (tests, voice display).

## Filter, unison, output stage, default oversampling (package 4, step b)

Spec details (German, authoritative): [SPEC, "Filter, Unison und Ausgangsstufe" and "Automatischer Oversampling-Faktor"](../docs/SPEC-formelsprache-v1.0.md).

- **Filter:** TPT state-variable filter (Zavalishin), type per patch (`PatchDef::filterType`: low-, high-, band-pass; band-pass is 1 at the cutoff). Cutoff from the Filter slot in semitones relative to the note, 20 Hz to 0.45 x sample rate, control-rate ramps. Resonance 0..1 gives damping `k = 2 - 2 min(res, 0.98)` (Q 0.5 to 25, never self-oscillating). Measured (`sqn_sound_tests`): gain at the cutoff is exactly 1/k (band-pass 1) at 44.1, 48 and 96 kHz (deviation < 0.001 dB), one octave either side within 0.3 dB of the analog response.
- **Unison:** 1 to 8 voices per note (count toward the polyphony), detune 0..100 cents (total spread), width 0..1, level 1/sqrt(N), constant-power pan. Values come from the patch or from `Synth::setUnison(voices, cents, width)` (atomic, taken over once per `process()`, for new notes; `useUnisonFromPatch()` gives control back). Start phases: fixed table per unison index (not random, not history dependent); evenly spaced phases would cancel at zero detune. With width > 0 each voice goes through a Linkwitz-Riley crossover at 120 Hz (4th order): the low part is added to both channels equally, only the high part is panned. Measured side/middle below 60 Hz: under -30 dB (-19 dB at 77 Hz, -6 dB at 120 Hz).
- **Output stage:** after the voice sum: master gain (`setMasterGainDb`, default -6.02 dB = 0.5, smoothed per sample over about 10 ms), one DC filter on the bus (5 Hz; the filter is linear, so this equals one per voice at 2 instead of up to 64 filters), soft limiter without look-ahead (`setLimiterCeilingDb`, default 0.891 = -1 dBFS; the final level targets are Maxx's decision after the listening test), final NaN/infinity guard. The per-sample clamp at +-1e30 before the filter stays: it keeps the DC filter state finite when many huge voices overflow float, and with it the output does not depend on the call split. The ceiling is a hard guarantee (clamp after the tanh).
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

## Error IDs and catalogue

Every error has a stable ID `SQN-Pnnn` (P = parser and checker, formula text and patch). The core returns only the ID, the position and the placeholder values (`Diagnostic`); the English `message` is rendered from the catalogue for logs. IDs are never reused or renumbered after the first release (retired IDs stay in `errors.json`, `gen_errors.py` checks it).

`errors/errors.json` is the single source. `python3 core/tools/gen_errors.py` generates `include/sqn/error_catalog.h` and the help pages `docs/help/{de,en}/errors/`. Never edit generated files; ctest (`sqn_error_catalog_generated`) fails when they are stale, and `sqn_error_catalog_tests` checks that every example produces its ID and every ID has both help pages. To add an error: add an entry with a new number (and raise `next_free`), run the generator, emit it with `makeDiagnostic(ErrorId::..., pos, len, {args})`.

## Fuzzing

See [`fuzz/README.md`](fuzz/README.md).

## Determinism rules (why)

The same patch must sound the same on Mac and Windows (within -100 dB), so:

- `-ffp-contract=off`, no fast-math, no `-march=native` (a fused multiply-add rounds differently from multiply then add).
- All math functions come from `sqn/math.h` (own polynomials), never from the C library, whose results differ between systems.
- The audio path never allocates, locks or blocks; NaN/infinity never reach the output.
- Output does not depend on the host block size: the same notes, bend, mode switches and host positions give bit-identical output for any split into `process()` calls (tests: sizes 1 to 2048 and random). **One exception, on purpose: the patch swap** (`PatchExchange`) happens at the start of `process()`. A swap comes from an edit in the UI, not from the host timeline, so there is no right sample for it; on project load the patch is set before the first block, so bounces stay identical. Running voices keep their old patch, new notes use the new one.
