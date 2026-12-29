# Fuzzing the formula parser, checker, compiler and engine

Formula text will come from the MCP server, so it is untrusted. These checks look for crashes, hangs, undefined
behaviour, unbounded memory, NaN or infinity at the output, executors that disagree, and output that depends on the
block size. Details of what is checked: the comment at the top of `fuzz_common.h`.
The event scripts also drive the effects (package 11): every effect control with valid, out-of-range and NaN values, and all three effects on; the checks stay the same (finite output, identical samples for every block size). The patch fuzzer writes and reloads documents with random effect settings (format 3).

## 1. Seeded run (ctest, every build)

`sqn_fuzz_run [--seed N] [--scale PERCENT]` is deterministic: the same seed gives the same inputs on every machine, so a failure
can always be repeated (it prints the input). It runs, in this order: limit cases (nesting 32/33, 4096/4097 characters, 15/16/17 stateful
operators, huge and deep inputs up to 1.5 MB, NUL, invalid UTF-8), random formulas from the grammar (all functions, inputs, stateful
operators, roles; both executors and both math libraries compared bit by bit), byte-level mutations of valid formulas, pure garbage, and
random whole patches (compiled, played with random notes, output checked for NaN/infinity, rendered twice with different `process()`
splits and compared). Default budget (`--scale 100`): about 10 s in Release, about 40 s with sanitizers. For a longer local hunt use
other seeds and `--scale 1000`.

Patch files (`.sqnpatch`, untrusted) are fuzzed in the same run (section 6 of `fuzz_main.cpp`): random valid documents must survive
save -> load -> save byte-identically, every truncation and single-byte deletion of the reference files, byte mutations, limit
cases (size, depth, value count, long numbers, BOM, NUL) and JSON-character garbage must give exactly one catalogued error or a valid document.

Voice modes and events (section 5b of `fuzz_main.cpp`, `checkEvents` in `fuzz_common.h`): a random script of `process()` calls (block sizes
0 to 2000, sorted events with out-of-range notes and NaN/infinity values, odd host tempo and position, 40 % of the calls with host info)
and of setter calls between them (Poly/Mono/Legato switches, polyphony -4..40, glide, bend range, tuning, unison, knobs, macros, morph and
XY positions, immediate note on/off, sustain pedal, patch swaps between up to 4 patches). The events include CC 1, 64, 120, 121 and 123 with
raw values out of range. Checked: finite output, never above 0 dBFS (limiter on), never more voices than the pool, the mod wheel stays
within 0..1, pedal state and voice state agree, and the same script played twice gives the same bits.

## 2. libFuzzer (coverage guided)

`sqn_fuzz_libfuzzer` (`LLVMFuzzerTestOneInput` in `fuzz_libfuzzer.cpp`, input format in its header comment) is built with
`-DSQN_FUZZ_LIBFUZZER=ON` only where the compiler has `-fsanitize=fuzzer`. AppleClang does not, so on a Mac use Homebrew LLVM,
or let CI do it (job "Sanitizers + fuzzing Linux clang", 60 s per run):

```sh
brew install llvm
cmake -S core -B build-fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSQN_SANITIZE=ON -DSQN_FUZZ_LIBFUZZER=ON \
      -DCMAKE_CXX_COMPILER=$(brew --prefix llvm)/bin/clang++ -DCMAKE_C_COMPILER=$(brew --prefix llvm)/bin/clang
cmake --build build-fuzz -j
mkdir work-corpus && build-fuzz/sqn_fuzz_libfuzzer work-corpus core/fuzz/corpus -max_total_time=600 -max_len=4200
```

Without libFuzzer, `sqn_fuzz_replay` (always built, ctest `sqn_fuzz_corpus`) replays the seed corpus `corpus/` and any saved
crash file: `build/sqn_fuzz_replay path/to/crash-file`. Fixed crashes get a regression test in `tests/` and their input can be
added to `corpus/`. Regenerate the seeds with `sqn_fuzz_run --write-corpus core/fuzz/corpus`.

Block files (`.sqnblock`) and inserting them into a patch are section 7 of `fuzz_main.cpp` (`checkBlockFile`); libFuzzer reads
them in patch file mode with bit 0 of the config byte set (seeds `seed_block_*`, and `seed_patch_blocks` for block copies).

## 3. Sanitizers

`-DSQN_SANITIZE=ON` builds everything in `core/` with AddressSanitizer and UndefinedBehaviorSanitizer; any UB aborts.
`ctest` then runs all tests with them.

## MCP server: HTTP and JSON-RPC

`fuzz_mcp.cpp` feeds the bytes of a connection, or the body of an accepted request, to the server's parsers without a
socket. Checked: no crash or undefined behaviour, only known status codes, every answer body is JSON. `sqn_mcp_fuzz_run
[--seed N] [--scale PERCENT]` is the seeded run (ctest); `sqn_mcp_fuzz_libfuzzer` is the coverage guided one (same
option `-DSQN_FUZZ_LIBFUZZER=ON`, CI job "Sanitizers + fuzzing").
