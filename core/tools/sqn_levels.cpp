// sqn_levels: measures every factory preset on its typical phrase and reports the patch gain that reaches the loudness target;
// with --apply it writes `patch_gain_db` into the files (never the formulas, never the user's master: the master is put back
// to its default, so the master knob stays free for the user and for automation).
// Rule (Maxx, listening test 2026-12-20): equal loudness, -18 LUFS (BS.1770) per preset phrase, the same phrases and the same
// measurement as the listening folder ("lautheit" row). Target and phrases live in level_target.h. The peak of the phrase must
// stay under -1.5 dBFS; if it cannot, the target is missed and the report says so. The older single-note C3 peak is still
// printed for information ("note peak"). Files listed in <dir>/bank.json are left to sqn_bank_tests (their own phrases).
//   sqn_levels --dir presets/factory [--lufs -18] [--apply | --check]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "level_target.h"
#include "render_lib.h"

namespace fs = std::filesystem;

static render::Report measureTestNote(const sqn::PatchDef& def, const render::Options& o) {
    std::vector<render::Note> notes;
    std::string e;
    render::parseScript("0 C3 100 2", notes, e);
    return render::measure(render::renderNotes(def, notes, o));
}

int main(int argc, char** argv) {
    std::string dir = "presets/factory";
    double lufsOverride = std::numeric_limits<double>::quiet_NaN();  // --lufs; else the target of the phrase
    bool apply = false, check = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : (std::fputs("missing value\n", stderr), std::exit(2), std::string()); };
        if (a == "--dir") dir = next();
        else if (a == "--lufs") lufsOverride = std::atof(next().c_str());
        else if (a == "--apply") apply = true;
        else if (a == "--check") check = true;
        else return std::fputs("usage: sqn_levels --dir DIR [--lufs LUFS] [--apply | --check]\n", stderr), 2;
    }
    const std::set<std::string> bank = render::bankIds(dir);  // levelled by sqn_bank_tests
    std::vector<std::string> files;
    for (const auto& e : fs::directory_iterator(dir))
        if (e.path().extension() == sqn::kPatchFileExtension && !bank.count(e.path().stem().string())) files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    if (files.empty()) return std::fprintf(stderr, "no %s files in %s\n", sqn::kPatchFileExtension, dir.c_str()), 2;

    std::printf("%-8s %7s %8s %8s %8s %8s %8s %8s %8s\n", "preset", "target", "patch", "LUFS", "change", "patch'", "LUFS'", "peak'", "note pk'");
    int bad = 0;
    for (const std::string& file : files) {
        sqn::PatchDef def;
        sqn::Document doc;
        render::Options o = render::refOptions();
        const std::string err = render::loadPatchFile(file, def, &doc, &o);
        if (!err.empty()) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
        const std::string key = fs::path(file).stem().string();
        const leveltarget::Phrase* ph = leveltarget::findPhrase(key);
        if (!ph) return std::fprintf(stderr, "no phrase for preset %s (add it to level_target.h)\n", key.c_str()), 1;
        const double lufsTarget = std::isnan(lufsOverride) ? ph->lufs : lufsOverride;
        const sqn::SettingInfo& mi = sqn::settingInfo(sqn::Setting::MasterGainDb);
        const sqn::SettingInfo& pi = sqn::settingInfo(sqn::Setting::PatchGainDb);
        o.masterGainDb = static_cast<float>(mi.def);  // measured at the default master
        const double patch0 = doc.setting(sqn::Setting::PatchGainDb);
        o.patchGainDb = static_cast<float>(patch0);
        render::Audio a0;
        const double patch = leveltarget::solvePatchGain(def, o, ph->script, ph->tail, lufsTarget, leveltarget::kMaxPeakDb, a0, pi.min, pi.max);
        const render::Report r0 = render::measure(leveltarget::play(def, o, ph->script, ph->tail));
        o.patchGainDb = static_cast<float>(patch);
        render::Audio a1;
        a1 = leveltarget::play(def, o, ph->script, ph->tail);
        const render::Report r1 = render::measure(a1);
        render::Options on = o;
        on.tailSeconds = 0.5;
        const render::Report rn = measureTestNote(def, on);
        const double lufs = r1.lufs;
        const double gain = patch - patch0;
        std::printf("%-8s %7.1f %8.2f %8.1f %+8.2f %8.2f %8.2f %8.2f %8.2f\n", doc.name.c_str(), lufsTarget, patch0, r0.lufs, gain, patch, lufs, r1.peakDb, rn.peakDb);
        if (std::fabs(lufs - lufsTarget) > 0.1) std::printf("  WARNING: cannot reach the target (peak limit %.1f dBFS or patch gain limit)\n", leveltarget::kMaxPeakDb), ++bad;
        if (check && std::fabs(gain) > 0.25) std::printf("  OUT OF TARGET: patch gain should change by %+.2f dB (run sqn_levels --apply)\n", gain), ++bad;
        const bool masterOff = doc.setting(sqn::Setting::MasterGainDb) != mi.def;
        if (check && masterOff) std::printf("  master_gain_db is not the default (run sqn_levels --apply)\n"), ++bad;
        if (apply && (std::fabs(gain) > 0.0 || masterOff)) {
            doc.settings[static_cast<size_t>(sqn::Setting::PatchGainDb)] = patch;
            doc.settings[static_cast<size_t>(sqn::Setting::MasterGainDb)] = mi.def;
            std::ofstream f(file, std::ios::binary);
            f << sqn::serializePatch(doc);
            if (!f) return std::fprintf(stderr, "cannot write %s\n", file.c_str()), 1;
        }
    }
    return bad ? 1 : 0;
}
