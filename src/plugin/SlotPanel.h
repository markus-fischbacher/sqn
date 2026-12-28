// The slot list: one row per slot, in slot order, top to bottom. Every edit is a Session command (through the processor).
#pragma once
#include "DicePanel.h"
#include "PluginProcessor.h"
#include "CurveView.h"
#include "NoWheelComboBox.h"
#include "Ui.h"
#include <map>
#include <vector>

namespace ui
{
class FormulaAssist;

// Name of a role in the UI language ("Osc", "Pitch", ..., "Note-Index" / "Notenindex").
juce::String roleDisplayName (sqn::Role);

// Formula field. Cmd/Ctrl+Z and Shift+Cmd+Z (Ctrl+Y) go to the patch history, not to the field's own undo.
// Errors are marked by a red underline on the character range (overlay, the text itself is not touched).
class FormulaEditor : public juce::TextEditor
{
public:
    FormulaEditor();
    std::function<bool (const juce::KeyPress&)> onShortcut;
    // Formula help (FormulaAssist.h): the owner sets these; the field only reports what happens in it.
    FormulaAssist* assist = nullptr;
    struct SlotInfo { sqn::Role role = sqn::Role::Osc; int index = 0; };  // index: 0-based position of the slot
    std::function<SlotInfo()> slotInfo;
    std::function<void()> onTouched;  // a key reached the field: the text may change (the text-change callback itself comes one message later)
    void setErrorRange (juce::Range<int> r);
    juce::Range<int> errorMark() const { return errorRange; }  // tests: the characters the red underline runs under
    void applyTexts();
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;
    juce::String getTooltip() override;  // signature, one-liner and unit of the function, input or constant under the mouse
    // The mouse over a knob or macro id highlights its control (FormulaAssist::hoverParam). charIndex < 0: over nothing.
    void hoverAt (int charIndex);
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    int wordCharAt (juce::Point<int>) const;  // the character under a point on a word, else -1
    // What Cmd-click on that character goes to (k1, m1, s2, morph1, xy_x); nothing for functions and all other names.
    std::optional<sqn::Target> targetAt (int charIndex) const;
    void insertTextAtCaret (const juce::String&) override;  // typing, dead keys and paste all end up here
    // Replaces the characters [range) by `text` and puts the caret `caretFromEnd` characters before the end of the new text.
    void replaceRange (juce::Range<int> range, const juce::String& text, int caretFromEnd);
    void mouseDown (const juce::MouseEvent&) override;  // Cmd/Ctrl-click on a name opens its help page
    // The right-click menu (also Shift+F10, at the caret): cut, copy, paste, delete, select all, undo of the field's typing, and
    // what the owner adds for the place `at` (a character index; -1: the click was on no number).
    std::function<void (juce::PopupMenu&, int at)> extendMenu;
    std::function<void (int itemId, int at)> menuAction;
    static constexpr int kTurnItem = 900001;  // ids of the owner's items start here, far from JUCE's own
    juce::PopupMenu buildMenu (int at);
    // How the keyboard's menu is put on the screen; tests replace it, so that no window opens.
    std::function<void (FormulaEditor&, juce::PopupMenu, juce::Rectangle<int>)> showKeyMenu;
    int numberCharAt (juce::Point<int> where) const;  // the character index of the number under that point, -1 = none
    void performPopupMenuAction (int itemId) override;
    void addPopupMenuItems (juce::PopupMenu&, const juce::MouseEvent*) override;
    void mouseUp (const juce::MouseEvent&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    juce::Colour syntaxColourAt (int charIndex) const;
    juce::String hoverTextAt (int charIndex) const;  // what the tooltip shows over that character (empty: not a name of the language)
    bool commandClickAt (int charIndex);             // the Cmd/Ctrl-click on a name: opens its help page, false when there is none  // tests: the colour the overlay draws a character in
    void lookAndFeelChanged() override;

private:
    void applyTheme();
    void updateAssist();
    struct Overlay : juce::Component
    {
        explicit Overlay (FormulaEditor& e) : owner (e) { setInterceptsMouseClicks (false, false); }
        void paint (juce::Graphics&) override;
        FormulaEditor& owner;
    } overlay { *this };
    juce::Range<int> errorRange;
    int menuAt = -1;  // the place the open menu belongs to
};

// The status of a slot as a small mark (SPEC-oberflaeche section 3): green dot with a check (fine), yellow triangle with ! (warning,
// the sound plays), red dot with a cross (error, the last valid sound plays on), a dim ring while a typed formula is still being checked.
// The colour is never the only sign: the shape and the glyph differ too. Click: the message (the owner shows it in the status line).
class StatusDot : public juce::Button
{
public:
    enum class State { Ok, Warn, Error, Pending };
    StatusDot() : juce::Button ({}) {}
    void setState (State s) { if (s != state_) { state_ = s; repaint(); } }
    State state() const { return state_; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    static void paintMark (juce::Graphics&, juce::Rectangle<float> area, State, bool lit);  // the mark alone (the canvas draws it in its nodes)

private:
    State state_ = State::Ok;
};

// The on/off switch of a slot (bypass): a power symbol, bright ring and bar while the slot is on, dim while it is off. The state is
// also in the shape (a closed ring with a bar vs. a ring broken open with a gap), not only in the colour.
class PowerButton : public juce::Button
{
public:
    PowerButton() : juce::Button ({}) { setClickingTogglesState (false); }
    void setOn (bool on) { if (on != on_) { on_ = on; repaint(); } }
    bool isOn() const { return on_; }
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    bool on_ = true;
};

// The legend under the formula of a slot: the inputs the formula may read and what its value means in the slot's role. The content comes
// from the reference catalog (core/reference/functions.json), the owner only picks and fills it. A click on an input name inserts it.
class SlotLegend : public juce::Component
{
public:
    struct Entry
    {
        enum class Kind { Heading, Input, Output, Paragraph };  // Output: the role's output, with `unit` (unit and range) as its first line
        Kind kind = Kind::Input;
        juce::String name;    // the first column (Input, Output)
        juce::String insert;  // what a click writes into the formula, empty = not clickable
        juce::String text;
        juce::String unit;    // shown dim behind the text, may be empty
        bool operator== (const Entry&) const = default;
    };
    std::function<void (const juce::String&)> onInsert;
    void setEntries (std::vector<Entry>);
    int heightFor (int width) const;  // the height the content needs at this width
    int entryCount() const { return static_cast<int> (entries.size()); }
    const std::vector<Entry>& content() const { return entries; }
    bool clickName (const juce::String& insertText);  // tests: the click on the name that inserts `insertText`
    void resized() override { relayout(); }
    void paint (juce::Graphics&) override;
    void lookAndFeelChanged() override { relayout(); repaint(); }
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    struct Line
    {
        juce::Rectangle<float> nameBox, textBox;
        juce::TextLayout layout;
        int entry = 0;
    };
    float layoutLines (int width, std::vector<Line>* out) const;
    void relayout();
    int hitEntry (juce::Point<int>) const;
    std::vector<Entry> entries;
    std::vector<Line> lines;
};

class SlotRow : public juce::Component, private juce::Timer
{
public:
    // showStatus: the message behind the status mark and the diagnostic it belongs to (null for messages without a help page).
    using ShowStatus = std::function<void (const juce::String&, const sqn::Diagnostic*)>;
    SlotRow (SqnProcessor&, sqn::curves::CurveSource&, sqn::SlotId, std::function<void (const sqn::CommandResult&)> reportError,
             std::function<void (const sqn::Diagnostic&)> showHelp, std::function<bool (const juce::KeyPress&)> shortcut, ShowStatus showStatus);
    ~SlotRow() override { flush(); }

