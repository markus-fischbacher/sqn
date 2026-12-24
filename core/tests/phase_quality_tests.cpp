// PROTOTYPE (draft/phase-quality): what happens to the oscillator phase at a note start today, and what the two
// prototype switches (PatchDef::phaseStart, PatchDef::quality) do. Not part of the product decision yet.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "sqn/engine.h"

namespace {

int failures = 0;
void check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

constexpr int kSr = 48000;

struct Ev {
    int pos, note;
    bool on;
};

// Left channel of `frames` samples; events at their sample positions.
std::vector<float> run(const sqn::PatchDef& def, const std::vector<Ev>& events, int frames, sqn::VoiceMode mode = sqn::VoiceMode::Poly,
                       int polyphony = 16, int blockSize = 128, bool hostPlaying = false) {
    sqn::PatchCompileResult r = sqn::compilePatch(def);
    if (!r.patch) {
        std::printf("patch does not compile\n");
        std::exit(1);
    }
    sqn::Synth synth;
    synth.prepare(kSr);
    synth.setVoiceMode(mode);
    synth.setPolyphony(polyphony);
    synth.setLimiterEnabled(false);
    synth.setPatch(std::move(r.patch));
    std::vector<float> l(static_cast<size_t>(frames)), rr(static_cast<size_t>(frames));
    size_t next = 0;
    std::vector<sqn::MidiEvent> block;
    for (int pos = 0; pos < frames; pos += blockSize) {
        const int n = std::min(blockSize, frames - pos);
        block.clear();
        for (; next < events.size() && events[next].pos < pos + n; ++next) {
            sqn::MidiEvent e;
            e.type = events[next].on ? sqn::MidiEvent::Type::NoteOn : sqn::MidiEvent::Type::NoteOff;
            e.note = events[next].note;
            e.value = 1.0f;
            e.offset = events[next].pos - pos;
            block.push_back(e);
        }
        sqn::HostInfo host;  // a playing transport at 128 bpm, starting at beat 4
        host.tempoKnown = host.positionKnown = host.playing = true;
        host.bpm = 128.0;
        host.beatPosition = 4.0 + pos * 128.0 / 60.0 / kSr;
        synth.process(l.data() + pos, rr.data() + pos, n, hostPlaying ? &host : nullptr, block.data(), static_cast<int>(block.size()));
    }
    return l;
}

// Largest difference of a[aFrom..] and b[bFrom..] over n samples, relative to the peak of a there, in dB.
double diffDb(const std::vector<float>& a, int aFrom, const std::vector<float>& b, int bFrom, int n) {
    double d = 0, p = 0;
    for (int i = 0; i < n; ++i) {
        d = std::max(d, std::fabs(static_cast<double>(a[static_cast<size_t>(aFrom + i)]) - b[static_cast<size_t>(bFrom + i)]));
        p = std::max(p, std::fabs(static_cast<double>(a[static_cast<size_t>(aFrom + i)])));
    }
    return d > 0 ? 20.0 * std::log10(d / p) : -400.0;
}

sqn::PatchDef patch(const std::string& osc, int unison = 1) {
    sqn::PatchDef def;
    def.name = "phase";
    def.slots = {{sqn::Role::Amp, "gate"}, {sqn::Role::Osc, osc}};
    def.unison = unison;
    def.unisonDetuneCents = unison > 1 ? 12.0f : 0.0f;
    return def;
}

// A note, then the same note again after `gap` of silence. `held` samples each.
std::vector<Ev> twice(int held, int gap) { return {{0, 57, true}, {held, 57, false}, {held + gap, 57, true}, {2 * held + gap, 57, false}}; }

}  // namespace

