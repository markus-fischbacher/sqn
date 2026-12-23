// The dice in the editor (docs/SPEC-wuerfel-v0.1.md section 13): a tab of the expert view (a column) and a line of the simple
// view (two rows). It only shows the DiceController of the processor; nothing is kept here.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>

#include "DiceController.h"
#include "Ui.h"

class SqnProcessor;

namespace ui
{
// A padlock: open (free), closed (locked by the person), pale closed (locked along with something that is locked). The state
// is in the shape and in the colour.
class LockButton : public juce::Button
{
public:
    enum class State { Open, Locked, Along };
    LockButton() : juce::Button ({}) {}
    void setState (State s);
    State state() const { return state_; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    State state_ = State::Open;
};

// What the lock of a slot or of a pool knob (0-based) shows, and its tooltip (spec section 7).
void showSlotLock (LockButton&, const sqn::Document&, sqn::SlotId);
void showKnobLock (LockButton&, const sqn::Document&, int knob);

// The five parts of the simple view's locks (spec section 13, W15).
enum class DicePart { Pitch, Volume, Tone, Filter, Rhythm };
inline constexpr int kDiceParts = 5;

class DicePanel : public juce::Component
{
public:
    enum class Layout { Column, Rows };
    static constexpr int kColumnHeight = 340;
    static constexpr int kRowsHeight = 2 * 24 + 4;  // what the simple view gives its two rows

    DicePanel (SqnProcessor&, Layout, std::function<void()> showHelp);
    void refresh();
    void retext();
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }

    // ---- tests
    juce::ComboBox& typeBox() { return type; }
    juce::Button& newButton() { return rollNew; }
    juce::Button& mutateButton() { return mutate; }
    juce::Slider& strengthSlider (sqn::DiceMode m) { return m == sqn::DiceMode::New ? newStrength : mutateStrength; }
    juce::TextEditor& seedField() { return seed; }
    juce::Button& copyButton() { return copy; }
    juce::Button& previousButton() { return previous; }
    juce::Button& nextButton() { return next; }
    juce::Button& keepButton() { return keep; }
    juce::Button& helpButton() { return help; }
    juce::Button& partButton (DicePart p) { return parts[static_cast<size_t> (p)]; }
    juce::Button& unlockButton() { return unlock; }
    juce::String countText() const { return count.isVisible() ? count.getText() : juce::String(); }
    std::function<void (const juce::String&)> copyText;  // default: the system clipboard

private:
    void applyTheme();
    void commitSeed();
    std::vector<sqn::SlotId> slotsOf (DicePart) const;

    SqnProcessor& proc;
    Layout layout;
    juce::Label typeLabel, newLabel, mutateLabel, keepLabel, count, seedLabel;
    juce::ComboBox type;
    juce::TextButton rollNew, mutate, unlock, copy, previous, next, keep, help;
    juce::Slider newStrength, mutateStrength;
    std::array<juce::TextButton, kDiceParts> parts;
    juce::TextEditor seed;
};
}
