#include "DicePanel.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "PluginProcessor.h"

namespace ui
{
void LockButton::setState (State s)
{
    if (s == state_)
        return;
    state_ = s;
    repaint();
}

void LockButton::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto area = getLocalBounds().toFloat().withSizeKeepingCentre (14.0f, 16.0f);
    const auto colour = state_ == State::Locked ? col::accent() : col::dim().withAlpha (state_ == State::Along ? 0.55f : highlighted ? 1.0f : 0.8f);
    g.setColour (colour);
    auto body = area.withTrimmedTop (7.0f);
    juce::Path shackle;
    const float lift = state_ == State::Open ? 2.0f : 0.0f;  // the open lock has one leg out of the body
    shackle.startNewSubPath (body.getX() + 3.0f, body.getY() - lift);
    shackle.lineTo (body.getX() + 3.0f, area.getY() + 4.0f - lift);
    shackle.quadraticTo (body.getCentreX(), area.getY() - 2.5f - lift, body.getRight() - 3.0f, area.getY() + 4.0f - lift);
    shackle.lineTo (body.getRight() - 3.0f, state_ == State::Open ? area.getY() + 5.0f - lift : body.getY());
    g.strokePath (shackle, juce::PathStrokeType (1.6f));
    if (state_ == State::Open)
        g.drawRoundedRectangle (body.reduced (0.6f), 2.0f, 1.2f);
    else
        g.fillRoundedRectangle (body, 2.0f);
    if (hasKeyboardFocus (false))
    {
        g.setColour (col::accent());
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 3.0f, 1.0f);
    }
}

namespace
{
void show (LockButton& b, LockButton::State state, const juce::String& tooltip)
{
    b.setState (state);
    b.setTooltip (tooltip);
    b.setTitle (tooltip);
}
juce::String slotNumber (const sqn::Document& d, sqn::SlotId id) { return juce::String (d.slotIndex (id) + 1); }
}

void showSlotLock (LockButton& b, const sqn::Document& d, sqn::SlotId id)
{
    if (std::find (d.locks.slots.begin(), d.locks.slots.end(), id) != d.locks.slots.end())
        return show (b, LockButton::State::Locked, tr (Text::dice_unlock_one));
    const auto set = sqn::effectiveDiceLocks (d);
    for (size_t i = 0; i < set.slots.size(); ++i)
        if (set.slots[i] == id)
            return show (b, LockButton::State::Along, tr (Text::dice_locked_along_slot, { { "n", slotNumber (d, set.lockedBy[i]) } }));
    show (b, LockButton::State::Open, tr (Text::dice_lock_slot));
}

void showKnobLock (LockButton& b, const sqn::Document& d, int knob)
{
    if (std::find (d.locks.knobs.begin(), d.locks.knobs.end(), knob) != d.locks.knobs.end())
        return show (b, LockButton::State::Locked, tr (Text::dice_unlock_one));
    const auto set = sqn::effectiveDiceLocks (d);
    if (knob < 0 || knob >= sqn::kNumKnobs || ! set.knobs[static_cast<size_t> (knob)])
        return show (b, LockButton::State::Open, tr (Text::dice_lock_knob));
    // Which locked slot reads it: the first one whose formula names it.
    const auto name = "k" + juce::String (knob + 1);
    for (size_t i = 0; i < set.slots.size(); ++i)
    {
        const int at = d.slotIndex (set.slots[i]);
        if (at < 0)
            continue;
        const auto f = juce::String::fromUTF8 (sqn::effectiveFormula (d, d.slots[static_cast<size_t> (at)]).c_str());
        for (int from = f.indexOf (name); from >= 0; from = f.indexOf (from + 1, name))
            if ((from == 0 || ! juce::CharacterFunctions::isLetterOrDigit (f[from - 1])) && ! juce::CharacterFunctions::isLetterOrDigit (f[from + name.length()]))
                return show (b, LockButton::State::Along, tr (Text::dice_locked_along_slot, { { "n", slotNumber (d, set.lockedBy[i]) } }));
    }
    show (b, LockButton::State::Along, tr (Text::dice_locked_along_slot, { { "n", set.lockedBy.empty() ? juce::String ("?") : slotNumber (d, set.lockedBy.front()) } }));
}

namespace
{
constexpr Text kPartNames[kDiceParts] = { Text::dice_part_pitch, Text::dice_part_volume, Text::dice_part_tone, Text::dice_part_filter, Text::dice_part_rhythm };

bool hasRole (DicePart p, sqn::Role r)
{
    using R = sqn::Role;
    switch (p)
    {
        case DicePart::Pitch: return r == R::Pitch;
        case DicePart::Volume: return r == R::Amp;
        case DicePart::Tone: return r == R::Osc || r == R::Shaper;
        case DicePart::Filter: return r == R::Filter;
        case DicePart::Rhythm: return r == R::Gate || r == R::NoteIndex;
    }
    return false;
}
}

