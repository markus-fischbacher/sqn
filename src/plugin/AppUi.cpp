#include "AppUi.h"

#include "UserSettings.h"

namespace ui
{
// ------------------------------------------------------------------------------------------------ AppBar

void MidiLamp::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (4.0f);
    if (lit)
        glow.paint (g, r, r.getHeight() * 0.5f, col::good(), 1.0f);
    g.setColour (lit ? col::good() : col::line());
    g.fillEllipse (r);
}

juce::File AppBar::defaultRecordFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Sine Qua Non");
}

AppBar::AppBar (SqnProcessor& p, std::function<void (const juce::String&)> rep, std::function<void()> open) : proc (p), report (std::move (rep)), openSettings (std::move (open))
{
    pickFolder = [this] (const juce::File& current, std::function<void (const juce::File&)> chosen)
    {
        chooser = std::make_unique<juce::FileChooser> (tr (Text::app_settings_record_folder), current);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [chosen] (const juce::FileChooser& fc) { chosen (fc.getResult()); });
    };
    tempo.setSliderStyle (juce::Slider::LinearHorizontal);
    tempo.setTextBoxStyle (juce::Slider::TextBoxRight, false, 78, 24);
    tempo.setRange (sqn::app::AppTransport::kMinBpm, sqn::app::AppTransport::kMaxBpm, 0.1);
    tempo.setNumDecimalPlacesToDisplay (1);
    tempo.setTextValueSuffix (" BPM");
    tempo.setScrollWheelEnabled (false);
    tempo.setDoubleClickReturnValue (true, sqn::app::AppTransport::kDefaultBpm);
    tempo.setValue (proc.app().transport.bpm(), juce::dontSendNotification);
    tempo.onValueChange = [this] { proc.app().transport.setBpm (tempo.getValue()); };
    addAndMakeVisible (tempo);

    startBtn.onClick = [this] { toggleTransport(); };
    tapBtn.setTriggeredOnMouseDown (true);  // a tap counts when the button goes down, not when it comes back up
    tapBtn.onClick = [this] { tapAt (juce::Time::getMillisecondCounterHiRes() / 1000.0); };
    recordBtn.onClick = [this] { toggleRecording(); };
    audioBtn.onClick = [this] { if (openSettings) openSettings(); };
    for (auto* b : { &startBtn, &tapBtn, &recordBtn, &audioBtn })
    {
        b->setWantsKeyboardFocus (false);  // the keys belong to the keyboard (space is the sustain pedal)
        addAndMakeVisible (b);
    }
    beatLabel.setJustificationType (juce::Justification::centredLeft);
    timeLabel.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (beatLabel);
    addAndMakeVisible (timeLabel);
    lamp.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (lamp);

    if (proc.app().deviceManager != nullptr)
    {
        watched = proc.app().deviceManager;
        watched->addChangeListener (this);
        if (auto* d = watched->getCurrentAudioDevice())
            lastDeviceName = d->getName();
    }
    retext();
    applyTheme();
    updateAudioButton();
    startTimerHz (30);
}

AppBar::~AppBar()
{
    stopTimer();
    if (watched != nullptr)
        watched->removeChangeListener (this);
    if (recording())
        finishRecording ({});  // the window closes: the file is finished, not cut off
}

void AppBar::retext()
{
    tempo.setTooltip (tr (Text::app_tempo_tooltip));
    tapBtn.setButtonText (tr (Text::app_tap));
    tapBtn.setTooltip (tr (Text::app_tap_tooltip));
    beatLabel.setTooltip (tr (Text::app_beat_tooltip));
    timeLabel.setTooltip (tr (Text::app_record_time_tooltip));
    lamp.setTooltip (tr (Text::app_midi_lamp_tooltip));
    updateAudioButton();
    timerCallback();
}

void AppBar::applyTheme()
{
    beatLabel.setFont (mono (13.0f));
    beatLabel.setColour (juce::Label::textColourId, col::dim());
    timeLabel.setFont (mono (13.0f));
    timeLabel.setColour (juce::Label::textColourId, col::error());
    startBtn.setColour (juce::TextButton::buttonOnColourId, col::accent());
    startBtn.setColour (juce::TextButton::textColourOnId, col::onAccent());
    recordBtn.setColour (juce::TextButton::buttonOnColourId, col::error());
    recordBtn.setColour (juce::TextButton::textColourOnId, col::onAccent());
    updateAudioButton();
}

