#include "SidePanels.h"

#include "sqn/cost.h"
#include "sqn/graph.h"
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

void addMidiLearnItems (juce::PopupMenu& m, SqnProcessor& proc, const std::string& id)
{
    if (! proc.appMode() || id.empty())
        return;
    const int cc = proc.app().learn.map().ccFor (id);
    m.addSeparator();
    m.addItem (30, tr (Text::app_learn_menu), true, proc.app().learn.learningTarget() == id);
    m.addItem (31, tr (Text::app_learn_clear, { { "cc", juce::String (cc) } }), cc >= 0);
}

bool applyMidiLearnChoice (SqnProcessor& proc, const std::string& id, int menuId)
{
    if (menuId == 30)
        proc.app().learn.startLearn (id);  // the editor's timer sees it and says what to do
    else if (menuId == 31)
    {
        proc.app().learn.map().clearParam (id);
        proc.storeMidiLearnMap();
    }
    else
        return false;
    return true;
}

std::vector<sqn::Target> addGoToMenu (juce::PopupMenu& m, juce::Component& from, const sqn::Document& d, sqn::Target source)
{
    auto* nav = from.findParentComponentOfClass<Navigator>();
    if (nav == nullptr)
        return {};
    const auto targets = sqn::relationsOf (d, source);
    juce::PopupMenu sub;
    for (size_t i = 0; i < targets.size(); ++i)
        sub.addItem (kGoToId + static_cast<int> (i), nav->targetTitle (targets[i]), nav->canGoTo (targets[i]));
    m.addSubMenu (tr (Text::goto_menu), sub, ! targets.empty());
    return targets;
}

bool applyGoToChoice (juce::Component& from, const std::vector<sqn::Target>& offered, int menuId)
{
    const int i = menuId - kGoToId;
    if (i < 0 || i >= static_cast<int> (offered.size()))
        return false;
    const auto target = offered[static_cast<size_t> (i)];  // a copy: the caller may go away with its view
    if (auto* nav = from.findParentComponentOfClass<Navigator>())
        nav->goTo (target);
    return true;
}

// The control's wheel and arrow-key steps form one undo step and one host gesture.
static void groupSteps (SqnProcessor& proc, ui::FineSlider& s)
{
    s.stepEdit = [&proc, &s] (int key, const std::function<void()>& change) { proc.stepEdit (&s, key, change); };
    s.stepEnd = [&proc, &s] { proc.endStepEdit (&s); };
}

SettingControl::SettingControl (SqnProcessor& p, sqn::Setting s, const juce::String& text, const juce::String& suffix, std::vector<juce::String> choices,
                                std::function<void (const sqn::CommandResult&)> reportError)
    : proc (p), setting (s), choices_ (! choices.empty()), reportErrorFn (reportError), baseText (text), unit (suffix)
{
    const auto& si = sqn::settingInfo (s);
    label.setText (text, juce::dontSendNotification);
    addAndMakeVisible (label);
    range.setJustificationType (juce::Justification::centredRight);
    range.setMinimumHorizontalScale (kNameSqueeze);
    hint.setMinimumHorizontalScale (kNameSqueeze);
    addChildComponent (range);
    addChildComponent (hint);
    addChildComponent (band);
    band.onBegin = [this] { proc.beginEdit(); };
    band.onEnd = [this] { proc.endEdit(); };
    band.onChange = [this] (float lo, float hi) { moveBand (lo, hi); };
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
        if (si.logScale && sqn::isEffectSetting (s))  // the Hz controls feel logarithmic, with the very mapping the host parameter uses
        {
            const auto& fi = sqn::fxInfo (sqn::effectOf (s));
            juce::NormalisableRange<double> nr (si.min, si.max,
                                                [fi] (double mn, double mx, double n) { return juce::jlimit (mn, mx, sqn::fxFromNorm (fi, n)); },
                                                [fi] (double, double, double v) { return sqn::fxToNorm (fi, v); });
            slider_.setNormalisableRange (nr);
        }
        else
            slider_.setRange (si.min, si.max, si.integer ? 1.0 : 0.0);
        slider_.setTextValueSuffix (suffix);
        slider_.setNumDecimalPlacesToDisplay (si.integer ? 0 : 2);
        slider_.setDoubleClickReturnValue (true, si.def);
        slider_.onDragStart = [this] { proc.beginEdit(); };
        slider_.onDragEnd = [this] { proc.endEdit(); };
        groupSteps (proc, slider_);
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
    if ((proc.appMode() && ! choices_) || sqn::takesMacro (s))
        addMouseListener (this, true);  // right-click: connect to a macro (effect controls, filter resonance), MIDI learn (app)
}

juce::String SettingControl::macroTitle (int macro) const
{
    return ui::macroTitle (proc.session().document(), macro);
}

juce::PopupMenu SettingControl::buildContextMenu()
{
    juce::PopupMenu m;
    if (sqn::takesMacro (setting))
    {
        juce::PopupMenu sub;
        for (int i = 0; i < sqn::kNumMacros; ++i)
            sub.addItem (1 + i, macroTitle (i), true, boundMacro == i);
        m.addSubMenu (tr (Text::param_menu_connect), sub);
        m.addItem (20, tr (Text::param_menu_disconnect), boundMacro >= 0);
        offered = addGoToMenu (m, *this, proc.session().document(), { sqn::TargetKind::Setting, static_cast<int> (setting) });
    }
    if (! choices_)
        addMidiLearnItems (m, proc, SqnProcessor::hostParamIdOfSetting (setting));
    return m;
}

// Connect to a macro: an existing connection keeps its range, a new one sweeps the control's whole range.
void SettingControl::bindTo (int macro)
{
    const auto& si = sqn::settingInfo (setting);
    float lo = static_cast<float> (si.min), hi = static_cast<float> (si.max);
    if (const auto b = sqn::settingMacro (proc.session().document(), setting); b.macro >= 0)
        lo = b.lo, hi = b.hi;
    toDoc (proc, sqn::bindSettingMacro (setting, macro, lo, hi), reportErrorFn);
}

