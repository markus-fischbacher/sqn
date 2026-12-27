// SPDX-License-Identifier: AGPL-3.0-only
// Finds the step clock that clicks (clock_clicks.h, SPEC-mcp 5.2) by playing a copy of the patch twice, as it is and with
// those slots computed per sample, and looking for what only the first one does.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>

#include "sqn/clock_clicks.h"
#include "sqn/engine.h"
#include "sqn/math.h"

namespace sqn {
namespace {

// A fixed situation, whatever the preview plays. Fast, so that many steps fit; measured on 500 presets an AI built.
constexpr double kRate = 48000.0, kBpm = 174.0, kSeconds = 3.0;
constexpr int kNote = 48, kBlock = 128, kPeriod = 32;  // kPeriod: samples per control tick at this rate
constexpr size_t kSamples = static_cast<size_t>(kSeconds * kRate), kTicks = kSamples / kPeriod;  // a multiple of kBlock
constexpr size_t kAfter = 4800;        // samples: the start of a note may be hard
constexpr size_t kBefore = 64, kBehind = 64, kReach = 48;  // samples around a jump that are looked at, and how far they are compared
constexpr double kExcess = 0.002;      // against the peak: how far outside what the per-sample render does
// Every oscillator stands still at one of these places of its wave: a jump of the level then shows whatever the wave does.
constexpr std::array<float, 3> kPhases{0.13f, 0.37f, 0.71f};

// The samples of the control ticks at which each Pitch slot in `candidates` jumps: a step far larger than its neighbours.
std::array<std::vector<size_t>, kNumSlots> jumps(const Document& d, const Patch& p, uint32_t candidates) {
    std::vector<float> in(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f), scratch(static_cast<size_t>(kMaxTemps) * kMaxBlock);
    const auto input = [&in](int id) { return in.data() + static_cast<size_t>(id) * kMaxBlock; };
    std::vector<std::array<OpState, kMaxStateful>> states(p.slots.size());
    std::array<std::vector<float>, kNumSlots> values;
    for (size_t first = 0; first < kTicks; first += kMaxBlock) {
        const int n = static_cast<int>(std::min<size_t>(kMaxBlock, kTicks - first));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>((first + static_cast<size_t>(i)) * kPeriod) / kRate, beat = t * kBpm / 60.0;
            input(kInT)[i] = static_cast<float>(t);
            input(kInGate)[i] = 1.0f;
            input(kInBeat)[i] = static_cast<float>(beat);
            input(kInBeatFrac)[i] = static_cast<float>(beat - std::floor(beat));
            input(kInBar)[i] = static_cast<float>(std::fmod(beat, 4.0));
            input(kInNote)[i] = static_cast<float>(kNote);
            input(kInVel)[i] = 100.0f / 127.0f;
            input(kInFreq)[i] = static_cast<float>(d.setting(Setting::TuningA4)) * math::exp2(static_cast<float>(kNote - 69) / 12.0f);
            input(kInSampleRate)[i] = static_cast<float>(kRate);
            for (int k = 0; k < kNumKnobs; ++k) {
                const MacroBind& m = p.macroBinds[static_cast<size_t>(k)];
                input(kInKnob0 + k)[i] = m.macro >= 0 ? m.lo + d.macros[static_cast<size_t>(m.macro)].value * (m.hi - m.lo)
                                                      : d.knobs[static_cast<size_t>(k)].value;
            }
            for (int k = 0; k < kNumMacros; ++k) input(kInMacro0 + k)[i] = d.macros[static_cast<size_t>(k)].value;
        }
        for (size_t s = 0; s < p.slots.size(); ++s) {
            const CompiledSlot& slot = p.slots[s];
            if (slot.audioRate) continue;  // a control slot that reads one sees 0: enough to find the steps of a clock
            ExecContext ctx;
            for (int id = 0; id < kNumInputs; ++id) ctx.inputs[id] = input(id);
            ctx.scratch = scratch.data();
            ctx.dt = kPeriod / kRate;
            float out[kMaxBlock];
            execute(slot.program, ctx, n, out, EvalMode::Block, MathKind::Sqn, nullptr, states[s].data());
            for (int i = 0; i < n; ++i) {
                const float v = std::isfinite(out[i]) ? out[i] : 0.0f;
                input(kInSlot0 + static_cast<int>(s))[i] = slot.role == Role::NoteIndex ? std::round(v) : v;
                if ((candidates >> s) & 1u) values[s].push_back(v);
            }
        }
    }
    std::array<std::vector<size_t>, kNumSlots> at;
    for (size_t s = 0; s < values.size(); ++s) {
        const std::vector<float>& v = values[s];
        if (v.empty()) continue;
        const auto [lo, hi] = std::minmax_element(v.begin(), v.end());
        const float range = *hi - *lo;
        for (size_t i = 2; i + 1 < v.size(); ++i) {
            const float step = std::fabs(v[i] - v[i - 1]);
            if (step > 0.02f * range && step > 4.0f * std::max(std::fabs(v[i - 1] - v[i - 2]), std::fabs(v[i + 1] - v[i])))
                at[s].push_back(i * kPeriod);
        }
    }
    return at;
}

// Stands every oscillator of this program still: `ph` is the number `phase`, phasor() gets frequency 0 and `phase` added.
void standStill(Program& p, float phase) {
    if (p.numOperands() + 2 > kMaxOperands) return;
    const int firstTemp = p.firstTemp();
    const auto moved = [firstTemp](uint8_t& operand) {
        if (operand >= firstTemp) operand = static_cast<uint8_t>(operand + 2);
    };
    for (Instr& i : p.code) moved(i.dst), moved(i.a), moved(i.b), moved(i.c);
    moved(p.result);
    const uint8_t zero = static_cast<uint8_t>(firstTemp), value = static_cast<uint8_t>(firstTemp + 1);
    for (const float c : {0.0f, phase}) {
        p.constants.push_back(c);
        p.constBlocks.insert(p.constBlocks.end(), kMaxBlock, c);
    }
    for (size_t k = 0; k < p.inputIds.size(); ++k) {
        if (p.inputIds[k] != kInPhase) continue;
        const auto swap = [k, value](uint8_t& operand) {
            if (operand == k) operand = value;
        };
        for (Instr& i : p.code) swap(i.a), swap(i.b), swap(i.c);
        swap(p.result);
    }
    for (size_t j = 0; j < p.code.size(); ++j) {
        if (p.code[j].op != Op::Phasor) continue;
        p.code[j].a = zero;
        const uint8_t dst = p.code[j].dst;
        p.code.insert(p.code.begin() + static_cast<std::ptrdiff_t>(j) + 1, Instr{Op::Add, dst, dst, value, value});
    }
    p.merged.clear();  // the program as written is run, which computes the same
}

// The copy with the oscillators standing at `phase` and the slots in `perSample` computed every sample, played only as far
// as it is asked for. level() is its output with the engine's DC filter (5 Hz) undone, as for `clicks`.
class Copy {
public:
    Copy(const Document& d, float phase, uint32_t perSample) {
        PatchCompileResult compiled = compilePatch(toPatchDef(d));
        if (!compiled.patch) return;
        for (size_t s = 0; s < compiled.patch->slots.size(); ++s) {
            CompiledSlot& slot = compiled.patch->slots[s];
            if ((perSample >> s) & 1u) slot.audioRate = true, slot.program.slow = false;
            if (slot.role == Role::Osc || slot.role == Role::Shaper) standStill(slot.program, phase);
        }
        applyEngineSettings(d, synth_);
        synth_.setMasterGainDb(0.0f);
        synth_.setLimiterEnabled(false);
        applyParams(d, synth_);
        synth_.setSlotBypass(compiled.patch->bypassMask);
        synth_.prepare(kRate);
        synth_.setPatch(std::move(compiled.patch));
    }

