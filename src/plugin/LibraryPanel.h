// The library (SPEC-bausteine sections 6, 7 and 10, SPEC-presetverwaltung section 2): one list of blocks and whole sounds, by
// category and filtered by the role of the chosen slot. An overlay child of the editor over the slot column (the left side,
// PLAN.md), never a window of its own. Every change goes through a Session command (one undo step); "Anhören" plays in the
// processor's second engine and changes nothing.
#pragma once
#include <functional>

#include "PluginProcessor.h"
#include "Ui.h"
#include "sqn/sounds.h"

namespace ui
{
// The help page of a block, made from its definition (one source: the block file).
juce::String blockFormulaMarkdown (const sqn::BlockDef&);  // formula, version and author: below a written page
juce::String blockHelpMarkdown (const sqn::BlockDef&, sqn::Lang);
// Name of a library category in the UI language.
juce::String categoryName (sqn::BlockCategory);

class LibraryPanel : public juce::Component, private juce::Timer
{
public:
    struct Actions
    {
        std::function<void()> close;
        std::function<void()> flush;  // formulas typed a moment ago go into the document first
        std::function<void (const juce::String&)> message;
        std::function<void (const juce::String&, const sqn::Diagnostic*)> statusMessage;
        std::function<void (const sqn::Diagnostic&)> showHelp;
        std::function<bool (const std::string&)> openPage;  // a help page of the plugin (block or whole sound)
        // A block went into this slot, or (0) a whole sound was loaded: the editor closes the library and shows `message`.
        std::function<void (sqn::SlotId, const juce::String& message)> done;
    };
    LibraryPanel (SqnProcessor&, Actions);
    ~LibraryPanel() override;

    void setTarget (sqn::SlotId);  // the slot a block goes into (and whose role greys out the others)
    void refresh();                // the document, the library or the language may have changed
    void retext();

    // ---- tests (and nothing else)
    struct RowInfo
    {
        enum class Kind { Header, Block, Sound, Note };
        Kind kind = Kind::Header;
        std::string id;
        juce::String name, detail, reason;  // reason: why the row is greyed ("" = it can be used)
        std::string help;                   // the help page of a block or sound ("" = none)
    };
    int rowCount() const;
    RowInfo rowInfo (int) const;
    int findRow (const std::string& id) const;  // -1 if not shown
    juce::Button* useButton (int row);          // "Einsetzen" / "Laden"; null for headers and notes
    juce::Button* listenButton (int row);
    juce::Button* helpButton (int row);         // "?"; null where there is no page
    bool clickRow (int row);                    // a click on the row itself
    juce::Rectangle<int> rowBounds (int row) const;
    juce::ComboBox& targetBox() { return target; }
    juce::ComboBox& categoryBox() { return category; }
    juce::Viewport& listViewport() { return viewport; }
    juce::Button& closeButton() { return close; }
    juce::Button& folderButton() { return folder; }
    bool confirmShown() const { return confirm.isVisible(); }
    juce::String confirmText() const { return confirm.question.getText(); }
    juce::Button& confirmYes() { return confirm.yes; }
    juce::Button& confirmNo() { return confirm.no; }
    juce::String messageText() const { return message.getText(); }
    const std::string& listeningId() const { return listening; }  // "" = nothing plays
    std::function<void (const juce::File&)> openFolder;           // default: shows the folder in Finder / Explorer

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override;

private:
    class Row;
    struct Confirm : juce::Component
    {
        juce::Label question;
        juce::TextButton yes, no;
        juce::Rectangle<int> card;
        std::string id;
        Confirm();
        void paint (juce::Graphics&) override;
        void resized() override;
    };
    void rebuild();
    void layoutRows();
    void updateRows();
    void use (const std::string& id, bool sound, bool updateVersions = false);
    void listen (const std::string& id, bool sound);
    void stopListening();
    void say (const juce::String&);
    void applyTheme();
    void timerCallback() override;
    juce::String rowKey (const std::string& id, bool sound) const { return juce::String (sound ? "s:" : "b:") + id; }

    SqnProcessor& proc;
    Actions actions;
    juce::Label title, targetLabel, message;
    juce::TextButton close, folder;
    juce::ComboBox target, category;
    juce::Viewport viewport;
    juce::Component list;
    juce::OwnedArray<Row> rows;
    Confirm confirm;
    sqn::SlotId targetSlot = 0;
    std::string listening;  // rowKey of what plays
    double listenUntil = 0.0;
};
}
