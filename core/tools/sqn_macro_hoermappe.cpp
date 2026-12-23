// sqn_macro_hoermappe: listening page for the macro proposals of the factory presets and start templates (listening only).
//   sqn_macro_hoermappe --presets presets --out build/macro-vorschlag [--only init:2,bass:2]
// Every clip runs until the sound has died away (at most kMaxTail). --only: a short page with just these macros (id:macro number).
// Every sound is rendered through the real engine (render_lib.h) at its stored macro positions, and once per macro with that
// macro at 0 and at 1. Nothing is level-matched: the listener has to hear real loudness changes. The tool also prints a report:
// loudness, peak, the largest loudness step over 21 positions, and the largest sample kink while a macro moves under a held note.
// Exit code 1: a patch does not load or compile, or a render has NaN/infinity or is silent.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/cost.h"

namespace fs = std::filesystem;

namespace {

struct MacroText {
    int macro;  // 0-based
    const char *what, *listen;
};

struct Sound {
    const char *dir, *id, *title, *script;
    double tail;
    const char* clipNote;  // what is played
    const char* moveNote;  // held note for the "macro moves" check
    std::vector<MacroText> macros;
};

const std::vector<Sound>& sounds() {
    static const std::vector<Sound> s = {
        {"factory", "init", "Init", "0 C3 100 0.4; 0.5 E3 100 0.4; 1 G3 100 0.4; 1.5 C4 100 0.4; 2.2 C3 100 1.2; 2.2 G3 100 1.2; 2.2 E4 100 1.2", 2.0,
         "Vier kurze Töne, dann ein Akkord.", "C3",
         {{0, "Mischt mehr oder weniger vom ersten Oberton (eine Oktave höher) dazu.", "Wird der Ton wirklich heller, oder nur ein bisschen anders?"},
          {1, "Bestimmt, wie lange der Ton nach dem Loslassen nachklingt.", "Ist links kurz genug und rechts lang genug? Achte auf den Schluss."}}},
        {"factory", "kick", "Kick", "0 C2 100 0.45; 0.6 C2 100 0.45; 1.2 C2 100 0.45; 1.8 C2 100 0.45; 2.4 C2 100 0.45; 3 C2 100 0.45", 0.6,
         "Sechs Schläge auf C2.", "C2",
         {{1, "Hält den Schlag kurz auf voller Lautstärke, bevor er ausklingt (bis 0,2 Sekunden).", "Wird der Schlag länger und satter, ohne zu dröhnen? Nach links geht es nicht weiter als heute."},
          {2, "Treibt den Sinus stärker in die Verzerrung.", "Von rund nach knallig: bleibt es eine Kick?"}}},
        {"factory", "bass", "Bass", "0 C2 100 0.4; 0.5 C2 85 0.4; 1 C3 100 0.4; 1.5 C2 85 0.4; 2 Ds2 100 0.4; 2.5 F2 90 0.4; 3 G2 100 0.4; 3.5 As1 95 0.4", 1.0,
         "Ein kurzes Bass-Riff.", "C2",
         {{0, "Öffnet oder schließt den Filter: mehr oder weniger Höhen.", "Links dumpf, rechts offen. Verschwindet links zu viel?"},
          {1, "Bestimmt, wie lange jede Note nach dem Loslassen nachklingt.", "Links abgehackt, rechts verschmieren die Noten: ist das noch brauchbar?"},
          {2, "Treibt den Klang stärker in die Verzerrung (Sättigung).", "Wird er kräftiger oder nur lauter?"}}},
        {"factory", "arp", "Arp", "0 C3 100 4.0; 0 Ds3 100 4.0; 0 G3 100 4.0", 0.6,
         "Ein gehaltener Mollakkord, zwei Takte Muster.", "C3",
         {{0, "Bestimmt, wie weit der Filter bei jedem Schritt aufgeht.", "Links weich und dunkel, rechts spitz und hell."},
          {1, "Bestimmt, wie lang jeder einzelne Schritt ist.", "Links kurz und luftig, rechts fast durchgehend: bleibt das Muster erkennbar?"}}},
        {"factory", "pad", "Pad", "0 C3 100 3.5; 0 Ds3 100 3.5; 0 G3 100 3.5; 0 As3 100 3.5", 3.0,
         "Ein Akkord, dann loslassen.", "C3",
         {{0, "Öffnet oder schließt den Filter der Fläche.", "Links warm und dumpf, rechts offen."},
          {1, "Bestimmt, wie lange die Fläche nach dem Loslassen nachklingt.", "Achte auf die zweite Hälfte. Wird es rechts zu matschig?"},
          {3, "Bestimmt, wie stark sich der Filter langsam auf und ab bewegt.", "Links steht der Klang still, rechts atmet er deutlich."}}},
        {"templates", "heartbeat", "Heartbeat", "0 C2 100 4.5", 0.4, "Eine tiefe Note.", "C2",
         {{1, "Macht jeden Herzschlag kürzer oder länger.", "Links ein Tick, rechts ein weiches Wummern."},
          {4, "Macht das Herz langsamer oder schneller.", "Klingt beides noch nach Herz? Beim Drehen während der Note kann es kurz stolpern."}}},
        {"templates", "waterdrop", "Water drop", "0 C4 100 0.6; 0.7 E4 100 0.6; 1.4 G4 100 0.6; 2.1 C5 100 0.6; 2.8 C4 100 1.0", 0.6, "Einzelne Tropfen.", "C4",
         {{1, "Macht den Tropfen kürzer oder länger.", "Links ein Klick, rechts ein Pfeifen?"},
          {3, "Bestimmt, wie stark die Tonhöhe beim Tropfen nach oben rutscht.", "Links ein gleichbleibender Ton, rechts ein deutliches Blubb."}}},
        {"templates", "siren", "Siren", "0 C4 100 4.5", 0.4, "Eine lange Note.", "C4",
         {{0, "Mischt einen Oberton dazu.", "Rechts schärfer: angenehm oder nervig?"},
          {3, "Bestimmt, wie weit die Sirene auf und ab schwingt.", "Links ein stehender Ton, rechts eine Oktave und mehr."},
          {4, "Bestimmt, wie schnell die Sirene schwingt.", "Von gemächlich bis hektisch."}}},
        {"templates", "arpeggio", "Arpeggio", "0 C3 100 4.49", 0.4, "Eine lange Note.", "C3",
         {{0, "Mischt mehr oder weniger Obertöne dazu.", "Links reiner Sinus, rechts kräftiger."},
          {1, "Bestimmt, wie lang jeder Ton der Folge klingt.", "Links gezupft, rechts fast gebunden."},
          {3, "Bestimmt die Sprungweite zwischen den Tönen (1 bis 5 Halbtöne, in Stufen).", "Alle Stufen musikalisch brauchbar?"}}},
        {"templates", "rollercoaster", "Roller coaster", "0 C3 100 4.5", 0.4, "Eine lange Note.", "C3",
         {{0, "Mischt den Oberton dazu.", "Unterschied hörbar genug?"},
          {3, "Bestimmt, wie hoch die Achterbahn fährt (0 bis 24 Halbtöne).", "Links ein stehender Ton."}}},
        {"templates", "piano", "Piano", "0 C3 100 0.6; 0.6 E3 100 0.6; 1.2 G3 100 0.6; 1.8 C4 100 2.0; 1.8 E4 100 2.0", 0.6, "Drei Töne und ein Akkord.", "C3",
         {{0, "Bestimmt, wie stark die Obertöne beim Anschlag sind.", "Links rund, rechts klirrend."},
          {1, "Bestimmt, wie lange eine gehaltene Note ausklingt.", "Links wie ein Zupfen, rechts fast eine Orgel."}}},
        {"templates", "distortion", "Distortion", "0 C2 100 0.8; 1 E2 100 0.8; 2 G2 100 0.8; 3 C3 100 1.0", 0.8, "Vier Töne.", "C2",
         {{1, "Bestimmt, wie lange der Ton nach dem Loslassen nachklingt.", "Achte auf die Lücken zwischen den Tönen."},
          {2, "Treibt den Sinus von rund bis fast rechteckig.", "Wird es nur schärfer oder auch deutlich lauter?"}}},
        {"templates", "inverse", "1/x sine", "0 C3 100 4.5", 0.6, "Eine lange Note.", "C3",
         {{1, "Bestimmt, wie lange der Ton nach dem Loslassen nachklingt.", "Nur am Schluss zu hören."},
          {3, "Bestimmt, wie stark das Wackeln den Klang verbiegt.", "Links ein reiner Sinus."}}},
        {"templates", "gravity", "Gravitational wave", "0 C2 100 4.5", 0.4, "Eine lange Note.", "C2",
         {{0, "Mischt einen Oberton dazu (links ist der heutige Klang).", "Passt der hellere Klang zum Effekt?"},
          {1, "Bestimmt, wie lange es bis zur Verschmelzung dauert (1 bis 4 Sekunden).", "Kommt die Spannung in beiden Fällen an?"}}},
        {"templates", "finalboss", "Final boss", "0 C2 100 4.5", 0.4, "Eine tiefe Note.", "C2",
         {{2, "Bestimmt, wie stark jeder Herzschlag die Verzerrung antreibt.", "Von harmlos bis böse."},
          {4, "Macht den Puls langsamer oder schneller.", "Beim Drehen während der Note kann es kurz stolpern."}}},
    };
    return s;
}

struct Loaded {
    sqn::Document doc;
    sqn::PatchDef def;
    render::Options o;
};

constexpr double kMaxTail = 12.0;

// Cuts the silence at the end: keeps 0.2 s after the last sample above -70 dBFS, never less than `minSeconds`.
void trimSilence(render::Audio& a, double minSeconds) {
    size_t last = 0;
    for (size_t i = 0; i < a.l.size(); ++i)
        if (std::fabs(a.l[i]) > 3.2e-4f || std::fabs(a.r[i]) > 3.2e-4f) last = i;
    const size_t n = std::min(a.l.size(), std::max(last + static_cast<size_t>(0.2 * a.sampleRate), static_cast<size_t>(minSeconds * a.sampleRate)));
    a.l.resize(n), a.r.resize(n);
}

render::Audio renderAt(const Loaded& p, const std::vector<render::Note>& notes, double tail, int macro, float pos) {
    render::Options o = p.o;
    o.tailSeconds = tail;
    if (macro >= 0) o.macros[static_cast<size_t>(macro)] = pos;
    return render::renderNotes(p.def, notes, o);
}

// Largest second difference (a kink or step shows up here) after the first 50 ms of a held note.
double kink(const render::Audio& a, double from, double to) {
    double m = 0;
    for (size_t i = static_cast<size_t>(from * a.sampleRate) + 2; i < std::min(a.l.size(), static_cast<size_t>(to * a.sampleRate)); ++i)
        m = std::max(m, std::fabs(static_cast<double>(a.l[i]) - 2.0 * a.l[i - 1] + a.l[i - 2]));
    return m;
}

// The macro moves 0 -> 1 -> 0 (each way 1 s) under a held note, one step per 128-sample block, like a hand on the knob.
double movingKink(const Loaded& p, const char* note, int macro) {
    constexpr double sr = 48000.0, start = 2.0, sweep = 2.0, len = 4.5;
    std::vector<render::Note> notes;
    std::string err;
    render::parseScript(std::string("0 ") + note + " 100 " + std::to_string(len), notes, err);
    long long frames = 0;
    auto ev = render::toEvents(notes, sr, &frames, 0.1);
    for (long long pos = static_cast<long long>(start * sr); pos < static_cast<long long>((start + sweep) * sr); pos += 128) {
        const double u = (static_cast<double>(pos) / sr - start) / sweep;
        sqn::MidiEvent e;
        e.type = sqn::MidiEvent::Type::Macro;
        e.note = macro;
        e.value = static_cast<float>(u < 0.5 ? 2 * u : 2 - 2 * u);
        ev.push_back({pos, e});
    }
    std::stable_sort(ev.begin(), ev.end(), [](const render::TimedEvent& x, const render::TimedEvent& y) { return x.pos < y.pos; });
    render::Options o = p.o;
    o.macros[static_cast<size_t>(macro)] = 0.0f;
    const double moving = kink(render::renderEvents(p.def, ev, frames, o, [](sqn::Synth&) {}), 0.05, len - 0.05);
    double still = 0;
    for (int i = 0; i <= 8; ++i) still = std::max(still, kink(renderAt(p, notes, 0.1, macro, static_cast<float>(i) / 8.0f), 0.05, len - 0.05));
    // A kink below -50 dBFS is not worth a warning, however small the resting one is.
    return render::toDb(moving) < -50.0 ? std::min(1.0, moving / std::max(still, 1e-9)) : moving / std::max(still, 1e-9);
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

std::string num(double v) { return std::isfinite(v) ? render::num(v) : std::string("null"); }

}  // namespace

int main(int argc, char** argv) {
    std::string presets, out, only, tpl = SQN_MACRO_HOERMAPPE_TEMPLATE;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--presets" && i + 1 < argc) presets = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--only" && i + 1 < argc) only = std::string(",") + argv[++i] + ",";
        else presets.clear(), i = argc;
    }
    if (presets.empty() || out.empty()) return std::fprintf(stderr, "usage: sqn_macro_hoermappe --presets <dir> --out <dir> [--only id:n,...]\n"), 2;
    fs::create_directories(out);
    int failures = 0;
    std::string data = "[";
    for (const Sound& snd : sounds()) {
        if (!only.empty() && only.find("," + std::string(snd.id) + ":") == std::string::npos) continue;
        Loaded p;
        const std::string err = render::loadPatchFile(presets + "/" + snd.dir + "/" + snd.id + ".sqnpatch", p.def, &p.doc, &p.o);
        if (!err.empty()) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
        const auto compiled = sqn::compilePatch(p.def);
        if (!compiled.patch) return std::fprintf(stderr, "%s does not compile\n", snd.id), 1;
        std::vector<render::Note> notes;
        std::string perr;
        if (!render::parseScript(snd.script, notes, perr)) return std::fprintf(stderr, "%s: %s\n", snd.id, perr.c_str()), 1;

        // one clip: render, check, write; returns its JSON and the loudness
        auto clip = [&](const std::string& name, int macro, float pos, double& lufs) {
            render::Audio a = renderAt(p, notes, kMaxTail, macro, pos);
            double end = 0;
            for (const render::Note& n : notes) end = std::max(end, n.time + n.length);
            trimSilence(a, end + 0.4);
            const render::Report r = render::measure(a);
            lufs = r.lufs;
            if (r.nanCount || r.infCount || !(r.lufs > -60)) ++failures, std::fprintf(stderr, "FAILED: %s\n", name.c_str());
            if (!render::writeWav24(out + "/" + name + ".wav", a)) ++failures, std::fprintf(stderr, "cannot write %s\n", name.c_str());
            return "{\"file\":" + js(name + ".wav") + ",\"lufs\":" + num(r.lufs) + ",\"peak\":" + num(r.peakDb) + "}";
        };
        double baseLufs = 0;
        const std::string base = clip(snd.id, -1, 0, baseLufs);
        std::printf("%-13s default %6.1f LUFS, voices %d, %.0f ns per voice\n", snd.id, baseLufs, compiled.patch->maxVoices, compiled.patch->costPerVoice);
        std::string macros;
        for (const MacroText& m : snd.macros) {
            if (!only.empty() && only.find("," + std::string(snd.id) + ":" + std::to_string(m.macro + 1) + ",") == std::string::npos) continue;
            const auto& md = p.doc.macros[static_cast<size_t>(m.macro)];
            const std::string tag = std::string(snd.id) + "-m" + std::to_string(m.macro + 1);
            double l0 = 0, l1 = 0;
            const std::string c0 = clip(tag + "-0", m.macro, 0.0f, l0), c1 = clip(tag + "-1", m.macro, 1.0f, l1);
            double lo = 1e9, hi = -1e9, jump = 0, prev = 0, peak = -1e9;
            for (int i = 0; i <= 20; ++i) {
                const render::Report r = render::measure(renderAt(p, notes, snd.tail, m.macro, static_cast<float>(i) / 20.0f));
                if (r.nanCount || r.infCount || !(r.lufs > -60)) ++failures, std::fprintf(stderr, "FAILED: %s at %d/20\n", tag.c_str(), i);
                lo = std::min(lo, r.lufs), hi = std::max(hi, r.lufs), peak = std::max(peak, r.peakDb);
                if (i > 0) jump = std::max(jump, std::fabs(r.lufs - prev));
                prev = r.lufs;
            }
            const double move = movingKink(p, snd.moveNote, m.macro);
            std::printf("    m%d %-11s pos %.2f  LUFS %6.1f / %6.1f / %6.1f  span %4.1f  max step %4.1f  peak %5.1f  moving kink x%.2f\n", m.macro + 1,
                        md.name.c_str(), static_cast<double>(md.value), l0, baseLufs, l1, hi - lo, jump, peak, move);
            macros += std::string(macros.empty() ? "" : ",") + "{\"n\":" + std::to_string(m.macro + 1) + ",\"name\":" + js(md.name) +
                      ",\"pos\":" + num(static_cast<double>(md.value)) + ",\"what\":" + js(m.what) + ",\"listen\":" + js(m.listen) +
                      ",\"move\":" + num(move) + ",\"zero\":" + c0 + ",\"one\":" + c1 + "}";
        }
        data += std::string(data.size() > 1 ? "," : "") + "{\"id\":" + js(snd.id) + ",\"title\":" + js(snd.title) + ",\"kind\":" +
                js(std::string(snd.dir) == "factory" ? "Preset" : "Vorlage") + ",\"played\":" + js(snd.clipNote) + ",\"base\":" + base + ",\"macros\":[" +
                macros + "]}";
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
