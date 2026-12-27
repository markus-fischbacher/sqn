// SPDX-License-Identifier: AGPL-3.0-only
// Robustness sweep over every shipped sound (factory presets, templates, library sounds), with its effects, voice settings
// and cost limit: every sample rate and block size gives finite output inside the limiter ceiling, and at one sample rate
// every block size gives the same bits (that is also "offline bounce = realtime": the engine does not know which one it is).
// The short run (ctest) takes a part of the combinations; `--full` takes all of them (nightly).
// The three reference patches, block sizes 1..4096 at 48 kHz, are in measure_tests.cpp.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/session.h"
#include "sqn/sounds.h"
#include "sqn/ui_logic.h"

namespace {

int failures = 0;

struct Render {
    bool published = false, finite = true, limited = false;
    double peak = 0, ceiling = 0;
    uint64_t hash = 1469598103934665603ull;
};

// blockSize 0: random sizes 1..1024. `loud`: master and velocities at the top, to push the limiter.
Render render(const sqn::Document& source, double sr, int blockSize, bool loud) {
    sqn::Document d = source;
    if (loud) d.settings[static_cast<size_t>(sqn::Setting::MasterGainDb)] = sqn::settingInfo(sqn::Setting::MasterGainDb).max;
    sqn::PatchExchange exchange;
    sqn::Synth synth;
    sqn::Session session{&exchange};
    session.setSampleRate(sr);
    synth.prepare(sr);
    synth.attachExchange(&exchange);
    session.setSynth(&synth);
    session.load(d);
    Render r;
    r.published = session.status().published;
    r.limited = d.setting(sqn::Setting::Limiter) >= 0.5;
    r.ceiling = std::pow(10.0, d.setting(sqn::Setting::LimiterCeilingDb) / 20.0);

    // 0.6 s (the slowest beat-gated sound starts at beat 0.75): a chord, a retrigger of a sounding key (steal / mono),
    // releases in the middle of blocks. Note 84 stays held, so that a beat-gated sound is heard at every rate (when a
    // released voice of such a sound ends still depends on the sample rate: docs/messwerte-phase5.md).
    struct Ev {
        double time;
        bool on;
        int note;
    };
    const Ev script[] = {{0.0, true, 84}, {0.0, true, 36}, {0.0, true, 48}, {0.0, true, 55}, {0.05, true, 60}, {0.11, false, 48},
                         {0.13, true, 48}, {0.19, true, 96}, {0.21, false, 36}, {0.22, false, 55}, {0.23, false, 60},
                         {0.25, false, 48}, {0.27, false, 96}};  // 84 stays held
    const long long frames = static_cast<long long>(0.6 * sr);
    std::vector<float> l(static_cast<size_t>(frames)), rr(static_cast<size_t>(frames));
    std::mt19937 rng(7);
    std::vector<sqn::MidiEvent> block;
    size_t next = 0;
    for (long long pos = 0; pos < frames;) {
        int n = blockSize > 0 ? blockSize : 1 + static_cast<int>(rng() % 1024u);
        n = static_cast<int>(std::min<long long>(n, frames - pos));
        block.clear();
        for (; next < std::size(script) && std::llround(script[next].time * sr) < pos + n; ++next) {
            sqn::MidiEvent e;
            e.offset = static_cast<int>(std::max(0ll, std::llround(script[next].time * sr) - pos));
            e.type = script[next].on ? sqn::MidiEvent::Type::NoteOn : sqn::MidiEvent::Type::NoteOff;
            e.note = script[next].note;
            e.value = script[next].on ? (loud ? 1.0f : 0.8f) : 0.0f;
            block.push_back(e);
        }
        synth.process(l.data() + pos, rr.data() + pos, n, nullptr, block.data(), static_cast<int>(block.size()));
        pos += n;
    }
    for (long long i = 0; i < frames; ++i)
        for (const float v : {l[static_cast<size_t>(i)], rr[static_cast<size_t>(i)]}) {
            if (!std::isfinite(v)) r.finite = false;
            else r.peak = std::max(r.peak, static_cast<double>(std::fabs(v)));
            uint32_t bits;
            std::memcpy(&bits, &v, 4);
            r.hash = (r.hash ^ bits) * 1099511628211ull;
        }
    return r;
}

void fail(const std::string& name, double sr, int block, const char* what, double value = 0) {
    if (++failures <= 40) std::printf("FAIL %s @%.0f Hz, block %d: %s (%g)\n", name.c_str(), sr, block, what, value);
}

void check(const Render& r, const std::string& name, double sr, int block) {
    if (!r.published) fail(name, sr, block, "not published");
    if (!r.finite) fail(name, sr, block, "NaN or infinity");
    // Without the limiter only finiteness is promised.
    if (r.limited && r.peak > r.ceiling + 1e-6) fail(name, sr, block, "peak over the ceiling", r.peak);
}

}  // namespace

int main(int argc, char** argv) {
    const bool full = argc > 1 && std::strcmp(argv[1], "--full") == 0;
    std::vector<std::pair<std::string, const sqn::Document*>> sounds;
    for (const auto& p : sqn::builtinPresets()) sounds.emplace_back(std::string("preset ") + p.id, &p.doc);
    for (const auto& s : sqn::builtinSounds()) sounds.emplace_back("sound " + s.id, &s.doc);
    if (const auto* empty = sqn::findTemplate("empty")) sounds.emplace_back("template empty", &empty->doc);

    const std::vector<double> rates = full ? std::vector<double>{44100, 48000, 88200, 96000, 192000}
                                           : std::vector<double>{44100, 88200, 192000};
    // 128 is the base everything is compared with; 0 = changing sizes.
    const std::vector<int> sizes = full ? std::vector<int>{1, 16, 32, 64, 441, 512, 1024, 2048, 4096, 0}
                                        : std::vector<int>{441, 4096, 0};
    long long renders = 0;
    size_t index = 0;
    for (const auto& [name, doc] : sounds) {
        ++index;
        for (size_t ri = 0; ri < rates.size(); ++ri) {
            // short run: one rate per sound, all three sizes
            if (!full && ri != index % rates.size()) continue;
            const double sr = rates[ri];
            const Render base = render(*doc, sr, 128, false);
            check(base, name, sr, 128);
            if (base.peak < 0.001) fail(name, sr, 128, "silent", base.peak);  // else the other checks prove nothing
            ++renders;
            for (const int size : sizes) {
                const Render r = render(*doc, sr, size, false);
                check(r, name, sr, size);
                if (r.hash != base.hash) fail(name, sr, size, "output differs from blocks of 128");
                ++renders;
            }
            check(render(*doc, sr, 512, true), name + " (loud)", sr, 512);
            ++renders;
        }
    }
    std::printf("sweep (%s): %zu sounds, %lld renders, %d failures\n", full ? "full" : "short", sounds.size(), renders, failures);
    return failures == 0 && !sounds.empty() ? 0 : 1;
}