int main() {
    constexpr int kHeld = 12000, kGap = 96000, kCmp = 9600, kSecond = kHeld + kGap;
    const char* const kOsc[] = {"0.5 * sin(tau * ph)", "0.5 * sin(tau * phasor(freq * 1.01))", "0.5 * sin(tau * 3.1 * freq * t)",
                                "0.5 * sin(tau * ph) * (1.0 + 0.3 * noise())"};
    std::printf("-- today (PhaseStart::Fixed): second note against the first\n");
    for (const char* osc : kOsc)
        for (const int uni : {1, 4}) {
            const auto a = run(patch(osc, uni), twice(kHeld, kGap), kSecond + kHeld);
            const double db = diffDb(a, 0, a, kSecond, kCmp);
            check(db < -90.0, std::string("fresh voice, unison ") + std::to_string(uni) + ", " + osc + ": " + std::to_string(db) + " dB");
        }

    // Stolen voice (polyphony 1), mono retrigger: the second note starts while the first sounds. Compared after the 2 ms
    // fade of the old voice with the same note from silence; the DC filter keeps a little of the past (hence -40 dB).
    const auto fresh = run(patch("0.5 * sin(tau * ph)"), {{0, 64, true}}, kHeld);
    for (const auto mode : {sqn::VoiceMode::Poly, sqn::VoiceMode::Mono}) {
        const auto a = run(patch("0.5 * sin(tau * ph)"), {{0, 57, true}, {5000, 64, true}}, 5000 + kHeld, mode, 1);
        const double db = diffDb(fresh, 960, a, 5960, 4800);
        check(db < -40.0, std::string(mode == sqn::VoiceMode::Poly ? "stolen voice" : "mono retrigger") + " starts like a fresh one: " + std::to_string(db) + " dB");
    }
    // Legato: the voice goes on; a new note at an arbitrary place is NOT a fresh start.
    {
        const auto a = run(patch("0.5 * sin(tau * ph)"), {{0, 57, true}, {5037, 64, true}}, 5037 + kHeld, sqn::VoiceMode::Legato, 1);
        const double db = diffDb(fresh, 960, a, 5037 + 960, 4800);
        check(db > -20.0, "legato keeps the phase running: " + std::to_string(db) + " dB");
    }
    // A formula can already choose its own start phase today: randstep(0) holds one value per key and unison voice.
    {
        const auto plain = run(patch("0.5 * sin(tau * ph)"), twice(kHeld, kGap), kSecond + kHeld);
        const auto rnd = run(patch("0.5 * sin(tau * (ph + 0.5 * randstep(0.0)))"), twice(kHeld, kGap), kSecond + kHeld);
        check(diffDb(plain, 0, rnd, 0, kCmp) > -20.0, "formula randstep(0.0) moves the start phase today");
        check(diffDb(rnd, 0, rnd, kSecond, kCmp) < -90.0, "... and gives the same phase for the same key again");
    }

    std::printf("-- prototype modes: second note against the first, and two runs against each other\n");
    const sqn::PhaseStart kModes[] = {sqn::PhaseStart::Fixed, sqn::PhaseStart::PerKey, sqn::PhaseStart::PerSong, sqn::PhaseStart::Free};
    const char* const kNames[] = {"Fixed", "PerKey", "PerSong", "Free"};
    for (int m = 0; m < 4; ++m) {
        sqn::PatchDef def = patch("0.5 * sin(tau * ph)", 4);
        def.phaseStart = kModes[m];
        const auto a = run(def, twice(kHeld, kGap), kSecond + kHeld);
        const auto other = run(def, twice(kHeld, kGap), kSecond + kHeld, sqn::VoiceMode::Poly, 16, 331);
        std::printf("     %-8s repeat %8.1f dB, other block size %8.1f dB\n", kNames[m], diffDb(a, 0, a, kSecond, kCmp),
                    diffDb(a, 0, other, 0, kSecond + kHeld));
        check(diffDb(a, 0, other, 0, kSecond + kHeld) < -90.0, std::string(kNames[m]) + ": block size does not change the render");
        check((diffDb(a, 0, a, kSecond, kCmp) < -90.0) == (m <= 1), std::string(kNames[m]) + ": repeats a note exactly only if Fixed or PerKey");
    }

    // PerSong with a playing host: bounce (other block sizes) against playback.
    {
        sqn::PatchDef def = patch("0.5 * sin(tau * ph)", 4);
        def.phaseStart = sqn::PhaseStart::PerSong;
        std::vector<Ev> ev;
        for (int i = 0; i < 40; ++i) ev.push_back({i * 9001, 57, true}), ev.push_back({i * 9001 + 4000, 57, false});
        const auto a = run(def, ev, 40 * 9001, sqn::VoiceMode::Poly, 16, 128, true);
        double worst = -400.0;
        for (const int bs : {1, 331, 1024, 4096}) worst = std::max(worst, diffDb(a, 0, run(def, ev, 40 * 9001, sqn::VoiceMode::Poly, 16, bs, true), 0, 40 * 9001));
        check(worst < -90.0, "PerSong, playing host, 40 notes, four block sizes: " + std::to_string(worst) + " dB");
    }

    std::printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
