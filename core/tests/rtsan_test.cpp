// RealtimeSanitizer run (clang >= 20, -DSQN_RTSAN=ON): plays voices, events, settings changes and a patch swap with
// Synth::process() inside a real-time scope. Any malloc, free, lock or other blocking call in there aborts the run.
// Without RTSan (other compilers) the test still renders and says that nothing was checked.
#include <cstdio>
#include <vector>

#include "sqn/engine.h"
#include "sqn/host_params.h"
#include "sqn/patches.h"
#include "sqn/preview.h"
#include "sqn/sounds.h"
#include "sqn/status_meters.h"

#if defined(__has_feature)
#if __has_feature(realtime_sanitizer)
#define SQN_HAVE_RTSAN 1
#endif
#endif

namespace {
// RTSan checks the body of every function marked [[clang::nonblocking]] at run time (malloc, free, locks, sleeps abort).
// Synth::process() carries the attribute itself (engine.h), so the real path is checked, including everything it calls.
// This wrapper adds the settings calls the host thread makes around it.
#ifdef SQN_HAVE_RTSAN
#pragma clang diagnostic ignored "-Wfunction-effects"
#endif

void processRealtime(sqn::Synth& synth, float* l, float* r, int n, const sqn::MidiEvent* ev, int numEvents) noexcept SQN_NONBLOCKING {
    synth.setMasterGainDb(-6.0f - static_cast<float>(n % 3));
    synth.setGuard(n % 3 == 0);  // the guard switching and moving under the audio thread
    synth.setPolyphony(4 + n % 12);
    // Effects (package 11): switched on and off, times, quality and tempo-synced delay changing under the audio thread.
    synth.setEffect(sqn::Fx::ChorusOn, static_cast<float>(n % 4 != 0));
    synth.setEffect(sqn::Fx::DelayOn, static_cast<float>(n % 3 != 0));
    synth.setEffect(sqn::Fx::ReverbOn, static_cast<float>(n % 5 != 0));
    synth.setEffect(sqn::Fx::DelayNote, static_cast<float>(n % sqn::kDelayNoteCount));
    synth.setEffect(sqn::Fx::DelayPingPong, static_cast<float>(n % 2));
    synth.setEffect(sqn::Fx::ReverbQuality, static_cast<float>(n % 3));
    synth.setEffect(sqn::Fx::ReverbDecay, 0.5f + static_cast<float>(n % 7));
    // Macros drive effect controls (a switch, a log-scaled frequency, a continuous one), bound and released under the audio thread; the host
    // parameter mapping (linear and log) runs on the audio thread too.
    synth.setEffectMacro(sqn::Fx::DelayHighCut, n % 3 != 0 ? 1 : -1, 1000.0f, 8000.0f + static_cast<float>(n % 100));
    synth.setEffectMacro(sqn::Fx::ReverbOn, n % 4 != 0 ? 0 : -1, 0.0f, 1.0f);
    synth.setEffectMacro(sqn::Fx::ReverbMix, n % 5 != 0 ? 2 : -1, 0.8f, 0.1f);
    synth.setMacro(0, static_cast<float>(n % 10) / 10.0f);
    synth.setMacro(1, static_cast<float>(n % 7) / 7.0f);
    synth.setMacro(2, static_cast<float>(n % 3) / 3.0f);
    synth.setEffect(sqn::Fx::DelayLowCut, static_cast<float>(sqn::settingFromNorm(sqn::Setting::DelayLowCut, static_cast<float>(n % 10) / 10.0f)));
    synth.process(l, r, n, nullptr, ev, numEvents);
}

// The status line's meters (status_meters.h): the clock read and the atomic stores, as the plug-in does them per block.
void metersRealtime(sqn::LoadMeter& load, sqn::MidiActivity& midi, int n) noexcept SQN_NONBLOCKING {
    const sqn::LoadMeter::Scope measured(load, n, 48000.0, true);
    const uint8_t note[3] = {0x90, 60, 100};
    midi.see(note, 3);
}
}  // namespace

