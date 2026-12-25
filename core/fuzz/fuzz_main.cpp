// Deterministic, seeded fuzz run (ctest target sqn_fuzz_run). Same seed = same inputs on every machine.
// Usage: sqn_fuzz_run [--seed N] [--scale PERCENT]   (scale 100 = the CI budget; sanitizer builds use less)
#include <cstdlib>
#include <cstring>
#include <string>

#include "fuzz_common.h"
#include "sqn/dice.h"
#include "sqn/patch_file.h"
#include "sqn/patches.h"

using namespace sqn;
using namespace sqn::fuzz;

namespace {

CompileOptions optionsFor(Rng& r, int slotIndex, Role role) {
    CompileOptions o;
    o.slotIndex = slotIndex;
    o.allowPhase = role == Role::Osc;
    o.allowX = role == Role::Shaper;
    o.xSource = o.allowX ? static_cast<int>(r.below(static_cast<uint32_t>(slotIndex + 1))) - 1 : -1;
    o.adaa = role == Role::Shaper && r.chance(50);
    return o;
}

std::vector<std::string> seedFormulas() {
    std::vector<std::string> seeds;
    for (const ErrorInfo& e : kErrorCatalog)
        if (e.exampleFormula) seeds.push_back(e.exampleFormula);
    for (const PatchDef& p : referencePatches())
        for (const SlotDef& s : p.slots) seeds.push_back(s.formula);
    seeds.push_back("integ(1) + delay(sin(tau * ph), 0.01) + smooth(k1, 0.1) + hold(k2, gate)");
    seeds.push_back("select(t < 1, tanh(x), clamp(x, -1, 1))");
    return seeds;
}

// Inputs at and around the limits, very long and very deep.
void limitCases(Report& rep, Stats& st, Rng& r, RuntimeBuffers& buf) {
    CompileOptions o;
    const std::string kinds[] = {"(", ")", "-", "+", "sin(", "^", "!", ",", "1", " ", "t+", "(1+", "integ(", "k1*", "1e", "."};
    for (const std::string& unit : kinds) {
        for (size_t n : {size_t(1), size_t(31), size_t(32), size_t(33), size_t(255), size_t(256), size_t(257), size_t(2047), size_t(4095), size_t(4096), size_t(4097), size_t(100000), size_t(1500000)}) {
            std::string s;
            while (s.size() < n) s += unit;
            s.resize(n);
            checkFormula(rep, st, r, buf, s, o);
            if (unit.size() > 1) {  // also a well-formed closing for the openers
                std::string t = s;
                t += "t";
                for (size_t i = 0; i < n / unit.size() && t.size() < 6000; ++i) t += ")";
                checkFormula(rep, st, r, buf, t, o);
            }
        }
    }
    // Exactly the limits of the language.
    std::string nest(32, '('), nest33(33, '(');
    checkFormula(rep, st, r, buf, nest + "t" + std::string(32, ')'), o);
    checkFormula(rep, st, r, buf, nest33 + "t" + std::string(33, ')'), o);
    for (int count : {15, 16, 17}) {
        std::string f = "integ(t)";
        for (int i = 1; i < count; ++i) f += " + integ(t)";
        checkFormula(rep, st, r, buf, f, o);
    }
    checkFormula(rep, st, r, buf, std::string(4096, '1'), o);
    checkFormula(rep, st, r, buf, std::string(4097, '1'), o);
    checkFormula(rep, st, r, buf, std::string(4096, '\0'), o);
    checkFormula(rep, st, r, buf, std::string("\0", 1), o);
    checkFormula(rep, st, r, buf, "", o);
    checkFormula(rep, st, r, buf, std::string(5000, ' '), o);
    checkFormula(rep, st, r, buf, "\xff\xfe\xfd", o);
    checkFormula(rep, st, r, buf, "t\r\n\t + \x01", o);
    // Numbers at the edges.
    for (const char* num : {"3e38", "3.4e38", "1e39", "1e-46", "1e-400", "0e0", "1e", "1e+", "9999999999999999999999999999999999999999", "0.", "00", "1..2", "1.2.3", "5e-324"})
        checkFormula(rep, st, r, buf, num, o);
}

// Writes the seed corpus for the libFuzzer harness (formula files and patch files, format: see fuzz_libfuzzer.cpp).
int writeCorpus(const std::string& dir) {
    int n = 0;
    auto write = [&](const std::string& bytes) {
        char name[32];
        std::snprintf(name, sizeof name, "/seed_%03d", n++);
        if (FILE* f = std::fopen((dir + name).c_str(), "wb")) {
            std::fwrite(bytes.data(), 1, bytes.size(), f);
            std::fclose(f);
        }
    };
    {  // the dice fields
        Document d = fromPatchDef(referencePatches().front());
        d.dice = {true, 1, DiceType::Bass, 12345, DiceMode::New, 50, 30};
        d.locks = {{d.slots.front().id}, {0, 63}};
        write(std::string(1, static_cast<char>(0xC0)) + serializePatch(d));
    }
    for (const std::string& s : seedFormulas()) write(std::string(1, static_cast<char>(7 << 3)) + s);  // Osc, slot 8
    for (const PatchDef& p : referencePatches()) {
        std::string bytes(1, static_cast<char>(0x80));
        for (const SlotDef& d : p.slots) {
            const int b = static_cast<int>(d.role) | ((d.pitchSource + 1) << 3) | (d.oversample == 2 ? 1 << 6 : 0);
            bytes += static_cast<char>(b) + d.formula + "\n";
        }
        write(bytes);
    }
    // Patch files (mode 3): the reference patches and a few hand-made odd ones.
    for (const PatchDef& p : referencePatches()) write(std::string(1, static_cast<char>(0xC0)) + serializePatch(fromPatchDef(p)));
    {  // format 2: two morph nodes (one with a control formula, one parameter morph) and a pad with corners
        PatchDef m;
        m.slots = {{Role::Osc, "sin1(ph) * k1", -1}, {Role::Osc, "sin1(ph) * k2", -1}, {Role::Osc, "morph1 * 0.5 + xy * 0.5", -1}};
        m.morphs[0].present = true;
        m.morphs[0].a = {false, 0};
        m.morphs[0].b = {false, 1};
        m.morphs[0].method = NodeMethod::Params;
        m.morphs[0].control = "0.5 + 0.5 * sin1(t)";
        m.morphs[1] = m.morphs[0];
        m.morphs[1].method = NodeMethod::Crossfade;
        m.morphs[1].control.clear();
        m.xy.corners = true;
        m.xy.corner = {NodeRef{false, 0}, NodeRef{false, 1}, NodeRef{false, 0}, NodeRef{false, 1}};
        m.xy.x = 0.25f;
        write(std::string(1, static_cast<char>(0xC0)) + serializePatch(fromPatchDef(m)));
    }
    for (const char* odd : {"{\"format\":\"sqn-patch\",\"formatVersion\":1,\"languageVersion\":1,\"slots\":[{\"id\":1,\"role\":\"osc\",\"formula\":\"sin1(ph)\"}],\"x\":1}",
                            "{\"format\":\"sqn-patch\",\"formatVersion\":1,\"languageVersion\":1,\"slots\":[],\"knobs\":{\"k1\":{\"value\":1e7}}}",
                            "{\"format\":\"sqn-patch\",\"formatVersion\":2,\"languageVersion\":1,\"slots\":[]}",
                            "[[[[[[[[[[[[[[[[[[[[[", "{\"a\":1,\"a\":2}", "\xEF\xBB\xBF{\"name\":\"\\ud83d\\ude00\"}"})
        write(std::string(1, static_cast<char>(0xC0)) + odd);
    // Event mode (patch mode with config bit 0 set): the same reference patches, played with random events. Written last so the
    // numbers of the older seeds stay the same.
    for (const PatchDef& p : referencePatches()) {
        std::string bytes(1, static_cast<char>(0x81));
        for (const SlotDef& d : p.slots) {
            const int b = static_cast<int>(d.role) | ((d.pitchSource + 1) << 3) | (d.oversample == 2 ? 1 << 6 : 0);
            bytes += static_cast<char>(b) + d.formula + "\n";
        }
        write(bytes);
    }
    // Block files (mode 3 with config bit 0 set). Also written after the older seeds.
    for (const std::string& id : builtinBlockIds()) write(std::string(1, static_cast<char>(0xC1)) + builtinBlockFile(id));
    std::printf("wrote %d seeds\n", n);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    uint64_t seed = 1;
    int scale = 100;
    if (argc == 3 && !std::strcmp(argv[1], "--write-corpus")) return writeCorpus(argv[2]);
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--seed")) seed = std::strtoull(argv[i + 1], nullptr, 10);
        else if (!std::strcmp(argv[i], "--scale")) scale = std::atoi(argv[i + 1]);
    }
    auto budget = [&](int n) { return std::max(1, n * scale / 100); };