DicePanel::DicePanel (SqnProcessor& p, Layout l, std::function<void()> showHelp) : proc (p), layout (l)
{
    for (juce::Component* c : std::initializer_list<juce::Component*> { &type, &rollNew, &newStrength, &newLabel, &mutate, &mutateStrength, &mutateLabel,
                                                                        &count, &unlock, &seed, &copy, &previous, &next, &keep, &help })
        addAndMakeVisible (c);
    if (layout == Layout::Column)
    {
        addAndMakeVisible (typeLabel);
        addAndMakeVisible (seedLabel);
    }
    else
    {
        addAndMakeVisible (keepLabel);
        for (auto& b : parts)
            addAndMakeVisible (b);
    }
    auto& dice = proc.dice();
    for (const auto t : sqn::kDiceTypes)
        type.addItem (juce::String (static_cast<int> (t)), static_cast<int> (t));  // item id = number of the type
    type.onChange = [this]
    {
        proc.dice().setType (static_cast<sqn::DiceType> (type.getSelectedId()));
        if (layout == Layout::Rows)
            resized();
    };
    auto slider = [] (juce::Slider& s)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        s.setRange (0.0, 100.0, 1.0);
        s.setScrollWheelEnabled (false);
    };
    slider (newStrength);
    slider (mutateStrength);
    newStrength.setValue (dice.strength (sqn::DiceMode::New), juce::dontSendNotification);
    mutateStrength.setValue (dice.strength (sqn::DiceMode::Mutate), juce::dontSendNotification);
    newStrength.onValueChange = [this] { proc.dice().setStrength (sqn::DiceMode::New, juce::roundToInt (newStrength.getValue())); refresh(); };
    mutateStrength.onValueChange = [this] { proc.dice().setStrength (sqn::DiceMode::Mutate, juce::roundToInt (mutateStrength.getValue())); refresh(); };
    rollNew.onClick = [this] { commitSeed(); proc.dice().roll (sqn::DiceMode::New); };
    mutate.onClick = [this] { commitSeed(); proc.dice().roll (sqn::DiceMode::Mutate); };
    previous.onClick = [this] { proc.dice().previous(); };
    next.onClick = [this] { proc.dice().next(); };
    keep.onClick = [this] { proc.dice().keep(); };
    help.onClick = [f = std::move (showHelp)] { if (f) f(); };
    unlock.onClick = [this] { proc.dice().unlockAll(); };
    copyText = [] (const juce::String& t) { juce::SystemClipboard::copyTextToClipboard (t); };
    copy.onClick = [this]
    {
        const auto code = proc.dice().copyCode();
        if (code.isNotEmpty())
            copyText (code);
    };
    seed.setInputRestrictions (40);
    seed.setSelectAllWhenFocused (true);
    seed.onReturnKey = [this] { commitSeed(); };
    seed.onFocusLost = [this] { commitSeed(); };
    seed.onEscapeKey = [this] { seed.setText (proc.dice().seedText(), false); giveAwayKeyboardFocus(); };
    for (int i = 0; i < kDiceParts; ++i)
        parts[static_cast<size_t> (i)].onClick = [this, i]
        {
            const auto ids = slotsOf (static_cast<DicePart> (i));
            proc.dice().setSlotsLocked (ids, ! parts[static_cast<size_t> (i)].getToggleState());
        };
    retext();
    applyTheme();
}

std::vector<sqn::SlotId> DicePanel::slotsOf (DicePart p) const
{
    std::vector<sqn::SlotId> ids;
    for (const auto& s : proc.session().document().slots)
        if (hasRole (p, s.role))
            ids.push_back (s.id);
    return ids;
}

void DicePanel::commitSeed()
{
    proc.dice().enterSeed (seed.getText());
    refresh();
}

