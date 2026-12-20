// In-editor help viewer: an overlay child of the editor (never a separate window, so a host cannot hide it behind its plugin
// window). Draws the Markdown read by sqn::md (headings, paragraphs, lists, code, tables, bold/italic, links). Internal links
// open the target page in the same panel; external links are shown as text only (no network, no browser).
#pragma once
#include <functional>

#include "Ui.h"
#include "sqn/markdown.h"

namespace ui
{
class HelpBody;

class HelpPanel : public juce::Component
{
public:
    // load: Markdown of the embedded help page `file` in the UI language, or false if there is none.
    using Loader = std::function<bool (const std::string& file, std::string& markdown)>;
    HelpPanel (Loader load, std::function<void()> onClose);
    ~HelpPanel() override;

    bool open (const std::string& file);  // navigate (adds to the history); false = no such page, nothing changes
    void followLink (const std::string& target);  // a link target as written in the page
    void goBack();
    void goForward();
    bool canGoBack() const { return pos > 0; }
    bool canGoForward() const { return pos + 1 < (int) history.size(); }
    const std::string& currentFile() const { return history.empty() ? empty : history[(size_t) pos]; }
    juce::String titleText() const { return titleLabel.getText(); }
    int warningCount() const { return (int) doc.warnings.size(); }
    juce::Rectangle<int> cardBounds() const { return card; }
    int linkCount() const;  // clickable link areas on the current page (tests)
    bool clickFirstLink();  // follows the first link as a click would (tests)
    void close() { if (onClose) onClose(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void mouseDown (const juce::MouseEvent&) override;  // outside the card: close

private:
    void show (const std::string& file, const std::string& markdown);
    void updateButtons();

    Loader load;
    std::function<void()> onClose;
    std::vector<std::string> history;
    int pos = -1;
    const std::string empty;
    sqn::md::Document doc;
    juce::Rectangle<int> card;
    juce::Label titleLabel;
    juce::TextButton backButton, forwardButton, closeButton;
    juce::Viewport viewport;
    std::unique_ptr<HelpBody> body;
};
}