    Report rep;
    Stats st;
    Rng r(seed);
    Gen gen(r);
    RuntimeBuffers buf;
    const std::vector<std::string> seeds = seedFormulas();

    std::printf("fuzz seed %llu, scale %d%%\n", static_cast<unsigned long long>(seed), scale);

    limitCases(rep, st, r, buf);
    std::printf("  limit cases: %llu compiled, %llu accepted\n", static_cast<unsigned long long>(st.compiled), static_cast<unsigned long long>(st.accepted));

    // 1. Random formulas from the grammar: all functions, inputs, stateful operators, roles; both executors compared.
    const uint64_t before1 = st.accepted;
    for (int i = 0, n = budget(100000); i < n; ++i) {
        const Role role = randomRole(r);
        const int slot = static_cast<int>(r.below(8));
        GenOptions go;
        go.slotIndex = slot;
        go.errors = r.chance(15);
        go.allowPh = role == Role::Osc;
        go.allowX = role == Role::Shaper;
        go.maxDepth = 1 + static_cast<int>(r.below(12));
        checkFormula(rep, st, r, buf, gen.formula(go), optionsFor(r, slot, role));
    }
    std::printf("  grammar: %llu accepted formulas executed\n", static_cast<unsigned long long>(st.accepted - before1));

    // 2. Byte-level mutations of valid formulas (compile only: most are broken, the point is the error path).
    for (int i = 0, n = budget(200000); i < n; ++i) {
        std::string base = r.chance(60) ? seeds[r.below(static_cast<uint32_t>(seeds.size()))] : gen.formula(GenOptions{});
        const Role role = randomRole(r);
        checkFormula(rep, st, r, buf, mutate(r, base, seeds), optionsFor(r, static_cast<int>(r.below(8)), role), r.chance(20));
    }
    // 3. Pure garbage bytes.
    for (int i = 0, n = budget(60000); i < n; ++i) {
        std::string s(r.below(r.chance(90) ? 40 : 600), '\0');
        for (char& c : s) c = static_cast<char>(r.chance(70) ? static_cast<uint32_t>("()+-*/%^<>=!,. 0123456789tkms_x"[r.below(31)]) : r.below(256));
        checkFormula(rep, st, r, buf, s, CompileOptions{}, false);
    }

