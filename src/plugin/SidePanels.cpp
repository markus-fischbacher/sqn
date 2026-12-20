#include "SidePanels.h"

#include "sqn/cost.h"
#include "sqn/scale.h"

namespace ui
{
namespace
{
void toDoc (SqnProcessor& proc, const sqn::Command& c, const std::function<void (const sqn::CommandResult&)>& reportError)
{
    const auto r = proc.execute (c);
    if (! r.ok && reportError)
        reportError (r);
}
}

// ------------------------------------------------------------------------------------------------ SettingControl

SettingControl::SettingControl (SqnProcessor& p, sqn::Setting s, const juce::String& text, const juce::String& suffix, std::vector<juce::String> choices,
                                std::function<void (const sqn::CommandResult&)> reportError)
    : proc (p), setting (s), choices_ (! choices.empty())
{
    const auto& si = sqn::settingInfo (s);
    label.setText (text, juce::dontSendNotification);
    addAndMakeVisible (label);
    if (choices_)
    {
        int id = 1;
        for (const auto& c : choices)
            combo.addItem (c, id++);
        combo.onChange = [this, reportError]
        {
            if (! refreshing)
                toDoc (proc, sqn::SetSetting { setting, static_cast<double> (combo.getSelectedId() - 1) }, reportError);
        };
        combo.setTooltip (text);
        addAndMakeVisible (combo);
    }
    else
    {
        slider_.setSliderStyle (juce::Slider::LinearHorizontal);
        slider_.setScrollWheelEnabled (false);  // the wheel scrolls the panel; it must not change values on the way
        slider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 70, 22);
        slider_.setRange (si.min, si.max, si.integer ? 1.0 : 0.0);
        slider_.setTextValueSuffix (suffix);
        slider_.setNumDecimalPlacesToDisplay (si.integer ? 0 : 2);
        slider_.setDoubleClickReturnValue (true, si.def);
        slider_.setTooltip (text + " (" + juce::String (si.min) + " … " + juce::String (si.max) + suffix + "). " + tr ("Doppelklick: Standardwert", "Double-click: default value"));
        slider_.onDragStart = [this] { proc.beginEdit(); };
        slider_.onDragEnd = [this] { proc.endEdit(); };
        slider_.onValueChange = [this, reportError]
        {
            if (! refreshing)
                toDoc (proc, sqn::SetSetting { setting, slider_.getValue() }, reportError);
        };
        addAndMakeVisible (slider_);
    }
    applyTheme();
    refresh();
}

void SettingControl::applyTheme()
{
    label.setFont (uiFont (13.0f));
    label.setColour (juce::Label::textColourId, col::dim());
}

void SettingControl::refresh()
{
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    const double v = proc.session().document().setting (setting);
    if (choices_)
        combo.setSelectedId (static_cast<int> (v) + 1, juce::dontSendNotification);
    else
        slider_.setValue (v, juce::dontSendNotification);
}

void SettingControl::resized()
{
    auto r = getLocalBounds();
    // Room for the widest label in the widest bundled font; the narrow header control (Master) keeps its old split.
    label.setBounds (r.removeFromLeft (getWidth() < 250 ? juce::jmin (150, getWidth() * 45 / 100) : juce::jmin (176, getWidth() * 55 / 100)));
    (choices_ ? static_cast<juce::Component&> (combo) : static_cast<juce::Component&> (slider_)).setBounds (r.reduced (0, 2));
}

// ------------------------------------------------------------------------------------------------ ParamControl

