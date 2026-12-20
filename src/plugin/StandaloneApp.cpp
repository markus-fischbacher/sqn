// The standalone app: a thin shell over the plug-in (SPEC-oberflaeche section 10). It owns the audio device manager and the player, puts the
// plug-in's editor in a window, and stores the choices (devices, patch) in the user settings. Everything the person plays and sees is the
// plug-in's own code; SqnProcessor::setAppMode switches on the few parts that only an app has (tempo, keyboard, recording, MIDI learn).
// No audio input is ever opened, so macOS never asks for the microphone. No network, no telemetry.
#include <juce_audio_utils/juce_audio_utils.h>

#include <set>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "UserSettings.h"

namespace
{
constexpr const char* kAudioKey = "app_audio";
constexpr const char* kPatchKey = "app_patch";

class AppWindow : public juce::DocumentWindow
{
public:
    AppWindow (const juce::String& name, SqnProcessor& proc)
        : juce::DocumentWindow (name, juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId), juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentOwned (proc.createEditorIfNeeded(), true);
        setResizable (true, false);
        const auto border = getContentComponentBorder();
        setResizeLimits (800 + border.getLeftAndRight(), 500 + border.getTopAndBottom(), 4000, 3000);
        centreWithSize (getWidth(), getHeight());
    }
    void closeButtonPressed() override { juce::JUCEApplicationBase::getInstance()->systemRequestedQuit(); }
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
