// SPDX-License-Identifier: AGPL-3.0-only
// "Klang behalten" (SPEC-mcp 3.4): whether the sound holds unreleased changes of an AI, and how much louder releasing
// them would make it. The measurement runs on a thread of its own. Message thread only.
#pragma once

#include <atomic>
#include <cstdint>
#include <thread>

#include "sqn/mcp/server.h"
#include "sqn/session.h"

namespace ui
{
class GuardCheck
{
public:
    struct View
    {
        bool guarded = false;
        sqn::mcp::Measure measure = sqn::mcp::Measure::Pending;
        double riseDb = 0.0;    // releasing makes it this much louder (only if measured)
        uint64_t measured = 0;  // which measurement this is: another state of the session, another number
    };

    explicit GuardCheck (sqn::Session& s) : session (s) {}
    ~GuardCheck() { cancel(); }
    GuardCheck (const GuardCheck&) = delete;
    GuardCheck& operator= (const GuardCheck&) = delete;

    // The state now; starts a new measurement if the sound, the master or the sample rate changed since the last one.
    View view();

private:
    void cancel();

    sqn::Session& session;
    std::thread worker;
    std::atomic<bool> stop { false }, done { false };
    double rise = -1.0;  // written by the worker before `done`; below 0: not measured
    uint64_t revision = 0;
    int master = 0;
    double rate = 0.0;
    uint64_t started = 0;  // measurements so far
};
}