void SettingControl::moveBand (float lo, float hi)
{
    if (boundMacro >= 0)
        toDoc (proc, sqn::bindSettingMacro (setting, boundMacro, lo, hi), reportErrorFn);
}

void SettingControl::applyContextChoice (int id)
{
    if (applyGoToChoice (*this, offered, id))
        return;
    if (sqn::takesMacro (setting))
    {
        if (id >= 1 && id <= sqn::kNumMacros)
        {
            bindTo (id - 1);
            return;
        }
        if (id == 20)
        {
            toDoc (proc, sqn::unbindSettingMacro (setting), reportErrorFn);
            return;
        }
    }
    applyMidiLearnChoice (proc, SqnProcessor::hostParamIdOfSetting (setting), id);
}

void SettingControl::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() || ! (sqn::takesMacro (setting) || (proc.appMode() && ! SqnProcessor::hostParamIdOfSetting (setting).empty())))
        return;
    buildContextMenu().showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<SettingControl> (this)] (int r)
    {
        if (safe != nullptr && r != 0)
            safe->applyContextChoice (r);
    });
}

void SettingControl::setSimple (juce::Component& popupParent)
{
    simple = true;
    if (! choices_)
    {
        slider_.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider_.setPopupDisplayEnabled (true, false, &popupParent);
    }
    refresh();
    resized();
}

void SettingControl::setStacked()
{
    jassert (! choices_);
    stacked = true;
    slider_.setTitle (baseText);
    // The name becomes a part of the slider's area: a click on it must not move the value, and siblings must not overlap.
    slider_.addAndMakeVisible (label);
    label.setBorderSize (juce::BorderSize<int> (0));  // the narrowest header leaves the name little room
    slider_.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 22);
    slider_.getProperties().set (Look::kStackedSlider, true);
    slider_.lookAndFeelChanged();  // lays out the number box again
    resized();
}

int SettingControl::neededLabelWidth() const
{
    const auto border = label.getBorderSize().getLeftAndRight();
    return static_cast<int> (std::ceil (juce::GlyphArrangement::getStringWidth (uiFont (13.0f), label.getText()))) + border;
}

// The slider's tooltip names the range in the current language; the other texts come from the owner (the label and the choices are arguments).
void SettingControl::applyTexts()
{
    if (choices_ || boundMacro >= 0)  // a bound control says who drives it (refresh)
        return;
    const auto& si = sqn::settingInfo (setting);
    slider_.setTooltip (tr (Text::setting_range_tooltip, { { "label", baseText }, { "min", juce::String (si.min) }, { "max", juce::String (si.max) }, { "unit", unit } }));
}

void SettingControl::applyTheme()
{
    label.setFont (uiFont (13.0f));
    label.setColour (juce::Label::textColourId, col::dim());
    range.setFont (labelFont());
    range.setColour (juce::Label::textColourId, col::dim());
    hint.setFont (labelFont());
    hint.setColour (juce::Label::textColourId, col::dim());
}

void SettingControl::refresh()
{
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    const auto& d = proc.session().document();
    const int wasBound = boundMacro;
    double v = d.setting (setting);
    const auto b = sqn::takesMacro (setting) ? sqn::settingMacro (d, setting) : sqn::MacroBind {};
    boundMacro = b.macro;
    if (boundMacro >= 0)
    {
        v = sqn::effectiveSetting (d, setting);  // what the control reads now
        band.setState (static_cast<float> (sqn::settingInfo (setting).min), static_cast<float> (sqn::settingInfo (setting).max), b.lo, b.hi,
                       d.macros[static_cast<size_t> (b.macro)].value);
        // The macro wins over the control's own host automation (same rule as for the knobs), and the row says so. The
        // resonance has no host automation of its own: its row says what becomes of its own value instead.
        const auto note = sqn::isEffectSetting (setting) ? tr (Text::param_automation_paused, { { "macro", macroTitle (b.macro) } })
                                                         : tr (Text::param_own_value_kept);
        const auto driven = tr (Text::param_bound_slider_tooltip, { { "macro", macroTitle (b.macro) } });
        band.setTooltip (tr (Text::param_band_tooltip, { { "macro", macroTitle (b.macro) } }) + " " + (compact() ? driven : note));
        // The simple view's row is narrow: the number of the macro, its name in the tooltip.
        range.setTooltip (compact() ? driven : note);
        fitMacroTexts();
        const auto tip = driven + " " + note;
        combo.setTooltip (tip);
        slider_.setTooltip (tip);
    }
    if (boundMacro < 0 && wasBound >= 0)
    {
        range.setText ({}, juce::dontSendNotification);
        range.setTooltip ({});
        hint.setText ({}, juce::dontSendNotification);
        combo.setTooltip (baseText);
        applyTexts();
    }
    combo.setEnabled (boundMacro < 0);
    slider_.setEnabled (boundMacro < 0);
    if (choices_)
        combo.setSelectedId (static_cast<int> (std::lround (v)) + 1, juce::dontSendNotification);
    else
        slider_.setValue (v, juce::dontSendNotification);
    range.setVisible (boundMacro >= 0 && (! simple || compact()));
    band.setVisible (boundMacro >= 0 && (! simple || compact()));
    hint.setVisible (boundMacro >= 0 && ! simple);
    if (! choices_)
        slider_.setVisible (! (compact() && boundMacro >= 0));  // the band takes its place
    if (wasBound != boundMacro)
        resized();
}

// The bound row's range label and its hint line; both depend on the width, so this runs after a layout too.
void SettingControl::fitMacroTexts()
{
    if (boundMacro < 0)
        return;
    const auto& d = proc.session().document();
    const juce::String arrow (juce::CharPointer_UTF8 ("\xe2\x86\x90 "));
    range.setText (compact() ? arrow + "M" + juce::String (boundMacro + 1)
                             : fitMacroSentence (d, boundMacro, range.getFont(), range.getWidth() - range.getBorderSize().getLeftAndRight(),
                                                 [&arrow] (const juce::String& m) { return arrow + m; }),
                   juce::dontSendNotification);
    // visible on the row, not only a tooltip
    hint.setText (sqn::isEffectSetting (setting)
                      ? fitMacroSentence (d, boundMacro, hint.getFont(), hint.getWidth() - hint.getBorderSize().getLeftAndRight(),
                                          [] (const juce::String& m) { return tr (Text::param_automation_paused, { { "macro", m } }); })
                      : tr (Text::param_own_value_kept),
                  juce::dontSendNotification);
}

