// Small JUCE standalone app to listen to the interpreter prototype.
// Play with the on-screen keyboard, the computer keyboard or a MIDI device.
// Edit formulas and press Apply: the patch is compiled on the UI thread and
// handed to the audio thread lock-free; held notes keep the old patch.

#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>

#include "sqn/engine.h"
#include "sqn/patches.h"

namespace {

class MainComponent final : public juce::AudioAppComponent, private juce::Timer {
public:
    MainComponent() {
        patches_ = sqn::referencePatches();
        synth_.attachExchange(&exchange_);

        title_.setText(juce::String::fromUTF8("Sine Qua Non \xe2\x80\x93 formula synthesizer \xc2\xb7 interpreter prototype"),
                       juce::dontSendNotification);
        title_.setFont(juce::FontOptions(18.0f, juce::Font::bold));
        addAndMakeVisible(title_);

        for (size_t i = 0; i < patches_.size(); ++i)
            patchBox_.addItem(patches_[i].name, static_cast<int>(i) + 1);
        patchBox_.onChange = [this] { loadPatch(patchBox_.getSelectedItemIndex()); };
        addAndMakeVisible(patchBox_);

        modeBox_.addItem("Block evaluation", 1);
        modeBox_.addItem("Per-sample evaluation", 2);
        modeBox_.setSelectedId(1, juce::dontSendNotification);
        modeBox_.onChange = [this] { mode_ = modeBox_.getSelectedId() == 1 ? 1 : 0; };
        addAndMakeVisible(modeBox_);

        mathBox_.addItem("Own math (sqn)", 1);
        mathBox_.addItem("Standard library math", 2);
        mathBox_.setSelectedId(1, juce::dontSendNotification);
        mathBox_.onChange = [this] { math_ = mathBox_.getSelectedId() == 1 ? 1 : 0; };
        addAndMakeVisible(mathBox_);

        polySlider_.setRange(1, 32, 1);
        polySlider_.setValue(16, juce::dontSendNotification);
        polySlider_.setTextValueSuffix(" voices");
        polySlider_.setSliderStyle(juce::Slider::LinearHorizontal);
        polySlider_.setTextBoxStyle(juce::Slider::TextBoxRight, false, 80, 22);
        polySlider_.onValueChange = [this] { poly_ = static_cast<int>(polySlider_.getValue()); };
        addAndMakeVisible(polySlider_);

        for (int i = 0; i < sqn::kNumSlots; ++i) {
            addChildComponent(roleLabels_[i]);
            formulaEditors_[i].setFont(juce::FontOptions(juce::Font::getDefaultMonospacedFontName(), 15.0f, juce::Font::plain));
            formulaEditors_[i].onReturnKey = [this] { applyFormulas(); };
            addChildComponent(formulaEditors_[i]);
        }

        applyButton_.onClick = [this] { applyFormulas(); };
        addAndMakeVisible(applyButton_);
        status_.setColour(juce::Label::textColourId, juce::Colours::lightgrey);
        addAndMakeVisible(status_);
        addAndMakeVisible(cpu_);

        keyboard_.setAvailableRange(24, 96);
        keyboard_.setOctaveForMiddleC(4);
        addAndMakeVisible(keyboard_);

        setSize(960, 600);
        setAudioChannels(0, 2);

        for (const auto& device : juce::MidiInput::getAvailableDevices()) {
            deviceManager.setMidiInputDeviceEnabled(device.identifier, true);
            deviceManager.addMidiInputDeviceCallback(device.identifier, &midiCollector_);
        }

        patchBox_.setSelectedItemIndex(1);  // bass
        startTimerHz(15);
    }