    // Plays on until `end` samples are there.
    void play(size_t end) {
        std::array<float, kBlock> left{}, right{};
        HostInfo host;
        host.tempoKnown = true;
        host.bpm = kBpm;
        MidiEvent on;
        on.type = MidiEvent::Type::NoteOn;
        on.note = kNote;
        on.value = 100.0f / 127.0f;
        const double r = 1.0 - 2.0 * 3.14159265358979 * 5.0 / kRate;
        while (level_.size() < end) {
            synth_.process(left.data(), right.data(), kBlock, &host, &on, level_.empty() ? 1 : 0);
            for (const float x : left) {
                const double y = std::isfinite(x) ? static_cast<double>(x) : 0.0;
                sum_ += y - r * before_;
                before_ = y;
                level_.push_back(sum_);
                peak_ = std::max(peak_, std::fabs(sum_));
            }
        }
    }
    const std::vector<double>& level() const { return level_; }
    double peak() const { return peak_; }

private:
    Synth synth_{4};  // one note
    std::vector<double> level_;
    double sum_ = 0.0, before_ = 0.0, peak_ = 1e-4;
};

// Near the jumps (in order of time): does the copy as it is go anywhere the one computed per sample does not go around that
// time? The sample where it does, 0: nowhere. Nothing: stopped.
std::optional<size_t> strays(Copy& held, Copy& exact, const std::vector<size_t>& at, const std::function<bool()>& stop) {
    for (const size_t jump : at) {
        const size_t from = std::max(kAfter, jump > kBefore ? jump - kBefore : 0), to = std::min(jump + kBehind, kSamples - kReach);
        if (from >= to) continue;
        if (stop()) return std::nullopt;
        held.play(to + kReach);
        exact.play(to + kReach);
        const double limit = kExcess * std::max(held.peak(), exact.peak());
        const std::vector<double>&a = held.level(), &b = exact.level();
        for (size_t i = from; i < to; ++i) {
            if (std::fabs(a[i] - b[i]) <= limit) continue;
            const auto [lo, hi] = std::minmax_element(b.begin() + static_cast<std::ptrdiff_t>(i - kReach),
                                                      b.begin() + static_cast<std::ptrdiff_t>(i + kReach + 1));
            if (a[i] - *hi > limit || *lo - a[i] > limit) return i;
        }
    }
    return 0;
}

}  // namespace

