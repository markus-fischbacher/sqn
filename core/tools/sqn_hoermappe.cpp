// sqn_hoermappe: renders the listening folder ("Hörmappe") for the Phase 1 listening decisions: 24-bit WAV files plus one
// offline index.html (template: hoermappe.html.in). Uses the real engine through render_lib.h, like sqn_render.
//   sqn_hoermappe --presets presets/factory --out build/hoermappe [--template FILE] [--lufs -16]
// Cases: levels (peak-normalized as now, and equal loudness), aliasing (4x / 8x), Bass and Pad filter variants, Arp variants,
// voice-stealing clicks. Every file is self-checked (length, no NaN/inf, peak under the ceiling, not silent); a failure exits with 1.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "alias_measure.h"
#include "render_lib.h"

namespace fs = std::filesystem;

namespace {

constexpr double kCeilingLin = 0.891;  // -1 dBFS, the limiter's hard promise

struct Clip {
    std::string id, file, title;
    render::Audio audio;
    render::Report rep;
    std::string extra;  // JSON fragment with more numbers (alias dB)
};

std::vector<Clip> g_clips;
int g_failed = 0;

std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        o += c;
    }
    return o;
}

std::string fnum(double v) { return render::num(v); }

render::Audio concat(const std::vector<const render::Audio*>& parts, double gapSeconds) {
    render::Audio out;
    out.sampleRate = parts[0]->sampleRate;
    const size_t gap = static_cast<size_t>(std::llround(gapSeconds * out.sampleRate));
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) out.l.insert(out.l.end(), gap, 0.0f), out.r.insert(out.r.end(), gap, 0.0f);
        out.l.insert(out.l.end(), parts[i]->l.begin(), parts[i]->l.end());
        out.r.insert(out.r.end(), parts[i]->r.begin(), parts[i]->r.end());
    }
    return out;
}

// Self-check of one file: expected length (frames), finite, under the ceiling, not silent.
void check(const Clip& c, long long expectFrames) {
    const render::Report& r = c.rep;
    const char* bad = nullptr;
    if (expectFrames >= 0 && r.frames != expectFrames) bad = "wrong length";
    else if (r.frames < 4800) bad = "too short";
    else if (r.nanCount || r.infCount) bad = "NaN or inf";
    else if (std::pow(10.0, r.peakDb / 20.0) > kCeilingLin + 1e-4) bad = "peak over the ceiling";
    else if (r.peakDb < -60.0) bad = "silent";
    if (bad) std::fprintf(stderr, "SELF-CHECK FAILED %s: %s (peak %.2f dBFS, %lld frames)\n", c.file.c_str(), bad, r.peakDb, r.frames);
    if (bad) ++g_failed;
}

void add(const std::string& id, const std::string& title, render::Audio a, const std::string& dir, long long expectFrames = -1, const std::string& extra = "") {
    Clip c;
    c.id = id;
    c.file = id + ".wav";
    c.title = title;
    c.audio = std::move(a);
    c.rep = render::measure(c.audio);
    c.extra = extra;
    check(c, expectFrames);
    if (!render::writeWav24(dir + "/" + c.file, c.audio)) {
        std::fprintf(stderr, "cannot write %s\n", c.file.c_str());
        std::exit(1);
    }
    std::printf("%-26s %6.1f s  peak %7.2f dBFS  %7.1f LUFS\n", c.file.c_str(), static_cast<double>(c.rep.frames) / c.audio.sampleRate, c.rep.peakDb, c.rep.lufs);
    g_clips.push_back(std::move(c));
}

struct Preset {
    std::string key;
    sqn::PatchDef def;
    render::Options opt;
    std::string script;
    double tail;
};

render::Audio play(const sqn::PatchDef& def, render::Options o, const std::string& script, double tail, long long* frames = nullptr) {
    std::vector<render::Note> notes;
    std::string e;
    if (!render::parseScript(script, notes, e)) std::fprintf(stderr, "script error: %s\n", e.c_str()), std::exit(2);
    o.tailSeconds = tail;
    long long f = 0;
    render::toEvents(notes, o.sampleRate, &f, tail);
    if (frames) *frames = f;
    return render::renderNotes(def, notes, o);
}