void AppBar::paint (juce::Graphics& g)
{
    g.setColour (col::panel());
    g.fillRect (getLocalBounds());
    g.setColour (col::line());
    g.drawHorizontalLine (getHeight() - 1, 0.0f, static_cast<float> (getWidth()));
}

void AppBar::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    tempo.setBounds (r.removeFromLeft (172));
    r.removeFromLeft (6);
    startBtn.setBounds (r.removeFromLeft (58));
    r.removeFromLeft (4);
    tapBtn.setBounds (r.removeFromLeft (48));
    r.removeFromLeft (8);
    beatLabel.setBounds (r.removeFromLeft (78));
    r.removeFromLeft (6);
    recordBtn.setBounds (r.removeFromLeft (juce::jmax (100, tr (Text::app_record_stop).length() * 8 + 20)));
    r.removeFromLeft (4);
    timeLabel.setBounds (r.removeFromLeft (52));
    lamp.setBounds (r.removeFromRight (22));
    r.removeFromRight (4);
    audioBtn.setBounds (r);
}

bool AppBar::audioRunning() const
{
    auto* dm = proc.app().deviceManager;
    return dm == nullptr || dm->getCurrentAudioDevice() != nullptr;
}

void AppBar::updateAudioButton()
{
    // "Kein Audioausgang gewählt" is also the button: one click leads to the settings (SPEC section 10, Start).
    noAudio = proc.app().deviceManager != nullptr && proc.app().deviceManager->getCurrentAudioDevice() == nullptr;
    audioBtn.setButtonText (noAudio ? tr (Text::app_no_audio) : tr (Text::app_audio_button));
    audioBtn.setTooltip (noAudio ? tr (Text::app_no_audio_tooltip) : tr (Text::app_audio_button_tooltip));
    audioBtn.setColour (juce::TextButton::textColourOffId, noAudio ? col::warn() : col::text());
}

void AppBar::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateAudioButton();
    juce::String name;
    if (auto* d = watched != nullptr ? watched->getCurrentAudioDevice() : nullptr)
        name = d->getName();
    if (name == lastDeviceName)
        return;
    const bool lost = name.isEmpty();
    lastDeviceName = name;
    if (report)
        report (lost ? tr (Text::app_status_device_lost) : tr (Text::app_status_device_changed, { { "name", name } }));
}

void AppBar::tapAt (double seconds)
{
    const double bpm = taps.tap (seconds);
    if (bpm > 0.0)
    {
        proc.app().transport.setBpm (bpm);
        tempo.setValue (proc.app().transport.bpm(), juce::dontSendNotification);
    }
}

void AppBar::toggleTransport()
{
    if (proc.app().transport.running())
        proc.app().transport.stop();
    else
        proc.app().transport.start();
    timerCallback();
}

juce::File AppBar::recordFolder() const
{
    const auto saved = UserSettings::get ("record_folder");
    return saved.isNotEmpty() ? juce::File (saved) : defaultRecordFolder();
}

void AppBar::setRecordFolder (const juce::File& f)
{
    UserSettings::set ("record_folder", f.getFullPathName());
}

void AppBar::chooseRecordFolder()
{
    pickFolder (recordFolder(), [safe = juce::Component::SafePointer<AppBar> (this)] (const juce::File& f)
    {
        if (safe == nullptr || f == juce::File())
            return;
        safe->setRecordFolder (f);
        if (safe->onFolderChanged)
            safe->onFolderChanged();
        if (safe->report)
            safe->report (tr (Text::app_status_folder_set, { { "folder", f.getFullPathName() } }));
    });
}

