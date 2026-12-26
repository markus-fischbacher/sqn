#include "sqn/number_knob.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>

#include "sqn/engine.h"
#include "sqn/json.h"
#include "sqn/ops.h"

namespace sqn {

namespace {

// ---------------------------------------------------------------- do two programs compute the same bits?

// Every value a program computes as a number in a shared table: the same number means the same calculation on the same inputs.
// A calculation on fixed numbers alone is carried out (with the engine's own math), as the compiler does when it reads a
// formula. So a program that reads a knob and one that has the number written out meet in the same entry exactly when the
// knob gives the same bits.
class Values {
public:
    int number(float v) {
        const int id = entry({0, std::bit_cast<uint32_t>(v), 0, 0, 0, 0});
        fixed_[id] = v;
        return id;
    }
    int input(int id) { return entry({1, static_cast<uint32_t>(id), 0, 0, 0, 0}); }
    // `state`: which operator with memory this is (-1: none). `bad` is set when a calculation on fixed numbers has no finite
    // result: the compiler writes 0 there, the running sound would not.
    int apply(Op op, int n, int a, int b, int c, int state, bool& bad) {
        const bool allFixed = fixed_.count(a) && (n < 2 || fixed_.count(b)) && (n < 3 || fixed_.count(c));
        if (allFixed && state < 0 && op != Op::Mtof && op != Op::Ftom && op != Op::TanhAdaa && op != Op::ClampAdaa) {
            const float v = Ops<SqnMath>::apply(op, fixed_[a], n > 1 ? fixed_[b] : 0.0f, n > 2 ? fixed_[c] : 0.0f);
            if (!std::isfinite(v)) bad = true;
            return number(std::isfinite(v) ? v : 0.0f);
        }
        return entry({2 + static_cast<uint32_t>(op), static_cast<uint32_t>(a), static_cast<uint32_t>(n > 1 ? b + 1 : 0), static_cast<uint32_t>(n > 2 ? c + 1 : 0),
                      static_cast<uint32_t>(state + 1), 0});
    }

private:
    using Key = std::array<uint32_t, 6>;
    int entry(const Key& k) { return ids_.emplace(k, static_cast<int>(ids_.size())).first->second; }
    std::map<Key, int> ids_;
    std::map<int, float> fixed_;
};

int resultOf(Values& values, const Program& p, int knobInput, float knobValue, bool& bad) {
    std::vector<int> operand(static_cast<size_t>(p.numOperands()), 0);
    for (size_t i = 0; i < p.inputIds.size(); ++i)
        operand[i] = p.inputIds[i] == knobInput ? values.number(knobValue) : values.input(p.inputIds[i]);
    for (size_t j = 0; j < p.constants.size(); ++j) operand[static_cast<size_t>(p.firstConst()) + j] = values.number(p.constants[j]);
    int state = 0;
    for (const Instr& in : p.code) {
        const int n = opArity(in.op);
        const int a = n > 0 ? operand[in.a] : 0;  // noise() and pink() read nothing
        operand[in.dst] = in.op == Op::Copy ? a
                                            : values.apply(in.op, n, a, n > 1 ? operand[in.b] : 0, n > 2 ? operand[in.c] : 0, isStateful(in.op) ? state : -1, bad);
        if (isStateful(in.op)) ++state;
    }
    return operand[p.result];
}

bool sameSound(const Program& written, const Program& withKnob, int knobInput, float value) {
    if (written.stateful != withKnob.stateful || written.randomCall != withKnob.randomCall || written.numAdaa != withKnob.numAdaa || written.slow != withKnob.slow)
        return false;
    Values values;
    bool bad = false;
    const int a = resultOf(values, written, -1, 0.0f, bad);
    bad = false;
    const int b = resultOf(values, withKnob, knobInput, value, bad);
    return a == b && !bad;
}

// The patch as the engine gets it, with other slots that have errors replaced by "0" (they stay as they are either way).
PatchCompileResult compileAround(const Document& d, SlotId edited, bool& editedBroken) {
    PatchDef def = toPatchDef(d);
    const int at = d.slotIndex(edited);
    PatchCompileResult res;
    for (int round = 0; round < 3; ++round) {
        res = compilePatch(def);
        if (res.patch) break;
        bool replaced = false;
        for (const SlotError& e : res.errors) {
            if (e.slot == at) editedBroken = true;
            else if (e.slot >= 0 && e.slot < static_cast<int>(def.slots.size()) && def.slots[static_cast<size_t>(e.slot)].formula != "0") {
                def.slots[static_cast<size_t>(e.slot)].formula = "0";
                replaced = true;
            }
        }
        if (editedBroken || !replaced) break;
    }
    return res;
}

const CompiledNode& node(const Patch& p, int i) { return i < kNumMorphs ? p.morphs[static_cast<size_t>(i)] : p.xy; }

}  // namespace

int numberAt(std::string_view formula, size_t pos) {
    const FormulaScan scan = scanFormula(formula);
    int behind = -1;
    for (size_t i = 0; i < scan.literals.size(); ++i) {
        const size_t from = static_cast<size_t>(scan.literals[i].pos), to = from + static_cast<size_t>(scan.literals[i].len);
        if (pos >= from && pos < to) return static_cast<int>(i);
        if (pos == to) behind = static_cast<int>(i);
    }
    return behind;
}

std::bitset<kNumKnobs> formulaKnobs(const Document& d) {
    std::bitset<kNumKnobs> used;
    auto reads = [&](const std::string& f) {
        size_t i = 0;
        auto word = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; };
        while (i < f.size()) {
            if (!word(f[i])) {
                ++i;
                continue;
            }
            const size_t from = i;
            while (i < f.size() && word(f[i])) ++i;
            if (i - from < 2 || i - from > 3 || f[from] != 'k') continue;
            int n = 0;
            for (size_t k = from + 1; k < i; ++k) n = f[k] >= '0' && f[k] <= '9' ? n * 10 + (f[k] - '0') : kNumKnobs + 1;
            if (n >= 1 && n <= kNumKnobs) used.set(static_cast<size_t>(n - 1));
        }
    };
    for (const SlotDoc& s : d.slots) reads(s.formula);
    for (const MorphDoc& m : d.morphs) reads(m.control);
    return used;
}

