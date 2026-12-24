// sqn_pack_listen: listening material for the unheard candidates of the science pack (blocks/draft and
// presets/templates/draft). Writes one WAV per candidate at -18 LUFS and an index.json; no page.
//   sqn_pack_listen --root <repository> --out build/hoermappe-science
// Exit code 1: a candidate does not load, or a render has NaN/infinity, is silent, clips or keeps sounding.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "level_target.h"
#include "render_lib.h"
#include "sqn/blocks.h"

namespace fs = std::filesystem;

namespace {

struct Candidate {
    const char *id, *title, *listen, *script;
    double tail;
    bool sound = false;  // a whole sound of presets/templates/draft instead of a block
    bool bend = false;   // the pitch wheel moves while the notes sound
    int scale = 0;       // setting `scale` for the note-index candidates
};

const char* const kBell = "0 C4 100 2.5; 3 G4 90 3.0";
const Candidate kCandidates[] = {
    {"pitchdrop", "Tonhöhen-Sturz", "Klingt es nach dem Schlag einer Kick oder eher nach einem Piepen?", "0 G1 110 0.4; 0.5 G1 100 0.4; 1 G1 110 0.4; 1.5 G1 100 0.4; 2 C2 110 0.4; 2.5 C2 100 0.4; 3 G1 110 0.9", 0.8},
    {"wavefold", "Wellenfalter", "Ist der gefaltete Bass brauchbar oder zu schrill?", "0 C2 100 0.8; 1 C2 80 0.4; 1.5 Ds2 100 0.4; 2 G2 100 0.9; 3 C3 100 1.0", 0.8},
    {"noiseburst", "Rausch-Schlag", "Taugt das Zischen als Grundlage für eine Hi-Hat oder Snare?", "0 C4 110 0.1; 0.5 C4 70 0.1; 1 C4 110 0.1; 1.5 C4 70 0.1; 2 C4 110 0.1; 2.25 C4 70 0.1; 2.5 C4 110 0.5", 0.8},
    {"highpass", "Höhen durchlassen", "Ist nur noch das Helle übrig, ohne dass es kratzt?", "0 C4 110 0.2; 0.5 C4 80 0.2; 1 C4 110 0.2; 1.5 C4 80 0.2; 2 C4 110 0.2; 2.5 C4 80 0.2; 3 C4 110 0.6", 0.8},
    {"snare", "Snare", "Klingt es nach Snare, stimmt das Verhältnis von Fell und Teppich?", "0 Fs3 110 0.3; 0.75 Fs3 90 0.3; 1.5 Fs3 115 0.3; 2 Fs3 60 0.2; 2.25 Fs3 100 0.3; 3 D3 110 0.3; 3.5 As3 110 0.5", 0.8},
    {"randmelody", "Zufalls-Melodie", "Klingt die Folge musikalisch genug als Ideengeber?", "0 C4 100 5.5", 0.6, false, false, 7},
    {"randsteps", "Zufalls-Stufen", "Blubbert der Filter lebendig oder nur zufällig nervös?", "0 C2 100 5.5", 0.6},
    {"chaosmelody", "Chaos-Melodie", "Hörst Du etwas zwischen Muster und Zufall?", "0 C3 100 5.5", 0.6, false, false, 7},
    {"drift", "Lorenz-Drift", "Wandert der Filter angenehm und unvorhersehbar?", "0 C2 100 6.5", 1.0},
    {"fmbellglide", "FM-Glocke gleitfest", "Ab Sekunde 1 wird die Tonhöhe gebogen: bleibt die Glocke dabei gleich im Klangcharakter?", kBell, 1.5, false, true},
    {"noise-hat", "Rausch-Hi-Hat", "Ist sie weicher als die 808-Hi-Hat und trotzdem klar als Hi-Hat zu erkennen?",
     "0 C4 110 0.1; 0.25 C4 60 0.1; 0.5 C4 100 0.1; 0.75 C4 60 0.1; 1 C4 110 0.1; 1.25 C4 60 0.1; 1.5 C4 100 0.1; 1.75 C4 60 0.1; 2 C4 110 0.1; 2.25 C4 60 0.1; 2.5 C4 100 0.1; 2.75 C4 60 0.1; 3 C4 110 0.8", 1.0, true},
};

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

}  // namespace

