# sqn_core: language core of Sine Qua Non (formula synthesizer)

JUCE-free C++20 library: formula parser and checker, bytecode compiler, two executors (per-sample reference and
block/SIMD-friendly), own deterministic math, oversampling and ADAA, and a small voice engine. Taken over from the
Phase 0 prototype (`prototypes/interpreter/`, history kept) without behaviour change. Language spec:
[`docs/SPEC-formelsprache-v1.0.md`](../docs/SPEC-formelsprache-v1.0.md) (German, authoritative).

## Layout

| Path | Content |
| --- | --- |
| `include/sqn/` | public headers, included as `#include "sqn/engine.h"` |
| `src/` | implementation (`formula`, `exec`, `engine`, `patches`) |
| `tests/` | `sqn_core_tests` (ctest): unit, fuzz, determinism, no-allocation, executor equality, block-size independence |
| `bench/` | `sqn_bench`: CPU benchmark, aliasing measurement, render hashes |
| `tools/` | `design_halfband.py` (halfband filter design), `gen_errors.py` (error catalogue generator) |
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

Reference render hashes (must be identical on every compiler and CPU, CI checks them): `kick 9e7f9d79ff714aef`,
`bass 75e6e0111cd59feb`, `pad daa0d0cbc3e857d5`. Changing them is only allowed on purpose and must be documented.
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
- Output does not depend on the host block size.
