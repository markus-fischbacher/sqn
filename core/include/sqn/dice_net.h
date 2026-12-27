// The safety net of the dice (docs/SPEC-wuerfel-v0.1.md section 8, checks 3 to 10 and levelling): plays a candidate on
// the phrase of its type in the background, rejects it or sets its `patch_gain_db`. JUCE-free. Not for the audio
// thread: it allocates and takes a while.
#pragma once

#include <functional>

#include "dice.h"

namespace sqn {

// The limits of the checks, fixed in the code. Only -50 and -18 LUFS are decided; the rest are starting values (W17).
struct DiceLimits {
    double outlierPeakDb = 24.0;   // 3
    double silentLufs = -50.0;     // 4
    double gapSeconds = 0.5;       // 5 (pad: gapSecondsPad)
    double gapSecondsPad = 1.5;
    double gapPeakDb = -40.0;
    double loudPeakDb = -1.0;      // 6: the limiter ceiling
    double audiblePeakDb = -60.0;  // 6: a 10 ms piece counts from this peak on
    double loudShare = 0.5;
    double flatness = 0.35;        // 7
    double flatnessRmsDb = -50.0;
    double lowShare = 0.5;         // 8 (bass): share of the energy under lowHz
    double lowHz = 300.0;
    double tailSeconds = 1.0;      // 9 (pad: tailSecondsPad) after the last note-off
    double tailSecondsPad = 4.0;
    double tailPeakDb = -60.0;
    double fxEndSeconds = 4.5;     // 9 (FX): silent from here on, although the key is still held (every recipe ends by 4 s)
    double targetLufs = -18.0;     // 10
    double maxPeakDb = -1.5;
    double maxShortfallDb = 3.0;
    double gainStepDb = 0.25;
    double maxGainDb = 24.0;
    bool effects = false;  // the level renders play the effects too (drafts of an AI; the dice levels without them)
};

// What the net heard. Values are rounded as they are compared (spec 9); -inf for silence. A value stays 0 if an earlier
// check already refused the candidate.
struct DiceMeasure {
    DiceReject reject = DiceReject::None;
    double lufs = 0, peakDb = 0;  // first render: limiter off, patch gain 0
    double loudShare = 0, flatness = 0, lowShare = 0, tailDb = 0;
    double gainDb = 0;            // the patch gain that was set
    double finalLufs = 0;         // second render (limiter on) at gainDb
    int renders = 0;
};

// Checks 3 to 10. `type` chooses the phrase and the type rules. On success `candidate.settings` gets patch_gain_db.
// `cancelled` is asked every 4096 samples; the result is then DiceReject::Cancelled.
DiceMeasure diceProbe(Document& candidate, DiceType type, const std::function<bool()>& cancelled = {}, const DiceLimits& limits = {});

// The net as the judge of roll(): the type noted in the candidate, else the requested one (spec 8.1).
DiceJudge diceSafetyNet();

// The probe render itself (spec 8.1), for tests: 48 kHz, blocks of 128, own math, 120 BPM from beat 0, default master,
// effects off, the candidate's macros, knobs and voice settings. False if cancelled.
bool diceRender(const Document& candidate, const char* phraseKey, double tailSeconds, double patchGainDb, bool limiter, std::vector<float>& left,
                std::vector<float>& right, const std::function<bool()>& cancelled = {}, bool effects = false);

}  // namespace sqn
