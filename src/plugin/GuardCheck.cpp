// SPDX-License-Identifier: AGPL-3.0-only
#include "GuardCheck.h"

#include <chrono>
#include <cmath>

#include <juce_core/juce_core.h>

#include "sqn/mcp/loudness.h"

namespace ui
{
void GuardCheck::cancel()
{
    stop = true;
    if (worker.joinable())
        worker.join();
}

GuardCheck::View GuardCheck::view()
{
    View v;
    v.guarded = session.guarded();
    if (! v.guarded)
    {
        cancel();
        revision = 0;
        return v;
    }
    const double volume = session.document().setting (sqn::Setting::MasterGainDb);
    const int step = static_cast<int> (std::lround (volume));
    if (session.contentRevision() != revision || step != master || ! juce::exactlyEqual (session.sampleRate(), rate))
    {
        cancel();
        revision = session.contentRevision();
        master = step;
        rate = session.sampleRate();
        stop = done = false;
        ++started;
        worker = std::thread ([this, d = session.document(), volume, hz = rate]
        {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (8);
            const auto r = sqn::mcp::releaseRise (d, volume, [this, deadline] { return stop.load() || std::chrono::steady_clock::now() > deadline; }, hz);
            rise = r ? *r : -1.0;
            done = true;
        });
    }
    v.measured = started;
    if (done)
    {
        v.measure = rise >= 0.0 ? sqn::mcp::Measure::Done : sqn::mcp::Measure::Failed;
        v.riseDb = rise >= 0.0 ? rise : 0.0;
    }
    return v;
}
}
