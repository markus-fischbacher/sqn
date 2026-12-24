// Listening files of the dice (package 6 of PLAN-phase3): 5 throws of "Neu wuerfeln" per type at strength 50 with fixed
// seeds, and 3 mutations of the factory preset "Bass" at strength 20, 50 and 90, each with a phrase that suits the type,
// levelled to -18 LUFS. WAV files and levels.txt, no page. Without --net every throw is taken as the recipe builds it
// and levelled here; with --net the safety net (package 7) checks and levels it, the file is the patch as it is, and
// list.json says for each file what to listen for.
//   sqn_dice_hoermappe --presets presets/factory --out build/hoermappe-wuerfel [--net 1]
// With --more 1 the files of the three types of spec section 19 instead: 8 throws per type at strength 50 with the fixed
// seeds 7000 + 100 * type number + 1 .. 8, and a mutate series (strength 20, 50, 90) from the first one; always with the net.
// With --arp 1 the files of the arp (spec 5.3): the throws of the seeds 1 .. 8 at strength 50 with the net, each with one
// held key over four bars at 124 BPM, the first one also with a held chord, a mutate series from it, and the arp patches
// found in --old DIR (throws of an earlier recipe) with the same key. All files at -18 LUFS.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "level_target.h"
#include "sqn/dice_net.h"

using namespace sqn;

namespace {

// Like the plugin plays the patch: all engine settings and values of the document. `bpm` 0 = no host (120).
render::Audio play(const Document& d, const leveltarget::Phrase& phrase, double bpm = 0.0) {
    std::vector<render::Note> notes;
    std::string e;
    if (!render::parseScript(phrase.script, notes, e)) std::fprintf(stderr, "script error: %s\n", e.c_str()), std::exit(2);
    long long frames = 0;
    render::Options o;
    o.settled = true;
    o.bpm = bpm;
    const auto ev = render::toEvents(notes, o.sampleRate, &frames, phrase.tail);
    return render::renderEvents(toPatchDef(d), ev, frames, o, [&](Synth& s) {
        applyEngineSettings(d, s);
        applyParams(d, s);
    });
}

struct Entry {
    std::string file, type, code, title, listen;
    double lufs, truePeak;
};

// The patch as it is (the safety net has set its gain), with its line for list.json.
bool writeAsIs(const Document& d, const char* phraseKey, const std::string& dir, Entry e, std::vector<Entry>& list, std::FILE* report) {
    const render::Audio a = play(d, *leveltarget::findPhrase(phraseKey));
    const render::Report r = render::measure(a);
    e.lufs = r.lufs;
    e.truePeak = r.truePeakDb;
    std::fprintf(report, "%-24s %5.1f s  %7.2f LUFS  true peak %6.2f dBFS  patch_gain %6.2f dB  %s\n", e.file.c_str(),
                 static_cast<double>(a.l.size()) / a.sampleRate, r.lufs, r.truePeakDb, d.setting(Setting::PatchGainDb), e.code.c_str());
    const bool ok = render::writeWav24(dir + "/" + e.file + ".wav", a);
    e.file += ".wav";
    list.push_back(std::move(e));
    return ok;
}

void writeList(const std::string& path, const std::vector<Entry>& list) {
    std::FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "[\n");
    for (size_t i = 0; i < list.size(); ++i) {
        const Entry& e = list[i];  // the texts are fixed ASCII and UTF-8 without quotes or backslashes
        const std::string id = e.file.substr(0, e.file.rfind('.'));
        std::fprintf(f, "  {\"id\": \"%s\", \"file\": \"%s\", \"type\": \"%s\", \"seed\": \"%s\", \"title\": \"%s\", \"listen\": \"%s\", \"lufs\": %.2f, \"truePeakDb\": %.2f}%s\n",
                     id.c_str(), e.file.c_str(), e.type.c_str(), e.code.c_str(), e.title.c_str(), e.listen.c_str(), e.lufs, e.truePeak, i + 1 < list.size() ? "," : "");
    }
    std::fprintf(f, "]\n");
    std::fclose(f);
}

