# Handoff: interpreter prototype (state 2026-12-19)

Short note for the next session (for example Claude Code on Maxx's Mac) on where this work stands.
Read `README.md` in this folder first for build, benchmark and design details.

## Context outside this repo

- The full project plan (`docs/PLAN.md`, German), the formula language spec (`docs/SPEC-formelsprache-v0.1.md`)
  and the fixed rules (`CLAUDE.md` in the repo root) are in this repo. Key rules: talk to Maxx in German, code/comments/docs in English, plan first,
  build and test locally before every push, no fast-math, `-ffp-contract=off`, no `-march=native`,
  audio thread never blocks/allocates/locks, Apple Silicon only on macOS.
- Phase 0 = prototypes and measurements only.

## State

- `main` holds the prototype aligned with the formula language spec draft v0.1 (PR #3, see open point 1), the UI
  look mockups `docs/look-*.html` (PR #4) and the first CI job (PR #5).
- Library, benchmark (`sqn_bench`), tests (`sqn_tests`, 20,205 checks) and the JUCE 9.0.7 app (`sqn_proto_app`,
  `-DSQN_BUILD_APP=ON`) build on the M3 Pro (AppleClang 21); tests pass. The app was built but not started.
- CI (`.github/workflows/prototype.yml`) builds and tests on macOS arm64 (AppleClang) and Linux x86 GCC, and fails if a render hash differs from the reference below.
- New M3 Pro results are in `README.md`: 32 voices, block evaluation, own math: kick 2.8 %, bass 4.2 %,
  pad 3.9 % of one core (budget 25 %). Per-sample / own math: kick 5.7 %, bass 7.0 %, pad 8.4 %.
- Render hashes (M3, own math) changed with the alignment: `kick ba9492368b697757`, `bass 21c0f0fbd9a02b03`,
  `pad ce1279c8323505af` (before: `12c493cac6e0239f`, `e4da88573636b183`, `dfe596423978728c`). The first CI run
  confirmed the same hashes on four builds (macOS arm64, Linux x86 GCC, Clang and GCC with AVX2; the matrix is now
  macOS arm64 and Linux x86 GCC), so the aligned prototype is bit-identical on arm64 and x86.
  When a change alters the sound on purpose, update the hashes in the workflow together with README and this note.

## Decisions by Maxx

- Code location: public repo `markus-fischbacher/sqn`, prototypes under `prototypes/`, changes via PR.
- Prototype scope: JUCE-free core library, console benchmark, small JUCE standalone; language subset only;
  reference patches kick, bass, pad (4x unison); 48 kHz, 128 samples, load in % of one core.
- **Compute budget (Rechenbudget):** 32 voices of the heaviest reference patch at 48 kHz / 128 samples under
  25 % of one M3 Pro core. Measured after the alignment: 2.8 to 4.2 % with block evaluation and own math (about 6x
  headroom for oversampling, ADAA and effects). Recorded in `docs/PLAN.md`.
- Windows measurements are set aside for now; work only on the M3 Pro. MSVC builds are untested.

## Open points

1. **Align with the formula language spec draft v0.1: done** (scope approved by Maxx). What changed:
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
   - Limit values (nodes, depth, temporaries) are unchanged; they are set after the Phase 0 measurements.
2. **Licence:** no `LICENSE` file yet; AGPLv3 is decided, "-only" vs "-or-later" is not. Part of the repository
   basics task (README, CONTRIBUTING, SECURITY.md).
3. **CI:** done for the prototype (see State). Windows/MSVC is not in the matrix yet; a Windows MSVC job is the planned next addition once Windows work resumes.
4. Own math is 20 to 40 % slower than Apple's libm on the M3 (faster on x86). Optional later optimization:
   check that Apple Clang vectorizes the own-math loops (`-Rpass-missed=loop-vectorize` on `src/sqn/exec.cpp`),
   cheaper polynomials, avoid computing both tanh branches.
5. **Pitch bend** is not in the prototype. Without a pitch source the Osc plays the plain note (marked with a
   `shortcut:` comment in `Synth::computePhase`); the spec says note plus pitch bend.
6. **`pow(0, y)`**: the prototype returns 0 for every y, also for y <= 0. The spec is silent; Maxx decides
   (alternatives: 1 for y = 0, or limit like the division).
7. **Function library of the spec** is mostly missing (`mtof`, `tri`, `saw`, `sqr`, `wrapdist`, `round`, `sign`,
   `ceil`, `frac`, `integ`, `delay`, `smooth`, `hold`, `exp2`, `log2`, `sin1`, `cos1`, ...), also `x` for Shaper,
   `beat_frac`, `bar`, the error ID format `SQN-P012` and knob assignment of constants.
8. Unsure: the control-rate ramp has one control period (about 0.67 ms) of delay per hop, as before. The spec
   only says "interpolate linearly". Control-rate slots reading control-rate slots use tick values to avoid
   stacking delays; check that this is what the spec means.
9. Unsure: the bass and pad filter knob values were chosen by ear-less estimate (same cutoff as before for note 48),
   not by listening. WAV renders old vs. new (notes 36, 48, 60, 72) were made for an A/B check; the new bass keeps
   the same RMS level across notes (the old one got darker upwards). Maxx still has to listen and adjust.

## Next steps (suggested)

1. Maxx listens to the new bass and pad filter values (open point 9).
2. Add oversampling and ADAA to the Shaper slot and re-measure against the budget.
3. Repository basics: `LICENSE`, CONTRIBUTING, SECURITY.md.
