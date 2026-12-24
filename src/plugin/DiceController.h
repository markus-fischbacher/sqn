// The dice of one plugin instance (docs/SPEC-wuerfel-v0.1.md): the choices of the panel, the dice thread, the history of
// throws and the locks. Owned by the processor, so it outlives the editor; the editor only shows it.
//
// Threads (spec section 3): everything here is message thread only, except run(). The dice thread gets a COPY of the patch
// and calls sqn::roll(); it never sees the session or the processor. The result waits under a lock until poll() takes it
// (the processor's timer), so the message thread never waits for a throw. A newer job cancels the older one.
#pragma once
#include <juce_events/juce_events.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "sqn/dice.h"
#include "sqn/session.h"

class SqnProcessor;

namespace ui
{
// The safety net (package 7) is plugged in HERE, and nowhere else: it renders each candidate on the dice thread.
sqn::DiceJudge makeDiceJudge();

class DiceController : public juce::ChangeBroadcaster, private sqn::Listener, private juce::Thread
{
public:
    static constexpr int kMaxHistory = 50;  // spec section 11 (W13)

    explicit DiceController (SqnProcessor&);
    ~DiceController() override;  // cancels a running throw and waits for the thread

    // ---- the choices of the panel. They start from the patch's `dice` field whenever a patch comes in that has one.
    sqn::DiceType type() const { return type_; }
    void setType (sqn::DiceType);
    int strength (sqn::DiceMode m) const { return m == sqn::DiceMode::New ? strengthNew_ : strengthMutate_; }
    void setStrength (sqn::DiceMode, int);
    void adoptRecord (const sqn::DiceInfo&);  // a preset was loaded: type and strength of its record, if it has one

    // ---- the seed (spec 2.4). A typed seed counts for the next click on either button.
    juce::String seedText() const;        // the typed one, else the seed of the patch's last throw, else ""
    bool enterSeed (const juce::String&); // false: SQN-D004 (the message is in takeMessage)
    bool seedInvalid() const { return seedInvalid_; }
    juce::String copyCode() const;        // "BASS1-050-7K3M-9QXD" of the last throw, "" before the first

    // ---- a throw
    void roll (sqn::DiceMode);
    bool rolling() const { return pendingJob_ != 0; }
    int attempt() const { return attempt_.load(); }                              // 1.. while rolling
    double rollingForMs() const { return rolling() ? juce::Time::getMillisecondCounterHiRes() - startedMs_ : 0.0; }
    void poll();                                                                 // takes a finished throw
    void setJudge (sqn::DiceJudge j) { judge_ = std::move (j); }                 // for the next throw

    // ---- history (this instance only, not in the project)
    bool canPrevious() const { return cursor_ > 0; }
    bool canNext() const { return cursor_ >= 0 && cursor_ + 1 < static_cast<int> (history_.size()); }
    void previous() { show (cursor_ - 1); }
    void next() { show (cursor_ + 1); }
    int historySize() const { return static_cast<int> (history_.size()); }
    int historyPosition() const { return cursor_; }

    // ---- locks (spec section 7), each one undoable command
    void setSlotsLocked (const std::vector<sqn::SlotId>&, bool locked);
    void setKnobLocked (int knob, bool locked);  // 0-based pool knob
    void unlockAll();

    // ---- the heart (spec section 11): the preset library saves the throw on its own thread, as a favourite
    bool canKeep() const;                        // the patch is a throw and no save is under way
    bool keeping() const { return saving_; }
    bool kept() const;                           // the patch sounds like the one the heart saved
    void keep();

    // What the person should read about the last action: an error (SQN-D001 to D004) or a note (D005, heart). Taken once.
    std::optional<sqn::Diagnostic> takeMessage();

private:
    void documentChanged (const sqn::ChangeInfo&) override;
    void run() override;  // the dice thread
    void show (int index);
    void apply (const sqn::Command&);
    void applySound (sqn::Document);             // a throw or a history entry: no origin, the master stays
    void adoptPatchChoices();
    void say (const sqn::Diagnostic&);

    SqnProcessor& proc_;
    sqn::DiceType type_ = sqn::DiceType::Kick;
    int strengthNew_ = 50, strengthMutate_ = 30;
    std::optional<uint64_t> typedSeed_;
    juce::String typedText_;
    bool seedInvalid_ = false;
    sqn::DiceJudge judge_;
    bool saving_ = false;
    std::optional<sqn::Document> kept_;
    std::optional<sqn::Diagnostic> message_;

    std::vector<sqn::Document> history_;  // entry 0: the sound before the first throw
    int cursor_ = -1;

    // message thread
    uint64_t jobs_ = 0, pendingJob_ = 0, edits_ = 0, editsAtStart_ = 0;
    bool applying_ = false;
    double startedMs_ = 0.0;

    // shared with the dice thread
    struct Job
    {
        sqn::Document start;
        sqn::DiceRequest request;
        sqn::DiceJudge judge;
    };
    struct Done
    {
        uint64_t job = 0;
        sqn::DiceResult result;
    };
    juce::CriticalSection lock_;  // message and dice thread only, held for moves
    std::unique_ptr<Job> waiting_;
    std::unique_ptr<Done> done_;
    std::atomic<uint64_t> newest_ { 0 };
    std::atomic<int> attempt_ { 1 };

    JUCE_DECLARE_WEAK_REFERENCEABLE (DiceController)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DiceController)
};
}
