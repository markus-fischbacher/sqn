// sqn_science_hoermappe: listening page for candidate blocks of the science pack (PROTOTYPE, listening only).
//   sqn_science_hoermappe --presets presets/science-draft --out build/hoermappe-bausteine [--apply]
// Renders every draft patch (ordinary .sqnpatch files, existing formula language only) through the real engine (render_lib.h)
// into 24-bit WAV files plus one offline page. --apply first writes patch_gain_db so each block sits at the project's level target
// (level_target.h), with the peak (limiter off) below kPeakDb so the limiter has nothing to do.
// Exit code 1: a patch does not load or compile, a render has NaN/infinity, or is silent.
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
#include "sqn/cost.h"

namespace fs = std::filesystem;

namespace {

constexpr double kPeakDb = -3.0;  // the limiter's soft knee starts near -7 dBFS; -3 dBFS without limiter keeps its work small

struct Block {
    const char *id, *title, *script;
    double tail;
    const char *math, *listen;
    int knob;            // variant: knob index (0 = k1), -1 = none
    float value;         // variant: knob value
    const char* altId;   // variant: another patch file instead of a knob
    const char* altText;
};

const Block kBlocks[] = {
    {"fm-bell", "FM-Glocke (2 Operatoren)", "0 C4 100 1.2; 1.0 E4 90 1.2; 2.0 G4 80 1.2; 3.0 C5 100 2.0", 4.0,
     "Ein Sinus wackelt sehr schnell an der Tonhöhe eines zweiten; weil das Verhältnis krumm ist, entstehen Teiltöne, die nicht zur Tonleiter passen, wie bei Metall.",
     "Klingt es nach Glocke oder nach billigem Digital-Effekt? Ist der Anschlag zu scharf? Wird der Ton beim Ausklingen sauber weicher?", 2, 3.5f, nullptr,
     "Verhältnis 3,5 statt 1,4"},
    {"fm-bass", "FM-Bass", "0 C2 110 0.35; 0.5 C2 80 0.2; 0.75 C3 100 0.2; 1 Ds2 100 0.4; 1.5 F2 90 0.4; 2 G2 110 0.9; 3 As1 100 0.9", 0.8,
     "Dasselbe Prinzip wie bei der Glocke, aber mit ganzzahligem Verhältnis: die neuen Töne liegen genau auf den Obertönen, das klingt nach Bass oder E-Piano.",
     "Hat der Anschlag Biss? Bleibt der Grundton tief und stabil? Knackt es zwischen den Noten?", 0, 0.8f, nullptr, "Biss 0,8 statt 0,35"},
    {"marimba", "Marimba (modal)", "0 C4 100 0.3; 0.25 E4 80 0.3; 0.5 G4 90 0.3; 0.75 A4 80 0.3; 1.0 C5 110 0.6; 1.75 G4 80 0.3; 2.0 E4 90 0.3; 2.5 C4 100 1.5", 2.0,
     "Ein angeschlagener Stab schwingt in mehreren Formen gleichzeitig; jede ist ein eigener Sinus mit eigener Tonhöhe und klingt verschieden schnell aus.",
     "Hörst Du Holz? Ist der Anschlag (Schlägel) natürlich? Sind die hohen Lagen zu dünn?", 2, 1.0f, nullptr, "Holz-Metall ganz auf Metall"},
    {"membrane-tom", "Trommelfell-Tom", "0 G2 110 0.5; 0.5 G2 80 0.5; 1.0 D2 110 0.5; 1.25 D2 70 0.3; 1.5 C2 120 0.9; 2.5 D3 100 0.5", 1.5,
     "Ein rundes Fell hat Schwingformen, deren Tonhöhen krumm zueinander liegen (1, 1,59, 2,14 ...), dazu fällt die Tonhöhe im ersten Augenblick kurz ab.",
     "Klingt es nach Trommel oder nach Synth-Piepen? Passt der Tonabfall? Ist der Fellklang zu viel?", 1, 0.0f, nullptr, "ohne Tonabfall"},
    {"cheby-lead", "Chebyshev-Lead", "0 C4 100 0.45; 0.5 Ds4 100 0.45; 1.0 G4 100 0.45; 1.5 As4 100 0.2; 1.75 G4 100 0.2; 2.0 C5 110 1.8", 0.8,
     "Ein Sinus läuft durch eine gekrümmte Kennlinie, die so gebaut ist, dass jeder Regler genau einen Oberton dazumischt (den 3., 5. oder 7.).",
     "Ist der Klang als Lead brauchbar (hohl, klarinettenartig)? Stört das Vibrato? Wird es oben scharf?", 2, 1.0f, nullptr,
     "Rauigkeit (7. Oberton) ganz auf"},
    {"hihat-808", "808-Hi-Hat",
     "0 C4 110 0.1; 0.125 C4 60 0.1; 0.25 C4 85 0.1; 0.375 C4 60 0.1; 0.5 C4 110 0.1; 0.625 C4 60 0.1; 0.75 C4 85 0.1; 0.875 C4 60 0.1; "
     "1 C4 110 0.1; 1.125 C4 60 0.1; 1.25 C4 85 0.1; 1.375 C4 60 0.1; 1.5 C4 110 0.1; 1.625 C4 60 0.1; 1.75 C4 85 0.1; 1.875 C4 60 0.1; 2 C4 110 0.5",
     1.0,
     "Sechs Rechteckwellen mit krummen Frequenzen ergeben zusammen ein metallisches Gemisch; ein Hochpass schneidet alles Tiefe weg.",
     "Klingt es nach Hi-Hat oder nach Zischen mit Ton? Stimmt die Länge? Ist es zu hart oder zu dumpf?", 0, 0.6f, nullptr, "offen (Länge 0,6 s)"},
    {"log-riser", "Log-Sweep-Riser", "0 C3 100 4.0", 1.2,
     "Die Tonhöhe steigt in jeder Sekunde um gleich viele Halbtöne (nicht um gleich viele Hertz), deshalb wirkt der Anstieg gleichmäßig.",
     "Baut sich Spannung auf? Ist das Ende beim Loslassen sauber? Ist er oben zu scharf?", 2, 0.4f, nullptr, "Schärfe 0,4 statt 0,75"},
    {"shepard-riser", "Shepard-Riser (endlos)", "0 C1 100 12.0", 2.0,
     "Acht Töne im Oktavabstand steigen gemeinsam; oben blendet einer aus, unten einer ein, deshalb scheint es immer weiter zu steigen.",
     "Entsteht die Täuschung? Hörst Du alle 4 Sekunden einen Bruch oder Rauschen? Nur eine sehr tiefe Note spielen (C1).", 0, 1.5f, nullptr,
     "1,5 s pro Oktave statt 4"},
    {"golden-melody", "Goldener-Schnitt-Melodie", "0 C3 100 8.0", 0.8,
     "Die nächste Note ist immer um den Goldenen Schnitt weitergerückt: so werden alle Stufen etwa gleich oft getroffen. Exakt wiederholt sich das nie, fast aber schon nach wenigen Schritten.",
     "Klingt es wie eine Melodie oder wie Zufall? Würdest Du das als Ideengeber benutzen?", 1, 4.0f, nullptr, "nur 4 Stufen statt 8"},
    {"euclid-perc", "Euklidische Percussion", "0 C3 100 8.0", 0.8,
     "Eine einfache Rundungsformel verteilt z. B. 5 Schläge so gleichmäßig wie möglich auf 16 Schritte; das ergibt bekannte Grooves.",
     "Groovt das Muster? Ist der Schlag als Percussion brauchbar? Knackt es?", 0, 7.0f, nullptr, "7 Schläge statt 5"},
    {"doppler", "Doppler-Vorbeifahrt", "0 C3 100 5.0", 0.8,
     "Kommt eine Schallquelle auf Dich zu, klingt sie höher, danach tiefer und leiser; die Formel rechnet das aus Tempo und Abstand.",
     "Hörst Du eine Vorbeifahrt? Ist der Tonsprung zu klein? (Nur Mono: die Quelle wandert nicht von links nach rechts.)", 0, 70.0f, nullptr,
     "Tempo 70 m/s statt 35"},
    {"pump-pad", "Pump-Pad", "0 C3 100 6.0; 0 Ds3 100 6.0; 0 G3 100 6.0; 0 As3 100 6.0", 1.5,
     "Auf jedem Beat wird die Lautstärke kurz heruntergezogen und erholt sich wieder, wie beim Sidechain mit einer Kick, nur ohne Kick.",
     "Pumpt es im Takt (120 bpm)? Knackt es beim Absenken? Ist die Erholung zu schnell oder zu träge?", 0, 0.4f, nullptr, "Tiefe 0,4 statt 0,85"},
    {"bandlimited-saw", "Sägezahn ohne Aliasing", "0 C2 100 0.8; 1 C3 100 0.8; 2 C4 100 0.8; 3 C5 100 0.8; 4 C6 100 0.8; 5 C7 100 0.8", 0.5,
     "Der Sägezahn wird aus einzelnen Sinus-Tönen zusammengesetzt und alles weggelassen, was zu hoch für die Samplerate wäre.",
     "Vergleiche die hohen Noten: hörst Du beim einfachen Sägezahn Pfeiftöne, die nicht zur Note passen? Die tiefen Noten haben hier wegen der 24 Teiltöne weniger Höhen: stört das?", -1, 0.0f,
     "naive-saw", "einfacher saw(ph) zum Vergleich"},
};

struct Loaded {
    sqn::PatchDef def;
    sqn::Document doc;
    render::Options o;
    double costPerVoice = 0;
    int maxVoices = 0;
};

bool load(const std::string& path, Loaded& out) {
    const std::string e = render::loadPatchFile(path, out.def, &out.doc, &out.o);
    if (!e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), false;
    const auto c = sqn::compilePatch(out.def);
    for (const auto& x : c.errors)
        std::fprintf(stderr, "%s: slot %d: %s at %d: %s\n", path.c_str(), x.slot + 1, x.diag.code.c_str(), x.diag.pos, x.diag.message.c_str());
    if (!c.patch || !c.errors.empty()) return false;
    out.costPerVoice = c.patch->costPerVoice;
    out.maxVoices = c.patch->maxVoices;
    return true;
}

struct Result {
    render::Audio audio;
    render::Report rep;
    double peakNoLimDb = 0, limiterDb = 0, edgeStepDb = 0, bodyStepDb = 0, tailDb = 0;
};

render::Audio play(const sqn::PatchDef& def, const render::Options& o, const std::vector<render::TimedEvent>& ev, long long frames, bool limiter) {
    return render::renderEvents(def, ev, frames, o, [limiter](sqn::Synth& s) { s.setLimiterEnabled(limiter); });
}

Result renderBlock(const sqn::PatchDef& def, render::Options o, const Block& b) {
    std::vector<render::Note> notes;
    std::string e;
    if (!render::parseScript(b.script, notes, e)) std::fprintf(stderr, "%s: %s\n", b.id, e.c_str()), std::exit(2);
    long long frames = 0;
    const auto ev = render::toEvents(notes, o.sampleRate, &frames, b.tail);
    Result r;
    r.audio = play(def, o, ev, frames, true);
    r.rep = render::measure(r.audio);
    const render::Audio dry = play(def, o, ev, frames, false);
    r.peakNoLimDb = render::measure(dry).peakDb;
    r.limiterDb = r.peakNoLimDb - r.rep.peakDb;
    // Largest sample-to-sample step within 2 ms after a note-on/off, against the largest step anywhere else.
    std::vector<char> edge(r.audio.l.size(), 0);
    for (const auto& t : ev)
        for (long long i = std::max(0ll, t.pos - 2); i < std::min<long long>(frames, t.pos + 96); ++i) edge[static_cast<size_t>(i)] = 1;
    double se = 0, sb = 0, tail = 0;
    for (size_t i = 0; i < r.audio.l.size(); ++i) {
        const double pl = i ? r.audio.l[i - 1] : 0.0, pr = i ? r.audio.r[i - 1] : 0.0;
        const double step = std::max(std::fabs(r.audio.l[i] - pl), std::fabs(r.audio.r[i] - pr));
        (edge[i] ? se : sb) = std::max(edge[i] ? se : sb, step);
        if (i + 4800 >= r.audio.l.size()) tail = std::max<double>(tail, std::max(std::fabs(r.audio.l[i]), std::fabs(r.audio.r[i])));
    }
    r.edgeStepDb = render::toDb(se), r.bodyStepDb = render::toDb(sb), r.tailDb = render::toDb(tail);
    return r;
}

// Writes patch_gain_db into the file (a text replacement: the rest stays byte for byte).
bool applyGain(const std::string& path, double gain) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    std::string t = s.str();
    const std::string key = "\"patch_gain_db\": ";
    const size_t k = t.find(key);
    if (k == std::string::npos) return false;
    const size_t a = k + key.size(), z = t.find_first_of(",\n", a);
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", gain);
    t.replace(a, z - a, b);
    std::ofstream(path, std::ios::binary) << t;
    return true;
}

