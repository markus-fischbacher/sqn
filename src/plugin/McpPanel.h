// SPDX-License-Identifier: AGPL-3.0-only
// "KI-Zugriff" (SPEC-mcp section 7): the proposals of the AI with accept and reject, the page to set up a connection,
// and the activity log. A card at the right side of the editor, below the header: it opens only when the person opens
// it, never takes the keyboard by itself, and leaves the header (master, panic) free. Every text a client wrote is shown
// as plain text.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <map>
#include <set>

#include "McpHost.h"
#include "Ui.h"

namespace ui
{
// What the small button in the status line shows. Empty text: no button (access is off and nothing waits).
struct McpBadge
{
    juce::String text;
    bool lit = false;    // a request just now
    bool warn = false;   // something waits or is wrong
};
McpBadge mcpBadge (const McpState&);
inline constexpr long long kMcpConnectedMs = 60000, kMcpActiveMs = 1500;

class McpPanel : public juce::Component
{
public:
    enum class Page { Proposals, Setup, Log };

    McpPanel (McpHost&, std::function<void()> close, std::function<void()> help);
    ~McpPanel() override;
    void showPage (Page);
    Page page() const { return current; }
    void refresh();  // reads the state again and rebuilds what changed; the editor calls it a few times a second
    void retext();
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void lookAndFeelChanged() override { retext(); }
    static int widthFor (int editorWidth) { return juce::jlimit (380, 480, editorWidth * 46 / 100); }

    // The clipboard; the tests put their own in, they never touch the real one.
    std::function<void (const juce::String&)> copyText;

    // Milliseconds; the tests put their own in.
    std::function<double()> clockMs = [] { return juce::Time::getMillisecondCounterHiRes(); };
    // Accept does nothing for this long after a decision or a change of the list: the second click of a double click,
    // or a click on its way, must not decide what nobody has read.
    static constexpr double kQuietMs = 500.0;

    // For the tests: a part of the page by its component id (nullptr if it is not there), and all visible text.
    juce::Component* find (const juce::String& id);
    juce::String shownText() const;

private:
    class Body;
    void rebuild();
    juce::String signature (const McpState&) const;
    void buildProposals (const McpState&);
    void buildSetup (const McpState&);
    void buildLog (const McpState&);
    juce::String logText (const McpState&) const;
    void copy (const juce::String&);

    McpHost& host;
    std::function<void()> onClose, onHelp;
    Page current = Page::Proposals;
    McpState state;
    juce::String built, note;  // the signature of what is on screen; the answer to the last click
    bool tokenShown = false, askRenew = false, askConfirmOff = false;
    std::set<std::string> expanded, seen;  // shown in full now; has been
    juce::String listed;                    // ids and states on screen
    double quietUntil = 0.0;
    juce::Label title;
    juce::TextButton closeButton, helpButton, tabProposals, tabSetup, tabLog;
    juce::Viewport view;
    std::unique_ptr<Body> body;
};
}