int main(int argc, char** argv) {
    fs::path root = ".", out = "build/hoermappe-science";
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--root") root = argv[i + 1];
        else if (a == "--out") out = argv[i + 1];
        else return std::fputs("usage: sqn_pack_listen --root DIR --out DIR\n", stderr), 2;
    }
    fs::create_directories(out);
    std::string json = "[\n";
    int bad = 0;
    std::printf("%-13s %7s %7s %7s %7s %8s %8s\n", "id", "seconds", "LUFS", "peak", "TP", "DC 1e-6", "tail dB");
    for (const Candidate& c : kCandidates) {
        sqn::PatchDef def;
        render::Options o = render::refOptions();
        if (c.sound) {
            const std::string e = render::loadPatchFile((root / "presets" / "templates" / "draft" / (std::string(c.id) + ".sqnpatch")).string(), def, nullptr, &o);
            if (!e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
        } else {
            const sqn::BlockParse b = sqn::parseBlock(readFile(root / "blocks" / "draft" / (std::string(c.id) + ".sqnblock")), c.id);
            if (!b.offered) return std::fprintf(stderr, "%s does not load\n", c.id), 1;
            sqn::Document d = sqn::blockPreview(b.def);
            d.settings[static_cast<size_t>(sqn::Setting::Scale)] = c.scale;
            def = sqn::toPatchDef(d);
        }
        std::vector<render::Note> notes;
        std::string error;
        if (!render::parseScript(c.script, notes, error)) return std::fprintf(stderr, "%s: %s\n", c.id, error.c_str()), 1;
        o.tailSeconds = c.tail;
        auto play = [&](bool limiter) {
            long long frames = 0;
            auto ev = render::toEvents(notes, o.sampleRate, &frames, c.tail);
            if (c.bend) {  // from 1 s on: a whole tone up and down again, twice per 4 s
                for (long long pos = 48000; pos < frames; pos += 480) {
                    sqn::MidiEvent e;
                    e.type = sqn::MidiEvent::Type::PitchBend;
                    e.value = static_cast<float>(std::sin(2.0 * render::kPi * 0.5 * (static_cast<double>(pos) / o.sampleRate - 1.0)));
                    ev.push_back({pos, e});
                }
                std::stable_sort(ev.begin(), ev.end(), [](const render::TimedEvent& x, const render::TimedEvent& y) { return x.pos < y.pos; });
            }
            return render::renderEvents(def, ev, frames, o, [limiter](sqn::Synth& s) { s.setLimiterEnabled(limiter); });
        };
        // Level as in sqn_levels (limiter on): -18 LUFS, but never a peak above -1.5 dBFS (short percussive sounds then stay quieter).
        // A whole sound keeps the level its file has.
        render::Audio a = play(true);
        render::Report r = render::measure(a);
        for (int it = 0; !c.sound && it < 6; ++it) {
            const double step = std::min(leveltarget::kTargetLufs - r.lufs, leveltarget::kMaxPeakDb - r.peakDb);
            if (!(std::fabs(step) > 0.02)) break;
            o.patchGainDb = static_cast<float>(std::clamp(static_cast<double>(o.patchGainDb) + step, -24.0, 24.0));
            a = play(true);
            r = render::measure(a);
        }
        double tail = 0;
        for (size_t i = a.l.size() - 2400; i < a.l.size(); ++i) tail = std::max<double>(tail, std::max(std::fabs(a.l[i]), std::fabs(a.r[i])));
        const double seconds = static_cast<double>(r.frames) / a.sampleRate;
        std::printf("%-13s %7.2f %7.2f %7.2f %7.2f %8.1f %8.1f\n", c.id, seconds, r.lufs, r.peakDb, r.truePeakDb, r.dcLeft * 1e6, render::toDb(tail));
        if (r.nanCount || r.infCount || !(r.peakDb > -30.0) || r.truePeakDb > -0.1 || std::fabs(r.dcLeft) > 0.01 || tail > 0.01) ++bad, std::printf("  BAD\n");
        const std::string file = std::string(c.id) + ".wav";
        if (!render::writeWav24((out / file).string(), a)) return std::fprintf(stderr, "cannot write %s\n", file.c_str()), 1;
        json += std::string(json.size() > 2 ? ",\n" : "") + "  {\"id\": \"" + c.id + "\", \"title\": \"" + c.title + "\", \"listen\": \"" + c.listen + "\", \"file\": \"" + file +
                "\", \"lufs\": " + render::num(r.lufs) + ", \"true_peak_dbfs\": " + render::num(r.truePeakDb) + "}";
    }
    std::ofstream(out / "index.json", std::ios::binary) << json << "\n]\n";
    return bad ? 1 : 0;
}
