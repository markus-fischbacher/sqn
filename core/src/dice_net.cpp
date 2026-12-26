#include "sqn/dice_net.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "sqn/math.h"
#include "sqn/meter.h"
#include "sqn/phrases.h"

namespace sqn {

namespace {

constexpr double kRate = 48000.0;
constexpr int kBlock = 128;
constexpr int kCancelEveryBlocks = 4096 / kBlock;
constexpr int kFftSize = 4096, kFftStep = 2048;
constexpr double kTailWindowSeconds = 0.5;  // how long after the limit check 9 listens

// Rounded before every comparison (spec 9). `step` = 0.1 for dB and LUFS, 0.01 for shares and flatness.
double rounded(double v, double step) {
    if (!std::isfinite(v)) return v;
    const double perUnit = step >= 0.1 ? 10.0 : 100.0;
    return std::floor(v * perUnit + 0.5) / perUnit;
}

double peakOf(const std::vector<float>& l, const std::vector<float>& r, size_t from, size_t to) {
    double p = 0;
    for (size_t i = from; i < std::min(to, l.size()); ++i) p = std::max({p, static_cast<double>(std::fabs(l[i])), static_cast<double>(std::fabs(r[i]))});
    return p;
}

// Radix-2 FFT in place, n = kFftSize. Twiddles from the project's own sine, so every machine gets the same bits.
struct Fft {
    std::vector<double> cs, sn, window;
    Fft() : cs(kFftSize / 2), sn(kFftSize / 2), window(kFftSize) {
        for (int i = 0; i < kFftSize / 2; ++i) {
            const float a = math::kTau * static_cast<float>(i) / static_cast<float>(kFftSize);
            cs[static_cast<size_t>(i)] = static_cast<double>(math::cos(a));
            sn[static_cast<size_t>(i)] = static_cast<double>(math::sin(a));
        }
        for (int i = 0; i < kFftSize; ++i) window[static_cast<size_t>(i)] = 0.5 - 0.5 * static_cast<double>(math::cos(math::kTau * static_cast<float>(i) / kFftSize));
    }
    void run(std::vector<double>& re, std::vector<double>& im) const {
        const int n = kFftSize;
        for (int i = 1, j = 0; i < n; ++i) {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j |= bit;
            if (i < j) std::swap(re[static_cast<size_t>(i)], re[static_cast<size_t>(j)]), std::swap(im[static_cast<size_t>(i)], im[static_cast<size_t>(j)]);
        }
        for (int len = 2; len <= n; len <<= 1)
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < len / 2; ++k) {
                    const size_t a = static_cast<size_t>(i + k), b = a + static_cast<size_t>(len / 2), t = static_cast<size_t>(k * (n / len));
                    const double wr = cs[t], wi = -sn[t];
                    const double xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - xr, im[b] = im[a] - xi;
                    re[a] += xr, im[a] += xi;
                }
    }
};

struct Spectrum {
    double flatness = 0;  // median over the audible windows, 40 Hz to 16 kHz
    double lowShare = 0;  // energy under lowHz of all energy
};

// One FFT per window: left as the real part, right as the imaginary part; |Z(k)|^2 + |Z(n-k)|^2 is then twice the energy
// of both channels at bin k.
Spectrum analyse(const std::vector<float>& l, const std::vector<float>& r, const DiceLimits& lim) {
    static const Fft fft;
    Spectrum out;
    std::vector<double> flat, re(kFftSize), im(kFftSize);
    double low = 0, all = 0;
    const double binHz = kRate / kFftSize;
    const double rmsLimit = static_cast<double>(math::exp2(static_cast<float>(lim.flatnessRmsDb) * 0.16609640474436813f));
    const int first = static_cast<int>(40.0 / binHz) + 1, last = static_cast<int>(16000.0 / binHz);
    for (size_t at = 0; at < l.size(); at += kFftStep) {
        double square = 0;
        for (size_t i = 0; i < kFftSize; ++i) {
            const bool in = at + i < l.size();
            const double a = in ? l[at + i] : 0.0, b = in ? r[at + i] : 0.0;
            square += a * a + b * b;
            re[i] = a * fft.window[i];
            im[i] = b * fft.window[i];
        }
        fft.run(re, im);
        double sum = 0, logs = 0;
        for (int k = 0; k <= kFftSize / 2; ++k) {
            const size_t i = static_cast<size_t>(k), j = static_cast<size_t>((kFftSize - k) % kFftSize);
            double p = re[i] * re[i] + im[i] * im[i] + re[j] * re[j] + im[j] * im[j];
            if (k == 0 || k == kFftSize / 2) p *= 0.5;
            all += p;
            if (k * binHz < lim.lowHz) low += p;
            if (k >= first && k <= last) sum += p, logs += meter::log2Of(p + 1e-30);
        }
        const int bins = last - first + 1;
        if (square / (2.0 * kFftSize) > rmsLimit * rmsLimit && sum > 0)
            flat.push_back(static_cast<double>(math::exp2(static_cast<float>(logs / bins - meter::log2Of(sum / bins)))));
    }
    std::sort(flat.begin(), flat.end());
    if (!flat.empty()) out.flatness = (flat[(flat.size() - 1) / 2] + flat[flat.size() / 2]) / 2.0;
    out.lowShare = all > 0 ? low / all : 0.0;
    return out;
}

}  // namespace

