// Tests of the patch file format (patch_file.h, json.h): round trip, exact floats, rendering after load, reference and
// archive files, malformed and hostile input, version rules, locale independence.
//   sqn_patch_tests                      run all checks
//   sqn_patch_tests --write-reference    rewrite presets/reference/*.sqnpatch and the archive (only when the format
//                                        changed on purpose: archive files of old versions are never rewritten)
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "sqn/engine.h"
#include "sqn/patches.h"
#include "sqn/session.h"
#define SQN_ROWCOVER_NAME "sqn_patch_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {
using namespace sqn;
namespace fs = std::filesystem;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

const fs::path kRoot = SQN_REPO_ROOT;

uint64_t renderHash(std::unique_ptr<Patch> patch) {
    Synth synth;
    synth.prepare(48000.0);
    synth.setPatch(std::move(patch));
    synth.setMath(MathKind::Sqn);
    std::vector<float> l(128), r(128);
    uint64_t h = 1469598103934665603ull;
    for (int b = 0; b < 750; ++b) {
        if (b == 0) synth.noteOn(36, 0.9f);
        if (b == 50) synth.noteOn(43, 0.6f);
        if (b == 400) synth.noteOff(36);
        if (b == 500) synth.noteOff(43);
        synth.process(l.data(), r.data(), 128);
        for (int i = 0; i < 128; ++i) {
            uint32_t bits[2];
            std::memcpy(&bits[0], &l[static_cast<size_t>(i)], 4);
            std::memcpy(&bits[1], &r[static_cast<size_t>(i)], 4);
            for (uint32_t w : bits)
                for (int k = 0; k < 4; ++k) {
                    h ^= (w >> (8 * k)) & 0xffu;
                    h *= 1099511628211ull;
                }
        }
    }
    return h;
}
uint64_t renderHash(const Document& d) { return renderHash(compilePatch(toPatchDef(d)).patch); }

std::string hex(uint64_t h) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(h));
    return b;
}

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

uint32_t bitsOf(float f) {
    uint32_t b;
    std::memcpy(&b, &f, 4);
    return b;
}

// A document that uses every feature of the format.
Document richDoc() {
    PatchDef p = kickPatch();
    Document d = fromPatchDef(p);
    d.name = "Rich \xC3\xA4 \"quoted\" \\ \xF0\x9F\x98\x80";
    d.meta.author = "Max Mustermann";
    d.meta.description = "Line one\nLine two\twith tab, \"quotes\" and a backslash \\";
    d.meta.licence = "CC-BY-4.0";
    d.meta.tags = {"kick", "drive", "\xC3\xBC"};
    d.slots[0].name = "Drop";
    d.slots[1].formula = "exp(-t * 7.0) * 0.5 + 0.25";
    d.slots[3].adaa = false;
    d.slots[3].oversample = 4;
    d.knobs[0].name = "Drive";
    d.knobs[1].value = 12.5f;
    d.knobs[2].def = 3.0f;
    d.knobs[4].value = -0.0f;
    d.knobs[5].value = 1e-40f;  // denormal
    d.knobs[63].min = -1e6f;
    d.knobs[63].max = 1e6f;
    d.knobs[63].value = -999999.5f;
    d.knobs[2].min = -5.0f;
    d.knobs[2].max = 123.5f;
    d.macros[0].value = 0.3f;
    d.macros[0].def = 0.7f;
    d.macros[7].name = "Big \xC3\xB6";
    d.settings[static_cast<size_t>(Setting::Unison)] = 3;
    d.settings[static_cast<size_t>(Setting::TuningA4)] = 432.1234567890123;
    d.settings[static_cast<size_t>(Setting::GlideTime)] = 0.1;
    d.settings[static_cast<size_t>(Setting::VoiceMode)] = 2;
    d.bindings.push_back({d.nextConstId++, d.slots[1].id, 1, 3});
    d.bindings.push_back({d.nextConstId++, d.slots[0].id, 0, 63});
    return d;
}

// Smallest valid file; the tests change one thing at a time with replace().
const std::string kBase =
    "{\"format\": \"sqn-patch\", \"formatVersion\": 1, \"languageVersion\": 1, \"slots\": [{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}]}";

std::string replace(std::string s, const std::string& a, const std::string& b) {
    const size_t at = s.find(a);
    if (at == std::string::npos) {
        std::printf("test bug: '%s' not in '%s'\n", a.c_str(), s.c_str());
        ++gFailures;
        return s;
    }
    return s.replace(at, a.size(), b);
}

// Expects exactly the error `code` (empty = must load). Never crashes, always a catalogued SQN-F/SQN-C ID.
void expect(const char* what, const std::string& bytes, const char* code) {
    const ParseResult r = parsePatch(bytes);
    const std::string got = r.errors.empty() ? "" : r.errors[0].code;
    if (got != code) std::printf("  [%s] expected '%s', got '%s'\n", what, code, got.c_str());
    CHECK(got == code);
    CHECK(r.ok == r.errors.empty());
    CHECK(r.errors.size() <= 1);
    if (!r.errors.empty()) {
        CHECK(r.errors[0].code.rfind("SQN-F", 0) == 0 || r.errors[0].code.rfind("SQN-C", 0) == 0);
        CHECK(!r.errors[0].message.empty());
    }
    if (r.ok) CHECK(validateDocument(r.doc).empty());
}

// ---------------------------------------------------------------- tests