std::vector<int> freeKnobs(const Document& d) {
    std::bitset<kNumKnobs> used = formulaKnobs(d);
    for (const ConstBinding& b : d.bindings) used[static_cast<size_t>(b.knob)] = true;
    for (const MacroBinding& b : d.macroBindings) used[static_cast<size_t>(b.knob)] = true;
    for (int k : d.locks.knobs)
        if (k >= 0 && k < kNumKnobs) used[static_cast<size_t>(k)] = true;
    std::vector<int> out;
    for (int k = 0; k < kNumKnobs; ++k)
        if (!used[static_cast<size_t>(k)] && d.knobs[static_cast<size_t>(k)] == ParamDoc{}) out.push_back(k);
    return out;
}

NumberKnobPlan planNumberKnob(const Document& d, SlotId slot, int number) {
    NumberKnobPlan plan;
    auto refuse = [&](NumberKnobIssue why) {
        plan.issue = why;
        plan.command.reset();
        return plan;
    };
    const int at = d.slotIndex(slot);
    if (at < 0) return refuse(NumberKnobIssue::NoNumber);
    const std::string& text = d.slots[static_cast<size_t>(at)].formula;
    const FormulaScan scan = scanFormula(text);
    if (number < 0 || number >= static_cast<int>(scan.literals.size())) return refuse(NumberKnobIssue::NoNumber);
    const auto span = scan.literals[static_cast<size_t>(number)];
    plan.number = text.substr(static_cast<size_t>(span.pos), static_cast<size_t>(span.len));
    for (const ConstBinding& b : d.bindings)
        if (b.slot == slot && b.ordinal == number) {
            plan.knob = b.knob;
            return refuse(NumberKnobIssue::AlreadyKnob);
        }

    bool broken = false;
    const PatchCompileResult before = compileAround(d, slot, broken);
    if (broken || !before.patch) return refuse(NumberKnobIssue::FormulaError);

    const std::vector<int> pool = freeKnobs(d);
    if (pool.empty()) return refuse(NumberKnobIssue::NoFreeKnob);
    const int knob = pool.front();

    // The value the compiler reads from this text.
    const float value = static_cast<float>(json::parseNumber(plan.number));
    if (!(value <= kMaxKnobAbs)) return refuse(NumberKnobIssue::TooLarge);
    // The range: the one of every number that becomes a knob (rangeFor, 0..1 or 0..10^n). The host keeps the knob as 0..1 of
    // that range; where this would not give back the same bits, the next power of two is the upper end (dividing by it is exact).
    ParamDoc range = rangeFor(value);
    if (mapFromNorm(range.min, range.max, mapToNorm(range.min, range.max, value)) != value) {
        float top = 1.0f;
        while (top < value) top *= 2.0f;
        range.max = top;
        if (top > kMaxKnobAbs || mapFromNorm(range.min, top, mapToNorm(range.min, top, value)) != value) return refuse(NumberKnobIssue::TooLarge);
    }

    plan.value = value;
    plan.knob = knob;
    plan.formula = text.substr(0, static_cast<size_t>(span.pos)) + "k" + std::to_string(knob + 1) + text.substr(static_cast<size_t>(span.pos + span.len));

    // The knobs of the numbers behind this one move up by one place: the number is gone from the count.
    std::vector<Command> items;
    std::vector<ConstBinding> behind;
    for (const ConstBinding& b : d.bindings)
        if (b.slot == slot && b.ordinal > number && b.ordinal < static_cast<int>(scan.literals.size())) behind.push_back(b);
    for (const ConstBinding& b : behind) items.push_back(UnbindConstant{b.id});
    items.push_back(SetFormula{slot, plan.formula});
    std::sort(behind.begin(), behind.end(), [](const ConstBinding& a, const ConstBinding& b) { return a.ordinal < b.ordinal; });
    for (const ConstBinding& b : behind) items.push_back(BindConstant{b.id, slot, b.ordinal - 1, b.knob});
    items.push_back(SetParamRange{ParamKind::Knob, knob, range.min, range.max, value, value});

    // Try it on a copy and compare what the engine would get. Two choices SQN makes by itself are written down if they would
    // turn out differently now: the oversampling of a Shaper and the mix of a morph node or the pad.
    const Patch& a = *before.patch;
    for (int round = 0; round < 3; ++round) {
        Document next = d;
        if (!applyCommand(next, makeBatch(items)).ok) return refuse(NumberKnobIssue::FormulaError);
        bool nowBroken = false;
        const PatchCompileResult after = compileAround(next, slot, nowBroken);
        if (!after.patch) {
            const bool cost = std::any_of(after.errors.begin(), after.errors.end(), [](const SlotError& e) { return e.diag.id == ErrorId::PatchTooExpensive; });
            return refuse(nowBroken && !cost ? NumberKnobIssue::Calculation : NumberKnobIssue::TooExpensive);
        }
        const Patch& b = *after.patch;
        if (a.slots.size() != b.slots.size()) return refuse(NumberKnobIssue::Calculation);
        const size_t u = static_cast<size_t>(at);
        if (!sameSound(a.slots[u].program, b.slots[u].program, kInKnob0 + knob, value) || a.slots[u].audioRate != b.slots[u].audioRate)
            return refuse(NumberKnobIssue::Calculation);
        std::vector<Command> fix;
        if (a.slots[u].osLog2 != b.slots[u].osLog2) {
            fix.push_back(SetSlotOption{slot, SlotOption::Oversample, 1 << a.slots[u].osLog2});
            plan.pinnedOversampling = true;
        }
        for (int i = 0; i <= kNumMorphs; ++i) {
            const CompiledNode &x = node(a, i), &y = node(b, i);
            if (x.present != y.present || (x.present && (x.failed != y.failed || x.pairs != y.pairs))) return refuse(NumberKnobIssue::MorphShape);
            if (!x.present || x.failed) continue;
            if (x.method == NodeMethod::Params && !sameSound(x.paramUnit.program, y.paramUnit.program, kInKnob0 + knob, value))
                return refuse(NumberKnobIssue::MorphShape);
            if (x.equalPower != y.equalPower) {
                const MixKind mix = x.equalPower ? MixKind::EqualPower : MixKind::Linear;
                if (i < kNumMorphs) {
                    MorphDoc m = next.morphs[static_cast<size_t>(i)];
                    m.mix = mix;
                    fix.push_back(SetMorph{i, m});
                } else {
                    XyDoc xy = next.xy;
                    xy.mix = mix;
                    fix.push_back(SetXy{xy});
                }
            }
        }
        if (fix.empty()) {
            if (b.slotMode != a.slotMode) return refuse(NumberKnobIssue::Calculation);
            const int voices = static_cast<int>(d.setting(Setting::Polyphony));
            if (b.maxVoices < std::min(a.maxVoices, voices)) return refuse(NumberKnobIssue::TooExpensive);
            plan.issue = NumberKnobIssue::None;
            plan.command = makeBatch(items);
            return plan;
        }
        items.insert(items.end(), fix.begin(), fix.end());
    }
    return refuse(NumberKnobIssue::Calculation);
}

}  // namespace sqn
