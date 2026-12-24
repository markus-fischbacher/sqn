// A dice result measured again, apart from the safety net (spec 16, "10 000 Wuerfe"): the patch rendered as it would
// sound (its patch gain, limiter on, default master, effects off) on the phrase of its type, with the meter of the tools.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/dice_net.h"

namespace dicetool {

struct Remeasure {
    render::Report report;  // over the loudness window of the phrase
    double tailDb = 0;      // peak from 1 s (pad: 4 s) after the last note-off
    uint64_t hash = 0;      // of the loudness window, for determinism
    std::string picture;    // a coarse spectrogram of the window as hex, to compare throws with each other
};

// kTimes x kBands levels in dB under the loudest cell, clipped at kFloorDb, one byte (two hex digits) each: 0 = loudest.
// Bands are logarithmic from 40 Hz to 16 kHz. Two throws are as different as the mean distance of their cells.
inline std::string picture(const std::vector<float>& l, const std::vector<float>& r, double rate) {
    constexpr int kTimes = 16, kBands = 12, kSize = 2048, kFloorDb = 48;
    std::vector<double> cell(kTimes * kBands, 0.0);
    std::vector<double> re(kSize), im(kSize);
    const size_t n = l.size();
    for (size_t at = 0; at < n; at += kSize / 2) {
        for (int i = 0; i < kSize; ++i) {
            const size_t j = at + static_cast<size_t>(i);
            re[static_cast<size_t>(i)] = j < n ? (0.5 - 0.5 * std::cos(6.283185307179586 * i / kSize)) * 0.5 * (l[j] + r[j]) : 0.0;
            im[static_cast<size_t>(i)] = 0.0;
        }
        for (int i = 1, j = 0; i < kSize; ++i) {
            int bit = kSize >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j |= bit;
            if (i < j) std::swap(re[static_cast<size_t>(i)], re[static_cast<size_t>(j)]);
        }
        for (int len = 2; len <= kSize; len <<= 1)
            for (int i = 0; i < kSize; i += len)
                for (int k = 0; k < len / 2; ++k) {
                    const double wr = std::cos(-6.283185307179586 * k / len), wi = std::sin(-6.283185307179586 * k / len);
                    const size_t a = static_cast<size_t>(i + k), b = a + static_cast<size_t>(len / 2);
                    const double xr = re[b] * wr - im[b] * wi, xi = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - xr, im[b] = im[a] - xi;
                    re[a] += xr, im[a] += xi;
                }
        const int t = static_cast<int>(at * kTimes / n);
        for (int k = 1; k < kSize / 2; ++k) {
            const double hz = k * rate / kSize;
            if (hz < 40.0 || hz >= 16000.0) continue;
            const int band = static_cast<int>(kBands * std::log(hz / 40.0) / std::log(400.0));
            cell[static_cast<size_t>(t * kBands + band)] += re[static_cast<size_t>(k)] * re[static_cast<size_t>(k)] + im[static_cast<size_t>(k)] * im[static_cast<size_t>(k)];
        }
    }
    const double top = *std::max_element(cell.begin(), cell.end());
    std::string out;
    for (const double c : cell) {
        const double down = top > 0 && c > 0 ? std::min<double>(kFloorDb, -10.0 * std::log10(c / top)) : kFloorDb;
        char hex[3];
        std::snprintf(hex, sizeof hex, "%02x", static_cast<int>(down + 0.5));
        out += hex;
    }
    return out;
}

inline Remeasure remeasure(const sqn::Document& d, sqn::DiceType type) {
    const char* const keys[] = {"kick", "bass", "arp", "pad", "stab", "lead", "fx"};
    const sqn::Phrase* p = sqn::findPhrase(keys[static_cast<int>(type) - 1]);
    std::vector<sqn::Note> notes;
    std::string e;
    sqn::parseScript(p->script, notes, e);
    const sqn::DiceLimits lim;
    const double limit = type == sqn::DiceType::Pad ? lim.tailSecondsPad : lim.tailSeconds;
    double lastOff = 0;
    for (const sqn::Note& n : notes) lastOff = std::max(lastOff, n.time + n.length);

    render::Options o;
    o.settled = true;
    o.patchGainDb = static_cast<float>(d.setting(sqn::Setting::PatchGainDb));
    o.masterGainDb = static_cast<float>(sqn::settingInfo(sqn::Setting::MasterGainDb).def);
    o.polyphony = static_cast<int>(d.setting(sqn::Setting::Polyphony));
    o.mode = static_cast<sqn::VoiceMode>(static_cast<int>(d.setting(sqn::Setting::VoiceMode)));
    long long frames = 0;
    const auto ev = sqn::toEvents(notes, o.sampleRate, &frames, std::max(p->tail, limit + 0.5));
    render::Audio a = render::renderEvents(sqn::toPatchDef(d), ev, frames, o, [&](sqn::Synth& s) {
        s.setGlideTime(static_cast<float>(d.setting(sqn::Setting::GlideTime)));
        s.setTuning(static_cast<float>(d.setting(sqn::Setting::TuningA4)));
        sqn::applyParams(d, s);
    });
    Remeasure out;
    double tail = 0;
    const double tailFrom = type == sqn::DiceType::Fx ? lim.fxEndSeconds : lastOff + limit;
    for (size_t i = static_cast<size_t>(tailFrom * o.sampleRate + 0.5); i < a.l.size(); ++i)
        tail = std::max({tail, static_cast<double>(std::fabs(a.l[i])), static_cast<double>(std::fabs(a.r[i]))});
    out.tailDb = render::toDb(tail);
    const size_t window = static_cast<size_t>((lastOff + p->tail) * o.sampleRate + 0.5);
    a.l.resize(std::min(window, a.l.size()));
    a.r.resize(a.l.size());
    out.report = render::measure(a);
    out.picture = picture(a.l, a.r, o.sampleRate);
    out.hash = out.report.hash;
    return out;
}

}  // namespace dicetool
