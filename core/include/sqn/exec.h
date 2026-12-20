// The two executors that the benchmark compares.
//
//   PerSample: the classic interpreter. For every sample it walks the whole
//              instruction list. Simple, but pays the dispatch cost (switch,
//              operand lookup) once per instruction and sample.
//   Block:     every instruction processes the whole block (up to 128
//              samples) in one tight loop. The dispatch cost is paid once per
//              block, and the compiler can turn the loops into SIMD code.
//
// Both run the same bytecode through the same scalar operations (ops.h),
// so their results are bit-identical.
#pragma once

#include "program.h"

namespace sqn {

enum class EvalMode { PerSample, Block };
enum class MathKind { Std, Sqn };

const char* toString(EvalMode m);
const char* toString(MathKind m);

struct ExecContext {
    // One buffer of at least n floats per input. Entries the program does
    // not read may be null.
    const float* inputs[kNumInputs] = {};
    // kMaxTemps * kMaxBlock floats, owned by the caller, allocated once.
    float* scratch = nullptr;
    // Time step of this slot in seconds (1 / rate): the stateful operators integ, delay and smooth scale by it.
    double dt = 1.0 / 48000.0;
    // Tuning of A4 in Hz for mtof and ftom (engine setting, SPEC 1.0.1).
    float a4 = 440.0f;
};

// Evaluates the program for n samples (n <= kMaxBlock) and writes n values to out.
// `adaa` is the voice's ADAA history for this slot; only needed for programs with ADAA
// instructions (null = no history, nothing kept between calls). `ops` is the voice's state for the slot's
// stateful operators (kMaxStateful entries); null = fresh state that is dropped after the call.
void execute(const Program& p, const ExecContext& ctx, int n, float* out, EvalMode mode, MathKind math,
             AdaaState* adaa = nullptr, OpState* ops = nullptr);

}  // namespace sqn