    ~MainComponent() override {
        for (const auto& device : juce::MidiInput::getAvailableDevices())
            deviceManager.removeMidiInputDeviceCallback(device.identifier, &midiCollector_);
        shutdownAudio();
    }

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override {
        sampleRate_ = sampleRate;
        synth_.prepare(sampleRate);
        midiCollector_.reset(sampleRate);
        midi_.ensureSize(4096);
        spare_.setSize(1, juce::jmax(samplesPerBlockExpected, 4096));
    }

    void releaseResources() override {}

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override {
        const auto start = juce::Time::getHighResolutionTicks();
        const int n = info.numSamples;

        synth_.setEvalMode(mode_.load() == 1 ? sqn::EvalMode::Block : sqn::EvalMode::PerSample);
        synth_.setMath(math_.load() == 1 ? sqn::MathKind::Sqn : sqn::MathKind::Std);
        synth_.setPolyphony(poly_.load());

        midi_.clear();
        midiCollector_.removeNextBlockOfMessages(midi_, n);
        keyboardState_.processNextMidiBuffer(midi_, 0, n, true);

        auto* buffer = info.buffer;
        float* left = buffer->getWritePointer(0, info.startSample);
        float* right = buffer->getNumChannels() > 1 ? buffer->getWritePointer(1, info.startSample)
                                                    : spare_.getWritePointer(0);
        if (n > spare_.getNumSamples() && buffer->getNumChannels() < 2) {
            buffer->clear(info.startSample, n);
            return;
        }

        int pos = 0;
        for (const auto meta : midi_) {
            const int at = juce::jlimit(0, n, meta.samplePosition);
            if (at > pos) {
                synth_.process(left + pos, right + pos, at - pos);
                pos = at;
            }
            const auto msg = meta.getMessage();
            if (msg.isNoteOn())
                synth_.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
            else if (msg.isNoteOff())
                synth_.noteOff(msg.getNoteNumber());
            else if (msg.isAllNotesOff() || msg.isAllSoundOff())
                synth_.allNotesOff();
        }
        if (pos < n) synth_.process(left + pos, right + pos, n - pos);
        for (int ch = 2; ch < buffer->getNumChannels(); ++ch) buffer->clear(ch, info.startSample, n);

        const double seconds = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - start);
        const double load = 100.0 * seconds / (n / sampleRate_);
        loadPercent_ = static_cast<float>(0.9 * loadPercent_.load() + 0.1 * load);
        voices_ = synth_.activeVoices();
    }

    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff1b1d22)); }

    void resized() override {
        auto area = getLocalBounds().reduced(12);
        title_.setBounds(area.removeFromTop(28));
        area.removeFromTop(6);

        auto row = area.removeFromTop(28);
        patchBox_.setBounds(row.removeFromLeft(140));
        row.removeFromLeft(8);
        modeBox_.setBounds(row.removeFromLeft(200));
        row.removeFromLeft(8);
        mathBox_.setBounds(row.removeFromLeft(200));
        row.removeFromLeft(8);
        polySlider_.setBounds(row);
        area.removeFromTop(6);
        cpu_.setBounds(area.removeFromTop(24));

        keyboard_.setBounds(area.removeFromBottom(90));
        keyboard_.setKeyWidth(static_cast<float>(keyboard_.getWidth()) / 43.0f);  // 43 white keys in 24..96
        area.removeFromBottom(8);
        auto bottom = area.removeFromBottom(28);
        applyButton_.setBounds(bottom.removeFromLeft(140));
        bottom.removeFromLeft(8);
        status_.setBounds(bottom);
        area.removeFromBottom(6);

        for (int i = 0; i < sqn::kNumSlots; ++i) {
            auto line = area.removeFromTop(30);
            roleLabels_[i].setBounds(line.removeFromLeft(90));
            formulaEditors_[i].setBounds(line.reduced(0, 2));
        }
    }