// patch_gain_db to -18 LUFS with the peak under -1.5 dBFS (the rule of the factory presets), then the file.
bool write(Document d, const leveltarget::Phrase& phrase, const std::string& dir, const std::string& file, std::FILE* report, const char* note, double bpm = 0.0) {
    double gain = 0;
    render::Audio a;
    render::Report r;
    for (int i = 0; i < 6; ++i) {
        d.settings[static_cast<size_t>(Setting::PatchGainDb)] = std::clamp(gain, -24.0, 24.0);
        a = play(d, phrase, bpm);
        r = render::measure(a);
        const double step = std::min(leveltarget::kTargetLufs - r.lufs, leveltarget::kMaxPeakDb - r.peakDb);
        if (!std::isfinite(step) || std::fabs(step) < 0.02) break;
        gain += step;
    }
    const double seconds = static_cast<double>(a.l.size()) / a.sampleRate;
    std::fprintf(report, "%-24s %5.1f s  %7.2f LUFS  peak %6.2f dBFS  patch_gain %6.2f dB  %s\n", file.c_str(), seconds, r.lufs, r.peakDb,
                 d.setting(Setting::PatchGainDb), note);
    return render::writeWav24(dir + "/" + file + ".wav", a);
}

// The listening files of the types of spec section 19. The seeds are fixed by this rule, not picked by ear or by
// measurement; a throw that fails stops the tool.
int moreTypes(const std::string& out, std::FILE* report) {
    struct Kind {
        DiceType type;
        const char* key;
        const char* title;
        const char* listen[8];
        const char* mutate;
    };
    const Kind kinds[] = {
        {DiceType::Stab, "stab", "Stab",
         {"Ist das ein kurzer, klarer Schlag, den Du als Akkord-Stich einsetzen w\xC3\xBCrdest?", "H\xC3\xB6rst Du den Akkord sauber, ohne Matsch?",
          "Ist der Anschlag knackig, ohne zu klicken?", "Ist der Klang hell genug, ohne zu schreien?",
          "Kommt der letzte, l\xC3\xA4ngere Schlag nat\xC3\xBCrlich zum Ende?", "Klingt er anders als die bisherigen Stabs?",
          "Hat er genug K\xC3\xB6rper, oder klingt er d\xC3\xBCnn?", "W\xC3\xBCrdest Du diesen Stab behalten?"},
         "Noch derselbe Stab, nur anders gef\xC3\xA4rbt?"},
        {DiceType::Fx, "fx", "Effekt-Klang",
         {"W\xC3\xBCrdest Du das als \xC3\x9C" "bergang oder Akzent benutzen?", "Endet er von selbst und sauber, ohne Knacks?",
          "Hat er eine klare Bewegung (rauf, runter, wackeln)?", "Ist er interessant, ohne weh zu tun?",
          "Klingt er anders als die anderen Effekte?", "Passt die L\xC3\xA4nge, oder ist er zu kurz oder zu lang?",
          "H\xC3\xB6rst Du st\xC3\xB6rendes Kratzen, das nicht gewollt wirkt?", "W\xC3\xBCrdest Du diesen Effekt behalten?"},
         "Noch derselbe Effekt, nur ver\xC3\xA4ndert?"},
    };
    const std::atomic<uint64_t> job{0};
    const DiceJudge judge = diceSafetyNet();
    std::vector<Entry> list;
    Document init;
    init.slots = {{1, "", Role::Osc, "sin(tau * ph)"}};
    init.nextSlotId = 2;
    bool ok = true;
    auto save = [&](const Document& d, const std::string& file) {
        if (std::FILE* f = std::fopen((out + "/" + file + ".sqnpatch").c_str(), "wb")) {
            const std::string bytes = serializePatch(d);
            std::fwrite(bytes.data(), 1, bytes.size(), f);
            std::fclose(f);
        }
    };
    for (const Kind& k : kinds) {
        const uint64_t base = 7000 + 100 * static_cast<uint64_t>(k.type);
        Document first;
        for (int n = 1; n <= 8; ++n) {
            DiceRequest q;
            q.type = k.type;
            q.seed = base + static_cast<uint64_t>(n);
            q.lang = Lang::De;
            const DiceResult res = roll(init, q, job, judge);
            if (!res.ok) return std::fprintf(stderr, "%s %d: %s\n", k.key, n, res.error.message.c_str()), 1;
            const std::string file = std::string(k.key) + "-" + std::to_string(n);
            ok = writeAsIs(res.doc, k.key, out,
                           {file, k.key, formatDiceCode(q.type, q.strength, q.seed), std::string(k.title) + ", Wurf " + std::to_string(n), k.listen[n - 1], 0, 0},
                           list, report) && ok;
            save(res.doc, file);
            if (n == 1) first = res.doc;
        }
        int m = 1;
        for (const int strength : {20, 50, 90}) {
            DiceRequest q;
            q.type = k.type;
            q.mode = DiceMode::Mutate;
            q.seed = base + 90 + static_cast<uint64_t>(m);
            q.strength = strength;
            q.lang = Lang::De;
            const DiceResult res = roll(first, q, job, judge);
            if (!res.ok) return std::fprintf(stderr, "%s mutate %d: %s\n", k.key, strength, res.error.message.c_str()), 1;
            const std::string file = std::string("mutate-") + k.key + "-" + std::to_string(m++);
            ok = writeAsIs(res.doc, k.key, out,
                           {file, k.key, formatDiceSeed(q.seed), std::string(k.title) + " Wurf 1 mutiert, St\xC3\xA4rke " + std::to_string(strength), k.mutate, 0, 0},
                           list, report) && ok;
            save(res.doc, file);
        }
    }
    writeList(out + "/list.json", list);
    return ok ? 0 : 1;
}

