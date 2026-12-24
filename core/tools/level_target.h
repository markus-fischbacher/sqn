// level_target.h: the ONE place for the factory preset level rule (shared by sqn_levels and sqn_hoermappe).
// Decision (Maxx, listening test 2026-12-20): equal loudness, all factory presets -18 LUFS (integrated, BS.1770), measured on
// the typical phrase of each preset (120 bpm, so one beat = 0.5 s). Only `patch_gain_db` is changed. The peak must stay under
// kMaxPeakDb, which leaves headroom to the limiter's -1 dBFS ceiling (the limiter would otherwise bend the measurement).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <vector>

#include "render_lib.h"

namespace leveltarget {

constexpr double kTargetLufs = sqn::kPresetLufs;
constexpr double kMaxPeakDb = -1.5;

// The phrases live in the core (sqn/phrases.h): the dice safety net plays the same ones.
using sqn::findPhrase;
using sqn::Phrase;
using sqn::phrases;

inline render::Audio play(const sqn::PatchDef& def, render::Options o, const std::string& script, double tail, long long* frames = nullptr) {
    std::vector<render::Note> notes;
    std::string e;
    if (!render::parseScript(script, notes, e)) std::fprintf(stderr, "script error: %s\n", e.c_str()), std::exit(2);
    o.tailSeconds = tail;
    long long f = 0;
    render::toEvents(notes, o.sampleRate, &f, tail);
    if (frames) *frames = f;
    return render::renderNotes(def, notes, o);
}

// Raise or lower the patch gain (before the limiter, like the real preset gain) until the integrated loudness hits `target`;
// never let the peak go above `maxPeakDb` (then the target is missed and the caller sees it in `out`). Returns the patch gain.
inline double solvePatchGain(const sqn::PatchDef& def, render::Options o, const std::string& script, double tail, double target,
                             double maxPeakDb, render::Audio& out, double gMin = -24.0, double gMax = 24.0) {
    double gain = o.patchGainDb;
    for (int it = 0; it < 6; ++it) {
        o.patchGainDb = static_cast<float>(std::clamp(gain, gMin, gMax));
        out = play(def, o, script, tail);
        const render::Report r = render::measure(out);
        const double step = std::min(target - r.lufs, maxPeakDb - r.peakDb);
        if (std::fabs(step) < 0.02) break;
        gain += step;
    }
    return o.patchGainDb;
}

}  // namespace leveltarget
