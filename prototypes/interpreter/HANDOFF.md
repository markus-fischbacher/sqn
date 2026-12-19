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

- Branch `prototype/interpreter-benchmark`, pull request #1 against `main` (open, not merged).
  `main` only has a `.gitignore` commit.
- Library, benchmark (`sqn_bench`), tests (`sqn_tests`, 20,105 checks) and the JUCE 9.0.7 app (`sqn_proto_app`,
  `-DSQN_BUILD_APP=ON`) build and pass on Linux (GCC 13, Clang 18) and on the M3 Pro (AppleClang 21).
- M3 Pro results are in `README.md`. Render hashes are identical on arm64 and x86:
  `kick 12c493cac6e0239f`, `bass e4da88573636b183`, `pad dfe596423978728c`.

## Decisions by Maxx

- Code location: public repo `markus-fischbacher/sqn`, prototypes under `prototypes/`, changes via PR.
- Prototype scope: JUCE-free core library, console benchmark, small JUCE standalone; language subset only;
  reference patches kick, bass, pad (4x unison); 48 kHz, 128 samples, load in % of one core.
- **Compute budget (Rechenbudget):** 32 voices of the heaviest reference patch at 48 kHz / 128 samples under
  25 % of one M3 Pro core. Measured today: 4.2 to 4.7 % with block evaluation and own math (about 5x headroom
  for oversampling, ADAA and effects). Recorded in `docs/PLAN.md`.
- Windows measurements are set aside for now; work only on the M3 Pro. MSVC builds are untested.

## Open points

1. **Align with the formula language spec draft v0.1** (decided by Maxx, not yet in this code):
   - `pow`: keeps the sign for whole exponents, otherwise uses `abs(base)` (the prototype returns 0 for a negative
     base with a non-whole exponent).
   - Comparison operators and `select(c, a, b)` are part of the language (missing here).
   - Each Osc slot picks a Pitch slot as its source (default: note plus pitch bend); the prototype uses the one
     Pitch slot for all Osc slots.
   - Filter cutoff in semitones relative to the note (the prototype uses Hz).
   - Interpreter in float32, time/beat/phase in double; `sr` is the slot rate after oversampling.
   - Limit values (nodes, depth, temporaries) are set after Phase 0 measurements.
2. **Licence:** no `LICENSE` file yet; AGPLv3 is decided, "-only" vs "-or-later" is not. Part of the repository
   basics task (README, CONTRIBUTING, SECURITY.md, CI skeleton).
3. **No CI** yet.
4. Own math is 20 to 50 % slower than Apple's libm on the M3 (faster on x86). Optional later optimization:
   check that Apple Clang vectorizes the own-math loops (`-Rpass-missed=loop-vectorize` on `src/sqn/exec.cpp`),
   cheaper polynomials, avoid computing both tanh branches.

## Next steps (suggested)

1. Maxx reviews and merges PR #1.
2. Align the prototype with spec v0.1 (point 1 above), keep render hashes stable where semantics did not change.
3. Add oversampling and ADAA to the Shaper slot and re-measure against the budget.
4. Repository basics and a first CI job (macOS build + tests).