void DicePanel::retext()
{
    typeLabel.setText (tr (Text::dice_instrument), juce::dontSendNotification);
    constexpr Text kTypes[] = { Text::dice_type_kick, Text::dice_type_bass, Text::dice_type_arp,
                                Text::dice_type_pad,  Text::dice_type_stab, Text::dice_type_fx };  // the order of kDiceTypes
    static_assert (std::size (kTypes) == static_cast<size_t> (sqn::kDiceTypeCount));
    for (int i = 0; i < sqn::kDiceTypeCount; ++i)
        type.changeItemText (static_cast<int> (sqn::kDiceTypes[i]), tr (kTypes[i]));
    type.setTooltip (tr (Text::dice_instrument_tooltip));
    type.setTitle (tr (Text::dice_instrument));
    rollNew.setButtonText (tr (Text::dice_new));
    rollNew.setTooltip (tr (Text::dice_new_tooltip));
    mutate.setButtonText (tr (Text::dice_mutate));
    mutate.setTooltip (tr (Text::dice_mutate_tooltip));
    for (auto* s : { &newStrength, &mutateStrength })
        s->setTooltip (tr (Text::dice_strength_tooltip));
    newStrength.setTitle (tr (Text::dice_new) + ": " + tr (Text::dice_strength));
    mutateStrength.setTitle (tr (Text::dice_mutate) + ": " + tr (Text::dice_strength));
    keepLabel.setText (tr (Text::dice_keep_parts), juce::dontSendNotification);
    for (int i = 0; i < kDiceParts; ++i)
        parts[static_cast<size_t> (i)].setButtonText (tr (kPartNames[i]));
    unlock.setButtonText (tr (Text::dice_unlock));
    seedLabel.setText (tr (Text::dice_seed), juce::dontSendNotification);
    seed.setTextToShowWhenEmpty (tr (Text::dice_seed), col::dim());
    seed.setTooltip (tr (Text::dice_seed_tooltip));
    seed.setTitle (tr (Text::dice_seed));
    copy.setButtonText (tr (Text::dice_copy));
    copy.setTooltip (tr (Text::dice_copy_tooltip));
    previous.setButtonText (layout == Layout::Column ? tr (Text::dice_previous) : juce::String ("<"));
    next.setButtonText (layout == Layout::Column ? tr (Text::dice_next) : juce::String (">"));
    previous.setTooltip (tr (Text::dice_previous_tooltip));
    next.setTooltip (tr (Text::dice_next_tooltip));
    previous.setTitle (tr (Text::dice_previous));
    next.setTitle (tr (Text::dice_next));
    help.setButtonText ("?");
    help.setTooltip (tr (Text::common_help));
    help.setTitle (tr (Text::common_help));
    refresh();
    resized();
}

void DicePanel::applyTheme()
{
    for (auto* l : { &typeLabel, &newLabel, &mutateLabel, &keepLabel, &count, &seedLabel })
    {
        l->setFont (uiFont (12.0f));
        l->setColour (juce::Label::textColourId, col::dim());
        l->setBorderSize ({ 0, 2, 0, 0 });
        l->setMinimumHorizontalScale (0.8f);
    }
    seed.setFont (uiFont (13.0f));
    seed.applyFontToAllText (uiFont (13.0f));
    refresh();
}

void DicePanel::refresh()
{
    auto& dice = proc.dice();
    const auto& d = proc.session().document();
    if (type.getSelectedId() != static_cast<int> (dice.type()))
    {
        type.setSelectedId (static_cast<int> (dice.type()), juce::dontSendNotification);
        if (layout == Layout::Rows)
            resized();  // the box of the simple view is only as wide as the long names need it
    }
    newStrength.setValue (dice.strength (sqn::DiceMode::New), juce::dontSendNotification);
    mutateStrength.setValue (dice.strength (sqn::DiceMode::Mutate), juce::dontSendNotification);
    auto strengthText = [this] (int v)
    {
        return tr (layout == Layout::Column ? Text::dice_strength_long : Text::dice_strength_short, { { "n", juce::String (v) } });
    };
    newLabel.setText (strengthText (dice.strength (sqn::DiceMode::New)), juce::dontSendNotification);
    mutateLabel.setText (strengthText (dice.strength (sqn::DiceMode::Mutate)), juce::dontSendNotification);

    for (int i = 0; i < kDiceParts; ++i)
    {
        const auto ids = slotsOf (static_cast<DicePart> (i));
        auto& b = parts[static_cast<size_t> (i)];
        const bool all = ! ids.empty() && std::all_of (ids.begin(), ids.end(), [&d] (sqn::SlotId id)
        {
            return std::find (d.locks.slots.begin(), d.locks.slots.end(), id) != d.locks.slots.end();
        });
        b.setEnabled (! ids.empty());
        b.setToggleState (all, juce::dontSendNotification);
        b.setTooltip (tr (ids.empty() ? Text::dice_part_none : all ? Text::dice_part_unlock : Text::dice_part_lock, { { "part", tr (kPartNames[i]) } }));
    }
    const int locked = static_cast<int> (d.locks.slots.size() + d.locks.knobs.size());
    count.setVisible (locked > 0);
    unlock.setVisible (locked > 0);
    count.setText (tr (Text::dice_locked_count, { { "n", juce::String (locked) } }), juce::dontSendNotification);

    // Not while the person types in the field.
    if (! seed.hasKeyboardFocus (true))
        seed.setText (dice.seedText(), false);
    seed.setColour (juce::TextEditor::outlineColourId, dice.seedInvalid() ? col::error() : col::line());
    seed.setColour (juce::TextEditor::textColourId, dice.seedInvalid() ? col::error() : col::text());
    seed.applyColourToAllText (dice.seedInvalid() ? col::error() : col::text());
    seed.repaint();
    copy.setEnabled (dice.copyCode().isNotEmpty());
    previous.setEnabled (dice.canPrevious());
    next.setEnabled (dice.canNext());

    const bool kept = dice.kept();
    keep.setEnabled (kept || dice.canKeep());
    keep.setButtonText (tr (kept ? Text::dice_kept : Text::dice_keep));
    keep.setTooltip (tr (kept ? Text::dice_kept_tooltip : Text::dice_keep_tooltip));
    keep.setToggleState (kept, juce::dontSendNotification);
}