    // 4. Whole patches: compile, play random notes, NaN/inf at the output, independence from the block split.
    for (int i = 0, n = budget(1500); i < n; ++i) checkPatch(rep, st, r, randomPatch(r, gen, r.chance(25)), true);
    // 5. The reference patches with random knobs and weird notes.
    for (const PatchDef& ref : referencePatches())
        for (int i = 0, n = budget(10); i < n; ++i) {
            PatchDef p = ref;
            for (float& k : p.knobs) k = static_cast<float>((r.unit() - 0.5) * 200.0);
            checkPatch(rep, st, r, p, true);
        }

    // 5b. Voice modes and events: random note on/off, mode switches, bend, host info, block sizes, setters, patch swaps.
    {
        const std::vector<PatchDef> refs = referencePatches();
        for (int i = 0, n = budget(250); i < n; ++i) {
            std::vector<PatchDef> defs;
            defs.push_back(i % 3 == 0 ? refs[r.below(static_cast<uint32_t>(refs.size()))] : randomPatch(r, gen, false));
            for (uint32_t k = r.below(3); k > 0; --k) defs.push_back(randomPatch(r, gen, false));
            checkEvents(rep, st, r, defs);
        }
        std::printf("  events: %llu scripts played twice\n", static_cast<unsigned long long>(st.eventRuns));
    }

