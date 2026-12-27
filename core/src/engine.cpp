#include "sqn/engine.h"
#include "sqn/cost.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <utility>

#include "sqn/denormals.h"
#include "sqn/math.h"
#include "sqn/random_ops.h"
#include "sqn/scale.h"
#include "sqn/index.h"

namespace sqn {

namespace {

// A released voice ends after this long a silence: 32 samples at 48 kHz, the same time at every rate. A fixed sample count
// would end it sooner at high rates and cut the tail of a sound whose Amp closes between its steps.
constexpr double kQuietSeconds = 32.0 / 48000.0;

// Replaces NaN and infinity by 0. The last safety net after every slot. True if it had to.
bool sanitize(float* x, int n) {
    bool bad = false;
    for (int i = 0; i < n; ++i) {
        const float v = x[i];
        const bool ok = v - v == 0.0f;  // false for NaN and +-inf
        bad |= !ok;
        x[i] = ok ? v : 0.0f;
    }
    return bad;
}

// Anything above the audible level? Stops at the first one: for a playing patch this costs a few comparisons.
bool audible(const float* x, int n) {
    for (int i = 0; i < n; ++i)
        if (x[i] > kAudibleLevel || x[i] < -kAudibleLevel) return true;
    return false;
}

int controlPeriodFor(double sampleRate) {
    return std::clamp(static_cast<int>(std::lround(sampleRate / kControlRateHz)), 4, kMaxBlock);
}

}  // namespace

const char* roleName(Role r) {
    switch (r) {
        case Role::Osc: return "Osc";
        case Role::Pitch: return "Pitch";
        case Role::Amp: return "Amp";
        case Role::Filter: return "Filter";
        case Role::Shaper: return "Shaper";
        case Role::Gate: return "Gate";
        case Role::NoteIndex: return "Note-Index";
    }
    return "?";
}

static_assert(static_cast<int>(Role::Osc) == 0 && static_cast<int>(Role::NoteIndex) == kBlockRoleCount - 1,
              "the role bits of block_copy.h follow the order of sqn::Role");
bool isAudioRate(Role r) { return r == Role::Osc || r == Role::Shaper; }


// ---------------------------------------------------------------- morph nodes at compile time

// Rate and unit group of a role for node inputs: Osc and Shaper are one group (audio), Pitch, Amp, Filter one each.
// Gate and Note-Index are not allowed (-1): the middle of two steps is a value neither slot wanted.
int roleGroup(Role r) {
    switch (r) {
        case Role::Osc: case Role::Shaper: return 0;
        case Role::Pitch: return 1;
        case Role::Amp: return 2;
        case Role::Filter: return 3;
        case Role::Gate: case Role::NoteIndex: return -1;
    }
    return -1;
}

std::string nodeName(int node) { return node < kNumMorphs ? "morph" + std::to_string(node + 1) : "xy"; }

// What the node pass learns before the slots are compiled: the "lage" of every node (the slots need it for the forward rule).
struct NodePre {
    std::array<int, kNumMorphs> lage{-1, -1, -1, -1};
    int xyLage = -1;
    std::array<bool, kNumMorphs> bad{};  // an error of the structure or the group: the node outputs 0
    bool xyBad = false;
    std::array<int, kNumMorphs> group{-1, -1, -1, -1};
    int xyGroup = -1;
    std::array<CompileResult, kNumMorphs> control;  // compiled control formulas (ok = usable)
};

void nodePrePass(const PatchDef& def, NodePre& pre, PatchCompileResult& res) {
    const int ns = static_cast<int>(def.slots.size());
    auto report = [&](int node, ErrorId id, std::vector<std::string> args, int pos = 0, int len = 1) {
        res.nodeErrors.push_back({node, makeDiagnostic(id, pos, len, std::move(args))});
    };
    // One input: adds its lage, its group and its name for the message. `bad`: the input cannot be read at all.
    auto input = [&](int node, const NodeRef& r, int& lage, int& group, bool& mixed, std::string& roles, bool& bad) {
        auto addGroup = [&](int g) {
            if (g < 0) mixed = true;
            else if (group < 0) group = g;
            else if (g != group) mixed = true;
        };
        auto addName = [&](const std::string& name) {
            if (roles.find(name) == std::string::npos) roles += (roles.empty() ? "" : ", ") + name;
        };
        if (!r.morph) {
            if (r.index < 0 || r.index >= ns) {
                bad = true;
                report(node, ErrorId::NodeNotReadable, {nodeName(node)});
                return;
            }
            lage = std::max(lage, r.index);
            const Role role = def.slots[static_cast<size_t>(r.index)].role;
            addName(roleName(role));
            addGroup(roleGroup(role));
            return;
        }
        const int j = r.index;
        if (!(j >= 0 && j < kNumMorphs && def.morphs[static_cast<size_t>(j)].present && (node >= kNumMorphs || j < node))) {
            bad = true;
            report(node, ErrorId::NodeNotReadable, {nodeName(node)});
            return;
        }
        lage = std::max(lage, pre.lage[static_cast<size_t>(j)]);
        addName(nodeName(j));
        addGroup(pre.group[static_cast<size_t>(j)]);
    };
    for (int i = 0; i < kNumMorphs; ++i) {
        const MorphDef& m = def.morphs[static_cast<size_t>(i)];
        if (!m.present) continue;
        int lage = -1, group = -1;
        bool mixed = false, bad = false;
        std::string roles;
        input(i, m.a, lage, group, mixed, roles, bad);
        input(i, m.b, lage, group, mixed, roles, bad);
        if (!bad && (mixed || group < 0)) {
            bad = true;
            report(i, ErrorId::NodeUnitMismatch, {nodeName(i), roles});
        }
        pre.group[static_cast<size_t>(i)] = bad ? -1 : group;
        if (!m.control.empty()) {
            CompileOptions opt;
            opt.blocks = &def.blocks;  // so that a block call here says "wrong role" (SQN-P042), not "unknown function"
            opt.roleBit = kBlockRoleControl;
            opt.slotIndex = ns;  // may read every slot that exists (counts towards the lage), and morph nodes with a lower number
            opt.allowPhase = false;
            opt.allowX = false;
            opt.languageVersion = def.languageVersion;
            opt.audioRate = false;
            for (int j = 0; j < i; ++j)
                if (def.morphs[static_cast<size_t>(j)].present) opt.morphLage[static_cast<size_t>(j)] = pre.lage[static_cast<size_t>(j)];
            CompileResult c = compileFormula(m.control, opt);
            if (!c.ok) {
                const Diagnostic& e = c.errors.front();
                report(i, ErrorId::MorphControlInvalid, {nodeName(i), e.code}, e.pos, e.length);
            } else {
                for (uint8_t id : c.program.inputIds) {
                    if (isSlotInput(id)) lage = std::max(lage, id - kInSlot0);
                    else if (id >= kInMorph0 && id < kInMorph0 + kNumMorphs) lage = std::max(lage, pre.lage[static_cast<size_t>(id - kInMorph0)]);
                }
                pre.control[static_cast<size_t>(i)] = std::move(c);
            }
        }
        pre.bad[static_cast<size_t>(i)] = bad;
        pre.lage[static_cast<size_t>(i)] = std::max(lage, 0);
    }
    if (def.xy.corners) {
        int lage = -1, group = -1;
        bool mixed = false, bad = false;
        std::string roles;
        for (const NodeRef& r : def.xy.corner) input(kNumMorphs, r, lage, group, mixed, roles, bad);
        if (!bad && (mixed || group < 0)) {
            bad = true;
            report(kNumMorphs, ErrorId::NodeUnitMismatch, {nodeName(kNumMorphs), roles});
        }
        pre.xyBad = bad;
        pre.xyGroup = bad ? -1 : group;
        pre.xyLage = std::max(lage, 0);
    }
}

// Same form (SPEC): the same role and the same program except for knob inputs (a number that has a knob). Numbers without a
// knob (0, 1, 2, exponents, pinned numbers) must be equal. `pairs` (optional) gets the knob indices that differ.
bool sameForm(const CompiledSlot& a, const CompiledSlot& b, std::vector<std::pair<uint8_t, uint8_t>>* pairs) {
    if (a.role != b.role) return false;
    const Program &x = a.program, &y = b.program;
    if (x.code.size() != y.code.size() || x.inputIds.size() != y.inputIds.size() || x.constants.size() != y.constants.size() ||
        x.numTemps != y.numTemps || x.result != y.result || x.stateful != y.stateful)
        return false;
    for (size_t i = 0; i < x.code.size(); ++i) {
        const Instr &p = x.code[i], &q = y.code[i];
        const int n = opArity(p.op);
        if (p.op != q.op || p.dst != q.dst || p.a != q.a || (n >= 2 && p.b != q.b) || (n >= 3 && p.c != q.c)) return false;
    }
    for (size_t i = 0; i < x.constants.size(); ++i)
        if (std::memcmp(&x.constants[i], &y.constants[i], sizeof(float)) != 0) return false;
    auto isKnob = [](int id) { return id >= kInKnob0 && id < kInKnob0 + kNumKnobs; };
    for (size_t i = 0; i < x.inputIds.size(); ++i) {
        const int p = x.inputIds[i], q = y.inputIds[i];
        if (p == q) continue;
        if (!isKnob(p) || !isKnob(q)) return false;
        if (pairs) pairs->push_back({static_cast<uint8_t>(p - kInKnob0), static_cast<uint8_t>(q - kInKnob0)});
    }
    return true;
}

// Builds the compiled nodes, decides which slots may sleep, and reports errors of the nodes (the patch still builds).
void buildNodes(const PatchDef& def, Patch& p, NodePre& pre, PatchCompileResult& res) {
    auto report = [&](int node, ErrorId id, std::vector<std::string> args) {
        res.nodeErrors.push_back({node, makeDiagnostic(id, 0, 1, std::move(args))});
    };
    auto slotOf = [&](const NodeRef& r) -> const CompiledSlot* {
        return !r.morph && r.index >= 0 && r.index < static_cast<int>(p.slots.size()) ? &p.slots[static_cast<size_t>(r.index)] : nullptr;
    };
    auto fill = [&](CompiledNode& n, const NodeRef* refs, int numIn, bool bad, int group, int lage, MixKind mix, int node) {
        n.present = true;
        n.failed = bad;
        n.audioRate = group == 0;
        n.numIn = numIn;
        for (int j = 0; j < numIn; ++j) n.in[j] = refs[j];
        n.lage = lage;
        if (bad) return;
        bool same = true;  // all inputs are slots of the same form
        for (int j = 0; j < numIn && same; ++j) same = slotOf(refs[j]) && (j == 0 || sameForm(*slotOf(refs[0]), *slotOf(refs[j]), nullptr));
        n.equalPower = mix == MixKind::EqualPower || (mix == MixKind::Auto && !same);
        (void)node;
    };
    int xyReads = 0;
    for (int i = 0; i < kNumMorphs; ++i) {
        const MorphDef& m = def.morphs[static_cast<size_t>(i)];
        if (!m.present) continue;
        CompiledNode& n = p.morphs[static_cast<size_t>(i)];
        const NodeRef refs[2] = {m.a, m.b};
        fill(n, refs, 2, pre.bad[static_cast<size_t>(i)], pre.group[static_cast<size_t>(i)], pre.lage[static_cast<size_t>(i)], m.mix, i);
        n.method = m.method;
        n.pos0 = m.pos == m.pos ? std::clamp(m.pos, 0.0f, 1.0f) : 0.0f;
        if (!n.failed && m.method == NodeMethod::Params) {
            const CompiledSlot *a = slotOf(m.a), *b = slotOf(m.b);
            if (!a || !b || !sameForm(*a, *b, &n.pairs)) {
                n.failed = true;
                n.pairs.clear();
                report(i, ErrorId::MorphFormMismatch, {nodeName(i)});
            } else {
                n.paramUnit = *a;  // role, oversampling and ADAA come from slot A (SPEC), the knobs of B only as values
            }
        }
        CompileResult& c = pre.control[static_cast<size_t>(i)];
        if (c.ok && !n.failed) {
            n.hasControl = true;
            n.controlUnit.role = Role::Pitch;  // control rate, like Pitch/Amp/Filter
            n.controlUnit.audioRate = false;
            n.controlUnit.seedId = 0x100u + static_cast<uint32_t>(i + 1);
            n.controlUnit.program = std::move(c.program);
            for (uint8_t id : n.controlUnit.program.inputIds)
                if (isSlotInput(id) || (id >= kInMorph0 && id < kInMorph0 + kNumMorphs)) n.controlNeedsSlots = true;
            p.instructionCount += static_cast<int>(n.controlUnit.program.code.size());
        }
    }
    if (def.xy.corners) {
        p.xy.present = true;
        fill(p.xy, def.xy.corner.data(), 4, pre.xyBad, pre.xyGroup, pre.xyLage, def.xy.mix, kNumMorphs);
        xyReads = p.xy.failed ? 0 : 1;
    }
    (void)xyReads;

    // Who reads each slot.
    std::array<bool, kNumSlots> readByProgram{}, paramReader{};
    auto scan = [&](const Program& pr, int self) {
        for (uint8_t id : pr.inputIds)
            if (isSlotInput(id) && id - kInSlot0 != self) readByProgram[static_cast<size_t>(id - kInSlot0)] = true;
    };
    for (int s = 0; s < static_cast<int>(p.slots.size()); ++s) {
        scan(p.slots[static_cast<size_t>(s)].program, s);
        if (const int src = p.slots[static_cast<size_t>(s)].role == Role::Osc ? p.slots[static_cast<size_t>(s)].pitchSource : -1; src >= 0 && src < kNumSlots) readByProgram[static_cast<size_t>(src)] = true;
    }
    for (const CompiledNode& n : p.morphs) {
        if (!n.present || n.failed) continue;
        if (n.hasControl) scan(n.controlUnit.program, -1);
        if (n.method == NodeMethod::Params) scan(n.paramUnit.program, -1);
    }
    std::array<uint32_t, kNumSlots> cross{};
    bool anyControlSlots = false;
    std::array<bool, kNumSlots> blocked{};  // a reader whose control formula needs slots: its inputs never sleep
    for (int node = 0; node <= kNumMorphs; ++node) {
        const CompiledNode& n = node < kNumMorphs ? p.morphs[static_cast<size_t>(node)] : p.xy;
        if (!n.present || n.failed) continue;
        for (int j = 0; j < n.numIn; ++j) {
            const NodeRef& r = n.in[j];
            if (r.morph || r.index < 0 || r.index >= kNumSlots) continue;
            if (n.method == NodeMethod::Params) paramReader[static_cast<size_t>(r.index)] = true;
            else cross[static_cast<size_t>(r.index)] |= 1u << (node * 4 + j);
            if (n.controlNeedsSlots) blocked[static_cast<size_t>(r.index)] = true, anyControlSlots = true;
        }
    }
    (void)anyControlSlots;
    for (int s = 0; s < static_cast<int>(p.slots.size()); ++s) {
        const size_t u = static_cast<size_t>(s);
        const CompiledSlot& cs = p.slots[u];
        const bool structural = s == p.ampSlot || s == p.filterSlot || s == p.gateSlot || s == p.noteSlot || s == p.signalSlot;
        p.slotMode[u] = SlotMode::Normal;
        if (structural || readByProgram[u]) continue;
        if (cross[u] && !paramReader[u]) {
            // Only a slot without memory may sleep: a sleeping filter, ADAA history or operator state would be stale at the
            // wake-up, and the sound would depend on the path of the knob (SPEC decision 3). Control-rate slots keep their ramp.
            if (cs.audioRate && cs.program.stateful.empty() && cs.program.numAdaa == 0 && cs.osLog2 == 0 && !blocked[u]) {
                p.slotMode[u] = SlotMode::Sleepable;
                p.sleepReaders[u] = cross[u];
            }
        } else if (paramReader[u] && !cross[u]) {
            p.slotMode[u] = SlotMode::ParamOnly;
        }
    }
    for (const CompiledNode& n : p.morphs)
        if (n.present && !n.failed && n.method == NodeMethod::Params && n.in[0].index >= 0 && n.in[0].index < static_cast<int>(p.slots.size()) &&
            p.slots[static_cast<size_t>(n.in[0].index)].program.reads(kInPhase))
            p.phaseAlways[static_cast<size_t>(n.in[0].index)] = true;
    auto readsXy = [](const Program& pr) { return pr.reads(kInXyX) || pr.reads(kInXyY); };
    for (const CompiledSlot& cs : p.slots) p.usesXyPos = p.usesXyPos || readsXy(cs.program);
    for (const CompiledNode& n : p.morphs) p.usesXyPos = p.usesXyPos || (n.hasControl && readsXy(n.controlUnit.program));
    p.usesXyPos = p.usesXyPos || (p.xy.present && !p.xy.failed);
}

// ---------------------------------------------------------------- patch compilation

PatchCompileResult compilePatch(const PatchDef& def) {
    PatchCompileResult res;
    auto p = std::make_unique<Patch>();
    p->name = def.name;
    p->knobs = def.knobs;
    p->macroBinds = def.macroBinds;
    p->unison = std::clamp(def.unison, 1, kMaxUnison);
    p->unisonDetuneCents = std::clamp(def.unisonDetuneCents, 0.0f, 100.0f);
    p->unisonWidth = std::clamp(def.unisonWidth, 0.0f, 1.0f);
    p->filterResonance = def.filterResonance == def.filterResonance ? std::clamp(def.filterResonance, 0.0f, 1.0f) : 0.2f;
    p->filterType = def.filterType;
    p->varyingStartPhase = def.varyingStartPhase;
    if (const MacroBind& r = def.resonanceMacro; r.macro >= 0 && r.macro < kNumMacros && std::isfinite(r.lo) && std::isfinite(r.hi))
        p->resonanceMacro = {r.macro, std::clamp(r.lo, 0.0f, 1.0f), std::clamp(r.hi, 0.0f, 1.0f)};
    p->scale = std::clamp(def.scale, 0, scale::count() - 1);
    p->scaleRoot = std::clamp(def.scaleRoot, 0, 11);
    p->xyPos0 = {def.xy.x == def.xy.x ? std::clamp(def.xy.x, 0.0f, 1.0f) : 0.5f, def.xy.y == def.xy.y ? std::clamp(def.xy.y, 0.0f, 1.0f) : 0.5f};

    if (def.slots.empty() || static_cast<int>(def.slots.size()) > kNumSlots) {
        res.errors.push_back({-1, makeDiagnostic(ErrorId::PatchSlotCount, 0, 1, {std::to_string(kNumSlots)})});
        return res;
    }

    NodePre pre;
    nodePrePass(def, pre, res);  // the lage of every node, before the slots are compiled (they need it for the forward rule)

    bool used[kNumInputs] = {};
    std::vector<Role> roles;
    for (size_t s = 0; s < def.slots.size(); ++s) {
        CompileOptions opt;
        opt.slotIndex = static_cast<int>(s);
        for (int i = 0; i < kNumMorphs; ++i)
            if (def.morphs[static_cast<size_t>(i)].present) opt.morphLage[static_cast<size_t>(i)] = pre.lage[static_cast<size_t>(i)];
        opt.xyLage = def.xy.corners ? pre.xyLage : -1;
        opt.allowPhase = def.slots[s].role == Role::Osc;
        opt.allowX = def.slots[s].role == Role::Shaper;
        opt.xSource = xSourceSlot(def.slots, static_cast<int>(s));  // `x` = the signal entering the Shaper
        opt.adaa = def.slots[s].role == Role::Shaper && def.slots[s].adaa;
        opt.noteIndex = def.slots[s].role == Role::NoteIndex;
        opt.blocks = &def.blocks;
        opt.roleBit = static_cast<uint8_t>(1u << static_cast<int>(def.slots[s].role));
        opt.languageVersion = def.languageVersion;
        opt.audioRate = isAudioRate(def.slots[s].role);
        const int os = def.slots[s].oversample;
        if (os != 0 && os != 1 && (!(os == 2 || os == 4 || os == 8) || def.slots[s].role != Role::Shaper)) {
            res.errors.push_back({static_cast<int>(s), makeDiagnostic(ErrorId::BadOversampling, 0, 1)});
            continue;
        }
        CompileResult r = compileFormula(def.slots[s].formula, opt);
        if (!r.ok) {
            for (auto& e : r.errors) res.errors.push_back({static_cast<int>(s), e});
            continue;
        }
        for (uint8_t id : r.program.inputIds) used[id] = true;
        p->instructionCount += static_cast<int>(r.program.code.size());
        CompiledSlot cs;
        cs.role = def.slots[s].role;
        cs.audioRate = isAudioRate(cs.role);
        cs.seedId = def.slots[s].id != 0 ? def.slots[s].id : static_cast<uint32_t>(s) + 1u;
        // A block that wiggles faster than half the control rate would be sampled wrongly: the slot runs at audio rate
        // (SPEC-formelsprache, finding 8). Note-Index stays: its value is held per control tick by definition.
        if (!cs.audioRate && cs.role != Role::NoteIndex && r.blockMaxHz > kControlRateHz / 2) {
            cs.audioRate = true;
            res.warnings.push_back({static_cast<int>(s), makeDiagnostic(ErrorId::BlockRaisesRate, 0, 1, {r.fastestBlock})});
        }
        cs.pitchSource = def.slots[s].pitchSource;
        if (def.slots[s].bypass) p->bypassMask |= 1u << s;
        if (cs.role == Role::Shaper)
            for (int j = static_cast<int>(s) - 1; j >= 0 && cs.xSource < 0; --j)
                if (isAudioRate(def.slots[uz(j)].role)) cs.xSource = j;
        cs.osLog2 = os == 8 ? 3 : (os == 4 ? 2 : (os == 2 ? 1 : 0));
        cs.program = std::move(r.program);
        cs.program.slow = !cs.audioRate;  // a raised slot gets the limits of the rate it really runs at
        if (os == 0 && cs.role == Role::Shaper) {
            roles.clear();
            for (const SlotDef& d : def.slots) roles.push_back(d.role);
            cs.osLog2 = autoOversampleLog2(cs.program, roles);
            cs.osAuto = true;
        }
        p->slots.push_back(std::move(cs));
    }
    if (!res.errors.empty()) return res;

    bool hasOsc = false;
    for (int s = 0; s < static_cast<int>(p->slots.size()); ++s) {
        const Role role = p->slots[uz(s)].role;
        auto single = [&](int& field, const char* name) {
            if (field >= 0)
                res.errors.push_back({s, makeDiagnostic(ErrorId::DuplicateRole, 0, 1, {name})});
            field = s;
        };
        switch (role) {
            case Role::Pitch: break;  // any number of Pitch slots
            case Role::Amp: single(p->ampSlot, "Amp"); break;
            case Role::Filter: single(p->filterSlot, "Filter"); break;
            case Role::Gate: single(p->gateSlot, "Gate"); break;
            case Role::NoteIndex: single(p->noteSlot, "Note-Index"); break;
            case Role::Osc:
                hasOsc = true;
                p->signalSlot = s;
                if (const int src = p->slots[uz(s)].pitchSource;
                    src >= 0 && (src >= s || p->slots[uz(src)].role != Role::Pitch))
                    res.errors.push_back(
                        {s, makeDiagnostic(ErrorId::BadPitchSource, 0, 1)});
                break;
            case Role::Shaper: p->signalSlot = s; break;
        }
    }
    if (!hasOsc) res.errors.push_back({-1, makeDiagnostic(ErrorId::NoOscSlot, 0, 1)});
    if (!res.errors.empty()) return res;

    buildNodes(def, *p, pre, res);
    for (const CompiledNode& n : p->morphs)
        if (n.hasControl)
            for (uint8_t id : n.controlUnit.program.inputIds) used[id] = true;

    for (int u = 0; u < kNumUnits; ++u) {
        const CompiledSlot* cs = p->unit(u);
        if (!cs) continue;
        for (size_t k = 0; k < cs->program.stateful.size(); ++k)
            if (isRandom(cs->program.stateful[k]))
                p->randomOps.push_back({static_cast<uint8_t>(u), static_cast<uint8_t>(k), rnd::seedBase(cs->seedId, cs->program.randomCall[k])});
    }

    // Delay memory: one ring per delay operator and voice. Sized for the highest supported sample rate (times the
    // oversampling factor), so the result never depends on the host's current rate (SPEC 1.0.2).
    uint32_t stride = 0;
    for (int u = 0; u < kNumUnits; ++u) {
        const CompiledSlot* cs = p->unit(u);
        if (!cs) continue;
        const double seconds = cs->audioRate ? kMaxDelayAudioSeconds : kMaxDelayControlSeconds;
        const double rate = cs->audioRate ? kMaxSampleRate * (1 << cs->osLog2) : kMaxControlRateHz;
        const auto& ops = cs->program.stateful;
        for (size_t k = 0; k < ops.size(); ++k) {
            if (ops[k] != Op::Delay) continue;
            const uint32_t cap = static_cast<uint32_t>(std::ceil(seconds * rate) + 2.0);
            p->delayCap[static_cast<size_t>(u)][k] = cap;
            p->delayOffset[static_cast<size_t>(u)][k] = stride;
            stride += cap;
            if (stride > static_cast<uint32_t>(kMaxDelayFloatsPerVoice)) {
                res.errors.push_back({u < kNumSlots ? u : p->morphs[static_cast<size_t>((u - kNumSlots) / 2)].lage, makeDiagnostic(ErrorId::DelayMemoryTooLarge, 0, 1)});
                return res;
            }
        }
    }
    {
        // Cost rule: a patch where even one voice is over the budget is rejected, the slot with the largest share is blamed.
        const cost::Estimate est = cost::estimate(*p);
        if (est.rejected && !def.skipCostRejection) {
            res.errors.push_back({est.worstSlot, makeDiagnostic(ErrorId::PatchTooExpensive, 0, 1)});
            return res;
        }
        p->costPerVoice = est.perVoice;
        p->maxVoices = std::max(est.maxVoices, 1);
    }
    p->delayStride = stride;
    p->delayMem.assign(static_cast<size_t>(stride) * kStateVoices, 0.0f);

    for (int id = 0; id < kNumInputs; ++id)
        if (used[id] && !isVarying(id)) p->uniformInputs.push_back(static_cast<uint8_t>(id));
    res.patch = std::move(p);
    return res;
}

// ---------------------------------------------------------------- default oversampling factor

// Which part of the formula acts on the audio signal decides how much aliasing the Shaper can make:
//   hard:   jumps (sign, round, floor, ceil, frac, mod, select, comparisons, saw, sqr, wrapdist, hold) -> 4x
//   smooth: bends the curve without a jump (tanh, clamp, min, max, abs, sin, cos, exp, pow, ...)
//           -> 2x if the largest number in the formula is at most 4 (light drive), else 4x
//   none:   only + - * / and operations on control values -> 1x
// "On the audio signal" = one of the arguments comes from an audio-rate source (`ph`, `x`, an Osc or Shaper slot).
// A product or quotient of two audio signals (ring modulation) counts as smooth. A knob or macro in the formula counts
// as 30 (the highest allowed drive), because it can be turned up while playing. 8x is never chosen automatically.
int autoOversampleLog2(const Program& p, const std::vector<Role>& slotRoles) {
    const int nIn = static_cast<int>(p.inputIds.size());
    std::vector<char> audio(static_cast<size_t>(p.numOperands()), 0);
    double drive = 0.0;
    for (int i = 0; i < nIn; ++i) {
        const int id = p.inputIds[static_cast<size_t>(i)];
        if (id == kInPhase) audio[static_cast<size_t>(i)] = 1;
        else if (id >= kInSlot0) {
            const size_t j = static_cast<size_t>(id - kInSlot0);
            audio[static_cast<size_t>(i)] = j < slotRoles.size() && isAudioRate(slotRoles[j]);
        } else if (id >= kInKnob0 && id < kInSlot0) drive = 30.0;  // knobs and macros
    }
    for (float c : p.constants) drive = std::max(drive, std::fabs(static_cast<double>(c)));
    bool hard = false, smooth = false;
    for (const Instr& in : p.code) {
        const int n = opArity(in.op);
        const bool aa = n >= 1 && audio[in.a], ab = n >= 2 && audio[in.b], ac = n >= 3 && audio[in.c];
        // Noise, random steps and chaos are not an audio signal here: false tones vanish in them (SPEC v2 section 7).
        audio[in.dst] = !isRandom(in.op) && (aa || ab || ac);
        if (!audio[in.dst]) continue;
        switch (in.op) {
            case Op::Sign: case Op::Round: case Op::Floor: case Op::Ceil: case Op::Frac: case Op::Mod: case Op::Select:
            case Op::Lt: case Op::Le: case Op::Gt: case Op::Ge: case Op::Eq: case Op::Ne: case Op::Saw: case Op::Sqr:
            case Op::Wrapdist: case Op::Hold:
                hard = true;
                break;
            case Op::Mul: case Op::Div: smooth = smooth || (aa && ab); break;
            case Op::Tanh: case Op::TanhAdaa: case Op::Clamp: case Op::ClampAdaa: case Op::Min: case Op::Max: case Op::Abs:
            case Op::Sin: case Op::Cos: case Op::Sin1: case Op::Cos1: case Op::Tan: case Op::Arcsin: case Op::Arccos:
            case Op::Arctan: case Op::Exp: case Op::Exp2: case Op::Log: case Op::Log2: case Op::Sqrt: case Op::Pow: case Op::Tri:
            case Op::Smoothstep: case Op::Gauss:
                smooth = true;
                break;
            default: break;
        }
    }
    if (hard) return 2;
    if (smooth) return drive > 4.0 ? 2 : 1;
    return 0;
}

// ---------------------------------------------------------------- patch exchange

PatchExchange::~PatchExchange() {
    delete pending_.exchange(nullptr);
    collectGarbage();
}

void PatchExchange::publish(std::unique_ptr<Patch> p, bool wholePatch) {
    if (wholePatch) ++wholeSerial_;
    if (p) p->wholeSerial = wholeSerial_;
    delete pending_.exchange(p.release(), std::memory_order_acq_rel);
    collectGarbage();
}

void PatchExchange::collectGarbage() {
    for (auto& slot : retired_) delete slot.exchange(nullptr, std::memory_order_acq_rel);
}

// ---------------------------------------------------------------- synth

Synth::Synth(int voicePool) : poolSize_(std::clamp(voicePool, 1, kMaxVoicePool)) {
    for (auto& k : knobSet_) k.store(std::nanf(""), std::memory_order_relaxed);  // NaN = never set: the patch value counts
    for (auto& m : macroSet_) m.store(0.0f, std::memory_order_relaxed);
    for (int i = 0; i < kFxCount; ++i) {
        fxSet_[static_cast<size_t>(i)].store(fxCur_[static_cast<size_t>(i)], std::memory_order_relaxed);
        fxMacroSet_[static_cast<size_t>(i)].store(-1, std::memory_order_relaxed);
        fxLoSet_[static_cast<size_t>(i)].store(0.0f, std::memory_order_relaxed);
        fxHiSet_[static_cast<size_t>(i)].store(1.0f, std::memory_order_relaxed);
    }
    for (auto& m : morphSet_) m.store(std::nanf(""), std::memory_order_relaxed);
    for (auto& m : xySet_) m.store(std::nanf(""), std::memory_order_relaxed);
    knobs_.fill(std::nanf(""));
    morphs_.fill(std::nanf(""));
    xy_.fill(std::nanf(""));
    prepare(48000.0);
}

Synth::~Synth() {
    delete current_;
    for (int i = 0; i < numOld_; ++i) delete old_[uz(i)];
}

void Synth::prepare(double sampleRate) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    controlPeriod_ = controlPeriodFor(sampleRate_);
    fadeLen_ = std::max(1, static_cast<int>(std::lround(0.002 * sampleRate_)));  // 2 ms
    quietSamples_ = std::max(1, static_cast<int>(std::lround(kQuietSeconds * sampleRate_)));
    swapFadeLen_ = std::max(1, static_cast<int>(std::lround(kPatchChangeFadeSeconds * sampleRate_)));
    clearKeys();
    bendCoef_ = 1.0f - math::exp(-1.0f / static_cast<float>(0.005 * sampleRate_));  // one-pole, time constant 5 ms
    bendCur_ = 0.0f;
    bendConst_ = true;
    modCoef_ = 1.0f - math::exp(-1.0f / static_cast<float>(0.010 * sampleRate_));  // mod wheel: one-pole, time constant 10 ms (SPEC 1.1.1)
    modCur_ = modTarget_ = 0.0f;  // wheel 0 and pedal up at load and at every prepareToPlay
    pedal_ = false;
    numHeld_ = 0;
    bpm_ = 120.0;
    beatOrigin_ = 0.0;
    beatCount_ = 0;
    heldStrikes_ = 0;
    beatStep_ = bpm_ / 60.0 / sampleRate_;
    voices_.assign(static_cast<size_t>(poolSize_), Voice{});
    inputBufs_.assign(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    ctrlBufs_.assign(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    slotOut_.assign(static_cast<size_t>(kNumSlots) * kMaxBlock, 0.0f);
    tickVals_.assign(static_cast<size_t>(kNumUnits) * kMaxBlock, 0.0f);
    nodeBufs_.assign(static_cast<size_t>(kNumNodeInputs) * kMaxBlock, 0.0f);
    nodeW_.assign(static_cast<size_t>(kNumMorphs + 1) * 4 * kMaxBlock, 0.0f);
    phaseBufs_.assign(static_cast<size_t>(kNumSlots) * kMaxBlock, 0.0f);
    nodePos_.assign(static_cast<size_t>(kNumMorphs + 2) * kMaxBlock, 0.0f);   // positions of the morph nodes, then two scratch blocks
    nodeTarget_.assign(static_cast<size_t>(kMaxBlock), 0.0f);
    knobMorph_.assign(static_cast<size_t>(kNumKnobs) * kMaxBlock, 0.0f);
    temps_.assign(static_cast<size_t>(kMaxTemps) * kMaxBlock, 0.0f);
    work_.assign(static_cast<size_t>(4) * kMaxBlock, 0.0f);
    bypassBufs_.assign(static_cast<size_t>(kNumSlots) * kMaxBlock, 0.0f);
    bypassStep_ = 1.0 / (kBypassFadeSeconds * sampleRate_);
    for (int s = 0; s < kNumSlots; ++s) bypassCur_[uz(s)] = (bypassTarget_ >> s) & 1u ? 1.0 : 0.0;  // no fade after a re-prepare
    osBufs_.assign(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    osOut_.assign(kMaxBlock, 0.0f);
    mixL_.assign(kMaxBlock, 0.0f);
    mixR_.assign(kMaxBlock, 0.0f);
    coef_.assign(static_cast<size_t>(4) * kMaxBlock, 0.0);
    audioCtx_.scratch = ctrlCtx_.scratch = osCtx_.scratch = temps_.data();
    audioCtx_.dt = 1.0 / sampleRate_;
    audioCtx_.a4 = ctrlCtx_.a4 = osCtx_.a4 = a4_;
    for (int i = 0; i < kNumKnobs; ++i) knobs_[uz(i)] = knobSet_[uz(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < kNumMacros; ++i) macros_[uz(i)] = macroSet_[uz(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < kNumMorphs; ++i) morphs_[uz(i)] = morphSet_[uz(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < 2; ++i) xy_[uz(i)] = xySet_[uz(i)].load(std::memory_order_relaxed);
    posCoef_ = 1.0 - static_cast<double>(math::exp(-1.0f / static_cast<float>(0.010 * sampleRate_)));  // 10 ms time constant of the morph positions
    ctrlCtx_.dt = controlPeriod_ / sampleRate_;  // a control-rate slot runs once per tick
    for (int id = 0; id < kNumInputs; ++id) {
        float* a = id >= kInMorph0 ? buf(nodeBufs_, id - kInMorph0) : id >= kInSlot0 ? buf(slotOut_, id - kInSlot0) : buf(inputBufs_, id);
        audioCtx_.inputs[id] = a;
        ctrlCtx_.inputs[id] = isVarying(id) ? buf(ctrlBufs_, id) : a;
        osCtx_.inputs[id] = (isVarying(id) || id == kInSampleRate) ? buf(osBufs_, id) : a;
    }
    dcX_[0] = dcX_[1] = dcY_[0] = dcY_[1] = 0.0;
    fx_.prepare(sampleRate_);
    {
        std::array<float, kNumMacros> m{};
        for (int i = 0; i < kNumMacros; ++i) m[uz(i)] = macroSet_[uz(i)].load(std::memory_order_relaxed);
        fxCur_ = effectiveFx(m);
    }
    fx_.setValues(fxCur_);
    fx_.setBpm(bpm_);
    fxCostNs_ = effectsCostNs();
    {   // 120 Hz crossover of the unison spread: bilinear state-variable filter, Butterworth (k = sqrt 2)
        const float w = static_cast<float>(3.14159265358979 * kUnisonMonoBelowHz / sampleRate_);
        const double g = math::sin(w) / math::cos(w);
        const double k = 1.4142135623730951;
        xoA1_ = 1.0 / (1.0 + g * (g + k));
        xoA2_ = g * xoA1_;
        xoA3_ = g * xoA2_;
    }
    limStep_ = 1.0 / (0.010 * sampleRate_);  // full crossfade in about 10 ms
    cutSeen_ = cutReq_.load(std::memory_order_acquire);  // voices and effects start empty: nothing left to fade
    cutting_ = holding_ = false;
    guard_ = guardMoving_ = guardWant_ = prevGuardWant_ = guardSet_.load(std::memory_order_acquire);
    limMix_ = limTarget_ = guard_ || limiterSet_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
    ceiling_ = ceilingSet_.load(std::memory_order_relaxed);
    guardCur_ = guardTarget_ = guardTarget();
    guardDown_ = static_cast<float>(1.0 - static_cast<double>(math::exp(-1.0f / static_cast<float>(0.002 * sampleRate_))));
    guardUp_ = static_cast<float>(1.0 - static_cast<double>(math::exp(-1.0f / static_cast<float>(0.030 * sampleRate_))));
    gainCoef_ = 1.0 - static_cast<double>(math::exp(-1.0f / static_cast<float>(0.010 * sampleRate_)));  // about 10 ms
    gainCur_ = gainTarget_ = static_cast<double>(masterGainSet_.load(std::memory_order_relaxed)) * patchGainSet_.load(std::memory_order_relaxed);
}

void Synth::setPatch(std::unique_ptr<Patch> patch) {
    for (Voice& v : voices_) v = Voice{};
    numHeld_ = 0;
    clearKeys();
    delete current_;
    for (int i = 0; i < numOld_; ++i) delete old_[uz(i)];
    numOld_ = 0;
    current_ = patch.release();
    bypassValid_.store(false, std::memory_order_relaxed);
    bypassTarget_ = current_ ? current_->bypassMask : 0;  // a hard switch: no fade
    for (int s = 0; s < kNumSlots; ++s) bypassCur_[uz(s)] = (bypassTarget_ >> s) & 1u ? 1.0 : 0.0;
}

void Synth::setPolyphony(int voices) { polyphonySet_.store(std::clamp(voices, 1, kMaxPolyphony), std::memory_order_relaxed); }

// NaN settings are ignored (std::clamp would pass them through).
void Synth::setGlideTime(float seconds) {
    if (seconds == seconds) glideSet_.store(std::clamp(seconds, 0.0f, 10.0f), std::memory_order_relaxed);
}
void Synth::setPitchBendRange(float semitones) {
    if (semitones == semitones) bendRangeSet_.store(std::clamp(semitones, 0.0f, 24.0f), std::memory_order_relaxed);
}
void Synth::setTuning(float a4Hz) {
    if (a4Hz == a4Hz) a4Set_.store(std::clamp(a4Hz, 400.0f, 480.0f), std::memory_order_relaxed);
}

void Synth::setUnison(int voices, float detuneCents, float width) {
    unisonVoicesSet_.store(std::clamp(voices, 1, kMaxUnison), std::memory_order_relaxed);
    unisonDetuneSet_.store(detuneCents == detuneCents ? std::clamp(detuneCents, 0.0f, 100.0f) : 0.0f, std::memory_order_relaxed);
    unisonWidthSet_.store(width == width ? std::clamp(width, 0.0f, 1.0f) : 0.0f, std::memory_order_relaxed);
    unisonOverrideSet_.store(true, std::memory_order_relaxed);
}
void Synth::setMasterGainDb(float db) {
    if (db != db) return;
    masterGainSet_.store(db <= -90.0f ? 0.0f : math::exp2(std::min(db, 12.0f) * 0.16609640474436813f), std::memory_order_relaxed);
}
void Synth::setPatchGainDb(float db) {
    if (db == db) patchGainSet_.store(math::exp2(std::clamp(db, -24.0f, 24.0f) * 0.16609640474436813f), std::memory_order_relaxed);
}
void Synth::setLimiterCeilingDb(float db) {
    if (db == db) ceilingSet_.store(math::exp2(std::clamp(db, -24.0f, 0.0f) * 0.16609640474436813f), std::memory_order_relaxed);
}

void Synth::setLimiterEnabled(bool on) { limiterSet_.store(on, std::memory_order_relaxed); }

// Where the ceiling is to be: the person's, under the guard never more than 5 dB above the master. Not below 1e-6 (a muted
// master): the limiter divides by the knee.
float Synth::guardTarget() const {
    const float person = ceilingSet_.load(std::memory_order_relaxed);
    if (!guard_) return person;
    constexpr float kOver = 1.7782794f;  // kGuardOverMasterDb
    return std::max(1e-6f, std::min(person, masterGainSet_.load(std::memory_order_relaxed) * kOver));
}

void Synth::setEffect(Fx which, float value) {
    const int i = static_cast<int>(which);
    if (i < 0 || i >= kFxCount || value != value) return;
    const FxInfo& fi = fxInfo(which);
    fxSet_[static_cast<size_t>(i)].store(static_cast<float>(std::clamp(static_cast<double>(value), fi.min, fi.max)), std::memory_order_relaxed);
}

void Synth::setEffectMacro(Fx which, int macro, float lo, float hi) {
    const size_t i = static_cast<size_t>(which);
    if (i >= static_cast<size_t>(kFxCount)) return;
    if (macro < 0 || macro >= kNumMacros || !std::isfinite(lo) || !std::isfinite(hi)) {
        fxMacroSet_[i].store(-1, std::memory_order_release);
        return;
    }
    fxLoSet_[i].store(lo, std::memory_order_relaxed);
    fxHiSet_[i].store(hi, std::memory_order_relaxed);
    fxMacroSet_[i].store(macro, std::memory_order_release);
}

FxValues Synth::effectiveFx(const std::array<float, kNumMacros>& macros) const {
    FxValues v{};
    for (size_t i = 0; i < v.size(); ++i) {
        v[i] = fxSet_[i].load(std::memory_order_relaxed);
        const int m = fxMacroSet_[i].load(std::memory_order_acquire);
        if (m >= 0 && m < kNumMacros)
            v[i] = static_cast<float>(fxMacroValue(static_cast<Fx>(i), fxLoSet_[i].load(std::memory_order_relaxed), fxHiSet_[i].load(std::memory_order_relaxed), macros[uz(m)]));
    }
    return v;
}
static std::array<float, kNumMacros> loadMacros(const std::array<std::atomic<float>, kNumMacros>& a) {
    std::array<float, kNumMacros> m{};
    for (size_t i = 0; i < m.size(); ++i) m[i] = a[i].load(std::memory_order_relaxed);
    return m;
}
double Synth::effectsTailSeconds() const { return sqn::effectsTailSeconds(effectiveFx(loadMacros(macroSet_)), bpmSet_.load(std::memory_order_relaxed)); }
double Synth::effectsCostNs() const { return cost::effectsNs(effectiveFx(loadMacros(macroSet_))); }

// Takes over the settings other threads wrote. Called at the start of process() and of every immediate event.
void Synth::applySettings() {
    const VoiceMode m = voiceModeSet_.load(std::memory_order_relaxed);
    if (m != voiceMode_) {
        voiceMode_ = m;
        // Keys the pedal holds fall off the stack, their voices stay held by the pedal (SPEC 1.1.1, rule 14).
        if (pedal_)
            for (int i = 0; i < numHeld_; ++i)
                if (held_[uz(i)].sustained)
                    for (Voice& v : voices_)
                        if (v.active && v.mono && v.gate && !v.fading && v.note == held_[uz(i)].note) v.sustained = true;
        numHeld_ = 0;  // keys held before the switch are not tracked by the new mode
    }
    if (bypassValid_.load(std::memory_order_acquire)) bypassTarget_ = bypassMaskSet_.load(std::memory_order_relaxed);
    glideSeconds_ = glideSet_.load(std::memory_order_relaxed);
    bendRange_ = bendRangeSet_.load(std::memory_order_relaxed);
    a4_ = a4Set_.load(std::memory_order_relaxed);
    audioCtx_.a4 = ctrlCtx_.a4 = osCtx_.a4 = a4_;
    unisonOverride_ = unisonOverrideSet_.load(std::memory_order_relaxed);
    unisonVoices_ = unisonVoicesSet_.load(std::memory_order_relaxed);
    unisonDetune_ = unisonDetuneSet_.load(std::memory_order_relaxed);
    unisonWidth_ = unisonWidthSet_.load(std::memory_order_relaxed);
    const float ceilingBefore = ceiling_;
    ceiling_ = ceilingSet_.load(std::memory_order_relaxed);
    takeGuard(ceilingBefore);
    gainTarget_ = static_cast<double>(masterGainSet_.load(std::memory_order_relaxed)) * patchGainSet_.load(std::memory_order_relaxed);
    for (int i = 0; i < kNumKnobs; ++i) knobs_[uz(i)] = knobSet_[uz(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < kNumMacros; ++i) macros_[uz(i)] = macroSet_[uz(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < kNumMorphs; ++i) morphs_[uz(i)] = morphSet_[uz(i)].load(std::memory_order_relaxed);
    for (int i = 0; i < 2; ++i) xy_[uz(i)] = xySet_[uz(i)].load(std::memory_order_relaxed);
    const uint32_t resetGen = resetReq_.load(std::memory_order_acquire);
    if (resetGen != resetSeen_) {
        resetSeen_ = resetGen;
        for (Voice& v : voices_)
            if (v.active) freeVoice(v);
        numHeld_ = 0;
        clearKeys();
        pedal_ = false;
        fx_.clear();
        panicLeft_ = 0;
        cutting_ = holding_ = false;  // nothing sounds any more
        dcX_[0] = dcX_[1] = dcY_[0] = dcY_[1] = 0.0;
    }
    const uint32_t panicGen = panicReq_.load(std::memory_order_acquire);
    if (panicGen != panicSeen_) {  // Panic: voices yield (2 ms), the effects output fades out and the effects are cleared afterwards
        panicSeen_ = panicGen;
        handleAllSoundOff();
        panicTotal_ = std::max(1, static_cast<int>(0.03 * sampleRate_));
        panicLeft_ = panicTotal_;
    }
    const uint32_t swapGen = fxSwapGen_.load(std::memory_order_acquire);  // read before the values: a new generation means all values are new
    const bool patchSwap = swapGen != fxSwapSeen_;
    fxSwapSeen_ = swapGen;
    fxCur_ = effectiveFx(macros_);
    fx_.setValues(fxCur_, patchSwap);
    const double fxCost = cost::effectsNs(fxCur_);
    const int poly = polyphonySet_.load(std::memory_order_relaxed);
    const bool limit = costLimitSet_.load(std::memory_order_relaxed);
    if (poly != polyphony_ || limit != costLimit_ || fxCost != fxCostNs_) {
        polyphony_ = poly;
        costLimit_ = limit;
        fxCostNs_ = fxCost;
        stealOldest(effectivePoly());
    }
}

void Synth::takeGuard(float ceilingBefore) {
    guard_ = guardWant_ || cutting_ || holding_;
    if (guard_ && !guardMoving_) {
        guardMoving_ = true;
        // With the limiter off there is nothing to come down from: the crossfade into it is the smooth part.
        guardCur_ = limMix_ > 0.0 ? ceilingBefore : std::min(ceilingBefore, guardTarget());
    }
    if (guardMoving_) guardTarget_ = guardTarget();
    limTarget_ = guard_ || limiterSet_.load(std::memory_order_relaxed) ? 1.0 : 0.0;
}

// Remembers whether the effects may hold sound that was made differently from how it would be made now.
void Synth::noteSoundChanges(bool newPatch) {
    const auto differs = [](auto& last, const auto& now) {  // bytes: an unset knob is NaN
        if (std::memcmp(&last, &now, sizeof last) == 0) return false;
        last = now;
        return true;
    };
    bool changed = newPatch;
    changed |= differs(lastKnobs_, knobs_);
    changed |= differs(lastMacros_, macros_);
    changed |= differs(lastMorphs_, morphs_);
    changed |= differs(lastXy_, xy_);
    changed |= differs(lastFx_, fxCur_);
    changed |= differs(lastBypass_, bypassTarget_);
    // Every other setting that shapes a voice (the person's master volume and limiter are not the sound).
    const std::array<float, 10> settings{static_cast<float>(polyphony_), static_cast<float>(voiceMode_), glideSeconds_, bendRange_, a4_,
                                         patchGainSet_.load(std::memory_order_relaxed), unisonOverride_ ? 1.0f : 0.0f,
                                         static_cast<float>(unisonVoices_), unisonDetune_, unisonWidth_};
    changed |= differs(lastSettings_, settings);
    if (changed) changeAge_ = ageCounter_;
}

void Synth::keepWhatPlays() {
    std::array<bool, 128> again{};  // held notes that lose their voice
    bool any = false, anyHeld = false;
    for (Voice& v : voices_) {
        if (!v.active || v.age > changeAge_) continue;
        if (v.gate && !v.fading && !v.frozen) again[uz(v.note)] = anyHeld = true;
        startFade(v);
        v.stale = any = true;
    }
    if (fx_.active()) {  // the guard came on with a change: what echoes may be older than the kept sound
        fx_.flush(std::max(1, static_cast<int>(0.03 * sampleRate_)));
        any = true;
    }
    // Something was over the ceiling a moment ago: what the DC filter has left of it must be gone before the ceiling rises,
    // even if its voice is gone already.
    if (hot_ > 0) any = true;
    holding_ = any;
    holdSettle_ = static_cast<int>(0.05 * sampleRate_);
    if (!anyHeld || !current_) return;
    const auto plays = [this](int note) {
        return std::any_of(voices_.begin(), voices_.end(), [note](const Voice& v) { return v.active && v.gate && !v.fading && (note < 0 ? v.mono : v.note == note); });
    };
    if (voiceMode_ != VoiceMode::Poly) {
        if (numHeld_ > 0 && !plays(-1)) startNote(held_[uz(numHeld_ - 1)].note, held_[uz(numHeld_ - 1)].velocity, true);
        return;
    }
    for (int note = 0; note < 128; ++note) {
        const Key& k = keys_[uz(note)];
        if (!again[uz(note)] || k.order == 0 || plays(note)) continue;
        const uint64_t before = ageCounter_;
        startNote(note, k.velocity, false);
        if (k.sustained)
            for (Voice& v : voices_)
                if (v.active && !v.fading && v.age > before) v.sustained = true;
    }
}

// The guard ends without "Klang behalten": what sounds now fades, the effects are cleared.
void Synth::beginCut() {
    cutting_ = true;
    holding_ = false;
    cutAge_ = ageCounter_;
    cutSettle_ = static_cast<int>(0.05 * sampleRate_);
    for (Voice& v : voices_)
        if (v.active) startFade(v);
}

// Called with the new effect values: an effect that only they switch on would take in the old voices while they fade.
void Synth::cutEffects() {
    if (!fx_.active()) {
        fx_.clear();
    } else if (panicLeft_ == 0) {
        panicTotal_ = panicLeft_ = std::max(1, static_cast<int>(0.03 * sampleRate_));
    }
}

// Polyphony after the cost rule. A patch with delays has ring memory for kStateVoices voices only: 32 sounding plus those fading out.
int Synth::effectivePoly() const {
    int poly = std::min(polyphony_, poolSize_);  // a small pool yields its oldest voice instead of dropping the new note
    if (current_) {
        if (costLimit_) poly = std::min(poly, cost::voicesAtRate(current_->costPerVoice, sampleRate_, fxCostNs_));  // pure arithmetic, no allocation
        if (current_->delayStride) poly = std::min(poly, kProductPolyphony);
    }
    return poly;
}

void Synth::setKnob(int index, float value) {
    if (index >= 0 && index < kNumKnobs && std::isfinite(value)) knobSet_[uz(index)].store(value, std::memory_order_relaxed);
}
void Synth::setMacro(int index, float value) {
    if (index >= 0 && index < kNumMacros) macroSet_[uz(index)].store(value, std::memory_order_relaxed);
}

void Synth::setMorph(int index, float value) {
    if (index >= 0 && index < kNumMorphs && value == value && std::isfinite(value)) morphSet_[uz(index)].store(std::clamp(value, 0.0f, 1.0f), std::memory_order_relaxed);
}
void Synth::setXy(int axis, float value) {
    if (axis >= 0 && axis < 2 && value == value && std::isfinite(value)) xySet_[uz(axis)].store(std::clamp(value, 0.0f, 1.0f), std::memory_order_relaxed);
}

void Synth::startFade(Voice& v) { startFade(v, fadeLen_); }

void Synth::startFade(Voice& v, int length) {
    if (v.fading) return;
    v.sustained = false;
    v.fading = true;
    v.fadeLeft = v.fadeTotal = length;
}

// Fades out sounding voices until at most `keep` are left. Order (SPEC 1.1.1, rule 6): voices already in their release first,
// then voices the pedal holds, then played voices; within each group the oldest first.
void Synth::stealOldest(int keep) {
    int sounding = 0;
    for (const Voice& v : voices_) sounding += (v.active && !v.fading) ? 1 : 0;
    auto tier = [](const Voice& v) { return !v.gate ? 0 : (v.sustained ? 1 : 2); };
    while (sounding > keep) {
        Voice* oldest = nullptr;
        for (Voice& v : voices_)
            if (v.active && !v.fading && (!oldest || tier(v) < tier(*oldest) || (tier(v) == tier(*oldest) && v.age < oldest->age))) oldest = &v;
        if (!oldest) break;
        startFade(*oldest);
        --sounding;
    }
}

void Synth::releaseVoice(Voice& v) {
    if (v.frozen) return;  // a replaced patch's voice only fades: a note-off must not change its sound any more
    v.gate = false;
    v.sustained = false;
    v.tOffSamples = 0;
    // No Amp slot, or its Amp is bypassed (it then acts as 1): nothing shapes the release, the voice fades out in 2 ms.
    if (!v.patch || v.patch->ampSlot < 0 || ((bypassTarget_ >> v.patch->ampSlot) & 1u)) startFade(v);
}

void Synth::freeVoice(Voice& v) {
    v.active = false;
    v.patch = nullptr;
}

void Synth::noteOn(int note, float velocity) {
    applySettings();
    handleNoteOn(note, velocity);
}

void Synth::noteOff(int note) {
    applySettings();
    handleNoteOff(note);
}

void Synth::allNotesOff() {
    applySettings();
    handleAllNotesOff();
}

void Synth::allSoundOff() {
    applySettings();
    handleAllSoundOff();
}

void Synth::resetControllers() {
    applySettings();
    handleResetControllers();
}

void Synth::modWheel(int value) { modTarget_ = static_cast<float>(std::clamp(value, 0, 127)) / 127.0f; }

void Synth::sustainPedal(int value) {
    if (value >= 64) pedal_ = true;
    else pedalUp();
}

void Synth::pitchBend(float value) {
    if (value == value) bendNorm_ = std::clamp(value, -1.0f, 1.0f);
}

void Synth::handleEvent(const MidiEvent& e) {
    switch (e.type) {
        case MidiEvent::Type::NoteOn:
            if (e.value > 0.0f) handleNoteOn(e.note, e.value);
            else handleNoteOff(e.note);
            break;
        case MidiEvent::Type::NoteOff: handleNoteOff(e.note); break;
        case MidiEvent::Type::AllNotesOff: handleAllNotesOff(); break;
        case MidiEvent::Type::AllSoundOff: handleAllSoundOff(); break;
        case MidiEvent::Type::ResetControllers: handleResetControllers(); break;
        case MidiEvent::Type::ModWheel: modWheel(e.value == e.value ? static_cast<int>(std::lround(std::clamp(e.value, 0.0f, 127.0f))) : 0); break;
        case MidiEvent::Type::Sustain: sustainPedal(e.value == e.value ? static_cast<int>(std::lround(std::clamp(e.value, 0.0f, 127.0f))) : 0); break;
        case MidiEvent::Type::PitchBend: pitchBend(e.value); break;
        case MidiEvent::Type::Knob:  // also into the atomic, so the next process() call does not take an older value back
            setKnob(e.note, e.value);
            if (e.note >= 0 && e.note < kNumKnobs && std::isfinite(e.value)) knobs_[uz(e.note)] = e.value;
            break;
        case MidiEvent::Type::Macro:
            setMacro(e.note, e.value);
            if (e.note >= 0 && e.note < kNumMacros) macros_[uz(e.note)] = e.value;
            break;
    }
}

void Synth::handleNoteOn(int note, float velocity) {
    callFlags_ |= heard::kNoteOn;
    if (!current_) return;
    note = std::clamp(note, 0, 127);
    velocity = velocity == velocity ? std::clamp(velocity, 0.0f, 1.0f) : 0.0f;
    keys_[uz(note)] = {++keyCounter_, velocity, false};
    if (voiceMode_ == VoiceMode::Poly) {
        // The same key again while the pedal holds its voice: the old voice is released normally, the key gets a new one.
        for (Voice& v : voices_)
            if (v.active && v.sustained && v.note == note) releaseVoice(v);
        startNote(note, velocity, false);
        return;
    }
    // Mono and Legato: push on the note stack (a repeated note moves to the top).
    int k = 0;
    for (int i = 0; i < numHeld_; ++i)
        if (held_[uz(i)].note != note) held_[uz(k++)] = held_[uz(i)];
    held_[uz(k++)] = {note, velocity, false};
    numHeld_ = k;

    bool anyHeld = false;
    for (Voice& v : voices_)
        if (v.active && v.mono && v.gate && !v.fading) anyHeld = true;
    if (voiceMode_ == VoiceMode::Legato && anyHeld) {
        for (Voice& v : voices_)
            if (v.active && v.mono && v.gate && !v.fading) glideTo(v, note);
        return;
    }
    for (Voice& v : voices_)
        if (v.active && v.mono && v.gate && !v.fading) startFade(v);  // retrigger: the old note yields
    startNote(note, velocity, true);
}

void Synth::handleNoteOff(int note) {
    note = std::clamp(note, 0, 127);
    Key& key = keys_[uz(note)];
    if (pedal_ && key.order != 0) key.sustained = true;
    else key = Key{};
    // Voices held from before a switch to Mono or Legato are released by their own key as in Poly (SPEC "Moduswechsel"),
    // also if that key was struck again since: the stack below only speaks for the mono voice.
    auto releaseByKey = [&](Voice& v) {
        if (!v.active || !v.gate || v.note != note || v.sustained) return;  // a sustained voice has its key up already
        if (pedal_ && !v.fading) v.sustained = true;  // the pedal holds it: gate stays 1, t_off stays 0
        else releaseVoice(v);
    };
    if (voiceMode_ != VoiceMode::Poly && numHeld_ > 0) {
        for (Voice& v : voices_)
            if (!v.mono) releaseByKey(v);
        for (int i = 0; i < numHeld_; ++i)
            if (held_[uz(i)].note == note) {
                if (held_[uz(i)].sustained) return;  // the key is already up, the pedal holds it
                if (pedal_) {
                    held_[uz(i)].sustained = true;  // stays on the stack as if it were still pressed
                    return;
                }
            }
        const bool wasTop = held_[uz(numHeld_ - 1)].note == note;
        int k = 0;
        for (int i = 0; i < numHeld_; ++i)
            if (held_[uz(i)].note != note) held_[uz(k++)] = held_[uz(i)];
        numHeld_ = k;
        if (wasTop) {
            if (numHeld_ > 0) {  // back to the key still held
                monoSwitchToTop();
            } else {
                for (Voice& v : voices_)
                    if (v.active && v.mono && v.gate) releaseVoice(v);
            }
            return;
        }
    }
    for (Voice& v : voices_) releaseByKey(v);
}

// Mono and Legato: the sounding key is gone, play the key now on top of the stack.
void Synth::monoSwitchToTop() {
    const HeldNote h = held_[uz(numHeld_ - 1)];
    if (voiceMode_ == VoiceMode::Legato) {
        bool any = false;
        for (Voice& v : voices_)
            if (v.active && v.mono && v.gate && !v.fading) glideTo(v, h.note), any = true;
        if (any) return;
    } else {
        for (Voice& v : voices_)
            if (v.active && v.mono && v.gate && !v.fading) startFade(v);
    }
    if (current_) startNote(h.note, h.velocity, true);
}

// Pedal up: every voice the pedal holds is released in this sample (a normal release).
void Synth::pedalUp() {
    pedal_ = false;
    for (Key& key : keys_)
        if (key.sustained) key = Key{};
    for (Voice& v : voices_)
        if (v.active && v.sustained) releaseVoice(v);
    if (voiceMode_ == VoiceMode::Poly || numHeld_ == 0) return;
    const bool topSustained = held_[uz(numHeld_ - 1)].sustained;
    int k = 0;
    for (int i = 0; i < numHeld_; ++i)
        if (!held_[uz(i)].sustained) held_[uz(k++)] = held_[uz(i)];
    const bool removed = k != numHeld_;
    numHeld_ = k;
    if (!removed) return;
    if (numHeld_ == 0) {
        for (Voice& v : voices_)
            if (v.active && v.mono && v.gate) releaseVoice(v);
    } else if (topSustained) {
        monoSwitchToTop();
    }
}

// CC 123: everything is released (normal release), the pedal goes up.
void Synth::handleAllNotesOff() {
    numHeld_ = 0;
    clearKeys();
    pedal_ = false;
    for (Voice& v : voices_)
        if (v.active && v.gate) releaseVoice(v);
}

// CC 120: everything yields with the 2 ms fade (like voice stealing), the pedal goes up.
void Synth::handleAllSoundOff() {
    numHeld_ = 0;
    clearKeys();
    pedal_ = false;
    for (Voice& v : voices_)
        if (v.active && !v.fading) startFade(v);
}

// CC 121: pedal up, mod wheel and pitch bend back to 0 (both smoothed), held keys stay held.
void Synth::handleResetControllers() {
    pedalUp();
    modTarget_ = 0.0f;
    bendNorm_ = 0.0f;
}

// Starts the voices (unison count) of one note. The oldest sounding voices yield at the voice limit.
void Synth::startNote(int note, float velocity, bool mono) {
    const int poly = effectivePoly();
    int unison = std::min(unisonOverride_ ? unisonVoices_ : current_->unison, poly);
    const float detuneCents = unisonOverride_ ? unisonDetune_ : current_->unisonDetuneCents;
    const float width = unisonOverride_ ? unisonWidth_ : current_->unisonWidth;

    // A new voice never sounds over the guard's ceiling: the glide down is only for what already played.
    if (guard_) {
        guardCur_ = std::min(guardCur_, guardTarget_);
        limMix_ = 1.0;
    }

    // Voice limit: the oldest voices yield with a 2 ms fade. Unison voices count.
    stealOldest(poly - unison);

    const size_t usable = current_->delayStride ? std::min<size_t>(kStateVoices, voices_.size()) : voices_.size();
    if (current_->varyingStartPhase && beatHeld_) ++heldStrikes_;
    for (int u = 0; u < unison; ++u) {
        Voice* slot = nullptr;
        for (size_t i = 0; i < usable; ++i)
            if (!voices_[i].active) {
                slot = &voices_[i];
                break;
            }
        if (!slot) {  // pool full of fading voices: cut the oldest one
            for (size_t i = 0; i < usable; ++i)
                if (voices_[i].fading && (!slot || voices_[i].age < slot->age)) slot = &voices_[i];
        }
        if (!slot) return;

        Voice& v = *slot;
        v = Voice{};
        v.active = true;
        v.gate = true;
        v.mono = mono;
        v.patch = current_;
        // Seeds of noise and chaos: slot, call, played key and unison voice (SPEC v2 2.2). Legato keeps them (glideTo).
        for (const Patch::RandomOp& r : current_->randomOps) v.ops[uz(r.unit)][uz(r.index)].seed = rnd::seedFor(r.seedBase, note, u);
        v.note = note;
        v.velocity = velocity;
        v.semis = v.semisTarget = static_cast<float>(note);
        v.age = ++ageCounter_;
        // `v = Voice{}` above is the reset of every stateful operator (integ = 0, ...) at each note start; a voice
        // that is stolen keeps its own state while it fades out, the new note gets fresh state.
        // Legato starts no new note (glideTo), so the state keeps running (SPEC 1.0.2).
        if (current_->delayStride) {
            const size_t idx = static_cast<size_t>(slot - voices_.data());
            for (int u = 0; u < kNumUnits; ++u)
                for (int k = 0; k < kMaxStateful; ++k)
                    if (const uint32_t cap = current_->delayCap[uz(u)][uz(k)]) {
                        v.ops[uz(u)][uz(k)].cap = cap;
                        v.ops[uz(u)][uz(k)].maxSec = static_cast<float>(current_->unit(u)->audioRate ? kMaxDelayAudioSeconds : kMaxDelayControlSeconds);
                        v.ops[uz(u)][uz(k)].ring = current_->delayMem.data() + idx * current_->delayStride + current_->delayOffset[uz(u)][uz(k)];
                    }
        }
        v.phase0 = 0.0;
        const float spread = unison > 1 ? (2.0f * static_cast<float>(u) / static_cast<float>(unison - 1) - 1.0f) : 0.0f;
        v.detuneRatio = math::exp2(spread * detuneCents / 1200.0f);
        const float pan = spread * width;                           // -1..1
        const float angle = (pan + 1.0f) * (math::kPi * 0.25f);     // constant power, -3 dB in the middle
        v.panL = math::cos(angle);
        v.panR = math::sin(angle);
        v.level = 1.0f / std::sqrt(static_cast<float>(unison));
        if (unison > 1) {
            // Fixed start phase per unison index (voice 0 starts at 0): the same for every note and every run. Evenly
            // spaced phases would cancel at zero detune (8 voices at 1/8 turn apart add up to nothing), so the table is
            // irregular: found by a seeded search so that the first N voices add up to within 2.6 dB of sqrt(N)
            // (the level rule 1/sqrt(N)) for N = 2..8 and the first three harmonics.
            static constexpr double kStartPhase[kMaxUnison] = {0.0, 0.9057, 0.29, 0.8472, 0.1911, 0.2093, 0.7465, 0.1593};
            v.phase.fill(kStartPhase[u]);
            v.phase0 = kStartPhase[u];
            v.split = width > 0.0f;
            v.lowGain = v.level * 0.70710678f;
        }
        if (current_->varyingStartPhase) {
            const double p = v.phase0 + startPhaseOffset(note, u);
            v.phase0 = p >= 1.0 ? p - 1.0 : p;
            v.phase.fill(v.phase0);
        }
    }
}

// The offset in turns, 0 to just below 1, that a new voice adds to its start phase. It depends on the song position of the
// note (in 1/960 beat), the key and the unison voice: the same notes at the same place give the same sound, whatever the
// block sizes. While the standalone app's transport is stopped the beat stands still, so the number of notes struck since
// prepare() takes part too; otherwise the same key would start alike every time. No time, no global state.
double Synth::startPhaseOffset(int note, int unison) const {
    uint64_t seed = rnd::mix(rnd::mix(static_cast<uint64_t>(note) ^ 0x50484153ull) ^ static_cast<uint64_t>(unison));
    // The position carries the last bits of wherever playback started. A note exactly half way between two 1/960 beats
    // would round either way by them, so the rounding edge sits 1/256 of a tick below the half.
    seed = rnd::mix(seed ^ static_cast<uint64_t>(std::llround(beatPosition() * 960.0 + 1.0 / 256.0)));
    if (beatHeld_) seed = rnd::mix(seed ^ heldStrikes_);
    return static_cast<double>(rnd::mix(seed) >> 11) * 0x1.0p-53;
}

// Legato transition: the same voice plays on with a new pitch. Nothing restarts.
void Synth::glideTo(Voice& v, int note) {
    v.note = note;  // vel keeps the value of the note that started the voice (no step in Amp formulas, no click)
    v.semisTarget = static_cast<float>(note);
    if (glideSeconds_ > 0.0f) {
        v.glideLeft = std::max(1, static_cast<int>(std::lround(static_cast<double>(glideSeconds_) * sampleRate_)));
        v.glideStep = (v.semisTarget - v.semis) / static_cast<float>(v.glideLeft);
    } else {
        v.semis = v.semisTarget;
        v.glideLeft = 0;
    }
}

int Synth::activeVoices() const {
    int c = 0;
    for (const Voice& v : voices_) c += v.active ? 1 : 0;
    return c;
}

VoiceInfo Synth::voiceInfo(int index) const {
    VoiceInfo i;
    if (index < 0 || index >= voicePoolSize()) return i;
    const Voice& v = voices_[static_cast<size_t>(index)];
    i.active = v.active;
    i.gate = v.gate;
    i.fading = v.fading;
    i.mono = v.mono;
    i.sustained = v.sustained;
    i.note = v.note;
    i.velocity = v.velocity;
    i.semis = v.semis;
    i.tSamples = v.tSamples;
    i.tOffSamples = v.tOffSamples;
    return i;
}

bool Synth::patchInUse(const Patch* p) const {
    for (const Voice& v : voices_)
        if (v.active && v.patch == p) return true;
    return false;
}

void Synth::retireUnusedPatches() {
    if (!exchange_) return;
    int kept = 0;
    for (int i = 0; i < numOld_; ++i)
        if (patchInUse(old_[uz(i)]) || !exchange_->retire(old_[uz(i)])) old_[uz(kept++)] = old_[uz(i)];
    numOld_ = kept;
}

// The newest published patch, or null. It is not taken while the list of old patches is full (only possible if the UI
// thread does not collect): it then stays in the exchange, where a newer one can still replace it.
Patch* Synth::takeNewPatch() {
    if (!exchange_) return nullptr;
    retireUnusedPatches();
    return numOld_ < static_cast<int>(old_.size()) ? exchange_->takePending() : nullptr;
}

// A whole patch is coming: every voice, releasing ones included, fades out and keeps the sound it has. Called before the new
// settings and values are read. A voice that already fades (stolen, or an earlier change) keeps its own fade.
void Synth::fadeOutForPatchChange() {
    uint32_t bypass = 0;
    for (int s = 0; s < kNumSlots; ++s)
        if (bypassCur_[uz(s)] >= 0.5) bypass |= 1u << s;
    for (Voice& v : voices_) {
        if (!v.active || v.frozen) continue;
        v.frozen = true;
        v.heldBypass = bypass;
        v.heldKnobs = knobs_;
        v.heldMacros = macros_;
        v.heldMorphs = morphs_;
        v.heldXy = xy_;
        startFade(v, swapFadeLen_);
    }
}

void Synth::adoptPatch(Patch* next, bool whole) {
    if (current_) old_[uz(numOld_++)] = current_;
    current_ = next;
    seenWholeSerial_ = next->wholeSerial;
    // Slots that were switched on or off by an edit fade (about 8 ms), also in voices on the old patch.
    if (!bypassValid_.load(std::memory_order_acquire)) bypassTarget_ = current_->bypassMask;
    if (whole) {
        for (int s = 0; s < kNumSlots; ++s) bypassCur_[uz(s)] = (bypassTarget_ >> s) & 1u ? 1.0 : 0.0;  // new notes start in the new state
        restartHeldKeys();
    } else {
        stealOldest(effectivePoly());  // the new patch may allow fewer voices (cost rule)
    }
    retireUnusedPatches();
}

// Held keys (pedal included) start again as if struck anew, under the voice mode and voice count of the new patch. Mono and
// Legato: the last pressed key sounds, the others are back on the note stack. Poly: if not all fit, the last pressed win.
void Synth::restartHeldKeys() {
    std::array<int, 128> notes{};  // held notes, in press order
    int count = 0;
    for (int note = 0; note < 128; ++note) {
        const uint64_t order = keys_[uz(note)].order;
        if (order == 0) continue;
        int at = count++;
        for (; at > 0 && keys_[uz(notes[uz(at - 1)])].order > order; --at) notes[uz(at)] = notes[uz(at - 1)];
        notes[uz(at)] = note;
    }
    numHeld_ = 0;
    if (count == 0) return;
    if (voiceMode_ != VoiceMode::Poly) {
        for (int i = 0; i < count; ++i) {
            const Key& k = keys_[uz(notes[uz(i)])];
            held_[uz(numHeld_++)] = {notes[uz(i)], k.velocity, k.sustained};
        }
        const HeldNote top = held_[uz(numHeld_ - 1)];
        startNote(top.note, top.velocity, true);
        return;
    }
    const int poly = effectivePoly();
    const int unison = std::max(1, std::min(unisonOverride_ ? unisonVoices_ : current_->unison, poly));
    for (int i = std::max(0, count - std::max(1, poly / unison)); i < count; ++i) {
        const Key& k = keys_[uz(notes[uz(i)])];
        const uint64_t before = ageCounter_;
        startNote(notes[uz(i)], k.velocity, false);
        if (k.sustained)
            for (Voice& v : voices_)
                if (v.active && !v.fading && v.age > before) v.sustained = true;
    }
}

// The voice renders with the values it had before the patch change. Only swaps fixed-size arrays.
void Synth::renderFrozenVoice(Voice& v, int n) {
    std::swap(knobs_, v.heldKnobs);
    std::swap(macros_, v.heldMacros);
    std::swap(morphs_, v.heldMorphs);
    std::swap(xy_, v.heldXy);
    const auto full = bypassFull_, none = bypassNone_;
    for (int s = 0; s < kNumSlots; ++s) {
        bypassFull_[uz(s)] = (v.heldBypass >> s) & 1u;
        bypassNone_[uz(s)] = !bypassFull_[uz(s)];
    }
    renderVoice(v, n);  // may free the voice; its arrays are still swapped back below
    bypassFull_ = full;
    bypassNone_ = none;
    std::swap(knobs_, v.heldKnobs);
    std::swap(macros_, v.heldMacros);
    std::swap(morphs_, v.heldMorphs);
    std::swap(xy_, v.heldXy);
}

void Synth::process(float* left, float* right, int n) noexcept SQN_NONBLOCKING { process(left, right, n, nullptr, nullptr, 0); }

void Synth::process(float* left, float* right, int n, const HostInfo* host, const MidiEvent* events, int numEvents) noexcept SQN_NONBLOCKING {
    ScopedFlushDenormals ftz;
    // The patch swap happens here, at the start of the call: it comes from an edit in the UI, not from the host
    // timeline, so it is the one thing that is not part of the block-size equality rule (core/README.md).
    // The patch is taken before the settings are read: whoever publishes a whole patch sets them first.
    // The guard is read on both sides of the take-over: switched on it is published before its patch, ended after it.
    const bool guardBefore = guardSet_.load(std::memory_order_acquire);
    const uint32_t cutGen = cutReq_.load(std::memory_order_acquire);
    Patch* next = takeNewPatch();
    guardWant_ = guardSet_.load(std::memory_order_acquire) || guardBefore;
    const bool whole = next && next->wholeSerial != seenWholeSerial_;
    if (whole) fadeOutForPatchChange();
    // A patch can wait in the exchange because the old ones are not collected. Then neither way out of the guard is taken
    // yet: the guard stays until the patch is here.
    const bool canSee = next || !exchange_ || numOld_ < static_cast<int>(old_.size());
    const bool cut = cutGen != cutSeen_ && canSee;
    if (cut) {
        cutSeen_ = cutGen;
        beginCut();
    } else if (!canSee && (cutGen != cutSeen_ || prevGuardWant_)) {
        guardWant_ = true;
    }
    // "Klang behalten": hold the guard until keepWhatPlays() has seen what there is to fade.
    const bool kept = prevGuardWant_ && !guardWant_ && !cut;
    prevGuardWant_ = guardWant_;
    if (kept) holding_ = true;
    applySettings();
    if (cut) cutEffects();
    updateTransport(host);
    noteSoundChanges(next != nullptr);  // before any key is struck anew
    if (next) adoptPatch(next, whole);
    if (cut && !whole && current_) restartHeldKeys();  // (a whole patch has done it)
    if (kept) {
        keepWhatPlays();
        if (!holding_) takeGuard(ceiling_);  // nothing to fade: the ceiling rises from here
    }
    int pos = 0, ei = 0;
    while (pos < n || ei < numEvents) {
        // Events at this position (offsets are clamped into the block, never go back in time).
        while (ei < numEvents && std::clamp(events[ei].offset, 0, std::max(n - 1, 0)) <= pos) handleEvent(events[ei++]);
        const int end = ei < numEvents ? std::clamp(events[ei].offset, pos, std::max(n - 1, pos)) : n;
        for (int off = pos; off < end;) {
            const int chunk = std::min(kMaxBlock, end - off);
            renderChunk(left + off, right + off, chunk);
            off += chunk;
        }
        pos = end;
        if (pos >= n) {  // only events beyond the block are left (n == 0): apply them now
            while (ei < numEvents) handleEvent(events[ei++]);
            break;
        }
    }
    publishLive();
    publishHeard(n);
}

void Synth::markIfAudible(uint32_t flag, const float* x, int n) noexcept {
    if (!(callFlags_ & flag) && audible(x, n)) callFlags_ |= flag;
}

void Synth::publishHeard(int n) noexcept {
    heardFlags_.fetch_or(callFlags_, std::memory_order_relaxed);
    heardOsc_.fetch_or(callOsc_, std::memory_order_relaxed);
    heardBad_.fetch_or(callBad_, std::memory_order_relaxed);
    heardSamples_.fetch_add(static_cast<uint64_t>(std::max(n, 0)), std::memory_order_relaxed);
    callFlags_ = callOsc_ = callBad_ = 0;
}

// The values the curve display needs, for at most kLiveMaxVoices sounding voices, newest first. Reads the voices, changes nothing
// in them (the sound does not depend on it). Unison voices of one note are one marker. Fading (stolen) voices are left out.
void Synth::publishLive() noexcept {
    LiveState s;
    s.beat = beatPosition();
    s.serial = ++liveSerial_;
    const double inv = 1.0 / sampleRate_;
    std::array<const Voice*, kLiveMaxVoices> pick{};  // sorted by age, newest first
    int count = 0;
    for (const Voice& v : voices_) {
        if (!v.active || v.fading) continue;
        bool twin = false;  // the same note, started at the same time: a unison voice of a marker already picked
        for (int i = 0; i < count; ++i) {
            const Voice& o = *pick[uz(i)];
            if (o.note == v.note && o.tSamples == v.tSamples && o.gate == v.gate && o.tOffSamples == v.tOffSamples) twin = true;
        }
        if (twin) continue;
        int at = count;
        while (at > 0 && pick[uz(at - 1)]->age < v.age) --at;
        if (at >= kLiveMaxVoices) continue;
        for (int i = std::min(count, kLiveMaxVoices - 1); i > at; --i) pick[uz(i)] = pick[uz(i - 1)];
        pick[uz(at)] = &v;
        count = std::min(count + 1, kLiveMaxVoices);
    }
    s.count = static_cast<uint32_t>(count);
    for (int i = 0; i < count; ++i) {
        const Voice& v = *pick[uz(i)];
        LiveVoice& o = s.voice[uz(i)];
        o.id = static_cast<uint32_t>(v.age);
        o.note = v.note;
        o.gate = v.gate ? 1u : 0u;
        o.t = static_cast<float>(inv * static_cast<double>(v.tSamples));
        o.tOff = v.gate ? 0.0f : static_cast<float>(inv * static_cast<double>(v.tOffSamples));
        o.level = v.liveLevel;
        o.slot = v.liveSlot;
    }
    s.endedTotal = endedCount_;
    for (uint32_t i = 0; i < std::min<uint32_t>(endedCount_, kLiveMaxEnded); ++i) s.ended[uz(static_cast<int>(i))] = endedRing_[(endedCount_ - 1 - i) % kLiveMaxEnded];
    live_.publish(s);
}

// Tempo, transport and time signature from the host, once per call. While the host plays, its position wins (a jump
// larger than a millionth of a beat snaps the counter); when it stops, the counter runs on at the last known tempo.
void Synth::updateTransport(const HostInfo* host) {
    double pos = beatPosition();
    bool rebase = false;
    beatHeld_ = host && host->holdBeat;
    if (host) {
        if (host->tempoKnown && std::isfinite(host->bpm) && host->bpm >= 1.0 && host->bpm <= 999.0 && host->bpm != bpm_) {
            bpm_ = host->bpm;
            rebase = true;
        }
        if (host->beatsPerBar >= 1.0 && host->beatsPerBar <= 64.0) beatsPerBar_ = host->beatsPerBar;
        if (host->playing && host->positionKnown && std::isfinite(host->beatPosition) && std::fabs(host->beatPosition) < 1e9 &&
            std::fabs(host->beatPosition - pos) > 1e-6) {
            pos = host->beatPosition;
            rebase = true;
        }
    }
    if (rebase) {
        beatOrigin_ = pos;
        beatCount_ = 0;
        beatStep_ = bpm_ / 60.0 / sampleRate_;
    }
    bpmSet_.store(bpm_, std::memory_order_relaxed);
    fx_.setBpm(bpm_);
}

// Smoothed pitch bend in semitones for each sample of the chunk (one-pole, about 5 ms).
void Synth::computeBend(int n) {
    const float target = bendNorm_ * bendRange_;
    bendConst_ = bendCur_ == target;
    if (bendConst_) {
        std::fill(bendBuf_.begin(), bendBuf_.begin() + n, target);
        return;
    }
    float c = bendCur_;
    for (int i = 0; i < n; ++i) {
        c += (target - c) * bendCoef_;
        const float d = target - c;
        if (d < 2e-3f && d > -2e-3f) c = target;  // settle exactly (0.2 cent, inaudible): the float one-pole would stall short of the target
        bendBuf_[uz(i)] = c;
    }
    bendCur_ = c;
}

// Smoothed mod wheel for each sample of the chunk (`modwheel` input): one-pole with 10 ms, per sample like the morph positions,
// so the result does not depend on how process() is split. One state for all voices.
void Synth::computeMod(int n) {
    float* out = buf(inputBufs_, kInModwheel);
    const float target = modTarget_;
    if (modCur_ == target) {
        std::fill(out, out + n, target);
        return;
    }
    float c = modCur_;
    for (int i = 0; i < n; ++i) {
        c += (target - c) * modCoef_;
        const float d = target - c;
        if (d < 1e-4f && d > -1e-4f) c = target;  // settle exactly (0.01 %, inaudible): the float one-pole would stall short of the target
        out[i] = c;
    }
    modCur_ = c;
}

// freq = A4 * 2^((semis + step + bend - 69) / 12) for every sample; `step` is the Note-Index step in semitones (null = no
// Note-Index slot, then the same bits as without the term); the glide advances per sample. Without glide, with a settled
// bend and a constant step, one value for the whole chunk (the same expression, so the same bits).
void Synth::computeFreq(Voice& v, int n, const float* step) {
    float* fq = buf(inputBufs_, kInFreq);
    const bool stepConst = !step || std::all_of(step + 1, step + n, [step](float x) { return x == step[0]; });
    if (v.glideLeft == 0 && bendConst_ && stepConst) {
        const float f = a4_ * math::exp2(((step ? v.semis + step[0] : v.semis) + bendBuf_[0] - 69.0f) / 12.0f);
        std::fill(fq, fq + n, f);
        return;
    }
    for (int i = 0; i < n; ++i) {
        fq[i] = a4_ * math::exp2(((step ? v.semis + step[i] : v.semis) + bendBuf_[uz(i)] - 69.0f) / 12.0f);
        if (v.glideLeft > 0) {
            v.semis += v.glideStep;
            if (--v.glideLeft == 0) v.semis = v.semisTarget;
        }
    }
}

void Synth::renderChunk(float* left, float* right, int n) {
    std::fill(mixL_.begin(), mixL_.begin() + n, 0.0f);
    std::fill(mixR_.begin(), mixR_.begin() + n, 0.0f);

    // Beat counter (host position while playing, else the internal counter, see updateTransport).
    float* beat = buf(inputBufs_, kInBeat);
    float* beatFrac = buf(inputBufs_, kInBeatFrac);
    float* bar = buf(inputBufs_, kInBar);
    const float barMax = static_cast<float>(beatsPerBar_);
    for (int i = 0; i < n; ++i) {
        // beat, beat_frac and bar come from the double position, so they stay exact after hours of playing.
        const double b = beatOrigin_ + beatStep_ * static_cast<double>(beatCount_ + (beatHeld_ ? 0u : static_cast<uint64_t>(i)));
        beat[i] = static_cast<float>(b);
        const double fl = std::floor(b);
        const float f = static_cast<float>(b - fl);
        beatFrac[i] = f < 1.0f ? f : 0.99999994f;  // float rounding must not reach 1.0
        const double inBar = b - std::floor(b / beatsPerBar_) * beatsPerBar_;
        const float br = static_cast<float>(inBar);
        bar[i] = br < barMax ? br : std::nextafter(barMax, 0.0f);
    }
    if (!beatHeld_) beatCount_ += static_cast<uint64_t>(n);  // held (app transport stopped): beat stands still
    computeBend(n);
    computeMod(n);
    bypassChunk(n);

    for (Voice& v : voices_)
        if (v.active) {
            if (v.frozen) renderFrozenVoice(v, n);
            else renderVoice(v, n);
        }

    // Effects on the voice mix (nothing happens while all are off). The tail goes on after the notes end, so it lives here and
    // not in the voices.
    fx_.process(mixL_.data(), mixR_.data(), n);
    if (panicLeft_ > 0) {  // Panic: linear fade of everything that comes out of the effects, then clear their buffers
        const int m = std::min(n, panicLeft_);
        const float inv = 1.0f / static_cast<float>(panicTotal_);
        for (int i = 0; i < m; ++i) {
            const float g = static_cast<float>(panicLeft_ - i) * inv;
            mixL_[uz(i)] *= g;
            mixR_[uz(i)] *= g;
        }
        for (int i = m; i < n; ++i) mixL_[uz(i)] = mixR_[uz(i)] = 0.0f;
        panicLeft_ -= m;
        if (panicLeft_ == 0) fx_.clear();
    }

    markIfAudible(heard::kMix, mixL_.data(), n);
    markIfAudible(heard::kMix, mixR_.data(), n);

    // Output stage on the sum of all voices: master gain (smoothed per sample), DC filter (about 5 Hz, first order),
    // soft limiter. One DC filter on the bus instead of one per voice: the filter is linear, so the sum of the per-voice
    // results is the same, at 2 instead of up to 64 filters. The limiter has no look-ahead (no latency): below half the
    // ceiling it does nothing, above it bends smoothly (tanh) towards the ceiling and never passes it.
    double g = gainCur_;
    for (int i = 0; i < n; ++i) {
        if (g != gainTarget_) {
            g += (gainTarget_ - g) * gainCoef_;
            if (std::fabs(gainTarget_ - g) < 1e-6) g = gainTarget_;
        }
        gainBuf_[static_cast<size_t>(i)] = g;
    }
    gainCur_ = g;
    // Limiter share: 1 = limiter fully in, 0 = bypassed. Moves linearly by limStep_ per sample towards the target, so a
    // switch is a ~10 ms crossfade between the unlimited and the limited signal (no step in the waveform), and the ramp
    // advances per sample, so the result does not depend on how process() calls are split.
    double lm = limMix_;
    for (int i = 0; i < n; ++i) {
        if (lm != limTarget_) {
            lm += lm < limTarget_ ? limStep_ : -limStep_;
            lm = limTarget_ >= 1.0 ? (lm > 1.0 ? 1.0 : lm) : (lm < 0.0 ? 0.0 : lm);  // stop exactly at the target
        }
        limBuf_[static_cast<size_t>(i)] = static_cast<float>(lm);
    }
    limMix_ = lm;
    const bool guarded = guardMoving_;
    if (guarded) {
        float c = guardCur_;
        for (int i = 0; i < n; ++i) {
            if (c != guardTarget_) {
                c += (guardTarget_ - c) * (guardTarget_ < c ? guardDown_ : guardUp_);
                if (std::fabs(guardTarget_ - c) <= 1e-4f * guardTarget_) c = guardTarget_;
            }
            ceilBuf_[static_cast<size_t>(i)] = c;
        }
        guardCur_ = c;
        if (!guard_ && c == guardTarget_) guardMoving_ = false;
    }
    // While the old sound of a guard runs out, the DC filter forgets fast (3 ms): its rest must be gone before the ceiling rises.
    const double r = cutting_ || holding_ ? 1.0 - 1.0 / (0.003 * sampleRate_) : 1.0 - 2.0 * 3.14159265358979 * 5.0 / sampleRate_;
    const float ceiling = ceiling_;
    const float knee = 0.5f * ceiling;
    float* outs[2] = {left, right};
    float* mixes[2] = {mixL_.data(), mixR_.data()};
    bool over = false;
    for (int ch = 0; ch < 2; ++ch) {
        double x1 = dcX_[ch], y1 = dcY_[ch];
        for (int i = 0; i < n; ++i) {
            // Summing many huge voices can overflow float to infinity (or inf - inf = NaN). Clamp per sample, so the
            // filter state stays finite and the output does not depend on how process() calls are split. 1e30 is far
            // above any useful level and leaves room for the sum of 128 voices and the master gain.
            float m = mixes[ch][i];
            m = m > 1e30f ? 1e30f : (m < -1e30f ? -1e30f : m);
            if (m != m) m = 0.0f;
            const double x = m * gainBuf_[static_cast<size_t>(i)];
            const double y = x - x1 + r * y1;
            x1 = x;
            y1 = y;
            const float yf = static_cast<float>(y);
            const float a = std::fabs(yf);
            const float top = guarded ? ceilBuf_[static_cast<size_t>(i)] : ceiling;
            const float bend = guarded ? 0.5f * top : knee;
            over = over || (guarded && a > top);
            const float soft = bend + bend * math::tanh((a - bend) / bend);
            float o = a <= bend ? yf : (yf < 0.0f ? -soft : soft);
            o = o > top ? top : (o < -top ? -top : o);  // the ceiling is a hard guarantee, not only the tanh limit
            const float lmx = limBuf_[static_cast<size_t>(i)];
            if (lmx < 1.0f) o = lmx <= 0.0f ? yf : yf + lmx * (o - yf);  // bypassed or crossfading; at 1 the line above stays bit-identical
            o = (o - o == 0.0f) ? o : 0.0f;
            outs[ch][i] = o;
        }
        dcX_[ch] = std::isfinite(x1) ? x1 : 0.0;
        dcY_[ch] = std::isfinite(y1) ? y1 : 0.0;
        markIfAudible(heard::kOutput, outs[ch], n);
    }
    hot_ = over ? static_cast<int>(0.5 * sampleRate_) : std::max(0, hot_ - n);
    if (cutting_ && panicLeft_ == 0 &&
        std::none_of(voices_.begin(), voices_.end(), [this](const Voice& v) { return v.active && v.age <= cutAge_; })) {
        cutSettle_ -= n;
        if (cutSettle_ <= 0) cutting_ = false;  // the next call lets the ceiling rise
    }
    if (holding_ && !fx_.flushing() && std::none_of(voices_.begin(), voices_.end(), [](const Voice& v) { return v.active && v.stale; })) {
        holdSettle_ -= n;
        if (holdSettle_ <= 0) holding_ = false;
    }
}

// Slot bypass weights for this chunk: per slot a linear ramp of fixed step towards the target (a function of the sample count only).
void Synth::bypassChunk(int n) {
    for (int s = 0; s < kNumSlots; ++s) {
        const double target = (bypassTarget_ >> s) & 1u ? 1.0 : 0.0;
        double cur = bypassCur_[uz(s)];
        if (cur == target) {
            bypassFull_[uz(s)] = target == 1.0;
            bypassNone_[uz(s)] = target == 0.0;
            continue;
        }
        float* w = buf(bypassBufs_, s);
        for (int i = 0; i < n; ++i) {
            if (cur != target) {
                cur += cur < target ? bypassStep_ : -bypassStep_;
                cur = target >= 1.0 ? (cur > 1.0 ? 1.0 : cur) : (cur < 0.0 ? 0.0 : cur);
            }
            w[i] = static_cast<float>(cur);
        }
        bypassCur_[uz(s)] = cur;
        bypassFull_[uz(s)] = false;
        bypassNone_[uz(s)] = false;
    }
}

// Phase of an Osc slot in turns for the n samples of the chunk, written to the slot's own block (`ph` of that slot). `wake`
// (optional, one entry per sample): a value of 0 or more is the phase the slot takes at that sample, because it just woke up
// next to a partner (SPEC "Phasenabgleich"); a negative entry changes nothing.
void Synth::computePhase(Voice& v, int slot, int n, const float* pitch, const double* wake) {
    float* ph = buf(phaseBufs_, slot);
    float* inc = buf(work_, 2);
    // freq (note, glide and pitch bend) was computed for this chunk by renderVoice; unison detune is added here.
    const float* fq = buf(inputBufs_, kInFreq);
    if (pitch) {
        for (int i = 0; i < n; ++i) {
            float st = pitch[i];
            st = st < -120.0f ? -120.0f : (st > 120.0f ? 120.0f : st);
            inc[i] = static_cast<float>(fq[i] * v.detuneRatio / sampleRate_) * math::exp2(st * (1.0f / 12.0f));
        }
    } else {
        for (int i = 0; i < n; ++i) inc[i] = static_cast<float>(fq[i] * v.detuneRatio / sampleRate_);
    }
    double p = v.phase[uz(slot)];
    for (int i = 0; i < n; ++i) {
        if (wake && wake[i] >= 0.0) p = wake[i];
        ph[i] = static_cast<float>(p);
        const float d = inc[i] > 0.5f ? 0.5f : (inc[i] < -0.5f ? -0.5f : inc[i]);
        p += d;
        // Phase in turns stays in [0, 1). |d| <= 0.5, so one step is enough
        // (cheaper than floor(), which is a library call on plain x86-64).
        p = p >= 1.0 ? p - 1.0 : (p < 0.0 ? p + 1.0 : p);
    }
    v.phase[uz(slot)] = p;
}

// Runs a Shaper slot at 2^osLog2 times the sample rate, in pieces of at most kMaxBlock oversampled samples.
// Inputs from audio-rate slots are upsampled with the halfband cascade; all other varying inputs
// (gate, control-rate slots, freq, beat, ...) change slowly and are held for the factor's samples; `t` and `t_off`
// are computed exactly at the oversampled rate.
void Synth::runOversampled(Voice& v, int u, int n, float* out) {
    const Patch& p = *v.patch;
    const CompiledSlot& slot = *p.unit(u);
    const int log2 = slot.osLog2, factor = 1 << log2, m = kMaxBlock >> log2;
    float* srBuf = buf(osBufs_, kInSampleRate);
    std::fill(srBuf, srBuf + kMaxBlock, static_cast<float>(sampleRate_ * factor));  // spec decision 9
    for (int off = 0; off < n; off += m) {
        const int c = std::min(m, n - off);
        for (uint8_t id : slot.program.inputIds) {
            if (!isVarying(id)) continue;
            float* dst = buf(osBufs_, id);
            const float* src = audioCtx_.inputs[id] + off;
            // Audio-rate sources (slots, node outputs of the audio group) go through the up-sampling filter, one per source.
            int source = -1;
            if (isSlotInput(id)) source = p.slots[id - kInSlot0].audioRate ? id - kInSlot0 : -1;
            else if (id >= kInMorph0 && id < kInMorph0 + kNumMorphs) source = p.morphs[id - kInMorph0].audioRate ? kNumSlots + (id - kInMorph0) : -1;
            else if (id == kInXy) source = p.xy.audioRate ? kNumSlots + kNumMorphs : -1;
            if (source >= 0)
                osUp(v.osUp[uz(u)][uz(source)], log2, src, c, dst);
            else if (id == kInT || (id == kInTOff && !v.gate)) {
                // Time is exact at the oversampled rate (not a held copy): sample j of this piece is
                // (base samples so far * factor + j) / (sr * factor).
                const uint64_t base = (id == kInT ? v.tSamples : v.tOffSamples) * static_cast<uint64_t>(factor) + static_cast<uint64_t>(off) * static_cast<uint64_t>(factor);
                const double dtFine = 1.0 / (sampleRate_ * factor);
                for (int j = 0; j < c * factor; ++j) dst[j] = static_cast<float>(dtFine * static_cast<double>(base + static_cast<uint64_t>(j)));
            } else
                for (int i = 0; i < c; ++i)
                    for (int k = 0; k < factor; ++k) dst[i * factor + k] = src[i];
        }
        // Knobs that a parameter morph moves: held copies of their per-sample values, in place of the uniform block.
        const float* saved[kNumKnobs];
        for (int o = 0; o < overrideCount_; ++o) {
            const int id = kInKnob0 + overrideKnob_[o];
            float* dst = buf(osBufs_, id);
            const float* src = buf(knobMorph_, overrideKnob_[o]) + off;
            for (int i = 0; i < c; ++i)
                for (int k = 0; k < factor; ++k) dst[i * factor + k] = src[i];
            saved[o] = osCtx_.inputs[id];
            osCtx_.inputs[id] = dst;
        }
        osCtx_.dt = 1.0 / (sampleRate_ * factor);
        execute(slot.program, osCtx_, c * factor, osOut_.data(), mode_, math_, &v.adaa[uz(u)], v.ops[uz(u)].data());
        for (int o = 0; o < overrideCount_; ++o) osCtx_.inputs[kInKnob0 + overrideKnob_[o]] = saved[o];
        if (sanitize(osOut_.data(), c * factor) && u < kNumSlots) callBad_ |= 1u << u;
        osDown(v.osDown[uz(u)], log2, osOut_.data(), c, out + off);
    }
    sanitize(out, n);
}

// Runs a control-rate unit (a slot, or the control formula or parameter morph of a node) at the ticks of this chunk: gathers the
// varying inputs at the tick positions and evaluates the program into tickVals_ (one value per tick). `keepRaw`: leave NaN and
// infinity in the values (a node's control formula decides for itself what they mean).
void Synth::evalTicks(Voice& v, int u, int numTicks, const int* tickPos) {
    const Patch& p = *v.patch;
    const CompiledSlot& slot = *p.unit(u);
    for (uint8_t id : slot.program.inputIds) {
        if (!isVarying(id)) continue;
        const float* src = audioCtx_.inputs[id];
        float* dst = buf(ctrlBufs_, id);
        // A control-rate source slot is read at its tick values, not through its interpolation.
        if (isSlotInput(id) && !p.slots[id - kInSlot0].audioRate && p.slotMode[id - kInSlot0] != SlotMode::ParamOnly)
            std::memcpy(dst, buf(tickVals_, id - kInSlot0), sizeof(float) * static_cast<size_t>(numTicks));
        else
            for (int k = 0; k < numTicks; ++k) dst[k] = src[tickPos[k]];
    }
    // Knobs that a parameter morph moves: their value at each tick.
    const float* saved[kNumKnobs];
    for (int o = 0; o < overrideCount_; ++o) {
        const int id = kInKnob0 + overrideKnob_[o];
        float* dst = buf(ctrlBufs_, id);
        const float* src = buf(knobMorph_, overrideKnob_[o]);
        for (int k = 0; k < numTicks; ++k) dst[k] = src[tickPos[k]];
        saved[o] = ctrlCtx_.inputs[id];
        ctrlCtx_.inputs[id] = dst;
    }
    float* vals = buf(tickVals_, u);
    execute(slot.program, ctrlCtx_, numTicks, vals, mode_, math_, nullptr, v.ops[uz(u)].data());
    for (int o = 0; o < overrideCount_; ++o) ctrlCtx_.inputs[kInKnob0 + overrideKnob_[o]] = saved[o];
    if ((u < kNumSlots || ((u - kNumSlots) & 1) == 0) && sanitize(vals, numTicks) && u < kNumSlots) callBad_ |= 1u << u;  // the control formula of a node (odd) keeps NaN and infinity
}

// The Note-Index slot (SPEC 1.0.7). Its value is rounded to a whole number (half away from zero, like round()) at every
// control tick and then held until the next tick: no interpolation, because a ramp between two steps would play the
// notes in between. Returns the pitch step in semitones for every sample of the chunk (scale.h), and fills the slot's
// own output (the held integer) for slots that read it. The step is recomputed at the start of every chunk and at every
// tick, so it follows a Legato note change at once and does not depend on how process() is split.
const float* Synth::runNoteIndex(Voice& v, int n, const int* tickPos, int numTicks) {
    const Patch& p = *v.patch;
    const int s = p.noteSlot;
    float* held = buf(slotOut_, s);
    float* step = buf(work_, 3);
    if (bypassFull_[uz(s)]) {  // bypassed: plain note, the held index is 0 (nothing is evaluated)
        float* vals0 = buf(tickVals_, s);
        std::fill(vals0, vals0 + numTicks, 0.0f);
        std::fill(held, held + n, 0.0f);
        std::fill(step, step + n, 0.0f);
        v.noteIdx = 0;
        return step;
    }
    if (numTicks > 0) evalTicks(v, s, numTicks, tickPos);
    float* vals = buf(tickVals_, s);
    // The sounding pitch stays inside the MIDI range 0..127 (a huge step would otherwise reach absurd frequencies).
    auto offset = [&] {
        const int o = scale::stepOffset(p.scale, p.scaleRoot, v.note, v.noteIdx);
        return static_cast<float>(std::clamp(v.note + o, 0, 127) - v.note);
    };
    float cur = offset();
    int k = 0;
    for (int i = 0; i < n; ++i) {
        if (k < numTicks && tickPos[k] == i) {
            const float r = vals[k];  // finite (sanitized); clamp before the cast
            const float c = r > 1000.0f ? 1000.0f : (r < -1000.0f ? -1000.0f : r);
            v.noteIdx = static_cast<int>(std::round(c));
            vals[k] = static_cast<float>(v.noteIdx);
            cur = offset();
            ++k;
        }
        held[i] = static_cast<float>(v.noteIdx);
        step[i] = cur;
    }
    if (!bypassNone_[uz(s)]) {  // fading: the pitch step (and the index others read) moves to the neutral value 0
        const float* w = buf(bypassBufs_, s);
        for (int i = 0; i < n; ++i) held[i] -= w[i] * held[i], step[i] -= w[i] * step[i];
        float* tv = buf(tickVals_, s);
        for (int j = 0; j < numTicks; ++j) tv[j] -= w[tickPos[j]] * tv[j];
    }
    return step;
}

void Synth::renderVoice(Voice& v, int n) {
    const Patch& p = *v.patch;
    const double dt = 1.0 / sampleRate_;

    // Varying inputs.
    float* tB = buf(inputBufs_, kInT);
    float* gateB = buf(inputBufs_, kInGate);
    float* tOffB = buf(inputBufs_, kInTOff);
    for (int i = 0; i < n; ++i) tB[i] = static_cast<float>(dt * static_cast<double>(v.tSamples + static_cast<uint64_t>(i)));
    std::fill(gateB, gateB + n, v.gate ? 1.0f : 0.0f);
    if (v.gate)
        std::fill(tOffB, tOffB + n, 0.0f);
    else
        for (int i = 0; i < n; ++i) tOffB[i] = static_cast<float>(dt * static_cast<double>(v.tOffSamples + static_cast<uint64_t>(i)));

    // Uniform inputs, broadcast only if some slot reads them. An oversampled slot reads n * factor
    // entries of them, so fill that many (a short chunk must not read stale values).
    int maxOs = 0;
    for (const CompiledSlot& sl : p.slots) maxOs = std::max(maxOs, sl.osLog2);
    const int fillN = std::min(kMaxBlock, n << maxOs);
    for (uint8_t id : p.uniformInputs) {
        float value = 0.0f;
        if (id == kInNote) value = static_cast<float>(v.note);
        else if (id == kInVel) value = v.velocity;
        else if (id == kInSampleRate) value = static_cast<float>(sampleRate_);
        else if (id >= kInKnob0 && id < kInKnob0 + kNumKnobs) {
            value = liveKnob(p, id - kInKnob0);
        }
        else if (id >= kInMacro0 && id < kInMacro0 + kNumMacros) value = macros_[id - kInMacro0];
        float* b = buf(inputBufs_, id);
        std::fill(b, b + fillN, value);
    }

    // Control ticks inside this chunk.
    numTicks_ = 0;
    for (int pos = v.ticksIn; pos < n; pos += controlPeriod_) tickPos_[numTicks_++] = pos;
    const int* tickPos = tickPos_;
    const int numTicks = numTicks_;

    // xy_x and xy_y first: the Note-Index slot may read them. The other node work needs `freq`, so it comes after.
    nodesBegin(v, n);

    // Note-Index first (after the uniform inputs it may read): its step is part of the pitch (`freq`) that every other slot sees.
    const float* step = p.noteSlot >= 0 ? runNoteIndex(v, n, tickPos, numTicks) : nullptr;
    computeFreq(v, n, step);

    // Quirk kept from the first engine (the reference renders depend on it): the first control tick of a voice is "first" for
    // the first control slot only; the others start their ramp from 0.
    firstTick_ = !v.ctrlStarted;

    // Morph nodes whose position does not wait for slots: positions and weights now, so that a slot that only they read can
    // be skipped when its weight is 0. The others (control formula reads slots or morph nodes) run when something needs them.
    for (int node = 0; node < kNumMorphs; ++node)
        if (p.morphs[uz(node)].present && !p.morphs[uz(node)].failed && !p.morphs[uz(node)].controlNeedsSlots) prepareNode(v, node, n);
    prepareNode(v, kNumMorphs, n);

    const int numSlots = static_cast<int>(p.slots.size());
    for (int s = 0; s < numSlots; ++s) ensureSlot(v, s, n);
    finishNodes(v, n);
    // The live recording (live.h): the last sample of every slot that was evaluated normally in this chunk. Slots that sleep or that
    // only a morph node reads keep their last value (their block holds stale data from another voice).
    if (n > 0)
        for (int s = 0; s < numSlots && s < kLiveSlots; ++s) {
            if (p.slots[uz(s)].role != Role::NoteIndex && p.slotMode[uz(s)] != SlotMode::Normal) continue;
            const float x = buf(slotOut_, s)[n - 1];
            v.liveSlot[uz(s)] = std::isfinite(x) ? x : 0.0f;
        }
    if (numTicks > 0) v.ctrlStarted = true;
    v.ticksIn = (numTicks > 0 ? tickPos[numTicks - 1] + controlPeriod_ : v.ticksIn) - n;

    // Signal path: last Osc/Shaper slot -> filter -> gate -> amp -> fade.
    float* sig = buf(work_, 0);
    std::memcpy(sig, buf(slotOut_, p.signalSlot), sizeof(float) * static_cast<size_t>(n));
    // "Kein Ton?": note how far the signal of this voice gets. Reads only; a voice that just fades out says nothing.
    const bool listen = !v.fading;
    if (listen) {
        callFlags_ |= heard::kVoice;
        for (int s = 0; s < numSlots && s < kNumSlots; ++s)
            if (p.slots[uz(s)].role == Role::Osc && p.slotMode[uz(s)] == SlotMode::Normal && !((callOsc_ >> s) & 1u) && audible(buf(slotOut_, s), n))
                callOsc_ |= 1u << s;
        markIfAudible(heard::kSignal, sig, n);
    }

    const bool filterOff = p.filterSlot >= 0 && bypassFull_[uz(p.filterSlot)];
    if (filterOff) {
        v.ic1 = v.ic2 = 0.0;  // bypassed: the signal passes unchanged; the state is cleared, switching on starts from silence in the filter
        v.resonanceInit = false;
    } else if (p.filterSlot >= 0) {
        // Fading in or out of bypass: keep the dry signal, the result crossfades below.
        const bool fadeF = !bypassNone_[uz(p.filterSlot)];
        float* dry = buf(work_, 2);
        if (fadeF) std::memcpy(dry, sig, sizeof(float) * static_cast<size_t>(n));
        // TPT state-variable filter (stable under fast cutoff changes). Resonance 0..1 -> damping k = 2 - 2 * min(res, 0.98),
        // so Q runs from 0.5 to 25: it never self-oscillates, the poles stay inside the unit circle for every cutoff.
        const float* fc = buf(slotOut_, p.filterSlot);  // semitones relative to the played note
        float* g = buf(work_, 1);
        const float* fq = buf(inputBufs_, kInFreq);
        const float nyq = static_cast<float>(0.45 * sampleRate_);
        const float piOverSr = static_cast<float>(3.14159265358979 / sampleRate_);
        // Cutoff and pitch usually stand still over a chunk (a fixed cutoff, no glide, no bend): then one coefficient
        // does for all samples. Equal inputs give the same bits, so this changes no sample.
        int m = 1;
        while (m < n && fc[m] == fc[0] && fq[m] == fq[0]) ++m;
        m = m == n ? 1 : n;  // how many coefficients to compute
        // Damping: constant, or (a macro drives the resonance) following the macro with a 10 ms one-pole, per sample, so host
        // steps do not zipper. The TPT form stays stable while k changes, and its states do not scale with k.
        const auto damping = [](double res) { return 2.0 - 2.0 * std::min(0.98, res); };
        double k = damping(static_cast<double>(p.filterResonance));
        const double* ks = nullptr;  // one value per sample while the resonance is on its way
        if (const MacroBind& r = p.resonanceMacro; r.macro >= 0) {
            float pos = macros_[uz(r.macro)];
            pos = pos > 0.0f ? (pos < 1.0f ? pos : 1.0f) : 0.0f;  // NaN counts as 0
            const double target = static_cast<double>(r.lo + pos * (r.hi - r.lo));
            if (!v.resonanceInit) v.resonance = target, v.resonanceInit = true;
            k = damping(target);
            if (v.resonance != target) {
                double* out = coef_.data() + 3 * kMaxBlock;
                for (int i = 0; i < n; ++i) {
                    v.resonance += posCoef_ * (target - v.resonance);
                    if (std::fabs(target - v.resonance) < 1.0e-9) v.resonance = target;  // arrived: constant again
                    out[i] = damping(v.resonance);
                }
                ks = out;
                m = n;
            }
        } else {
            v.resonanceInit = false;  // bound again later: start at the new target, not at an old value
        }
        for (int i = 0; i < m; ++i) {
            const float st = fc[i] < -120.0f ? -120.0f : (fc[i] > 120.0f ? 120.0f : fc[i]);
            float f = fq[i] * math::exp2(st * (1.0f / 12.0f));  // keytracking (with bend and glide), no unison detune
            f = f < 20.0f ? 20.0f : (f > nyq ? nyq : f);
            const float w = f * piOverSr;
            g[i] = math::sin(w) / math::cos(w);
        }
        const FilterType type = p.filterType;
        // Coefficients first (vectorizable), then the serial filter loop.
        double* a1s = coef_.data();
        double* a2s = a1s + kMaxBlock;
        double* a3s = a2s + kMaxBlock;
        for (int i = 0; i < m; ++i) {
            const double gg = g[i];
            const double a1 = 1.0 / (1.0 + gg * (gg + (ks ? ks[i] : k)));
            a1s[i] = a1;
            a2s[i] = gg * a1;
            a3s[i] = gg * a2s[i];
        }
        // No magnitude cut-off at the end of a chunk (it would depend on where chunks end); flush-to-zero handles denormals.
        if (m < n) {
            std::fill(a1s + m, a1s + n, a1s[0]);
            std::fill(a2s + m, a2s + n, a2s[0]);
            std::fill(a3s + m, a3s + n, a3s[0]);
        }
        double ic1 = v.ic1, ic2 = v.ic2;
        for (int i = 0; i < n; ++i) {
            const double a1 = a1s[i], a2 = a2s[i], a3 = a3s[i];
            const double v3 = sig[i] - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            // Low-pass v2, band-pass k*v1 (gain 1 at the cutoff), high-pass x - k*v1 - v2.
            const double kv1 = (ks ? ks[i] : k) * v1;
            sig[i] = static_cast<float>(type == FilterType::LowPass ? v2 : (type == FilterType::BandPass ? kv1 : sig[i] - kv1 - v2));
        }
        v.ic1 = std::isfinite(ic1) ? ic1 : 0.0;
        v.ic2 = std::isfinite(ic2) ? ic2 : 0.0;
        sanitize(sig, n);
        if (fadeF) {
            const float* w = buf(bypassBufs_, p.filterSlot);
            for (int i = 0; i < n; ++i) sig[i] += w[i] * (dry[i] - sig[i]);
        }
    }

    if (listen) markIfAudible(heard::kFiltered, sig, n);

    if (p.gateSlot >= 0) {
        const float* gt = buf(slotOut_, p.gateSlot);
        for (int i = 0; i < n; ++i) sig[i] *= std::clamp(gt[i], 0.0f, 1.0f);
    }

    if (listen) markIfAudible(heard::kGated, sig, n);

    // The voice ends at a sample position that depends only on the voice's own history, never on
    // where this chunk ends: `end` is the number of samples of this chunk that still count.
    if (!v.gate && p.ampSlot >= 0 && ((bypassTarget_ >> p.ampSlot) & 1u)) startFade(v);  // the Amp was switched off while the voice released
    int end = n;
    bool ends = false;
    // A varying start phase may begin anywhere in the wave. The gain therefore never rises faster than from 0 to 1 over
    // the first control period (about 0.7 ms). An Amp that already ramps there, or rises more slowly, is not changed.
    const uint64_t rise = p.varyingStartPhase ? static_cast<uint64_t>(controlPeriod_) : 0u;
    const auto riseCap = [&](int i) { return static_cast<float>(v.tSamples + static_cast<uint64_t>(i) + 1u) / static_cast<float>(rise); };
    const uint64_t offLimit = static_cast<uint64_t>(30.0 * sampleRate_), offMin = static_cast<uint64_t>(0.01 * sampleRate_);
    if (p.ampSlot >= 0) {
        const float* amp = buf(slotOut_, p.ampSlot);
        for (int i = 0; i < n; ++i) {
            const float a = std::clamp(amp[i], 0.0f, 1.0f);
            sig[i] *= v.tSamples + static_cast<uint64_t>(i) < rise ? std::min(a, riseCap(i)) : a;
            v.quiet = a < 1e-5f ? v.quiet + 1 : 0;
            if (!ends && !v.gate && v.quiet >= quietSamples_ && v.tOffSamples + static_cast<uint64_t>(i) + 1 > offMin) end = i + 1, ends = true;
        }
        v.liveLevel = n > 0 ? std::clamp(amp[n - 1], 0.0f, 1.0f) : v.liveLevel;
        if (listen && !(callFlags_ & heard::kAmpOpen) && std::any_of(amp, amp + n, [](float a) { return a > kAudibleLevel; }))
            callFlags_ |= heard::kAmpOpen;  // a negative Amp counts as 0 in the sound, and here too
    } else {
        for (int i = 0; i < n && v.tSamples + static_cast<uint64_t>(i) < rise; ++i) sig[i] *= riseCap(i);
    }
    if (listen) {
        if (p.ampSlot < 0) callFlags_ |= heard::kAmpOpen;
        markIfAudible(heard::kAfterAmp, sig, n);
    }
    if (!v.gate && v.tOffSamples + static_cast<uint64_t>(n) > offLimit) {
        end = std::min(end, static_cast<int>(offLimit > v.tOffSamples ? offLimit - v.tOffSamples + 1 : 1));
        ends = true;
    }

    // Fade-out of a stolen or replaced voice: exactly v.fadeTotal samples, raised cosine (gain 1 at the first sample, slope 0 at both
    // ends, so no kink), a function of the sample count only, so it does not depend on the block size. The gain is applied
    // to the output of the voice (after the unison crossover and panning), not to its input: the crossover keeps a tail of
    // a few ms, and a voice that is freed while the tail is still in the filter would be cut off with a step.
    float* fade = nullptr;
    if (v.fading) {
        fade = buf(work_, 1);  // free again: the filter coefficients are done
        const float w = math::kPi / static_cast<float>(v.fadeTotal);
        for (int i = 0; i < n && v.fadeLeft > 0; ++i) {
            fade[i] = 0.5f + 0.5f * math::cos(w * static_cast<float>(v.fadeTotal - v.fadeLeft));
            if (--v.fadeLeft == 0) {
                end = std::min(end, i + 1);
                ends = true;
            }
        }
        for (int i = std::max(0, end); i < n; ++i) fade[i] = 0.0f;  // not mixed (i >= end), but keep the buffer defined
    }

    const float gl = v.panL * v.level;
    const float gr = v.panR * v.level;
    if (v.split) {
        // Unison spread only above 120 Hz: a Linkwitz-Riley crossover (two Butterworth stages) splits the voice. The low
        // part goes to both channels with the same gain, the high part is panned. Low and high add up to an allpass, so the
        // level stays flat. The first stage serves both branches (its low-pass and high-pass outputs).
        const double a1 = xoA1_, a2 = xoA2_, a3 = xoA3_, k = 1.4142135623730951;
        double* st = v.xo.data();
        const float gm = v.lowGain;
        for (int i = 0; i < end; ++i) {
            const double x = sig[i];
            double lp1, hp1, lp2, hp2;
            auto stage = [&](double* s2, double in, double& lp, double& hp) {
                const double v3 = in - s2[1];
                const double v1 = a1 * s2[0] + a2 * v3;
                const double v2 = s2[1] + a2 * s2[0] + a3 * v3;
                s2[0] = 2.0 * v1 - s2[0];
                s2[1] = 2.0 * v2 - s2[1];
                lp = v2;
                hp = in - k * v1 - v2;
            };
            double unused;
            stage(st, x, lp1, hp1);
            stage(st + 2, lp1, lp2, unused);
            stage(st + 4, hp1, unused, hp2);
            const float lo = static_cast<float>(lp2), hi = static_cast<float>(hp2);
            const float f = fade ? fade[i] : 1.0f;
            mixL_[uz(i)] += (lo * gm + hi * gl) * f;
            mixR_[uz(i)] += (lo * gm + hi * gr) * f;
        }
        for (double& d : v.xo) d = std::isfinite(d) ? d : 0.0;
    } else {
        for (int i = 0; i < end; ++i) {
            const float f = fade ? fade[i] : 1.0f;
            mixL_[uz(i)] += sig[i] * gl * f;
            mixR_[uz(i)] += sig[i] * gr * f;
        }
    }

    v.tSamples += static_cast<uint64_t>(n);
    if (!v.gate) v.tOffSamples += static_cast<uint64_t>(n);
    if (ends) {
        noteEnded(v, v.tSamples - static_cast<uint64_t>(n) + static_cast<uint64_t>(std::max(end, 0)));
        freeVoice(v);
    }
}

// A voice ended (silence after its release, the 30 s limit, or the end of a steal fade): the live recording marks the place.
void Synth::noteEnded(const Voice& v, uint64_t tEndSamples) noexcept {
    LiveEnd& e = endedRing_[endedCount_ % kLiveMaxEnded];
    e.id = static_cast<uint32_t>(v.age);
    e.t = static_cast<float>(static_cast<double>(tEndSamples) / sampleRate_);
    ++endedCount_;
}

}  // namespace sqn
