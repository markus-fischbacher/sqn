// The standalone app: a thin shell over the plug-in (SPEC-oberflaeche section 10). It owns the audio device manager and the player, puts the
// plug-in's editor in a window, and stores the choices (devices, patch) in the user settings. Everything the person plays and sees is the
// plug-in's own code; SqnProcessor::setAppMode switches on the few parts that only an app has (tempo, keyboard, recording, MIDI learn).
// No audio input is ever opened, so macOS never asks for the microphone. No network, no telemetry.
#include <juce_audio_utils/juce_audio_utils.h>

#include <set>

#include "AppWindow.h"

namespace
{
constexpr const char* kAudioKey = "app_audio";
constexpr const char* kPatchKey = "app_patch";

class SqnStandaloneApp final : public juce::JUCEApplication, private juce::ChangeListener, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "Sine Qua Non"; }
    const juce::String getApplicationVersion() override
    {
        return JucePlugin_VersionString;
    }
    bool moreThanOneInstanceAllowed() override { return true; }

    // Tests only (sqn_ui_tests includes this file): a stand-in device type goes in before initialise, and no window is opened.
    juce::AudioDeviceManager& devicesForTest() { return deviceManager; }
    SqnProcessor& processorForTest() { return *processor; }
    bool windowlessForTest = false;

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

        if (windowlessForTest || juce::Desktop::getInstance().getDisplays().displays.isEmpty())
            return;  // no display: no window (the audio keeps running; used by nothing but odd test set-ups)
        window = std::make_unique<ui::AppWindow> (juce::String::fromUTF8 ("Sine Qua Non \xe2\x80\x93 Formel-Synthesizer"), *processor);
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
        savedPatch.offer (data.toBase64Encoding());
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
    std::unique_ptr<ui::AppWindow> window;
    std::set<juce::String> knownMidi;
    ui::KeptSetting savedPatch { kPatchKey };
    bool lastHadDevice = false;
    int retriesLeft = 0;
};
}

juce::JUCEApplicationBase* juce_CreateApplication() { return new SqnStandaloneApp(); }
