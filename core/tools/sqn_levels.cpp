// sqn_levels: measures every factory preset with the fixed test note and reports the patch gain that reaches the level
// target; with --apply it writes `patch_gain_db` into the files (never the formulas, never the user's master: the master is
// put back to its default, so the master knob stays free for the user and for automation).
// Measurement protocol (PLAN, "Messprotokoll fuer die Preset-Normalisierung"): note C3, velocity 100, held 2 s, 48 kHz;
// sample peak and BS.1770 loudness. Targets are Maxx's decision after the listening test, until then the PLAN's proposal:
// peak -6 dBFS, presets tagged "percussion" -3 dBFS.
//   sqn_levels --dir presets/factory [--peak -6] [--perc-peak -3] [--apply | --check]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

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
    double peakTarget = -6.0, percTarget = -3.0;
    bool apply = false, check = false;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : (std::fputs("missing value\n", stderr), std::exit(2), std::string()); };
        if (a == "--dir") dir = next();
        else if (a == "--peak") peakTarget = std::atof(next().c_str());
        else if (a == "--perc-peak") percTarget = std::atof(next().c_str());
        else if (a == "--apply") apply = true;
        else if (a == "--check") check = true;
        else return std::fputs("usage: sqn_levels --dir DIR [--peak dB] [--perc-peak dB] [--apply | --check]\n", stderr), 2;
    }
    std::vector<std::string> files;
    for (const auto& e : fs::directory_iterator(dir))
        if (e.path().extension() == sqn::kPatchFileExtension) files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    if (files.empty()) return std::fprintf(stderr, "no %s files in %s\n", sqn::kPatchFileExtension, dir.c_str()), 2;

    std::printf("%-8s %-6s %8s %8s %8s %8s %8s %8s\n", "preset", "target", "patch", "peak", "LUFS", "change", "patch'", "peak'");
    int bad = 0;
    for (const std::string& file : files) {
        sqn::PatchDef def;
        sqn::Document doc;
        render::Options o = render::refOptions();
        o.tailSeconds = 0.5;
        const std::string err = render::loadPatchFile(file, def, &doc, &o);
        if (!err.empty()) return std::fprintf(stderr, "%s\n", err.c_str()), 1;
        const bool perc = std::find(doc.meta.tags.begin(), doc.meta.tags.end(), "percussion") != doc.meta.tags.end();
        const double target = perc ? percTarget : peakTarget;
        const sqn::SettingInfo& mi = sqn::settingInfo(sqn::Setting::MasterGainDb);
        const sqn::SettingInfo& pi = sqn::settingInfo(sqn::Setting::PatchGainDb);
        o.masterGainDb = static_cast<float>(mi.def);  // measured at the default master
        const double patch0 = doc.setting(sqn::Setting::PatchGainDb);
        o.patchGainDb = static_cast<float>(patch0);
        const render::Report r0 = measureTestNote(def, o);
        double patch = patch0, peak = r0.peakDb;
        // The soft limiter bends the top a little, so one step may miss: iterate until the peak is within 0.02 dB.
        for (int it = 0; it < 6 && std::fabs(peak - target) > 0.02; ++it) {
            patch = std::clamp(std::round((patch + target - peak) * 100.0) / 100.0, pi.min, pi.max);
            o.patchGainDb = static_cast<float>(patch);
            peak = measureTestNote(def, o).peakDb;
        }
        const double gain = patch - patch0;
        std::printf("%-8s %5.1f  %8.2f %8.2f %8.1f %+8.2f %8.2f %8.2f\n", doc.name.c_str(), target, patch0, r0.peakDb, r0.lufs, gain, patch, peak);
        if (std::fabs(peak - target) > 0.05) std::printf("  WARNING: cannot reach the target (patch gain limit)\n"), ++bad;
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
