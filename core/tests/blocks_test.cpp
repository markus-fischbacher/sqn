// Blocks (docs/SPEC-bausteine-v0.1.md): loader and limits, one case per error ID, block calls in formulas, the copy in the
// patch (format 4), insertion with one undo, and the reference renders of the built-in blocks (core/tests/renders).
//
// --write-archive DIR: writes the archive sample blocks.sqnpatch (only for a new archive folder; never rewrite one).
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/blocks.h"
#include "sqn/formula_assist.h"
#include "sqn/preview.h"
#include "sqn/sounds.h"
#include "sqn/ui_logic.h"
#include "sqn/session.h"

namespace {
using namespace sqn;
namespace fs = std::filesystem;
const fs::path kRoot = SQN_REPO_ROOT;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
std::string swap(std::string s, const std::string& old, const std::string& neu) {
    const size_t at = s.find(old);
    if (at == std::string::npos) std::printf("swap: '%s' not found\n", old.c_str()), ++gFailures;
    else s.replace(at, old.size(), neu);
    return s;
}

const std::string kHeartbeat = builtinBlockFile("heartbeat");

// A user block: the heartbeat under another id (and, on request, other numbers).
std::string userBlock(const std::string& id, int version = 1, const std::string& formula = "") {
    std::string s = kHeartbeat;
    s = swap(s, "\"id\": \"heartbeat\"", "\"id\": \"" + id + "\"");
    s = swap(s, "\"version\": 1", "\"version\": " + std::to_string(version));
    if (id != "heartbeat")
        for (size_t at; (at = s.find("heartbeat(")) != std::string::npos;) s.replace(at, 9, id);
    if (!formula.empty()) {
        const size_t from = s.find("\"formula\": \"gauss"), to = s.find('\n', from);
        s.replace(from, to - from, "\"formula\": \"" + formula + "\",");
    }
    return s;
}
BlockSource source(const std::string& file, const std::string& bytes) { return {file, bytes, true, false}; }

render::Audio play(const Document& d, int note = 36) {
    return render::renderNotes(toPatchDef(d), {{0.0, 0.3, note, 100.0}}, render::blockOptions());
}
uint64_t hashOf(const Document& d, int note = 36) { return render::fnv1a(play(d, note)); }
bool audible(const Document& d, int note = 36) {
    const render::Report r = render::measure(play(d, note));
    return r.peakDb > -40.0 && r.nanCount == 0 && r.infCount == 0;
}

// Amp `amp` in front of a sine.
Document doc(const std::string& amp) {
    Document d;
    for (auto [role, f] : {std::pair<Role, std::string>{Role::Amp, amp}, {Role::Osc, "sin(tau * ph)"}}) {
        SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = role;
        s.formula = f;
        d.slots.push_back(s);
    }
    return d;
}

std::vector<std::string> codes(const std::vector<Diagnostic>& d) {
    std::vector<std::string> out;
    for (const Diagnostic& e : d) out.push_back(e.code);
    return out;
}

// ---------------------------------------------------------------- loader

void testBuiltins() {
    const BlockLibrary& lib = BlockLibrary::builtin();
    CHECK(lib.diagnostics().empty());
    const std::vector<std::string> ids = builtinBlockIds();
    CHECK(lib.list().size() == ids.size() && ids.size() >= 3 && ids[0] == "heartbeat" && ids[1] == "waterdrop" && ids[2] == "softclip");
    CHECK(lib.list({Role::Amp, {}})[0].id == "heartbeat" && lib.list({Role::Shaper, {}})[0].id == "softclip");
    CHECK(lib.list({{}, BlockCategory::Template}).size() == 3 && lib.list({Role::Gate, {}}).size() == 1);
    CHECK(lib.get("heartbeat") && !lib.get("nothing"));
}

// One table row per error ID of the loader. `offered` only for the warning B007.
void testLoaderErrors() {
    struct Case {
        const char* what;
        std::string bytes;
        const char* code;  // "" = loads without a message
    };
    const std::string& g = kHeartbeat;
    const std::vector<Case> cases = {
        {"good", g, ""},
        {"BOM", "\xEF\xBB\xBF" + g, ""},
        {"empty", "", "SQN-B001"},
        {"not an object", "[1]", "SQN-B001"},
        {"duplicate key", swap(g, "\"version\": 1", "\"version\": 1, \"version\": 1"), "SQN-B001"},
        {"too large", g + std::string(kMaxBlockFileBytes, ' '), "SQN-B001"},
        {"bad UTF-8", swap(g, "Klirrwerk", "\xff"), "SQN-B001"},
        {"not a block", swap(g, "sqn-block", "sqn-patch"), "SQN-B002"},
        {"newer format", swap(g, "\"formatVersion\": 1", "\"formatVersion\": 2"), "SQN-B002"},
        {"newer language", swap(g, "\"languageVersion\": 1", "\"languageVersion\": 3"), "SQN-B002"},
        {"no formula version", swap(g, "\"languageVersion\": 1,", ""), "SQN-B003"},
        {"bad category", swap(g, "\"template\"", "\"banjo\""), "SQN-B003"},
        {"bad role", swap(g, "[\"amp\"]", "[\"banjo\"]"), "SQN-B003"},
        {"no roles", swap(g, "[\"amp\"]", "[]"), "SQN-B003"},
        {"fractional version", swap(g, "\"version\": 1", "\"version\": 1.5"), "SQN-B003"},
        {"no maxFrequencyHz", swap(g, "\"maxFrequencyHz\"", "\"maxHz\""), "SQN-B003"},
        {"no preview", swap(g, "\"preview\"", "\"previous\""), "SQN-B003"},
        {"bad note", swap(g, "\"C2\"", "\"H2\""), "SQN-B003"},
        {"preview without call", swap(g, "\"{call}\"", "\"1\""), "SQN-B003"},
        {"id is a function", swap(g, "\"id\": \"heartbeat\"", "\"id\": \"gauss\""), "SQN-B004"},
        {"id is a knob", swap(g, "\"id\": \"heartbeat\"", "\"id\": \"k12\""), "SQN-B004"},
        {"id too short", swap(g, "\"id\": \"heartbeat\"", "\"id\": \"h\""), "SQN-B004"},
        {"id upper case", swap(g, "\"id\": \"heartbeat\"", "\"id\": \"Heart\""), "SQN-B004"},
        {"range reversed", swap(g, "\"min\": 0, \"max\": 4", "\"min\": 4, \"max\": 0"), "SQN-B005"},
        {"default outside", swap(g, "\"default\": 1.25", "\"default\": 9"), "SQN-B005"},
        {"too large range", swap(g, "\"max\": 4", "\"max\": 1e7"), "SQN-B005"},
        {"knob name too long", swap(g, "Beats/s", "Beats per second!"), "SQN-B005"},
        {"two params alike", swap(g, "\"id\": \"width\"", "\"id\": \"rate\""), "SQN-B005"},
        {"bad type", swap(g, "\"type\": \"knob\"", "\"type\": \"slider\""), "SQN-B005"},
        {"formula reads a knob", swap(g, "+ 0.7 * gauss", "+ k1 * gauss"), "SQN-B006"},
        {"formula reads x", swap(g, "+ 0.7 * gauss", "+ x * gauss"), "SQN-B006"},
        {"formula reads ph in amp", swap(g, "+ 0.7 * gauss", "+ ph * gauss"), "SQN-B006"},
        {"formula reads a slot", swap(g, "+ 0.7 * gauss", "+ s1 * gauss"), "SQN-B006"},
        {"formula calls itself", swap(g, "+ 0.7 * gauss", "+ heartbeat(1, 1) * gauss"), "SQN-B006"},
        {"formula syntax", swap(g, "+ 0.7 * gauss", "+ * gauss"), "SQN-B006"},
        {"insert reads a macro", swap(g, "heartbeat({rate}, {width}) *", "m1 * heartbeat({rate}, {width}) *"), "SQN-B006"},
        {"insert without call", swap(g, "heartbeat({rate}, {width}) *", "{rate} *"), "SQN-B006"},
        {"insert unknown placeholder", swap(g, "{width}) *", "{wide}) *"), "SQN-B006"},
        {"preview broken", swap(g, "sin(tau * ph)", "sin(tau * )"), "SQN-B006"},
        {"unknown field", swap(g, "\"category\"", "\"colour\": 1, \"category\""), "SQN-B007"},
        {"tooltip one language", swap(g, "\"tooltip\": {\"de\"", "\"tooltip\": {\"da\""), "SQN-B008"},
        {"tooltip too long", swap(g, "Two soft pulses", std::string(120, 'x')), "SQN-B008"},
    };
    for (const Case& c : cases) {
        const BlockParse p = parseBlock(c.bytes, "x.sqnblock");
        const std::string want = c.code;
        const bool ok = want.empty() ? p.offered && p.diagnostics.empty()
                                     : p.diagnostics.size() == 1 && p.diagnostics[0].code == want && p.offered == (want == "SQN-B007");
        if (!ok)
            std::printf("  loader case '%s': offered %d, got %s %s\n", c.what, p.offered, p.diagnostics.empty() ? "nothing" : p.diagnostics[0].code.c_str(),
                        p.diagnostics.empty() ? "" : p.diagnostics[0].message.c_str());
        CHECK(ok);
    }
    // Control characters are removed from texts.
    const BlockParse p = parseBlock(swap(g, "Klirrwerk", "Klirr\\u0007\\u0085werk"), "x.sqnblock");
    CHECK(p.offered && p.def.author == "Klirrwerk");
}

void testLibraryFolder() {
    std::vector<BlockSource> files = {
        source("b.sqnblock", userBlock("mypulse", 2)),
        source("a.sqnblock", userBlock("mypulse", 1)),     // first by name wins
        source("c.sqnblock", userBlock("heartbeat", 7)),   // the built-in wins
        source("_off.sqnblock", userBlock("offone")),
        source(".hidden.sqnblock", userBlock("offtwo")),
        source("note.txt", userBlock("offthree")),
        {"big.sqnblock", "", true, true},
    };
    const BlockLibrary lib(files);
    CHECK(lib.list().size() == builtinBlockIds().size() + 1 && lib.get("mypulse") && lib.get("mypulse")->version == 1 && !lib.get("mypulse")->builtin);
    CHECK(lib.get("heartbeat")->version == 1 && !lib.get("offone") && !lib.get("offtwo") && !lib.get("offthree"));
    CHECK(codes(lib.diagnostics()) == (std::vector<std::string>{"SQN-B004", "SQN-B001", "SQN-B004"}));
    std::vector<BlockSource> many;
    for (int i = 0; i < kMaxBlockFiles + 5; ++i) {
        const std::string n = std::to_string(1000 + i);
        many.push_back(source(n + ".sqnblock", userBlock("blk" + n)));
    }
    CHECK(BlockLibrary(many).list().size() == builtinBlockIds().size() + static_cast<size_t>(kMaxBlockFiles));
}

// ---------------------------------------------------------------- calls in formulas

CompileResult compileWith(const std::string& f, const std::vector<BlockCopy>& blocks, Role role = Role::Amp) {
    CompileOptions o;
    o.blocks = &blocks;
    o.roleBit = static_cast<uint8_t>(1u << static_cast<int>(role));
    o.allowPhase = role == Role::Osc;
    o.audioRate = role == Role::Osc || role == Role::Shaper;
    return compileFormula(f, o);
}
BlockCopy copyOf(const std::string& id, std::vector<std::string> params, const std::string& formula) {
    BlockCopy c;
    c.id = id;
    c.params = std::move(params);
    c.formula = formula;
    c.maxFrequencyHz = 10;
    return c;
}
void testCalls() {
    const std::vector<BlockCopy> twice = {copyOf("twice", {"aa"}, "aa + aa * aa"), copyOf("sel", {"aa", "bb"}, "select(gate, aa, bb) + aa"),
                                          copyOf("broken", {"aa"}, "aa + nothing"), copyOf("usesk", {}, "k1"), copyOf("phase", {}, "ph")};
    // Arguments are computed once, also those with memory.
    CompileResult r = compileWith("twice(integ(t))", twice);
    CHECK(r.ok && r.program.stateful.size() == 1);
    r = compileWith("sel(integ(t), integ(2 * t))", twice);
    CHECK(r.ok && r.program.stateful.size() == 2);
    CHECK(compileWith("twice(sin(t))", twice).program.code.size() == 3);  // sin, mul, add
    r = compileWith("twice(2 * 3)", twice);
    CHECK(compileWith("twice(t^1)", twice).ok && r.program.code.size() == 1);  // constants fold through the call
    // Nesting shares the arguments: 9 levels would be 3^9 copies of the inner one.
    std::string nested = "t";
    for (int i = 0; i < 9; ++i) nested = "twice(" + nested + ")";
    r = compileWith(nested, twice);
    CHECK(r.ok && r.program.code.size() == 18);
    // Limits count for the whole slot.
    for (int i = 0; i < 40; ++i) nested = "twice(" + nested + ")";
    r = compileWith(nested, twice);
    CHECK(!r.ok && r.errors[0].code.rfind("SQN-P", 0) == 0);
    std::string many = "twice(integ(t))";
    for (int i = 0; i < 16; ++i) many += " + twice(integ(t))";
    CHECK(!compileWith(many, twice).ok);

    // Errors point into the user's text.
    auto error = [&](const std::string& f, Role role = Role::Amp) {
        const CompileResult c = compileWith(f, twice, role);
        return c.errors.empty() ? Diagnostic{} : c.errors[0];
    };
    Diagnostic e = error("1 + broken(2)");
    CHECK(e.code == "SQN-P043" && e.pos == 4 && e.length == 6 && e.args == (std::vector<std::string>{"broken", "SQN-P014"}));
    CHECK(error("usesk()").code == "SQN-P043");
    e = error("t + phase()");
    CHECK(e.code == "SQN-P042" && e.pos == 4);
    CHECK(error("phase()", Role::Osc).code.empty());
    CHECK(error("twice(1, 2)").code == "SQN-P016");
    CHECK(error("twice()").code == "SQN-P016");
    CHECK(error("twice + 1").code == "SQN-P017");
    CHECK(error("twice(1 +)").pos == 9);  // an error inside an argument stays where it is
    CHECK(error("aa + 1").code == "SQN-P014");  // argument names exist only inside the block
    CHECK(compileFormula("twice(t)").errors[0].code == "SQN-P015");
    BlockCopy amp = copyOf("only", {}, "1");
    amp.roles = 1u << static_cast<int>(Role::Amp);
    CHECK(compileWith("only()", {amp}).ok && compileWith("only()", {amp}, Role::Gate).errors[0].code == "SQN-P042");
    CHECK(compileWith("x2()", {copyOf("x2", {"sin"}, "1")}).errors.size() == 1);  // a copy with a bad argument name
    CHECK(calledNames("a (1) + b_2(c(d)) + 1e5 + e (2) + k1") == (std::vector<std::string>{"a", "b_2", "c", "e"}));
}

// A call sounds bit-identical to the same formula written by hand (constants and knobs as arguments).
void testBitIdentical() {
    const std::string hand = "gauss(wrapdist(t * 1.25, 0.1), 0.035) + 0.7 * gauss(wrapdist(t * 1.25, 0.32), 0.035 * 1.2)";
    Document call = doc("heartbeat(1.25, 0.035)");
    call.blocks = {BlockLibrary::builtin().get("heartbeat")->copy()};
    CHECK(hashOf(call) == hashOf(doc(hand)) && audible(call));
    Document knobs = call, handKnobs = doc("gauss(wrapdist(t * k1, 0.1), k2) + 0.7 * gauss(wrapdist(t * k1, 0.32), k2 * 1.2)");
    knobs.slots[0].formula = "heartbeat(k1, k2)";
    for (Document* d : {&knobs, &handKnobs}) {
        d->knobs[0] = {1.25f, 1.25f, "", 0.0f, 4.0f};
        d->knobs[1] = {0.035f, 0.035f, "", 0.005f, 0.2f};
    }
    CHECK(hashOf(knobs) == hashOf(handKnobs));
    Document soft = doc("1");
    SlotDoc sh;
    sh.id = soft.nextSlotId++;
    sh.role = Role::Shaper;
    sh.formula = "softclip(x, 6)";
    soft.slots.push_back(sh);
    soft.blocks = {BlockLibrary::builtin().get("softclip")->copy()};
    Document softHand = soft;
    softHand.slots[2].formula = "tanh(6 * x) / tanh(6)";
    softHand.blocks.clear();
    CHECK(hashOf(soft, 60) == hashOf(softHand, 60));
}

void testRateRule() {
    PatchDef p = toPatchDef(doc("buzz(t)"));
    p.blocks = {copyOf("buzz", {"aa"}, "0.5 + 0.5 * sin(tau * 2000 * aa)")};
    PatchCompileResult r = compilePatch(p);
    CHECK(r.patch && r.warnings.empty());
    p.blocks[0].maxFrequencyHz = 750;  // half the control rate: still slow
    CHECK(compilePatch(p).warnings.empty());
    p.blocks[0].maxFrequencyHz = 751;
    r = compilePatch(p);
    CHECK(r.patch && r.warnings.size() == 1 && r.warnings[0].slot == 0 && r.warnings[0].diag.code == "SQN-P044");
    CHECK(r.patch && r.patch->slots[0].audioRate);
    Document d = doc("buzz(t)");
    d.blocks = p.blocks;
    const Session s(d);
    CHECK(s.status().ok() && s.status().warnings.size() == 1 && s.status().warnings[0].slot == d.slots[0].id);
    CHECK(audible(d));
    p.slots[0].role = Role::NoteIndex;  // held per control tick by definition
    CHECK(compilePatch(p).warnings.empty());
}

// ---------------------------------------------------------------- language version 2 (random numbers) in blocks

// A patch whose oscillator is `osc`, with these copies.
Document noisyDoc(const std::string& osc, std::vector<BlockCopy> copies) {
    Document d = doc("1");
    d.slots[1].formula = osc;
    d.blocks = std::move(copies);
    return d;
}

void testRandom() {
    const std::vector<BlockCopy> blocks = {copyOf("dbl", {"aa"}, "aa + aa"), copyOf("hiss", {}, "noise()"), copyOf("minus", {"aa"}, "aa - noise()"),
                                           copyOf("mix", {"rate"}, "0.3 * randstep(rate) + 0.3 * lorenz(rate * 3) + 0.3 * pink()")};
    // Numbering: the arguments first, then the block formula, each left to right. An argument is one call.
    CompileResult r = compileWith("hiss() - hiss()", blocks, Role::Osc);
    CHECK(r.ok && r.program.stateful.size() == 2 && r.program.randomCall == (std::vector<uint8_t>{0, 1}));
    r = compileWith("dbl(noise())", blocks, Role::Osc);
    CHECK(r.ok && r.program.stateful.size() == 1 && r.program.randomCall == (std::vector<uint8_t>{0}));
    r = compileWith("minus(noise()) + noise()", blocks, Role::Osc);
    CHECK(r.ok && r.program.randomCall == (std::vector<uint8_t>{0, 1, 2}));

    // Bit for bit the formula written by hand, where the call order is the same.
    const std::pair<const char*, const char*> same[] = {
        {"hiss()", "noise()"},
        {"hiss() - hiss()", "noise() - noise()"},
        {"minus(noise())", "noise() - noise()"},
        {"mix(40)", "0.3 * randstep(40) + 0.3 * lorenz(40 * 3) + 0.3 * pink()"},
    };
    for (const auto& [call, hand] : same) CHECK(hashOf(noisyDoc(call, blocks)) == hashOf(noisyDoc(hand, {})));
    CHECK(hashOf(noisyDoc("dbl(noise())", blocks)) == hashOf(noisyDoc("noise() * 2", {})));
    CHECK(audible(noisyDoc("hiss() - hiss()", blocks)));  // two calls, two noises

    // noise() limits the roles like `ph`: the error marks the call.
    r = compileWith("1 + hiss()", blocks, Role::Amp);
    CHECK(!r.ok && r.errors[0].code == "SQN-P042" && r.errors[0].pos == 4 && r.errors[0].args == (std::vector<std::string>{"hiss", "Amp"}));
    CompileOptions amp;
    amp.audioRate = false;
    amp.blocks = &blocks;
    CHECK(compileFormula("hiss()", amp).errors[0].code == "SQN-P042");
    CHECK(compileFormula("dbl(noise())", amp).errors[0].code == "SQN-P041");  // in the user's own text

    // A block that raises the rate of its slot gets the limits of the fast rate; noise stays a matter of the role.
    PatchDef p = toPatchDef(doc("steps(400)"));
    p.blocks = {copyOf("steps", {"rate"}, "randstep(rate)")};
    PatchCompileResult c = compilePatch(p);
    CHECK(c.patch && c.patch->slots[0].program.slow && !c.patch->slots[0].audioRate);
    p.blocks[0].maxFrequencyHz = 2000;
    c = compilePatch(p);
    CHECK(c.patch && !c.patch->slots[0].program.slow && c.patch->slots[0].audioRate);
    p.blocks[0].formula = "noise()";
    p.blocks[0].params.clear();
    p.slots[0].formula = "steps()";
    CHECK(!compilePatch(p).patch);
}

std::string v2Block(const std::string& id, const std::string& languageVersion) {
    std::string s = userBlock(id, 1, "noise() * rate + width");
    return swap(s, "\"languageVersion\": 1", "\"languageVersion\": " + languageVersion);
}

void testLanguageVersion() {
    // In a block file: a new name needs languageVersion 2, and the roles have to be fast ones.
    auto file = [](const std::string& version, const std::string& role) {
        std::string s = builtinBlockFile("softclip");
        s = swap(s, "\"languageVersion\": 1", "\"languageVersion\": " + version);
        s = swap(s, "tanh(drive * input) / tanh(drive)", "noise() * drive * input");
        if (role != "shaper") s = swap(swap(s, "[\"shaper\"]", "[\"" + role + "\"]"), "{\"shaper\": ", "{\"" + role + "\": ");
        return parseBlock(s, "x.sqnblock");
    };
    CHECK(file("2", "shaper").offered);
    BlockParse p = file("1", "shaper");
    CHECK(!p.offered && p.diagnostics[0].code == "SQN-B006" && p.diagnostics[0].args.back() == "SQN-P015");
    p = parseBlock(swap(builtinBlockFile("softclip"), "sin(tau * ph)", "noise()"), "x.sqnblock");  // the preview of a version 1 file
    CHECK(!p.offered && p.diagnostics[0].code == "SQN-B006");

    // In a patch: version 2 is written for a used copy that calls a new name.
    const BlockLibrary lib({source("n.sqnblock", v2Block("noisy", "2")), source("o.sqnblock", userBlock("plain"))});
    CHECK(lib.get("noisy") == nullptr);  // the block's role is Amp, a slow one
    Document d = doc("1");
    d.slots[1].formula = "hiss(1)";
    d.blocks = {copyOf("hiss", {"aa"}, "noise() * aa")};
    const std::string two = serializePatch(d);
    CHECK(two.find("\"languageVersion\": 2") != std::string::npos && two.find("\"formatVersion\": 4") != std::string::npos);
    ParseResult r = parsePatch(two);
    CHECK(r.ok && r.doc == d && serializePatch(r.doc) == two && Session(r.doc).status().ok() && audible(r.doc));
    Document unused = d;
    unused.slots[1].formula = "sin(tau * ph)";
    CHECK(serializePatch(unused).find("\"languageVersion\": 1") != std::string::npos);

    // A version 1 file: the names stay unknown in the copy, as in a formula, and saving keeps the file.
    const std::string one = swap(two, "\"languageVersion\": 2", "\"languageVersion\": 1");
    r = parsePatch(one);
    CHECK(r.ok && serializePatch(r.doc) == one && parsePatch(serializePatch(r.doc)).doc == r.doc);
    Session s(r.doc);
    CHECK(!s.status().ok() && s.status().slots.size() == 1 && s.status().slots[0].errors[0].code == "SQN-P043" &&
          s.status().slots[0].errors[0].args == (std::vector<std::string>{"hiss", "SQN-P015"}));
    // A new use of a new name makes the patch version 2, and then the copy works.
    CHECK(s.execute(SetFormula{r.doc.slots[1].id, "hiss(1) + noise()"}).ok && s.status().ok());
    CHECK(s.save().find("\"languageVersion\": 2") != std::string::npos);
}

// ---------------------------------------------------------------- insertion, undo, typed calls

void testInsert() {
    const BlockLibrary& lib = BlockLibrary::builtin();
    for (const std::string& id : builtinBlockIds()) {
        const BlockDef& b = *lib.get(id);
        Role role = Role::Osc;
        for (int i = 0; i < kBlockRoleCount; ++i)
            if (b.roles & (1u << i)) role = static_cast<Role>(i);
        // doc(): an Amp and an Osc slot. Any other role gets its own slot, where the signal order wants it.
        Document start = doc("1");
        size_t at = role == Role::Osc ? 1 : 0;
        if (role != Role::Amp && role != Role::Osc) {
            SlotDoc s;
            s.id = start.nextSlotId++;
            s.role = role;
            s.formula = role == Role::Shaper ? "x" : "0";
            // a Note-Index slot runs first, a Pitch slot stands before the oscillator that reads it
            at = role == Role::NoteIndex ? 0 : role == Role::Pitch ? 1 : start.slots.size();
            start.slots.insert(start.slots.begin() + static_cast<std::ptrdiff_t>(at), s);
            if (role == Role::Pitch) start.slots[2].pitchSource = start.slots[1].id;
        }
        const SlotId target = start.slots[at].id;
        Session s(start);
        const Document before = s.document();
        const BlockInsert ins = lib.makeInsertCommand(before, target, id, Lang::De);
        if (!ins.ok) std::printf("  insert %s: %s\n", id.c_str(), ins.errors.empty() ? "?" : ins.errors[0].message.c_str());
        CHECK(ins.ok && s.execute(ins.command).ok && s.status().ok());
        // the high pass of 4 kHz takes a low sine nearly away, which is its job: heard on a high note
        CHECK(s.document().blocks.size() == 1 && audible(s.document(), id == "highpass" ? 96 : 48));
        const Document after = s.document();
        CHECK(s.undo().ok && s.document() == before && !s.undo().ok);  // one undo removes formula, knobs and copy
        CHECK(s.redo().ok && s.document() == after);
    }

    Session s(doc("1"));
    const SlotId amp = s.document().slots[0].id;
    BlockInsert ins = lib.makeInsertCommand(s.document(), amp, "heartbeat", Lang::De);
    CHECK(ins.ok && s.execute(ins.command).ok);
    const Document& d = s.document();
    CHECK(d.slots[0].formula == "heartbeat(k1, k2) * (gate + (1 - gate) * exp(-t_off * 30))");
    CHECK(d.knobs[0] == (ParamDoc{1.25f, 1.25f, "Schläge/s", 0.0f, 4.0f}) && d.knobs[1] == (ParamDoc{0.035f, 0.035f, "Pulsbreite", 0.005f, 0.2f}));
    // A second time: other knobs, names get a number; the knobs the replaced formula read stay as they are.
    ins = lib.makeInsertCommand(d, amp, "heartbeat", Lang::De);
    CHECK(ins.ok && s.execute(ins.command).ok);
    CHECK(s.document().slots[0].formula.rfind("heartbeat(k3, k4)", 0) == 0);
    CHECK(s.document().knobs[2].name == "Schläge/s 2" && s.document().knobs[3].name == "Pulsbreite 2" && s.document().knobs[0].name == "Schläge/s");

    // A bound constant of the replaced formula: its binding dangles, and the command layer warns.
    Session c(doc("0.5"));
    CHECK(c.execute(BindConstant{0, c.document().slots[0].id, 0, 9}).ok);
    ins = lib.makeInsertCommand(c.document(), c.document().slots[0].id, "heartbeat", Lang::En);
    CHECK(ins.ok && boundConstantWarnings(c.document(), ins.command).size() == 1);
    const Document bound = c.document();
    CHECK(c.execute(ins.command).ok && c.document().bindings.size() == 1 && c.status().danglingBindings.size() == 1);
    CHECK(c.document().knobs[9] == bound.knobs[9] && c.document().slots[0].formula.rfind("heartbeat(k1, k2)", 0) == 0);
    CHECK(c.undo().ok && c.document() == bound);

    // Errors: nothing to execute.
    auto err = [&](const BlockInsert& i) { return !i.ok && i.errors.size() >= 1 ? i.errors[0].code : std::string(); };
    const Document base = doc("1");
    CHECK(err(lib.makeInsertCommand(base, 99, "heartbeat", Lang::En)) == "SQN-C001");
    CHECK(err(lib.makeInsertCommand(base, base.slots[0].id, "nothing", Lang::En)) == "SQN-P015");
    CHECK(err(lib.makeInsertCommand(base, base.slots[1].id, "heartbeat", Lang::En)) == "SQN-P042");
    Document full = base;
    for (int i = 0; i < kNumKnobs - 1; ++i) full.knobs[static_cast<size_t>(i)].value = 0.5f;
    BlockInsert no = lib.makeInsertCommand(full, full.slots[0].id, "heartbeat", Lang::En);
    CHECK(err(no) == "SQN-C028" && no.errors[0].args == (std::vector<std::string>{"heartbeat", "1"}));
    // Too expensive next to what the patch already has: the existing ID, nothing to execute. (Two such Shaper slots at 8x
    // are over the whole budget, one is not.)
    std::vector<std::string> terms;
    for (int i = 1; i <= 36; ++i) terms.push_back("pow(abs(input) + " + std::to_string(i * 13) + ".5, drive)");
    while (terms.size() > 1) {
        std::vector<std::string> next;
        for (size_t i = 0; i + 1 < terms.size(); i += 2) next.push_back("(" + terms[i] + " + " + terms[i + 1] + ")");
        if (terms.size() % 2) next.push_back(terms.back());
        terms = std::move(next);
    }
    std::string heavy = builtinBlockFile("softclip");
    heavy = swap(swap(heavy, "\"id\": \"softclip\"", "\"id\": \"heavy\""), "tanh(drive * input) / tanh(drive)", terms[0]);
    for (size_t at; (at = heavy.find("softclip(")) != std::string::npos;) heavy.replace(at, 8, "heavy");
    const BlockLibrary costly({source("heavy.sqnblock", heavy)});
    CHECK(costly.get("heavy") != nullptr);
    Document crowded = doc("1");
    for (int i = 0; i < 2; ++i) {
        SlotDoc slot;
        slot.id = crowded.nextSlotId++;
        slot.role = Role::Shaper;
        slot.formula = "x";
        slot.oversample = 8;
        crowded.slots.push_back(slot);
    }
    Session cs(crowded);
    cs.setBlockLibrary(&costly);
    CHECK(cs.execute(SetFormula{crowded.slots[2].id, "heavy(x, 1.3)"}).ok && cs.status().ok());
    crowded = cs.document();
    if (costly.get("heavy")) {
        no = costly.makeInsertCommand(crowded, crowded.slots[3].id, "heavy", Lang::En);
        CHECK(err(no) == "SQN-P033");
    }

    // Versions: one per patch.
    const BlockLibrary v1({source("p.sqnblock", userBlock("mypulse", 1))});
    const BlockLibrary v2({source("p.sqnblock", userBlock("mypulse", 2, "t * rate + width"))});
    Document two = doc("1");
    SlotDoc gate;
    gate.id = two.nextSlotId++;
    gate.role = Role::Gate;
    gate.formula = "1";
    two.slots.push_back(gate);
    Session vs(two);
    vs.setBlockLibrary(&v1);
    CHECK(vs.execute(SetFormula{two.slots[0].id, "mypulse(1, 0.1)"}).ok && vs.document().blocks[0].version == 1);
    ins = v2.makeInsertCommand(vs.document(), two.slots[0].id, "mypulse", Lang::En);  // only the replaced slot calls it
    CHECK(ins.ok);
    Document caller = vs.document();
    caller.slots.push_back(caller.slots[0]);
    caller.slots.back().id = caller.nextSlotId++;
    caller.slots.back().role = Role::Gate;
    caller.slots.erase(caller.slots.begin() + 2);
    no = v2.makeInsertCommand(caller, two.slots[0].id, "mypulse", Lang::En);
    CHECK(err(no) == "SQN-C029");
    ins = v2.makeInsertCommand(caller, two.slots[0].id, "mypulse", Lang::En, true);
    CHECK(ins.ok);
    Document switched = caller;
    CHECK(applyCommand(switched, ins.command).ok && switched.blocks.size() == 1 && switched.blocks[0].version == 2);
}

void testTyped() {
    Session s(doc("1"));
    const Document before = s.document();
    const SlotId amp = before.slots[0].id;
    CHECK(s.execute(SetFormula{amp, "heartbeat(1.25, 0.035)"}).ok && s.status().ok());
    CHECK(s.document().blocks.size() == 1 && s.document().blocks[0].id == "heartbeat" && audible(s.document()));
    CHECK(s.document().knobs == before.knobs);  // typing allocates no knobs
    const Document after = s.document();
    CHECK(s.undo().ok && s.document() == before && s.redo().ok && s.document() == after);
    // Typing inside one gesture stays one undo step.
    Session g(before);
    g.beginGesture();
    for (const char* f : {"h", "heartbeat(1", "heartbeat(1.25, 0.035)", "heartbeat(2, 0.035)"}) CHECK(g.execute(SetFormula{amp, f}).ok);
    g.endGesture();
    CHECK(g.document().blocks.size() == 1 && g.undo().ok && g.document() == before && !g.undo().ok);
    // Without a library the call is unknown; an unknown name brings nothing.
    Session none(before);
    none.setBlockLibrary(nullptr);
    CHECK(none.execute(SetFormula{amp, "heartbeat(1, 0.1)"}).ok && none.document().blocks.empty() && !none.status().ok());
    CHECK(s.execute(SetFormula{amp, "nothing(1)"}).ok && s.document().blocks.size() == 1);
    // More than 32 blocks: unused copies give way, used ones do not.
    std::vector<BlockSource> files;
    for (int i = 0; i < kMaxBlocksPerPatch + 1; ++i) files.push_back(source(std::to_string(100 + i) + ".sqnblock", userBlock("blk" + std::to_string(100 + i))));
    const BlockLibrary lib(files);
    Session m(before);
    m.setBlockLibrary(&lib);
    std::string sum = "0";
    for (int i = 0; i < kMaxBlocksPerPatch; ++i) {
        CHECK(m.execute(SetFormula{amp, "blk" + std::to_string(100 + i) + "(1, 0.1)"}).ok);
        sum += " + blk" + std::to_string(100 + i) + "(1, 0.1)";
    }
    CHECK(m.document().blocks.size() == static_cast<size_t>(kMaxBlocksPerPatch));
    CHECK(m.execute(SetFormula{amp, "blk132(1, 0.1)"}).ok && m.document().blocks.size() == 1);
    const Document held = m.document();
    const CommandResult no = m.execute(SetFormula{amp, sum + " + blk132(1, 0.1)"});
    CHECK(!no.ok && no.errors[0].code == "SQN-C030" && m.document() == held);
}

// ---------------------------------------------------------------- the copy in the patch

void testFile() {
    Session s(doc("1"));
    CHECK(s.execute(SetFormula{s.document().slots[0].id, "heartbeat(1.25, 0.035)"}).ok);
    const std::string bytes = s.save();
    CHECK(bytes.find("\"formatVersion\": 4") != std::string::npos && bytes.find("\"blocks\": {") != std::string::npos);
    ParseResult r = parsePatch(bytes);
    CHECK(r.ok && r.warnings.empty() && r.doc == s.document() && serializePatch(r.doc) == bytes && hashOf(r.doc) == hashOf(s.document()));
    // An unused copy is not saved; without a call the file is what it was before blocks existed.
    CHECK(s.execute(SetFormula{s.document().slots[0].id, "1"}).ok && s.document().blocks.size() == 1);
    CHECK(s.save() == serializePatch(doc("1")) && s.save().find("blocks") == std::string::npos);
    // A file that carries a copy nobody calls (hand-edited, damaged): dropped while loading, as saving would drop it, so
    // save -> load gives the same document (found by fuzzing).
    r = parsePatch(swap(bytes, "\"formula\": \"heartbeat(", "\"formula\": \"heartbeat + ("));
    CHECK(r.ok && r.doc.blocks.empty() && parsePatch(serializePatch(r.doc)).doc == r.doc);
    // In an older format the field is unknown: ignored with a warning.
    r = parsePatch(swap(bytes, "\"formatVersion\": 4", "\"formatVersion\": 3"));
    CHECK(r.ok && r.doc.blocks.empty() && r.warnings.size() == 1 && r.warnings[0].code == "SQN-F015");
    // Damaged copies.
    auto fileError = [&](const std::string& t) {
        const ParseResult p = parsePatch(t);
        return p.ok || p.errors.empty() ? std::string() : p.errors[0].code;
    };
    CHECK(fileError(swap(bytes, "\"version\": 1, ", "")) == "SQN-F012");
    CHECK(fileError(swap(bytes, "\"version\": 1", "\"version\": 0")) == "SQN-F014");
    CHECK(fileError(swap(bytes, "\"params\": [\"rate\", \"width\"]", "\"params\": 3")) == "SQN-F013");
    CHECK(fileError(swap(bytes, "\"params\": [\"rate\", \"width\"]", "\"params\": [\"Rate\"]")) != "");  // a used copy
    r = parsePatch(swap(bytes, "\"heartbeat\": {", "\"Heart beat\": {"));  // no formula can call it: dropped
    CHECK(r.ok && r.doc.blocks.empty() && !Session(r.doc).status().ok());
    std::string many = bytes;
    std::string extra;
    for (int i = 0; i < kMaxBlocksPerPatch; ++i)
        extra += "\"blk" + std::to_string(i) + "\": {\"version\": 1, \"params\": [], \"formula\": \"1\", \"maxFrequencyHz\": 1},\n";
    CHECK(fileError(swap(many, "\"blocks\": {\n", "\"blocks\": {\n" + extra)) == "SQN-F014");
    // A copy that is no good: the file loads, the slot that calls it has the error, and saving keeps the data.
    r = parsePatch(swap(bytes, "gauss(wrapdist(t * rate, 0.1), width)", "k1"));
    CHECK(r.ok && !Session(r.doc).status().ok() && serializePatch(r.doc).find("\"formula\": \"k1") != std::string::npos);
}

// The patch computes with its copy, whatever the library says or lacks.
void testOldPatchKeepsItsSound() {
    const BlockLibrary v1({source("p.sqnblock", userBlock("mypulse", 1))});
    const BlockLibrary v2({source("p.sqnblock", userBlock("mypulse", 2, "t * rate + width"))});
    Session s(doc("1"));
    s.setBlockLibrary(&v1);
    CHECK(s.execute(SetFormula{s.document().slots[0].id, "mypulse(1.25, 0.035)"}).ok);
    const std::string bytes = s.save();
    const uint64_t sound = hashOf(s.document());
    for (const BlockLibrary* lib : {&v2, &BlockLibrary::builtin()}) {  // changed, and missing
        Session t;
        t.setBlockLibrary(lib);
        CHECK(t.loadFromBytes(bytes).ok && t.status().ok() && hashOf(t.document()) == sound && t.save() == bytes);
        CHECK(t.execute(SetFormula{t.document().slots[0].id, "mypulse(1.25, 0.035) * 1"}).ok && t.document().blocks[0].version == 1);
    }
}

// Patches without blocks: the bytes of the shipped presets and templates are what a save writes, as before format 4.
void testOldFilesUnchanged() {
    int files = 0;
    for (const char* dir : {"factory", "templates", "reference"})
        for (const auto& e : fs::directory_iterator(kRoot / "presets" / dir)) {
            if (e.path().extension() != kPatchFileExtension) continue;
            const std::string bytes = readFile(e.path());
            const ParseResult r = parsePatch(bytes);
            if (!(r.ok && serializePatch(r.doc) == bytes)) std::printf("  %s changes on save\n", e.path().string().c_str());
            CHECK(r.ok && serializePatch(r.doc) == bytes);
            ++files;
        }
    CHECK(files > 10);
}

void testReferences() {
    for (const std::string& id : builtinBlockIds()) {
        const BlockDef& b = *BlockLibrary::builtin().get(id);
        const render::Report r = render::measure(render::renderNotes(toPatchDef(blockPreview(b)), {render::blockNote(b)}, render::blockOptions()));
        const std::string stored = readFile(kRoot / "core" / "tests" / "renders" / ("block-" + id + ".json"));
        CHECK(!stored.empty());  // no reference: approve on purpose (target approve_renders)
        CHECK(r.peakDb > -40.0 && r.nanCount == 0 && r.infCount == 0 && r.frames == 96000);
        char now[32];
        std::snprintf(now, sizeof now, "%016llx", static_cast<unsigned long long>(r.hash));
        std::string hash;
        const bool same = render::jsonValue(stored, "hash", hash) && hash == now;
        std::printf("  block-%s hash %s%s, peak %.2f dB, %.2f LUFS\n", id.c_str(), now, same ? "" : " MISMATCH", r.peakDb, r.lufs);
        CHECK(same);
        const struct { const char* key; double value; } nums[] = {{"peak_dbfs", r.peakDb}, {"lufs_integrated", r.lufs}};
        for (const auto& n : nums) {
            std::string v;
            CHECK(render::jsonValue(stored, n.key, v) && std::fabs(std::atof(v.c_str()) - n.value) < 0.02);
        }
    }
}

// The archive sample for patch format 4: every built-in block once.
Document archiveDoc() {
    Session s(doc("1"));
    const SlotId amp = s.document().slots[0].id;
    auto add = [&](Role role, const char* f) {
        SlotDoc slot;
        slot.role = role;
        slot.formula = f;
        s.execute(AddSlot{0, -1, slot});
        return s.document().slots.back().id;
    };
    const SlotId shaper = add(Role::Shaper, "x");
    const SlotId pitch = add(Role::Pitch, "0");
    s.execute(MoveSlot{pitch, 0});
    s.execute(SetSlotOption{s.document().slots[2].id, SlotOption::PitchSource, static_cast<int>(pitch)});
    const BlockLibrary& lib = BlockLibrary::builtin();
    for (auto [slot, id] : {std::pair<SlotId, const char*>{amp, "heartbeat"}, {pitch, "waterdrop"}, {shaper, "softclip"}}) {
        const BlockInsert i = lib.makeInsertCommand(s.document(), slot, id, Lang::En);
        CHECK(i.ok && s.execute(i.command).ok);
    }
    // waterdrop has no `insert` text in this library version: the bare call was written.
    CHECK(s.status().ok() && s.document().blocks.size() == 3);
    return s.document();
}

}  // namespace

