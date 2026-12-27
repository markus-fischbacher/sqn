#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <deque>
#include <mutex>
#include <memory>
#include <vector>

#include "AppSupport.h"
#include "BlockFolder.h"
#include "DiceController.h"
#include "GuardCheck.h"
#include "McpLink.h"
#include "PresetService.h"
#include "sqn/engine.h"
#include "sqn/host_params.h"
#include "sqn/preset_session.h"
#include "sqn/preview.h"
#include "sqn/session.h"
#include "sqn/status_meters.h"
#if defined(SQN_DEV_TOOLS)
#include <memory>
#include "DevMailbox.h"
#endif

class SqnProcessor;
juce::AudioProcessorEditor* createSqnEditor (SqnProcessor&);

// One host parameter. Always 0..1 towards the host; the real value is min + norm * (max - min) with the range of the
// document's knob (macros 0..1, fixed parameters: the range of their setting). The display name can change at run time
// (host-test pattern, tested in Live and Logic): the ID stays, only the name changes.
class SqnParam : public juce::AudioParameterFloat
{
public:
    explicit SqnParam (const sqn::HostParamSpec& s);

    juce::String getName (int maxLen) const override;
    bool setDisplayName (const juce::String& n);  // message thread; true if it changed
    juce::String getText (float norm, int maxLen) const override;
    float getValueForText (const juce::String& text) const override;
    float getDefaultValue() const override { return defaultNorm.load (std::memory_order_relaxed); }
    // Switches and choices (effect on/off, note value, quality) are steps for the host, so it can show a switch or a list.
    int getNumSteps() const override;
    bool isDiscrete() const override { return getNumSteps() != juce::AudioProcessor::getDefaultNumParameterSteps(); }
    bool isBoolean() const override { return getNumSteps() == 2; }

    float realFromNorm (float norm) const
    {
        return sqn::mapFromNorm (rangeMin.load (std::memory_order_relaxed), rangeMax.load (std::memory_order_relaxed), norm);
    }
    float normFromReal (float v) const
    {
        return sqn::mapToNorm (rangeMin.load (std::memory_order_relaxed), rangeMax.load (std::memory_order_relaxed), v);
    }

    const sqn::HostParamSpec spec;
    // Written on the message thread, read on any thread.
    std::atomic<float> rangeMin { 0.0f }, rangeMax { 1.0f }, defaultNorm { 0.0f };
    bool gestureOpen = false;  // message thread: a host gesture is open for this parameter

private:
    mutable juce::SpinLock nameLock;  // names are read on host and message threads, never on the audio thread
    juce::String displayName;
};

// MIDI in, stereo out. Owns the Synth, the PatchExchange and the Session (the document). Threads:
//   audio thread:   processBlock only: host automation -> Synth fast path (atomics), MIDI, rendering. Nothing else.
//   message thread: Session, the UI, the timer that carries host-moved values into the document.
class SqnProcessor : public juce::AudioProcessor, private juce::Timer, private juce::AsyncUpdater, private sqn::Listener
{
public:
    SqnProcessor();
    ~SqnProcessor() override;