void AppBar::toggleRecording()
{
    auto& rec = proc.app().recorder;
    if (rec.isRecording())
    {
        finishRecording ({});
        return;
    }
    const double sr = proc.app().sampleRate.load();
    if (sr <= 0.0 || ! audioRunning())
    {
        if (report)
            report (tr (Text::app_status_recording_no_audio));
        return;
    }
    auto folder = recordFolder();
    if (! folder.createDirectory().wasOk())
        folder = defaultRecordFolder();
    folder.createDirectory();
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S");
    auto file = folder.getChildFile ("SQN " + stamp + ".wav");
    for (int n = 2; file.exists(); ++n)
        file = folder.getChildFile ("SQN " + stamp + " " + juce::String (n) + ".wav");
    if (! rec.start (file.getFullPathName().toStdString(), static_cast<int> (std::lround (sr))))
    {
        if (report)
            report (tr (Text::app_status_recording_cannot, { { "folder", folder.getFullPathName() } }));
        return;
    }
    weStartedRecording = true;
    lastFile = file;
    if (report)
        report (tr (Text::app_status_recording, { { "file", file.getFileName() } }));
    timerCallback();
}

// The file is complete after this: the writer thread has emptied the ring and fixed the header.
void AppBar::finishRecording (const juce::String& why)
{
    auto& rec = proc.app().recorder;
    rec.stop();
    const bool failed = rec.failed();  // after the stop: the last writes happen in it
    weStartedRecording = false;
    timerCallback();
    if (! report)
        return;
    const auto name = lastFile.getFileName();
    if (failed)
        report (tr (Text::app_status_recording_failed, { { "file", name } }));
    else if (why == "rate")
        report (tr (Text::app_status_recording_rate, { { "file", name } }));
    else
        report (tr (Text::app_status_recording_saved, { { "file", name } }));
}

void AppBar::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    const auto beat = tr (Text::app_beat, { { "beat", juce::String (proc.app().beat.load(), 1) } });
    if (beat != beatLabel.getText())
        beatLabel.setText (beat, juce::dontSendNotification);

    const bool running = proc.app().transport.running();
    startBtn.setToggleState (running, juce::dontSendNotification);
    const auto startText = running ? tr (Text::app_stop) : tr (Text::app_start);
    if (startBtn.getButtonText() != startText)
    {
        startBtn.setButtonText (startText);
        startBtn.setTooltip (running ? tr (Text::app_stop_tooltip) : tr (Text::app_start_tooltip));
    }

    if (proc.app().midiSeen.exchange (false))
    {
        lampOn = true;
        lampUntil = now + 150.0;
    }
    else if (lampOn && now > lampUntil)
        lampOn = false;
    lamp.setLit (lampOn);

    auto& rec = proc.app().recorder;
    if (weStartedRecording && ! rec.isRecording())  // it ended by itself: the disk refused, or the device changed its sample rate
        finishRecording (rec.failed() ? juce::String ("failed") : juce::String ("rate"));
    const bool on = rec.isRecording();
    recordBtn.setToggleState (on, juce::dontSendNotification);
    const auto recText = on ? tr (Text::app_record_stop) : tr (Text::app_record);
    if (recordBtn.getButtonText() != recText)
    {
        recordBtn.setButtonText (recText);
        recordBtn.setTooltip (on ? tr (Text::app_record_stop_tooltip) : tr (Text::app_record_tooltip));
    }
    juce::String time;
    if (on && rec.sampleRate() > 0)
    {
        const int secs = static_cast<int> (rec.framesWritten() / static_cast<uint64_t> (rec.sampleRate()));
        time = juce::String::formatted ("%02d:%02d", secs / 60, secs % 60);
    }
    if (time != timeLabel.getText())
        timeLabel.setText (time, juce::dontSendNotification);
    if (noAudio != (proc.app().deviceManager != nullptr && proc.app().deviceManager->getCurrentAudioDevice() == nullptr))
        updateAudioButton();
}

// ------------------------------------------------------------------------------------------------ AppKeyboard