void SettingControl::resized()
{
    const juce::ScopeGuard fit { [this] { fitMacroTexts(); } };  // once the parts have their widths
    auto r = getLocalBounds();
    if (simple)  // narrow columns: half for the name, half for the control, no number box
    {
        label.setBounds (r.removeFromLeft (juce::jmax (getWidth() / 2, simpleLabelWidth)));
        if (compact() && boundMacro >= 0)  // the bound resonance: macro and range bar where the slider is
        {
            range.setBounds (r.removeFromLeft (kCompactMacroWidth));
            band.setBounds (r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), RangeBand::kHeight)));
            return;
        }
        (choices_ ? static_cast<juce::Component&> (combo) : static_cast<juce::Component&> (slider_)).setBounds (r.reduced (0, 2));
        return;
    }
    if (stacked)
    {
        slider_.setBounds (r);
        label.setBounds (0, 0, juce::jmax (0, r.getWidth() - slider_.getTextBoxWidth()), Look::kStackedTopRow);
        return;
    }
    if (boundMacro >= 0)
    {
        hint.setBounds (r.removeFromBottom (kHintHeight));
        band.setBounds (r.removeFromBottom (RangeBand::kHeight));
        range.setBounds (r.removeFromRight (96));
    }
    // Room for the widest label in the widest bundled font; the narrow header control (Master) keeps its old split.
    int labelWidth = getWidth() < 250 ? juce::jmin (150, getWidth() * 45 / 100) : juce::jmin (176, getWidth() * 55 / 100);
    if (boundMacro >= 0 && setting == sqn::Setting::FilterResonance)  // the macro's name takes room: the short label gives it, so the value stays readable
        labelWidth = juce::jmin (labelWidth, neededLabelWidth() + 8);
    label.setBounds (r.removeFromLeft (labelWidth));
    (choices_ ? static_cast<juce::Component&> (combo) : static_cast<juce::Component&> (slider_)).setBounds (r.reduced (0, 2));
}

// ------------------------------------------------------------------------------------------------ RangeBand

float RangeBand::xOf (float v) const
{
    const float w = static_cast<float> (getWidth() - 2 * kHandlePad);
    return kHandlePad + (max_ > min_ ? (v - min_) / (max_ - min_) : 0.0f) * w;
}

float RangeBand::valueAt (float x) const
{
    const float w = static_cast<float> (getWidth() - 2 * kHandlePad);
    return juce::jlimit (min_, max_, min_ + (x - kHandlePad) / juce::jmax (1.0f, w) * (max_ - min_));
}

void RangeBand::setState (float mn, float mx, float lo, float hi, float macroValue)
{
    min_ = mn;
    max_ = mx;
    lo_ = lo;
    hi_ = hi;
    macro_ = macroValue;
    repaint();
}

void RangeBand::paint (juce::Graphics& g)
{
    const float cy = static_cast<float> (getHeight()) * 0.5f;
    const float x0 = xOf (juce::jmin (lo_, hi_)), x1 = xOf (juce::jmax (lo_, hi_));
    g.setColour (col::field());  // the whole knob range
    g.fillRoundedRectangle (static_cast<float> (kHandlePad), cy - 2.0f, static_cast<float> (getWidth() - 2 * kHandlePad), 4.0f, 2.0f);
    g.setColour (col::accent().withAlpha (0.55f));  // the range the macro sweeps
    g.fillRoundedRectangle (x0, cy - 2.0f, juce::jmax (1.0f, x1 - x0), 4.0f, 2.0f);
    const float markX = xOf (lo_ + juce::jlimit (0.0f, 1.0f, macro_) * (hi_ - lo_));  // where the macro stands now
    g.setColour (col::text());
    g.fillRect (markX - 1.0f, cy - 5.0f, 2.0f, 10.0f);
    const float hw = static_cast<float> (kHandlePad);  // the handles: a rounded block each, the "low" end a little taller (direction)
    for (int e = 0; e < 2; ++e)
    {
        const float x = xOf (e == 0 ? lo_ : hi_);
        g.setColour (col::handle());
        g.fillRoundedRectangle (x - hw * 0.5f, cy - (e == 0 ? 5.0f : 4.0f), hw, e == 0 ? 10.0f : 8.0f, 1.5f);
    }
}

void RangeBand::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())  // the right button opens the row's menu, it does not take hold of the band
        return;
    const float x = static_cast<float> (e.x);
    const float dLo = std::abs (x - xOf (lo_)), dHi = std::abs (x - xOf (hi_));
    if (juce::jmin (dLo, dHi) <= 8.0f)
        grab = dLo <= dHi ? Grab::Lo : Grab::Hi;
    else
    {
        grab = Grab::Both;
        grabOffsetLo = lo_ - valueAt (x);
        grabOffsetHi = hi_ - valueAt (x);
    }
    // With Shift held a grabbed handle does not come to the pointer: the fine drag starts where the handle is.
    const float from = e.mods.isShiftDown() && grab != Grab::Both ? xOf (grab == Grab::Lo ? lo_ : hi_) : x;
    pointer.start (e.position, { from, e.position.y });
    if (onBegin)
        onBegin();
}

void RangeBand::mouseDrag (const juce::MouseEvent& e)
{
    if (grab == Grab::None)
        return;
    const auto track = juce::Rectangle<float>::leftTopRightBottom (xOf (min_), -1.0e6f, xOf (max_), 1.0e6f);
    const float v = valueAt (pointer.move (e.position, e.mods.isShiftDown(), track).x);
    float lo = lo_, hi = hi_;
    if (grab == Grab::Lo)
        lo = v;
    else if (grab == Grab::Hi)
        hi = v;
    else
    {
        const float span = hi_ - lo_;
        lo = juce::jlimit (min_, max_, v + grabOffsetLo);
        hi = lo + span;
        if (hi > max_ || hi < min_)  // keep the width at the edges
        {
            hi = juce::jlimit (min_, max_, hi);
            lo = hi - span;
        }
    }
    if (onChange)
        onChange (lo, hi);
}

