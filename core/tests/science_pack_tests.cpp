// The science pack content (docs/PLAN-phase3.md, package 5): every block file (blocks/ and the unheard candidates in
// blocks/draft/) and every whole sound (presets/templates/ and .../draft/) loads without a message, sounds, has tooltips in
// both languages, a reference render and a help page (gate criterion 3); knob extremes; cost; and the sounds approved by ear
// (presets/science-draft) render bit-identical as whole sounds and, where one formula became a block, with that block call.
//
// --approve DIR: writes the reference renders of the draft blocks and the whole sounds (the built-in blocks: sqn_render).
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "level_target.h"
#include "render_lib.h"
#include "sqn/blocks.h"
#include "sqn/session.h"

#define SQN_ROWCOVER_NAME "sqn_science_pack_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {
using namespace sqn;
namespace fs = std::filesystem;
const fs::path kRoot = SQN_REPO_ROOT;

int gChecks = 0, gFailures = 0;
#define CHECK_AT(cond, what)                                                          \
    do {                                                                              \
        ++gChecks;                                                                    \
        if (!(cond)) {                                                                \
            ++gFailures;                                                              \
            std::printf("FAIL %s:%d  %s  [%s]\n", __FILE__, __LINE__, #cond, std::string(what).c_str()); \
        }                                                                             \
    } while (0)

std::string readFile(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<fs::path> filesIn(const fs::path& dir, const char* extension) {
    std::vector<fs::path> out;
    if (fs::exists(dir))
        for (const auto& e : fs::directory_iterator(dir))
            if (e.path().extension() == extension) out.push_back(e.path());
    std::sort(out.begin(), out.end());
    return out;
}

struct BlockFile {
    BlockDef def;
    bool draft = false;
};
std::vector<BlockFile> blockFiles() {
    std::vector<BlockFile> out;
    std::set<std::string> ids;
    for (const bool draft : {false, true})
        for (const fs::path& p : filesIn(draft ? kRoot / "blocks" / "draft" : kRoot / "blocks", kBlockFileExtension)) {
            const BlockParse b = parseBlock(readFile(p), p.filename().string());
            for (const Diagnostic& d : b.diagnostics) std::printf("  %s\n", d.message.c_str());
            CHECK_AT(b.offered && b.diagnostics.empty(), p.string());
            CHECK_AT(b.def.id == p.stem().string() && ids.insert(b.def.id).second, p.string());
            if (b.offered) out.push_back({b.def, draft});
        }
    return out;
}

const std::vector<std::string> kWholeSounds = {"fm-bell",       "fm-bass",       "marimba",       "membrane-tom", "cheby-lead",  "hihat-808",
                                               "noise-hat",     "log-riser",     "shepard-riser", "golden-melody", "euclid-perc", "doppler",
                                               "pump-pad"};
const std::vector<std::string> kDraftSounds = {};  // candidates nobody has heard yet (presets/templates/draft)

struct Sound {
    std::string id;
    bool draft = false;
    PatchDef def;
    Document doc;
    render::Options options;
};
// `canonical`: a shipped file is exactly what a save writes (the approved drafts were written by hand).
bool load(const fs::path& p, Sound& s, bool canonical = true) {
    const ParseResult r = parsePatch(readFile(p));
    CHECK_AT(r.ok && r.warnings.empty(), p.string());
    if (!r.ok) return false;
    if (canonical) CHECK_AT(serializePatch(r.doc) == readFile(p), p.string() + " changes on save");
    s.id = p.stem().string();
    CHECK_AT(render::loadPatchFile(p.string(), s.def, &s.doc, &s.options).empty(), p.string());
    return true;
}

render::Audio play(const PatchDef& def, const render::Options& o, const std::vector<render::Note>& notes, bool limiter = true) {
    long long frames = 0;
    const auto ev = render::toEvents(notes, o.sampleRate, &frames, o.tailSeconds);
    return render::renderEvents(def, ev, frames, o, [limiter](Synth& s) { s.setLimiterEnabled(limiter); });
}

render::Audio playSound(const PatchDef& def, render::Options o, const std::string& id) {
    const leveltarget::Phrase* ph = leveltarget::findPhrase(id);
    CHECK_AT(ph != nullptr, "no phrase for " + id);
    return ph ? leveltarget::play(def, o, ph->script, ph->tail) : render::Audio{};
}

// Compiles without errors or warnings and leaves room for 16 voices (the default polyphony).
void checkCompiles(const PatchDef& def, const std::string& what) {
    const PatchCompileResult c = compilePatch(def);
    for (const SlotError& e : c.errors) std::printf("  %s slot %d: %s\n", what.c_str(), e.slot + 1, e.diag.message.c_str());
    CHECK_AT(c.patch && c.errors.empty() && c.nodeErrors.empty() && c.warnings.empty(), what);
    if (c.patch) CHECK_AT(c.patch->maxVoices >= 16, what + " voices " + std::to_string(c.patch->maxVoices));
}

// A new hash means a changed sound: raise the version and approve on purpose.
void checkReference(const std::string& name, const render::Report& r, const std::string& script, const std::string& approveDir) {
    CHECK_AT(r.nanCount == 0 && r.infCount == 0 && r.peakDb > -40.0 && r.peakDb <= 0.0, name);
    CHECK_AT(std::fabs(r.dcLeft) < 0.02 && std::fabs(r.dcRight) < 0.02, name + " DC");
    if (!approveDir.empty()) {
        std::ofstream(approveDir + "/" + name + ".json") << render::toJson(r, name, script, render::refOptions());
        return;
    }
    const std::string stored = readFile(kRoot / "core" / "tests" / "renders" / (name + ".json"));
    char now[32];
    std::snprintf(now, sizeof now, "%016llx", static_cast<unsigned long long>(r.hash));
    std::string hash;
    CHECK_AT(render::jsonValue(stored, "hash", hash) && hash == now, name + " reference, now " + now);
}

// Level and tail of every render at a knob setting, without the limiter so that nothing is hidden.
void checkExtreme(const PatchDef& def, const render::Options& o, const std::vector<render::Note>& notes, bool mustSound, const std::string& what) {
    const render::Report r = render::measure(play(def, o, notes, false));
    CHECK_AT(r.nanCount == 0 && r.infCount == 0, what);
    CHECK_AT(r.peakDb < 12.0, what + " peak " + std::to_string(r.peakDb));
    if (mustSound) CHECK_AT(r.peakDb > -50.0, what + " peak " + std::to_string(r.peakDb));
}

// Calls `f(values, label)` with each knob at its minimum and maximum, all at minimum, all at maximum and random mixes.
template <class F>
void forExtremes(const std::vector<ParamDoc>& knobs, F f) {
    std::vector<float> def;
    for (const ParamDoc& k : knobs) def.push_back(k.def);
    auto label = [](const std::vector<float>& v) {
        std::string s = "knobs";
        for (float x : v) s += " " + std::to_string(x);
        return s;
    };
    for (size_t i = 0; i < knobs.size(); ++i)
        for (float x : {knobs[i].min, knobs[i].max}) {
            std::vector<float> v = def;
            v[i] = x;
            f(v, label(v));
        }
    std::mt19937 rng(20261223);
    for (int n = 0; n < 10; ++n) {
        std::vector<float> v;
        for (const ParamDoc& k : knobs) {
            const unsigned r = rng() % 3;
            v.push_back(n == 0 ? k.min : n == 1 ? k.max : r == 0 ? k.min : r == 1 ? k.max : k.min + (k.max - k.min) * static_cast<float>(rng() % 1000) / 999.0f);
        }
        f(v, label(v));
    }
}

void checkHelp(const std::string& dir, const std::string& id, bool draft) {
    for (const char* lang : {"de", "en"}) {
        const fs::path p = kRoot / "docs" / "help" / lang / dir / (draft ? "draft/" : "") / (id + ".md");
        CHECK_AT(readFile(p).size() > 100, p.string());
    }
}

void testBlocks(const std::string& approveDir) {
    for (const BlockFile& f : blockFiles()) {
        const BlockDef& b = f.def;
        CHECK_AT(!b.tooltip.de.empty() && !b.tooltip.en.empty(), b.id);
        checkHelp("blocks", b.id, f.draft);
        const Document preview = blockPreview(b);
        checkCompiles(toPatchDef(preview), b.id);
        const std::vector<render::Note> note = {render::blockNote(b)};
        const render::Report r = render::measure(play(toPatchDef(preview), render::blockOptions(), note));
        if (f.draft) checkReference("block-" + b.id, r, render::kBlockScriptName, approveDir);
        else CHECK_AT(r.peakDb > -40.0 && r.nanCount == 0 && r.infCount == 0, b.id);
        CHECK_AT(std::fabs(r.dcLeft) < 0.02 && std::fabs(r.dcRight) < 0.02, b.id + " DC");

        std::vector<ParamDoc> knobs;
        for (const BlockParam& p : b.params)
            if (p.knob) knobs.push_back({p.def, p.def, "", p.min, p.max});
        forExtremes(knobs, [&](const std::vector<float>& v, const std::string& label) {
            Document d = preview;
            for (size_t i = 0; i < v.size(); ++i) d.knobs[i].value = v[i];
            // Silent by design at some settings: a heart at 0 beats per second, a single Euclid hit after the short note.
            checkExtreme(toPatchDef(d), render::blockOptions(), note, b.id != "heartbeat" && b.id != "euclid", b.id + " " + label);
        });
    }
}

void testSounds(const std::string& approveDir) {
    for (const bool draft : {false, true})
        for (const std::string& id : draft ? kDraftSounds : kWholeSounds) {
            const fs::path dir = kRoot / "presets" / "templates";
            Sound s;
            if (!load((draft ? dir / "draft" : dir) / (id + kPatchFileExtension), s)) continue;
            checkHelp("sounds", id, draft);
            checkCompiles(s.def, id);
            const leveltarget::Phrase* ph = leveltarget::findPhrase(id);
            const render::Audio a = playSound(s.def, s.options, id);
            checkReference("sound-" + id, render::measure(a), "phrase", approveDir);
            double tail = 0;  // nothing hangs after the last release
            for (size_t i = a.l.size() > 4800 ? a.l.size() - 4800 : 0; i < a.l.size(); ++i)
                tail = std::max<double>(tail, std::max(std::fabs(a.l[i]), std::fabs(a.r[i])));
            CHECK_AT(tail < 0.01, id + " tail " + std::to_string(tail));

            std::vector<ParamDoc> knobs;
            std::vector<size_t> at;
            for (size_t i = 0; i < s.doc.knobs.size(); ++i)
                if (!(s.doc.knobs[i] == ParamDoc{})) knobs.push_back(s.doc.knobs[i]), at.push_back(i);
            // A short version of the phrase: its first note (at most 2 s).
            std::vector<render::Note> notes;
            std::string error;
            if (!ph || !render::parseScript(ph->script, notes, error)) continue;
            notes.resize(1);
            notes[0].length = std::min(notes[0].length, 2.0);
            render::Options o = s.options;
            o.tailSeconds = 0.5;
            forExtremes(knobs, [&](const std::vector<float>& v, const std::string& label) {
                Document d = s.doc;
                for (size_t i = 0; i < v.size(); ++i) d.knobs[at[i]].value = v[i];
                // A Doppler source that passes after the short note, or far away, may be quiet: only finite and not loud.
                checkExtreme(toPatchDef(d), o, notes, id != "doppler", id + " " + label);
            });
        }
    // Every file of the folders is in the lists above (the templates of the start choice are built into the core).
    std::set<std::string> known(kWholeSounds.begin(), kWholeSounds.end());
    for (const char* t : {"heartbeat", "waterdrop", "siren", "arpeggio", "rollercoaster", "piano", "distortion", "inverse", "gravity", "finalboss", "empty"}) known.insert(t);
    for (const fs::path& p : filesIn(kRoot / "presets" / "templates", kPatchFileExtension)) CHECK_AT(known.count(p.stem().string()) == 1, p.string());
    const std::set<std::string> drafts(kDraftSounds.begin(), kDraftSounds.end());
    for (const fs::path& p : filesIn(kRoot / "presets" / "templates" / "draft", kPatchFileExtension)) CHECK_AT(drafts.count(p.stem().string()) == 1, p.string());
}

// The approved sounds stay bit-identical.
void testApproved() {
    const fs::path approved = kRoot / "presets" / "science-draft";
    for (const std::string& id : kWholeSounds) {
        if (id == "noise-hat") continue;  // heard as the shipped file itself, it has no earlier draft
        Sound a, b;
        if (!load(approved / (id + kPatchFileExtension), a, false) || !load(kRoot / "presets" / "templates" / (id + kPatchFileExtension), b)) continue;
        const uint64_t ha = render::fnv1a(playSound(a.def, a.options, id)), hb = render::fnv1a(playSound(b.def, b.options, id));
        CHECK_AT(ha == hb, id);
        std::printf("  whole sound %-14s %s\n", id.c_str(), ha == hb ? "bit-identical" : "DIFFERS");
    }
    // One formula of an approved draft replaced by the block call, everything else as approved.
    struct Sub {
        const char *block, *draft;
        size_t slot;
        const char* formula;
    };
    const Sub subs[] = {
        {"fmbell", "fm-bell", 1, "fmbell(k1, k2, k3)"},
        {"fmbass", "fm-bass", 1, "fmbass(k1, k2, k3)"},
        {"marimba", "marimba", 1, "marimba(k1, k2, k3)"},
        {"membrane", "membrane-tom", 1, "membrane(k1, k2, k3)"},
        {"cheby", "cheby-lead", 3, "cheby(x, k1, k2, k3)"},
        {"pump", "pump-pad", 0, "clamp(t * 3.0, 0.0, 1.0) * pump(k1, k2) * (gate + (1.0 - gate) * exp(-t_off * 4.0))"},
        {"euclid", "euclid-perc", 0, "euclid(k1, k2)"},
        {"goldenwalk", "golden-melody", 0, "goldenwalk(k1, k2)"},
        {"beatrise", "log-riser", 0, "beatrise(k1, k2)"},
    };
    for (const Sub& s : subs) {
        Sound a;
        if (!load(approved / (std::string(s.draft) + kPatchFileExtension), a, false)) continue;
        const BlockDef* def = BlockLibrary::builtin().get(s.block);
        CHECK_AT(def != nullptr, s.block);
        if (!def) continue;
        Document d = a.doc;
        d.slots[s.slot].formula = s.formula;
        d.blocks = {def->copy()};
        const uint64_t ha = render::fnv1a(playSound(a.def, a.options, s.draft)), hb = render::fnv1a(playSound(toPatchDef(d), a.options, s.draft));
        CHECK_AT(ha == hb, s.block);
        std::printf("  block %-14s in %-14s %s\n", s.block, s.draft, ha == hb ? "bit-identical" : "DIFFERS");
    }
}

// Every block, drafts included, inserts into a slot of each of its roles (as a user file would) and compiles.
void testInsert() {
    std::vector<BlockSource> drafts;
    for (const fs::path& p : filesIn(kRoot / "blocks" / "draft", kBlockFileExtension)) drafts.push_back({p.filename().string(), readFile(p)});
    const BlockLibrary lib(drafts);
    for (const BlockFile& f : blockFiles())
        for (int r = 0; r < kBlockRoleCount; ++r) {
            if (!(f.def.roles & (1u << r))) continue;
            const Role role = static_cast<Role>(r);
            Document d = blockPreview(f.def);  // any patch that has a slot of this role
            size_t at = 0;
            while (at < d.slots.size() && d.slots[at].role != role) ++at;
            if (at == d.slots.size()) {  // the preview shows another of its roles: a new slot in front of the oscillator
                SlotDoc slot;
                slot.id = d.nextSlotId++;
                slot.role = role;
                slot.formula = "0";
                d.slots.insert(d.slots.begin(), slot);
                at = 0;
            }
            Session session;
            session.setBlockLibrary(&lib);
            session.load(d);
            const BlockInsert ins = lib.makeInsertCommand(session.document(), d.slots[at].id, f.def.id, Lang::De);
            CHECK_AT(ins.ok && session.execute(ins.command).ok && session.status().ok(), f.def.id + " insert");
        }
}

}  // namespace

int main(int argc, char** argv) {
    const std::string approveDir = argc == 3 && !std::strcmp(argv[1], "--approve") ? argv[2] : "";
    testApproved();
    SQN_COVERS ("P3-1.3");
    testSounds(approveDir);
    SQN_COVERS_END ();
    SQN_COVERS ("P3-1.3");
    testBlocks(approveDir);
    SQN_COVERS_END ();
    testInsert();
    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