AppKeyboard::AppKeyboard (SqnProcessor& p) : proc (p)
{
    std::vector<sqn::app::NoteEvent> none;
    keys.setEnabled (UserSettings::get ("app_computer_keys", "1") != "0", none);

    pitch.setSliderStyle (juce::Slider::LinearVertical);
    pitch.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    pitch.setRange (-8192.0, 8191.0, 1.0);
    pitch.setDoubleClickReturnValue (true, 0.0);
    pitch.setScrollWheelEnabled (false);
    pitch.onValueChange = [this]
    {
        const int v = static_cast<int> (pitch.getValue()) + 8192;
        proc.app().postMidi (0xE0, v & 0x7f, (v >> 7) & 0x7f);
    };
    pitch.onDragEnd = [this] { pitch.setValue (0.0, juce::sendNotificationSync); };  // springs back to the middle
    mod.setSliderStyle (juce::Slider::LinearVertical);
    mod.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    mod.setRange (0.0, 127.0, 1.0);
    mod.setDoubleClickReturnValue (true, 0.0);
    mod.setScrollWheelEnabled (false);
    mod.onValueChange = [this] { proc.app().postMidi (0xB0, 1, static_cast<int> (mod.getValue())); };
    pitchLabel.setJustificationType (juce::Justification::centred);
    modLabel.setJustificationType (juce::Justification::centred);
    octaveLabel.setJustificationType (juce::Justification::centredLeft);

    sustainBtn.setClickingTogglesState (true);
    sustainBtn.onClick = [this] { setSustain (sustainBtn.getToggleState()); };
    computerBtn.setToggleState (keys.enabled(), juce::dontSendNotification);
    computerBtn.onClick = [this] { setComputerKeys (computerBtn.getToggleState()); };

    piano.setAvailableRange (36, 96);
    piano.setLowestVisibleKey (36);
    piano.setScrollButtonsVisible (false);
    piano.setVelocity (0.8f, false);
    piano.setMidiChannel (1);
    piano.setOctaveForMiddleC (4);
    piano.setWantsKeyboardFocus (false);  // the editor owns the computer keyboard; the component's own mapping stays unused
    piano.setMouseClickGrabsKeyboardFocus (false);
    keyState.addListener (this);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &piano, &pitch, &mod, &pitchLabel, &modLabel, &octaveLabel, &sustainBtn, &computerBtn })
        addAndMakeVisible (c);
    for (auto* b : { static_cast<juce::Button*> (&sustainBtn), static_cast<juce::Button*> (&computerBtn) })
        b->setWantsKeyboardFocus (false);
    retext();
    applyTheme();
}

AppKeyboard::~AppKeyboard()
{
    keyState.removeListener (this);
    releaseAll();
}

void AppKeyboard::retext()
{
    pitchLabel.setText (tr (Text::app_keys_pitch), juce::dontSendNotification);
    modLabel.setText (tr (Text::app_keys_mod), juce::dontSendNotification);
    pitch.setTooltip (tr (Text::app_keys_pitch_tooltip));
    mod.setTooltip (tr (Text::app_keys_mod_tooltip));
    sustainBtn.setButtonText (tr (Text::app_keys_sustain));
    sustainBtn.setTooltip (tr (Text::app_keys_sustain_tooltip));
    computerBtn.setButtonText (tr (Text::app_keys_computer));
    computerBtn.setTooltip (tr (Text::app_keys_computer_tooltip));
    octaveLabel.setText (tr (Text::app_keys_octave, { { "n", (keys.octave() > 0 ? "+" : "") + juce::String (keys.octave()) } }), juce::dontSendNotification);
}

void AppKeyboard::applyTheme()
{
    piano.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, col::text());
    piano.setColour (juce::MidiKeyboardComponent::blackNoteColourId, col::bg());
    piano.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, col::line());
    piano.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, col::accent().withAlpha (0.3f));
    piano.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, col::accent().withAlpha (0.85f));
    piano.setColour (juce::MidiKeyboardComponent::textLabelColourId, col::dim());
    piano.setColour (juce::MidiKeyboardComponent::shadowColourId, col::line());
    piano.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, col::panel());
    piano.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, col::dim());
    for (auto* l : { &pitchLabel, &modLabel })
    {
        l->setFont (labelFont());
        l->setColour (juce::Label::textColourId, col::dim());
    }
    octaveLabel.setFont (labelFont());
    octaveLabel.setColour (juce::Label::textColourId, col::dim());
    sustainBtn.setColour (juce::TextButton::buttonOnColourId, col::accent());
    sustainBtn.setColour (juce::TextButton::textColourOnId, col::onAccent());
}

void AppKeyboard::paint (juce::Graphics& g)
{
    g.setColour (col::panel());
    g.fillRect (getLocalBounds());
    g.setColour (col::line());
    g.drawHorizontalLine (0, 0.0f, static_cast<float> (getWidth()));
}

