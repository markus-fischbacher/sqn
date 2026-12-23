// libFuzzer harness (built with -DSQN_FUZZ_LIBFUZZER=ON, needs clang with -fsanitize=fuzzer).
// Input format: byte 0 is a config byte, the rest is the payload.
//   bits 6-7 = 0 or 1: payload is one formula. bits 0-2 = role, bits 3-5 = slot index it is compiled in.
//   bits 6-7 = 2:      payload is a patch, one slot per line; the first byte of each line picks role, pitch source
//                      and oversampling, the rest of the line is the formula.
//                      With bit 0 of the config byte set, the patch is played with a random event script instead (voice modes,
//                      notes, bend, host info, block sizes, setters), seeded from the input bytes.
//   bits 6-7 = 3:      payload is the bytes of a patch file (.sqnpatch, JSON), loaded like a user file. With bit 0 of the
//                      config byte set it is a block file (.sqnblock) instead, loaded and inserted.
// Every invariant violation aborts, so libFuzzer saves the input.
#include <cstddef>
#include <cstdint>
#include <string>

#include "fuzz_common.h"

using namespace sqn;
using namespace sqn::fuzz;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    static Report rep = [] {
        Report r;
        r.abortOnFailure = true;
        return r;
    }();
    static Stats st;
    static RuntimeBuffers buf;
    if (size < 1 || size > (1u << 20) + 16) return 0;

    uint64_t h = 1469598103934665603ull;  // FNV-1a: the same input always gets the same runtime values
    for (size_t i = 0; i < size; ++i) h = (h ^ data[i]) * 1099511628211ull;
    Rng r(h);

    const uint8_t cfg = data[0];
    const std::string payload(reinterpret_cast<const char*>(data) + 1, size - 1);
    if ((cfg >> 6) < 2) {
        const Role role = static_cast<Role>((cfg & 7) % 6);
        CompileOptions o;
        o.slotIndex = (cfg >> 3) & 7;
        o.allowPhase = role == Role::Osc;
        o.allowX = role == Role::Shaper;
        o.xSource = o.allowX && o.slotIndex > 0 ? 0 : -1;
        o.adaa = role == Role::Shaper;
        checkFormula(rep, st, r, buf, payload, o);
        return 0;
    }
    if ((cfg >> 6) == 3) {
        if (cfg & 1) checkBlockFile(rep, st, r, payload, true);
        else checkPatchFile(rep, st, r, payload, true);
        return 0;
    }
    PatchDef def;
    size_t start = 0;
    while (start <= payload.size() && def.slots.size() < 9) {
        size_t end = payload.find('\n', start);
        if (end == std::string::npos) end = payload.size();
        if (end > start) {
            const uint8_t b = static_cast<uint8_t>(payload[start]);
            SlotDef d;
            d.role = static_cast<Role>((b & 7) % 6);
            d.pitchSource = static_cast<int>((b >> 3) & 7) - 1;
            d.oversample = 1 << ((b >> 6) & 3);
            d.formula = payload.substr(start + 1, end - start - 1);
            def.slots.push_back(std::move(d));
        }
        start = end + 1;
    }
    if (cfg & 1) checkEvents(rep, st, r, {def});
    else checkPatch(rep, st, r, def, true);
    return 0;
}
