// RealtimeSanitizer run (clang >= 20, -DSQN_RTSAN=ON): plays voices, events, settings changes and a patch swap with
// Synth::process() inside a real-time scope. Any malloc, free, lock or other blocking call in there aborts the run.
// Without RTSan (other compilers) the test still renders and says that nothing was checked.
#include <cstdio>
#include <vector>

#include "sqn/engine.h"
#include "sqn/patches.h"

#if defined(__has_feature)
#if __has_feature(realtime_sanitizer)
#include <sanitizer/rtsan_interface.h>
#define SQN_HAVE_RTSAN 1
#endif
#endif

namespace {
struct RtScope {
#ifdef SQN_HAVE_RTSAN
    RtScope() { __rtsan_realtime_enter(); }
    ~RtScope() { __rtsan_realtime_exit(); }
#endif
};
}  // namespace

int main() {
    using namespace sqn;
    Synth synth;
    synth.prepare(48000.0);
    PatchExchange exchange;
    synth.attachExchange(&exchange);
    synth.setPatch(compilePatch(padPatch()).patch);
    std::vector<float> l(256), r(256);
    const auto all = referencePatches();
    int blocks = 0;
    for (int round = 0; round < 3; ++round) {
        exchange.publish(compilePatch(all[static_cast<size_t>(round)]).patch);  // UI thread work: outside the scope
        synth.setVoiceMode(round == 1 ? VoiceMode::Mono : VoiceMode::Poly);
        for (int b = 0; b < 200; ++b, ++blocks) {
            MidiEvent ev[4];
            int n = 0;
            if (b % 20 == 0) ev[n].offset = 10, ev[n].type = MidiEvent::Type::NoteOn, ev[n].note = 36 + (b / 20) * 3, ev[n].value = 0.8f, ++n;
            if (b % 20 == 10) ev[n].offset = 100, ev[n].type = MidiEvent::Type::NoteOff, ev[n].note = 36 + (b / 20) * 3, ++n;
            if (b % 50 == 5) ev[n].offset = 50, ev[n].type = MidiEvent::Type::Knob, ev[n].note = 0, ev[n].value = 2.0f, ++n;
            if (b % 50 == 6) ev[n].offset = 50, ev[n].type = MidiEvent::Type::PitchBend, ev[n].value = 0.5f, ++n;
            [[maybe_unused]] RtScope scope;
            synth.setMasterGainDb(-6.0f - static_cast<float>(b % 3));
            synth.setPolyphony(4 + b % 12);
            synth.process(l.data(), r.data(), 256, nullptr, ev, n);
        }
        exchange.collectGarbage();
    }
#ifdef SQN_HAVE_RTSAN
    std::printf("rtsan: %d blocks rendered inside a real-time scope, no violation\n", blocks);
#else
    std::printf("rtsan: not active with this compiler (needs clang >= 20, -DSQN_RTSAN=ON); %d blocks rendered, nothing checked\n", blocks);
#endif
    return 0;
}
