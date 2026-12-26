// SPDX-License-Identifier: AGPL-3.0-only
#include "SimpleView.h"

#include <algorithm>

#include "sqn/ui_logic.h"

namespace ui
{
SimpleView::SimpleView (SqnProcessor& p, std::function<void (const sqn::CommandResult&)> re, MacroLearn& ml, std::function<void()> diceHelp)
    : proc (p), reportError (std::move (re)), learn (ml), xyPad (p), dicePanel (p, DicePanel::Layout::Rows, std::move (diceHelp)), effects (p, reportError)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &macroTitle, &macroHint, &soundTitle, &xyTitle, &dicePanel, &effects })
        addAndMakeVisible (c);
    addChildComponent (xyPad);
    macroHint.setJustificationType (juce::Justification::centredRight);
    effects.setSimple (*this);
    build();
    applyTheme();
}

// Everything that carries a text; made anew when the language changes (as the expert view's panels do).
void SimpleView::build()
{
    macroTitle.setText (tr (Text::sound_macros), juce::dontSendNotification);
    macroHint.setText (tr (Text::simple_macros_none), juce::dontSendNotification);
    soundTitle.setText (tr (Text::simple_sound), juce::dontSendNotification);
    xyTitle.setText (tr (Text::simple_xy), juce::dontSendNotification);
    xyPad.setTooltip (tr (Text::morph_xy_tooltip));
    envelope.reset();  // their captions are texts: made again by updateCurves()
    wave.reset();
    envelopeSlot = waveSlot = 0;

    macros.clear();
    for (int i = 0; i < sqn::kNumMacros; ++i)
    {
        auto* m = macros.add (new ParamControl (proc, sqn::ParamKind::Macro, i, true, reportError, learn));
        addAndMakeVisible (m);
        m->setSimple (*this);
    }

    sound.clear();
    using S = sqn::Setting;
    auto add = [this] (S s, Text label, juce::String suffix = {}, std::vector<juce::String> choices = {})
    {
        auto* c = sound.add (new SettingControl (proc, s, tr (label), suffix, std::move (choices), reportError));
        addAndMakeVisible (c);
        c->setSimple (*this);
    };
    add (S::VoiceMode, Text::simple_mode, {}, { tr (Text::setting_poly), "Mono", "Legato" });
    add (S::GlideTime, Text::simple_glide, " s");
    add (S::FilterType, Text::simple_filter, {}, { tr (Text::setting_lowpass), tr (Text::setting_highpass), tr (Text::setting_bandpass) });
    add (S::FilterResonance, Text::simple_resonance);
    add (S::Unison, Text::simple_unison);
    add (S::UnisonDetuneCents, Text::simple_detune, " ct");
    add (S::UnisonWidth, Text::simple_width);
}

void SimpleView::retext()
{
    build();
    applyTheme();
    dicePanel.retext();
    effects.retext();
    refresh();
    resized();
}

void SimpleView::applyTheme()
{
    for (auto* l : { &macroTitle, &soundTitle, &xyTitle })
    {
        l->setFont (uiFont (14.0f, true));
        l->setColour (juce::Label::textColourId, col::accent());
    }
    macroHint.setFont (uiFont (12.0f));
    macroHint.setColour (juce::Label::textColourId, col::dim());
}

SettingControl* SimpleView::setting (sqn::Setting s)
{
    for (auto* c : sound)
        if (c->settingId() == s)
            return c;
    auto* c = effects.setting (s);
    return c != nullptr && c->isVisible() ? c : nullptr;
}

// The picture of the sound: the level over time (the first Amp slot that is on) and one cycle of the tone (the first Osc slot
// that is on). Both are the expert view's curve view, read-only.
void SimpleView::updateCurves()
{
    const auto& d = proc.session().document();
    curveSource.update (d);
    auto update = [this, &d] (std::unique_ptr<CurveView>& view, sqn::SlotId& slot, sqn::Role role, Text caption, Text tooltip)
    {
        sqn::SlotId found = 0;
        for (const auto& s : d.slots)
            if (s.role == role && ! s.bypass)
            {
                found = s.id;
                break;
            }
        if (found != slot || (found != 0 && view == nullptr))
        {
            view.reset();
            slot = found;
            if (found != 0)
            {
                view = std::make_unique<CurveView> (proc, curveSource, found);
                view->setReadOnly (tr (caption), tr (tooltip));
                addAndMakeVisible (*view);
            }
            resized();
        }
        if (view != nullptr)
            view->refresh();
    };
    update (envelope, envelopeSlot, sqn::Role::Amp, Text::simple_envelope, Text::simple_envelope_tooltip);
    update (wave, waveSlot, sqn::Role::Osc, Text::simple_wave, Text::simple_wave_tooltip);
}