int main() {
    using namespace sqn;
    Synth synth;
    synth.prepare(48000.0);
    PatchExchange exchange;
    synth.attachExchange(&exchange);
    synth.setPatch(compilePatch(padPatch()).patch);
    std::vector<float> l(256), r(256);
    auto all = referencePatches();
    PatchDef chaos;  // all operators of language version 2, in fast and slow roles
    chaos.name = "chaos";
    chaos.slots = {{Role::Pitch, "0.2 * lorenz(3) + 0.1 * randstep(8) + 0.1 * logistic(3.8, 5) + 0.1 * phasor(2)"},
                   {Role::Osc, "0.2 * noise() + 0.3 * pink() + 0.2 * lorenz(900) + 0.1 * randstep(20000) + 0.1 * logistic(3.9, 9000) + 0.1 * sin1(phasor(freq))", 0},
                   {Role::Osc, "0.2 * blsaw(ph) + 0.2 * blsqr(ph, 0.2) + 0.2 * bltri(phasor(freq * 1.5))", 0},
                   {Role::Shaper, "tanh(x + noise() * 0.1 + 0.1 * blsaw(phasor(9000)))"}};
    all.push_back(chaos);
    PatchDef arp;  // Note-Index with a scale, a stolen voice now and then, the step moves with the beat
    arp.name = "arp";
    arp.slots = {{Role::NoteIndex, "mod(floor(beat * 4), 5) + k1"}, {Role::Amp, "gate + (1 - gate) * exp(-t_off * 20)"}, {Role::Osc, "0.4 * sin1(ph)", -1}};
    arp.scale = 6;
    all.push_back(arp);
    PatchDef squeal = padPatch();  // macro m2 (moved below) drives the filter resonance: smoothed on the audio thread
    squeal.resonanceMacro = {1, 0.1f, 0.95f};
    all.push_back(squeal);
    PatchDef anywhere = padPatch();  // every strike starts elsewhere
    anywhere.varyingStartPhase = true;
    all.push_back(anywhere);
    int blocks = 0;
    for (int round = 0; round < static_cast<int>(all.size()); ++round) {
        exchange.publish(compilePatch(all[static_cast<size_t>(round)]).patch);  // UI thread work: outside the scope
        synth.setVoiceMode(round == 1 ? VoiceMode::Mono : VoiceMode::Poly);
        for (int b = 0; b < 200; ++b, ++blocks) {
            MidiEvent ev[4];
            int n = 0;
            if (b % 20 == 0) ev[n].offset = 10, ev[n].type = MidiEvent::Type::NoteOn, ev[n].note = 36 + (b / 20) * 3, ev[n].value = 0.8f, ++n;
            if (b % 20 == 10) ev[n].offset = 100, ev[n].type = MidiEvent::Type::NoteOff, ev[n].note = 36 + (b / 20) * 3, ++n;
            if (b % 50 == 5) ev[n].offset = 50, ev[n].type = MidiEvent::Type::Knob, ev[n].note = 0, ev[n].value = 2.0f, ++n;
            if (b % 50 == 6) ev[n].offset = 50, ev[n].type = MidiEvent::Type::PitchBend, ev[n].value = 0.5f, ++n;
            if (b % 50 == 7) synth.requestPanic();
            if (b % 70 == 9) synth.requestReset();
            processRealtime(synth, l.data(), r.data(), 254 + b % 3, ev, n);  // also writes the live markers (live.h) at its end
            sqn::LiveState live;
            if (!synth.live().read(live) || live.count > sqn::kLiveMaxVoices || live.serial != static_cast<uint32_t>(blocks + 1)) {
                std::printf("rtsan: live snapshot wrong at block %d\n", blocks);
                return 1;
            }
        }
        exchange.collectGarbage();
    }
    // Slot bypass: a slot toggled on and off while notes play (the fade runs on the audio thread, the patch comes through the exchange).
    for (int round = 0; round < 6; ++round) {
        PatchDef toggled = arp;
        toggled.slots[0].bypass = round % 2 == 0;
        toggled.slots[1].bypass = round % 3 == 1;
        toggled.slots[2].bypass = round % 4 == 3;
        exchange.publish(compilePatch(toggled).patch);
        for (int b = 0; b < 60; ++b, ++blocks) {
            MidiEvent ev[1];
            int n = 0;
            if (b % 20 == 0) ev[n].offset = 10, ev[n].type = MidiEvent::Type::NoteOn, ev[n].note = 40 + b / 20, ev[n].value = 0.8f, ++n;
            processRealtime(synth, l.data(), r.data(), 254 + b % 3, ev, n);
        }
        exchange.collectGarbage();
    }
    // Whole-patch changes under held notes: freeze, fade and restart on the audio thread, in poly, mono and legato, with
    // the pedal, several before the UI collects, and formula edits in between (the list of old patches).
    for (int round = 0; round < 40; ++round) {
        PatchDef next = arp;
        next.unison = 1 + round % 3;
        next.slots[1].bypass = round % 5 == 0;
        synth.setPolyphony(2 + round % 7);
        synth.setVoiceMode(round % 4 == 3 ? VoiceMode::Mono : (round % 8 == 6 ? VoiceMode::Legato : VoiceMode::Poly));
        exchange.publish(compilePatch(next).patch, round % 3 != 2);
        for (int b = 0; b < 3; ++b, ++blocks) {
            MidiEvent ev[2];
            int n = 0;
            if (b == 1) ev[n].offset = 10, ev[n].type = MidiEvent::Type::NoteOn, ev[n].note = 36 + round % 30, ev[n].value = 0.8f, ++n;
            if (b == 2 && round % 9 == 4) ev[n].offset = 20, ev[n].type = MidiEvent::Type::Sustain, ev[n].value = round % 2 ? 127.0f : 0.0f, ++n;
            processRealtime(synth, l.data(), r.data(), 254 + b % 3, ev, n);
        }
    }
    exchange.collectGarbage();
    // The library's preview (preview.h): start, replace, stop, offline abort and the way to the end, all mixed on the audio
    // thread (mix and abort carry the nonblocking attribute themselves).
    {
        PreviewPlayer preview;
        preview.prepare(48000.0);
        std::vector<float> pl(512, 0.0f), pr(512, 0.0f);
        int round = 0;
        for (const Sound& sound : builtinSounds()) {
            preview.start(sound.doc, 36, round % 2 == 0 ? 0.01 : 0.2, -6.0);
            for (int b = 0; b < 30; ++b, ++blocks) preview.mix(pl.data(), pr.data(), 64 + b % 3 * 224);
            if (round % 3 == 1) preview.stop();
            if (round % 3 == 2) preview.abort();
            for (int b = 0; b < 10; ++b, ++blocks) preview.mix(pl.data(), pr.data(), 512);
            preview.collectGarbage();
            ++round;
        }
    }
    LoadMeter load;
    MidiActivity midi;
    for (int b = 0; b < 2000; ++b) metersRealtime(load, midi, 254 + b % 3);
    if (load.blocks() != 2000 || midi.last().count != 2000) {
        std::printf("rtsan: the status meters did not count\n");
        return 1;
    }
#ifdef SQN_HAVE_RTSAN
    std::printf("rtsan: %d blocks rendered inside a real-time scope, no violation\n", blocks);
#else
    std::printf("rtsan: not active with this compiler (needs clang >= 20, -DSQN_RTSAN=ON); %d blocks rendered, nothing checked\n", blocks);
#endif
    return 0;
}