void RangeBand::mouseUp (const juce::MouseEvent&)
{
    if (grab == Grab::None)
        return;
    grab = Grab::None;
    if (onEnd)
        onEnd();
}

// ------------------------------------------------------------------------------------------------ ParamControl

namespace
{
const sqn::ParamDoc& paramDocOf (const sqn::Document& d, sqn::ParamKind kind, int index)
{
    const auto i = static_cast<size_t> (index);
    switch (kind)
    {
        case sqn::ParamKind::Macro: return d.macros[i];
        case sqn::ParamKind::Morph: return d.morphs[i].pos;
        case sqn::ParamKind::XyX: return d.xy.x;
        case sqn::ParamKind::XyY: return d.xy.y;
        case sqn::ParamKind::Knob: break;
    }
    return d.knobs[i];
}

juce::String defaultParamName (sqn::ParamKind kind, int index)
{
    return kind == sqn::ParamKind::Macro ? "M" + juce::String (index + 1) : kind == sqn::ParamKind::Morph ? "morph" + juce::String (index + 1)
         : kind == sqn::ParamKind::XyX ? juce::String ("xy_x") : kind == sqn::ParamKind::XyY ? juce::String ("xy_y") : "k" + juce::String (index + 1);
}
}

ParamControl::ParamControl (SqnProcessor& p, sqn::ParamKind k, int i, bool rot, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml)
    : proc (p), kind (k), index (i), rotary (rot), learn (ml), reportError (std::move (re))
{
    caption.setEditable (false, true);  // double-click renames
    caption.setTooltip (tr (Text::param_rename_tooltip));  // the owner rebuilds the control when the language changes
    caption.setJustificationType (rotary ? juce::Justification::centred : juce::Justification::centredLeft);
    caption.onEditorShow = [this]
    {
        captionPatch = proc.session().patchRevision();
        layoutName();  // the field to type in takes the whole name area
    };
    caption.onEditorHide = [this] { layoutName(); };
    caption.onTextChange = [this]
    {
        if (refreshing)
            return;
        if (captionPatch != proc.session().patchRevision())  // typed for a sound that is gone
        {
            refresh();
            return;
        }
        // An empty text goes back to the default name ("k3"), exactly like RenameParam with an empty name.
        toDoc (proc, sqn::RenameParam { kind, index, caption.getText().toStdString() }, reportError);
        refresh();
    };
    addAndMakeVisible (caption);
    idTag.setBorderSize (juce::BorderSize<int> (0));
    idTag.setJustificationType (juce::Justification::centredLeft);
    idTag.setInterceptsMouseClicks (false, false);
    addChildComponent (idTag);

    range.setMinimumHorizontalScale (kNameSqueeze);
    hint.setMinimumHorizontalScale (kNameSqueeze);
    range.setJustificationType (juce::Justification::centredRight);
    if (! rotary)
    {
        addAndMakeVisible (range);
        addChildComponent (hint);
    }
    if (! rotary && kind == sqn::ParamKind::Knob)
    {
        addAndMakeVisible (lock);
        lock.onClick = [this] { proc.dice().setKnobLocked (index, lock.state() != LockButton::State::Locked); };
    }

    slider.setScrollWheelEnabled (false);  // the wheel scrolls the panel; it must not change values on the way
    slider.setSliderStyle (rotary ? juce::Slider::RotaryVerticalDrag : juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 18);
    if (! rotary)
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
    slider.setNumDecimalPlacesToDisplay (3);
    slider.setTooltip (tr (Text::param_slider_tooltip));
    slider.onDragStart = [this]
    {
        if (kind == sqn::ParamKind::Knob && learn.active())  // learn mode: this touch only picks the knob
        {
            dragIgnored = true;
            learnToThis();
            return;
        }
        proc.beginEdit();
    };
    slider.onDragEnd = [this]
    {
        if (dragIgnored)
        {
            dragIgnored = false;
            refresh();
            return;
        }
        proc.endEdit();
    };
    groupSteps (proc, slider);
    slider.onValueChange = [this]
    {
        if (! refreshing && ! dragIgnored)
            toDoc (proc, sqn::SetParam { kind, index, static_cast<float> (slider.getValue()) }, reportError);
    };
    addAndMakeVisible (slider);

    if (! rotary && kind == sqn::ParamKind::Knob)
    {
        band.onBegin = [this] { proc.beginEdit(); };
        band.onEnd = [this] { proc.endEdit(); };
        band.onChange = [this] (float lo, float hi) { moveBand (lo, hi); };
        addChildComponent (band);
        addMouseListener (this, true);  // right-click anywhere on the row opens the menu
    }
    else if (kind == sqn::ParamKind::Macro || proc.appMode())
        addMouseListener (this, true);  // macros: "Go to"; morph positions: MIDI learn only
    applyTheme();
    refresh();
}

void ParamControl::applyTheme()
{
    caption.setFont (uiFont (13.0f));
    caption.setColour (juce::Label::textColourId, col::text());
    idTag.setFont (uiFont (11.0f));
    idTag.setColour (juce::Label::textColourId, col::dim());
    range.setFont (labelFont());
    range.setColour (juce::Label::textColourId, col::dim());
    hint.setFont (labelFont());
    hint.setColour (juce::Label::textColourId, col::dim());
    layoutName();  // the fonts differ in width
}

void ParamControl::paint (juce::Graphics& g)
{
    if (! highlighted)
        return;
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (col::accent().withAlpha (0.18f));
    g.fillRoundedRectangle (r, theme().radiusControl);
    g.setColour (col::accent());
    g.drawRoundedRectangle (r, theme().radiusControl, theme().borderWidth);
}

void ParamControl::setHighlighted (bool on)
{
    if (on != highlighted)
    {
        highlighted = on;
        repaint();
    }
}

void ParamControl::setSliderTooltip (const juce::String& text)
{
    slider.setTooltip (renamed() ? title + "\n" + text : text);
}

