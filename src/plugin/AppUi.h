// The standalone app's parts of the editor (docs/SPEC-oberflaeche-v1.0.md section 10): the app bar (tempo, start, tap, beat, recording, audio
// button, MIDI lamp), the keyboard strip (on-screen keyboard, pitch, mod, sustain, computer keyboard) and the audio/MIDI settings overlay.
// All of it exists only when SqnProcessor::appMode() is on; a plug-in editor has none of it.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include <functional>

#include "KeyMap.h"
#include "PluginProcessor.h"
#include "TapTempo.h"
#include "ThemeDraw.h"
#include "Ui.h"

namespace ui
{
// The MIDI lamp: lit while a MIDI device is sending.
class MidiLamp : public juce::Component, public juce::SettableTooltipClient
{
public:
    void setLit (bool on)
    {
        if (on != lit)
        {
            lit = on;
            repaint();
        }
    }
    bool isLit() const { return lit; }
    std::function<void()> onClick;  // "Kein Ton?"
    void mouseDown (const juce::MouseEvent&) override { if (onClick) onClick(); }
    void paint (juce::Graphics&) override;

private:
    bool lit = false;
    GlowCache glow;
};

// Tempo, start/stop, tap, beat, recording and the way to the audio settings. One row under the header.
class AppBar : public juce::Component, private juce::Timer, private juce::ChangeListener
{
public:
    // `report` shows a message in the editor's status line.
    AppBar (SqnProcessor&, std::function<void (const juce::String&)> report, std::function<void()> openSettings);
    ~AppBar() override;

    void retext();
    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kHeight = 40;

    // ---- recording
    void toggleRecording();
    bool recording() const { return proc.app().recorder.isRecording(); }
    juce::File recordFolder() const;  // the person's choice, else ~/Music/Sine Qua Non
    static juce::File defaultRecordFolder();
    void setRecordFolder (const juce::File&);
    void chooseRecordFolder();
    // The folder dialog of chooseRecordFolder: it gets the current folder and calls `chosen` with the new one. Tests replace it.
    std::function<void (const juce::File& current, std::function<void (const juce::File&)> chosen)> pickFolder;
    std::function<void()> onFolderChanged;  // a new folder was chosen (the settings overlay shows it)
    juce::File lastRecording() const { return lastFile; }

    // ---- tempo
    void tapAt (double seconds);  // a tap on the button calls this with the clock; tests give their own times
    void toggleTransport();

    // For the tests.
    juce::Slider& tempoSlider() { return tempo; }
    juce::TextButton& startButton() { return startBtn; }
    juce::TextButton& tapButton() { return tapBtn; }
    juce::TextButton& recordButton() { return recordBtn; }
    juce::TextButton& audioButton() { return audioBtn; }
    juce::String beatText() const { return beatLabel.getText(); }
    juce::String timeText() const { return timeLabel.getText(); }
    bool midiLampLit() const { return lampOn; }
    void setOnLampClick (std::function<void()> f) { lamp.onClick = std::move (f); }
    juce::Component& midiLamp() { return lamp; }
    bool showsNoAudio() const { return noAudio; }
    void timerTick() { timerCallback(); }

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void applyTheme();
    void finishRecording (const juce::String& why);  // joins the writer, reports the file
    void updateAudioButton();
    bool audioRunning() const;

    SqnProcessor& proc;
    std::function<void (const juce::String&)> report;
    std::function<void()> openSettings;
    sqn::app::TapTempo taps;
    ui::FineSlider tempo;
    juce::TextButton startBtn, tapBtn, recordBtn, audioBtn;
    juce::Label beatLabel, timeLabel;
    MidiLamp lamp;
    bool lampOn = false;
    bool weStartedRecording = false;
    double lampUntil = 0.0;
    bool noAudio = false;
    juce::String lastDeviceName;
    juce::File lastFile;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::AudioDeviceManager* watched = nullptr;
};

// The keyboard strip: pitch wheel, mod wheel, the on-screen keyboard and the switches. Also the computer keyboard: the editor hands every key to
// keyDown/keyUp, so the keys work wherever the focus is, except in a text field (it keeps them).
class AppKeyboard : public juce::Component, private juce::MidiKeyboardState::Listener
{
public:
    explicit AppKeyboard (SqnProcessor&);
    ~AppKeyboard() override;

    void retext();
    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kHeight = 100;

    // The computer keyboard. `ch` is the lower-case character of the key. True = the key is ours (the editor swallows it).
    bool keyDown (int ch);
    bool keyUp (int ch);
    bool handleKeyPress (const juce::KeyPress&);  // from the editor's keyPressed: filters modifiers and maps the key
    bool pollKeys();                              // from the editor's keyStateChanged: polls which keys are still down
    void panicRelease();                          // Panic: every held key and the pedal up (the wheels stay), nothing restarts
    void releaseAll();                            // every note and the pedal up (the strip goes away or the window closes)
    void setComputerKeys (bool on);
    bool computerKeys() const { return keys.enabled(); }
    int octave() const { return keys.octave(); }
    juce::String octaveText() const { return octaveLabel.getText(); }  // tests
    void setSustain (bool on);
    bool sustain() const { return sustainBtn.getToggleState(); }

    juce::MidiKeyboardState& state() { return keyState; }
    juce::Slider& modSlider() { return mod; }
    juce::Slider& pitchSlider() { return pitch; }
    juce::ToggleButton& computerToggle() { return computerBtn; }
    juce::TextButton& sustainButton() { return sustainBtn; }
    juce::MidiKeyboardComponent& keyboard() { return piano; }
    // Which keys are physically down: the real state of the machine; tests replace it.
    std::function<bool (int)> isDown = [] (int ch) { return juce::KeyPress::isKeyCurrentlyDown (ch); };

private:
    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override;
    void applyTheme();
    void send (const std::vector<sqn::app::NoteEvent>&);

    SqnProcessor& proc;
    juce::MidiKeyboardState keyState;
    juce::MidiKeyboardComponent piano { keyState, juce::MidiKeyboardComponent::horizontalKeyboard };
    sqn::app::ComputerKeys keys;
    ui::FineSlider pitch, mod;
    juce::Label pitchLabel, modLabel, octaveLabel;
    juce::TextButton sustainBtn;
    juce::ToggleButton computerBtn;
    bool spaceHeld = false;
};

// The audio and MIDI settings, an overlay inside the editor window (like the help): device type, output, sample rate, buffer size, MIDI inputs
// (JUCE's selector), and the folder for recordings.
class AudioSettingsPanel : public juce::Component
{
public:
    AudioSettingsPanel (SqnProcessor&, std::function<juce::String()> folderText, std::function<void()> chooseFolder, std::function<void()> close);
    void retext();
    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    void refreshFolder() { folderLabel.setText (folderText(), juce::dontSendNotification); }
    juce::Rectangle<int> cardBounds() const { return card; }
    bool hasSelector() const { return selector != nullptr; }
    juce::TextButton& closeButton() { return closeBtn; }
    juce::TextButton& chooseButton() { return chooseBtn; }                 // tests
    juce::String folderShown() const { return folderLabel.getText(); }  // tests
    void mouseDown (const juce::MouseEvent& e) override { if (! card.contains (e.getPosition()) && onClose) onClose(); }

private:
    void applyTheme();
    std::function<juce::String()> folderText;
    std::function<void()> chooseFolder, onClose;
    juce::Rectangle<int> card;
    juce::Label title, folderCaption, folderLabel, hint, noManager;
    juce::TextButton chooseBtn, closeBtn;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> selector;
    juce::Viewport view;
};
}