    void prepareToPlay (double sampleRate, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // Bypassed: silent, and nothing keeps sounding behind it (a key let go meanwhile must not hang afterwards).
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    // The host wants no leftovers (VST3: processing switched off; AU: Reset): voices and effect tails go. Any thread.
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    // The effects' tail (reverb, delay feedback), from the current settings: the host keeps rendering after the last note so an
    // offline bounce does not cut it. 0 with all effects off. Atomics only: any thread.
    double getTailLengthSeconds() const override { return synth_.effectsTailSeconds(); }
    // The DAW's preset list (SPEC-presetverwaltung section 10, core/include/sqn/preset_library.h): 128 places that never
    // change. 0 is "current sound", then the factory presets, the rest is free. Any thread; a choice is loaded on the message thread.
    int getNumPrograms() override { return sqn::kProgramCount; }
    int getCurrentProgram() override { return program_.load(); }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    // A host may save from a thread of its own: it then gets the sound as the message thread last left it (keepForSaving),
    // without waiting for that thread, which may be waiting for this one.
    // State = the patch file (docs/SPEC-patchformat-v1.0.md): the same JSON bytes as a .sqnpatch file.
    // setStateInformation compiles synchronously (Session::loadFromBytes) before the next block, then the document
    // listener moves the host parameters to the loaded values (no undo step: load clears the history).
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- Message thread: the way the UI, the dice and MCP change the patch. ----
    sqn::Session& session() { return session_; }
    // Loads the states and programs that other threads asked for (see WaitingLoad). Message thread.
    void applyWaitingLoads();

    // Everything that changes the document from inside the plugin goes through these. A change that moves host parameters
    // is reported to the host as a gesture (begin, value, end): one per command, or, between beginEdit and endEdit
    // (a knob drag, the dice), one per parameter for the whole edit. Nesting is counted.
    sqn::CommandResult execute (const sqn::Command& cmd) { interruptStepEdit(); applyWaitingLoads(); return session_.execute (cmd); }
    sqn::CommandResult undo (std::span<const sqn::Setting> keep = {}) { interruptStepEdit(); applyWaitingLoads(); return session_.undo (keep); }
    sqn::CommandResult redo() { interruptStepEdit(); applyWaitingLoads(); return session_.redo(); }
    sqn::CommandResult load (sqn::Document d) { interruptStepEdit(); applyWaitingLoads(); return session_.load (std::move (d)); }
    void beginEdit();
    void endEdit();
    // Ends whatever is still open. For the editor that closes: a drag that is under way gets no mouse-up any more.
    void endOpenEdits();
    // A wheel or trackpad gesture (and a held arrow key) is one edit like a drag, but nothing says when it ends. `change` is one
    // step of it on `control`: the first opens an edit, which stays open until kStepPauseMs pass without a step (and `heldKey`,
    // 0 for the wheel, is up), another control steps, or anything else edits, loads or saves.
    void stepEdit (const void* control, int heldKey, const std::function<void()>& change);
    void endStepEdit (const void* control = nullptr);  // nullptr: whichever is open
    void interruptStepEdit()  // for whatever is not a step itself
    {
        if (! stepping_)
            endStepEdit();
    }
    static constexpr int kStepPauseMs = 400;

    // Presets (message thread): loading, A/B, back to original and initialise go through presets(), files through
    // presetService() (made at the first call; it reads nothing before it is asked to).
    sqn::PresetSession& presets() { applyWaitingLoads(); return presets_; }
    sqn::PresetSession& presetsAsIs() { return presets_; }  // inside an AI's request: a load that arrived since comes after it
    ui::PresetService& presetService();

    const std::vector<SqnParam*>& hostParams() const { return params_; }

    // One step of the 30 Hz timer: carries host-moved parameter values into the document. Public for the tests.
    void pollHostParams();

    // Host automation that tries to move a knob while a macro controls it (the macro wins, SPEC-oberflaeche section 3). The audio thread only
    // bumps a per-knob atomic counter; the message thread (timer, or a test) turns it into at most one onAutomationIgnored call per knob
    // and 2 s. Message thread only.
    std::function<void (bool effect, int index, int macro)> onAutomationIgnored;  // index: knob 0..63, or the sqn::Fx of an effect control
    void serviceIgnoredAutomation (double nowMs);
    void serviceIgnoredAutomation() { serviceIgnoredAutomation (juce::Time::getMillisecondCounterHiRes()); }
    static constexpr double kIgnoredAutomationIntervalMs = 2000.0;

    // Panic (any thread, lock-free): all voices fade out in 2 ms, the sustain pedal goes up and the effect tails fade out (about 30 ms)
    // and are cleared. The audio thread takes it over at the start of its next block.
    void panic() { synth_.requestPanic(); preview_.stop(); }

    // ---- "Listen" in the library (sqn/preview.h): a second engine of its own, mixed on top of the output. Message thread.
    // Plays one note of `d`; the patch, the undo history, the host parameters and sounding notes stay as they are. It follows the
    // master down and the host's tempo, is not recorded, and an offline render never contains it. False: `d` does not compile.
    bool startPreview (sqn::Document d, int note, double holdSeconds);
    void stopPreview() { preview_.stop(); }
    bool previewPlaying() const { return preview_.playing(); }
    bool previewAllocated() const { return preview_.allocated(); }  // tests: the second engine only exists after a first use

    // ---- The blocks: built-in ones and the user's folder (BlockFolder.h). Message thread. The session takes the copies of typed
    // block calls from the same library. A reference from blockLibrary() is valid until the next reloadBlocks().
    const sqn::BlockLibrary& blockLibrary() const { return blocks_ != nullptr ? *blocks_ : sqn::BlockLibrary::builtin(); }
    void reloadBlocks (bool createFolder);

    // ---- The MCP server (McpLink.h): off unless the person switched it on. Message thread.
    ui::McpLink& mcp() { return mcp_; }
    ui::GuardCheck& guard() { return guard_; }
    void updateTrackProperties (const TrackProperties& p) override { mcp_.setTrackName (p.name.value_or (juce::String())); }

    // ---- The dice (DiceController.h): its own thread, history and choices. Message thread.
    ui::DiceController& dice() { return *dice_; }

    // Output level for the meter. The audio thread only does relaxed atomic stores; the UI timer takes and resets them.
    // takePeak(): largest absolute sample since the last call (linear). takeClip(): a sample reached 0 dBFS since the last call.
    float takePeak() { return peak_.exchange (0.0f, std::memory_order_relaxed); }
    bool takeClip() { return clip_.exchange (false, std::memory_order_relaxed); }

    // The status line's two displays (sqn/status_meters.h), per instance. Written by the audio thread, read by the editor's timer.
    // The load is SQN's own processBlock, measured; offline renders do not count. The MIDI activity is what came in through the
    // host's (app: the devices') MIDI input: not the app's screen or computer keys, not the library's "listen".
    const sqn::LoadMeter& loadMeter() const { return loadMeter_; }
    sqn::LoadMeter& loadMeterForTest() { return loadMeter_; }  // a test cannot make a block slow on purpose
    // A state or program from another thread waits for the message thread (tests: they cannot guess how long that takes).
    bool loadWaitingForTest()
    {
        const std::lock_guard<std::mutex> lock (savedLock_);
        return ! waiting_.empty();
    }
    const sqn::MidiActivity& midiActivity() const { return midiActivity_; }

    // The live markers of the curve display (core/include/sqn/live.h): written by the audio thread, read by the UI timer. Lock-free.
    const sqn::LiveSnapshot& liveSnapshot() const { return synth_.live(); }

    // "Kein Ton?" (core/include/sqn/no_sound.h): how far the signal got since the last call. Lock-free; the editor's timer takes it.
    sqn::SoundReport takeSoundReport() { return synth_.takeSoundReport(); }

    // The start choice (templates, SPEC-oberflaeche section 3) is offered while this is true: a new instance that has neither loaded
    // a host state nor been through the choice. The editor clears it when the choice was made or closed.
    bool startChoicePending() const { return startChoicePending_.load(); }
    void startChoiceDone() { startChoicePending_.store (false); }

    // ---- Standalone app (SPEC-oberflaeche section 10). Everything here is off in a plug-in.
    // setAppMode (true) turns on the app's own tempo, the UI MIDI queue and MIDI learn (the map is read from the user settings).
    void setAppMode (bool on);
    bool appMode() const { return app_.enabled(); }
    AppSupport& app() { return app_; }
    // The host-parameter ID ("m1", "k3", "master") of a control, "" when it is no host parameter (then it cannot be learned).
    static std::string hostParamId (sqn::ParamKind, int index);
    static std::string hostParamIdOfSetting (sqn::Setting);
    juce::String hostParamName (const std::string& id) const;  // what the control is called now ("" = unknown ID)
    // Moves a host parameter as a gesture (the way a controller moves it); false for an unknown ID. Message thread.
    bool setHostParamNorm (const std::string& id, float norm);
    // One step of the learn service: takes the controllers the audio thread saw, learns or moves. The timer calls it; tests too.
    void serviceMidiLearn();
    void storeMidiLearnMap();  // after a change of app().learn.map(): into the user settings (global, not in the patch)

#if defined(SQN_DEV_TOOLS)
    ui::dev::DevMailbox& devMailbox() { return *devMailbox_; }

    // How long processBlock took, as a share of the block's own length, and blocks with a NaN or infinity in the output. For the live
    // test (the CPU peak while a patch changes). One writer (audio thread), relaxed atomics: it never blocks or allocates.
    struct DevLoad
    {
        std::atomic<uint32_t> blocks { 0 }, over { 0 }, nonFinite { 0 };
        std::atomic<float> max { 0.0f };
        void reset() { blocks = 0; over = 0; nonFinite = 0; max = 0.0f; }
    } devLoad;
#endif
    // Latency is fixed at 0 (default); nothing to report.
private:
    void documentChanged (const sqn::ChangeInfo&) override;
    void timerCallback() override;
    void handleAsyncUpdate() override { applyWaitingLoads(); }
    void syncHostFromDocument (bool values);
    void setHostValue (SqnParam&, float norm);
    float documentNorm (const SqnParam&) const;
    std::vector<float> lastHostNorm_;  // message thread: the host value each parameter had at the last poll or sync

    sqn::PatchExchange exchange_;
    sqn::Synth synth_;
    std::shared_ptr<const sqn::BlockLibrary> blocks_;  // before the session, which points at it
    sqn::Session session_ { &exchange_ };
    sqn::PresetSession presets_ { session_ };
    std::unique_ptr<ui::PresetService> presetService_;
    std::atomic<int> program_ { 0 };
    // Message thread. > 0 while the host may still repeat its stored "Program" value after a state (setStateInformation).
    static constexpr int kProgramRepeatTicks = 300;  // 10 s of the 30 Hz timer; Live took under 0.2 s
    std::atomic<int> repeatTicks_ { 0 };  // written on the message thread only
    bool stateUnreadable_ = false;
    const juce::String currentSoundName_;  // the name of program 0, fixed for the life of the instance
    sqn::PreviewPlayer preview_;
    std::atomic<double> hostBpm_ { 120.0 };  // the last tempo of the host (audio thread writes), for the preview
    std::vector<SqnParam*> params_;  // owned by the AudioProcessor (addParameter), in DAW order
    std::vector<SqnParam*> openGestures_;
    int editDepth_ = 0;
    const void* stepOwner_ = nullptr;  // the control whose wheel or key edit is open (stepEdit)
    int stepKey_ = 0;
    bool stepping_ = false;
    juce::TimedCallback stepPause_ { [this]
    {
        if (stepKey_ == 0 || ! juce::KeyPress::isKeyCurrentlyDown (stepKey_))  // key repeat may start later than the pause
            endStepEdit();
    } };
    std::vector<float> lastNorm_;  // audio thread only: last value handed to the Synth
    // Bound knobs and ignored host moves: knobBound_ (macro index or -1) is written by the message thread when the document changes and
    // read by the audio thread; ignoredCount_ counts host moves of a bound knob (audio thread), seenIgnored_ and lastIgnoredShown_ are message thread.
    // ownWrite_: the host value the message thread wrote itself (undo, load) is no automation; matched by value, so a stale entry cannot swallow a real move.
    std::array<std::atomic<int>, sqn::kNumKnobs> knobBound_;
    std::array<std::atomic<uint32_t>, sqn::kNumKnobs> ignoredCount_;
    std::array<std::atomic<float>, sqn::kNumKnobs> ownWrite_;  // the norm the message thread wrote itself (NaN = none)
    std::array<uint32_t, sqn::kNumKnobs> seenIgnored_ {};
    std::array<double, sqn::kNumKnobs> lastIgnoredShown_ {};
    // The same for the effect controls (bound per effect, indexed by sqn::Fx).
    std::array<std::atomic<int>, sqn::kFxCount> fxBound_;
    std::array<std::atomic<uint32_t>, sqn::kFxCount> fxIgnoredCount_;
    std::array<std::atomic<float>, sqn::kFxCount> fxOwnWrite_;
    std::array<uint32_t, sqn::kFxCount> fxSeenIgnored_ {};
    std::array<double, sqn::kFxCount> fxLastShown_ {};
    void updateKnobBindings();
    std::vector<sqn::MidiEvent> events_;
    bool bypassed_ = false;  // audio thread
    // For a save from another thread: a copy of the document (or the rejected bytes that stand in for it), renewed with
    // every change. The lock also guards waiting_; the audio thread never takes it.
    void keepForSaving();
    std::mutex savedLock_;
    std::shared_ptr<const sqn::Document> savedDoc_;
    std::string savedRejected_;
    bool savedGuarded_ = false;
    // A state or a program from another thread is loaded here, on the message thread. The caller waits for that, but not for
    // ever: the host's main thread may be waiting for the caller, and both would hang. After the limit the call returns and
    // the load happens when the message thread is free; only in that case the old sound plays until then. A save meanwhile
    // gives back what was loaded last.
    struct WaitingLoad
    {
        std::string state;  // used if program < 0
        int program = -1;
        std::string saved;  // what a save gives back while this waits
        std::shared_ptr<juce::WaitableEvent> done = std::make_shared<juce::WaitableEvent>();  // outlives the instance
    };
    static constexpr int kLoadWaitMs = 2000;
    std::deque<WaitingLoad> waiting_;  // under savedLock_; only the message thread removes
    bool applying_ = false;            // message thread
    std::string lastSaved() const;     // savedLock_ held
    std::string savedAfterProgram (const sqn::PresetEntry&) const;  // savedLock_ held
    void postLoad (WaitingLoad);
    void loadStateNow (const std::string& bytes);
    void loadProgramNow (int program);
    void render (juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
#if defined(SQN_DEV_TOOLS)
    std::unique_ptr<ui::dev::DevMailbox> devMailbox_;  // developer build only: the file mailbox of tools/live-test (DevMailbox.h)
    int devTick_ = 0;
#endif
    sqn::LoadMeter loadMeter_;
    sqn::MidiActivity midiActivity_;
    std::atomic<float> peak_ { 0.0f };
    std::atomic<bool> clip_ { false };
    std::atomic<bool> startChoicePending_ { true };
    AppSupport app_;
    ui::GuardCheck guard_ { session_ };  // after the session: its thread ends first
    ui::McpLink mcp_ { *this };
    std::unique_ptr<ui::DiceController> dice_;  // last: it uses the session and ends first

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SqnProcessor)
};
