// The preset folder of one instance, on its own thread (docs/SPEC-presetverwaltung-v0.1.md section 9): reads and writes
// there, hands the immutable list back to the message thread. Nothing is read before the first run(), so constructing the
// plug-in touches no file. Message thread only (the jobs get the PresetFolder on the service's thread).
#pragma once
#include <juce_events/juce_events.h>

#include <functional>
#include <memory>

#include "sqn/preset_files.h"

namespace ui
{
class PresetService
{
public:
    PresetService();
    ~PresetService();  // finishes what was asked for first: a save is never dropped

    // The last list read; before the first one the factory presets alone.
    std::shared_ptr<const sqn::PresetList> list() const { return list_; }
    bool scanned() const { return scanned_; }  // false: the user presets are still to come ("wird gelesen …")

    // `job` (may be empty) runs on the service's thread, then the folder is read again, then `done` runs on the message
    // thread (not at all if the service is gone by then). Put results into something that `job` and `done` share.
    void run (std::function<void (sqn::PresetFolder&)> job, std::function<void()> done = {});
    void refresh (std::function<void()> done = {}) { run ({}, std::move (done)); }
    void refreshIfChanged();  // the browser's poll, about once a second (names, sizes, time stamps)

    // Every new list, before `done` (the processor finds the origin of a loaded project here).
    std::function<void (const sqn::PresetList&)> onList;
    // Tests: a trash of their own, never the real one. Must outlive the service.
    void setTrash (sqn::Trash& t) { trash_.other = &t; }

private:
    struct SystemTrash : sqn::Trash
    {
        sqn::Trash* other = nullptr;
        bool moveToTrash (const std::filesystem::path&) override;
    };
    SystemTrash trash_;
    sqn::PresetFolder folder_;
    std::shared_ptr<const sqn::PresetList> list_;
    std::string signature_;
    bool scanned_ = false;
    int running_ = 0;
    juce::ThreadPool pool_ { juce::ThreadPoolOptions().withNumberOfThreads (1).withThreadName ("SQN presets") };
    JUCE_DECLARE_WEAK_REFERENCEABLE (PresetService)
    JUCE_DECLARE_NON_COPYABLE (PresetService)
};
}