void AppKeyboard::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    auto wheel = [&r] (juce::Slider& s, juce::Label& l)
    {
        auto col = r.removeFromLeft (40);
        l.setBounds (col.removeFromBottom (16));
        s.setBounds (col.reduced (6, 0));
        r.removeFromLeft (2);
    };
    wheel (pitch, pitchLabel);
    wheel (mod, modLabel);
    r.removeFromLeft (6);
    auto side = r.removeFromRight (juce::jlimit (150, 210, getWidth() / 4));
    r.removeFromRight (8);
    sustainBtn.setBounds (side.removeFromTop (28).withTrimmedRight (side.getWidth() / 3));
    side.removeFromTop (4);
    computerBtn.setBounds (side.removeFromTop (24));
    octaveLabel.setBounds (side.removeFromTop (20));
    piano.setBounds (r);
    // 36 white keys (C2..C7) exactly fill the width
    piano.setKeyWidth (static_cast<float> (r.getWidth()) / 36.0f);
}

void AppKeyboard::handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity)
{
    proc.app().postMidi (0x90 | ((channel - 1) & 0x0f), note, juce::jmax (1, juce::roundToInt (velocity * 127.0f)));
}

void AppKeyboard::handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float)
{
    proc.app().postMidi (0x80 | ((channel - 1) & 0x0f), note, 0);
}

void AppKeyboard::send (const std::vector<sqn::app::NoteEvent>& events)
{
    for (const auto& e : events)
    {
        if (e.on)
            keyState.noteOn (1, e.note, 0.8f);
        else
            keyState.noteOff (1, e.note, 0.0f);
    }
}

bool AppKeyboard::keyDown (int ch)
{
    if (! keys.enabled())
        return false;
    if (ch == ' ')
    {
        if (! spaceHeld)
        {
            spaceHeld = true;
            setSustain (! sustain());
        }
        return true;
    }
    std::vector<sqn::app::NoteEvent> ev;
    const int before = keys.octave();
    const bool ours = keys.keyDown (ch, ev);
    send (ev);
    if (keys.octave() != before)
        retext();
    return ours;
}

bool AppKeyboard::keyUp (int ch)
{
    if (ch == ' ')
    {
        const bool was = spaceHeld;
        spaceHeld = false;
        return was;
    }
    std::vector<sqn::app::NoteEvent> ev;
    const bool ours = keys.keyUp (ch, ev);
    send (ev);
    return ours;
}

bool AppKeyboard::handleKeyPress (const juce::KeyPress& k)
{
    const auto m = k.getModifiers();
    if (m.isCommandDown() || m.isCtrlDown() || m.isAltDown())
        return false;
    const int code = k.getKeyCode();
    if (code < 0 || code > 0x7f)
        return false;
    return keyDown (static_cast<int> (juce::CharacterFunctions::toLowerCase (static_cast<juce::juce_wchar> (code))));
}

bool AppKeyboard::pollKeys()
{
    bool changed = false;
    for (int ch : keys.heldKeys())
        if (! isDown (ch))
            changed = keyUp (ch) || changed;
    if (spaceHeld && ! isDown (' '))
        changed = keyUp (' ') || changed;
    return changed;
}

void AppKeyboard::panicRelease()
{
    std::vector<sqn::app::NoteEvent> ev;
    keys.releaseAll (ev);
    send (ev);
    spaceHeld = false;
    keyState.allNotesOff (1);
    if (sustain())
        setSustain (false);
}

void AppKeyboard::releaseAll()
{
    std::vector<sqn::app::NoteEvent> ev;
    keys.releaseAll (ev);
    send (ev);
    spaceHeld = false;
    keyState.allNotesOff (1);
    if (sustain())
        setSustain (false);
    mod.setValue (0.0, juce::dontSendNotification);
    pitch.setValue (0.0, juce::dontSendNotification);
    proc.app().postMidi (0xB0, 123, 0);  // nothing may hang on when the strip goes away
}

void AppKeyboard::setComputerKeys (bool on)
{
    std::vector<sqn::app::NoteEvent> ev;
    keys.setEnabled (on, ev);
    send (ev);
    spaceHeld = false;
    computerBtn.setToggleState (on, juce::dontSendNotification);
    UserSettings::set ("app_computer_keys", on ? "1" : "0");
}

