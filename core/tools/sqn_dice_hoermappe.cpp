// Listening files of the dice (package 6 of PLAN-phase3): 5 throws of "Neu wuerfeln" per type at strength 50 with fixed
// seeds, and 3 mutations of the factory preset "Bass" at strength 20, 50 and 90, each with a phrase that suits the type,
// levelled to -18 LUFS. WAV files and levels.txt, no page. There is no safety net yet (package 7): every throw is taken
// as the recipe builds it.
//   sqn_dice_hoermappe --presets presets/factory --out build/hoermappe-wuerfel
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

#include "level_target.h"
#include "sqn/dice.h"

using namespace sqn;

namespace {

// Like the plugin plays the patch: all engine settings and values of the document.
render::Audio play(const Document& d, const leveltarget::Phrase& phrase) {
    std::vector<render::Note> notes;
    std::string e;
    if (!render::parseScript(phrase.script, notes, e)) std::fprintf(stderr, "script error: %s\n", e.c_str()), std::exit(2);
    long long frames = 0;
    render::Options o;
    const auto ev = render::toEvents(notes, o.sampleRate, &frames, phrase.tail);
    return render::renderEvents(toPatchDef(d), ev, frames, o, [&](Synth& s) {
        applyEngineSettings(d, s);
        applyParams(d, s);
    });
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
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--presets")) presets = argv[i + 1];
        else if (!std::strcmp(argv[i], "--out")) out = argv[i + 1];
    }
    if (presets.empty() || out.empty()) return std::fprintf(stderr, "usage: sqn_dice_hoermappe --presets DIR --out DIR\n"), 2;
    std::filesystem::create_directories(out);
    std::FILE* report = std::fopen((out + "/levels.txt").c_str(), "w");
    if (!report) return std::fprintf(stderr, "cannot write to %s\n", out.c_str()), 1;

    const std::atomic<uint64_t> job{0};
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
            const DiceResult res = roll(init, q, job);
            if (!res.ok) return std::fprintf(stderr, "%s\n", res.error.message.c_str()), 1;
            const std::string file = std::string(keys[t]) + "-" + std::to_string(n);
            const std::string code = formatDiceCode(q.type, q.strength, q.seed);
            ok = write(res.doc, keys[t], out, file, report, code.c_str()) && ok;
            if (std::FILE* f = std::fopen((out + "/" + file + ".sqnpatch").c_str(), "wb")) {
                const std::string bytes = serializePatch(res.doc);
                std::fwrite(bytes.data(), 1, bytes.size(), f);
                std::fclose(f);
            }
        }

    Document bass;
    sqn::PatchDef def;
    if (const std::string e = render::loadPatchFile(presets + "/bass.sqnpatch", def, &bass); !e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
    ok = write(bass, "bass", out, "mutate-bass-0-original", report, "factory preset, for comparison") && ok;
    const std::pair<const char*, int> strengths[] = {{"low", 20}, {"medium", 50}, {"high", 90}};
    int n = 1;
    for (const auto& [name, strength] : strengths) {
        DiceRequest q;
        q.type = DiceType::Bass;
        q.mode = DiceMode::Mutate;
        q.seed = static_cast<uint64_t>(5000 + n);
        q.strength = strength;
        const DiceResult res = roll(bass, q, job);
        if (!res.ok) return std::fprintf(stderr, "%s\n", res.error.message.c_str()), 1;
        const std::string note = "strength " + std::to_string(strength) + ", seed " + formatDiceSeed(q.seed);
        ok = write(res.doc, "bass", out, "mutate-bass-" + std::to_string(n++) + "-" + name, report, note.c_str()) && ok;
    }
    std::fclose(report);
    return ok ? 0 : 1;
}
