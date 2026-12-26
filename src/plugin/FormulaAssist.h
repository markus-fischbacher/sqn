// Help while typing a formula (SPEC-oberflaeche section 4, package 6): the completion popup, the argument hint, the shared state of
// all formula fields (which one was used last, F1 and Cmd-click to the help page) and the "Funktionen" panel.
// The popup and the hint are children of the editor window (never windows of their own), so the host cannot hide them and they are
// not cut off by the slot list. They never take the keyboard focus: every key still goes to the formula field, exactly as before.
// What is offered comes from sqn::completions / sqn::panelGroups (core/include/sqn/formula_assist.h, texts from functions.json).
#pragma once
#include "SlotPanel.h"
#include "Ui.h"
#include "sqn/formula_assist.h"

namespace ui
{
class CompletionPopup : public juce::Component
{
public:
    CompletionPopup();
    void setItems (std::vector<sqn::Completion>, int selected);
    int count() const { return static_cast<int> (items.size()); }
    int selected() const { return sel; }
    const sqn::Completion& item (int i) const { return items[static_cast<size_t> (i)]; }
    void select (int i);  // keeps the row in view
    int visibleRows() const { return juce::jmin (count(), kMaxRows); }
    int firstRow() const { return first; }
    std::function<void (int)> onPick;
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::Rectangle<int> rowBounds (int row) const;  // tests: in the popup's coordinates
    static constexpr int kRowHeight = 24, kMaxRows = 8, kNameWidth = 112;

private:
    int rowAt (juce::Point<int>) const;
    std::vector<sqn::Completion> items;
    int sel = 0, first = 0;
};

// The signature of the call the caret is in, the due argument in bold.
class HintBar : public juce::Component
{
public:
    HintBar();
    void setHint (const sqn::ArgumentHint&);
    juce::String sigText() const { return juce::String::fromUTF8 (hint.sig.c_str()); }
    juce::String argText() const;  // the highlighted argument, empty when none is due
    int preferredWidth() const;
    void paint (juce::Graphics&) override;
    static constexpr int kHeight = 24;

private:
    sqn::ArgumentHint hint;
};

class FormulaAssist : private juce::Timer
{
public:
    explicit FormulaAssist (juce::Component& host);
    ~FormulaAssist() override;

    // The field's text or caret changed (typing, mouse, undo): show, update or hide popup and hint.
    void update (FormulaEditor&);
    // Keys that belong to the help: Up/Down/Tab/Enter/Esc while the popup is open, F1 always. True = consumed.
    bool handleKey (FormulaEditor&, const juce::KeyPress&);
    void fieldFocusGained (FormulaEditor&);
    void fieldFocusLost (FormulaEditor&);
    bool openHelpFor (FormulaEditor&, const std::string& page);  // Cmd-click, F1

    void hide();
    void acceptSelected();
    bool insertFromPanel (const sqn::ReferenceInfo&);  // the "Funktionen" panel: at the caret of the active field
    // The field the panel inserts into: the last one that had the focus, else the first slot's.
    FormulaEditor* activeField() const;
    std::function<FormulaEditor*()> fallbackField;
    std::function<void()> onActiveChanged;               // the active field (or its role) may have changed
    std::function<bool (const std::string& file)> openHelpPage;  // "reference/clamp.md" or "block/<id>.md": false = no such page
    // The blocks that completion, argument hint, hover text and F1 know (asked each time: the library can be read again).
    std::function<const sqn::BlockLibrary*()> blocks;
    const sqn::BlockLibrary* blockLibrary() const { return blocks ? blocks() : nullptr; }
    // The patch, for the names of knobs and macros in completion and hover help (null: without them).
    std::function<const sqn::Document*()> document;
    const sqn::Document* documentNow() const { return document ? document() : nullptr; }
    // The knob or macro whose id the mouse is on in a formula; the owner highlights its control.
    std::function<void()> onHoverParam;
    void hoverParam (FormulaEditor&, std::optional<sqn::ParamRef>);
    std::optional<sqn::ParamRef> hoveredParam() const { return hoverField != nullptr ? hovered : std::nullopt; }

    // tests
    bool popupVisible() const { return popup.isVisible(); }
    CompletionPopup& completionPopup() { return popup; }
    bool hintVisible() const { return hintBar.isVisible(); }
    HintBar& hint() { return hintBar; }
    FormulaEditor* lastField() const { return active.getComponent(); }

private:
    void timerCallback() override;
    void place (juce::Component&, juce::Rectangle<int> caret, int width, int height);

    juce::Component& host;
    CompletionPopup popup;
    HintBar hintBar;
    juce::Component::SafePointer<FormulaEditor> active;
    juce::Component::SafePointer<FormulaEditor> hoverField;  // gone with its field: then nothing is hovered
    std::optional<sqn::ParamRef> hovered;
    std::string dismissedText;  // Esc closed the popup for this text; it reopens when the text changes
    bool dismissed = false;
    sqn::CompletionList list;
};

// The "Funktionen" tab: search field and the list of all functions, inputs and constants by group; entries that do not apply to the
// role of the active slot are greyed out with the reason. A click inserts at the caret of the active formula field.
class FunctionPanel : public juce::Component
{
public:
    explicit FunctionPanel (FormulaAssist&);
    ~FunctionPanel() override;
    void refresh();  // the role of the active slot, the language or the search changed
    void retext();
    void resized() override;
    void lookAndFeelChanged() override;

    juce::TextEditor& searchField() { return search; }
    struct RowInfo
    {
        bool header = false, enabled = true;
        juce::String title, detail;
        const sqn::ReferenceInfo* ref = nullptr;
    };
    int rowCount() const;
    RowInfo rowInfo (int i) const;
    bool clickRow (int i);  // as a mouse click would; false when the row is a header or greyed out
    juce::String tooltipForRow (int i) const;
    juce::Rectangle<int> rowBounds (int i) const;  // in the list's coordinates
    juce::Component& listComponent();
    juce::String roleLineText() const { return roleLine.getText(); }

private:
    class List;
    void rebuild();
    FormulaAssist& assist;
    juce::Label roleLine, emptyLabel;
    juce::TextEditor search;
    juce::Viewport view;
    std::unique_ptr<List> list;
    sqn::Role shownRole = sqn::Role::Osc;
    int shownIndex = -1;
    bool shownLangDe = true;
    juce::String shownQuery;
};
}
