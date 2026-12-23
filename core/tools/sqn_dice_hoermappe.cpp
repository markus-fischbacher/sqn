// Listening files of the dice (package 6 of PLAN-phase3): 5 throws of "Neu wuerfeln" per type at strength 50 with fixed
// seeds, and 3 mutations of the factory preset "Bass" at strength 20, 50 and 90, each with a phrase that suits the type,
// levelled to -18 LUFS. WAV files and levels.txt, no page. Without --net every throw is taken as the recipe builds it
// and levelled here; with --net the safety net (package 7) checks and levels it, the file is the patch as it is, and
// list.json says for each file what to listen for.
//   sqn_dice_hoermappe --presets presets/factory --out build/hoermappe-wuerfel [--net 1]
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "level_target.h"
#include "sqn/dice_net.h"

using namespace sqn;

namespace {

// Like the plugin plays the patch: all engine settings and values of the document.
render::Audio play(const Document& d, const leveltarget::Phrase& phrase) {
    std::vector<render::Note> notes;
    std::string e;
    if (!render::parseScript(phrase.script, notes, e)) std::fprintf(stderr, "script error: %s\n", e.c_str()), std::exit(2);
    long long frames = 0;
    render::Options o;
    o.settled = true;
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
        std::fprintf(f, "  {\"file\": \"%s\", \"type\": \"%s\", \"seed\": \"%s\", \"title\": \"%s\", \"listen\": \"%s\", \"lufs\": %.2f, \"truePeakDb\": %.2f}%s\n",
                     e.file.c_str(), e.type.c_str(), e.code.c_str(), e.title.c_str(), e.listen.c_str(), e.lufs, e.truePeak, i + 1 < list.size() ? "," : "");
    }
    std::fprintf(f, "]\n");
    std::fclose(f);
}

// patch_gain_db to -18 LUFS with the peak under -1.5 dBFS (the rule of the factory presets), then the file.
bool write(Document d, const char* phraseKey, const std::string& dir, const std::string& file, std::FILE* report, const char* note) {
    const leveltarget::Phrase* phrase = leveltarget::findPhrase(phraseKey);
    double gain = 0;
    render::Audio a;
    render::Report r;
    for (int i = 0; i < 6; ++i) {
        d.settings[static_cast<size_t>(Setting::PatchGainDb)] = std::clamp(gain, -24.0, 24.0);
        a = play(d, *phrase);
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

}  // namespace

int main(int argc, char** argv) {
    std::string presets, out;
    bool net = false;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--presets")) presets = argv[i + 1];
        else if (!std::strcmp(argv[i], "--out")) out = argv[i + 1];
        else if (!std::strcmp(argv[i], "--net")) net = std::strcmp(argv[i + 1], "0") != 0;
    }
    if (presets.empty() || out.empty()) return std::fprintf(stderr, "usage: sqn_dice_hoermappe --presets DIR --out DIR\n"), 2;
    std::filesystem::create_directories(out);
    std::FILE* report = std::fopen((out + "/levels.txt").c_str(), "w");
    if (!report) return std::fprintf(stderr, "cannot write to %s\n", out.c_str()), 1;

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
            else ok = write(res.doc, keys[t], out, file, report, code.c_str()) && ok;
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
    else ok = write(bass, "bass", out, "mutate-bass-0-original", report, "factory preset, for comparison") && ok;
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
        else ok = write(res.doc, "bass", out, file, report, note.c_str()) && ok;
        ++n;
    }
    if (net) writeList(out + "/list.json", list);
    std::fclose(report);
    return ok ? 0 : 1;
}