// The listening files of the arp. The seeds are the first eight, not picked by ear or by measurement.
int arpFiles(const std::string& out, const std::string& old, std::FILE* report) {
    constexpr double kBpm = 124.0;
    // Four bars of 4/4 are 16 beats; the key is let go there.
    const leveltarget::Phrase one{"arp-key", "0 C3 100 7.742", 0.6};
    const leveltarget::Phrase chord{"arp-chord", "0 C3 100 7.742; 0 Ds3 100 7.742; 0 G3 100 7.742", 0.6};
    const std::atomic<uint64_t> job{0};
    const DiceJudge judge = diceSafetyNet();
    Document init;
    init.slots = {{1, "", Role::Osc, "sin(tau * ph)"}};
    init.nextSlotId = 2;
    bool ok = true;
    auto file = [&](const Document& d, const std::string& name, const leveltarget::Phrase& phrase, const std::string& note) {
        ok = write(d, phrase, out, name, report, note.c_str(), kBpm) && ok;
        if (std::FILE* f = std::fopen((out + "/" + name + ".sqnpatch").c_str(), "wb")) {
            const std::string bytes = serializePatch(d);
            std::fwrite(bytes.data(), 1, bytes.size(), f);
            std::fclose(f);
        }
    };
    auto thrown = [&](const Document& from, DiceMode mode, uint64_t seed, int strength, Document& into) {
        DiceRequest q;
        q.type = DiceType::Arp;
        q.mode = mode;
        q.seed = seed;
        q.strength = strength;
        q.lang = Lang::De;
        const DiceResult res = roll(from, q, job, judge);
        if (!res.ok) return std::fprintf(stderr, "arp seed %llu: %s\n", static_cast<unsigned long long>(seed), res.error.message.c_str()), false;
        into = res.doc;
        return true;
    };
    Document first, d;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        if (!thrown(init, DiceMode::New, seed, 50, d)) return 1;
        file(d, "arp-" + std::to_string(seed), one, formatDiceCode(DiceType::Arp, 50, seed));
        if (seed == 1) first = d;
    }
    file(first, "arp-1-chord", chord, "the first throw, a held chord");
    int m = 1;
    for (const int strength : {20, 50, 90}) {
        if (!thrown(first, DiceMode::Mutate, 100 + static_cast<uint64_t>(m), strength, d)) return 1;
        file(d, "mutate-arp-" + std::to_string(m++), one, "mutate, strength " + std::to_string(strength));
    }
    if (old.empty()) return ok ? 0 : 1;
    for (const int n : {1, 5}) {  // the first and the last of the five throws heard before
        sqn::PatchDef def;
        Document before;
        const std::string path = old + "/arp-" + std::to_string(n) + ".sqnpatch";
        if (const std::string e = render::loadPatchFile(path, def, &before); !e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
        file(before, "old-arp-" + std::to_string(n), one, "the recipe of version 1");
        if (n == 1) file(before, "old-arp-1-chord", chord, "the recipe of version 1, a held chord");
    }
    return ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
    std::string presets, out, old;
    bool net = false, more = false, arp = false;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--presets")) presets = argv[i + 1];
        else if (!std::strcmp(argv[i], "--out")) out = argv[i + 1];
        else if (!std::strcmp(argv[i], "--net")) net = std::strcmp(argv[i + 1], "0") != 0;
        else if (!std::strcmp(argv[i], "--more")) more = std::strcmp(argv[i + 1], "0") != 0;
        else if (!std::strcmp(argv[i], "--arp")) arp = std::strcmp(argv[i + 1], "0") != 0;
        else if (!std::strcmp(argv[i], "--old")) old = argv[i + 1];
    }
    if (presets.empty() || out.empty()) return std::fprintf(stderr, "usage: sqn_dice_hoermappe --presets DIR --out DIR\n"), 2;
    std::filesystem::create_directories(out);
    std::FILE* report = std::fopen((out + "/levels.txt").c_str(), "w");
    if (!report) return std::fprintf(stderr, "cannot write to %s\n", out.c_str()), 1;

    if (arp) {
        const int result = arpFiles(out, old, report);
        std::fclose(report);
        return result;
    }

    if (more) {
        const int result = moreTypes(out, report);
        std::fclose(report);
        return result;
    }

    const std::atomic<uint64_t> job{0};
    const DiceJudge judge = net ? diceSafetyNet() : DiceJudge{};
    std::vector<Entry> list;
    const char* const titles[] = {"Kick", "Bass", "Arp", "Pad"};
    // One sentence per file, German (the owner listens in German).
    const char* const listen[4][5] = {
        {"Klingt das wie eine Kick, mit deutlichem Tonfall nach unten?", "Ist jeder Schlag knackig und trotzdem nicht klickig?",
         "Hat der Schlag genug Tiefe, ohne zu wummern?", "Sind alle acht Schläge gleich sauber, ohne Knackser am Ende?",
         "Würdest Du diese Kick so in einen Track nehmen?"},
        {"Bleibt der Bass tief und in jedem Ton erkennbar?", "Kommen die schnellen Töne der Linie klar getrennt?",
         "Ist der Klang interessant, ohne zu schreien?", "Sind alle Töne etwa gleich laut?", "Würdest Du diesen Bass so benutzen?"},
        {"Hörst Du ein klares, rhythmisches Muster aus dem Dreiklang?", "Sitzt das Tempo sauber auf dem Raster, ohne Stolpern?",
         "Ist der Klang angenehm, auch beim längeren Zuhören?", "Gibt es störende Knackser zwischen den Tönen?",
         "Macht das Muster Lust weiterzuspielen?"},
        {"Trägt die Fläche, mit weichem Anfang?", "Bewegt sich der Klang, ohne zu eiern?", "Bleibt der Vierklang durchsichtig statt matschig?",
         "Klingt das Ende natürlich aus?", "Würdest Du diese Fläche unter einen Track legen?"}};
    Document init;
    init.slots = {{1, "", Role::Osc, "sin(tau * ph)"}};
    init.nextSlotId = 2;
    const char* const keys[] = {"kick", "bass", "arp", "pad"};
    bool ok = true;
    for (int t = 0; t < 4; ++t)
        for (int n = 1; n <= 5; ++n) {
            DiceRequest q;
            q.type = static_cast<DiceType>(t + 1);
            q.seed = static_cast<uint64_t>(1000 * (t + 1) + n);
            q.strength = 50;
            const DiceResult res = roll(init, q, job, judge);
            if (!res.ok) return std::fprintf(stderr, "%s\n", res.error.message.c_str()), 1;
            const std::string file = std::string(keys[t]) + "-" + std::to_string(n);
            const std::string code = formatDiceCode(q.type, q.strength, q.seed);
            if (net)
                ok = writeAsIs(res.doc, keys[t], out,
                               {file, keys[t], code, std::string(titles[t]) + ", Wurf " + std::to_string(n), listen[t][n - 1], 0, 0}, list, report) && ok;
            else ok = write(res.doc, *leveltarget::findPhrase(keys[t]), out, file, report, code.c_str()) && ok;
            if (std::FILE* f = std::fopen((out + "/" + file + ".sqnpatch").c_str(), "wb")) {
                const std::string bytes = serializePatch(res.doc);
                std::fwrite(bytes.data(), 1, bytes.size(), f);
                std::fclose(f);
            }
        }

    Document bass;
    sqn::PatchDef def;
    if (const std::string e = render::loadPatchFile(presets + "/bass.sqnpatch", def, &bass); !e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
    if (net)
        ok = writeAsIs(bass, "bass", out, {"mutate-bass-0-original", "bass", "", "Mutieren: Ausgangsklang", "Das Werks-Preset Bass zum Vergleich mit den drei folgenden.", 0, 0},
                       list, report) && ok;
    else ok = write(bass, *leveltarget::findPhrase("bass"), out, "mutate-bass-0-original", report, "factory preset, for comparison") && ok;
    const char* const mutTitle[] = {"Mutieren, Stärke 20", "Mutieren, Stärke 50", "Mutieren, Stärke 90"};
    const char* const mutListen[] = {"Noch klar derselbe Bass wie im Original, nur leicht anders?", "Deutlich verändert, aber noch mit dem Original verwandt?",
                                     "Darf wild sein: Ist es trotzdem noch ein brauchbarer Bass?"};
    const std::pair<const char*, int> strengths[] = {{"low", 20}, {"medium", 50}, {"high", 90}};
    int n = 1;
    for (const auto& [name, strength] : strengths) {
        DiceRequest q;
        q.type = DiceType::Bass;
        q.mode = DiceMode::Mutate;
        q.seed = static_cast<uint64_t>(5000 + n);
        q.strength = strength;
        const DiceResult res = roll(bass, q, job, judge);
        if (!res.ok) return std::fprintf(stderr, "%s\n", res.error.message.c_str()), 1;
        const std::string note = "strength " + std::to_string(strength) + ", seed " + formatDiceSeed(q.seed);
        const std::string file = "mutate-bass-" + std::to_string(n) + "-" + name;
        if (net) ok = writeAsIs(res.doc, "bass", out, {file, "bass", formatDiceSeed(q.seed), mutTitle[n - 1], mutListen[n - 1], 0, 0}, list, report) && ok;
        else ok = write(res.doc, *leveltarget::findPhrase("bass"), out, file, report, note.c_str()) && ok;
        ++n;
    }
    if (net) writeList(out + "/list.json", list);
    std::fclose(report);
    return ok ? 0 : 1;
}
