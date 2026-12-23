// Listening material for the damping decision of the band-limited waves (SPEC v2 section 5, L12): the same short phrases
// rendered with all harmonics damped, the top quarter damped (the current value) and none, plus the naive wave as a
// reference, all at -18 LUFS. There is no user switch: the tool exchanges the tables of the compiled patch.
// Regenerate with core/tools/hoermappe_wellen.sh.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "level_target.h"
#include "render_lib.h"
#include "sqn/engine.h"
#include "sqn/waves.h"

namespace {

int dampAll(int) { return 0; }
int dampNone(int harmonics) { return harmonics; }

struct Variant {
    const char* name;
    sqn::waves::DampingRule rule;  // null: the naive wave
};

struct Phrase {
    const char* name;
    const char* band;   // formula with the band-limited wave
    const char* naive;  // the same with the naive one
    const char* script;
};

// Times in seconds. A rising line over six octaves, a short riff in the middle and held low notes, where the harmonics
// near the top of a table are audible.
const char* const kRising = "0 C2 100 0.45; 0.5 G2 100 0.45; 1 C3 100 0.45; 1.5 G3 100 0.45; 2 C4 100 0.45; 2.5 G4 100 0.45;"
                            "3 C5 100 0.45; 3.5 G5 100 0.45; 4 C6 100 0.45; 4.5 G6 100 0.45; 5 C7 100 0.8";
const char* const kRiff = "0 A3 100 0.2; 0.25 C4 90 0.2; 0.5 E4 100 0.2; 0.75 A4 100 0.45; 1.25 G4 90 0.2; 1.5 E4 100 0.2;"
                          "1.75 C5 100 0.45; 2.25 B4 90 0.2; 2.5 G4 100 0.2; 2.75 A4 100 1.0";
const char* const kLow = "0 A1 100 1.4; 1.5 E1 100 1.4; 3 A2 100 0.45; 3.5 A2 100 0.45; 4 C3 100 1.2";

const Phrase kPhrases[] = {
    {"1-saw-rising", "0.5 * blsaw(ph)", "0.5 * saw(ph)", kRising},
    {"2-saw-riff", "0.5 * blsaw(ph)", "0.5 * saw(ph)", kRiff},
    {"3-saw-low", "0.5 * blsaw(ph)", "0.5 * saw(ph)", kLow},
    {"4-pulse-riff", "0.4 * blsqr(ph, 0.2)", "0.4 * sqr(ph, 0.2)", kRiff},
    {"5-square-low", "0.4 * blsqr(ph, 0.5)", "0.4 * sqr(ph, 0.5)", kLow},
    {"6-triangle-rising", "0.6 * bltri(ph)", "0.6 * tri(ph)", kRising},
};

render::Audio play(const char* formula, const std::vector<render::Note>& notes, const sqn::waves::Tables* tables) {
    sqn::PatchDef def;
    def.name = "wave";
    def.slots = {{sqn::Role::Osc, formula}, {sqn::Role::Amp, "min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 60))"}};
    sqn::PatchCompileResult r = sqn::compilePatch(def);
    if (!r.patch || !r.errors.empty()) std::fprintf(stderr, "cannot compile %s\n", formula), std::exit(1);
    if (tables)
        for (sqn::CompiledSlot& s : r.patch->slots)
            if (s.program.waves) s.program.waves = tables;
    sqn::Synth synth;
    synth.prepare(48000.0);
    synth.setLimiterEnabled(false);
    synth.setPatch(std::move(r.patch));
    long long frames = 0;
    const auto events = render::toEvents(notes, 48000.0, &frames, 0.5);
    render::Audio a;
    a.sampleRate = 48000.0;
    a.l.resize(static_cast<size_t>(frames));
    a.r.resize(static_cast<size_t>(frames));
    size_t next = 0;
    std::vector<sqn::MidiEvent> block;
    for (long long pos = 0; pos < frames;) {
        const int n = static_cast<int>(std::min<long long>(128, frames - pos));
        block.clear();
        for (; next < events.size() && events[next].pos < pos + n; ++next) {
            sqn::MidiEvent e = events[next].e;
            e.offset = static_cast<int>(std::max(0ll, events[next].pos - pos));
            block.push_back(e);
        }
        synth.process(a.l.data() + pos, a.r.data() + pos, n, nullptr, block.data(), static_cast<int>(block.size()));
        pos += n;
    }
    return a;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return std::fprintf(stderr, "usage: sqn_wave_hoermappe <folder>\n"), 2;
    const std::filesystem::path dir = argv[1];
    std::filesystem::create_directories(dir);
    const Variant variants[] = {{"all-damped", dampAll}, {"top-quarter", sqn::waves::dampedAbove}, {"undamped", dampNone}, {"naive", nullptr}};
    int failed = 0;
    for (const Variant& v : variants) {
        std::unique_ptr<sqn::waves::Tables> tables;
        if (v.rule) {
            tables = std::make_unique<sqn::waves::Tables>();
            sqn::waves::build(*tables, v.rule);
        }
        for (const Phrase& p : kPhrases) {
            std::vector<render::Note> notes;
            std::string error;
            if (!render::parseScript(p.script, notes, error)) return std::fprintf(stderr, "%s\n", error.c_str()), 1;
            render::Audio a = play(v.rule ? p.band : p.naive, notes, tables.get());
            const float gain = static_cast<float>(std::pow(10.0, (leveltarget::kTargetLufs - render::integratedLufs(a)) / 20.0));
            for (auto* channel : {&a.l, &a.r})
                for (float& s : *channel) s *= gain;
            const render::Report r = render::measure(a);
            const std::string file = std::string(p.name) + "_" + v.name + ".wav";
            const bool ok = r.nanCount == 0 && r.infCount == 0 && r.peakDb < -0.1 && std::fabs(r.lufs - leveltarget::kTargetLufs) < 0.1;
            if (!ok) ++failed;
            if (!render::writeWav24((dir / file).string(), a)) return std::fprintf(stderr, "cannot write %s\n", file.c_str()), 1;
            std::printf("%-36s %6.2f LUFS  peak %6.2f dBFS  %.1f s%s\n", file.c_str(), r.lufs, r.peakDb, static_cast<double>(a.l.size()) / 48000.0, ok ? "" : "  FAILED");
        }
    }
    return failed ? 1 : 0;
}
