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

constexpr double kTargetLufs = -18.0;
constexpr double kMaxPeakDb = -1.5;

struct Phrase {
    const char* key;
    const char* script;
    double tail;
};

inline const Phrase* phrases(size_t& n) {
    static const Phrase defs[] = {
        {"init", "0 C3 100 0.4; 0.5 E3 100 0.4; 1 G3 100 0.4; 1.5 C4 100 0.4; 2.2 C3 100 1.8; 2.2 G3 100 1.8; 2.2 E4 100 1.8", 0.6},
        {"kick", "0 C2 100 0.3; 0.5 C2 100 0.3; 1 C2 100 0.3; 1.5 C2 100 0.3; 2 C2 100 0.3; 2.5 C2 100 0.3; 3 C2 100 0.3; 3.5 C2 100 0.3", 0.6},
        {"bass", "0 C2 100 0.4; 0.5 C2 85 0.4; 1 C3 100 0.4; 1.5 C2 85 0.4; 2 Ds2 100 0.4; 2.5 F2 90 0.4; 3 G2 100 0.4; 3.5 As1 95 0.4", 0.6},
        {"arp", "0 C3 100 4; 0 Ds3 100 4; 0 G3 100 4", 0.6},
        {"pad", "0 C3 100 4.5; 0 G3 100 4.5; 0 As3 100 4.5; 0 Ds4 100 4.5", 1.5},
        // presets/templates (the start choice): one phrase for all, two low held notes
        {"empty", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"heartbeat", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"waterdrop", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"siren", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"arpeggio", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"rollercoaster", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"piano", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"distortion", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"inverse", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"gravity", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"finalboss", "0 C2 100 2; 2.4 G2 100 2", 1.0},
    };
    n = sizeof(defs) / sizeof(defs[0]);
    return defs;
}

inline const Phrase* findPhrase(const std::string& key) {
    size_t n = 0;
    const Phrase* p = phrases(n);
    for (size_t i = 0; i < n; ++i)
        if (key == p[i].key) return &p[i];
    return nullptr;
}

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