private:
    void timerCallback() override {
        exchange_.collectGarbage();
        cpu_.setText(juce::String::formatted("Audio callback: %.1f %% of one core   |   voices: %d   |   device CPU: %.0f %%",
                                             static_cast<double>(loadPercent_.load()), voices_.load(),
                                             deviceManager.getCpuUsage() * 100.0),
                     juce::dontSendNotification);
    }

    void loadPatch(int index) {
        if (index < 0 || index >= static_cast<int>(patches_.size())) return;
        editing_ = patches_[static_cast<size_t>(index)];
        for (int i = 0; i < sqn::kNumSlots; ++i) {
            const bool used = i < static_cast<int>(editing_.slots.size());
            roleLabels_[i].setVisible(used);
            formulaEditors_[i].setVisible(used);
            if (!used) continue;
            const auto& slot = editing_.slots[static_cast<size_t>(i)];
            roleLabels_[i].setText("s" + juce::String(i + 1) + " " + sqn::roleName(slot.role), juce::dontSendNotification);
            formulaEditors_[i].setText(slot.formula, juce::dontSendNotification);
        }
        applyFormulas();
    }

    void applyFormulas() {
        for (size_t i = 0; i < editing_.slots.size(); ++i)
            editing_.slots[i].formula = formulaEditors_[i].getText().toStdString();
        auto result = sqn::compilePatch(editing_);
        if (!result.patch) {
            juce::StringArray lines;
            for (const auto& e : result.errors) {
                const juce::String where = e.slot >= 0 ? "s" + juce::String(e.slot + 1) + ", column " +
                                                             juce::String(e.diag.pos + 1)
                                                       : juce::String("patch");
                lines.add(juce::String(e.diag.code) + " (" + where + "): " + e.diag.message);
            }
            status_.setColour(juce::Label::textColourId, juce::Colours::orange);
            status_.setText(lines.joinIntoString("   "), juce::dontSendNotification);
            return;  // the old sound keeps playing
        }
        const int instructions = result.patch->instructionCount;
        exchange_.publish(std::move(result.patch));
        status_.setColour(juce::Label::textColourId, juce::Colours::lightgreen);
        status_.setText("Applied: " + juce::String(instructions) + " instructions. New notes use the new formulas.",
                        juce::dontSendNotification);
    }

    sqn::Synth synth_;
    sqn::PatchExchange exchange_;
    std::vector<sqn::PatchDef> patches_;
    sqn::PatchDef editing_;

    std::atomic<int> mode_{1}, math_{1}, poly_{16}, voices_{0};
    std::atomic<float> loadPercent_{0.0f};
    double sampleRate_ = 48000.0;

    juce::MidiKeyboardState keyboardState_;
    juce::MidiKeyboardComponent keyboard_{keyboardState_, juce::MidiKeyboardComponent::horizontalKeyboard};
    juce::MidiMessageCollector midiCollector_;
    juce::MidiBuffer midi_;
    juce::AudioBuffer<float> spare_;

    juce::Label title_, cpu_, status_;
    juce::ComboBox patchBox_, modeBox_, mathBox_;
    juce::Slider polySlider_;
    juce::Label roleLabels_[sqn::kNumSlots];
    juce::TextEditor formulaEditors_[sqn::kNumSlots];
    juce::TextButton applyButton_{"Apply formulas"};
};

class PrototypeApp final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String&) override { window_ = std::make_unique<Window>(getApplicationName()); }
    void shutdown() override { window_ = nullptr; }
    void systemRequestedQuit() override { quit(); }

private:
    class Window final : public juce::DocumentWindow {
    public:
        explicit Window(const juce::String& name)
            : DocumentWindow(name, juce::Colours::black, DocumentWindow::allButtons) {
            setUsingNativeTitleBar(true);
            setContentOwned(new MainComponent(), true);
            setResizable(true, true);
            setResizeLimits(800, 500, 4000, 3000);
            centreWithSize(getWidth(), getHeight());
            setVisible(true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };

    std::unique_ptr<Window> window_;
};

}  // namespace

START_JUCE_APPLICATION(PrototypeApp)
