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
    : proc (p), setting (s), choices_ (! choices.empty()), baseText (text), unit (suffix)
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
        slider_.onDragStart = [this] { proc.beginEdit(); };
        slider_.onDragEnd = [this] { proc.endEdit(); };
        slider_.onValueChange = [this, reportError]
        {
            if (! refreshing)
                toDoc (proc, sqn::SetSetting { setting, slider_.getValue() }, reportError);
        };
        addAndMakeVisible (slider_);
    }
    applyTexts();
    applyTheme();
    refresh();
}

// The slider's tooltip names the range in the current language; the other texts come from the owner (the label and the choices are arguments).
void SettingControl::applyTexts()
{
    if (choices_)
        return;
    const auto& si = sqn::settingInfo (setting);
    slider_.setTooltip (tr (Text::setting_range_tooltip, { { "label", baseText }, { "min", juce::String (si.min) }, { "max", juce::String (si.max) }, { "unit", unit } }));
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
    caption.setTooltip (tr (Text::param_rename_tooltip));  // the owner rebuilds the control when the language changes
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
    slider.setTooltip (tr (Text::param_slider_tooltip));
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

SoundPanel::SoundPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re) : proc (p), reportError (std::move (re))
{
    for (auto* l : { &macroTitle, &settingTitle })
        addAndMakeVisible (l);
    build();
    applyTheme();
}

// Builds everything that carries a text. Called again when the language changes: the controls are simply made anew.
void SoundPanel::build()
{
    const auto re = reportError;
    macroTitle.setText (tr (Text::sound_macros), juce::dontSendNotification);
    settingTitle.setText (tr (Text::sound_settings), juce::dontSendNotification);
    macros.clear();
    settings.clear();
    for (int i = 0; i < sqn::kNumMacros; ++i)
        addAndMakeVisible (macros.add (new ParamControl (proc, sqn::ParamKind::Macro, i, true, re)));

    using S = sqn::Setting;
    auto add = [&] (S s, juce::String l, juce::String suffix = {}, std::vector<juce::String> choices = {})
    { addAndMakeVisible (settings.add (new SettingControl (proc, s, l, suffix, std::move (choices), re))); };
    add (S::VoiceMode, tr (Text::setting_voice_mode), {}, { tr (Text::setting_poly), "Mono", "Legato" });
    add (S::Polyphony, tr (Text::setting_voices));
    voices = settings.getLast();
    add (S::GlideTime, tr (Text::setting_glide), " s");
    add (S::PitchBendRange, tr (Text::setting_bend_range), " st");
    add (S::TuningA4, tr (Text::setting_tuning), " Hz");
    add (S::Limiter, tr (Text::setting_limiter), {}, { tr (Text::common_off), tr (Text::common_on) });
    settings.getLast()->setTooltipText (tr (Text::setting_limiter_tooltip));
    add (S::FilterType, tr (Text::setting_filter_type), {}, { tr (Text::setting_lowpass), tr (Text::setting_highpass), tr (Text::setting_bandpass) });
    add (S::FilterResonance, tr (Text::setting_resonance));
    add (S::Unison, tr (Text::setting_unison_voices));
    add (S::UnisonDetuneCents, tr (Text::setting_unison_detune), " ct");
    add (S::UnisonWidth, tr (Text::setting_unison_width));
    std::vector<juce::String> scales, roots;
    for (int i = 0; i < sqn::scale::count(); ++i)
        scales.push_back (juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? sqn::scale::info (i).nameDe : sqn::scale::info (i).nameEn));
    for (const char* n : { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" })
        roots.push_back (n);
    add (S::Scale, tr (Text::setting_scale), {}, std::move (scales));
    add (S::ScaleRoot, tr (Text::setting_scale_root), {}, std::move (roots));
}

void SoundPanel::retext()
{
    build();
    refresh();
    resized();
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
    voices->setLabel (cap < setting ? tr (Text::setting_voices_in_force, { { "count", juce::String (cap) } }) : tr (Text::setting_voices));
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
    empty.setText (tr (Text::knobs_empty), juce::dontSendNotification);
    empty.setJustificationType (juce::Justification::topLeft);
    addAndMakeVisible (empty);
    view.setViewedComponent (&content, false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
    applyTheme();
}

// The rows carry tooltips: they are made anew in the new language.
void KnobPanel::retext()
{
    empty.setText (tr (Text::knobs_empty), juce::dontSendNotification);
    rows.clear();
    shown.clear();
    refresh();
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