    // 6. Patch files (untrusted bytes from files, MCP and host state).
    {
        std::vector<std::string> files;
        for (const PatchDef& p : referencePatches()) files.push_back(serializePatch(fromPatchDef(p)));
        for (int i = 0; i < 20; ++i) {
            Document d = randomDocument(r, gen);
            if (validateDocument(d).empty()) files.push_back(serializePatch(d));
        }
        {  // format 4: a patch whose formulas call blocks, so that the mutations also hit the copies and the calls
            Document d = fromPatchDef(referencePatches().front());
            for (const std::string& id : builtinBlockIds()) d.blocks.push_back(BlockLibrary::builtin().get(id)->copy());
            std::sort(d.blocks.begin(), d.blocks.end(), [](const BlockCopy& a, const BlockCopy& b) { return a.id < b.id; });
            d.slots[0].formula = "waterdrop(k2)";
            d.slots[1].formula = "heartbeat(1.25, 0.035) * gate";
            d.slots[3].formula = "softclip(x, k1)";
            files.push_back(serializePatch(d));
            // A copy with random calls: the file says language 2, and the same patch claiming 1.
            BlockCopy noisy;
            noisy.id = "hiss";
            noisy.params = {"rate"};
            noisy.formula = "noise() * 0.5 + randstep(rate) + lorenz(rate)";
            noisy.maxFrequencyHz = 2000;
            d.blocks.push_back(noisy);
            std::sort(d.blocks.begin(), d.blocks.end(), [](const BlockCopy& a, const BlockCopy& b) { return a.id < b.id; });
            d.slots[2].formula = "hiss(200) + hiss(300)";
            std::string bytes = serializePatch(d);
            files.push_back(bytes);
            const size_t at = bytes.find("\"languageVersion\": 2");
            if (at == std::string::npos) fail(rep, "noisy block patch is not language version 2", bytes);
            else files.push_back(bytes.replace(at, 20, "\"languageVersion\": 1"));
        }
        // 6a. Structured: random valid documents survive save -> load -> save and load into a session.
        for (int i = 0, n = budget(3000); i < n; ++i) {
            Document d = randomDocument(r, gen);
            if (!validateDocument(d).empty()) continue;
            ++st.roundTrips;
            const std::string bytes = serializePatch(d);
            checkPatchFile(rep, st, r, bytes, i % 50 == 0);
            const ParseResult back = parsePatch(bytes);
            if (!back.ok || !(back.doc == d)) fail(rep, "random document does not survive save -> load", bytes);
        }
        // 6b. Every truncation of the reference files, and every single-byte deletion of the shortest.
        for (const std::string& f : files)
            for (size_t n = 0; n < f.size(); n += 1 + f.size() / 600) checkPatchFile(rep, st, r, f.substr(0, n), false);
        for (size_t at = 0; at < files[0].size(); ++at) {
            std::string g = files[0];
            g.erase(at, 1);
            checkPatchFile(rep, st, r, g, false);
        }
        // 6c. Byte-level mutations (flip, insert, delete, duplicate, truncate, splice) of valid files.
        for (int i = 0, n = budget(60000); i < n; ++i) checkPatchFile(rep, st, r, mutate(r, files[r.below(static_cast<uint32_t>(files.size()))], files), r.chance(1));
        // 6d. Limits: size, depth, value count, long strings and numbers, BOMs, NUL.
        checkPatchFile(rep, st, r, std::string((1u << 20), ' '), false);
        checkPatchFile(rep, st, r, std::string((1u << 20) + 1, ' '), false);
        checkPatchFile(rep, st, r, std::string(1u << 20, '['), false);
        checkPatchFile(rep, st, r, std::string(300000, '{'), false);
        std::string objs, nums = "[";
        for (int i = 0; i < 150000; ++i) objs += "{\"a\":", nums += "1,";
        checkPatchFile(rep, st, r, objs, false);
        checkPatchFile(rep, st, r, nums + "1]", false);
        checkPatchFile(rep, st, r, "{\"format\":\"sqn-patch\",\"formatVersion\":1,\"languageVersion\":1,\"slots\":[],\"name\":\"" + std::string(900000, 'a') + "\"}", false);
        checkPatchFile(rep, st, r, "{\"format\":\"sqn-patch\",\"formatVersion\":" + std::string(900000, '9') + "}", false);
        checkPatchFile(rep, st, r, std::string("\0\0\0", 3), false);
        checkPatchFile(rep, st, r, "\xEF\xBB\xBF\xEF\xBB\xBF", false);
        // 6e. Garbage made of JSON characters.
        for (int i = 0, n = budget(60000); i < n; ++i) {
            std::string g(r.below(r.chance(90) ? 60 : 800), '\0');
            static const char kJson[] = "{}[]\":,.-+eE0123456789truefalsnl\\ u";
            for (char& c : g) c = static_cast<char>(r.chance(75) ? static_cast<uint32_t>(kJson[r.below(sizeof kJson - 1)]) : r.below(256));
            checkPatchFile(rep, st, r, g, false);
        }
    }
    // 6f. The dice on any valid document (hand-built formulas, odd locks, a `dice` field of anything): it must not crash,
    // and every result must be a valid document that survives save -> load.
    {
        const std::atomic<uint64_t> job{0};
        uint64_t thrown = 0, refused = 0;
        for (int i = 0, n = budget(1500); i < n; ++i) {
            Document d = randomDocument(r, gen);
            if (i % 2) {  // and on top of a throw, so that recipe formulas meet random locks
                DiceRequest first;
                first.type = static_cast<DiceType>(1 + r.below(kDiceTypeCount));
                first.seed = r.next();
                const DiceResult made = roll(Document{}, first, job);
                if (made.ok) {
                    DiceLocks l = d.locks;
                    d = made.doc;
                    for (uint32_t id : l.slots)
                        if (d.slotIndex(id) >= 0) d.locks.slots.push_back(id);
                    d.locks.knobs = l.knobs;
                }
            }
            if (!validateDocument(d).empty()) continue;
            DiceRequest q;
            q.type = static_cast<DiceType>(1 + r.below(kDiceTypeCount));
            q.mode = r.chance(50) ? DiceMode::New : DiceMode::Mutate;
            q.seed = r.next();
            q.strength = static_cast<int>(r.below(101));
            const DiceResult res = roll(d, q, job);
            if (!res.ok) {
                ++refused;
                if (res.error.code.rfind("SQN-D", 0) != 0) fail(rep, "dice: refused without a dice error", serializePatch(d));
                continue;
            }
            ++thrown;
            if (!validateDocument(res.doc).empty()) fail(rep, "dice: invalid result", serializePatch(d));
            checkPatchFile(rep, st, r, serializePatch(res.doc), false);
        }
        std::printf("  dice: %llu throws, %llu refused\n", static_cast<unsigned long long>(thrown), static_cast<unsigned long long>(refused));
    }
    std::printf("  patch files: %llu loaded or rejected, %llu accepted, %llu random documents round-tripped\n", static_cast<unsigned long long>(st.files),
                static_cast<unsigned long long>(st.filesOk), static_cast<unsigned long long>(st.roundTrips));