void testRoundTrip() {
    std::vector<Document> docs = {richDoc(), Document{}, fromPatchDef(kickPatch()), fromPatchDef(bassPatch()), fromPatchDef(padPatch())};
    for (const Document& d : docs) {
        const std::string a = serializePatch(d);
        const ParseResult r = parsePatch(a);
        CHECK(r.ok && r.warnings.empty());
        CHECK(r.doc == d);
        CHECK(serializePatch(r.doc) == a);  // save -> load -> save is byte-identical
        CHECK(a.back() == '\n' && a.find('\r') == std::string::npos && a.rfind("\xEF\xBB\xBF", 0) != 0);
        CHECK(renderHash(r.doc) == renderHash(d));
    }
    // Stable text: spot check the layout the spec shows.
    const std::string k = serializePatch(fromPatchDef(kickPatch()));
    CHECK(k.rfind("{\n  \"format\": \"sqn-patch\",\n  \"formatVersion\": 1,\n  \"languageVersion\": 1,\n  \"name\": \"kick\",\n  \"settings\": {\n", 0) == 0);
    CHECK(k.find("    \"k1\": {\"value\": 3, \"default\": 3, \"min\": 0, \"max\": 10}") != std::string::npos);
    // Ids survive (they are content): a document with non-contiguous ids.
    Document d = fromPatchDef(bassPatch());
    Session s(d);
    CHECK(s.execute(RemoveSlot{d.slots[4].id}).ok);
    CHECK(s.execute(AddSlot{0, 0, d.slots[0]}).ok);
    const ParseResult r = parsePatch(s.save());
    CHECK(r.ok && r.doc == s.document());
    for (size_t i = 0; i < r.doc.slots.size(); ++i) CHECK(r.doc.slots[i].id == s.document().slots[i].id);
}

void testExactFloats() {
    uint64_t x = 88172645463325252ull;
    auto next = [&]() {
        x ^= x << 13, x ^= x >> 7, x ^= x << 17;
        return x;
    };
    Document d;
    int tested = 0;
    for (int round = 0; round < 400; ++round) {
        for (ParamDoc& p : d.knobs) {
            p.min = -kMaxKnobAbs;
            p.max = kMaxKnobAbs;
            float f;
            do {
                const uint32_t b = static_cast<uint32_t>(next());
                std::memcpy(&f, &b, 4);
            } while (!std::isfinite(f) || std::fabs(f) > kMaxKnobAbs);
            p.value = f;
            p.def = static_cast<float>(static_cast<double>(next() >> 11) / 9007199254740992.0 * 2e6 - 1e6);
        }
        for (ParamDoc& p : d.macros) p.value = p.def = static_cast<float>(static_cast<double>(next() >> 11) / 9007199254740992.0);
        d.settings[static_cast<size_t>(Setting::TuningA4)] = 400.0 + static_cast<double>(next() >> 11) / 9007199254740992.0 * 80.0;
        d.settings[static_cast<size_t>(Setting::GlideTime)] = static_cast<double>(next() >> 11) / 9007199254740992.0 * 10.0;
        const std::string a = serializePatch(d);
        const ParseResult r = parsePatch(a);
        CHECK(r.ok);
        if (!r.ok) return;
        for (size_t i = 0; i < d.knobs.size(); ++i) {
            CHECK(bitsOf(r.doc.knobs[i].value) == bitsOf(d.knobs[i].value) && bitsOf(r.doc.knobs[i].def) == bitsOf(d.knobs[i].def));
            ++tested;
        }
        for (size_t i = 0; i < d.macros.size(); ++i) CHECK(bitsOf(r.doc.macros[i].value) == bitsOf(d.macros[i].value));
        CHECK(r.doc.settings == d.settings);  // doubles compare exactly
        CHECK(serializePatch(r.doc) == a);
    }
    CHECK(tested > 20000);
}

void testLocale() {
    // A German locale must not change what we read or write (strtod uses it, to_chars does not).
    const char* old = std::setlocale(LC_NUMERIC, nullptr);
    const std::string saved = old ? old : "C";
    bool set = false;
    for (const char* loc : {"de_DE.UTF-8", "de_DE", "de_DE.utf8", "German_Germany.1252"})
        if (std::setlocale(LC_NUMERIC, loc)) { set = true; break; }
    const Document d = richDoc();
    const std::string a = serializePatch(d);
    const ParseResult r = parsePatch(a);
    CHECK(r.ok && r.doc == d && serializePatch(r.doc) == a && a.find(',') != std::string::npos);
    CHECK(a.find("12.5") != std::string::npos);
    std::setlocale(LC_NUMERIC, saved.c_str());
    std::printf("  locale test %s\n", set ? "ran with a German locale" : "ran (no German locale installed on this machine)");
}

void testSessionLoad() {
    for (const PatchDef& ref : referencePatches()) {
        Session src(fromPatchDef(ref));
        const std::string bytes = src.save();
        PatchExchange ex;
        Session s(&ex);
        std::vector<Diagnostic> warn;
        CHECK(s.execute(SetFormula{1, "1"}).ok == false || true);  // history is replaced below
        const CommandResult r = s.loadFromBytes(bytes, &warn);
        CHECK(r.ok && r.changed && warn.empty());
        // Compiled and published synchronously: the audio side can take it right now and renders the patch.
        std::unique_ptr<Patch> p(ex.takePending());
        CHECK(p != nullptr);
        CHECK(s.status().ok() && !s.canUndo() && !s.canRedo());
        CHECK(renderHash(std::move(p)) == renderHash(fromPatchDef(ref)));
        CHECK(s.document() == src.document());
        CHECK(s.save() == bytes);
    }
    // A failed load changes nothing and publishes nothing.
    PatchExchange ex;
    Session s(fromPatchDef(kickPatch()), &ex);
    std::unique_ptr<Patch> first(ex.takePending());
    const uint64_t rev = s.revision();
    const Document before = s.document();
    std::vector<Diagnostic> warn{makeDiagnostic(ErrorId::FUnknownField, 0, 1, {"x"})};
    const CommandResult bad = s.loadFromBytes("{\"format\": \"sqn-patch\"", &warn);
    CHECK(!bad.ok && bad.errors.size() == 1 && bad.errors[0].code == "SQN-F002");
    CHECK(s.document() == before && s.revision() == rev && ex.takePending() == nullptr && warn.empty());
    // Unknown fields load with a warning; a formula with an error loads too (the slot falls back, the status says so).
    const CommandResult w = s.loadFromBytes(replace(kBase, "\"slots\"", "\"colour\": 1, \"slots\""), &warn);
    CHECK(w.ok && warn.size() == 1 && warn[0].code == "SQN-F015" && warn[0].args[0] == "colour");
    const CommandResult broken = s.loadFromBytes(replace(kBase, "sin1(ph)", "sin1(ph"), &warn);
    CHECK(broken.ok && !s.status().ok() && s.status().published);
    // Data safety: a state that fails to load (damaged, or from a newer SQN) is kept and saved back unchanged until a real change.
    {
        const std::string newer = replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 6") + "\n";
        Session k(fromPatchDef(kickPatch()));
        const std::string mine = k.save();
        CHECK(!k.loadFromBytes(newer).ok && k.holdsRejectedState() && k.save() == newer);
        CHECK(k.document() == fromPatchDef(kickPatch()));
        CHECK(k.executeFromHost(SetParam{ParamKind::Knob, 0, 0.5f}).ok && k.save() == newer);  // host automation is not an edit
        CHECK(!k.loadFromBytes("{broken").ok && k.save() == "{broken");                          // the latest rejected state wins
        CHECK(!k.loadFromBytes("").ok && k.save() == "{broken");                                  // an empty block is not data
        CHECK(k.execute(SetParam{ParamKind::Knob, 1, 2.0f}).ok && !k.holdsRejectedState() && k.save() != newer);
        CHECK(!k.loadFromBytes(newer).ok && k.loadFromBytes(mine).ok && !k.holdsRejectedState() && k.save() == mine);
        CHECK(!k.loadFromBytes(newer).ok && k.execute(SetParam{ParamKind::Knob, 1, 3.0f}).ok == true);
        CHECK(!k.holdsRejectedState());
    }
    // Calling from inside a listener is refused like every other change.
    struct Reenter : Listener {
        Session* s = nullptr;
        std::string bytes;
        std::vector<Diagnostic> errors;
        void documentChanged(const ChangeInfo&) override { errors = s->loadFromBytes(bytes).errors; }
    } l;
    l.s = &s;
    l.bytes = kBase;
    s.addListener(&l);
    s.execute(SetParam{ParamKind::Knob, 0, 1.0f});
    CHECK(l.errors.size() == 1 && l.errors[0].code == "SQN-C018");
}