int ParamControl::neededNameWidth() const
{
    if (! renamed())
        return kNameWidth;
    return static_cast<int> (std::ceil (nameWidthOf (caption.getFont(), caption.getText())) + std::ceil (nameWidthOf (idTag.getFont(), idTag.getText())))
           + 10;  // the margins of layoutName()
}

// The name, and behind it the id of a renamed control. Where the room is tight the name is shortened, never the id.
void ParamControl::layoutName()
{
    constexpr int kLeastName = 24;
    const int idW = static_cast<int> (std::ceil (nameWidthOf (idTag.getFont(), idTag.getText()))) + 2;
    const bool shown = renamed() && ! caption.isBeingEdited() && nameArea.getWidth() - idW >= kLeastName;
    idTag.setVisible (shown);
    caption.setMinimumHorizontalScale (shown ? 0.7f : 0.0f);  // a little narrower before it is cut; 0 = the look's own
    // Beside an id every point counts: the name gives up most of its margin.
    caption.setBorderSize (shown ? juce::BorderSize<int> (1, rotary ? 1 : 5, 1, 2) : juce::BorderSize<int> (1, 5, 1, 5));
    if (! shown)
    {
        caption.setBounds (nameArea);
        return;
    }
    const int need = static_cast<int> (std::ceil (nameWidthOf (caption.getFont(), caption.getText()))) + caption.getBorderSize().getLeftAndRight() + 1;
    const int w = juce::jmin (need, nameArea.getWidth() - idW);
    const int x = rotary ? nameArea.getX() + (nameArea.getWidth() - w - idW) / 2 : nameArea.getX();
    caption.setBounds (x, nameArea.getY(), w, nameArea.getHeight());
    idTag.setBounds (x + w, nameArea.getY(), idW, nameArea.getHeight());
}

void ParamControl::setSimple (juce::Component& popupParent)
{
    simple = true;
    slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    slider.setPopupDisplayEnabled (true, false, &popupParent);
    resized();
}

juce::String ParamControl::macroTitle (int macro) const
{
    return ui::macroTitle (proc.session().document(), macro);
}

void ParamControl::refresh()
{
    const auto& d = proc.session().document();
    const sqn::ParamDoc& pd = paramDocOf (d, kind, index);
    const juce::ScopedValueSetter<bool> guard (refreshing, true);
    const juce::String def = defaultParamName (kind, index);
    if (caption.isBeingEdited() && captionPatch != proc.session().patchRevision())
        caption.hideEditor (true);  // discards what was typed
    if (! caption.isBeingEdited())
    {
        captionPatch = proc.session().patchRevision();
        // The shown word, so the editor starts with it; leaving it unchanged renames nothing (Label reports changes only).
        caption.setText (pd.name.empty() ? def : paramName (pd.name, kind == sqn::ParamKind::Macro), juce::dontSendNotification);
    }
    title = {};
    if ((kind == sqn::ParamKind::Knob || kind == sqn::ParamKind::Macro) && ! sqn::paramAlias (d, { kind, index }, lang()).empty())
    {
        title = controlTitle (d, { kind, index });
        idTag.setText ("(" + juce::String (sqn::paramId ({ kind, index })) + ")", juce::dontSendNotification);
    }
    const auto renameTip = tr (Text::param_rename_tooltip);
    caption.setTooltip (renamed() ? title + "\n" + renameTip : renameTip);
    slider.setRange (pd.min, pd.max, 0.0);
    slider.setDoubleClickReturnValue (true, pd.def);

    if (! rotary && kind == sqn::ParamKind::Knob)
        showKnobLock (lock, d, index);
    boundMacro = -1;
    float shown = pd.value;
    if (kind == sqn::ParamKind::Knob)
        for (const auto& b : d.macroBindings)
            if (b.knob == index)
            {
                boundMacro = b.macro;
                shown = b.lo + d.macros[static_cast<size_t> (b.macro)].value * (b.hi - b.lo);  // what the knob reads now
                band.setState (pd.min, pd.max, b.lo, b.hi, d.macros[static_cast<size_t> (b.macro)].value);
                // The macro wins: the knob's own host automation is ignored while it is bound (Maxx, 20.12.2026). Say so on the row.
                const auto paused = tr (Text::param_automation_paused, { { "macro", macroTitle (b.macro) } });
                band.setTooltip (tr (Text::param_band_tooltip, { { "macro", macroTitle (b.macro) } }) + " " + paused);
                setSliderTooltip (tr (Text::param_bound_slider_tooltip, { { "macro", macroTitle (b.macro) } }) + " " + paused);
                range.setTooltip (paused);
                // shown on the row by fitMacroTexts (), not only in a tooltip (Maxx's hand test 3.4, 21.12.2026)
            }
    if (boundMacro < 0)
    {
        setSliderTooltip (tr (Text::param_slider_tooltip));
        range.setTooltip ({});
        hint.setText ({}, juce::dontSendNotification);
    }
    slider.setEnabled (boundMacro < 0);
    slider.setValue (shown, juce::dontSendNotification);
    const bool bandWas = band.isVisible();
    band.setVisible (boundMacro >= 0);
    hint.setVisible (boundMacro >= 0);
    if (boundMacro >= 0)
        fitMacroTexts();
    else
        range.setText (juce::String (pd.min, 2) + " … " + juce::String (pd.max, 2), juce::dontSendNotification);
    if (bandWas != band.isVisible())
        resized();
    else
        layoutName();
}

int ParamControl::preferredHeight() const { return rotary ? kMacroCellHeight : kRowHeight + (boundMacro >= 0 ? RangeBand::kHeight + kHintHeight : 0); }

void ParamControl::fitMacroTexts()
{
    if (boundMacro < 0)
        return;
    const auto& d = proc.session().document();
    range.setText (fitMacroSentence (d, boundMacro, range.getFont(), range.getWidth() - range.getBorderSize().getLeftAndRight(),
                                     [] (const juce::String& m) { return juce::String (juce::CharPointer_UTF8 ("\xe2\x86\x90 ")) + m; }),
                   juce::dontSendNotification);
    hint.setText (fitMacroSentence (d, boundMacro, hint.getFont(), hint.getWidth() - hint.getBorderSize().getLeftAndRight(),
                                    [] (const juce::String& m) { return tr (Text::param_automation_paused, { { "macro", m } }); }),
                  juce::dontSendNotification);
}