    sqn::SlotId id() const { return id_; }
    void refresh();  // from the document and the compile status
    void retext();   // the language changed
    void flush();    // commit a formula edit that is still waiting for its pause
    // "Turn number into a knob" at a character of the formula field: the menu entry, and what choosing it does.
    void addNumberItems (juce::PopupMenu&, int at);
    void turnNumberIntoKnob (int at);
    bool commitPending() const { return pending; }  // tests
    FormulaEditor& formulaField() { return formula; }
    juce::String errorText() const { return errorLabel.getText(); }
    juce::String updateText() const { return updateLabel.isVisible() ? updateLabel.getText() : juce::String(); }  // tests
    juce::Button& updateButtonForTest() { return update; }
    static constexpr int kUpdateHeight = 28;  // the extra line while the library has a newer version of a used block
    std::string helpFile() const { return hasError ? sqn::helpPageFile (shownError) : std::string(); }  // tests: the page behind the "Hilfe" button
    bool helpVisible() const { return help.isVisible(); }
    StatusDot& statusDot() { return dot; }  // tests
    LockButton& lockButton() { return lock; }  // tests
    PowerButton& powerButton() { return power; }  // tests
    bool shownDimmed() const { return formula.getAlpha() < 1.0f; }  // tests: the slot is switched off, the row is drawn dimmed
    CurveView& curveView() { return curves; }
    juce::ComboBox& pitchBox() { return pitch; }  // tests: the pitch source of an Osc slot
    void resized() override;
    void paint (juce::Graphics&) override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kBlockHeight = 120;  // formula (left) and curve (right)
    static constexpr int kCurveMinWidth = 150;
    static constexpr int kCurveMaxWidth = 460;
    static constexpr int kHeight = 100 + kBlockHeight;  // top row, formula and curve block, options, message (without the legend)
    // Width of the curve for a row content width (row width minus the 16 points of padding).
    static int curveWidthFor (int contentWidth);
    // kHeight plus the legend when it is shown (it needs the width to wrap its lines).
    int preferredHeight (int width) const;
    void setCompact() { compactRow = true; resized(); }  // the canvas's popup: a lower formula and curve, no empty line of options. Once, for good.
    bool legendShown() const { return legendOn; }
    void setLegendShown (bool on);  // from the owner: the default or the choice made earlier in this session
    std::function<void (sqn::SlotId, bool)> onLegendToggled;  // the person clicked the toggle (the owner remembers it and lays out again)
    juce::Button& legendButton() { return legendToggle; }
    SlotLegend& legend() { return legendView; }
    // SPEC-oberflaeche section 3: a valid formula sounds 400 ms after the last key, an error is shown only 800 ms after it
    // (a red message while typing scares beginners; until then there is only a neutral outline).
    static constexpr int kCommitPauseMs = 400, kErrorDelayMs = 800;
    bool errorHeldBack() const { return heldBack; }  // tests

private:
    void applyTheme();
    void applyTexts();
    void timerCallback() override { flush(); }
    void run (const sqn::Command&);
    void updateLegend();
    void updateBlockHint();
    void updateBlock();
    bool compactRow = false;
    int blockHeight() const { return compactRow ? 76 : kBlockHeight; }
    int optionsHeight() const { return compactRow && ! pitch.isVisible() && ! oversample.isVisible() ? 0 : 28; }  // with the gap under it