void AppKeyboard::setSustain (bool on)
{
    sustainBtn.setToggleState (on, juce::dontSendNotification);
    proc.app().postMidi (0xB0, 64, on ? 127 : 0);
}

// ------------------------------------------------------------------------------------------------ AudioSettingsPanel

AudioSettingsPanel::AudioSettingsPanel (SqnProcessor& proc, std::function<juce::String()> folder, std::function<void()> choose, std::function<void()> close)
    : folderText (std::move (folder)), chooseFolder (std::move (choose)), onClose (std::move (close))
{
    setWantsKeyboardFocus (true);
    // JUCE's selector has English labels of its own: in German it gets a translation table (a table in texts.json, one entry).
    if (lang() == sqn::Lang::De)
        juce::LocalisedStrings::setCurrentMappings (new juce::LocalisedStrings (tr (Text::app_juce_translations), false));
    else
        juce::LocalisedStrings::setCurrentMappings (nullptr);
    if (auto* dm = proc.app().deviceManager)
    {
        // No audio input at all (0 channels): the app never asks for the microphone. MIDI inputs yes, a MIDI output no.
        selector = std::make_unique<juce::AudioDeviceSelectorComponent> (*dm, 0, 0, 0, 2, true, false, true, false);
        selector->setItemHeight (26);
        view.setViewedComponent (selector.get(), false);
        view.setScrollBarsShown (true, false);
        view.setScrollBarThickness (12);
        addAndMakeVisible (view);
    }
    else
        addAndMakeVisible (noManager);
    chooseBtn.onClick = [this] { if (chooseFolder) chooseFolder(); };
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &folderCaption, &folderLabel, &hint, &chooseBtn, &closeBtn })
        addAndMakeVisible (c);
    retext();
    applyTheme();
}

void AudioSettingsPanel::retext()
{
    title.setText (tr (Text::app_settings_title), juce::dontSendNotification);
    folderCaption.setText (tr (Text::app_settings_record_folder), juce::dontSendNotification);
    hint.setText (tr (Text::app_settings_hint), juce::dontSendNotification);
    noManager.setText (tr (Text::app_settings_no_manager), juce::dontSendNotification);
    chooseBtn.setButtonText (tr (Text::app_settings_choose));
    chooseBtn.setTooltip (tr (Text::app_settings_choose_tooltip));
    closeBtn.setButtonText (tr (Text::app_settings_close));
    refreshFolder();
}

void AudioSettingsPanel::applyTheme()
{
    title.setFont (uiFont (18.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    folderCaption.setFont (uiFont (13.0f, true));
    folderCaption.setColour (juce::Label::textColourId, col::text());
    folderLabel.setFont (mono (12.0f));
    folderLabel.setColour (juce::Label::textColourId, col::dim());
    hint.setFont (uiFont (12.0f));
    hint.setColour (juce::Label::textColourId, col::dim());
    noManager.setFont (uiFont (13.0f));
    noManager.setColour (juce::Label::textColourId, col::warn());
}

void AudioSettingsPanel::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.88f));
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void AudioSettingsPanel::resized()
{
    const auto all = getLocalBounds();
    const int margin = all.getWidth() < 900 ? 14 : 28;
    card = juce::Rectangle<int> (juce::jmin (620, all.getWidth() - 2 * margin), juce::jmin (540, all.getHeight() - 2 * margin)).withCentre (all.getCentre());
    auto r = card.reduced (16, 14);
    title.setBounds (r.removeFromTop (28));
    r.removeFromTop (4);
    auto bottom = r.removeFromBottom (30);
    closeBtn.setBounds (bottom.removeFromRight (100));
    hint.setBounds (bottom.reduced (0, 4));
    r.removeFromBottom (6);
    auto folderRow = r.removeFromBottom (28);
    chooseBtn.setBounds (folderRow.removeFromRight (100));
    folderRow.removeFromRight (6);
    folderCaption.setBounds (folderRow.removeFromLeft (130));
    folderLabel.setBounds (folderRow);
    r.removeFromBottom (8);
    if (selector != nullptr)
    {
        view.setBounds (r);
        selector->setSize (view.getMaximumVisibleWidth(), juce::jmax (r.getHeight(), 330));
    }
    else
        noManager.setBounds (r.removeFromTop (24));
}
}
