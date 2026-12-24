// A dice result measured again, apart from the safety net (spec 16, "10 000 Wuerfe"): the patch rendered as it would
// sound (its patch gain, limiter on, default master, effects off) on the phrase of its type, with the meter of the tools.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "render_lib.h"
#include "sqn/dice_net.h"

namespace dicetool {

struct Remeasure {
    render::Report report;  // over the loudness window of the phrase
    double tailDb = 0;      // peak from 1 s (pad: 4 s) after the last note-off
    uint64_t hash = 0;      // of the loudness window, for determinism
};

inline Remeasure remeasure(const sqn::Document& d, sqn::DiceType type) {
    const char* const keys[] = {"kick", "bass", "arp", "pad"};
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
    for (size_t i = static_cast<size_t>((lastOff + limit) * o.sampleRate + 0.5); i < a.l.size(); ++i)
        tail = std::max({tail, static_cast<double>(std::fabs(a.l[i])), static_cast<double>(std::fabs(a.r[i]))});
    out.tailDb = render::toDb(tail);
    const size_t window = static_cast<size_t>((lastOff + p->tail) * o.sampleRate + 0.5);
    a.l.resize(std::min(window, a.l.size()));
    a.r.resize(a.l.size());
    out.report = render::measure(a);
    out.hash = out.report.hash;
    return out;
}

}  // namespace dicetool