// Equal loudness: raise or lower the patch gain (before the limiter, like the real preset gain) until the integrated loudness
// hits `target`; never let the peak go above `maxPeakDb` (then the target is missed and the result says so).
double equalLoudness(const Preset& p, double target, double maxPeakDb, render::Audio& out) {
    render::Options o = p.opt;
    double gain = o.patchGainDb;
    for (int it = 0; it < 6; ++it) {
        o.patchGainDb = static_cast<float>(std::clamp(gain, -24.0, 24.0));
        out = play(p.def, o, p.script, p.tail);
        const render::Report r = render::measure(out);
        const double step = std::min(target - r.lufs, maxPeakDb - r.peakDb);
        if (std::fabs(step) < 0.02) break;
        gain += step;
    }
    return o.patchGainDb;
}

// ---- patch variants (the knob numbers are the prototype values of the factory files)
sqn::PatchDef withKnobs(sqn::PatchDef d, std::initializer_list<std::pair<int, float>> k) {
    for (const auto& x : k) d.knobs[static_cast<size_t>(x.first - 1)] = x.second;
    return d;
}

}  // namespace

int main(int argc, char** argv) {
    std::string presetsDir = "presets/factory", outDir = "build/hoermappe", tmplPath;
#ifdef SQN_HOERMAPPE_TEMPLATE
    tmplPath = SQN_HOERMAPPE_TEMPLATE;
#endif
    double lufsTarget = -18.0;  // all five phrases reach it below the limiter; the Arp chord is the limit (about -17 LUFS at peak -1.5)
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : (std::fputs("missing value\n", stderr), std::exit(2), std::string()); };
        if (a == "--presets") presetsDir = next();
        else if (a == "--out") outDir = next();
        else if (a == "--template") tmplPath = next();
        else if (a == "--lufs") lufsTarget = std::atof(next().c_str());
        else return std::fputs("usage: sqn_hoermappe [--presets DIR] [--out DIR] [--template FILE] [--lufs LUFS]\n", stderr), 2;
    }
    std::error_code ec;
    fs::create_directories(outDir, ec);
    if (ec) return std::fprintf(stderr, "cannot create %s\n", outDir.c_str()), 1;
    for (const auto& e : fs::directory_iterator(outDir))  // only what an earlier run wrote: wav files and the page
        if (e.path().extension() == ".wav" || e.path().filename() == "index.html") fs::remove(e.path(), ec);

    // ---------------------------------------------------------------- presets and their phrases (120 bpm, so one beat = 0.5 s)
    struct Def {
        const char* key;
        const char* script;
        double tail;
    };
    const Def defs[] = {
        {"init", "0 C3 100 0.4; 0.5 E3 100 0.4; 1 G3 100 0.4; 1.5 C4 100 0.4; 2.2 C3 100 1.8; 2.2 G3 100 1.8; 2.2 E4 100 1.8", 0.6},
        {"kick", "0 C2 100 0.3; 0.5 C2 100 0.3; 1 C2 100 0.3; 1.5 C2 100 0.3; 2 C2 100 0.3; 2.5 C2 100 0.3; 3 C2 100 0.3; 3.5 C2 100 0.3", 0.6},
        {"bass", "0 C2 100 0.4; 0.5 C2 85 0.4; 1 C3 100 0.4; 1.5 C2 85 0.4; 2 Ds2 100 0.4; 2.5 F2 90 0.4; 3 G2 100 0.4; 3.5 As1 95 0.4", 0.6},
        {"arp", "0 C3 100 4; 0 Ds3 100 4; 0 G3 100 4", 0.6},
        {"pad", "0 C3 100 4.5; 0 G3 100 4.5; 0 As3 100 4.5; 0 Ds4 100 4.5", 1.5},
    };
    const char* const names[] = {"Init", "Kick", "Bass", "Arp", "Pad"};
    std::vector<Preset> presets;
    for (const Def& d : defs) {
        Preset p;
        p.key = d.key;
        p.opt = render::refOptions();
        const std::string e = render::loadPatchFile(presetsDir + "/" + d.key + ".sqnpatch", p.def, nullptr, &p.opt);
        if (!e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
        p.script = d.script;
        p.tail = d.tail;
        presets.push_back(std::move(p));
    }
    auto gainOf = [](const Preset& p) { return static_cast<double>(p.opt.patchGainDb); };

    // ---------------------------------------------------------------- 1 levels (as normalized now)
    std::vector<render::Audio> now;
    for (const Preset& p : presets) now.push_back(play(p.def, p.opt, p.script, p.tail));
    for (size_t i = 0; i < presets.size(); ++i) add("pegel-" + presets[i].key, names[i], now[i], outDir);
    {
        std::vector<const render::Audio*> v;
        for (const auto& a : now) v.push_back(&a);
        add("pegel-alle", "alle fünf nacheinander", concat(v, 0.5), outDir);
    }
    // ---------------------------------------------------------------- 2 equal loudness
    std::vector<render::Audio> eq;
    std::string eqExtra;
    for (size_t i = 0; i < presets.size(); ++i) {
        render::Audio a;
        const double g = equalLoudness(presets[i], lufsTarget, -1.5, a);
        eq.push_back(a);
        add("lautheit-" + presets[i].key, names[i], a, outDir, -1,
            "\"patch_gain_db\": " + fnum(g) + ", \"patch_gain_now_db\": " + fnum(gainOf(presets[i])));
    }
    {
        std::vector<const render::Audio*> v;
        for (const auto& a : eq) v.push_back(&a);
        add("lautheit-alle", "alle fünf nacheinander", concat(v, 0.5), outDir);
    }

    // ---------------------------------------------------------------- 3 aliasing: a melody up to ~10 kHz through tanh(27 x)
    {
        // MIDI 123 = 9.9 kHz. Hz of a note: 440 * 2^((n-69)/12).
        const std::string dense =
            "0 C6 127 0.2; 0.25 E6 127 0.2; 0.5 G6 127 0.2; 0.75 C7 127 0.2; 1 E7 127 0.2; 1.25 G7 127 0.2; 1.5 C8 127 0.2; 1.75 E8 127 0.2;"
            "2 G8 127 0.2; 2.25 C9 127 0.2; 2.5 E9 127 0.2; 2.75 123 127 0.2; 3 E9 127 0.2; 3.25 C9 127 0.2; 3.5 G8 127 0.2; 3.75 E8 127 0.2;"
            "4 C8 127 0.2; 4.25 G7 127 0.2; 4.5 E7 127 0.2; 4.75 C7 127 0.2; 5 G6 127 0.4";
        const std::string sparse = "0 C7 127 1.2; 2 C8 127 1.2; 4 C9 127 1.2; 6 123 127 1.2";
        std::vector<int> midis;
        for (const std::string* sc : {&dense, &sparse}) {
            std::vector<render::Note> ns;
            std::string e;
            render::parseScript(*sc, ns, e);
            for (const auto& n : ns) midis.push_back(n.note);
        }
        std::sort(midis.begin(), midis.end());
        midis.erase(std::unique(midis.begin(), midis.end()), midis.end());
        auto hz = [](int n) { return 440.0 * std::pow(2.0, (n - 69) / 12.0); };
        // measured alias distance (dB below the tone) per note, 4x and 8x with ADAA, like core/tests: lower is better
        std::string table = "[";
        double worst4 = -999, worst8 = -999, worst1 = -999;
        for (int n : midis) {
            const double a4 = alias::measure(hz(n), 27.0f, 4, true).upTo20k, a8 = alias::measure(hz(n), 27.0f, 8, true).upTo20k;
            const double a1 = alias::measure(hz(n), 27.0f, 1, true).upTo20k;
            worst4 = std::max(worst4, a4), worst8 = std::max(worst8, a8), worst1 = std::max(worst1, a1);
            table += std::string(table.size() > 1 ? "," : "") + "{\"hz\": " + fnum(hz(n)) + ", \"os1\": " + fnum(a1) + ", \"os4\": " + fnum(a4) + ", \"os8\": " + fnum(a8) + "}";
        }
        table += "]";
        auto aliasPatch = [](int os) {
            sqn::PatchDef d;
            d.name = "alias";
            d.slots = {{sqn::Role::Amp, "min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 40))"},
                       {sqn::Role::Osc, "sin(tau * ph)"},
                       {sqn::Role::Shaper, "tanh(27 * s2) / tanh(27)"}};
            d.slots[2].oversample = os;
            d.slots[2].adaa = true;
            return d;
        };
        render::Options o = render::refOptions();
        o.masterGainDb = -18.0f;  // the saturated tone is loud and bright: -18 dB master, peak about -18 dBFS
        const char* nm[] = {"1x (nur Vergleich)", "4x", "8x"};
        const int os[] = {1, 4, 8};
        for (int k = 0; k < 3; ++k) {
            add(std::string("alias-dicht-") + (k == 0 ? "1x" : os[k] == 4 ? "4x" : "8x"), nm[k], play(aliasPatch(os[k]), o, dense, 0.4), outDir);
            add(std::string("alias-duenn-") + (k == 0 ? "1x" : os[k] == 4 ? "4x" : "8x"), nm[k], play(aliasPatch(os[k]), o, sparse, 0.4), outDir);
        }
        g_clips.push_back(Clip{"_alias_table", "", "", {}, {}, "\"table\": " + table + ", \"worst1\": " + fnum(worst1) + ", \"worst4\": " + fnum(worst4) + ", \"worst8\": " + fnum(worst8)});
    }

    // ---------------------------------------------------------------- 4 Bass and Pad filter variants (A = the factory file as it is)
    std::string variants = "{";
    auto variantJson = [&](const std::string& key, const std::string& letter, const std::string& what) {
        variants += std::string(variants.size() > 1 ? "," : "") + "\"" + key + "-" + letter + "\": \"" + esc(what) + "\"";
    };
    {
        const Preset& b = presets[2];
        struct V {
            const char* l;
            sqn::PatchDef d;
            float res;
            const char* what;
        } vs[] = {
            {"a", b.def, 0.35f, "aktuell: Öffnung k2 = 36, Geschwindigkeit k3 = 6, Anschlag k4 = 12, Resonanz 0,35"},
            {"b", withKnobs(b.def, {{2, 22}, {4, 6}}), 0.25f, "dunkler: k2 = 22, k4 = 6, Resonanz 0,25"},
            {"c", withKnobs(b.def, {{2, 52}, {3, 4}, {4, 24}}), 0.45f, "heller und bissiger: k2 = 52, k3 = 4 (öffnet langsamer zu), k4 = 24, Resonanz 0,45"},
        };
        for (auto& v : vs) {
            v.d.filterResonance = v.res;
            variantJson("bass", v.l, v.what);
            add(std::string("bass-") + v.l, std::string("Bass ") + v.l, play(v.d, b.opt, b.script, b.tail), outDir);
        }
        const Preset& p = presets[4];
        struct W {
            const char* l;
            sqn::PatchDef d;
            float res;
            const char* what;
        } ws[] = {
            {"a", p.def, 0.15f, "aktuell: Mitte k1 = 44, Tiefe k2 = 14, Rate k3 = 0,2, Resonanz 0,15"},
            {"b", withKnobs(p.def, {{1, 34}, {2, 10}}), 0.15f, "dunkler: k1 = 34, k2 = 10"},
            {"c", withKnobs(p.def, {{1, 56}, {2, 20}}), 0.25f, "heller und lebendiger: k1 = 56, k2 = 20, Resonanz 0,25"},
        };
        for (auto& w : ws) {
            w.d.filterResonance = w.res;
            variantJson("pad", w.l, w.what);
            add(std::string("pad-") + w.l, std::string("Pad ") + w.l, play(w.d, p.opt, p.script, p.tail), outDir);
        }
    }
    // ---------------------------------------------------------------- 5 Arp variants
    {
        const Preset& a = presets[3];
        sqn::PatchDef pent = a.def;  // B: minor pentatonic, stepping 0 1 2 3 4 3 2 1 (calmer, no leaps)
        pent.scale = 7;
        pent.slots[1].formula = "4 - abs(mod(floor(beat * 4), 8) - 4)";
        sqn::PatchDef busy = a.def;  // C: 9 of 16 steps, Dorian
        busy.scale = 4;
        busy.slots[0].formula = "floor((mod(floor(beat * 4), 16) + 1) * 9 / 16) - floor(mod(floor(beat * 4), 16) * 9 / 16)";
        variantJson("arp", "a", "aktuell: Moll, Rhythmus 7 von 16, Stufen 0 2 4 6 7 6 4 2 (Terzen auf und ab)");
        variantJson("arp", "b", "ruhiger: Moll-Pentatonik, Rhythmus 7 von 16, Stufen 0 1 2 3 4 3 2 1 (keine Sprünge)");
        variantJson("arp", "c", "dichter: Dorisch, Rhythmus 9 von 16, Stufen wie aktuell");
        add("arp-a", "Arp A", play(a.def, a.opt, a.script, a.tail), outDir);
        add("arp-b", "Arp B", play(pent, a.opt, a.script, a.tail), outDir);
        add("arp-c", "Arp C", play(busy, a.opt, a.script, a.tail), outDir);
    }
    variants += "}";

    // ---------------------------------------------------------------- 6 clicks: voice stealing at full polyphony (16 voices)
    {
        const Preset& init = presets[0];
        const Preset& pad = presets[4];
        std::string s1, s2;
        const char* names16[] = {"C3", "E3", "G3", "C4", "D3", "F3", "A3", "D4"};
        for (int i = 0; i < 28; ++i) s1 += std::to_string(0.12 * i) + " " + names16[i % 8] + " 100 4; ";  // 28 notes, 16 voices: 12 steals
        for (int i = 0; i < 10; ++i) s2 += std::to_string(0.4 * i) + " " + names16[i % 8] + " 100 6; ";  // unison 4 x 4 notes = 16 voices, 6 steals
        render::Options oi = init.opt, op = pad.opt;
        oi.polyphony = 16, op.polyphony = 16;
        oi.masterGainDb -= 24.0f, op.masterGainDb -= 12.0f;  // many voices add up: keep the limiter out of the click test
        add("klick-init", "Init, 28 Noten bei 16 Stimmen", play(init.def, oi, s1, 1.0), outDir);
        add("klick-pad", "Pad, 10 Noten (Unison 4, 16 Stimmen)", play(pad.def, op, s2, 1.5), outDir);
    }

    // ---------------------------------------------------------------- ui shots (made by another thread, optional)
    std::vector<std::string> shots;
    for (const fs::path& dir : {fs::path(outDir).parent_path() / "ui-shots", fs::path(outDir) / "ui-shots"})
        if (fs::is_directory(dir)) {
            fs::create_directories(fs::path(outDir) / "ui-shots", ec);
            std::vector<fs::path> pngs;
            for (const auto& e : fs::directory_iterator(dir))
                if (e.path().extension() == ".png") pngs.push_back(e.path());
            std::sort(pngs.begin(), pngs.end());
            for (const auto& p : pngs) {
                if (dir != fs::path(outDir) / "ui-shots") fs::copy_file(p, fs::path(outDir) / "ui-shots" / p.filename(), fs::copy_options::overwrite_existing, ec);
                shots.push_back("ui-shots/" + p.filename().string());
            }
            break;
        }

    // ---------------------------------------------------------------- data + page
    std::ostringstream js;
    js << "{\n\"lufs_target\": " << fnum(lufsTarget) << ",\n\"variants\": " << variants << ",\n\"clips\": {\n";
    double totalSeconds = 0;
    std::string tableJson = "null";
    bool first = true;
    for (const Clip& c : g_clips) {
        if (c.id == "_alias_table") {
            tableJson = "{" + c.extra + "}";
            continue;
        }
        const double sec = static_cast<double>(c.rep.frames) / c.audio.sampleRate;
        totalSeconds += sec;
        js << (first ? "" : ",\n") << "\"" << c.id << "\": {\"file\": \"" << c.file << "\", \"title\": \"" << esc(c.title) << "\", \"seconds\": " << fnum(sec)
           << ", \"peak\": " << fnum(c.rep.peakDb) << ", \"true_peak\": " << fnum(c.rep.truePeakDb) << ", \"lufs\": " << fnum(c.rep.lufs)
           << (c.extra.empty() ? "" : ", " + c.extra) << "}";
        first = false;
    }
    js << "\n},\n\"alias\": " << tableJson << ",\n\"total_seconds\": " << fnum(totalSeconds) << ",\n\"shots\": [";
    for (size_t i = 0; i < shots.size(); ++i) js << (i ? "," : "") << "\"" << esc(shots[i]) << "\"";
    js << "]\n}";

    std::ifstream tf(tmplPath);
    std::ostringstream tb;
    tb << tf.rdbuf();
    std::string page = tb.str();
    const std::string marker = "/*DATA*/null";
    const size_t at = page.find(marker);
    if (!tf || at == std::string::npos) return std::fprintf(stderr, "cannot read the page template %s\n", tmplPath.c_str()), 1;
    page.replace(at, marker.size(), js.str());
    std::ofstream hf(outDir + "/index.html", std::ios::binary);
    hf << page;
    if (!hf) return std::fprintf(stderr, "cannot write index.html\n"), 1;

    std::printf("\n%zu files, %.0f s of audio in %s\n", g_clips.size() - 1, totalSeconds, outDir.c_str());
    if (g_failed) return std::fprintf(stderr, "%d file(s) failed the self-check\n", g_failed), 1;
    std::puts("self-check: all files ok");
    return 0;
}
