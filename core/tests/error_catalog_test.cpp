// Checks the error catalogue (core/errors/errors.json -> error_catalog.h) against the real core:
// every entry's example produces exactly that ID with the documented placeholder values, IDs are unique,
// every ID has both help pages, and the 4096-character limit has its own ID.
#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/formula.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                                 \
    do {                                                                            \
        ++gChecks;                                                                  \
        if (!(cond)) {                                                              \
            ++gFailures;                                                            \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
        }                                                                           \
    } while (0)

std::vector<std::string> split(const std::string& s) {
    std::vector<std::string> out;
    if (s.empty()) return out;
    size_t start = 0;
    for (;;) {
        const size_t bar = s.find('|', start);
        out.push_back(s.substr(start, bar == std::string::npos ? bar : bar - start));
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return out;
}

Role roleFromName(const char* n) {
    const std::string s = n;
    if (s == "Osc") return Role::Osc;
    if (s == "Pitch") return Role::Pitch;
    if (s == "Amp") return Role::Amp;
    if (s == "Filter") return Role::Filter;
    if (s == "Shaper") return Role::Shaper;
    return Role::Gate;
}

std::string repeat(const std::string& unit, int n, const std::string& first = "") {
    std::string s = first;
    for (int i = 0; i < n; ++i) s += unit;
    return s;
}

// Examples that are too long to put into the JSON file: returns the diagnostics of the first error.
std::vector<Diagnostic> runGen(const std::string& key) {
    auto formula = [](const std::string& f) { return compileFormula(f).errors; };
    auto patch = [](PatchDef p) {
        std::vector<Diagnostic> d;
        for (auto& e : compilePatch(p).errors) d.push_back(e.diag);
        return d;
    };
    if (key == "source_4097_chars") return formula(std::string(4097, '1'));
    if (key == "sum_of_200_terms") return formula(repeat(" + t", 200, "t"));
    if (key == "nested_40_brackets") return formula(repeat("(", 40) + "t" + repeat(")", 40));
    if (key == "17_integ") return formula(repeat(" + integ(t)", 16, "integ(t)"));
    if (key == "patch_9_slots") {
        PatchDef p;
        for (int i = 0; i < 9; ++i) p.slots.push_back({i == 0 ? Role::Osc : Role::Pitch, "0", -1});
        return patch(p);
    }
    if (key == "patch_two_amp") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1}, {Role::Amp, "1", -1}, {Role::Amp, "1", -1}};
        return patch(p);
    }
    if (key == "patch_no_osc") {
        PatchDef p;
        p.slots = {{Role::Amp, "1", -1}};
        return patch(p);
    }
    if (key == "patch_pitch_source_forward") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", 1}, {Role::Pitch, "0", -1}};
        return patch(p);
    }
    if (key == "patch_osc_oversampling") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)", -1, 2, false}};
        return patch(p);
    }
    if (key == "patch_14_delays") {
        PatchDef p;
        p.slots = {{Role::Osc, "sin1(ph)" + repeat(" + 0.01 * delay(k1, 0.01)", 14), -1}};
        return patch(p);
    }
    std::printf("unknown example generator '%s'\n", key.c_str());
    return {};
}

bool fileExists(const std::string& path) { return std::ifstream(path).good(); }

}  // namespace

int main() {
    std::set<std::string> codes, names;
    for (const ErrorInfo& info : kErrorCatalog) {
        const std::string code = info.code;
        CHECK(code.rfind("SQN-P", 0) == 0 && code.size() == 8);
        CHECK(codes.insert(code).second);  // no duplicate IDs
        CHECK(names.insert(info.name).second);
        CHECK(&errorInfo(info.id) == &info);
        // Both languages render without leftover placeholders.
        const std::vector<std::string> exArgs = split(info.exampleArgs);
        CHECK(exArgs.size() == split(info.params).size());
        for (char lang : {'e', 'd'}) {
            const std::string m = renderMessage(info.id, exArgs, lang);
            CHECK(!m.empty() && m.find('{') == std::string::npos);
        }
        CHECK(*info.titleDe && *info.titleEn);
        // Both help pages exist.
        for (const char* lang : {"de", "en"})
            CHECK(fileExists(std::string(SQN_REPO_ROOT) + "/docs/help/" + lang + "/errors/" + code + ".md"));

        if (info.defensive) continue;  // cannot trigger with today's limits (see the catalogue entry)
        // The example must produce exactly this ID and the documented placeholder values.
        std::vector<Diagnostic> errs;
        if (info.exampleFormula) {
            CompileOptions opt;
            if (info.exampleSlot > 0) opt.slotIndex = info.exampleSlot - 1;
            if (info.exampleRole) {
                const Role r = roleFromName(info.exampleRole);
                opt.allowPhase = r == Role::Osc;
                opt.allowX = r == Role::Shaper;
            }
            errs = compileFormula(info.exampleFormula, opt).errors;
        } else {
            errs = runGen(info.exampleGen ? info.exampleGen : "");
        }
        CHECK(errs.size() == 1);
        if (errs.size() == 1) {
            if (errs[0].code != code || errs[0].args != exArgs)
                std::printf("  %s: example gave %s\n", info.code, errs[0].code.c_str());
            CHECK(errs[0].code == code);
            CHECK(errs[0].id == info.id);
            CHECK(errs[0].args == exArgs);
            CHECK(errs[0].message == renderMessage(info.id, exArgs, 'e'));
        }
    }
    CHECK(codes.size() == static_cast<size_t>(kErrorCatalogSize));

    // The 4096-character limit has its own ID and is checked before anything is parsed.
    CHECK(compileFormula(std::string(4096, ' ') + "1").errors[0].id == ErrorId::SourceTooLong);
    CHECK(compileFormula(std::string(4096, '1')).errors[0].id != ErrorId::SourceTooLong);  // exactly the limit is allowed
    CHECK(compileFormula(std::string(5000, '\0')).errors[0].id == ErrorId::SourceTooLong);

    // Unknown characters (NUL, control, UTF-8 bytes) are shown as hex, printable ones as themselves.
    CHECK(compileFormula(std::string("t\0", 2)).errors[0].args[0] == "0x00");
    CHECK(compileFormula("t \xC3\xA4").errors[0].args[0] == "0xC3");
    CHECK(compileFormula("t $").errors[0].args[0] == "$");

    std::printf("%d checks, %d failures, %d catalogue entries\n", gChecks, gFailures, kErrorCatalogSize);
    return gFailures == 0 ? 0 : 1;
}
