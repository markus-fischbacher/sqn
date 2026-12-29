# Handoff: interpreter prototype (state 2026-12-19)

> **Historical (noted 2026-12-29):** the state, open points and next steps below are those of Phase 0. Current plan: [`docs/PLAN.md`](../../docs/PLAN.md).

> Moved to `core/` on 2026-12-19 (Phase 1, package 2a): library in `core/include/sqn/` + `core/src/`, tests `core/tests/` (target `sqn_core_tests`), bench `core/bench/`, tools `core/tools/`. Older paths in this file refer to `prototypes/interpreter/`. Only `app/` stays here.

Short note for the next session (for example Claude Code on Maxx's Mac) on where this work stands.
Read `README.md` in this folder first for build, benchmark and design details.

## Context outside this repo

- The full project plan (`docs/PLAN.md`, German), the formula language spec v1.0 (`docs/SPEC-formelsprache-v1.0.md`, released 2026-12-19)
  and the fixed rules (`CLAUDE.md` in the repo root) are in this repo. Key rules: talk to Maxx in German, code/comments/docs in English, plan first,
  build and test locally before every push, no fast-math, `-ffp-contract=off`, no `-march=native`,
  audio thread never blocks/allocates/locks, Apple Silicon only on macOS.
- Phase 0 = prototypes and measurements only.

## State

- `main` holds the prototype aligned with the formula language spec (draft v0.1, now released as v1.0) (PR #3, see open point 1), the UI
  look mockups `docs/look-*.html` (PR #4) and the first CI job (PR #5).
- Library, benchmark (`sqn_bench`), tests (`sqn_tests`, 20,405 checks) and the JUCE 9.0.7 app (`sqn_proto_app`,
  `-DSQN_BUILD_APP=ON`) build on the M3 Pro (AppleClang 21); tests pass. The app was built but not started.
- CI (then `.github/workflows/prototype.yml`, now `core.yml`) builds and tests on macOS arm64 (AppleClang) and Linux x86 GCC, and fails if a render hash differs from the reference below.
- The Shaper slot has oversampling (1, 2, 4, 8 per slot, polyphase IIR halfband cascade, latency 0) and first-order
  ADAA for `tanh` and `clamp` (see `README.md`, "Oversampling and ADAA"). Kick and bass use 2x + ADAA.
- M3 Pro, 32 voices, block evaluation, own math, ADAA on, after the oversampler/ADAA speed-up (`perf/oversampling-simd`):
  kick 3.3 / 5.7 / 9.8 / 19.1 % and bass 4.7 / 6.7 / 9.8 / 17.4 % for OS 1 / 2 / 4 / 8 (before the speed-up kick
  4.7 / 9.7 / 17.7 / 32.8 and bass 6.1 / 10.5 / 17.9 / 31.3; budget 25 %). pad (no Shaper) 4.1 %. Render hashes unchanged.
- **Release probe passed (2026-12-19), without notarization.** Tag `probe-v0.0.1` -> CI workflow `release-probe.yml` built the host test plugin (VST3 + AU, ad-hoc signed) -> unsigned `.pkg` installing into `/Library/Audio/Plug-Ins/{VST3,Components}` plus zip and SHA256SUMS -> GitHub pre-release `probe-v0.0.1`. Maxx downloaded the pkg in the browser (quarantine flag), installed it and loaded the plugin in Ableton Live.
- **Logic test passed (2026-12-19):** parameters, socket and time signature, all ok. **Phase 0 is complete on Apple Silicon (M3 Pro).** Next is Phase 1 (per `docs/PLAN.md`). All Windows parts stay deferred and must be done before Windows is supported.
- Aliasing, 5 kHz sine through `tanh(27 x)/tanh(27)`, strongest alias up to 20 kHz: OS 1 -17.5 dB (ADAA on: -27.0),
  OS 2 -25.9 (-44.4), OS 4 -36.2 (-57.0), OS 8 -55.6 (-80.5). The PLAN target (below -60 dB) needs 8x + ADAA here;
  at 1 kHz 2x + ADAA is enough (-71 dB).
- Render hashes (M3, own math): `kick 9e7f9d79ff714aef`, `bass 75e6e0111cd59feb`, `pad daa0d0cbc3e857d5`
  (before the block-size fix: `kick 1b99ad4b527cdc27`, `bass 2cd8687f406c2f2f`, `pad ce1279c8323505af`). The workflow has the
  new values; CI must confirm them on Linux x86 GCC. When a change alters the sound on purpose, update the hashes
  in the workflow together with README and this note.

- **Block-size independence: fixed.** The output used to depend on the host block size (found while adding oversampling).
  Causes: (1) uniform inputs were filled for `n` samples but an oversampled Shaper reads `n * factor`, so short blocks read
  stale values; (2) `t`, `t_off` and the beat counter were summed per chunk in double (rounding depended on the chunk
  length), now integer sample counters; (3) the first control tick rule applied to every tick of the first chunk, not
  only the first; (4) voices were released/freed at chunk ends (a voice freed a chunk later mixes differently and can
  take another slot, which changes the summing order), now the end is a sample-exact position (32 silent samples after
  release, fade reaching 0, 30 s); (5) the 1e-20 / 1e-30 filter-state cut-offs ran per chunk, removed (flush-to-zero
  covers denormals). Test: `testBlockSizeIndependence` (sizes 1 to 2048 and random, all patches, both executors, both
  math kinds). Open: patch swaps via `PatchExchange` happen at the start of `process()`, so their exact moment still
  depends on call boundaries (not part of the render-equality rule yet).

## Decisions by Maxx

- Code location: public repo `markus-fischbacher/sqn`, prototypes under `prototypes/`, changes via PR.
- Prototype scope: JUCE-free core library, console benchmark, small JUCE standalone; language subset only;
  reference patches kick, bass, pad (4x unison); 48 kHz, 128 samples, load in % of one core.
- **Compute budget (Rechenbudget):** 32 voices of the heaviest reference patch at 48 kHz / 128 samples under
  25 % of one M3 Pro core. Measured after the alignment: 2.8 to 4.2 % with block evaluation and own math; with the
  Shaper oversampling as defined in the reference patches (2x + ADAA) 10 to 11 %. Recorded in `docs/PLAN.md`.
- Windows measurements are set aside for now; work only on the M3 Pro. MSVC builds are untested.

## Open points

1. **Align with the formula language spec: done** (scope approved by Maxx). What changed:
   - `pow`: whole exponent keeps the sign, non-whole exponent uses `abs(base)` (`(-8)^(1/3) = 2`).
   - Comparisons `< <= > >= == !=` (lowest precedence, not chainable, error E111) and `select(c, a, b)`
     (a if c >= 0.5, else b, both branches computed). New opcodes in all executors, constant folding, disassembler.
   - `%` as `mod()`; division by |b| < 1e-9 uses +-1e-9 (quotient limited to +-3e38); `log` floor 1e-30.
   - Input `phase` renamed to `ph` (no alias), only readable in Osc slots (E112).
   - Rates: only Osc and Shaper at audio rate; Pitch, Amp, Filter, Gate at control rate with linear ramps. A
     control-rate slot reading a control-rate slot gets the tick values (not the delayed ramp).
   - Several Pitch slots; each Osc slot has `pitchSource` (-1 = plain note, else a lower Pitch slot, else E123) and
     its own double phase per voice.
   - Filter cutoff in semitones relative to the played note (keytracking); bass and pad formulas and knobs rewritten.
   - Precision checked: `t`, `t_off`, `beat` and phase are double until the float conversion at the interpreter
     input; nothing had to be fixed. Precedence (`-2^2 = -4`, `2^3^2 = 512`, unary `+`) already matched the spec.
   - Limit values (256 nodes, depth 32, 32 temporaries, 4096 characters) are now fixed in spec v1.0 as parser/compiler
     limits (they bound compile time, not CPU). The worst case was measured (`sqn_bench --worst-case`, README): limits
     cannot keep a patch inside the 25 % budget, so spec v1.0 has a cost rule instead (see Next steps).
2. **Licence: decided** (AGPL-3.0-only, `LICENSE` in the repo root, SPDX line in the README). CONTRIBUTING.md and
   SECURITY.md exist in the repository root.
3. **CI:** done for the prototype (see State). Windows/MSVC is not in the matrix yet; a Windows MSVC job is the planned next addition once Windows work resumes.
4. Own math is 20 to 40 % slower than Apple's libm on the M3 (faster on x86). Optional later optimization:
   check that Apple Clang vectorizes the own-math loops (`-Rpass-missed=loop-vectorize` on `src/sqn/exec.cpp`),
   cheaper polynomials, avoid computing both tanh branches.
5. **Pitch bend** is not in the prototype. Without a pitch source the Osc plays the plain note (marked with a
   `shortcut:` comment in `Synth::computePhase`); the spec says note plus pitch bend.
6. **`pow(0, y)`** (decided by Maxx 2026-12-19, written into spec v1.0): `0^0 = 1`, `0^y = 0` for y > 0, `0^y` for y < 0 is `1 / 0` under the
   division rule (= 1e9). Done in `ops.h` with tests. A tiny non-zero base (1e-30) with a negative exponent still
   goes the ordinary exp2/log2 path (finite, up to ~1.7e38), so it is not continuous with the 0 case; accepted.
7. **Function library of the spec** is mostly missing (`mtof`, `tri`, `saw`, `sqr`, `wrapdist`, `round`, `sign`,
   `ceil`, `frac`, `integ`, `delay`, `smooth`, `hold`, `exp2`, `log2`, `sin1`, `cos1`, ...), also `x` for Shaper,
   `beat_frac`, `bar`, the error ID format `SQN-P012` and knob assignment of constants.
8. Unsure: the control-rate ramp has one control period (about 0.67 ms) of delay per hop, as before. The spec
   only says "interpolate linearly". Control-rate slots reading control-rate slots use tick values to avoid
   stacking delays; check that this is what the spec means.
9. Unsure: the bass and pad filter knob values were chosen by ear-less estimate (same cutoff as before for note 48),
   not by listening. WAV renders old vs. new (notes 36, 48, 60, 72) were made for an A/B check; the new bass keeps
   the same RMS level across notes (the old one got darker upwards). Maxx still has to listen and adjust.

10. **Limits from the oversampling measurements (decided by Maxx on 2026-12-19: k <= 30, default 4x + ADAA):**
    - Upper bound for k in spec finding 7 (`tanh(k*sin)/tanh(k)`): **k <= 30**. From k = 27 on the tanh is nearly a
      square wave, so more k does not change the sound but adds about 3 to 6 dB aliasing per doubling.
    - Default oversampling for a distorting Shaper: **4x with ADAA**. At 5 kHz, k = 10 it gives -80 dB, at k = 27
      -57 dB (3 dB short of the -60 dB target; 8x gives -80 dB), and 32 voices cost about 10 % of one core
      (about 18 % before the speed-up), inside the 25 % budget. 2x + ADAA for mild drive (k <= 3: -94 dB at 5 kHz) or low notes; 8x as a "high quality"
      choice, it now fits the budget for 32 voices of one heavy patch (17 to 19 %, was 31 to 33 %).
    - Decided: the default 4x + ADAA accepts -57 dB in the 5 kHz / k = 27 worst case; the -60 dB target applies to
      the 8x quality option (PLAN sentence updated).
    - Still open after the decision: the prototype's reference patches still use 2x, the prototype has no automatic
      default factor yet. The oversampler is optimised (see below).
11. Unsure / not verified:
    - The up/down filters delay the Shaper path by 3 (2x), 4 (4x) and 5 (8x) base samples (peak of the impulse
      response). The IIR halfbands are causal and low-latency but not strictly minimum-phase, and the delay is not
      reported to the host. Decide whether that is acceptable for "latency 0".
    - Aliasing above 20 kHz is not removed (a harmonic at 25 kHz folds to 23 kHz); the table counts up to 20 kHz.
    - Filter coefficients are fixed for a 20 kHz passband at 48 kHz; at 44.1 kHz the passband ends at 18.4 kHz, at
      96 kHz and above oversampling is not needed.
    - Held (not interpolated) copies of `t`, `gate` and control-rate inputs inside oversampled slots; fine for slow
      values, a Shaper formula that uses a fast-moving `t` would see steps.
    - The oversampler is not SIMD: it is unrolled scalar code (allpass sections are serial in time, voices are rendered one
      by one), about 10 cycles of latency per section and sample is the floor. Real lanes would need cross-voice batching
      (engine restructuring, listed in the README). It was only measured on the M3 with AppleClang. Linux
      x86 GCC runs in CI (tests, hashes) but was not benchmarked.
    - ADAA turns `clamp(...)` inside a Shaper slot into a half-sample-delayed average too (see README).

## Next steps (suggested)

0. **Spec v1.0 is released** (2026-12-19). New Phase 1 topic: implement the **cost rule** (spec section "Rechenkosten und Stimmenzahl"). The validator estimates patch cost from the instructions (weights per function: cheap ops low, sin/exp/log/tanh medium, pow about 47x a cheap op; control rate much cheaper; Shaper oversampling factor), lowers the maximum voices automatically and shows the patch yellow, and rejects only if one voice alone exceeds the budget. Calibrate the weights on the real engine (the Phase 0 model under-predicts by 25 to 30 %). Also still to implement from the spec: `integ` bound of +-10,000 with a double state, 16 stateful operators per slot, 4096-character limit.

1. Maxx listens to the new bass and pad filter values (open point 9).
2. Open point 10 is decided (k <= 30, default 4x + ADAA, PLAN updated). Follow-ups: the reference patches still use 2x and the prototype has no automatic default factor yet; SIMD-optimise the oversampler.
3. Repository basics: done (`LICENSE`, `CONTRIBUTING.md`, `SECURITY.md` are in the repository root).
4. Optional: cross-voice SIMD for the halfband cascades (needs batching voices), oversampling for Osc slots. The cascade is already templated and unrolled.