void level(const std::string& path, const Block& b) {
    Loaded p;
    if (!load(path, p)) std::exit(1);
    double gain = p.o.patchGainDb;
    for (int it = 0; it < 8; ++it) {
        p.o.patchGainDb = static_cast<float>(gain);
        const Result r = renderBlock(p.def, p.o, b);
        const double step = std::min(leveltarget::kTargetLufs - r.rep.lufs, kPeakDb - r.peakNoLimDb);
        if (std::fabs(step) < 0.02 || !std::isfinite(step)) break;
        gain = std::clamp(gain + step, -24.0, 24.0);
    }
    if (!applyGain(path, gain)) std::fprintf(stderr, "%s: no patch_gain_db\n", path.c_str()), std::exit(1);
}

std::string js(const std::string& s) {  // JSON string literal, safe inside <script>
    std::string o = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') o += '\\', o += c;
        else if (c == '\n') o += "\\n";
        else if (c == '<') o += "\\u003c";
        else o += c;
    }
    return o + "\"";
}

std::string clipJson(const std::string& file, const std::string& title, const Result& r) {
    auto n = [](double v) { return std::isfinite(v) ? render::num(v) : std::string("null"); };
    return "{\"file\":" + js(file) + ",\"title\":" + js(title) + ",\"lufs\":" + n(r.rep.lufs) + ",\"peak\":" + n(r.rep.peakDb) +
           ",\"truePeak\":" + n(r.rep.truePeakDb) + ",\"limiter\":" + n(r.limiterDb) + ",\"edge\":" + n(r.edgeStepDb) + ",\"body\":" + n(r.bodyStepDb) +
           ",\"tail\":" + n(r.tailDb) + ",\"nan\":" + std::to_string(r.rep.nanCount + r.rep.infCount) + "}";
}

}  // namespace

