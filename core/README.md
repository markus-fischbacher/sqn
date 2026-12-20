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
| `tests/` | `sqn_core_tests` (ctest): unit, fuzz, determinism, no-allocation, executor equality, block-size independence; `sqn_voices_tests`: voices, modes, glide, pitch bend, tuning, beat counter, events |