void ParamControl::resized()
{
    const juce::ScopeGuard fit { [this] { fitMacroTexts(); } };  // once the parts have their widths
    auto r = getLocalBounds();
    if (rotary)
    {
        nameArea = r.removeFromTop (18);
        layoutName();
        if (! simple)
            r.removeFromBottom (6);  // the next row's name must not touch this number box
        slider.setBounds (r);
        return;
    }
    if (boundMacro >= 0)
    {
        hint.setBounds (r.removeFromBottom (kHintHeight));
        band.setBounds (r.removeFromBottom (RangeBand::kHeight));
    }
    nameArea = r.removeFromLeft (nameWidth);
    layoutName();
    if (kind == sqn::ParamKind::Knob)
        lock.setBounds (r.removeFromRight (22).withSizeKeepingCentre (22, juce::jmin (22, r.getHeight())));
    range.setBounds (r.removeFromRight (96));
    slider.setBounds (r);
}

void ParamControl::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && (kind == sqn::ParamKind::Knob || kind == sqn::ParamKind::Macro || proc.appMode()))
        showContextMenu();
}

juce::PopupMenu ParamControl::buildContextMenu()
{
    juce::PopupMenu m, sub;
    if (kind == sqn::ParamKind::Knob)
    {
        for (int i = 0; i < sqn::kNumMacros; ++i)
            sub.addItem (1 + i, macroTitle (i), true, boundMacro == i);
        m.addSubMenu (tr (Text::param_menu_connect), sub);
        m.addItem (20, tr (Text::param_menu_disconnect), boundMacro >= 0);
        m.addSeparator();
        offered = addGoToMenu (m, *this, proc.session().document(), { sqn::TargetKind::Knob, index });
        m.addSeparator();
        m.addItem (21, tr (Text::param_menu_default));
    }
    else
    {
        if (kind == sqn::ParamKind::Macro)
        {
            offered = addGoToMenu (m, *this, proc.session().document(), { sqn::TargetKind::Macro, index });
            m.addSeparator();
            if (! simple)  // the simple view has no knobs to move
                m.addItem (22, tr (Text::macro_learn_menu), true, learn.macro == index);
        }
        m.addItem (21, tr (Text::param_menu_default));
    }
    addMidiLearnItems (m, proc, SqnProcessor::hostParamId (kind, index));
    return m;
}

void ParamControl::applyContextChoice (int id)
{
    if (applyGoToChoice (*this, offered, id))
        return;
    if (applyMidiLearnChoice (proc, SqnProcessor::hostParamId (kind, index), id))
        return;
    if (id >= 1 && id <= sqn::kNumMacros)
        bindTo (id - 1);
    else if (id == 20)
        toDoc (proc, sqn::UnbindMacro { index }, reportError);
    else if (id == 21)
        toDoc (proc, sqn::ResetParam { kind, index }, reportError);
    else if (id == 22)
        learn.set (learn.macro == index ? -1 : index);
}

void ParamControl::showContextMenu()
{
    buildContextMenu().showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<ParamControl> (this)] (int r)
    {
        if (safe != nullptr && r != 0)
            safe->applyContextChoice (r);
    });
}

// Connect to a macro: an existing connection keeps its range, a new one sweeps the knob's whole range.
void ParamControl::bindTo (int macro)
{
    const auto& d = proc.session().document();
    float lo = d.knobs[static_cast<size_t> (index)].min, hi = d.knobs[static_cast<size_t> (index)].max;
    for (const auto& b : d.macroBindings)
        if (b.knob == index)
            lo = b.lo, hi = b.hi;
    toDoc (proc, sqn::BindMacro { index, macro, lo, hi }, reportError);
}

void ParamControl::moveBand (float lo, float hi)
{
    if (boundMacro >= 0)
        toDoc (proc, sqn::BindMacro { index, boundMacro, lo, hi }, reportError);
}

void ParamControl::learnToThis()
{
    const int macro = learn.macro;
    if (macro < 0)
        return;
    bindTo (macro);
    learn.lastKnob = index;
    learn.lastMacro = macro;
    learn.set (-1);
}

// ------------------------------------------------------------------------------------------------ SoundPanel

SoundPanel::SoundPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml) : proc (p), reportError (std::move (re)), learn (ml)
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
        addAndMakeVisible (macros.add (new ParamControl (proc, sqn::ParamKind::Macro, i, true, re, learn)));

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
    add (S::StartPhase, tr (Text::setting_start_phase), {}, { tr (Text::setting_start_same), tr (Text::setting_start_varying) });
    settings.getLast()->setTooltipText (tr (Text::setting_start_phase_tooltip));
    std::vector<juce::String> scales, roots;
    for (int i = 0; i < sqn::scale::count(); ++i)
        scales.push_back (juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? sqn::scale::info (i).nameDe : sqn::scale::info (i).nameEn));
    for (const char* n : { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" })
        roots.push_back (n);
    add (S::Scale, tr (Text::setting_scale), {}, std::move (scales));
    add (S::ScaleRoot, tr (Text::setting_scale_root), {}, std::move (roots));
}

void SoundPanel::setOnly (std::vector<sqn::Setting> which)
{
    some = true;
    macroTitle.setVisible (false);
    settingTitle.setVisible (false);
    for (auto* m : macros)
        m->setVisible (false);
    for (auto* s : settings)
        s->setVisible (std::find (which.begin(), which.end(), s->settingId()) != which.end());
}

int SoundPanel::preferredHeight() const
{
    if (some)
    {
        int h = 8;
        for (auto* c : settings)
            h += c->isVisible() ? c->preferredHeight() : 0;
        return h;
    }
    int h = kPreferredHeight;
    for (auto* c : settings)
        h += c->preferredHeight() - SettingControl::kHeight;
    return h;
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
    // A control a macro drives has a band under its row (as in the effects): the panel grows, else the rows move up.
    if (const int h = preferredHeight(); h != getHeight() && getHeight() > 0)
        setSize (getWidth(), h);
    else
        resized();
    // Voice cap of the cost rule at the host's sample rate: the smaller of the setting and what the patch allows.
    const auto& st = proc.session().status();
    const int setting = static_cast<int> (proc.session().document().setting (sqn::Setting::Polyphony));
    const int cap = juce::jmin (setting, sqn::cost::voicesAtRate (st.cost.costPerVoice, proc.getSampleRate() > 0.0 ? proc.getSampleRate() : sqn::cost::kReferenceRate));
    voices->setLabel (cap < setting ? tr (Text::setting_voices_in_force, { { "count", juce::String (cap) } }) : tr (Text::setting_voices));
}

void SoundPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    if (some)
    {
        for (auto* s : settings)
            if (s->isVisible())
                s->setBounds (r.removeFromTop (s->preferredHeight()));
        return;
    }
    macroTitle.setBounds (r.removeFromTop (22));
    auto grid = r.removeFromTop (2 * ParamControl::kMacroCellHeight);
    const int w = grid.getWidth() / 4;
    for (int i = 0; i < macros.size(); ++i)
        macros[i]->setBounds (grid.getX() + (i % 4) * w, grid.getY() + (i / 4) * ParamControl::kMacroCellHeight, w, ParamControl::kMacroCellHeight);
    r.removeFromTop (6);
    settingTitle.setBounds (r.removeFromTop (22));
    for (auto* s : settings)
        s->setBounds (r.removeFromTop (s->preferredHeight()));
}