    SqnProcessor& proc;
    sqn::SlotId id_;
    std::function<void (const sqn::CommandResult&)> reportError;
    std::function<void (const sqn::Diagnostic&)> showHelp;
    ShowStatus showStatus;
    bool refreshing = false, pending = false, heldBack = false;
    uint64_t shownPatch = 0;  // Session::patchRevision() the two text fields belong to
    uint64_t menuPatch = 0;  // the sound the open number menu speaks about
    bool otherSound() const;  // the sound was replaced since then: what the fields hold is not for it
    double typedAt = -1.0e9;  // millisecond counter of the last key
    struct Reveal : juce::Timer
    {
        std::function<void()> onTime;
        void timerCallback() override { stopTimer(); onTime(); }
    } reveal;  // shows a held-back error once the delay is over
    sqn::Diagnostic shownError;
    bool hasError = false;
    bool warned = false;         // the line under the slot shows a warning (SQN-P044), with its help page
    std::string newerBlock;      // id of the block the library has a newer version of, "" = none
    juce::Label updateLabel;
    juce::TextButton update;

    juce::Label index;
    StatusDot dot;
    PowerButton power;
    NoWheelComboBox role, pitch, oversample;
    juce::TextEditor name;
    juce::TextButton legendToggle;
    LockButton lock;  // the dice leave this slot alone (SPEC-wuerfel section 7)
    SlotLegend legendView;
    bool legendOn = false;
    juce::TextButton up { juce::CharPointer_UTF8 ("\xe2\x96\xb2") }, down { juce::CharPointer_UTF8 ("\xe2\x96\xbc") },
        remove { juce::CharPointer_UTF8 ("\xe2\x9c\x95") }, help;
    FormulaEditor formula;
    CurveView curves;
    juce::ToggleButton adaa;
    juce::Label pitchLabel, osLabel, errorLabel;
};

// The fixed row under the slot list: "add slot" and "library", always in sight. It belongs to the list, the editor places it.
class SlotBar : public juce::Component
{
public:
    static constexpr int kHeight = 36;
    juce::TextButton add, library;
    SlotBar()
    {
        addAndMakeVisible (add);
        addAndMakeVisible (library);
    }
    void resized() override
    {
        add.setBounds (8, 4, 180, 28);
        library.setBounds (add.getRight() + 8, 4, 180, 28);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (col::line());
        g.fillRect (0, 0, getWidth(), 1);
    }
};

class SlotList : public juce::Component
{
public:
    SlotList (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError, std::function<void (const sqn::Diagnostic&)> showHelp,
              std::function<bool (const juce::KeyPress&)> shortcut, SlotRow::ShowStatus showStatus);
    void refresh();
    void retext();  // the language changed
    void flush();
    void setAssist (FormulaAssist*);  // formula help for every field (the editor owns it)
    int rowCount() const { return rows.size(); }
    // A row for the same slot outside the list (the canvas shows it at the node). The list knows it: flush() and the held-back errors count for it too.
    std::unique_ptr<SlotRow> makeGuest (sqn::SlotId);
    SlotRow* guestRow() const { return guest.getComponent(); }  // null = none
    bool anyErrorHeldBack() const { if (guest != nullptr && guest->errorHeldBack()) return true; for (auto* r : rows) if (r->errorHeldBack()) return true; return false; }
    SlotRow* row (int i) { return rows[i]; }
    sqn::curves::CurveSource& curves() { return curveSource; }
    static sqn::SlotDoc newSlot (const sqn::Document&);  // what "+ Slot" adds (the canvas menu uses the same)
    void resized() override;
    int preferredHeight() const;            // at the current width
    int preferredHeight (int width) const;  // at this width (the legends wrap)
    std::function<void()> onHeightChanged;  // a legend was shown or hidden: the owner resizes the list
    std::function<void()> onLibrary;        // the "Bibliothek" button beside "add slot"
    std::function<void()> onSlotAdded;      // "add slot" added one: the owner brings it into view
    SlotBar& bar() { return buttons; }
    juce::Button& libraryButton() { return buttons.library; }
    juce::Button& addButton() { return buttons.add; }
    void setLegendDefault (bool on);        // "always show legends" (gear menu): every slot follows it again
    bool legendDefault() const { return legendsDefault; }

private:
    void applyTexts();
    bool legendFor (sqn::SlotId) const;
    bool legendsDefault = false;
    std::map<sqn::SlotId, bool> legendChoice;  // what the person chose per slot in this session (overrides the default)
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    std::function<void (const sqn::Diagnostic&)> showHelp;
    std::function<bool (const juce::KeyPress&)> shortcut;
    SlotRow::ShowStatus showStatus;
    FormulaAssist* assist = nullptr;
    sqn::curves::CurveSource curveSource;  // compiled once for all curves of the list
    juce::OwnedArray<SlotRow> rows;
    juce::Component::SafePointer<SlotRow> guest;
    SlotBar buttons;
};
}