std::vector<int> clockClickSlots(const Document& original, const std::function<bool()>& stop) {
    Document d = original;
    for (int i = 0; i < kSettingCount; ++i) {
        const Setting s = static_cast<Setting>(i);
        if (isEffectSetting(s) && std::string_view(settingInfo(s).name).ends_with("_on")) d.settings[static_cast<size_t>(i)] = 0;
    }
    d.settings[static_cast<size_t>(Setting::Unison)] = 1;
    d.settings[static_cast<size_t>(Setting::PatchGainDb)] = 0;
    const PatchCompileResult compiled = compilePatch(toPatchDef(d));
    if (!compiled.patch) return {};
    const Patch& p = *compiled.patch;

    // Pitch slots that an Osc or Shaper formula reads. Not those with a memory (integ, delay, ...): per sample they are
    // another sound. Not the pitch source of an oscillator: that one cannot have the role osc.
    uint32_t candidates = 0;
    for (size_t s = 0; s < p.slots.size(); ++s) {
        const CompiledSlot& slot = p.slots[s];
        if (slot.role != Role::Pitch || slot.audioRate || !slot.program.stateful.empty() || ((p.bypassMask >> s) & 1u)) continue;
        bool read = false, source = false;
        for (const CompiledSlot& other : p.slots) {
            read = read || (other.audioRate && other.program.reads(kInSlot0 + static_cast<int>(s)));
            source = source || other.pitchSource == static_cast<int>(s);
        }
        if (read && !source) candidates |= 1u << s;
    }
    if (candidates == 0 || stop()) return {};
    const auto at = jumps(d, p, candidates);
    std::vector<size_t> all;
    for (size_t s = 0; s < at.size(); ++s) {
        if (at[s].empty()) candidates &= ~(1u << s);
        all.insert(all.end(), at[s].begin(), at[s].end());
    }
    if (candidates == 0) return {};

    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());

    float phase = 0.0f;
    size_t found = 0;
    for (size_t k = 0; k < kPhases.size() && found == 0; ++k) {
        Copy held(d, kPhases[k], 0), exact(d, kPhases[k], candidates);
        const std::optional<size_t> where = strays(held, exact, all, stop);
        if (!where) return {};  // stopped: nothing to say
        found = *where;
        phase = kPhases[k];
    }
    if (found == 0) return {};

    // Which of them: each alone, at the same place. None alone (they only do it together): all of them.
    uint32_t guilty = 0;
    if ((candidates & (candidates - 1)) != 0)
        for (size_t s = 0; s < at.size(); ++s) {
            if (!((candidates >> s) & 1u)) continue;
            std::vector<size_t> upTo;
            for (const size_t jump : at[s])
                if (jump <= found + kBefore) upTo.push_back(jump);
            Copy held(d, phase, 0), exact(d, phase, 1u << s);
            const std::optional<size_t> where = strays(held, exact, upTo, stop);
            if (where && *where != 0) guilty |= 1u << s;
        }
    if (guilty == 0) guilty = candidates;
    std::vector<int> slots;
    for (size_t s = 0; s < at.size(); ++s)
        if ((guilty >> s) & 1u) slots.push_back(static_cast<int>(s) + 1);
    return slots;
}

}  // namespace sqn