// ------------------------------------------------------------------------------------------------ EffectsPanel

EffectsPanel::EffectsPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re) : proc (p), reportError (std::move (re))
{
    for (auto* l : { &hint, &chorusTitle, &delayTitle, &reverbTitle })
        addAndMakeVisible (l);
    hint.setJustificationType (juce::Justification::topLeft);
    build();
    applyTheme();
}

void EffectsPanel::build()
{
    const auto re = reportError;
    hint.setText (tr (Text::fx_hint), juce::dontSendNotification);
    chorusTitle.setText (tr (Text::fx_chorus), juce::dontSendNotification);
    delayTitle.setText (tr (Text::fx_delay), juce::dontSendNotification);
    reverbTitle.setText (tr (Text::fx_reverb), juce::dontSendNotification);
    controls.clear();
    using S = sqn::Setting;
    const std::vector<juce::String> offOn { tr (Text::common_off), tr (Text::common_on) };
    auto add = [&] (S s, juce::String l, juce::String suffix = {}, std::vector<juce::String> choices = {}, juce::String tooltip = {})
    {
        addAndMakeVisible (controls.add (new SettingControl (proc, s, l, suffix, std::move (choices), re)));
        if (tooltip.isNotEmpty())
            controls.getLast()->setTooltipText (tooltip);
    };
    add (S::ChorusOn, tr (Text::fx_onoff), {}, offOn);
    add (S::ChorusMix, tr (Text::fx_mix));
    add (S::ChorusRate, tr (simpleParent != nullptr ? Text::simple_chorus_rate : Text::fx_chorus_rate), " Hz");
    add (S::ChorusDepth, tr (Text::fx_chorus_depth));

    add (S::DelayOn, tr (Text::fx_onoff), {}, offOn);
    add (S::DelayMix, tr (Text::fx_mix));
    add (S::DelaySync, tr (Text::fx_delay_sync), {}, { tr (simpleParent != nullptr ? Text::simple_sync_free : Text::fx_sync_free), tr (simpleParent != nullptr ? Text::simple_sync_tempo : Text::fx_sync_tempo) });
    add (S::DelayTimeMs, tr (simpleParent != nullptr ? Text::simple_delay_time : Text::fx_delay_time), " ms", {}, tr (Text::fx_delay_time_tooltip));
    std::vector<juce::String> notes;
    for (int i = 0; i < sqn::kDelayNoteCount; ++i)
        notes.push_back (sqn::delayNoteName (i));
    add (S::DelayNote, tr (simpleParent != nullptr ? Text::simple_delay_note : Text::fx_delay_note), {}, std::move (notes), tr (Text::fx_delay_note_tooltip));
    add (S::DelayFeedback, tr (Text::fx_delay_feedback), {}, {}, tr (Text::fx_delay_feedback_tooltip));
    add (S::DelayPingPong, tr (Text::fx_delay_pingpong), {}, offOn);
    add (S::DelayLowCut, tr (Text::fx_delay_lowcut), " Hz", {}, tr (Text::fx_delay_lowcut_tooltip));
    add (S::DelayHighCut, tr (Text::fx_delay_highcut), " Hz", {}, tr (Text::fx_delay_highcut_tooltip));

    add (S::ReverbOn, tr (Text::fx_onoff), {}, offOn);
    add (S::ReverbMix, tr (Text::fx_mix));
    add (S::ReverbDecay, tr (Text::fx_reverb_decay), " s");
    add (S::ReverbDamping, tr (simpleParent != nullptr ? Text::simple_damping : Text::fx_reverb_damping));
    add (S::ReverbPredelay, tr (Text::fx_reverb_predelay), " ms");
    add (S::ReverbQuality, tr (Text::fx_reverb_quality), {}, { tr (Text::fx_quality_low), tr (Text::fx_quality_normal), tr (Text::fx_quality_high) }, tr (Text::fx_reverb_quality_tooltip));
    if (simpleParent != nullptr)
        for (auto* c : controls)
            c->setSimple (*simpleParent);
}

void EffectsPanel::setSimple (juce::Component& popupParent)
{
    simpleParent = &popupParent;
    hint.setVisible (false);
    build();
    refresh();
}

void EffectsPanel::setOnly (int effect)
{
    only = effect;
    hint.setVisible (false);
    chorusTitle.setVisible (effect == 1);
    delayTitle.setVisible (effect == 2);
    reverbTitle.setVisible (effect == 3);
    for (auto* c : controls)
        c->setVisible (static_cast<int> (sqn::effectNodeOf (c->settingId())) == effect);
}

void EffectsPanel::retext()
{
    build();
    refresh();
    resized();
}

