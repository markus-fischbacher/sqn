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
    double lufs = kTargetLufs;  // a lower value only where the approved sound cannot reach the target without the limiter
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
        // presets/templates: the whole sounds of the science pack, each on the phrase it was approved with
        {"fm-bell", "0 C4 100 1.2; 1.0 E4 90 1.2; 2.0 G4 80 1.2; 3.0 C5 100 2.0", 4.0},
        {"fm-bass", "0 C2 110 0.35; 0.5 C2 80 0.2; 0.75 C3 100 0.2; 1 Ds2 100 0.4; 1.5 F2 90 0.4; 2 G2 110 0.9; 3 As1 100 0.9", 0.8},
        {"marimba", "0 C4 100 0.3; 0.25 E4 80 0.3; 0.5 G4 90 0.3; 0.75 A4 80 0.3; 1.0 C5 110 0.6; 1.75 G4 80 0.3; 2.0 E4 90 0.3; 2.5 C4 100 1.5", 2.0},
        {"membrane-tom", "0 G2 110 0.5; 0.5 G2 80 0.5; 1.0 D2 110 0.5; 1.25 D2 70 0.3; 1.5 C2 120 0.9; 2.5 D3 100 0.5", 1.5},
        {"cheby-lead", "0 C4 100 0.45; 0.5 Ds4 100 0.45; 1.0 G4 100 0.45; 1.5 As4 100 0.2; 1.75 G4 100 0.2; 2.0 C5 110 1.8", 0.8},
        // short and bright: its peak stops it at -20.95 LUFS (approved by ear like this)
        {"hihat-808",
         "0 C4 110 0.1; 0.125 C4 60 0.1; 0.25 C4 85 0.1; 0.375 C4 60 0.1; 0.5 C4 110 0.1; 0.625 C4 60 0.1; 0.75 C4 85 0.1; 0.875 C4 60 0.1; "
         "1 C4 110 0.1; 1.125 C4 60 0.1; 1.25 C4 85 0.1; 1.375 C4 60 0.1; 1.5 C4 110 0.1; 1.625 C4 60 0.1; 1.75 C4 85 0.1; 1.875 C4 60 0.1; 2 C4 110 0.5",
         1.0, -20.95},
        {"log-riser", "0 C3 100 4.0", 1.2},
        {"shepard-riser", "0 C1 100 12.0", 2.0},
        {"golden-melody", "0 C3 100 8.0", 0.8},
        {"euclid-perc", "0 C3 100 8.0", 0.8},
        {"doppler", "0 C3 100 5.0", 0.8},
        {"pump-pad", "0 C3 100 6.0; 0 Ds3 100 6.0; 0 G3 100 6.0; 0 As3 100 6.0", 1.5},
        // presets/templates/draft: candidates
        {"noise-hat", "0 C4 110 0.1; 0.25 C4 60 0.1; 0.5 C4 100 0.1; 0.75 C4 60 0.1; 1 C4 110 0.1; 1.25 C4 60 0.1; 1.5 C4 100 0.1; 1.75 C4 60 0.1; 2 C4 110 0.1; 2.25 C4 60 0.1; 2.5 C4 100 0.1; 2.75 C4 60 0.1; 3 C4 110 0.8", 1.0, -18.71},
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