    // 7. Block files (untrusted: the user folder) and inserting them.
    {
        std::vector<std::string> files;
        for (const std::string& id : builtinBlockIds()) files.push_back(builtinBlockFile(id));
        for (const std::string& id : builtinBlockIds()) {  // and under another id (a built-in one wins otherwise)
            std::string own = builtinBlockFile(id);
            for (const std::string& old : {"\"id\": \"" + id + "\"", id + "("})
                for (size_t at = 0; (at = own.find(old, at)) != std::string::npos; at += old.size() + 2) own.insert(at + old.find(id), "my");
            files.push_back(own);
        }
        for (const std::string& f : files) checkBlockFile(rep, st, r, f, true);
        for (const std::string& f : files)
            for (size_t n = 0; n < f.size(); n += 1 + f.size() / 100) checkBlockFile(rep, st, r, f.substr(0, n), false);
        for (int i = 0, n = budget(6000); i < n; ++i)
            checkBlockFile(rep, st, r, mutate(r, files[r.below(static_cast<uint32_t>(files.size()))], files), r.chance(1));
        // Whole random formulas as the block formula and as the insert text.
        for (int i = 0, n = budget(1500); i < n; ++i) {
            std::string f = files[builtinBlockIds().size()];  // the renamed heartbeat: a formula and an "amp" insert
            GenOptions go;
            go.maxDepth = 1 + static_cast<int>(r.below(8));
            std::string body = gen.formula(go);
            if (r.chance(50)) body = "rate * width + " + body;
            const bool formula = r.chance(60);
            const std::string key = formula ? "\"formula\": \"" : "\"amp\": \"";
            const size_t at = f.find(key);
            if (at == std::string::npos) {
                fail(rep, "block seed lost its shape", f);
                break;
            }
            const size_t from = at + key.size(), to = f.find('"', from);
            f.replace(from, to - from, formula ? body : "myheartbeat({rate}, {width}) * " + body);
            checkBlockFile(rep, st, r, f, false);
        }
    }
    std::printf("  block files: %llu loaded or rejected, %llu offered, %llu inserted\n", static_cast<unsigned long long>(st.blocks),
                static_cast<unsigned long long>(st.blocksOk), static_cast<unsigned long long>(st.inserted));

    std::printf("  formulas: %llu compiled, %llu accepted, %llu rejected, %llu executor runs\n", static_cast<unsigned long long>(st.compiled),
                static_cast<unsigned long long>(st.accepted), static_cast<unsigned long long>(st.rejected), static_cast<unsigned long long>(st.executed));
    std::printf("  patches: %llu tried, %llu valid, %llu rendered\n", static_cast<unsigned long long>(st.patches), static_cast<unsigned long long>(st.patchesOk),
                static_cast<unsigned long long>(st.rendered));
    std::printf("  slowest formula: %.1f ms (%s)\n", st.slowestMs, escape(st.slowest).c_str());
    std::printf("%d failures\n", rep.failures);
    return rep.failures == 0 ? 0 : 1;
}