void EffectsPanel::applyTheme()
{
    for (auto* l : { &chorusTitle, &delayTitle, &reverbTitle })
    {
        l->setFont (uiFont (14.0f, true));
        l->setColour (juce::Label::textColourId, col::accent());
    }
    hint.setFont (uiFont (12.0f));
    hint.setColour (juce::Label::textColourId, col::dim());
}

void EffectsPanel::refresh()
{
    for (auto* c : controls)
        c->refresh();
    // The delay time that does not count right now is dimmed: free time (ms) or the note value (tempo).
    const bool synced = proc.session().document().setting (sqn::Setting::DelaySync) >= 0.5;
    if (auto* t = setting (sqn::Setting::DelayTimeMs))
        t->setEnabled (! synced);
    if (auto* n = setting (sqn::Setting::DelayNote))
        n->setEnabled (synced);
    if (simpleParent != nullptr)
    {
        // Only the delay time that counts is shown, and the controls of an effect that is off are dimmed: they change nothing now.
        const auto& d = proc.session().document();
        for (auto* c : controls)
        {
            const auto s = c->settingId();
            const auto on = s >= sqn::Setting::ReverbOn ? sqn::Setting::ReverbOn : s >= sqn::Setting::DelayOn ? sqn::Setting::DelayOn : sqn::Setting::ChorusOn;
            c->setAlpha (s == on || sqn::effectiveSetting (d, on) >= 0.5 ? 1.0f : 0.5f);
        }
        resized();
        return;
    }
    // A control a macro drives has a band under its row: the panel grows (the viewport follows the size of the panel).
    if (const int h = preferredHeight(); h != getHeight() && getHeight() > 0)
        setSize (getWidth(), h);
    else
        resized();
}

int EffectsPanel::preferredHeight() const
{
    if (only != 0)
    {
        int h = 8 + 22;
        for (auto* c : controls)
            h += c->isVisible() ? c->preferredHeight() : 0;
        return h;
    }
    int h = kPreferredHeight;
    for (auto* c : controls)
        h += c->preferredHeight() - SettingControl::kHeight;
    return h;
}

void EffectsPanel::resizedSimple()
{
    using S = sqn::Setting;
    const bool synced = proc.session().document().setting (S::DelaySync) >= 0.5;
    const std::vector<S> columns[3] = { { S::ChorusOn, S::ChorusMix, S::ChorusRate, S::ChorusDepth },
                                        { S::DelayOn, S::DelayMix, S::DelaySync, synced ? S::DelayNote : S::DelayTimeMs, S::DelayFeedback, S::DelayPingPong },
                                        { S::ReverbOn, S::ReverbMix, S::ReverbDecay, S::ReverbDamping } };
    juce::Label* titles[3] = { &chorusTitle, &delayTitle, &reverbTitle };
    constexpr int kGap = 12;
    const int w = (getWidth() - 2 * kGap) / 3;
    for (auto* c : controls)
        c->setVisible (false);
    for (int i = 0; i < 3; ++i)
    {
        juce::Rectangle<int> r (i * (w + kGap), 0, w, getHeight());
        titles[i]->setBounds (r.removeFromTop (kSimpleTitle));
        int labelW = w / 2;
        for (auto s : columns[i])
            labelW = juce::jmax (labelW, setting (s)->neededLabelWidth());
        for (auto s : columns[i])
        {
            auto* c = setting (s);
            c->setSimpleLabelWidth (labelW);
            c->setVisible (true);
            c->setBounds (r.removeFromTop (rowHeight));
        }
    }
}

void EffectsPanel::resized()
{
    if (simpleParent != nullptr)
    {
        resizedSimple();
        return;
    }
    auto r = getLocalBounds().reduced (8, 4);
    if (only == 0)
        hint.setBounds (r.removeFromTop (kHintHeight));
    int i = 0;
    auto section = [&] (juce::Label& title, int rows)
    {
        if (! title.isVisible())
        {
            i += rows;
            return;
        }
        title.setBounds (r.removeFromTop (22));
        for (int k = 0; k < rows; ++k)
        {
            auto* c = controls[i++];
            c->setBounds (r.removeFromTop (c->preferredHeight()));
        }
        r.removeFromTop (6);
    };
    section (chorusTitle, 4);
    section (delayTitle, 9);
    section (reverbTitle, 6);
}

// ------------------------------------------------------------------------------------------------ KnobPanel

KnobPanel::KnobPanel (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml) : proc (p), reportError (std::move (re)), learn (ml)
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
    const auto now = sqn::usedKnobs (proc.session().document(), only);
    if (now != shown)
    {
        shown = now;
        rows.clear();
        for (int k : shown)
            content.addAndMakeVisible (rows.add (new ParamControl (proc, sqn::ParamKind::Knob, k, false, reportError, learn)));
        resized();
    }
    for (auto* r : rows)
        r->refresh();
    empty.setVisible (rows.isEmpty() && only == 0);
    resized();  // a connected knob has a taller row (the range band)
}

int KnobPanel::preferredHeight() const
{
    int h = rows.isEmpty() ? 0 : 8;
    for (auto* r : rows)
        h += r->preferredHeight();
    return h;
}

void KnobPanel::resized()
{
    auto r = getLocalBounds().reduced (8, 4);
    empty.setBounds (r.removeFromTop (60));
    view.setBounds (getLocalBounds().reduced (4));
    const int w = view.getMaximumVisibleWidth();
    // One name column for all rows, wide enough for the longest renamed knob as long as the slider keeps kLeastSlider points.
    constexpr int kLeastSlider = 110, kBesideName = 22 + 96;  // lock, range text
    int name = ParamControl::kNameWidth;
    for (auto* row : rows)
        name = juce::jmax (name, row->neededNameWidth());
    name = juce::jmin (name, juce::jmax (ParamControl::kNameWidth, w - kBesideName - kLeastSlider));
    int y = 0;
    for (auto* row : rows)
    {
        row->setNameWidth (name);
        row->setBounds (0, y, w, row->preferredHeight());
        y += row->preferredHeight();
    }
    content.setSize (w, juce::jmax (1, y));
}
}
