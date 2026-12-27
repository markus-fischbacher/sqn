// The preset browser (docs/SPEC-presetverwaltung-v0.1.md sections 5 to 8): a layer over the whole editor, the same in the
// simple and the expert view. It shows the list of the PresetService, asks the questions of section 7 and sends every file
// job to the service's thread. Texts from preset files are drawn as plain text only.
#pragma once
#include <functional>
#include <memory>

#include "PluginProcessor.h"
#include "Ui.h"

namespace ui
{
// "Previous" (-1) and "next" (+1) beside the preset name in the header: a drawn triangle, so it fits the narrow room.
class ArrowButton : public juce::Button
{
public:
    explicit ArrowButton (int direction) : juce::Button ({}), step (direction) {}
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    int step;
};

class PresetBrowser : public juce::Component, private juce::ListBoxModel, private juce::Timer
{
public:
    struct Actions
    {
        std::function<void()> close;
        std::function<void()> flush;  // formulas typed a moment ago go into the document first
        std::function<void (const sqn::PresetEntry&)> load;
        std::function<void()> initialise;
        std::function<void()> more;     // the "More" menu
        std::function<void()> help;     // the help page of the presets
        std::function<void (const sqn::Diagnostic&)> showHelp;
        std::function<void()> changed;  // the list or the origin changed: the header follows
    };
    // `filter` belongs to the editor: search and filters stay until the plug-in window closes, and the arrows use them too.
    PresetBrowser (SqnProcessor&, sqn::PresetFilter& filter, Actions);
    ~PresetBrowser() override;

    void refresh();  // the document or the list may have changed
    void retext();
    void say (const juce::String&);

    // The actions of section 7. rename and remove work on the target: the selected own preset.
    void save();
    void saveAs();
    void rename();
    void remove();
    const sqn::PresetEntry* target() const;  // the selected preset, else the loaded one; null if neither is in the list
    bool targetIsOwn() const;
    void openFolder();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override;

    // ---- tests (and the gallery)
    juce::TextEditor& searchField() { return search; }
    juce::ListBox& listBox() { return list; }
    int rowCount() const { return rows.size(); }
    const sqn::PresetList* shownList() const { return shown.get(); }
    juce::String rowText (int) const;
    const sqn::PresetEntry* rowPreset (int) const;  // null for a header or a note
    int findRow (const juce::String& name) const;   // a preset row with this name, -1
    void activate (int row) { returnKeyPressed (row); }
    juce::Button& categoryButton (int i) { return *categories[i]; }  // 0 = all, then the categories of tags.h
    juce::Button& originButton (int i) { return *origins[i]; }       // all, factory, own
    juce::Button& favouritesButton() { return favouritesOnly; }
    juce::Button& favouriteButton() { return favourite; }
    juce::Button& aiButton() { return aiOnly; }  // "by AI"
    juce::Button& footerButton (const juce::String& id);             // "init", "save", "saveAs", "back", "a", "b", "copy", "more"
    juce::Button& closeButton() { return close; }
    juce::Button& tagsButton() { return tags; }
    void toggleTag (const std::string& id);
    juce::String detailText() const { return details.getText(); }
    juce::String messageText() const { return message.getText(); }
    std::function<void (const juce::File&)> revealFolder;  // default: shows the folder in Finder / Explorer

    class Sheet;
    Sheet& sheet() { return *dialog; }

private:
    struct Row
    {
        enum class Kind { Preset, Header, Note };
        Kind kind = Kind::Preset;
        const sqn::PresetEntry* preset = nullptr;
        juce::String text;
        std::optional<sqn::Diagnostic> diag;
    };

    int getNumRows() override { return rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override;
    void selectedRowsChanged (int) override;
    juce::String getNameForRow (int row) override;
    juce::String getTooltipForRow (int row) override;
    void timerCallback() override;

    void loadSoon();
    juce::String placesText (const sqn::PresetEntry&) const;
    void rebuild();
    void showDetails();
    void updateButtons();
    void applyTheme();
    void setFavourite (const std::string& key, bool on);
    void runSave (bool confirmed, sqn::Document, std::shared_ptr<const sqn::Document> ticket);
    void submitSaveAs (sqn::Document, const std::string& replaceKey, std::shared_ptr<const sqn::Document> ticket);

    SqnProcessor& proc;
    sqn::PresetFilter& filter;
    Actions actions;
    std::shared_ptr<const sqn::PresetList> shown;  // keeps the entries of `rows` alive
    juce::Array<Row> rows;
    std::string selectedKey, loadedKey;
    int ticks = 0;
    int moves = 0;  // counts key moves and loads: only the last of a quick row of keys loads

    juce::Label title, categoryLabel, message;
    juce::TextEditor search, details;
    juce::TextButton favouritesOnly, help, close, tags, aiOnly, favourite;
    juce::OwnedArray<juce::TextButton> origins, categories;
    struct List : juce::ListBox
    {
        std::function<void()> onKeyMove;  // a key, not the mouse or the program, chose another row
        bool keyPressed (const juce::KeyPress& k) override
        {
            const int before = getSelectedRow();
            const bool used = juce::ListBox::keyPressed (k);
            if (getSelectedRow() != before)
                onKeyMove();
            return used;
        }
    };
    List list;
    juce::TextButton init, saveButton, saveAsButton, back, aButton, bButton, copyButton, more;
    std::unique_ptr<Sheet> dialog;

    JUCE_DECLARE_NON_COPYABLE (PresetBrowser)
};

// The one dialog of the browser: "save as", "rename" and the questions before something is overwritten or deleted.
class PresetBrowser::Sheet : public juce::Component
{
public:
    Sheet();
    void openForm (const juce::String& heading, const juce::String& nameText, const sqn::Document* all /* null: rename, only the name */);
    void openQuestion (const juce::String& heading, const juce::String& question);
    // Up to three answers, left to right; the last one is what Esc does (it only closes).
    struct Answer
    {
        juce::String text;
        std::function<void()> run;
    };
    void setAnswers (std::vector<Answer>);
    void say (const juce::String& t) { note.setText (t, juce::dontSendNotification); }
    void dismiss();

    bool isForm() const { return form; }
    juce::TextEditor& nameField() { return name; }
    juce::TextEditor& authorField() { return author; }
    juce::TextEditor& descriptionField() { return description; }
    juce::ComboBox& categoryBox() { return category; }  // id 1 = none, then 2 + index in tags.h
    juce::TextButton& tagBox (int i) { return *tagBoxes[i]; }
    juce::Button& answerButton (int i) { return *buttons[i]; }
    int answerCount() const { return static_cast<int> (answers.size()); }
    juce::String questionText() const { return question.getText(); }
    juce::String noteText() const { return note.getText(); }
    // The document with what the form says (the tags the form does not offer stay).
    sqn::Document formDocument (sqn::Document) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override { applyTheme(); }
    void mouseDown (const juce::MouseEvent&) override {}  // modal: a click beside the card does nothing

private:
    void applyTheme();
    bool form = false, full = false;
    juce::Rectangle<int> card;
    juce::Label title, question, note, nameLabel, categoryLabel, tagsLabel, authorLabel, descriptionLabel;
    juce::TextEditor name, author, description;
    juce::ComboBox category;
    juce::OwnedArray<juce::TextButton> tagBoxes;
    juce::OwnedArray<juce::TextButton> buttons;
    std::vector<Answer> answers;
};
}