void SimpleView::refresh()
{
    const auto& d = proc.session().document();

    // A macro that changes nothing is dimmed and cannot be turned: it must not look as if it did something.
    used.fill (false);
    for (int m : sqn::usedMacros (d))
        used[static_cast<size_t> (m)] = true;
    for (int i = 0; i < macros.size(); ++i)
    {
        auto* m = macros[i];
        m->refresh();
        const bool on = used[static_cast<size_t> (i)];
        m->setEnabled (on);
        m->setAlpha (on ? 1.0f : 0.55f);
        m->setSliderTooltip (on ? tr (Text::param_slider_tooltip) : tr (Text::simple_macro_unused_tooltip, { { "macro", ui::macroTitle (proc.session().document(), i) } }));
    }
    macroHint.setVisible (std::none_of (used.begin(), used.end(), [] (bool b) { return b; }));

    const bool hasXy = sqn::usesXyPad (d);
    xyPad.refresh();
    if (hasXy != xyShown)
    {
        xyShown = hasXy;
        xyPad.setVisible (hasXy);
        resized();
    }
    xyTitle.setVisible (hasXy);

    const bool hasFilter = std::any_of (d.slots.begin(), d.slots.end(), [] (const sqn::SlotDoc& s) { return s.role == sqn::Role::Filter && ! s.bypass; });
    for (auto* c : sound)
    {
        c->refresh();
        if (c->settingId() == sqn::Setting::FilterType || c->settingId() == sqn::Setting::FilterResonance)
        {
            c->setEnabled (hasFilter);
            c->setAlpha (hasFilter ? 1.0f : 0.4f);
            if (! hasFilter)
                c->setTooltipText (tr (Text::simple_no_filter_tooltip));
            else if (c->settingId() == sqn::Setting::FilterType)
                c->setTooltipText (tr (Text::simple_filter));
            else
                c->applyTexts();
        }
    }
    effects.refresh();
    dicePanel.refresh();
    updateCurves();
}

void SimpleView::resized()
{
    const bool tight = isTight (getHeight());
    const int rowH = tight ? kTightRowH : kRowH;
    const int titleH = tight ? kTightTitleH : kTitleH;
    const int controlsH = EffectsPanel::kSimpleTitle + kSoundRows * rowH;
    auto r = getLocalBounds().reduced (kPad, 0);
    r.removeFromTop (4);
    r.removeFromBottom (4);

    // Room beyond the fixed parts goes to the knobs first (a little), then to the picture of the sound.
    const int gap = tight ? 4 : 6;
    const int fixedH = titleH + (tight ? kTightMacroH : kMacroH) + gap + controlsH + kDiceH;
    const int extra = juce::jmax (0, r.getHeight() - fixedH);
    const int macroH = tight ? kTightMacroH : juce::jmin (kMaxMacroH, kMacroH + juce::jmax (0, extra - 200) / 4);
    const int curveH = juce::jmin (kMaxCurveH, extra - (macroH - (tight ? kTightMacroH : kMacroH)) - gap);
    const bool curves = curveH >= kMinCurveH;

    auto top = r.removeFromTop (titleH + macroH);
    if (xyShown)
    {
        auto pad = top.removeFromRight (juce::jmax (100, titleH + macroH));
        top.removeFromRight (12);
        xyTitle.setBounds (pad.removeFromTop (titleH));
        xyPad.setBounds (pad.withSizeKeepingCentre (juce::jmin (pad.getWidth(), pad.getHeight() + 40), pad.getHeight()));
    }
    auto titleRow = top.removeFromTop (titleH);
    macroTitle.setBounds (titleRow.removeFromLeft (90));
    macroHint.setBounds (titleRow);
    const float cell = static_cast<float> (top.getWidth()) / static_cast<float> (juce::jmax (1, macros.size()));
    for (int i = 0; i < macros.size(); ++i)
    {
        const int x0 = top.getX() + juce::roundToInt (cell * static_cast<float> (i));
        const int x1 = top.getX() + juce::roundToInt (cell * static_cast<float> (i + 1));
        macros[i]->setBounds (x0, top.getY(), x1 - x0, macroH);
    }

    if (curves)
    {
        r.removeFromTop (gap);
        auto area = r.removeFromTop (curveH);
        if (envelope != nullptr && wave != nullptr)
        {
            envelope->setBounds (area.removeFromLeft ((area.getWidth() - 12) * 3 / 5));
            area.removeFromLeft (12);
            wave->setBounds (area);
        }
        else if (envelope != nullptr)
            envelope->setBounds (area);
        else if (wave != nullptr)
            wave->setBounds (area);
    }
    if (envelope != nullptr)
        envelope->setVisible (curves);
    if (wave != nullptr)
        wave->setVisible (curves);

    // Where the view has to scroll (the standalone app at its smallest size) the dice go below the sound controls, so that
    // what was on one screen before stays there.
    const auto* port = findParentComponentOfClass<juce::Viewport>();
    const bool diceLast = port != nullptr && getHeight() > port->getHeight();
    r.removeFromTop (gap);
    if (! diceLast)
    {
        dicePanel.setBounds (r.removeFromTop (DicePanel::kRowsHeight));
        r.removeFromTop (6);
    }
    auto controls = r.removeFromTop (controlsH);
    if (diceLast)
    {
        r.removeFromTop (6);
        dicePanel.setBounds (r.removeFromTop (DicePanel::kRowsHeight));
    }
    constexpr int kGap = 12;
    const int colW = (controls.getWidth() - 3 * kGap) / 4;
    auto left = controls.removeFromLeft (colW);
    controls.removeFromLeft (kGap);
    soundTitle.setBounds (left.removeFromTop (EffectsPanel::kSimpleTitle));
    for (auto* c : sound)
        c->setBounds (left.removeFromTop (rowH));
    effects.setRowHeight (rowH);
    effects.setBounds (controls);
}
}