bool diceRender(const Document& d, const char* phraseKey, double tailSeconds, double patchGainDb, bool limiter, std::vector<float>& left,
                std::vector<float>& right, const std::function<bool()>& cancelled, bool effects) {
    std::vector<Note> notes;
    std::string error;
    const Phrase* phrase = findPhrase(phraseKey);
    if (!phrase || !parseScript(phrase->script, notes, error)) return false;
    long long frames = 0;
    const std::vector<TimedEvent> ev = toEvents(notes, kRate, &frames, tailSeconds);

    // Everything is set before prepare(): no gain glides in from the engine defaults. The user's master, limiter and
    // effects do not count (spec 8.1).
    Synth synth;
    synth.setPolyphony(static_cast<int>(d.setting(Setting::Polyphony)));
    synth.setVoiceMode(static_cast<VoiceMode>(static_cast<int>(d.setting(Setting::VoiceMode))));
    synth.setGlideTime(static_cast<float>(d.setting(Setting::GlideTime)));
    synth.setPitchBendRange(static_cast<float>(d.setting(Setting::PitchBendRange)));
    synth.setTuning(static_cast<float>(d.setting(Setting::TuningA4)));
    synth.setPatchGainDb(static_cast<float>(patchGainDb));
    synth.setLimiterEnabled(limiter);
    applyParams(d, synth);
    if (effects) {
        for (int i = 0; i < kFxCount; ++i) synth.setEffect(static_cast<Fx>(i), static_cast<float>(d.setting(settingOf(static_cast<Fx>(i)))));
        for (const FxMacroBinding& b : d.fxMacroBindings) synth.setEffectMacro(static_cast<Fx>(b.fx), b.macro, b.lo, b.hi);
    }
    synth.prepare(kRate);
    synth.setPatch(compilePatch(toPatchDef(d)).patch);

    left.assign(static_cast<size_t>(frames), 0.0f);
    right.assign(static_cast<size_t>(frames), 0.0f);
    std::vector<MidiEvent> block;
    size_t next = 0;
    int count = 0;
    for (long long pos = 0; pos < frames; pos += kBlock, ++count) {
        if (cancelled && count % kCancelEveryBlocks == 0 && cancelled()) return false;
        const int n = static_cast<int>(std::min<long long>(kBlock, frames - pos));
        block.clear();
        for (; next < ev.size() && ev[next].pos < pos + n; ++next) {
            block.push_back(ev[next].e);
            block.back().offset = static_cast<int>(std::max(0ll, ev[next].pos - pos));
        }
        synth.process(left.data() + pos, right.data() + pos, n, nullptr, block.data(), static_cast<int>(block.size()));
    }
    return true;
}

