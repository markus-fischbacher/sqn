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
| bass | Pitch (delayed vibrato), Amp, Osc (saw + sine), Shaper (tanh), Filter at control rate | 32 instructions, TPT low-pass |
| pad | Pitch (drift), Amp (slow attack), Osc (three partials), Filter at control rate | 28 instructions, 4× unison |

## Results on the M3 Pro (2026-12-19)

Apple M3 Pro, AppleClang 21, arm64. Mean load, % of one core (p99 was close to the mean on this machine):

| Patch, voices | per-sample / std | per-sample / sqn | block / std | block / sqn |
| --- | --- | --- | --- | --- |
| kick, 16 | 4.3 | 6.0 | 1.4 | 2.1 |
| kick, 32 | 8.7 | 12.1 | 2.8 | 4.2 |
| bass, 16 | 4.9 | 5.8 | 1.8 | 2.4 |
| bass, 32 | 9.9 | 11.6 | 3.8 | 4.7 |
| pad, 16 | 5.4 | 6.3 | 1.8 | 2.2 |
| pad, 32 | 10.3 | 12.4 | 3.4 | 4.4 |

- Block evaluation is about 2.5 to 3× faster than per-sample evaluation.
- Unlike on x86, the own math is 20 to 50 % slower than Apple's math library. It is still far inside the budget,
  and it is the price for bit-identical sound. Speeding it up is a later optimization.
- Render hashes on the M3 (arm64, AppleClang) are equal to the x86 hashes (GCC and Clang, SSE2 and AVX2):
  `kick 12c493cac6e0239f`, `bass e4da88573636b183`, `pad dfe596423978728c`. The own math gives bit-identical
  output across CPU architectures and compilers.

## First results (cloud Linux machine, not representative)

These numbers come from a shared cloud VM (Intel Xeon 2.1 GHz, GCC 13, plain x86-64 / SSE2 baseline). They only show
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

- **Formula language subset** (`src/sqn/formula.h`): numbers with a decimal point, `+ - * / ^`, unary minus, round
  brackets, inputs `t t_off gate beat phase note vel freq sr k1..k64 m1..m8 s1..s8`, constants `pi tau`, functions
  `sin cos tanh exp log sqrt abs floor pow min max mod clamp`. This is not the language specification, which is a
  separate Phase 0 document.
- **Checker limits**: 256 syntax-tree nodes, nesting depth 32, 32 intermediate values, 4096 characters. Forward-only
  chaining: slot n may only read `s1` to `s(n-1)`.
- **Error codes** (start of the planned error catalog): E101 unknown character, E102 syntax, E103 unknown name,
  E104 wrong number of arguments, E105 too long, E106 too deeply nested, E107 slot reads itself or a later slot,
  E108 malformed number, E109 square or curly bracket, E110 too many values, E120 to E123 patch rules.
- **Safety**: `x/0 = 0`, `mod(x, 0) = 0`, `log(x <= 0)` is finite, `sqrt(x < 0) = 0`, `pow` of a negative base
  with a non-whole exponent is 0, `exp` input is limited. Every slot output is cleaned of NaN and infinity. At the
  end: DC filter and a soft limiter with a −1 dBFS ceiling.
- **Bytecode**: three-address instructions on one operand table (inputs, constants, temporaries), constant folding
  with the own math, `x^2`, `x^3`, `x^4` become multiplications, temporaries are reused.
- **Rates**: Osc, Pitch, Amp and Shaper run every sample, Filter and Gate at about 1.5 kHz with linear ramps.
- **Real time**: the audio path does not allocate (checked by a test that counts `operator new`). Patches are
  compiled on the UI thread and handed over with atomic pointers; held notes keep their old patch.
- **Determinism**: `-ffp-contract=off`, no fast-math, no `-march=native`. `-fno-trapping-math` and
  `-fno-math-errno` do not change results; they let GCC vectorize the own math. Phase in turns and filter state
  in double precision.

## Not in the prototype

Oversampling, ADAA, Mono/Legato and glide, pitch bend, the Note-Index role and quantizer, effects, host tempo,
knob editing in the app, cross-voice SIMD (evaluating 4 or 8 voices in one loop), a JIT. The app is a developer
tool with English texts only.
