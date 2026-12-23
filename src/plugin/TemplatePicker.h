// The start choice (SPEC-oberflaeche section 3, "Vorlagen-Auswahl beim leeren Start"): shown over the editor when a new instance
// opens. The ten formula templates, some instruments, "Empty". Every choice sounds at once; the plug-in never starts silent.
// An overlay child of the editor (like the help), not a window of its own.
#pragma once
#include <functional>
#include <optional>

#include "Ui.h"
#include "sqn/ui_logic.h"

namespace ui
{
class TemplatePicker : public juce::Component
{
public:
    struct Choice
    {
        std::string id;      // file id of the template or factory preset
        bool instrument;     // false: formula template (or "empty")
        // Instruments and "empty": from the text table. The formula templates are whole sounds of the library too, their name
        // and sentence come from presets/templates/sounds.json (one source).
        std::optional<Text> name, desc;
    };
    static juce::String nameOf (const Choice&);
    static juce::String descOf (const Choice&);
    // choose: the document to load (one undoable step); keep: leave things as they are (the default sound).
    TemplatePicker (std::function<void (const sqn::Document&)> choose, std::function<void()> keep);

    static const std::vector<Choice>& choices();
    bool choose (int index);  // as a click on that button (tests); false if the index or the document is missing
    int choiceCount() const { return buttons.size(); }
    juce::TextButton* choiceButton (int i) { return buttons[i]; }
    juce::TextButton& keepButton() { return keepBtn; }
    juce::Rectangle<int> cardBounds() const { return card; }
    void retext();

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override { applyTheme(); }
    void mouseDown (const juce::MouseEvent&) override {}  // modal: a click beside the card does nothing

private:
    void applyTheme();
    std::function<void (const sqn::Document&)> chooseFn;
    std::function<void()> keepFn;
    juce::Rectangle<int> card;
    juce::Label title, subtitle, sectionFormulas, sectionInstruments;
    juce::OwnedArray<juce::TextButton> buttons;
    juce::TextButton keepBtn;
    int firstInstrument = 0, emptyIndex = 0;
};
}