DiceMeasure diceProbe(Document& candidate, DiceType type, const std::function<bool()>& cancelled, const DiceLimits& lim) {
    DiceMeasure m;
    auto refuse = [&](DiceReject why) {
        m.reject = why;
        return m;
    };
    const bool pad = type == DiceType::Pad;
    const char* key = diceTypeKey(type);  // the phrase of a type has its word
    const Phrase* phrase = findPhrase(key);
    const double tailLimit = pad ? lim.tailSecondsPad : lim.tailSeconds;
    std::vector<float> l, r;
    std::vector<Note> notes;
    std::string error;
    parseScript(phrase->script, notes, error);
    double lastOff = 0;
    for (const Note& n : notes) lastOff = std::max(lastOff, n.time + n.length);
    // One render covers the loudness window (the phrase's tail) and the later tail check.
    const double renderTail = std::max(phrase->tail, tailLimit + kTailWindowSeconds);
    const size_t loudFrames = static_cast<size_t>((lastOff + phrase->tail) * kRate + 0.5);
    auto loudness = [&] {
        return meter::integratedLufs(l.data(), r.data(), std::min(loudFrames, l.size()), kRate, meter::kShelf48, meter::kRlb48);
    };

    if (!diceRender(candidate, key, renderTail, 0.0, false, l, r, cancelled)) return refuse(DiceReject::Cancelled);
    ++m.renders;

    // 3: outliers.
    for (size_t i = 0; i < l.size(); ++i)
        if (!std::isfinite(l[i]) || !std::isfinite(r[i])) return refuse(DiceReject::Outlier);
    const double peak = peakOf(l, r, 0, l.size());
    m.peakDb = rounded(meter::toDb(peak), 0.1);
    if (m.peakDb > lim.outlierPeakDb) return refuse(DiceReject::Outlier);
    // 4: silent.
    m.lufs = rounded(loudness(), 0.1);
    if (!(m.lufs >= lim.silentLufs)) return refuse(DiceReject::Silent);
    // 5: something is heard right at the start.
    const size_t gapFrames = static_cast<size_t>((pad ? lim.gapSecondsPad : lim.gapSeconds) * kRate);
    if (!(rounded(meter::toDb(peakOf(l, r, 0, gapFrames)), 0.1) > lim.gapPeakDb)) return refuse(DiceReject::Gap);
    // 6: too loud for the limiter most of the time.
    size_t audible = 0, loud = 0;
    for (size_t at = 0; at < std::min(loudFrames, l.size()); at += 480) {
        const double db = rounded(meter::toDb(peakOf(l, r, at, at + 480)), 0.1);
        audible += db > lim.audiblePeakDb;
        loud += db > lim.loudPeakDb;
    }
    m.loudShare = audible ? rounded(static_cast<double>(loud) / static_cast<double>(audible), 0.01) : 0.0;
    if (m.loudShare > lim.loudShare) return refuse(DiceReject::TooLoud);
    // 7 and 8: only noise; a bass that is not low.
    const Spectrum sp = analyse(l, r, lim);
    m.flatness = rounded(sp.flatness, 0.01);
    m.lowShare = rounded(sp.lowShare, 0.01);
    if (m.flatness > lim.flatness) return refuse(DiceReject::Noise);
    if (type == DiceType::Bass && m.lowShare < lim.lowShare) return refuse(DiceReject::BassHigh);
    // 9: the sound ends.
    const double tailStart = type == DiceType::Fx ? lim.fxEndSeconds : lastOff + tailLimit;
    const size_t tailFrom = static_cast<size_t>(tailStart * kRate + 0.5);
    m.tailDb = rounded(meter::toDb(peakOf(l, r, tailFrom, l.size())), 0.1);
    if (m.tailDb > lim.tailPeakDb) return refuse(DiceReject::Tail);

    // 10: levelling to the target with the peak under the limit, then up to two corrections with the limiter on.
    auto clampGain = [&](double g) { return std::clamp(g, -lim.maxGainDb, lim.maxGainDb); };
    double gain = clampGain(std::min(lim.targetLufs - m.lufs, lim.maxPeakDb - m.peakDb));
    double lufs = 0, heard = gain;
    for (int i = 0; i < 3; ++i) {
        heard = gain;
        if (!diceRender(candidate, key, phrase->tail, heard, true, l, r, cancelled, lim.effects)) return refuse(DiceReject::Cancelled);
        ++m.renders;
        lufs = loudness();
        const double step = std::min(lim.targetLufs - lufs, lim.maxPeakDb - meter::toDb(peakOf(l, r, 0, l.size())));
        if (i == 2 || !std::isfinite(step) || std::fabs(step) < lim.gainStepDb / 2) break;
        gain = clampGain(gain + step);
    }
    m.gainDb = clampGain(std::floor(gain / lim.gainStepDb + 0.5) * lim.gainStepDb);
    m.finalLufs = rounded(lufs + (m.gainDb - heard), 0.1);
    if (!(rounded(lim.targetLufs - m.finalLufs, 0.1) <= lim.maxShortfallDb)) return refuse(DiceReject::Level);
    candidate.settings[static_cast<size_t>(Setting::PatchGainDb)] = m.gainDb;
    return m;
}

DiceJudge diceSafetyNet() {
    return [](Document& candidate, const DiceRequest& q, const std::function<bool()>& cancelled) {
        return diceProbe(candidate, candidate.dice.present ? candidate.dice.type : q.type, cancelled).reject;
    };
}

}  // namespace sqn