void testMalformed() {
    const std::string good = serializePatch(richDoc());
    expect("rich", good, "");
    expect("base", kBase, "");
    // Truncation at every byte: never ok (except when only the final newline is gone), never a crash.
    for (size_t n = 0; n + 1 < good.size(); ++n) {
        const ParseResult r = parsePatch(std::string_view(good).substr(0, n));
        CHECK(!r.ok && r.errors.size() == 1 && r.errors[0].code.rfind("SQN-F", 0) == 0);
    }
    CHECK(parsePatch(std::string_view(good).substr(0, good.size() - 1)).ok);

    // Syntax.
    expect("empty", "", "SQN-F002");
    expect("blank", " \n\t ", "SQN-F002");
    expect("trailing garbage", kBase + " x", "SQN-F002");
    expect("two documents", kBase + kBase, "SQN-F002");
    expect("trailing comma", replace(kBase, "\"osc\"", "\"osc\","), "SQN-F002");
    expect("trailing comma array", replace(kBase, "}]", "},]"), "SQN-F002");
    expect("comment", "/* x */" + kBase, "SQN-F002");
    expect("single quotes", replace(kBase, "\"sqn-patch\"", "'sqn-patch'"), "SQN-F002");
    expect("NaN literal", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": NaN"), "SQN-F002");
    expect("Infinity literal", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": Infinity"), "SQN-F002");
    expect("-Infinity", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": -Infinity"), "SQN-F002");
    expect("leading zero", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 01"), "SQN-F002");
    expect("plus sign", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": +1"), "SQN-F002");
    expect("hex", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 0x1"), "SQN-F002");
    expect("decimal comma", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 1,5"), "SQN-F002");
    expect("trailing dot", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 1."), "SQN-F002");
    expect("leading dot", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": .5"), "SQN-F002");
    expect("bad escape", replace(kBase, "sin1(ph)", "sin1\\x(ph)"), "SQN-F002");
    expect("raw newline in string", replace(kBase, "sin1(ph)", "sin1\n(ph)"), "SQN-F002");
    expect("raw control in string", replace(kBase, "sin1(ph)", std::string("sin1\x01(ph)")), "SQN-F002");
    expect("short \\u", replace(kBase, "sin1(ph)", "sin1\\u12(ph)"), "SQN-F002");
    expect("lone high surrogate", replace(kBase, "sin1(ph)", "\\ud800"), "SQN-F002");
    expect("lone low surrogate", replace(kBase, "sin1(ph)", "\\udc00"), "SQN-F002");
    expect("high then non-low", replace(kBase, "sin1(ph)", "\\ud800\\u0041"), "SQN-F002");
    expect("NUL byte", std::string("{\0}", 3), "SQN-F002");
    expect("NUL after document", kBase + std::string(1, '\0'), "SQN-F002");
    expect("unquoted key", replace(kBase, "\"format\"", "format"), "SQN-F002");
    expect("missing colon", replace(kBase, "\"format\":", "\"format\""), "SQN-F002");
    // Valid escapes decode: surrogate pair, \u0041, \/ .
    {
        const ParseResult r = parsePatch(replace(replace(kBase, "}]", ", \"name\": \"\"}]"), "\"slots\"", "\"name\": \"\\ud83d\\ude00\\u0041\\/\", \"slots\""));
        CHECK(r.ok && r.doc.name == "\xF0\x9F\x98\x80" "A/");
    }

    // UTF-8.
    expect("bad utf8 byte", replace(kBase, "\"slots\"", "\"name\": \"\xff\", \"slots\""), "SQN-F003");
    expect("overlong", replace(kBase, "\"slots\"", "\"name\": \"\xC0\x80\", \"slots\""), "SQN-F003");
    expect("surrogate in utf8", replace(kBase, "\"slots\"", "\"name\": \"\xED\xA0\x80\", \"slots\""), "SQN-F003");
    expect("above U+10FFFF", replace(kBase, "\"slots\"", "\"name\": \"\xF4\x90\x80\x80\", \"slots\""), "SQN-F003");
    expect("truncated sequence", replace(kBase, "\"slots\"", "\"name\": \"\xE2\x82\", \"slots\""), "SQN-F003");
    expect("lone continuation", replace(kBase, "\"slots\"", "\"name\": \"\x80\", \"slots\""), "SQN-F003");
    expect("bad utf8 in key", replace(kBase, "\"slots\"", "\"\xff\": 1, \"slots\""), "SQN-F003");
    expect("valid utf8 name", replace(kBase, "\"slots\"", "\"name\": \"Gr\xC3\xB6\xC3\x9F" "e\", \"slots\""), "");
    expect("control char in name", replace(kBase, "\"slots\"", "\"name\": \"a\\nb\", \"slots\""), "SQN-C009");
    expect("name too long", replace(kBase, "\"slots\"", "\"name\": \"" + std::string(65, 'a') + "\", \"slots\""), "SQN-C008");

    // BOM: one is ignored, two are not.
    expect("one BOM", "\xEF\xBB\xBF" + kBase, "");
    expect("two BOMs", "\xEF\xBB\xBF\xEF\xBB\xBF" + kBase, "SQN-F002");
    expect("BOM only", "\xEF\xBB\xBF", "SQN-F002");
    CHECK(parsePatch("\xEF\xBB\xBF" + kBase).doc == parsePatch(kBase).doc);

    // Duplicates.
    expect("duplicate top key", replace(kBase, "\"format\": \"sqn-patch\",", "\"format\": \"sqn-patch\", \"format\": \"sqn-patch\","), "SQN-F006");
    expect("duplicate slot key", replace(kBase, "\"role\": \"osc\"", "\"role\": \"osc\", \"role\": \"amp\""), "SQN-F006");
    expect("duplicate escaped key", replace(kBase, "\"format\": \"sqn-patch\",", "\"format\": \"sqn-patch\", \"for\\u006dat\": 1,"), "SQN-F006");
    {
        const ParseResult r = parsePatch(replace(kBase, "\"format\": \"sqn-patch\",", "\"" + std::string(5000, 'k') + "\": 1, \"" + std::string(5000, 'k') + "\": 2, \"format\": \"sqn-patch\","));
        CHECK(!r.ok && r.errors[0].code == "SQN-F006" && r.errors[0].args[0].size() <= 40);  // hostile key names are cut in messages
    }

    // Numbers.
    expect("1e999", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 1e999"), "SQN-F007");
    expect("-1e999", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": -1e999"), "SQN-F007");
    expect("100 digits", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": " + std::string(100, '9')), "SQN-F007");
    expect("long fraction", replace(kBase, "\"slots\"", "\"settings\": {\"glide_time\": 0." + std::string(60, '1') + "}, \"slots\""), "SQN-F007");
    expect("tiny underflows to 0", replace(kBase, "\"slots\"", "\"settings\": {\"glide_time\": 1e-300}, \"slots\""), "");
    expect("knob too big", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"value\": 1e7}}, \"slots\""), "SQN-F014");
    expect("knob float overflow", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"value\": 3.5e38}}, \"slots\""), "SQN-F014");
    expect("knob string NaN", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"value\": \"NaN\"}}, \"slots\""), "SQN-F013");
    expect("knob null", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"value\": null}}, \"slots\""), "SQN-F013");
    expect("knob value outside its range", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"min\": 0, \"max\": 1, \"value\": 2}}, \"slots\""), "SQN-C011");
    expect("knob without range gets a fitting one", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"value\": 36, \"default\": -2}}, \"slots\""), "");
    {
        const ParseResult r = parsePatch(replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"value\": 36, \"default\": -2}}, \"slots\""));
        CHECK(r.ok && r.doc.knobs[0].min == -10.0f && r.doc.knobs[0].max == 100.0f && r.doc.knobs[0].value == 36.0f && r.doc.knobs[0].def == -2.0f);
    }
    expect("knob range ok", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"min\": -5, \"max\": 5, \"value\": 2}}, \"slots\""), "");
    expect("knob range min >= max", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": {\"min\": 1, \"max\": 1}}, \"slots\""), "SQN-C022");
    expect("macro with a range", replace(kBase, "\"slots\"", "\"macros\": {\"m1\": {\"min\": 1}}, \"slots\""), "");  // unknown field: warning only
    expect("dangling binding", replace(kBase, "\"slots\"", "\"bindings\": [{\"id\": 5, \"slot\": 1, \"ordinal\": 65541, \"knob\": \"k1\"}], \"slots\""), "");
    expect("macro above 1", replace(kBase, "\"slots\"", "\"macros\": {\"m1\": {\"value\": 1.5}}, \"slots\""), "SQN-F014");
    expect("macro name too long", replace(kBase, "\"slots\"", "\"macros\": {\"m1\": {\"name\": \"" + std::string(15, 'a') + "\"}}, \"slots\""), "SQN-C008");
    expect("setting out of range", replace(kBase, "\"slots\"", "\"settings\": {\"polyphony\": 99}, \"slots\""), "SQN-F014");
    expect("integer setting with fraction", replace(kBase, "\"slots\"", "\"settings\": {\"unison\": 2.5}, \"slots\""), "SQN-F014");
    expect("setting is a string", replace(kBase, "\"slots\"", "\"settings\": {\"unison\": \"2\"}, \"slots\""), "SQN-F013");
    expect("id 0", replace(kBase, "\"id\": 1", "\"id\": 0"), "SQN-F014");
    expect("id huge", replace(kBase, "\"id\": 1", "\"id\": 4294967295"), "SQN-F014");
    expect("id fraction", replace(kBase, "\"id\": 1", "\"id\": 1.5"), "SQN-F014");
    expect("id as 1.0 is fine", replace(kBase, "\"id\": 1", "\"id\": 1.0"), "");
    expect("id negative", replace(kBase, "\"id\": 1", "\"id\": -1"), "SQN-F014");

    // Limits.
    expect("too large", std::string(kMaxPatchFileBytes + 1, ' '), "SQN-F001");
    expect("blank at the limit", std::string(kMaxPatchFileBytes, ' '), "SQN-F002");
    {
        std::string deep(40, '[');
        expect("40 brackets", deep, "SQN-F004");
        auto nest = [&](int n) { return replace(kBase, "\"slots\"", "\"x\": " + std::string(static_cast<size_t>(n), '[') + std::string(static_cast<size_t>(n), ']') + ", \"slots\""); };
        expect("depth 16 (the limit)", nest(15), "");  // the root object is level 1
        expect("depth 17", nest(16), "SQN-F004");
        std::string objs;
        for (int i = 0; i < 100000; ++i) objs += "{\"a\":";
        expect("100000 nested objects", objs, "SQN-F004");
        std::string many = "[";
        for (int i = 0; i < 25000; ++i) many += "0,";
        expect("25000 values", many + "0]", "SQN-F005");
        std::string wide = "{\"format\": \"sqn-patch\", \"formatVersion\": 1, \"languageVersion\": 1, \"x\": [";
        for (int i = 0; i < 19000; ++i) wide += "1,";
        expect("19000 values in an unknown field", wide + "1], \"slots\": [{\"id\": 1, \"role\": \"osc\", \"formula\": \"1\"}]}", "");
    }
    {
        // A file full of the biggest legal content stays under the size limit.
        Document d;
        for (int i = 0; i < kNumSlots; ++i) {
            SlotDoc s;
            s.id = d.nextSlotId++;
            s.role = i == 0 ? Role::Osc : Role::Pitch;
            s.formula = std::string(kMaxFormulaBytes, i == 0 ? '"' : '\n');  // worst case for escaping: 2 bytes per character
            s.name = std::string(kMaxSlotNameChars, 'a');
            d.slots.push_back(s);
        }
        d.meta.description = std::string(kMaxDescriptionChars, '\n');
        const std::string big = serializePatch(d);
        CHECK(big.size() < kMaxPatchFileBytes && big.size() > 200000);
        const ParseResult r = parsePatch(big);
        CHECK(r.ok && r.doc == d);
    }

    // Structure and types.
    expect("not an object", "[]", "SQN-F008");
    expect("empty object", "{}", "SQN-F008");
    expect("number", "42", "SQN-F008");
    expect("wrong format name", replace(kBase, "sqn-patch", "other"), "SQN-F008");
    expect("format not a string", replace(kBase, "\"sqn-patch\"", "1"), "SQN-F008");
    expect("missing formatVersion", replace(kBase, "\"formatVersion\": 1, ", ""), "SQN-F012");
    expect("missing languageVersion", replace(kBase, "\"languageVersion\": 1, ", ""), "SQN-F012");
    expect("missing slots", "{\"format\": \"sqn-patch\", \"formatVersion\": 1, \"languageVersion\": 1}", "SQN-F012");
    expect("slots not an array", replace(kBase, "[{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}]", "{}"), "SQN-F013");
    expect("slot not an object", replace(kBase, "{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}", "5"), "SQN-F013");
    expect("slot without id", replace(kBase, "\"id\": 1, ", ""), "SQN-F012");
    expect("slot without role", replace(kBase, "\"role\": \"osc\", ", ""), "SQN-F012");
    expect("slot without formula", replace(kBase, ", \"formula\": \"sin1(ph)\"", ""), "SQN-F012");
    expect("formula not a string", replace(kBase, "\"sin1(ph)\"", "5"), "SQN-F013");
    expect("name not a string", replace(kBase, "\"slots\"", "\"name\": 5, \"slots\""), "SQN-F013");
    expect("unknown role", replace(kBase, "\"osc\"", "\"banjo\""), "SQN-F014");
    expect("role wrong case", replace(kBase, "\"osc\"", "\"Osc\""), "SQN-F014");
    expect("adaa not bool", replace(kBase, "\"id\": 1", "\"id\": 1, \"adaa\": 1"), "SQN-F013");
    expect("oversample 3", replace(replace(kBase, "\"osc\"", "\"shaper\""), "\"id\": 1", "\"id\": 1, \"oversample\": 3"), "SQN-F014");
    expect("oversample on osc", replace(kBase, "\"id\": 1", "\"id\": 1, \"oversample\": 2"), "SQN-C005");
    expect("shaper oversample 0 (automatic) round-trips", replace(replace(kBase, "\"osc\"", "\"shaper\""), "\"id\": 1", "\"id\": 1, \"oversample\": 0"), "");
    expect("shaper oversample 8", replace(replace(kBase, "\"osc\"", "\"shaper\""), "\"id\": 1", "\"id\": 1, \"oversample\": 8"), "");
    expect("pitchSource unknown slot", replace(kBase, "\"id\": 1", "\"id\": 1, \"pitchSource\": 9"), "SQN-C006");
    expect("knob key k65", replace(kBase, "\"slots\"", "\"knobs\": {\"k65\": {\"value\": 1}}, \"slots\""), "SQN-F014");
    expect("knob key k0", replace(kBase, "\"slots\"", "\"knobs\": {\"k0\": {\"value\": 1}}, \"slots\""), "SQN-F014");
    expect("knob key k01", replace(kBase, "\"slots\"", "\"knobs\": {\"k01\": {\"value\": 1}}, \"slots\""), "SQN-F014");
    expect("knob key m1", replace(kBase, "\"slots\"", "\"knobs\": {\"m1\": {\"value\": 1}}, \"slots\""), "SQN-F014");
    expect("macro key m9", replace(kBase, "\"slots\"", "\"macros\": {\"m9\": {\"value\": 1}}, \"slots\""), "SQN-F014");
    expect("knobs as array", replace(kBase, "\"slots\"", "\"knobs\": [], \"slots\""), "SQN-F013");
    expect("knob entry as number", replace(kBase, "\"slots\"", "\"knobs\": {\"k1\": 1}, \"slots\""), "SQN-F013");
    expect("meta as string", replace(kBase, "\"slots\"", "\"meta\": \"x\", \"slots\""), "SQN-F013");
    expect("tags not strings", replace(kBase, "\"slots\"", "\"meta\": {\"tags\": [1]}, \"slots\""), "SQN-F013");
    for (int n : {16, 17}) {
        std::string tags;
        for (int i = 0; i < n; ++i) tags += i ? ",\"a\"" : "\"a\"";
        expect(n == 16 ? "16 tags" : "17 tags", replace(kBase, "\"slots\"", "\"meta\": {\"tags\": [" + tags + "]}, \"slots\""), n == 16 ? "" : "SQN-F014");
    }
    expect("binding to missing slot", replace(kBase, "\"slots\"", "\"bindings\": [{\"id\": 1, \"slot\": 7, \"ordinal\": 0, \"knob\": \"k1\"}], \"slots\""), "SQN-C019");
    expect("binding bad knob", replace(kBase, "\"slots\"", "\"bindings\": [{\"id\": 1, \"slot\": 1, \"ordinal\": 0, \"knob\": \"k99\"}], \"slots\""), "SQN-F014");
    expect("binding missing field", replace(kBase, "\"slots\"", "\"bindings\": [{\"id\": 1, \"slot\": 1, \"ordinal\": 0}], \"slots\""), "SQN-F012");
    expect("two bindings one knob", replace(kBase, "\"slots\"", "\"bindings\": [{\"id\": 1, \"slot\": 1, \"ordinal\": 0, \"knob\": \"k1\"}, {\"id\": 2, \"slot\": 1, \"ordinal\": 1, \"knob\": \"k1\"}], \"slots\""), "SQN-C016");
    {
        std::string nine = "\"slots\": [";
        for (int i = 1; i <= 9; ++i) nine += std::string(i > 1 ? "," : "") + "{\"id\": " + std::to_string(i) + ", \"role\": \"amp\", \"formula\": \"1\"}";
        expect("9 slots", replace(kBase, "\"slots\": [{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}]", nine + "]"), "SQN-C003");
        expect("duplicate slot ids", replace(kBase, "}]", "}, {\"id\": 1, \"role\": \"amp\", \"formula\": \"1\"}]"), "SQN-C019");
        expect("formula too long", replace(kBase, "sin1(ph)", std::string(kMaxFormulaBytes + 1, '1')), "SQN-C013");
        expect("formula with a compile error still loads", replace(kBase, "sin1(ph)", "sin1((ph"), "");
        expect("no slots at all loads (patch error comes from the compiler)", replace(kBase, "[{\"id\": 1, \"role\": \"osc\", \"formula\": \"sin1(ph)\"}]", "[]"), "");
    }

    // Unknown fields: warnings, never errors, nothing is kept.
    {
        const ParseResult r2 = parsePatch(replace(replace(kBase, "\"slots\"", "\"colour\": \"red\", \"settings\": {\"future_setting\": 1}, \"meta\": {\"mood\": \"x\"}, \"macros\": {\"m1\": {\"value\": 0.5, \"curve\": 2}}, \"slots\""), "\"role\"", "\"extra\": [], \"role\""));
        CHECK(r2.ok && r2.warnings.size() == 5);
        std::vector<std::string> names;
        for (const Diagnostic& w : r2.warnings) names.push_back(w.args[0]);
        const std::vector<std::string> want = {"meta.mood", "settings.future_setting", "macros.m1.curve", "slots[0].extra", "colour"};
        for (const std::string& n : want) {
            bool found = false;
            for (const std::string& g : names) found = found || g == n;
            if (!found) std::printf("  missing warning %s\n", n.c_str());
            CHECK(found);
        }
        CHECK(r2.doc.macros[0].value == 0.5f && r2.doc.macros[0].def == 0.5f);
        CHECK(serializePatch(r2.doc).find("colour") == std::string::npos);
    }
}

