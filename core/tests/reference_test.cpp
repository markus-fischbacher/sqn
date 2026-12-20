// Checks the function reference (core/reference/functions.json -> reference_catalog.h) against the real parser:
// every function the parser knows has an entry and vice versa (same number of arguments), every input and constant
// is documented, every example compiles in its role and slot, roles restrict `ph` and `x` like the parser does,
// and both help pages of every entry exist.
#include <cstdio>
#include <fstream>
#include <set>
#include <string>

#include "sqn/formula.h"
#include "sqn/reference_catalog.h"
#include "sqn/ui_logic.h"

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

CompileOptions optionsFor(const std::string& role, int slot) {
    CompileOptions o;
    o.slotIndex = slot - 1;
    o.allowPhase = role == "Osc";
    o.allowX = role == "Shaper";
    o.noteIndex = role == "NoteIndex";
    o.xSource = role == "Shaper" ? 0 : -1;
    o.morphLage.fill(0);  // every node exists and sits at the very left, so a slot from number 2 on may read it
    o.xyLage = 0;
    return o;
}

bool fileExists(const std::string& path) { return std::ifstream(path).good(); }
}  // namespace

int main() {
    std::set<std::string> names;
    for (int i = 0; i < kReferenceCatalogSize; ++i) {
        const ReferenceInfo& r = kReferenceCatalog[i];
        names.insert(r.name);
        const std::string kind = r.kind;

        // Example compiles in its own role and slot.
        const CompileResult c = compileFormula(r.exampleFormula, optionsFor(r.exampleRole, r.exampleSlot));
        if (!c.ok) std::printf("example of '%s' does not compile: %s (%s)\n", r.name, r.exampleFormula, c.errors.empty() ? "?" : c.errors[0].message.c_str());
        CHECK(c.ok);

        // Both help pages exist.
        for (const char* lang : {"de", "en"})
            CHECK(fileExists(std::string(SQN_REPO_ROOT) + "/docs/help/" + lang + "/reference/" + r.name + ".md"));

        // Tooltips are one sentence.
        CHECK(std::string(r.shortDe).size() > 5 && std::string(r.shortEn).size() > 5);

        // Roles: `ph` and `x` are rejected in every other role, everything else compiles in all roles.
        if (kind == "input" || kind == "constant") {
            const std::string word = std::string(r.name) == "k" ? "k1" : std::string(r.name) == "m" ? "m1" : std::string(r.name) == "s" ? "s1" : std::string(r.name) == "morph" ? "morph1" : r.name;
            CHECK(findReference(word.c_str()) == &r);
            for (const char* role : {"Osc", "Pitch", "Amp", "Filter", "Shaper", "Gate", "NoteIndex"}) {
                const bool allowed = std::string(r.roles) == "all" || std::string(r.roles).find(role) != std::string::npos;
                CHECK(compileFormula(word, optionsFor(role, 2)).ok == allowed);
            }
        }
    }
    CHECK(names.size() == static_cast<size_t>(kReferenceCatalogSize));  // no duplicate names

    // Every function of the parser has an entry with the same arity, and every function entry exists in the parser.
    std::set<std::string> parserFunctions;
    for (int i = 0; i < functionCount(); ++i) {
        const FunctionSig f = functionAt(i);
        parserFunctions.insert(f.name);
        const ReferenceInfo* r = findReference(f.name);
        if (!r) std::printf("parser function '%s' has no reference entry\n", f.name);
        CHECK(r != nullptr);
        if (r) {
            CHECK(r->arity == f.arity);
            CHECK(std::string(r->kind) == "function" || std::string(r->kind) == "stateful");
        }
    }
    for (int i = 0; i < kReferenceCatalogSize; ++i) {
        const ReferenceInfo& r = kReferenceCatalog[i];
        const std::string kind = r.kind;
        if (kind == "function" || kind == "stateful") CHECK(parserFunctions.count(r.name) == 1);
    }

    // Every input and constant the parser knows (SPEC "Eingänge") has an entry.
    for (const char* w : {"t", "t_off", "gate", "beat", "beat_frac", "bar", "x", "ph", "note", "vel", "freq", "sr", "k1", "k64", "m1", "m8", "s1", "s8", "morph1", "morph4", "xy", "xy_x", "xy_y", "modwheel", "pi", "tau", "phi", "e"}) {
        if (!findReference(w)) std::printf("input '%s' has no reference entry\n", w);
        CHECK(findReference(w) != nullptr);
    }
    // Words that are not part of the language have no entry.
    for (const char* w : {"ramp", "k0", "s09", "sinn", "morph0", "morph5", ""}) CHECK(findReference(w) == nullptr);

    // Tooltip and page lookup used by the formula field and the Reference menu.
    const std::string f = "0.5 * clamp(k12, 0.0, 1.0)";
    CHECK(referenceTooltip(f, f.find("clamp") + 2, Lang::De).rfind("clamp(x, lo, hi): Klemmt", 0) == 0);
    CHECK(referenceTooltip(f, f.find("clamp") + 5, Lang::En).rfind("clamp(x, lo, hi): Clamps", 0) == 0);  // just behind the word
    CHECK(referenceTooltip(f, f.find("k12") + 1, Lang::De).rfind("k1 … k64:", 0) == 0);
    CHECK(referenceTooltip(f, 0, Lang::De).empty());  // a number
    CHECK(referenceTooltip("", 0, Lang::De).empty());
    CHECK(referencePageFile("s3") == "reference/s.md" && referencePageFile("sin1") == "reference/sin1.md" && referencePageFile("nope").empty());

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
