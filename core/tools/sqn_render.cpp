// sqn_render: renders a patch offline with the real engine, writes a 32-bit float WAV and a measurement report.
// See the usage text below. JUCE-free.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "render_lib.h"
#include "sqn/patch_file.h"
#include "sqn/patches.h"

static void usage() {
    std::puts(
        "usage: sqn_render --patch <name> [options]\n"
        "  --patch NAME        built-in reference patch (kick, bass, pad); or the path of a .sqnpatch file\n"
        "  --script TEXT       note script, e.g. \"0 C3 100 2; 1 G3 90 1\" (lines: time note velocity length), or \"ref\" (default)\n"
        "  --script-file PATH  note script from a file\n"
        "  --sr HZ             sample rate (default 48000)\n"
        "  --block N           fixed block size (default 128)\n"
        "  --random-blocks S   random block sizes 1..1024 from seed S (S != 0)\n"
        "  --tail SEC          seconds rendered after the last note-off (default 0.667, i.e. 2 s total with the ref script)\n"
        "  --math sqn|std      math library (default sqn, the bit-identical one)\n"
        "  --approve DIR       write the reference reports (hash + numbers) of all reference patches into DIR\n"
        "  --presets DIR       with --approve: also one report factory-<file name>.json per .sqnpatch in DIR (ref script, master gain of the file); not those in DIR/bank.json\n"
        "  --out FILE.wav      write the audio (32-bit float, stereo)\n"
        "  --report FILE.json  write the report (default: print to stdout)\n"
        "report: peak, true peak (4x), integrated LUFS (ITU-R BS.1770-4), DC, NaN/inf count, FNV-1a hash.");
}

int main(int argc, char** argv) {
    std::string patch, script = "ref", out, reportPath, approveDir, presetsDir;
    render::Options o = render::refOptions();  // tail 0.667 s so that the default render equals the benchmark hash
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : (usage(), std::exit(2), std::string()); };
        if (a == "--patch") patch = next();
        else if (a == "--script") script = next();
        else if (a == "--script-file") {
            std::ifstream f(next());
            if (!f) return std::fprintf(stderr, "cannot read script file\n"), 2;
            std::ostringstream s;
            s << f.rdbuf();
            script = s.str();
        } else if (a == "--sr") o.sampleRate = std::atof(next().c_str());
        else if (a == "--block") o.blockSize = std::atoi(next().c_str());
        else if (a == "--random-blocks") o.randomSeed = static_cast<uint32_t>(std::atol(next().c_str()));
        else if (a == "--tail") o.tailSeconds = std::atof(next().c_str());
        else if (a == "--math") o.math = next() == "std" ? sqn::MathKind::Std : sqn::MathKind::Sqn;
        else if (a == "--out") out = next();
        else if (a == "--approve") approveDir = next();
        else if (a == "--presets") presetsDir = next();
        else if (a == "--report") reportPath = next();
        else return usage(), a == "--help" ? 0 : 2;
    }
    if (!approveDir.empty()) {  // re-approve the reference renders: one report per reference patch (ref script, benchmark setup)
        std::vector<render::Note> refNotes;
        std::string e;
        render::parseScript("ref", refNotes, e);
        for (const auto& p : sqn::referencePatches()) {
            const render::Options ro = render::refOptions();
            std::ofstream f(approveDir + "/" + p.name + ".json");
            f << render::toJson(render::measure(render::renderNotes(p, refNotes, ro)), p.name, "ref", ro);
            if (!f) return std::fprintf(stderr, "cannot write into %s\n", approveDir.c_str()), 1;
            std::printf("approved %s\n", p.name.c_str());
        }
        for (const std::string& id : sqn::builtinBlockIds()) {  // and one per built-in block (its preview patch)
            const sqn::BlockDef* b = sqn::BlockLibrary::builtin().get(id);
            if (!b) return std::fprintf(stderr, "block %s does not load\n", id.c_str()), 1;
            const render::Options ro = render::blockOptions();
            std::ofstream f(approveDir + "/block-" + id + ".json");
            f << render::toJson(render::measure(render::renderNotes(sqn::toPatchDef(sqn::blockPreview(*b)), {render::blockNote(*b)}, ro)), "block-" + id,
                                render::kBlockScriptName, ro);
            if (!f) return std::fprintf(stderr, "cannot write into %s\n", approveDir.c_str()), 1;
            std::printf("approved block-%s\n", id.c_str());
        }
        if (!presetsDir.empty()) {
            const std::set<std::string> bank = render::bankIds(presetsDir);  // their references: sqn_bank_tests --approve
            std::vector<std::string> files;
            for (const auto& e : std::filesystem::directory_iterator(presetsDir))
                if (e.path().extension() == sqn::kPatchFileExtension && !bank.count(e.path().stem().string())) files.push_back(e.path().string());
            std::sort(files.begin(), files.end());
            for (const std::string& file : files) {
                sqn::PatchDef def;
                render::Options ro = render::refOptions();
                const std::string e = render::loadPatchFile(file, def, nullptr, &ro);
                if (!e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 1;
                const std::string stem = std::filesystem::path(file).stem().string();
                std::ofstream f(approveDir + "/factory-" + stem + ".json");
                f << render::toJson(render::measure(render::renderNotes(def, refNotes, ro)), "factory-" + stem, "ref", ro);
                if (!f) return std::fprintf(stderr, "cannot write into %s\n", approveDir.c_str()), 1;
                std::printf("approved factory-%s\n", stem.c_str());
            }
        }
        return 0;
    }
    if (patch.empty() || !(o.sampleRate >= 8000 && o.sampleRate <= 384000) || o.blockSize < 1) return usage(), 2;

    const auto all = sqn::referencePatches();
    sqn::PatchDef fromFile;
    const sqn::PatchDef* def = sqn::findPatch(all, patch);
    if (!def && patch.size() > 9 && patch.compare(patch.size() - 9, 9, sqn::kPatchFileExtension) == 0) {  // a .sqnpatch file
        const std::string e = render::loadPatchFile(patch, fromFile, nullptr, &o);  // also takes the file's master gain
        if (!e.empty()) return std::fprintf(stderr, "%s\n", e.c_str()), 2;
        def = &fromFile;
    }
    if (!def) return std::fprintf(stderr, "unknown patch '%s'\n", patch.c_str()), 2;
    std::vector<render::Note> notes;
    std::string err;
    if (!render::parseScript(script, notes, err)) return std::fprintf(stderr, "script: %s\n", err.c_str()), 2;

    const render::Audio audio = render::renderNotes(*def, notes, o);
    if (!out.empty() && !render::writeWav(out, audio)) return std::fprintf(stderr, "cannot write %s\n", out.c_str()), 1;
    const std::string json = render::toJson(render::measure(audio), patch, script == "ref" ? "ref" : "custom", o);
    if (reportPath.empty()) std::fputs(json.c_str(), stdout);
    else {
        std::ofstream f(reportPath);
        f << json;
        if (!f) return std::fprintf(stderr, "cannot write %s\n", reportPath.c_str()), 1;
    }
    return 0;
}
