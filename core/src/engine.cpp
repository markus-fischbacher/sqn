#include "sqn/engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "sqn/denormals.h"
#include "sqn/math.h"

namespace sqn {

namespace {
constexpr int kQuietSamples = 32;  // a released voice ends after this many silent samples
}
namespace {

Diagnostic patchDiag(const char* code, std::string msg) {
    Diagnostic d;
    d.pos = 0;
    d.length = 1;
    d.code = code;
    d.message = std::move(msg);
    return d;
}

// Replaces NaN and infinity by 0. The last safety net after every slot.
void sanitize(float* x, int n) {
    for (int i = 0; i < n; ++i) {
        const float v = x[i];
        x[i] = (v - v == 0.0f) ? v : 0.0f;  // false for NaN and +-inf
    }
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
    }
    return "?";
}

bool isAudioRate(Role r) { return r == Role::Osc || r == Role::Shaper; }

// ---------------------------------------------------------------- patch compilation

PatchCompileResult compilePatch(const PatchDef& def) {
    PatchCompileResult res;
    auto p = std::make_unique<Patch>();
    p->name = def.name;
    p->knobs = def.knobs;
    p->unison = std::clamp(def.unison, 1, 16);
    p->unisonDetuneCents = std::clamp(def.unisonDetuneCents, 0.0f, 100.0f);
    p->unisonWidth = std::clamp(def.unisonWidth, 0.0f, 1.0f);
    p->filterResonance = std::clamp(def.filterResonance, 0.0f, 1.0f);

    if (def.slots.empty() || static_cast<int>(def.slots.size()) > kNumSlots) {
        res.errors.push_back({-1, patchDiag("E120", "A patch needs 1 to 8 slots")});
        return res;
    }

    bool used[kNumInputs] = {};
    for (size_t s = 0; s < def.slots.size(); ++s) {
        CompileOptions opt;
        opt.slotIndex = static_cast<int>(s);
        opt.allowPhase = def.slots[s].role == Role::Osc;
        opt.allowX = def.slots[s].role == Role::Shaper;
        for (int j = static_cast<int>(s) - 1; j >= 0 && opt.xSource < 0; --j)
            if (isAudioRate(def.slots[j].role)) opt.xSource = j;  // `x` = the signal entering the Shaper
        opt.adaa = def.slots[s].role == Role::Shaper && def.slots[s].adaa;
        const int os = def.slots[s].oversample;
        if (os != 1 && (!(os == 2 || os == 4 || os == 8) || def.slots[s].role != Role::Shaper)) {
            res.errors.push_back({static_cast<int>(s), patchDiag("E124", "Oversampling is 1, 2, 4 or 8 and only works in Shaper slots")});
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
        cs.pitchSource = def.slots[s].pitchSource;
        cs.osLog2 = os == 8 ? 3 : (os == 4 ? 2 : (os == 2 ? 1 : 0));
        cs.program = std::move(r.program);
        p->slots.push_back(std::move(cs));
    }
    if (!res.errors.empty()) return res;

    bool hasOsc = false;
    for (int s = 0; s < static_cast<int>(p->slots.size()); ++s) {
        const Role role = p->slots[s].role;
        auto single = [&](int& field, const char* name) {
            if (field >= 0)
                res.errors.push_back({s, patchDiag("E121", std::string("Only one ") + name + " slot per patch")});
            field = s;
        };
        switch (role) {
            case Role::Pitch: break;  // any number of Pitch slots
            case Role::Amp: single(p->ampSlot, "Amp"); break;
            case Role::Filter: single(p->filterSlot, "Filter"); break;
            case Role::Gate: single(p->gateSlot, "Gate"); break;
            case Role::Osc:
                hasOsc = true;
                p->signalSlot = s;
                if (const int src = p->slots[s].pitchSource;
                    src >= 0 && (src >= s || p->slots[src].role != Role::Pitch))
                    res.errors.push_back(
                        {s, patchDiag("E123", "The pitch source of an Osc slot must be a Pitch slot with a lower slot number")});
                break;
            case Role::Shaper: p->signalSlot = s; break;
        }
    }
    if (!hasOsc) res.errors.push_back({-1, patchDiag("E122", "A patch needs at least one Osc slot")});
    if (!res.errors.empty()) return res;

    // Delay memory: one ring per delay operator and voice. Sized for the highest supported sample rate (times the
    // oversampling factor), so the result never depends on the host's current rate (SPEC 1.0.2).
    uint32_t stride = 0;
    for (int s = 0; s < static_cast<int>(p->slots.size()); ++s) {
        const CompiledSlot& cs = p->slots[s];
        const double seconds = cs.audioRate ? kMaxDelayAudioSeconds : kMaxDelayControlSeconds;
        const double rate = cs.audioRate ? kMaxSampleRate * (1 << cs.osLog2) : kMaxControlRateHz;
        const auto& ops = cs.program.stateful;
        for (size_t k = 0; k < ops.size(); ++k) {
            if (ops[k] != Op::Delay) continue;
            const uint32_t cap = static_cast<uint32_t>(std::ceil(seconds * rate) + 2.0);
            p->delayCap[s][k] = cap;
            p->delayOffset[s][k] = stride;
            stride += cap;
            if (stride > static_cast<uint32_t>(kMaxDelayFloatsPerVoice)) {
                res.errors.push_back({s, patchDiag("E125", "The delays of this patch need too much memory. Use fewer delay operators or put them in control-rate slots")});
                return res;
            }
        }
    }
    p->delayStride = stride;
    p->delayMem.assign(static_cast<size_t>(stride) * kStateVoices, 0.0f);

    for (int id = 0; id < kNumInputs; ++id)
        if (used[id] && !isVarying(id)) p->uniformInputs.push_back(static_cast<uint8_t>(id));
    res.patch = std::move(p);
    return res;
}

// ---------------------------------------------------------------- patch exchange

PatchExchange::~PatchExchange() {
    delete pending_.exchange(nullptr);
    delete retired_.exchange(nullptr);
}

void PatchExchange::publish(std::unique_ptr<Patch> p) {
    delete pending_.exchange(p.release(), std::memory_order_acq_rel);
    collectGarbage();
}

void PatchExchange::collectGarbage() { delete retired_.exchange(nullptr, std::memory_order_acq_rel); }

// ---------------------------------------------------------------- synth

Synth::Synth() { prepare(48000.0); }

Synth::~Synth() {
    delete current_;
    delete previous_;
    delete incoming_;
}

void Synth::prepare(double sampleRate) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    controlPeriod_ = controlPeriodFor(sampleRate_);
    voices_.assign(2 * kMaxPolyphony + 16, Voice{});
    inputBufs_.assign(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    ctrlBufs_.assign(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    slotOut_.assign(static_cast<size_t>(kNumSlots) * kMaxBlock, 0.0f);
    tickVals_.assign(static_cast<size_t>(kNumSlots) * kMaxBlock, 0.0f);
    temps_.assign(static_cast<size_t>(kMaxTemps) * kMaxBlock, 0.0f);
    work_.assign(static_cast<size_t>(4) * kMaxBlock, 0.0f);
    osBufs_.assign(static_cast<size_t>(kNumInputs) * kMaxBlock, 0.0f);
    osOut_.assign(kMaxBlock, 0.0f);
    mixL_.assign(kMaxBlock, 0.0f);
    mixR_.assign(kMaxBlock, 0.0f);
    coef_.assign(static_cast<size_t>(3) * kMaxBlock, 0.0);
    audioCtx_.scratch = ctrlCtx_.scratch = osCtx_.scratch = temps_.data();
    audioCtx_.dt = 1.0 / sampleRate_;
    ctrlCtx_.dt = controlPeriod_ / sampleRate_;  // a control-rate slot runs once per tick
    for (int id = 0; id < kNumInputs; ++id) {
        float* a = id >= kInSlot0 ? buf(slotOut_, id - kInSlot0) : buf(inputBufs_, id);
        audioCtx_.inputs[id] = a;
        ctrlCtx_.inputs[id] = isVarying(id) ? buf(ctrlBufs_, id) : a;
        osCtx_.inputs[id] = (isVarying(id) || id == kInSampleRate) ? buf(osBufs_, id) : a;
    }
    dcX_[0] = dcX_[1] = dcY_[0] = dcY_[1] = 0.0;
}

void Synth::setPatch(std::unique_ptr<Patch> patch) {
    for (Voice& v : voices_) v = Voice{};
    delete current_;
    delete previous_;
    delete incoming_;
    previous_ = incoming_ = nullptr;
    current_ = patch.release();
}

void Synth::setPolyphony(int voices) { polyphony_ = std::clamp(voices, 1, kMaxPolyphony); }

void Synth::setMacro(int index, float value) {
    if (index >= 0 && index < kNumMacros) macros_[index] = value;
}

void Synth::startFade(Voice& v) {
    if (v.fading) return;
    v.fading = true;
    v.fadeStep = static_cast<float>(1.0 / (0.002 * sampleRate_));  // 2 ms
}

void Synth::freeVoice(Voice& v) {
    v.active = false;
    v.patch = nullptr;
}

void Synth::noteOn(int note, float velocity) {
    if (!current_) return;
    // A patch with delays has ring memory for kStateVoices voices only: 32 sounding plus those fading out.
    const int poly = current_->delayStride ? std::min(polyphony_, kProductPolyphony) : polyphony_;
    int unison = std::min(current_->unison, poly);

    // Voice limit: the oldest voices yield with a 2 ms fade. Unison voices count.
    int sounding = 0;
    for (const Voice& v : voices_) sounding += (v.active && !v.fading) ? 1 : 0;
    while (sounding + unison > poly) {
        Voice* oldest = nullptr;
        for (Voice& v : voices_)
            if (v.active && !v.fading && (!oldest || v.age < oldest->age)) oldest = &v;
        if (!oldest) break;
        startFade(*oldest);
        --sounding;
    }

    const size_t usable = current_->delayStride ? std::min<size_t>(kStateVoices, voices_.size()) : voices_.size();
    const float freq = 440.0f * math::exp2((static_cast<float>(note) - 69.0f) / 12.0f);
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
        v.patch = current_;
        v.note = note;
        v.velocity = std::clamp(velocity, 0.0f, 1.0f);
        v.noteFreq = freq;
        v.age = ++ageCounter_;
        // `v = Voice{}` above is the reset of every stateful operator (integ = 0, ...) at each note start; a voice
        // that is stolen keeps its own state while it fades out, the new note gets fresh state.
        // Legato (package 4) starts no new note, so the state keeps running (SPEC 1.0.2).
        if (current_->delayStride) {
            const size_t idx = static_cast<size_t>(slot - voices_.data());
            for (int s = 0; s < kNumSlots; ++s)
                for (int k = 0; k < kMaxStateful; ++k)
                    if (const uint32_t cap = current_->delayCap[s][k]) {
                        v.ops[s][k].cap = cap;
                        v.ops[s][k].maxSec = static_cast<float>(current_->slots[s].audioRate ? kMaxDelayAudioSeconds : kMaxDelayControlSeconds);
                        v.ops[s][k].ring = current_->delayMem.data() + idx * current_->delayStride + current_->delayOffset[s][k];
                    }
        }
        const float spread = unison > 1 ? (2.0f * static_cast<float>(u) / static_cast<float>(unison - 1) - 1.0f) : 0.0f;
        v.detuneRatio = math::exp2(spread * current_->unisonDetuneCents / 1200.0f);
        const float pan = spread * current_->unisonWidth;           // -1..1
        const float angle = (pan + 1.0f) * (math::kPi * 0.25f);     // constant power, -3 dB in the middle
        v.panL = math::cos(angle);
        v.panR = math::sin(angle);
        v.level = 1.0f / std::sqrt(static_cast<float>(unison));
        if (unison > 1) {
            // Own random generator (xorshift64*), so start phases are reproducible.
            rng_ ^= rng_ >> 12;
            rng_ ^= rng_ << 25;
            rng_ ^= rng_ >> 27;
            const uint64_t r = rng_ * 0x2545F4914F6CDD1Dull;
            v.phase.fill(static_cast<double>(r >> 11) * (1.0 / 9007199254740992.0));  // same start for every Osc slot
        }
    }
}

void Synth::noteOff(int note) {
    for (Voice& v : voices_) {
        if (v.active && v.gate && v.note == note) {
            v.gate = false;
            v.tOffSamples = 0;
            if (!v.patch || v.patch->ampSlot < 0) startFade(v);
        }
    }
}

void Synth::allNotesOff() {
    for (Voice& v : voices_)
        if (v.active && v.gate) noteOff(v.note);
}

int Synth::activeVoices() const {
    int c = 0;
    for (const Voice& v : voices_) c += v.active ? 1 : 0;
    return c;
}

bool Synth::patchInUse(const Patch* p) const {
    for (const Voice& v : voices_)
        if (v.active && v.patch == p) return true;
    return false;
}

void Synth::pickUpPatches() {
    if (!exchange_) return;
    if (!incoming_) incoming_ = exchange_->takePending();
    if (previous_ && !patchInUse(previous_) && exchange_->retire(previous_)) previous_ = nullptr;
    if (incoming_ && !previous_) {
        if (current_ && (patchInUse(current_) || !exchange_->retire(current_))) previous_ = current_;
        current_ = incoming_;
        incoming_ = nullptr;
    }
}

void Synth::process(float* left, float* right, int n) {
    ScopedFlushDenormals ftz;
    pickUpPatches();
    for (int off = 0; off < n;) {
        const int chunk = std::min(kMaxBlock, n - off);
        renderChunk(left + off, right + off, chunk);
        off += chunk;
    }
}

void Synth::renderChunk(float* left, float* right, int n) {
    std::fill(mixL_.begin(), mixL_.begin() + n, 0.0f);
    std::fill(mixR_.begin(), mixR_.begin() + n, 0.0f);

    // Internal beat counter (the prototype has no host transport).
    float* beat = buf(inputBufs_, kInBeat);
    const double beatStep = bpm_ / 60.0 / sampleRate_;
    float* beatFrac = buf(inputBufs_, kInBeatFrac);
    float* bar = buf(inputBufs_, kInBar);
    const float barMax = static_cast<float>(beatsPerBar_);
    for (int i = 0; i < n; ++i) {
        // beat, beat_frac and bar come from the double position, so they stay exact after hours of playing.
        const double b = beatStep * static_cast<double>(beatSamples_ + i);
        beat[i] = static_cast<float>(b);
        const double fl = std::floor(b);
        const float f = static_cast<float>(b - fl);
        beatFrac[i] = f < 1.0f ? f : 0.99999994f;  // float rounding must not reach 1.0
        const double inBar = b - std::floor(b / beatsPerBar_) * beatsPerBar_;
        const float br = static_cast<float>(inBar);
        bar[i] = br < barMax ? br : std::nextafter(barMax, 0.0f);
    }
    beatSamples_ += static_cast<uint64_t>(n);

    for (Voice& v : voices_)
        if (v.active) renderVoice(v, n);

    // DC filter (about 5 Hz), master gain and soft limiter (ceiling -1 dBFS).
    const double r = 1.0 - 2.0 * 3.14159265358979 * 5.0 / sampleRate_;
    const float ceiling = 0.891f;
    const float knee = 0.5f * ceiling;
    float* outs[2] = {left, right};
    float* mixes[2] = {mixL_.data(), mixR_.data()};
    for (int ch = 0; ch < 2; ++ch) {
        double x1 = dcX_[ch], y1 = dcY_[ch];
        for (int i = 0; i < n; ++i) {
            const double x = mixes[ch][i] * 0.5;
            const double y = x - x1 + r * y1;
            x1 = x;
            y1 = y;
            const float yf = static_cast<float>(y);
            const float a = std::fabs(yf);
            const float soft = knee + knee * math::tanh((a - knee) / knee);
            float o = a <= knee ? yf : (yf < 0.0f ? -soft : soft);
            o = (o - o == 0.0f) ? o : 0.0f;
            outs[ch][i] = o;
        }
        dcX_[ch] = std::isfinite(x1) ? x1 : 0.0;
        dcY_[ch] = std::isfinite(y1) ? y1 : 0.0;
    }
}

void Synth::computePhase(Voice& v, int slot, int n, const float* pitch) {
    float* ph = buf(inputBufs_, kInPhase);
    float* inc = buf(work_, 2);
    // shortcut: no pitch bend in the prototype (bend = 0), so the plain note is note + bend; add the bend here when it exists.
    const float base = static_cast<float>(v.noteFreq * v.detuneRatio / sampleRate_);
    if (pitch) {
        for (int i = 0; i < n; ++i) {
            float st = pitch[i];
            st = st < -120.0f ? -120.0f : (st > 120.0f ? 120.0f : st);
            inc[i] = base * math::exp2(st * (1.0f / 12.0f));
        }
    } else {
        for (int i = 0; i < n; ++i) inc[i] = base;
    }
    double p = v.phase[slot];
    for (int i = 0; i < n; ++i) {
        ph[i] = static_cast<float>(p);
        const float d = inc[i] > 0.5f ? 0.5f : (inc[i] < -0.5f ? -0.5f : inc[i]);
        p += d;
        // Phase in turns stays in [0, 1). |d| <= 0.5, so one step is enough
        // (cheaper than floor(), which is a library call on plain x86-64).
        p = p >= 1.0 ? p - 1.0 : (p < 0.0 ? p + 1.0 : p);
    }
    v.phase[slot] = p;
}

// Runs a Shaper slot at 2^osLog2 times the sample rate, in pieces of at most kMaxBlock oversampled samples.
// Inputs from audio-rate slots are upsampled with the halfband cascade; all other varying inputs
// (t, gate, control-rate slots, ...) change slowly and are held for the factor's samples.
void Synth::runOversampled(Voice& v, int s, int n) {
    const Patch& p = *v.patch;
    const CompiledSlot& slot = p.slots[s];
    const int log2 = slot.osLog2, factor = 1 << log2, m = kMaxBlock >> log2;
    float* out = buf(slotOut_, s);
    float* srBuf = buf(osBufs_, kInSampleRate);
    std::fill(srBuf, srBuf + kMaxBlock, static_cast<float>(sampleRate_ * factor));  // spec decision 9
    for (int off = 0; off < n; off += m) {
        const int c = std::min(m, n - off);
        for (uint8_t id : slot.program.inputIds) {
            if (!isVarying(id)) continue;
            float* dst = buf(osBufs_, id);
            const float* src = audioCtx_.inputs[id] + off;
            if (id >= kInSlot0 && p.slots[id - kInSlot0].audioRate)
                osUp(v.osUp[s][id - kInSlot0], log2, src, c, dst);
            else
                for (int i = 0; i < c; ++i)
                    for (int k = 0; k < factor; ++k) dst[i * factor + k] = src[i];
        }
        osCtx_.dt = 1.0 / (sampleRate_ * factor);
        execute(slot.program, osCtx_, c * factor, osOut_.data(), mode_, math_, &v.adaa[s], v.ops[s].data());
        sanitize(osOut_.data(), c * factor);
        osDown(v.osDown[s], log2, osOut_.data(), c, out + off);
    }
    sanitize(out, n);
}

void Synth::renderVoice(Voice& v, int n) {
    const Patch& p = *v.patch;
    const double dt = 1.0 / sampleRate_;

    // Varying inputs.
    float* tB = buf(inputBufs_, kInT);
    float* gateB = buf(inputBufs_, kInGate);
    float* tOffB = buf(inputBufs_, kInTOff);
    for (int i = 0; i < n; ++i) tB[i] = static_cast<float>(dt * static_cast<double>(v.tSamples + i));
    std::fill(gateB, gateB + n, v.gate ? 1.0f : 0.0f);
    if (v.gate)
        std::fill(tOffB, tOffB + n, 0.0f);
    else
        for (int i = 0; i < n; ++i) tOffB[i] = static_cast<float>(dt * static_cast<double>(v.tOffSamples + i));

    // Uniform inputs, broadcast only if some slot reads them. An oversampled slot reads n * factor
    // entries of them, so fill that many (a short chunk must not read stale values).
    int maxOs = 0;
    for (const CompiledSlot& sl : p.slots) maxOs = std::max(maxOs, sl.osLog2);
    const int fillN = std::min(kMaxBlock, n << maxOs);
    for (uint8_t id : p.uniformInputs) {
        float value = 0.0f;
        if (id == kInNote) value = static_cast<float>(v.note);
        else if (id == kInVel) value = v.velocity;
        else if (id == kInFreq) value = v.noteFreq;
        else if (id == kInSampleRate) value = static_cast<float>(sampleRate_);
        else if (id >= kInKnob0 && id < kInKnob0 + kNumKnobs) value = p.knobs[id - kInKnob0];
        else if (id >= kInMacro0 && id < kInMacro0 + kNumMacros) value = macros_[id - kInMacro0];
        float* b = buf(inputBufs_, id);
        std::fill(b, b + fillN, value);
    }

    const ExecContext& audio = audioCtx_;
    const ExecContext& ctrl = ctrlCtx_;

    // Control ticks inside this chunk.
    int tickPos[kMaxBlock];
    int numTicks = 0;
    for (int pos = v.ticksIn; pos < n; pos += controlPeriod_) tickPos[numTicks++] = pos;
    bool firstTick = !v.ctrlStarted;
    const float invPeriod = 1.0f / static_cast<float>(controlPeriod_);

    const int numSlots = static_cast<int>(p.slots.size());
    for (int s = 0; s < numSlots; ++s) {
        const CompiledSlot& slot = p.slots[s];
        float* out = buf(slotOut_, s);
        if (slot.audioRate) {
            // Each Osc slot integrates its own phase from its pitch source (interpolated semitones).
            if (slot.program.reads(kInPhase))
                computePhase(v, s, n, slot.pitchSource >= 0 ? buf(slotOut_, slot.pitchSource) : nullptr);
            if (slot.osLog2 > 0) {
                runOversampled(v, s, n);
                continue;
            }
            execute(slot.program, audio, n, out, mode_, math_, &v.adaa[s], v.ops[s].data());
            sanitize(out, n);
            continue;
        }
        // Control rate: evaluate only at the ticks, then ramp linearly
        // between them (one control period of delay, no audible steps).
        float* ctrlVals = buf(tickVals_, s);
        if (numTicks > 0) {
            for (uint8_t id : slot.program.inputIds) {
                if (!isVarying(id)) continue;
                const float* src = audio.inputs[id];
                float* dst = buf(ctrlBufs_, id);
                // A control-rate source slot is read at its tick values, not through its interpolation.
                if (id >= kInSlot0 && !p.slots[id - kInSlot0].audioRate)
                    std::memcpy(dst, buf(tickVals_, id - kInSlot0), sizeof(float) * static_cast<size_t>(numTicks));
                else
                    for (int k = 0; k < numTicks; ++k) dst[k] = src[tickPos[k]];
            }
            execute(slot.program, ctrl, numTicks, ctrlVals, mode_, math_, nullptr, v.ops[s].data());
            sanitize(ctrlVals, numTicks);
        }
        float cur = v.ctrlCur[s], step = v.ctrlStep[s], target = v.ctrlTarget[s];
        int k = 0;
        for (int i = 0; i < n; ++i) {
            if (k < numTicks && tickPos[k] == i) {
                const float nv = ctrlVals[k++];
                if (firstTick) {
                    cur = nv;
                    step = 0.0f;
                } else {
                    cur = target;
                    step = (nv - cur) * invPeriod;
                }
                firstTick = false;
                target = nv;
            }
            out[i] = cur;
            cur += step;
        }
        v.ctrlCur[s] = cur;
        v.ctrlStep[s] = step;
        v.ctrlTarget[s] = target;
    }
    if (numTicks > 0) v.ctrlStarted = true;
    v.ticksIn = (numTicks > 0 ? tickPos[numTicks - 1] + controlPeriod_ : v.ticksIn) - n;

    // Signal path: last Osc/Shaper slot -> filter -> gate -> amp -> fade.
    float* sig = buf(work_, 0);
    std::memcpy(sig, buf(slotOut_, p.signalSlot), sizeof(float) * static_cast<size_t>(n));

    if (p.filterSlot >= 0) {
        // TPT state-variable low-pass (stable under fast cutoff changes).
        const float* fc = buf(slotOut_, p.filterSlot);  // semitones relative to the played note
        float* g = buf(work_, 1);
        const float nyq = static_cast<float>(0.45 * sampleRate_);
        const float piOverSr = static_cast<float>(3.14159265358979 / sampleRate_);
        for (int i = 0; i < n; ++i) {
            const float st = fc[i] < -120.0f ? -120.0f : (fc[i] > 120.0f ? 120.0f : fc[i]);
            float f = v.noteFreq * math::exp2(st * (1.0f / 12.0f));  // keytracking, no unison detune
            f = f < 20.0f ? 20.0f : (f > nyq ? nyq : f);
            const float w = f * piOverSr;
            g[i] = math::sin(w) / math::cos(w);
        }
        const double k = 2.0 - 2.0 * std::min(0.98, static_cast<double>(p.filterResonance));
        // Coefficients first (vectorizable), then the serial filter loop.
        double* a1s = coef_.data();
        double* a2s = a1s + kMaxBlock;
        double* a3s = a2s + kMaxBlock;
        for (int i = 0; i < n; ++i) {
            const double gg = g[i];
            const double a1 = 1.0 / (1.0 + gg * (gg + k));
            a1s[i] = a1;
            a2s[i] = gg * a1;
            a3s[i] = gg * a2s[i];
        }
        // No magnitude cut-off at the end of a chunk (it would depend on where chunks end); flush-to-zero handles denormals.
        double ic1 = v.ic1, ic2 = v.ic2;
        for (int i = 0; i < n; ++i) {
            const double a1 = a1s[i], a2 = a2s[i], a3 = a3s[i];
            const double v3 = sig[i] - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0 * v1 - ic1;
            ic2 = 2.0 * v2 - ic2;
            sig[i] = static_cast<float>(v2);
        }
        v.ic1 = std::isfinite(ic1) ? ic1 : 0.0;
        v.ic2 = std::isfinite(ic2) ? ic2 : 0.0;
        sanitize(sig, n);
    }

    if (p.gateSlot >= 0) {
        const float* gt = buf(slotOut_, p.gateSlot);
        for (int i = 0; i < n; ++i) sig[i] *= std::clamp(gt[i], 0.0f, 1.0f);
    }

    // The voice ends at a sample position that depends only on the voice's own history, never on
    // where this chunk ends: `end` is the number of samples of this chunk that still count.
    int end = n;
    bool ends = false;
    const uint64_t offLimit = static_cast<uint64_t>(30.0 * sampleRate_), offMin = static_cast<uint64_t>(0.01 * sampleRate_);
    if (p.ampSlot >= 0) {
        const float* amp = buf(slotOut_, p.ampSlot);
        for (int i = 0; i < n; ++i) {
            const float a = std::clamp(amp[i], 0.0f, 1.0f);
            sig[i] *= a;
            v.quiet = a < 1e-5f ? v.quiet + 1 : 0;
            if (!ends && !v.gate && v.quiet >= kQuietSamples && v.tOffSamples + i + 1 > offMin) end = i + 1, ends = true;
        }
    }
    if (!v.gate && v.tOffSamples + n > offLimit) {
        end = std::min(end, static_cast<int>(offLimit > v.tOffSamples ? offLimit - v.tOffSamples + 1 : 1));
        ends = true;
    }

    if (v.fading) {
        float f = v.fade;
        for (int i = 0; i < n; ++i) {
            sig[i] *= f;
            f -= v.fadeStep;
            f = f < 0.0f ? 0.0f : f;
            if (f <= 0.0f) {
                end = std::min(end, i + 1);
                ends = true;
            }
        }
        v.fade = f;
    }

    const float gl = v.panL * v.level;
    const float gr = v.panR * v.level;
    for (int i = 0; i < end; ++i) {
        mixL_[i] += sig[i] * gl;
        mixR_[i] += sig[i] * gr;
    }

    v.tSamples += static_cast<uint64_t>(n);
    if (!v.gate) v.tOffSamples += static_cast<uint64_t>(n);
    if (ends) freeVoice(v);
}

}  // namespace sqn