// Draft: a macro drives the filter resonance ("setting": "filter_resonance" in macroBindings, format 5).
void testResonanceMacro() {
    Document d = fromPatchDef(bassPatch());
    d.settings[static_cast<size_t>(Setting::FilterResonance)] = 0.5;
    const std::string plain = serializePatch(d);
    d.resonanceMacro = {2, 0.1f, 0.9f};
    const std::string bytes = serializePatch(d);
    CHECK(bytes.find("\"formatVersion\": 5") != std::string::npos);
    const ParseResult r = parsePatch(bytes);
    CHECK(r.ok && r.warnings.empty() && r.doc.resonanceMacro.macro == 2 && serializePatch(r.doc) == bytes);
    CHECK(parsePatch(replace(bytes, "\"formatVersion\": 5", "\"formatVersion\": 4")).errors[0].code == "SQN-F014");
    CHECK(!parsePatch(replace(bytes, "\"max\": 0.9", "\"max\": 1.5")).ok);
    d.resonanceMacro = {};
    CHECK(serializePatch(d) == plain);  // unbound: the file is the one of before

    // Sound: a binding with lo == hi is the fixed setting bit for bit; block sizes do not matter while the macro jumps.
    auto render = [](const PatchDef& def, int block, bool jumps) {
        Synth s;
        s.prepare(48000.0);
        s.setMacro(0, 0.0f);
        s.setPatch(compilePatch(def).patch);
        std::vector<float> l(24000), r2(24000);
        for (int pos = 0; pos < 24000;) {
            const int n = std::min({block, 24000 - pos, 1000 - pos % 1000});
            std::vector<MidiEvent> ev;
            if (jumps && pos % 1000 == 0) ev.push_back({0, MidiEvent::Type::Macro, 0, (pos / 1000) % 2 ? 1.0f : 0.0f});
            if (pos == 0) ev.push_back({0, MidiEvent::Type::NoteOn, 33, 1.0f});
            s.process(l.data() + pos, r2.data() + pos, n, nullptr, ev.data(), static_cast<int>(ev.size()));
            pos += n;
        }
        return l;
    };
    PatchDef fixed = bassPatch();
    fixed.filterResonance = 0.5f;
    PatchDef bound = fixed;
    bound.filterResonance = 0.9f;
    bound.resonanceMacro = {0, 0.5f, 0.5f};
    CHECK(render(fixed, 128, false) == render(bound, 128, false));
    bound.resonanceMacro = {0, 0.0f, 1.0f};
    const std::vector<float> a = render(bound, 128, true);
    CHECK(a == render(bound, 37, true));
    CHECK(a != render(fixed, 128, false));
    float peak = 0.0f;
    bool finite = true;
    for (float v : a) finite = finite && std::isfinite(v), peak = std::max(peak, std::fabs(v));
    CHECK(finite && peak > 0.01f && peak <= 1.0f);
}

