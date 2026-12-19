# Interpreter prototype and benchmark (Phase 0)

This is a Phase 0 prototype for **Sine Qua Non (formula synthesizer)**. It answers one question from the plan:
**how many voices fit into how much CPU** with a small bytecode interpreter, and is block-wise (SIMD-friendly)
evaluation worth it? It is a measurement tool, not the product code.

It contains:

| Part | What it is |
| --- | --- |
| `src/sqn/` | JUCE-free C++20 library: formula parser and checker, bytecode compiler, two executors (per-sample and block), own deterministic math, a minimal voice engine |
| `bench/` | `sqn_bench`, a console benchmark with three reference patches |
| `tests/` | `sqn_tests`, unit tests, fuzzing, determinism and no-allocation checks |
| `app/` | `sqn_proto_app`, a small JUCE standalone app to listen and edit formulas (optional) |

## Build

Requirements: CMake 3.22 or newer, a C++20 compiler. The JUCE app downloads JUCE 9.0.7 at configure time.

macOS (Apple Silicon only):

```sh
cmake -S prototypes/interpreter -B build -G Xcode          # or: -G Ninja
cmake --build build --config Release
```

Windows (Visual Studio 2022, x64):

```bat
cmake -S prototypes/interpreter -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Add `-DSQN_BUILD_APP=ON` to also build the JUCE app. On Linux the app needs the packages listed in JUCE's
`docs/Linux Dependencies.md`.

Run the tests: `ctest --test-dir build -C Release --output-on-failure`

## Run the benchmark

```sh
build/sqn_bench --csv results.csv          # full run, a few minutes
build/sqn_bench --quick                     # first look, about 20 seconds
build/sqn_bench --patch bass --voices 16,32 --mode block --math sqn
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
| kick | Pitch (Gaussian drop), Amp (exponential), Osc (sine), Shaper (tanh) | 21 instructions |
| bass | Pitch (delayed vibrato), Amp, Osc (saw + sine), Shaper (tanh), Filter (keytracked, semitones) | 30 instructions, TPT low-pass |
| pad | Pitch (drift), Amp (slow attack), Osc (three partials), Filter (keytracked, semitones) | 28 instructions, 4× unison |

Every Osc slot of the reference patches names the Pitch slot `s1` as its pitch source.

## Results on the M3 Pro (2026-12-19, after the spec v0.1 alignment)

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
- Render hashes on the M3 (arm64, AppleClang): `kick ba9492368b697757`, `bass 21c0f0fbd9a02b03`,
  `pad ce1279c8323505af`. The alignment changed rates and filter semantics, so these differ from the earlier ones
  (`kick 12c493cac6e0239f`, `bass e4da88573636b183`, `pad dfe596423978728c`). Whether x86 builds still give the same
  hashes has not been re-checked.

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
5. Oversampling and ADAA are not in the prototype yet. They multiply the cost of the Osc and Shaper slots, so the
   final budget needs headroom for them (for example 2× to 4× for the Shaper slot).

## Design notes

- **Formula language subset** (`src/sqn/formula.h`), aligned with the spec draft v0.1
  (`docs/SPEC-formelsprache-v0.1.md`, authoritative): numbers with a decimal point; operators by precedence `^`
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
  E112 `ph` read outside an Osc slot, E120 to E123 patch rules (E123: the pitch source of an Osc slot must be a
  Pitch slot with a lower slot number).
- **Safety**: a denominator with |b| < 1e-9 becomes +-1e-9 (sign of b, exactly 0 becomes +1e-9); the quotient is
  limited to +-3e38, so it never overflows. `mod(x, y)` and `x % y` are `x - y*floor(x/y)` with the same limited
  denominator. `log` limits its argument to at least 1e-30, `sqrt(x < 0) = 0`, `pow` keeps the sign of the base for
  a whole exponent and uses `abs(base)` otherwise (`(-8)^(1/3) = 2`), `pow(0, y) = 0` (the spec is silent), `exp`
  input is limited. Every slot output is cleaned of NaN and infinity. At the end: DC filter and a soft limiter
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
  and converted to float only at the interpreter input. `sr` is the host sample rate (no oversampling yet).
- **Real time**: the audio path does not allocate (checked by a test that counts `operator new`). Patches are
  compiled on the UI thread and handed over with atomic pointers; held notes keep their old patch.
- **Determinism**: `-ffp-contract=off`, no fast-math, no `-march=native`. `-fno-trapping-math` and
  `-fno-math-errno` do not change results; they let GCC vectorize the own math. Phase in turns and filter state
  in double precision.

## Not in the prototype

Oversampling, ADAA, Mono/Legato and glide, pitch bend, the rest of the spec's function library, the Note-Index
role and quantizer, effects, host tempo,
knob editing in the app, cross-voice SIMD (evaluating 4 or 8 voices in one loop), a JIT. The app is a developer
tool with English texts only.
