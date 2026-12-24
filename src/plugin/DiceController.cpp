#include "DiceController.h"

#include <algorithm>
#include <string>
#include <utility>

#include "PluginProcessor.h"
#include "sqn/dice_net.h"
#include "Ui.h"

namespace ui
{
sqn::DiceJudge makeDiceJudge() { return sqn::diceSafetyNet(); }

namespace
{
juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
}

DiceController::DiceController (SqnProcessor& p) : juce::Thread ("SQN dice"), proc_ (p), judge_ (makeDiceJudge())
{
    proc_.session().addListener (this);
}

DiceController::~DiceController()
{
    proc_.session().removeListener (this);
    newest_.store (++jobs_);  // a running throw gives up at its next check
    signalThreadShouldExit();
    notify();
    stopThread (-1);  // never killed: it only works on its own copy and ends soon after the cancel
}

void DiceController::setType (sqn::DiceType t)
{
    if (t == type_)
        return;
    type_ = t;
    sendChangeMessage();
}

void DiceController::setStrength (sqn::DiceMode m, int v)
{
    (m == sqn::DiceMode::New ? strengthNew_ : strengthMutate_) = juce::jlimit (0, 100, v);
}

void DiceController::adoptPatchChoices()
{
    const auto& info = proc_.session().document().dice;
    typedSeed_.reset();
    typedText_.clear();
    seedInvalid_ = false;
    adoptRecord (info);
}

void DiceController::adoptRecord (const sqn::DiceInfo& info)
{
    if (! info.present)
        return;
    type_ = info.type;
    strengthNew_ = info.strengthNew;
    strengthMutate_ = info.strengthMutate;
    sendChangeMessage();
}

void DiceController::documentChanged (const sqn::ChangeInfo& info)
{
    // What the person, a preset or the host's project did makes a running throw stale; automation does not (spec section 3).
    if (info.cause != sqn::Cause::Host)
        ++edits_;
    if (info.cause == sqn::Cause::Load)
        adoptPatchChoices();
    sendChangeMessage();
}

juce::String DiceController::seedText() const
{
    if (typedText_.isNotEmpty())
        return typedText_;
    const auto& info = proc_.session().document().dice;
    return info.present ? utf8 (sqn::formatDiceSeed (info.seed)) : juce::String();
}

bool DiceController::enterSeed (const juce::String& text)
{
    const auto t = text.trim();
    if (t == seedText())  // nothing typed: the field shows the last throw's seed, or the seed already entered
        return ! seedInvalid_;
    typedSeed_.reset();
    typedText_.clear();
    seedInvalid_ = false;
    if (t.isEmpty())
    {
        sendChangeMessage();
        return true;
    }
    const auto in = sqn::parseDiceInput (text.toStdString());
    typedText_ = t;
    seedInvalid_ = ! in.ok;
    if (! in.ok)
    {
        say (in.error);
        return false;
    }
    typedSeed_ = in.seed;
    typedText_ = utf8 (sqn::formatDiceSeed (in.seed));
    // A full code brings its type and strength (spec 2.4).
    if (in.type)
        type_ = *in.type;
    if (in.strength)
        strengthNew_ = strengthMutate_ = *in.strength;
    if (! in.note.code.empty())
        say (in.note);
    else
        sendChangeMessage();
    return true;
}

juce::String DiceController::copyCode() const
{
    const auto& info = proc_.session().document().dice;
    if (! info.present)
        return {};
    return utf8 (sqn::formatDiceCode (info.type, info.mode == sqn::DiceMode::New ? info.strengthNew : info.strengthMutate, info.seed));
}

void DiceController::roll (sqn::DiceMode mode)
{
    if (seedInvalid_)  // a wrong seed is not silently replaced by a random one
    {
        say (sqn::parseDiceInput (typedText_.toStdString()).error);
        return;
    }
    auto job = std::make_unique<Job>();
    job->start = proc_.session().document();
    job->request.type = type_;
    job->request.mode = mode;
    job->request.seed = typedSeed_ ? *typedSeed_ : sqn::diceNewSeed();
    job->request.strength = strength (mode);
    job->request.lang = ui::lang();
    job->request.job = ++jobs_;
    job->judge = judge_;
    typedSeed_.reset();
    typedText_.clear();
    pendingJob_ = job->request.job;
    editsAtStart_ = edits_;
    startedMs_ = juce::Time::getMillisecondCounterHiRes();
    attempt_.store (1);
    newest_.store (pendingJob_);
    {
        const juce::ScopedLock sl (lock_);
        waiting_ = std::move (job);
    }
    if (! isThreadRunning())
        startThread (juce::Thread::Priority::low);
    notify();
    sendChangeMessage();
}

void DiceController::run()
{
    while (! threadShouldExit())
    {
        std::unique_ptr<Job> job;
        {
            const juce::ScopedLock sl (lock_);
            job = std::move (waiting_);
        }
        if (job == nullptr)
        {
            wait (-1);
            continue;
        }
        sqn::DiceJudge judge;
        if (job->judge)
            judge = [this, &job, n = 0] (sqn::Document& c, const sqn::DiceRequest& r, const std::function<bool()>& cancelled) mutable
            {
                attempt_.store (++n);  // for "try 2 of 8"; candidates refused before the judge are not counted
                return job->judge (c, r, cancelled);
            };
        auto done = std::make_unique<Done>();
        done->job = job->request.job;
        done->result = sqn::roll (job->start, job->request, newest_, judge);
        const juce::ScopedLock sl (lock_);
        done_ = std::move (done);
    }
}

void DiceController::poll()
{
    std::unique_ptr<Done> done;
    {
        const juce::ScopedLock sl (lock_);
        done = std::move (done_);
    }
    if (done == nullptr || done->job != pendingJob_)
        return;
    pendingJob_ = 0;
    if (edits_ != editsAtStart_ || done->result.cancelled)  // the person changed something meanwhile: the throw is dropped
    {
        sendChangeMessage();
        return;
    }
    if (! done->result.ok)
    {
        say (done->result.error);
        return;
    }
    if (history_.empty())
        history_.push_back (proc_.session().document());
    sqn::Document thrown = done->result.doc;
    // A new throw that leaves nothing of the AI ends the guard; a mutation, and a throw with parts of the AI, keep it.
    if (thrown.dice.mode == sqn::DiceMode::New)
        thrown.ai = proc_.session().aiAfterThrow (thrown);
    applySound (std::move (thrown));
    history_.push_back (proc_.session().document());
    if (static_cast<int> (history_.size()) > kMaxHistory)
        history_.erase (history_.begin() + 1);  // entry 0, the starting sound, stays
    cursor_ = static_cast<int> (history_.size()) - 1;
    sendChangeMessage();
}

// One undo step inside one host gesture (spec section 10).
void DiceController::apply (const sqn::Command& c)
{
    proc_.beginEdit();
    const auto r = proc_.execute (c);
    proc_.endEdit();
    if (! r.ok && ! r.errors.empty())
        say (r.errors.front());
}

// The preset session brings a whole sound in: the master stays (V16) and the origin is cleared, so that "Save" never writes
// over the preset that was loaded before. Undo brings the old patch back with its origin.
void DiceController::applySound (sqn::Document d)
{
    proc_.beginEdit();
    const auto r = proc_.presets().loadSound (std::move (d));
    proc_.endEdit();
    if (! r.ok && ! r.errors.empty())
        say (r.errors.front());
}

void DiceController::show (int index)
{
    if (index < 0 || index >= static_cast<int> (history_.size()))
        return;
    newest_.store (++jobs_);  // a running throw is for the sound that is being left
    pendingJob_ = 0;
    const auto& now = proc_.session().document();
    auto d = history_[static_cast<size_t> (index)];
    d.locks = now.locks;  // the locks of now stay (spec section 11)
    cursor_ = index;
    applySound (std::move (d));
    adoptPatchChoices();
    sendChangeMessage();
}

void DiceController::setSlotsLocked (const std::vector<sqn::SlotId>& ids, bool locked)
{
    auto locks = proc_.session().document().locks;
    for (const auto id : ids)
    {
        locks.slots.erase (std::remove (locks.slots.begin(), locks.slots.end(), id), locks.slots.end());
        if (locked)
            locks.slots.push_back (id);
    }
    apply (sqn::SetDiceLocks { locks });
}

void DiceController::setKnobLocked (int knob, bool locked)
{
    auto locks = proc_.session().document().locks;
    locks.knobs.erase (std::remove (locks.knobs.begin(), locks.knobs.end(), knob), locks.knobs.end());
    if (locked)
        locks.knobs.push_back (knob);
    apply (sqn::SetDiceLocks { locks });
}

void DiceController::unlockAll() { apply (sqn::SetDiceLocks {}); }

namespace
{
// What makes two patches the same sound for the heart: not the name and tags the preset gave it, the locks, the origin or
// the listening volume.
sqn::Document soundOnly (sqn::Document d)
{
    d.name.clear();
    d.meta = {};
    d.locks = {};
    d.source = nullptr;
    d.settings[static_cast<size_t> (sqn::Setting::MasterGainDb)] = 0;
    return d;
}
}

bool DiceController::canKeep() const { return ! saving_ && proc_.session().document().dice.present; }

bool DiceController::kept() const { return kept_ && soundOnly (proc_.session().document()) == *kept_; }

void DiceController::keep()
{
    if (! canKeep() || kept())  // a second click does nothing (W14)
        return;
    saving_ = true;
    const auto document = proc_.session().document();
    const auto ticket = proc_.presets().ticket();  // taken with the document
    const bool german = ui::lang() == sqn::Lang::De;
    auto written = std::make_shared<sqn::PresetWrite>();
    // The preset service finishes a save even when the instance closes; only the answer is dropped then.
    proc_.presetService().run (
        [document, german, written] (sqn::PresetFolder& folder) { *written = folder.saveThrow (document, german); },
        [self = juce::WeakReference<DiceController> (this), document, ticket, written]
        {
            if (self == nullptr)
                return;
            self->saving_ = false;
            if (written->ok)
            {
                self->kept_ = soundOnly (document);
                self->proc_.presets().saved (*written, ticket);
            }
            if (written->error)
                self->say (*written->error);
            self->sendChangeMessage();
        });
    sendChangeMessage();
}

void DiceController::say (const sqn::Diagnostic& d)
{
    message_ = d;
    sendChangeMessage();
}

std::optional<sqn::Diagnostic> DiceController::takeMessage()
{
    auto m = std::move (message_);
    message_.reset();
    return m;
}
}