ParamControl::ParamControl (SqnProcessor& p, sqn::ParamKind k, int i, bool rot, std::function<void (const sqn::CommandResult&)> reportError)
    : proc (p), kind (k), index (i), rotary (rot)
{
    caption.setEditable (false, true);  // double-click renames
    caption.setTooltip (tr ("Doppelklick: umbenennen", "Double-click to rename"));
    caption.setJustificationType (rotary ? juce::Justification::centred : juce::Justification::centredLeft);
    caption.onTextChange = [this, reportError]
    {
        if (refreshing)
            return;
        // An empty text goes back to the default name ("k3"), exactly like RenameParam with an empty name.
        toDoc (proc, sqn::RenameParam { kind, index, caption.getText().toStdString() }, reportError);
        refresh();
    };
    addAndMakeVisible (caption);

    range.setJustificationType (juce::Justification::centredRight);
    if (! rotary)
        addAndMakeVisible (range);

    slider.setScrollWheelEnabled (false);  // the wheel scrolls the panel; it must not change values on the way
    slider.setSliderStyle (rotary ? juce::Slider::RotaryVerticalDrag : juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    if (! rotary)
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    slider.setNumDecimalPlacesToDisplay (3);
    slider.setTooltip (tr ("Ziehen ändert den Wert, Doppelklick setzt ihn zurück. Namen ändern: Doppelklick auf den Namen.", "Drag to change, double-click to reset. To rename: double-click the name."));
    slider.onDragStart = [this] { proc.beginEdit(); };
    slider.onDragEnd = [this] { proc.endEdit(); };
    slider.onValueChange = [this, reportError]
    {
        if (! refreshing)
            toDoc (proc, sqn::SetParam { kind, index, static_cast<float> (slider.getValue()) }, reportError);
    };
    addAndMakeVisible (slider);
    applyTheme();
    refresh();
}

void ParamControl::applyTheme()
{
    caption.setFont (uiFont (13.0f));
    caption.setColour (juce::Label::textColourId, col::text());
    range.setFont (labelFont());
    range.setColour (juce::Label::textColourId, col::dim());
}

void ParamControl::refresh()
{
    const auto& d = proc.session().document();
    const sqn::ParamDoc& pd = kind == sqn::ParamKind::Macro ? d.macros[static_cast<size_t> (index)] : d.knobs[static_cast<size_t> (index)];
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    const juce::String def = (kind == sqn::ParamKind::Macro ? "M" : "k") + juce::String (index + 1);
    if (! caption.isBeingEdited())
        caption.setText (pd.name.empty() ? def : juce::String::fromUTF8 (pd.name.c_str()), juce::dontSendNotification);
    slider.setRange (pd.min, pd.max, 0.0);
    slider.setDoubleClickReturnValue (true, pd.def);
    slider.setValue (pd.value, juce::dontSendNotification);
    range.setText (juce::String (pd.min, 2) + " … " + juce::String (pd.max, 2), juce::dontSendNotification);
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (rotary)
    {
        caption.setBounds (r.removeFromTop (18));
        slider.setBounds (r);
        return;
    }
    caption.setBounds (r.removeFromLeft (110));
    range.setBounds (r.removeFromRight (96));
    slider.setBounds (r);
}

// ------------------------------------------------------------------------------------------------ SoundPanel

SoundPanel::SoundPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re) : proc (p)
{
    macroTitle.setText (tr ("Macros", "Macros"), juce::dontSendNotification);
    settingTitle.setText (tr ("Einstellungen", "Settings"), juce::dontSendNotification);
    for (auto* l : { &macroTitle, &settingTitle })
        addAndMakeVisible (l);
    for (int i = 0; i < sqn::kNumMacros; ++i)
        addAndMakeVisible (macros.add (new ParamControl (p, sqn::ParamKind::Macro, i, true, re)));

    using S = sqn::Setting;
    auto add = [&] (S s, juce::String l, juce::String suffix = {}, std::vector<juce::String> choices = {})
    { addAndMakeVisible (settings.add (new SettingControl (p, s, l, suffix, std::move (choices), re))); };
    add (S::VoiceMode, tr ("Stimmen-Modus", "Voice mode"), {}, { tr ("Poly", "Poly"), "Mono", "Legato" });
    add (S::Polyphony, tr ("Stimmen", "Voices"));
    voices = settings.getLast();
    add (S::GlideTime, tr ("Gleiten (Legato)", "Glide (legato)"), " s");
    add (S::PitchBendRange, tr ("Pitch-Bend-Bereich", "Pitch bend range"), " st");
    add (S::TuningA4, tr ("Stimmung A4", "Tuning A4"), " Hz");
    add (S::Limiter, tr ("Limiter", "Limiter"), {}, { tr ("Aus", "Off"), tr ("An", "On") });
    settings.getLast()->setTooltipText (tr ("Schützt vor Spitzen über −1 dBFS und biegt sie weich ab. Aus = der Ausgang bleibt unverändert und kann über 0 dBFS gehen (Master und Gleichanteil-Filter wirken weiter).",
                                            "Protects against peaks above −1 dBFS by bending them softly. Off = the output stays unchanged and can exceed 0 dBFS (master and DC filter still apply)."));
    add (S::FilterType, tr ("Filtertyp", "Filter type"), {}, { tr ("Tiefpass", "Low-pass"), tr ("Hochpass", "High-pass"), tr ("Bandpass", "Band-pass") });
    add (S::FilterResonance, tr ("Resonanz", "Resonance"));
    add (S::Unison, tr ("Unison-Stimmen", "Unison voices"));
    add (S::UnisonDetuneCents, tr ("Unison-Verstimmung", "Unison detune"), " ct");
    add (S::UnisonWidth, tr ("Unison-Breite", "Unison width"));
    std::vector<juce::String> scales, roots;
    for (int i = 0; i < sqn::scale::count(); ++i)
        scales.push_back (juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? sqn::scale::info (i).nameDe : sqn::scale::info (i).nameEn));
    for (const char* n : { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" })
        roots.push_back (n);
    add (S::Scale, tr ("Skala (Note-Index)", "Scale (Note-Index)"), {}, std::move (scales));
    add (S::ScaleRoot, tr ("Grundton (Note-Index)", "Root (Note-Index)"), {}, std::move (roots));
    applyTheme();
}

void SoundPanel::applyTheme()
{
    for (auto* l : { &macroTitle, &settingTitle })
    {
        l->setFont (uiFont (14.0f, true));
        l->setColour (juce::Label::textColourId, col::accent());
    }
}

void SoundPanel::refresh()
{
    for (auto* m : macros)
        m->refresh();
    for (auto* s : settings)
        s->refresh();
    // Voice cap of the cost rule at the host's sample rate: the smaller of the setting and what the patch allows.
    const auto& st = proc.session().status();
    const int setting = static_cast<int> (proc.session().document().setting (sqn::Setting::Polyphony));
    const int cap = juce::jmin (setting, sqn::cost::voicesAtRate (st.cost.costPerVoice, proc.getSampleRate() > 0.0 ? proc.getSampleRate() : sqn::cost::kReferenceRate));
    voices->setLabel (cap < setting ? tr ("Stimmen (wirksam ", "Voices (in force ") + juce::String (cap) + ")" : tr ("Stimmen", "Voices"));
}

void SoundPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    macroTitle.setBounds (r.removeFromTop (22));
    auto grid = r.removeFromTop (2 * 88);
    const int w = grid.getWidth() / 4;
    for (int i = 0; i < macros.size(); ++i)
        macros[i]->setBounds (grid.getX() + (i % 4) * w, grid.getY() + (i / 4) * 88, w, 88);
    r.removeFromTop (6);
    settingTitle.setBounds (r.removeFromTop (22));
    for (auto* s : settings)
        s->setBounds (r.removeFromTop (SettingControl::kHeight));
}