// Library in the UI (package 4): whole sounds and their companion file, completion and help for blocks, "Aktualisieren".
void testSounds() {
    const std::vector<Sound>& sounds = builtinSounds();
    // Every entry of the companion file loads, and every embedded sound has one.
    std::ifstream file(std::filesystem::path(SQN_REPO_ROOT) / "presets" / "templates" / "sounds.json", std::ios::binary);
    const std::string companion{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    std::vector<std::string> missing;
    CHECK(parseSounds(companion, &missing).size() == sounds.size() && missing.empty());
    CHECK(embeddedSoundIds().size() == sounds.size() && sounds.size() == builtinTemplates().size() - 1 + 13);
    for (const std::string& id : embeddedSoundIds()) CHECK(findSound(id) != nullptr);
    CHECK(findSound("empty") == nullptr);
    // No candidate (presets/templates/draft, blocks/draft) is embedded.
    for (const char* dir : {"presets/templates/draft", "blocks/draft"}) {
        const std::filesystem::path folder = std::filesystem::path(SQN_REPO_ROOT) / dir;
        if (!std::filesystem::exists(folder)) continue;  // no candidates
        for (const auto& e : std::filesystem::directory_iterator(folder)) {
            const std::string id = e.path().stem().string();
            if (e.path().extension() == ".sqnpatch") CHECK(findSound(id) == nullptr);
            if (e.path().extension() == ".sqnblock") CHECK(BlockLibrary::builtin().get(id) == nullptr);
        }
    }
    for (const Sound& s : sounds) {
        CHECK(s.roles != 0);
        CHECK(!s.name.de.empty() && !s.name.en.empty() && !s.tooltip.de.empty() && !s.tooltip.en.empty());
    }
    std::vector<std::string> skipped;
    const std::string entry = R"({"id": "siren", "category": "template", "name": {"de": "a", "en": "a"}, "tooltip": {"de": "b", "en": "b"}})";
    const std::string bad = R"({"sounds": [)" + entry + "," + swap(entry, "siren", "nothing") + "," + swap(entry, "\"template\"", "\"x\"") + "," +
                            swap(entry, "\"en\": \"b\"", "\"en\": \"" + std::string(81, 'b') + "\"") + "]}";
    CHECK(parseSounds(bad, &skipped).size() == 1 && skipped.size() == 3);
    CHECK(parseSounds("no json").empty());
}

void testAssist() {
    const BlockLibrary& lib = BlockLibrary::builtin();
    CompletionList list = completions("hea", 3, Role::Amp, 0, Lang::De, &lib);
    CHECK(list.items.size() == 1 && list.items[0].name == "heartbeat" && list.items[0].ref == nullptr);
    CHECK(list.items[0].sig == blockSignature(*lib.get("heartbeat")) && list.items[0].shortText == lib.get("heartbeat")->tooltip.de);
    const TextEdit edit = applyCompletion("hea", list, list.items[0]);
    CHECK(edit.text == blockDefaultCall(*lib.get("heartbeat")) && edit.caret == edit.text.size());
    CHECK(applyCompletion("hea(1)", completions("hea(1)", 3, Role::Amp, 0, Lang::De, &lib), list.items[0]).text == "heartbeat(1)");
    CHECK(completions("hea", 3, Role::Gate, 0, Lang::De, &lib).items.empty());  // the role does not fit
    CHECK(completions("hea", 3, Role::Amp, 0, Lang::De).items.empty());        // without a library as before
    // the inserted call compiles, typed, in every role the block has
    for (const BlockDef& b : lib.blocks()) {
        for (int r = 0; r < 7; ++r) {
            if (((b.roles >> r) & 1) == 0) continue;
            Session session;
            Document d = doc("1.0");
            d.slots[0].role = static_cast<Role>(r);
            session.load(d);
            const CommandResult res = session.execute(Command{SetFormula{session.document().slots[0].id, blockDefaultCall(b)}});
            CHECK(res.ok);
            const bool slotOk = std::none_of(session.status().slots.begin(), session.status().slots.end(),
                                             [](const SlotProblem& p) { return p.slot == 0; });
            if (!slotOk) ++gFailures, std::printf("FAIL default call of %s in role %d\n", b.id.c_str(), r);
        }
    }
    const auto hint = argumentHint("heartbeat(1.0, ", 15, &lib);
    CHECK(hint && hint->block && hint->argIndex == 1);
    CHECK(helpPageAtCaret("heartbeat", 3, &lib) == "block/heartbeat.md");
    CHECK(helpPageAtCaret("heartbeat(1.0, 2", 16, &lib) == "block/heartbeat.md");
    CHECK(helpPageAtCaret("sin(x)", 1, &lib) == "reference/sin.md");
    const auto hover = hoverHelp("heartbeat(1.0)", 2, Lang::En, &lib);
    CHECK(hover && hover->page == "block/heartbeat.md" && hover->shortText == lib.get("heartbeat")->tooltip.en);
}

void testUpdate() {
    const BlockLibrary v1({source("a.sqnblock", userBlock("pulse", 1))});
    const BlockLibrary v2({source("a.sqnblock", userBlock("pulse", 2, "0.5 * k_dummy"))});
    const BlockLibrary v2ok({source("a.sqnblock", userBlock("pulse", 2))});
    Session s;
    s.setBlockLibrary(&v1);
    s.load(doc("1.0"));
    const SlotId slot = s.document().slots[0].id;
    BlockInsert ins = v1.makeInsertCommand(s.document(), slot, "pulse", Lang::De);
    CHECK(ins.ok && s.execute(ins.command).ok);
    CHECK(v1.newerVersion(s.document(), slot) == nullptr);
    CHECK(v2ok.newerVersion(s.document(), slot) != nullptr && v2ok.newerVersion(s.document(), slot)->version == 2);
    CHECK(BlockLibrary::builtin().newerVersion(s.document(), slot) == nullptr);  // gone from the library: the copy sounds on
    const Document before = s.document();
    const BlockInsert up = v2ok.makeUpdateCommand(s.document(), "pulse");
    CHECK(up.ok && s.execute(up.command).ok);
    CHECK(s.document().blocks.size() == 1 && s.document().blocks[0].version == 2);
    CHECK(s.document().slots[0].formula == before.slots[0].formula && s.status().ok());
    CHECK(s.undo().ok && s.document() == before);  // one step
    if (v2.get("pulse")) {  // a new version that does not fit the call is refused as a whole
        const BlockInsert no = v2.makeUpdateCommand(s.document(), "pulse");
        CHECK(!no.ok && !no.errors.empty());
    }
    CHECK(!v1.makeUpdateCommand(s.document(), "nothing").ok);
}

// The preview engine: its own notes on top of the output, never outside the limiter ceiling, gone after stop, end and abort.
void testPreview() {
    PreviewPlayer p;
    p.prepare(48000.0);
    CHECK(!p.allocated() && !p.playing());
    std::vector<float> l(480, 0.0f), r(480, 0.0f);
    auto block = [&](float fill = 0.0f) {
        std::fill(l.begin(), l.end(), fill);
        std::fill(r.begin(), r.end(), fill);
        p.mix(l.data(), r.data(), 480);
        float peak = 0.0f;
        for (size_t i = 0; i < l.size(); ++i) peak = std::max({peak, std::fabs(l[i] - fill), std::fabs(r[i] - fill)});
        return peak;
    };
    CHECK(block(0.25f) == 0.0f && !p.allocated());  // unused: nothing happens
    const BlockDef& hb = *BlockLibrary::builtin().get("heartbeat");
    CHECK(p.start(blockPreview(hb), hb.previewNote, kBlockPreviewSeconds, -6.02));
    CHECK(p.allocated() && p.playing());
    float loudest = 0.0f;
    int blocks = 0;
    for (; p.playing() && blocks < 1000; ++blocks) loudest = std::max(loudest, block());
    if (!(loudest > 0.01f && loudest <= 0.8913f)) std::printf("loudest %g blocks %d\n", loudest, blocks);
    CHECK(loudest > 0.01f && loudest <= 0.8913f);
    CHECK(blocks >= 150 && blocks < 650);  // 1.5 s held, the release and the flush, then it ends on its own
    CHECK(block(0.25f) == 0.0f);
    // two players give the same samples (own beat from 0); every preview ends without a rest (block() below)
    auto record = [](const Document& d, int note) {
        PreviewPlayer q;
        q.prepare(48000.0);
        std::vector<float> ql(4800, 0.0f), qr(4800, 0.0f);
        CHECK(q.start(d, note, 0.5, -6.02));
        q.mix(ql.data(), qr.data(), 4800);
        return ql;
    };
    const Sound* arp = findSound("arpeggio");
    CHECK(arp != nullptr);
    if (arp) CHECK(record(arp->doc, kSoundPreviewNote) == record(arp->doc, kSoundPreviewNote));
    // never past the ceiling, and a loud input is left as it is where it is already at the edge
    for (const Sound& s : builtinSounds()) {
        CHECK(p.start(s.doc, kSoundPreviewNote, 0.3, 24.0));  // a loud master does not make the preview louder than the default
        for (int i = 0; i < 40; ++i) {
            block(0.88f);
            for (float v : l) CHECK(v <= 0.892f && v >= -0.892f);
        }
        block(0.99f);
        for (float v : l) CHECK(v <= 0.99f && v >= -0.892f);
        p.stop();
        for (int i = 0; i < 20; ++i) block();
    }
    // offline: ends at once, adds nothing, and the next preview starts clean
    CHECK(p.start(findSound("siren")->doc, 60, 1.0, -6.02));
    for (int i = 0; i < 20; ++i) block();
    p.abort();
    CHECK(!p.playing());
    CHECK(block(0.25f) == 0.0f);
    CHECK(p.start(blockPreview(hb), hb.previewNote, 0.2, -6.02));
    loudest = 0.0f;
    for (int i = 0; i < 100; ++i) loudest = std::max(loudest, block());
    CHECK(loudest > 0.01f);
    // stop before the audio thread ever saw the start: nothing plays later
    p.stop();
    for (int i = 0; i < 20; ++i) block();
    CHECK(p.start(blockPreview(hb), hb.previewNote, 0.2, -6.02));
    p.stop();
    CHECK(block() == 0.0f && !p.playing());
    p.collectGarbage();
    p.prepare(96000.0);
    CHECK(p.start(blockPreview(hb), hb.previewNote, 0.2, -6.02) && block() >= 0.0f);
}

int main(int argc, char** argv) {
    if (argc == 3 && !std::strcmp(argv[1], "--write-archive")) {
        std::ofstream(fs::path(argv[2]) / "blocks.sqnpatch", std::ios::binary) << serializePatch(archiveDoc());
        return gFailures;
    }
    const auto start = std::chrono::steady_clock::now();
    testBuiltins();
    testLoaderErrors();
    testLibraryFolder();
    testCalls();
    testBitIdentical();
    testRateRule();
    testRandom();
    testLanguageVersion();
    testInsert();
    testTyped();
    testFile();
    testOldPatchKeepsItsSound();
    testOldFilesUnchanged();
    testReferences();
    testSounds();
    testAssist();
    testUpdate();
    testPreview();
    CHECK(audible(archiveDoc(), 48));
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("%d checks, %d failures, %.1f s\n", gChecks, gFailures, seconds);
    return gFailures == 0 ? 0 : 1;
}