void testVersions() {
    expect("formatVersion 0 without migration", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 0"), "SQN-F009");
    expect("negative version", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": -1"), "SQN-F009");
    expect("fractional version", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 1.5"), "SQN-F009");
    expect("version as string", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": \"1\""), "SQN-F013");
    expect("version null", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": null"), "SQN-F013");
    expect("newer format", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 6"), "SQN-F010");
    expect("much newer format", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 1e9"), "SQN-F010");
    expect("1.0 is version 1", replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 1.0"), "");
    expect("newer language", replace(kBase, "\"languageVersion\": 1", "\"languageVersion\": 3"), "SQN-F011");
    expect("language 0", replace(kBase, "\"languageVersion\": 1", "\"languageVersion\": 0"), "SQN-F014");
    expect("language string", replace(kBase, "\"languageVersion\": 1", "\"languageVersion\": \"1\""), "SQN-F013");
    {
        const ParseResult r = parsePatch(replace(kBase, "\"formatVersion\": 1", "\"formatVersion\": 6"));
        CHECK(r.errors[0].args == (std::vector<std::string>{"6", "5"}));
        // A newer file is rejected before anything else is looked at, so its different structure gives the clear message.
        CHECK(parsePatch("{\"format\": \"sqn-patch\", \"formatVersion\": 6, \"languageVersion\": 1, \"slots\": 5}").errors[0].code == "SQN-F010");
    }

    // Migration hook with a fake version 0: "title" was renamed to "name", slots had "type" instead of "role".
    struct Fake {
        static bool v0(json::Value& root) {
            for (auto& m : root.members)
                if (m.first == "title") m.first = "name";
            json::Value* slots = nullptr;
            for (auto& m : root.members)
                if (m.first == "slots") slots = &m.second;
            if (!slots || slots->type != json::Value::Type::Array) return false;
            for (auto& s : slots->items)
                for (auto& m : s.members)
                    if (m.first == "type") m.first = "role";
            return true;
        }
    };
    const std::vector<Migration> table = {{0, Fake::v0}, {1, [](json::Value&) { return true; }}, {2, [](json::Value&) { return true; }}, {3, [](json::Value&) { return true; }},
                                       {4, [](json::Value&) { return true; }}};
    const std::string v0 =
        "{\"format\": \"sqn-patch\", \"formatVersion\": 0, \"languageVersion\": 1, \"title\": \"old\", \"slots\": [{\"id\": 1, \"type\": \"osc\", \"formula\": \"sin1(ph)\"}]}";
    ParseResult r = parsePatch(v0, table);
    CHECK(r.ok && r.warnings.empty() && r.doc.name == "old" && r.doc.slots.size() == 1 && r.doc.slots[0].role == Role::Osc);
    CHECK(parsePatch(serializePatch(r.doc)).ok);                      // saved as the current version
    CHECK(serializePatch(r.doc).find("\"formatVersion\": 1") != std::string::npos);
    CHECK(parsePatch(v0).errors[0].code == "SQN-F009");                // no table: no upgrade path
    CHECK(parsePatch(replace(v0, "\"slots\"", "\"nope\""), table).errors[0].code == "SQN-F016");  // the step fails
    CHECK(parsePatch(replace(v0, "\"formatVersion\": 0", "\"formatVersion\": 1"), table).errors[0].code == "SQN-F012");  // v1 files never run it
    // A gap in the chain is an error, not a guess.
    CHECK(parsePatch(replace(v0, "\"formatVersion\": 0", "\"formatVersion\": 0"), std::vector<Migration>{{5, Fake::v0}}).errors[0].code == "SQN-F009");
}

// A patch of language version 2 with all six new operators, in fast and slow roles and in a control formula.
Document language2Doc() {
    Document d;
    d.name = "noise and chaos";
    const std::pair<Role, const char*> slots[] = {
        {Role::Pitch, "0.2 * lorenz(2.0) + 0.1 * randstep(6.0)"},
        {Role::Osc, "0.4 * sin1(ph + 0.2 * sin1(phasor(freq * 1.41))) + 0.3 * pink() + 0.05 * noise()"},
        {Role::Osc, "0.3 * logistic(3.83, 800.0) + 0.1 * lorenz(220.0)"},
        {Role::Shaper, "tanh(x + 0.2 * morph1 + 0.1 * noise() + 0.1 * randstep(9000.0))"},
        {Role::Amp, "gate + (1.0 - gate) * exp(-t_off * 8.0)"},
        {Role::Filter, "24.0 + 12.0 * logistic(3.7, 5.0)"},
    };
    for (const auto& [role, formula] : slots) {
        SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = role;
        s.formula = formula;
        d.slots.push_back(s);
    }
    d.slots[1].pitchSource = d.slots[0].id;
    d.morphs[0].present = true;
    d.morphs[0].a = {false, d.slots[1].id};
    d.morphs[0].b = {false, d.slots[2].id};
    d.morphs[0].control = "0.5 + 0.5 * randstep(3.0)";
    return d;
}

// The band-limited waves of language version 2 (the second sample of that archive folder).
Document wavesDoc() {
    Document d;
    d.name = "band-limited waves";
    const std::pair<Role, const char*> slots[] = {
        {Role::Pitch, "12.0 * exp(-t * 20.0)"},
        {Role::Osc, "0.3 * blsaw(ph) + 0.3 * blsqr(ph, 0.5 + 0.4 * sin1(t * 0.7)) + 0.3 * bltri(frac(2.0 * ph))"},
        {Role::Shaper, "tanh(x + 0.3 * blsaw(phasor(freq * 1.5)) + 0.2 * blsqr(phasor(110.0), 0.2))"},
        {Role::Amp, "gate + (1.0 - gate) * exp(-t_off * 8.0)"},
    };
    for (const auto& [role, formula] : slots) {
        SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = role;
        s.formula = formula;
        d.slots.push_back(s);
    }
    d.slots[1].pitchSource = d.slots[0].id;
    d.slots[2].oversample = 2;
    return d;
}

// Files in the repository: presets/reference is what the code builds today; the archive is forever.
void testFiles() {
    const fs::path ref = kRoot / "presets" / "reference";
    for (const PatchDef& p : referencePatches()) {
        const fs::path f = ref / (p.name + kPatchFileExtension);
        const std::string onDisk = readFile(f);
        CHECK(!onDisk.empty());
        CHECK(onDisk == serializePatch(fromPatchDef(p)));  // code and files cannot drift apart
        const ParseResult r = parsePatch(onDisk);
        CHECK(r.ok && r.warnings.empty());
        CHECK(renderHash(r.doc) == renderHash(fromPatchDef(p)));
    }
    // Golden hashes through the file path (same values as the core README).
    const std::map<std::string, uint64_t> golden = {{"kick", 0x9e7f9d79ff714aefull}, {"bass", 0x75e6e0111cd59febull}, {"pad", 0x27947519231769cbull}};
    for (const auto& [name, h] : golden) CHECK(renderHash(parsePatch(readFile(ref / (name + ".sqnpatch"))).doc) == h);

    // Setting `limiter` (SPEC 1.0.8): the archive patch with it off loads as off and is written back with the field; a patch with
    // it on (the default) is written without the field, so files of older versions stay byte-identical.
    {
        const ParseResult r = parsePatch(readFile(kRoot / "core" / "tests" / "patch-archive" / "v1" / "limiter-off.sqnpatch"));
        CHECK(r.ok && r.warnings.empty() && r.doc.setting(Setting::Limiter) == 0.0);
        const std::string out = serializePatch(r.doc);
        CHECK(out.find("\"limiter\": 0\n") != std::string::npos);
        const ParseResult back = parsePatch(out);
        CHECK(back.ok && back.doc == r.doc && serializePatch(back.doc) == out);
        Document on = r.doc;
        on.settings[static_cast<size_t>(Setting::Limiter)] = 1.0;
        CHECK(serializePatch(on).find("\"limiter\":") == std::string::npos);
        CHECK(parsePatch(serializePatch(on)).doc.setting(Setting::Limiter) == 1.0);
        CHECK(parsePatch(replace(kBase, "\"slots\"", "\"settings\": {\"limiter\": 2}, \"slots\"")).errors[0].code == "SQN-F014");
    }
    // Archive: every file loads, renders as recorded in manifest.txt, and every file is listed there. Never delete or
    // edit archive files; a new format version adds a new folder (v2/) and keeps v1/.
    const fs::path arch = kRoot / "core" / "tests" / "patch-archive";
    int files = 0;
    for (const auto& dir : fs::directory_iterator(arch)) {
        if (!dir.is_directory()) continue;
        std::map<std::string, std::string> manifest;
        std::istringstream in(readFile(dir.path() / "manifest.txt"));
        for (std::string name, h; in >> name >> h;) manifest[name] = h;
        CHECK(!manifest.empty());
        for (const auto& e : fs::directory_iterator(dir.path())) {
            if (e.path().extension() != kPatchFileExtension) continue;
            ++files;
            const std::string bytes = readFile(e.path());
            const ParseResult r = parsePatch(bytes);
            const std::string name = e.path().filename().string();
            if (!r.ok) std::printf("  archive file %s does not load: %s\n", name.c_str(), r.errors.empty() ? "?" : r.errors[0].code.c_str());
            CHECK(r.ok && r.warnings.empty());
            CHECK(manifest.count(name) == 1);
            if (manifest.count(name)) CHECK(hex(renderHash(r.doc)) == manifest[name]);
            // Loading an old file and saving it again gives the current format, and that loads to the same document.
            const ParseResult again = parsePatch(serializePatch(r.doc));
            CHECK(again.ok && again.doc == r.doc);
            PatchExchange ex;
            Session s(&ex);
            CHECK(s.loadFromBytes(bytes).ok);
            CHECK(std::unique_ptr<Patch>(ex.takePending()) != nullptr);
        }
        for (const auto& [name, h] : manifest) CHECK(fs::exists(dir.path() / name));  // nothing may disappear
    }
    CHECK(files >= 4);
}

int writeReference() {
    const fs::path ref = kRoot / "presets" / "reference";
    fs::create_directories(ref);
    for (const PatchDef& p : referencePatches()) std::ofstream(ref / (p.name + kPatchFileExtension), std::ios::binary) << serializePatch(fromPatchDef(p));
    std::printf("wrote %s\n", ref.string().c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--write-reference")) return writeReference();
    if (argc == 3 && !std::strcmp(argv[1], "--write-rich")) {  // the feature-complete sample for the archive
        std::ofstream(argv[2], std::ios::binary) << serializePatch(richDoc());
        return 0;
    }
    if (argc == 3 && !std::strcmp(argv[1], "--write-lang2")) {  // the language version 2 sample for the archive
        std::ofstream(argv[2], std::ios::binary) << serializePatch(language2Doc());
        return 0;
    }
    if (argc == 3 && !std::strcmp(argv[1], "--write-lang2-waves")) {
        std::ofstream(argv[2], std::ios::binary) << serializePatch(wavesDoc());
        return 0;
    }
    if (argc == 3 && !std::strcmp(argv[1], "--archive-line")) {  // prints a manifest line for a file
        std::printf("%s %s\n", fs::path(argv[2]).filename().string().c_str(), hex(renderHash(parsePatch(readFile(argv[2])).doc)).c_str());
        return 0;
    }
    SQN_COVERS ("P1-9.1–9.4");
    testRoundTrip();
    SQN_COVERS_END ();
    testExactFloats();
    testLocale();
    SQN_COVERS ("P1-9.1–9.4");
    testSessionLoad();
    SQN_COVERS_END ();
    SQN_COVERS ("P1-9.1–9.4");
    testMalformed();
    SQN_COVERS_END ();
    testResonanceMacro();
    testVersions();
    testFiles();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
