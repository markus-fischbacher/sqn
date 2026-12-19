// Flush-to-zero for the audio thread. Exponential decays end in tiny
// "denormal" numbers that some CPUs compute 10 to 100 times slower.
#pragma once

#include <cstdint>

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#include <xmmintrin.h>
#define SQN_X86 1
#endif

namespace sqn {

class ScopedFlushDenormals {
public:
    ScopedFlushDenormals() {
#if defined(SQN_X86)
        old_ = _mm_getcsr();
        _mm_setcsr(old_ | 0x8040u);  // FTZ and DAZ
#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
        uint64_t fpcr;
        __asm__ __volatile__("mrs %0, fpcr" : "=r"(fpcr));
        old_ = fpcr;
        fpcr |= (1ull << 24);  // FZ
        __asm__ __volatile__("msr fpcr, %0" : : "r"(fpcr));
#endif
    }
    ~ScopedFlushDenormals() {
#if defined(SQN_X86)
        _mm_setcsr(static_cast<unsigned int>(old_));
#elif defined(__aarch64__) && (defined(__GNUC__) || defined(__clang__))
        __asm__ __volatile__("msr fpcr, %0" : : "r"(old_));
#endif
    }
    ScopedFlushDenormals(const ScopedFlushDenormals&) = delete;
    ScopedFlushDenormals& operator=(const ScopedFlushDenormals&) = delete;

private:
    uint64_t old_ = 0;
};

}  // namespace sqn
