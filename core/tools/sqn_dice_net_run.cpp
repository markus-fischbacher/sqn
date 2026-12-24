// The 10 000 throws of the gate (PLAN-phase3 package 7, SPEC-wuerfel 16): 2000 "Neu wuerfeln" per type and 500 mutations
// per type as one chain, with fixed seeds, each through the safety net; every result is measured again on its own. One
// CSV line per throw. Split into parts that run at the same time; dice_net_report.py sums the files up.
//   sqn_dice_net_run --part 0/5 --out DIR [--new 2000] [--mutate 500]
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

#include "dice_remeasure.h"
#include "sqn/patch_file.h"

using namespace sqn;

namespace {

const std::atomic<uint64_t> kJob{0};
const char* const kTypes[] = {"kick", "bass", "arp", "pad"};
const int kStrengths[] = {0, 20, 50, 80, 100};

uint64_t fnv(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (const char c : s) h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return h;
}

// Runs one throw, writes its line, returns the patch to go on from.
Document one(std::FILE* f, const Document& start, const DiceRequest& q, int index) {
    const auto t0 = std::chrono::steady_clock::now();
    const DiceResult res = roll(start, q, kJob, diceSafetyNet());
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::string rejected;
    for (const DiceReject r : res.rejected) rejected += (rejected.empty() ? "" : "+") + std::to_string(static_cast<int>(r));
    std::fprintf(f, "%s,%s,%d,%llu,%d,%d,%d,%s,%s,%.1f", q.mode == DiceMode::New ? "new" : "mutate", kTypes[static_cast<int>(q.type) - 1], index,
                 static_cast<unsigned long long>(q.seed), q.strength, res.ok ? 1 : 0, res.attempts, rejected.c_str(), res.ok ? "" : res.error.code.c_str(), ms);
    if (!res.ok) {
        std::fprintf(f, ",,,,,,,\n");
        return start;
    }
    const dicetool::Remeasure m = dicetool::remeasure(res.doc, res.doc.dice.type);
    std::fprintf(f, ",%016llx,%016llx,%.3f,%.3f,%lld,%.2f,%.2f\n", static_cast<unsigned long long>(fnv(serializePatch(res.doc))),
                 static_cast<unsigned long long>(m.hash), m.report.lufs, m.report.peakDb, m.report.nanCount + m.report.infCount, m.tailDb,
                 res.doc.setting(Setting::PatchGainDb));
    return res.doc;
}

}  // namespace

int main(int argc, char** argv) {
    int part = 0, parts = 1, news = 2000, mutations = 500;
    std::string out;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--part")) {
            if (std::sscanf(argv[i + 1], "%d/%d", &part, &parts) != 2) return 2;
        } else if (!std::strcmp(argv[i], "--out")) out = argv[i + 1];
        else if (!std::strcmp(argv[i], "--new")) news = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--mutate")) mutations = std::atoi(argv[i + 1]);
    }
    if (out.empty() || parts < 1 || part < 0 || part >= parts) return std::fprintf(stderr, "usage: sqn_dice_net_run --part i/n --out DIR\n"), 2;
    std::filesystem::create_directories(out);
    std::FILE* f = std::fopen((out + "/part-" + std::to_string(part) + ".csv").c_str(), "w");
    if (!f) return std::fprintf(stderr, "cannot write to %s\n", out.c_str()), 1;
    std::fprintf(f, "mode,type,index,seed,strength,ok,attempts,rejected,error,ms,patch,sound,lufs,peak_db,nan,tail_db,gain_db\n");

    Document init;
    init.slots = {{1, "", Role::Osc, "sin(tau * ph)"}};
    init.nextSlotId = 2;
    for (int t = 0; t < 4; ++t)
        for (int n = part; n < news; n += parts) {
            DiceRequest q;
            q.type = static_cast<DiceType>(t + 1);
            q.seed = static_cast<uint64_t>(100000 * (t + 1) + n);
            q.strength = kStrengths[n % 5];
            one(f, init, q, n);
        }
    // One chain per type, each on one part.
    for (int t = part; t < 4; t += parts) {
        DiceRequest q;
        q.type = static_cast<DiceType>(t + 1);
        q.seed = static_cast<uint64_t>(900000 + t);
        const DiceResult first = roll(init, q, kJob, diceSafetyNet());
        if (!first.ok) return std::fprintf(stderr, "no start patch for %s\n", kTypes[t]), 1;
        Document at = first.doc;
        q.mode = DiceMode::Mutate;
        for (int n = 0; n < mutations; ++n) {
            q.seed = static_cast<uint64_t>(1000000 * (t + 1) + n);
            q.strength = kStrengths[n % 5];
            at = one(f, at, q, n);
        }
    }
    return std::fclose(f) == 0 ? 0 : 1;
}
