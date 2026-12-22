// The standalone app: a thin shell over the plug-in (SPEC-oberflaeche section 10). It owns the audio device manager and the player, puts the
// plug-in's editor in a window, and stores the choices (devices, patch) in the user settings. Everything the person plays and sees is the
// plug-in's own code; SqnProcessor::setAppMode switches on the few parts that only an app has (tempo, keyboard, recording, MIDI learn).
// No audio input is ever opened, so macOS never asks for the microphone. No network, no telemetry.
#include <juce_audio_utils/juce_audio_utils.h>

#include <set>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "UserSettings.h"
#include "WindowLayout.h"

namespace
{
constexpr const char* kAudioKey = "app_audio";
constexpr const char* kPatchKey = "app_patch";

// The editor inside the window: the editor keeps its own logical size and scale (the zoom), so it is laid out at the window's size
// divided by the zoom. The window is what the person resizes; the zoom only changes how much of the interface fits in it.
class AppContent : public juce::Component
{
public:
    explicit AppContent (std::unique_ptr<SqnEditor> e) : editor (std::move (e)) { addAndMakeVisible (*editor); }
    void resized() override { fit(); }
    void fit()
    {
        const float z = editor->zoomScale();
        editor->setBounds (0, 0, juce::roundToInt (static_cast<float> (getWidth()) / z), juce::roundToInt (static_cast<float> (getHeight()) / z));
    }
    SqnEditor& ed() { return *editor; }

private:
    std::unique_ptr<SqnEditor> editor;
};

class AppWindow : public juce::DocumentWindow
{
public:
    AppWindow (const juce::String& name, SqnProcessor& proc)
        : juce::DocumentWindow (name, juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId), juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* content = new AppContent (std::unique_ptr<SqnEditor> (static_cast<SqnEditor*> (proc.createEditorIfNeeded())));
        setContentOwned (content, false);  // the window's size is the person's (or the stored one), not the editor's
        setResizable (true, false);
        const float z = content->ed().zoomScale();
        setLimits (z);
        const auto border = getContentComponentBorder();
        // Stored position and size (SPEC-oberflaeche 8 and 10); first start: the default size, centred. Either way it ends up on a display.
        const auto saved = ui::UserSettings::get (kWindowKey);
        if (saved.isEmpty() || ! restoreWindowStateFromString (saved))
        {
            setSize (juce::roundToInt (ui::win::kDefaultW * z) + border.getLeftAndRight(), juce::roundToInt (ui::win::kDefaultH * z) + border.getTopAndBottom());
            centreWithSize (getWidth(), getHeight());
        }
        keepOnDisplay (z);
        lastState = getWindowStateAsString();
        content->ed().onZoomApplied = [this] (float zoom) { zoomApplied (zoom); };
    }
    void closeButtonPressed() override { juce::JUCEApplicationBase::getInstance()->systemRequestedQuit(); }

    // Stored when it changed (called once a second and at quit): position and size, also maximised.
    void saveState()
    {
        const auto state = getWindowStateAsString();
        if (state != lastState)
        {
            lastState = state;
            ui::UserSettings::set (kWindowKey, state);
        }
    }

private:
    static constexpr const char* kWindowKey = "app_window";

    SqnEditor& editor() { return static_cast<AppContent*> (getContentComponent())->ed(); }

    // The smallest window shows 800x500 points at this zoom.
    void setLimits (float z)
    {
        const auto border = getContentComponentBorder();
        setResizeLimits (juce::roundToInt (ui::win::kMinW * z) + border.getLeftAndRight(), juce::roundToInt (ui::win::kMinH * z) + border.getTopAndBottom(),
                         juce::roundToInt (ui::win::kMaxW * z), juce::roundToInt (ui::win::kMaxH * z));
    }
    // Never larger than the display, never below the limits, never off screen (the rule is ui::win::keepOnDisplays, tested alone).
    void keepOnDisplay (float z)
    {
        if (isFullScreen())
            return;
        std::vector<ui::win::Box> areas;
        for (const auto& d : juce::Desktop::getInstance().getDisplays().displays)
            areas.push_back ({ d.userArea.getX(), d.userArea.getY(), d.userArea.getWidth(), d.userArea.getHeight() });
        const auto border = getContentComponentBorder();
        const int minW = juce::roundToInt (ui::win::kMinW * z) + border.getLeftAndRight(), minH = juce::roundToInt (ui::win::kMinH * z) + border.getTopAndBottom();
        const auto cur = getBounds();
        const auto r = ui::win::keepOnDisplays ({ cur.getX(), cur.getY(), cur.getWidth(), cur.getHeight() }, areas, minW, minH);
        const juce::Rectangle<int> b (r.x, r.y, r.w, r.h);
        if (b != cur)
            setBounds (b);
    }
    void zoomApplied (float z)
    {
        setLimits (z);
        keepOnDisplay (z);
        static_cast<AppContent*> (getContentComponent())->fit();
    }

