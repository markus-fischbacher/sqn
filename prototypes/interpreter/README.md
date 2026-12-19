# Interpreter prototype and benchmark (Phase 0)

> **Moved on 2026-12-19:** the library, tests, benchmark and tools now live in [`core/`](../../core/README.md) (Phase 1, package 2a). This directory keeps this historical record and the optional JUCE listening app (`app/`). Paths below (`src/sqn/`, `bench/`, `tests/`, `tools/`) mean `core/include/sqn/` plus `core/src/`, `core/bench/`, `core/tests/`, `core/tools/`. The test binary is now `sqn_core_tests` (was `sqn_tests`).

This is a Phase 0 prototype for **Sine Qua Non (formula synthesizer)**. It answers one question from the plan:
**how many voices fit into how much CPU** with a small bytecode interpreter, and is block-wise (SIMD-friendly)
evaluation worth it? It is a measurement tool, not the product code.

It contains:

| Part | What it is |
| --- | --- |
| `src/sqn/` | JUCE-free C++20 library: formula parser and checker, bytecode compiler, two executors (per-sample and block), own deterministic math, oversampling filters, ADAA, a minimal voice engine |
| `bench/` | `sqn_bench`, a console benchmark with three reference patches, and the aliasing measurement (`--alias`) |
| `tools/` | `design_halfband.py`, the pure-Python design of the halfband filter coefficients |
| `tests/` | `sqn_tests`, unit tests, fuzzing, determinism and no-allocation checks |
| `app/` | `sqn_proto_app`, a small JUCE standalone app to listen and edit formulas (optional) |

## Build

Requirements: CMake 3.22 or newer, a C++20 compiler. The JUCE app downloads JUCE 9.0.7 at configure time.

macOS (Apple Silicon only):

```sh
cmake -S core -B build -G Xcode          # or: -G Ninja
cmake --build build --config Release
```

Windows (Visual Studio 2022, x64):