// ------------------------------------------------------------------------------------------------ KnobPanel

KnobPanel::KnobPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re) : proc (p), reportError (std::move (re))
{
    empty.setText (tr ("Noch kein Regler in Benutzung. Schreibe zum Beispiel k1 in eine Formel, dann erscheint er hier.",
                       "No knob in use yet. Write k1 in a formula, for example, and it appears here."),
                   juce::dontSendNotification);
    empty.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (empty);
    view.setViewedComponent (&content, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    applyTheme();
}

void KnobPanel::applyTheme()
{
    empty.setFont (uiFont (13.0f));
    empty.setColour (juce::Label::textColourId, col::dim());
}

void KnobPanel::refresh()
{
    const auto now = sqn::usedKnobs (proc.session().document());
    if (now != shown)
    {
        shown = now;
        rows.clear();
        for (int k : shown)
            content.addAndMakeVisible (rows.add (new ParamControl (proc, sqn::ParamKind::Knob, k, false, reportError)));
        resized();
    }
    for (auto* r : rows)
        r->refresh();
    empty.setVisible (rows.isEmpty());
}

void KnobPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    empty.setBounds (r.removeFromTop (60));
    view.setBounds (getLocalBounds().reduced (4));
    const int w = view.getMaximumVisibleWidth();
    content.setSize (w, juce::jmax (1, rows.size() * ParamControl::kRowHeight));
    for (int i = 0; i < rows.size(); ++i)
        rows[i]->setBounds (0, i * ParamControl::kRowHeight, w, ParamControl::kRowHeight);
}
}