void DicePanel::resized()
{
    if (layout == Layout::Column)
    {
        auto r = getLocalBounds().reduced (8, 6);
        auto line = [&r] (int h, int gap = 6)
        {
            auto a = r.removeFromTop (h);
            r.removeFromTop (gap);
            return a;
        };
        auto top = line (26, 10);
        help.setBounds (top.removeFromRight (28));
        top.removeFromRight (8);
        typeLabel.setBounds (top.removeFromLeft (84));
        type.setBounds (top);
        auto block = [&] (juce::Button& b, juce::Label& l, juce::Slider& s)
        {
            b.setBounds (line (28, 2));
            l.setBounds (line (16, 0));
            s.setBounds (line (22, 8));
        };
        block (rollNew, newLabel, newStrength);
        block (mutate, mutateLabel, mutateStrength);
        auto locks = line (24);
        unlock.setBounds (locks.removeFromRight (100));
        locks.removeFromRight (8);
        count.setBounds (locks);
        auto s = line (26);
        seedLabel.setBounds (s.removeFromLeft (40));
        copy.setBounds (s.removeFromRight (80));
        s.removeFromRight (6);
        seed.setBounds (s);
        auto h = line (26);
        const int half = (h.getWidth() - 6) / 2;
        previous.setBounds (h.removeFromLeft (half));
        next.setBounds (h.removeFromRight (half));
        keep.setBounds (line (26));
        return;
    }

    auto r = getLocalBounds();
    auto one = r.removeFromTop (24);
    r.removeFromTop (4);
    auto two = r.removeFromTop (24);
    auto take = [] (juce::Rectangle<int>& row, juce::Component& c, int w, int gap = 6)
    {
        c.setBounds (row.removeFromLeft (w));
        row.removeFromLeft (gap);
    };
    auto textW = [] (const juce::String& t, float size)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (uiFont (size), t, 0.0f, 0.0f);
        return juce::roundToInt (std::ceil (ga.getBoundingBox (0, -1, true).getWidth()));
    };
    // What the two buttons and the fixed parts leave goes to the two sliders.
    const int labelW = 66, typeW = juce::jmax (88, textW (type.getText(), 14.0f) + 40), newW = textW (rollNew.getButtonText(), 13.0f) + 24, mutateW = textW (mutate.getButtonText(), 13.0f) + 24;
    const int keepW = keep.isVisible() ? 80 : 0;
    const int fixed = typeW + newW + mutateW + 2 * labelW + 2 * 28 + 24 + keepW + 10 * 6;
    const int sliderW = juce::jlimit (50, 160, (one.getWidth() - fixed) / 2);
    take (one, type, typeW);
    take (one, rollNew, newW);
    take (one, newLabel, labelW, 0);
    take (one, newStrength, sliderW, 12);
    take (one, mutate, mutateW);
    take (one, mutateLabel, labelW, 0);
    take (one, mutateStrength, sliderW, 12);
    help.setBounds (one.removeFromRight (24));
    one.removeFromRight (6);
    take (one, previous, 28, 4);
    take (one, next, 28);
    if (keep.isVisible())
        take (one, keep, keepW);

    take (two, keepLabel, textW (keepLabel.getText(), 12.0f) + 8, 2);
    for (auto& b : parts)
        take (two, b, textW (b.getButtonText(), 13.0f) + 16, 4);
    two.removeFromLeft (6);
    copy.setBounds (two.removeFromRight (textW (copy.getButtonText(), 13.0f) + 20));
    two.removeFromRight (4);
    seed.setBounds (two.removeFromRight (86));
    two.removeFromRight (8);
    unlock.setBounds (two.removeFromRight (textW (unlock.getButtonText(), 13.0f) + 16));
    two.removeFromRight (2);
    count.setBounds (two);
}
}