```bat
cmake -S core -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

To also build the JUCE app use `cmake -S prototypes/interpreter -B build -DSQN_BUILD_APP=ON`. On Linux the app needs the packages listed in JUCE's
`docs/Linux Dependencies.md`.

Run the tests: `ctest --test-dir build -C Release --output-on-failure`

## Run the benchmark

```sh
build/sqn_bench --csv results.csv          # full run, a few minutes
build/sqn_bench --quick                     # first look, about 20 seconds
build/sqn_bench --patch bass --voices 16,32 --mode block --math sqn
build/sqn_bench --voices 32 --mode block --math sqn --os 1,2,4,8 --adaa 1   # Shaper oversampling cost
build/sqn_bench --alias                       # aliasing table (a few seconds)
build/sqn_bench --worst-case                  # patches at the per-slot limits plus cost per instruction (about 1.5 minutes)
```

(With Xcode or Visual Studio the binaries are in `build/Release/`.)

Before measuring: plug in the power supply, close other programs, and on Windows select the "best performance"
power mode. Run it two or three times; the numbers vary by a few percent.

### What is measured

- 48 kHz, blocks of 128 samples. The budget per block is 128 / 48000 s = 2667 µs.
- **Load** = average time per block as a percentage of that budget **on one core**. 100 % means one core
  does nothing but this synth. The value in brackets is the 99th percentile (the slowest 1 % of blocks).
  Spikes there come from the OS more often than from the synth.
- **Voices** include unison voices. The pad patch plays 4 unison voices per note.
- **est.** extrapolates the voice count that fits into the budget (default 25 %, change with `--budget`) from
  the largest measured voice count.
- Four variants per patch:
  - `per-sample` vs `block`: classic interpreter (every instruction once per sample) vs block evaluation
    (every instruction runs over the whole block in one loop the compiler can vectorize).
  - `std-math` vs `sqn-math`: C library `sin`, `exp`, ... vs the project's own polynomial math.
- At the end the benchmark checks that per-sample and block mode produce bit-identical output, and prints
  **render hashes**. If the hashes on the Mac and on the Windows notebook are equal, both sound bit-identical.

### Reference patches (`src/sqn/patches.cpp`)

| Patch | Slots | Notes |
| --- | --- | --- |
| kick | Pitch (Gaussian drop), Amp (exponential), Osc (sine), Shaper (tanh, 2x oversampling, ADAA) | 21 instructions |
| bass | Pitch (delayed vibrato), Amp, Osc (saw + sine), Shaper (tanh, 2x oversampling, ADAA), Filter (keytracked, semitones) | 30 instructions, TPT low-pass |
| pad | Pitch (drift), Amp (slow attack), Osc (three partials), Filter (keytracked, semitones) | 28 instructions, 4× unison |

Every Osc slot of the reference patches names the Pitch slot `s1` as its pitch source.

## Results on the M3 Pro (2026-12-19, after the spec v0.1 alignment, before the Shaper oversampling)

Apple M3 Pro, AppleClang 21, arm64. Mean load, % of one core (p99 was close to the mean on this machine):

| Patch, voices | per-sample / std | per-sample / sqn | block / std | block / sqn |
| --- | --- | --- | --- | --- |
| kick, 16 | 1.9 | 2.8 | 1.0 | 1.4 |
| kick, 32 | 3.8 | 5.7 | 2.0 | 2.8 |
| bass, 16 | 2.8 | 3.5 | 1.7 | 2.1 |
| bass, 32 | 5.6 | 7.0 | 3.3 | 4.2 |
| pad, 16 | 3.1 | 4.2 | 1.7 | 2.0 |
| pad, 32 | 6.3 | 8.4 | 3.3 | 3.9 |

- 32 voices of the heaviest patch (block, own math) need 4.2 % of one core, far inside the 25 % budget.
- The numbers are 10 to 35 % lower than before the alignment, because Pitch, Amp, Filter and Gate now run at control
  rate. The first M3 table (before the alignment) had 4.2 to 4.7 % for 32 voices.
- Block evaluation is about 1.7 to 2× faster than per-sample evaluation (it was 2.5 to 3× when Pitch and Amp ran
  every sample; the remaining per-sample work is now mostly Osc and Shaper).
- Unlike on x86, the own math is 20 to 40 % slower than Apple's math library. It is still far inside the budget,
  and it is the price for bit-identical sound. Speeding it up is a later optimization.
- Render hashes: see "Oversampling and ADAA" below (the Shaper work changed kick and bass on purpose).

## Oversampling and ADAA in the Shaper slot (M3 Pro, 2026-12-19)

Each Shaper slot has two settings in the patch definition (`SlotDef::oversample` = 1, 2, 4 or 8, and `SlotDef::adaa`,
default on). Any other factor, or a factor on a non-Shaper slot, is error E124. The kick and bass patches use 2x plus
ADAA (see the comments in `patches.cpp`).

### Aliasing

`sqn_bench --alias`, or `alias::measure()` in `bench/alias_measure.h` (the tests use it too). A sine goes through
`tanh(k*x)/tanh(k)` rendered by the real engine at 48 kHz. 16384 samples, Blackman-Harris window. The odd harmonics
below Nyquist are wanted; the strongest other bin relative to the fundamental is the alias. Values in dB, lower is
better; "-93 to -96" is the measurement floor (window sidelobes), not a real value. Alias up to 20 kHz, ADAA off | on:

| f0, k | OS 1 | OS 2 | OS 4 | OS 8 |
| --- | --- | --- | --- | --- |
| 5 kHz, k = 27 | -17.5 \| -27.0 | -25.9 \| -44.4 | -36.2 \| -57.0 | -55.6 \| **-80.5** |
| 5 kHz, k = 10 | -18.6 \| -28.8 | -33.2 \| -51.9 | -57.6 \| **-79.9** | -90.6 \| -91.1 |
| 5 kHz, k = 3 | -30.7 \| -42.1 | -74.4 \| **-93.8** | floor | floor |
| 1 kHz, k = 27 | -33.3 \| -39.5 | -57.8 \| **-71.1** | floor | floor |
| 1 kHz, k = 10 | -49.8 \| -56.1 | floor | floor | floor |
| 1 kHz, k = 3 | floor | floor | floor | floor |

(The 1 kHz row is 1013 Hz, so the aliases do not land on the harmonics.) Bold: first setting below -60 dB.
More k at ADAA on (5 kHz): k = 50 gives -26.6 / -43.4 / -53.2 / -69.3 and k = 100 gives -26.4 / -43.2 / -51.7 /
-64.6 for OS 1 / 2 / 4 / 8. Above k = 27 the tanh is already nearly a square wave; more k only adds about 3 to 6 dB
of aliasing per doubling.
The measurement over the whole band is worse (about -28 dB at 5 kHz, k = 27, for every factor): the 5th harmonic at
25 kHz folds to 23 kHz, a halfband filter cannot separate 23 kHz from 25 kHz, and that component stays above
20 kHz. The table counts what is audible (up to 20 kHz); `--alias` prints the whole-band value in brackets.
The PLAN target "5 kHz, k = 27 below -60 dB" is met with 8x plus ADAA (-80.5 dB), not with 4x (-57.0 dB).

### CPU, 32 voices, block evaluation, own math (mean load, % of one core; budget 25 %)

| Patch | OS 1, ADAA off | OS 1 | OS 2 | OS 4 | OS 8 |
| --- | --- | --- | --- | --- | --- |
| kick, before the SIMD work | 3.1 | 4.7 | 9.7 | 17.7 | 32.8 |
| kick | 3.1 | 3.3 | 5.7 | 9.8 | 19.1 |
| bass, before the SIMD work | 4.4 | 6.1 | 10.5 | 17.9 | 31.3 |
| bass | 4.4 | 4.7 | 6.7 | 9.8 | 17.4 |
| pad (no Shaper) | 4.1 | | | | |

The columns OS 1 to 8 have ADAA on. Runs vary by about 5 % (the "before" rows were measured on the same machine
right before the change, 2026-12-19). With 4x + ADAA the cost went from about 18 % to about 10 %, so 32 voices of
the heaviest reference patch fit the 25 % budget with 2.5x headroom, and 8x (17 to 19 %) now fits too. Per-sample
mode is not optimised (it is the reference, not the product path).
Cost split at 4x (bass, 32 voices): the formula itself at 4x rate about half, the two halfband cascades about 1.3
points, ADAA about 1 point.

Render hashes (M3, arm64, AppleClang, own math): `kick 9e7f9d79ff714aef`, `bass 75e6e0111cd59feb`,
`pad daa0d0cbc3e857d5` (before the block-size fix: `1b99ad4b527cdc27`, `2cd8687f406c2f2f`, `ce1279c8323505af`).

The output does not depend on how the host splits the audio into `process()` calls: the same note events at the same
sample positions give bit-identical output for any block sizes (tested with 1 to 2048 and random sizes). Everything that
runs over time is counted in whole samples per voice (`t`, `t_off`, control ticks, beat, voice end).

### Worst case at the per-slot limits (`--worst-case`, M3 Pro, 2026-12-19)

Every formula has exactly 256 nodes and reads only varying inputs (nothing is folded away). 32 voices, block mode, own
math. The budget is 25 % of one core = 163 ns per voice and output sample. Ableton Live was running during the
measurement, so expect about +-10 %.

| Case | Load | x budget |
|---|---|---|
| realistic mix (Pitch, Pitch, Osc, Shaper 4x+ADAA, Amp, Filter, Gate, Pitch), cheap ops | 35 % | 1.4 |
| same, Shaper 8x+ADAA | 61 % | 2.4 |
| same, expensive ops (sin exp log tanh pow ...), Shaper 4x+ADAA | 366 % | 15 |
| same, Shaper 8x+ADAA | 659 % | 26 |
| same, expensive, deepest nesting (32) | 387 % | 15 |
| 8 Osc slots, cheap / expensive | 41 % / 516 % | 1.6 / 21 |
| 1 Osc + 7 Shaper 4x+ADAA, cheap / expensive | 194 % / 2095 % | 7.8 / 84 |
| 1 Osc + 7 Shaper 8x+ADAA, expensive | 4162 % | 167 |

Cost per bytecode instruction (audio rate, per sample; control rate per tick, one tick every 32 samples):
`+ - * min max < abs clamp select` 0.2 ns (SIMD, about 5 billion per second); `floor sqrt` 0.3; `/` 0.8; `mod` 1.5;
`log` 1.0, `exp` 1.2, `sin` 1.3, `cos` 1.4, `tanh` 1.9; **`pow` 9.4** (about 47 times a cheap op). Control rate: roughly
0.8 ns (cheap) to 11 ns (`pow`) per tick, so about 7 to 27 times cheaper per sample than audio rate. A Shaper at
2x / 4x / 8x with ADAA and a trivial formula costs 3.5 / 6.7 / 14 % of a core at 32 voices on top of the formula
(which runs 2 / 4 / 8 times per sample). The engine itself (phase, filter, DC, limiter) is about 2.6 %.
The 256-node limit reaches at most 7 temporaries (a complete tree of 128 leaves needs about 8), so the limit of 32 temporaries
cannot be hit, and the nesting depth of 32 costs nothing extra. The 16 stateful operators of the spec do not exist yet
and are not measured.

### How it works

- **Halfband filters** (`src/sqn/oversample.h`): polyphase IIR allpass halfbands, cascaded: stage 0 between the base
  rate and 2x (5 allpass sections, -80 dB stopband), stage 1 for 4x (3 sections, -89 dB), stage 2 for 8x (2 sections,
  -94 dB). Passband up to 0.4167 of the base rate (20 kHz at 48 kHz), flat within 0.01 dB. Coefficients come from
  `tools/design_halfband.py` (own minimax fit). Why IIR: causal with a very short delay, so the plugin reports latency 0.
  A linear-phase FIR with this sharpness would delay by tens of samples. Only `+ - * /` on floats, so bit-identical.
  The delay of up plus down is 3 (2x), 4 (4x) and 5 (8x) base samples at the peak of the impulse response (about 0.06 to
  0.1 ms at 48 kHz). It is not compensated and not reported to the host; the phase is not linear but smooth.
- **In the engine** (`Synth::runOversampled`): the Shaper runs in pieces of at most 128 oversampled samples. Inputs
  from audio-rate slots (the Osc) go through the up filter; every other varying input (`t`, `gate`, control-rate slots)
  is held for the factor's samples. `sr` is the rate after oversampling (spec decision 9). The output goes through the
  down filter. All state (filters, ADAA history) is per voice and Shaper slot inside the voice array, so nothing is
  allocated on the audio thread; a new note starts with zeroed filters and no ADAA history.
- **Why the oversampler is fast** (no SIMD intrinsics): an allpass section is serial in time, so one voice cannot be
  vectorized over time; the engine renders one voice after the other, so lanes across voices are not available either.
  What was slow was overhead: generic loops with runtime section counts, and the filter state living in memory
  (the compiler could not prove that writing the output did not touch it, so every sample paid a store-to-load
  delay). The cascade is now a recursion over template parameters (stage, chain), fully unrolled with constant
  coefficients; the block loop works on a local copy of the state (`__restrict` in/out). The CPU can then overlap the
  independent chains; the limit left is the latency of the slowest recurrence (about 10 cycles per section and sample
  at the stage's rate). Every state sees the same inputs in the same order, so the result is bit-identical (render
  hashes unchanged). These loops are serial and do not auto-vectorize; that is expected.
- **ADAA** (first order, `src/sqn/math.h`): the compiler turns `tanh` and `clamp` into stateful `tanh_adaa` and
  `clamp_adaa` instructions, only in Shaper slots with `adaa` on, and only when the argument varies (`tanh(k1)` stays
  plain). The n-th ADAA instruction in a program owns history slot n of the voice (`AdaaState`: previous argument and,
  for tanh, its ln(cosh)); a program holds at most `kMaxAdaa` = 8 of them, more stay plain. Instead of `tanh(x[n])` the output is
  `(F(x[n]) - F(x[n-1])) / (x[n] - x[n-1])` with `F = ln cosh` (for clamp: the integral of the hard clip). For steps
  below 1e-5 it falls back to the function at the midpoint; with no history (note start) it is the plain function.
  `ln cosh(x)` is `|x| + ln(1 + e^(-2|x|)) - ln 2`, which never overflows, computed in double with the own `+ - * /`
  polynomials (`expNegD`, `log1pUnitD`) so it is bit-identical on every platform. Double, because the two values of F
  are nearly equal and their difference loses about 7 digits in float. Both executors run the instruction in the same
  order over the same values, so they stay bit-identical. The std-math variant uses the same own ADAA code.
  The block executor splits the instruction into passes without a loop-carried dependency (clamp the input, ln(cosh)
  of every sample, combine with the previous sample's value); the ln(cosh) loop vectorizes (2 doubles per NEON
  register), the combine loop does not (cost model). `math::tanhAdaaOut` is the shared second half, so the per-sample
  executor does the same arithmetic and the results are unchanged.
  ADAA smears a hard clip over one sample, so inside a Shaper slot `clamp(t * 0.8, 0, 1)`-style envelope maths gets a half-sample delay; put such maths into an Amp or Gate slot.

## First results (cloud Linux machine, not representative)

These numbers come from a shared cloud VM (Intel Xeon 2.1 GHz, GCC 13, plain x86-64 / SSE2 baseline). **They predate
the spec v0.1 alignment** (Pitch and Amp still ran every sample) and were not re-measured. They only show
the relative differences. **The budget decision needs runs on the M3 Pro and on the Windows notebook.**

Mean load, % of one core:

| Patch, voices | per-sample / std | per-sample / sqn | block / std | block / sqn |
| --- | --- | --- | --- | --- |
| kick, 16 | 8.1 | 7.9 | 4.1 | 2.8 |
| kick, 32 | 16.2 | 14.7 | 8.4 | 5.5 |
| bass, 16 | 7.9 | 8.6 | 5.0 | 3.5 |
| bass, 32 | 16.1 | 15.5 | 8.6 | 7.8 |
| pad, 16 | 7.8 | 7.6 | 4.6 | 3.7 |
| pad, 32 | 14.4 | 14.9 | 7.9 | 6.4 |

Findings so far:

1. Block evaluation is about 2× faster than per-sample evaluation, the own math adds another 10 to 50 %
   because it vectorizes and the C library functions do not.
2. With block evaluation and own math, 16 bass voices need about 3.5 % of one core here. The suggested start
   target (16 bass voices under 25 % of one core on the notebook) has a lot of headroom on this machine.
3. With `-DSQN_X86_LEVEL=x86-64-v3` (AVX2) block/own math gets about another 1.3 to 1.5× faster. That is an input
   for the x86 baseline decision, if the notebook's CPU supports AVX2.
4. GCC with SSE2, GCC with AVX2 and Clang give the same render hashes as AppleClang on the M3 (see above).
   MSVC is still to be checked.
5. (Oversampling and ADAA were added later, see "Oversampling and ADAA in the Shaper slot".)

## Design notes

- **Formula language subset** (`src/sqn/formula.h`), aligned with the spec draft v0.1
  (`docs/SPEC-formelsprache-v1.0.md`, authoritative): numbers with a decimal point; operators by precedence `^`
  (right associative), unary `-` and `+`, `* / %`, `+ -`, and at the lowest level one comparison
  `< <= > >= == !=` (result 1.0 or 0.0, not chainable); round brackets; inputs
  `t t_off gate beat ph note vel freq sr k1..k64 m1..m8 s1..s8` (`ph` only in Osc slots); constants `pi tau`;
  functions `sin cos tanh exp log sqrt abs floor pow min max mod clamp select`. `%` is the same as `mod()`.
  `select(c, a, b)` gives a if c >= 0.5, else b; both branches are always computed. The rest of the spec's function
  library, `x`, `beat_frac`, `bar` and pitch bend are not in the prototype.
- **Checker limits**: 256 syntax-tree nodes, nesting depth 32, 32 intermediate values, 4096 characters. Forward-only
  chaining: slot n may only read `s1` to `s(n-1)`.
- **Error codes** (start of the planned error catalog): E101 unknown character, E102 syntax, E103 unknown name,
  E104 wrong number of arguments, E105 too long, E106 too deeply nested, E107 slot reads itself or a later slot,
  E108 malformed number, E109 square or curly bracket, E110 too many values, E111 chained comparison,
  E112 `ph` read outside an Osc slot, E120 to E124 patch rules (E123: the pitch source of an Osc slot must be a
  Pitch slot with a lower slot number; E124: oversampling is 1, 2, 4 or 8 and only in Shaper slots).
- **Safety**: a denominator with |b| < 1e-9 becomes +-1e-9 (sign of b, exactly 0 becomes +1e-9); the quotient is
  limited to +-3e38, so it never overflows. `mod(x, y)` and `x % y` are `x - y*floor(x/y)` with the same limited
  denominator. `log` limits its argument to at least 1e-30, `sqrt(x < 0) = 0`, `pow` keeps the sign of the base for
  a whole exponent and uses `abs(base)` otherwise (`(-8)^(1/3) = 2`), `pow(0, y)`: `0^0 = 1`, `0^y = 0` for y > 0, and for y < 0 it is `1 / 0` under the division rule
  (= 1e9, finite); only an exactly-0 base, `exp` input is limited. Every slot output is cleaned of NaN and infinity. At the end: DC filter and a soft limiter
  with a -1 dBFS ceiling.
- **Bytecode**: three-address instructions on one operand table (inputs, constants, temporaries), constant folding
  with the own math, `x^2`, `x^3`, `x^4` become multiplications, temporaries are reused.
- **Rates**: only Osc and Shaper run every sample. Pitch, Amp, Filter and Gate run at control rate (every 32
  samples at 48 kHz, about 1.5 kHz). Whatever reads a control-rate value at audio rate (phase integration, the amp
  stage, the filter, an Osc or Shaper formula reading `sN` of a control-rate slot) gets a linear ramp across the
  control block, with one control period of delay. A control-rate slot reading another control-rate slot gets its
  tick values directly.
- **Pitch and phase**: a patch may have several Pitch slots (semitones relative to the note). Each Osc slot names
  its Pitch slot (`SlotDef::pitchSource`, -1 = none, must be a lower slot number, else E123) and keeps its own
  double-precision phase per voice, in turns. Without a source the Osc plays the plain note (the prototype has no
  pitch bend, so bend is 0). Unison detune is applied on top.
- **Filter**: the Filter slot outputs the cutoff in semitones relative to the played note (keytracking):
  Hz = note frequency (without unison detune) * 2^(st/12), then limited to 20 Hz up to 0.45 * sample rate. A fixed
  cutoff of 440 Hz is `69 - note`.
- **Precision**: the interpreter computes in float32. Time (`t`, `t_off`), `beat` and the phase are kept in double
  and converted to float only at the interpreter input. `sr` is the host sample rate, inside an oversampled Shaper slot the oversampled rate.
- **Real time**: the audio path does not allocate (checked by a test that counts `operator new`). Patches are
  compiled on the UI thread and handed over with atomic pointers; held notes keep their old patch.
- **Determinism**: `-ffp-contract=off`, no fast-math, no `-march=native`. `-fno-trapping-math` and
  `-fno-math-errno` do not change results; they let GCC vectorize the own math. Phase in turns and filter state
  in double precision.

## Not in the prototype

Oversampling of Osc slots, Mono/Legato and glide, pitch bend, the rest of the spec's function library, the Note-Index
role and quantizer, effects, host tempo,
knob editing in the app, cross-voice SIMD (evaluating 4 or 8 voices in one loop), a JIT. The app is a developer
tool with English texts only.

The app bundle is re-signed ad hoc as the last build step (`../../cmake/SqnResignBundle.cmake`) so `codesign --verify --deep --strict` passes.