int main(int argc, char** argv) {
    std::string presets, out, tpl = SQN_SCIENCE_HOERMAPPE_TEMPLATE;
    bool apply = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--presets" && i + 1 < argc) presets = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--apply") apply = true;
        else return std::fprintf(stderr, "usage: sqn_science_hoermappe --presets <dir> --out <dir> [--apply]\n"), 2;
    }
    if (presets.empty() || out.empty()) return std::fprintf(stderr, "usage: sqn_science_hoermappe --presets <dir> --out <dir> [--apply]\n"), 2;
    fs::create_directories(out);
    int failures = 0;
    std::string data = "[";
    std::printf("%-16s %8s %8s %8s %6s %8s %8s %8s %8s %6s %7s\n", "block", "LUFS", "peak", "truePk", "lim", "edge", "body", "tail", "ns/voice", "voices",
                "32v%");
    for (const Block& b : kBlocks) {
        const std::string path = presets + "/" + b.id + ".sqnpatch";
        if (apply) {
            level(path, b);
            if (b.altId) level(presets + "/" + b.altId + ".sqnpatch", b);
        }
        Loaded p;
        if (!load(path, p)) return 1;
        std::string clips;
        auto emit = [&](const std::string& name, const std::string& title, const Result& r) {
            std::printf("%-16s %8.2f %8.2f %8.2f %6.2f %8.1f %8.1f %8.1f %8.1f %6d %6.0f%%\n", name.c_str(), r.rep.lufs, r.rep.peakDb,
                        r.rep.truePeakDb, r.limiterDb, r.edgeStepDb, r.bodyStepDb, r.tailDb, p.costPerVoice, p.maxVoices,
                        100.0 * p.costPerVoice * 32 / sqn::cost::kBudget);
            if (r.rep.nanCount || r.rep.infCount || !(r.rep.lufs > -60)) ++failures, std::fprintf(stderr, "FAILED: %s\n", name.c_str());
            if (!render::writeWav24(out + "/" + name + ".wav", r.audio)) ++failures, std::fprintf(stderr, "cannot write %s\n", name.c_str());
            clips += (clips.empty() ? "" : ",") + clipJson(name + ".wav", title, r);
        };
        emit(b.id, "Grundeinstellung", renderBlock(p.def, p.o, b));
        std::string slots, knobs;
        for (const auto& s : p.def.slots) {
            static const char* roles[] = {"Osc", "Pitch", "Amp", "Filter", "Shaper", "Gate", "Note-Index"};
            slots += std::string(slots.empty() ? "" : ",") + "[" + js(roles[static_cast<int>(s.role)]) + "," + js(s.formula) + "]";
        }
        for (int k = 0; k < 8; ++k) {
            const auto& kn = p.doc.knobs[static_cast<size_t>(k)];
            if (kn.name.empty()) continue;
            knobs += std::string(knobs.empty() ? "" : ",") + "[\"k" + std::to_string(k + 1) + "\"," + js(kn.name) + "," + render::num(kn.value) + "," +
                     render::num(kn.min) + "," + render::num(kn.max) + "]";
        }
        const double cost = p.costPerVoice;
        const int voices = p.maxVoices;
        if (b.knob >= 0) {
            sqn::PatchDef v = p.def;
            v.knobs[static_cast<size_t>(b.knob)] = b.value;
            emit(std::string(b.id) + "-variante", b.altText, renderBlock(v, p.o, b));
        } else if (b.altId) {
            Loaded alt;
            if (!load(presets + "/" + b.altId + ".sqnpatch", alt)) return 1;
            p.costPerVoice = alt.costPerVoice, p.maxVoices = alt.maxVoices;
            emit(b.altId, b.altText, renderBlock(alt.def, alt.o, b));
        }
        data += std::string(data.size() > 1 ? "," : "") + "{\"id\":" + js(b.id) + ",\"title\":" + js(b.title) + ",\"math\":" + js(b.math) +
                ",\"listen\":" + js(b.listen) + ",\"slots\":[" + slots + "],\"knobs\":[" + knobs + "],\"cost\":" + render::num(cost) +
                ",\"voices\":" + std::to_string(voices) + ",\"budget\":" + render::num(100.0 * cost * 32 / sqn::cost::kBudget) + ",\"clips\":[" + clips +
                "]}";
    }
    data += "]";
    std::ifstream in(tpl, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    std::string page = s.str();
    const std::string mark = "/*DATA*/null";
    const size_t m = page.find(mark);
    if (!in || m == std::string::npos) return std::fprintf(stderr, "bad template %s\n", tpl.c_str()), 1;
    page.replace(m, mark.size(), data);
    std::ofstream(out + "/index.html", std::ios::binary) << page;
    return failures ? 1 : 0;
}