    juce::String lastState;
};

class SqnStandaloneApp final : public juce::JUCEApplication, private juce::ChangeListener, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "Sine Qua Non"; }
    const juce::String getApplicationVersion() override
    {
#if defined(JucePlugin_VersionString)
        return JucePlugin_VersionString;
#else
        return "0.1.0";
#endif
    }
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise (const juce::String&) override
    {
        processor = std::make_unique<SqnProcessor>();
        processor->setAppMode (true);
        processor->prepareToPlay (48000.0, 512);  // until a device starts: the engine is ready, the editor can draw
        restorePatch();

        processor->app().deviceManager = &deviceManager;
        const auto saved = juce::parseXML (ui::UserSettings::get (kAudioKey));
        // 0 inputs: no microphone, no permission request. 2 outputs: stereo.
        const auto error = deviceManager.initialise (0, 2, saved.get(), true);
        if (error.isNotEmpty())
            DBG ("SQN app: audio setup: " << error);
        if (saved == nullptr)
            for (const auto& d : juce::MidiInput::getAvailableDevices())  // first start: every MIDI keyboard that is there works at once
                deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            knownMidi.insert (d.identifier);
        lastHadDevice = deviceManager.getCurrentAudioDevice() != nullptr;

        player.setProcessor (processor.get());
        deviceManager.addAudioCallback (&player);
        deviceManager.addMidiInputDeviceCallback ({}, &player);  // all enabled inputs
        deviceManager.addChangeListener (this);
        saveAudio();

        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
            return;  // no display: no window (the audio keeps running; used by nothing but odd test set-ups)
        window = std::make_unique<AppWindow> (juce::String::fromUTF8 ("Sine Qua Non \xe2\x80\x93 Formel-Synthesizer"), *processor);
        window->setVisible (true);
        window->getContentComponent()->grabKeyboardFocus();
        startTimer (1000);
    }

    void shutdown() override
    {
        stopTimer();
        if (window != nullptr)
            window->saveState();
        savePatch();
        saveAudio();
        window.reset();  // the editor first: it releases held notes and finishes a running recording
        deviceManager.removeChangeListener (this);
        deviceManager.removeMidiInputDeviceCallback ({}, &player);
        deviceManager.removeAudioCallback (&player);
        player.setProcessor (nullptr);
        processor->app().deviceManager = nullptr;
        processor.reset();
        deviceManager.closeAudioDevice();
    }

    void systemRequestedQuit() override
    {
        if (window != nullptr)
            window->saveState();
        savePatch();
        saveAudio();
        quit();
    }

private:
    void restorePatch()
    {
        juce::MemoryBlock data;
        if (data.fromBase64Encoding (ui::UserSettings::get (kPatchKey)) && data.getSize() > 0)
            processor->setStateInformation (data.getData(), static_cast<int> (data.getSize()));
    }
    void savePatch()
    {
        if (processor == nullptr)
            return;
        juce::MemoryBlock data;
        processor->getStateInformation (data);
        const auto text = data.toBase64Encoding();
        if (text != lastSavedPatch)
        {
            ui::UserSettings::set (kPatchKey, text);
            lastSavedPatch = text;
        }
    }
    void saveAudio()
    {
        if (const auto xml = deviceManager.createStateXml())
            ui::UserSettings::set (kAudioKey, xml->toString (juce::XmlElement::TextFormat().singleLine()));
    }

    void changeListenerCallback (juce::ChangeBroadcaster*) override
    {
        saveAudio();  // the choice is stored as soon as it is made
        const bool has = deviceManager.getCurrentAudioDevice() != nullptr;
        if (lastHadDevice && ! has)
            retriesLeft = 20;  // the device vanished (unplugged): look for it again for a while
        lastHadDevice = has;
    }

    // Once a second: patch changes reach the disk, new MIDI keyboards are switched on, and a vanished audio device is looked for again.
    void timerCallback() override
    {
        savePatch();
        if (window != nullptr)
            window->saveState();
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            if (knownMidi.insert (d.identifier).second)
                deviceManager.setMidiInputDeviceEnabled (d.identifier, true);
        if (retriesLeft > 0 && deviceManager.getCurrentAudioDevice() == nullptr)
        {
            --retriesLeft;
            deviceManager.restartLastAudioDevice();
        }
    }

    juce::AudioDeviceManager deviceManager;
    juce::AudioProcessorPlayer player;
    std::unique_ptr<SqnProcessor> processor;
    std::unique_ptr<AppWindow> window;
    std::set<juce::String> knownMidi;
    juce::String lastSavedPatch;
    bool lastHadDevice = false;
    int retriesLeft = 0;
};
}

juce::JUCEApplicationBase* juce_CreateApplication() { return new SqnStandaloneApp(); }
