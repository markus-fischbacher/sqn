// Developer tools only (SQN_DEV_TOOLS=ON, never in CI artefacts or releases): a small window that always stays in front of the
// plugin. It shows the rows of the newest test protocol (docs/TESTPROTOKOLL-phase*.md), each with ok / nok and a note, and writes
// the results back into the Markdown file (tools/protocol/ProtocolFile.h). One window per process; closing only hides it.
#pragma once
#if defined(SQN_DEV_TOOLS)
#include <juce_gui_basics/juce_gui_basics.h>

#include <string>
#include <vector>

#include "ProtocolFile.h"

namespace ui::dev
{
class TestWindow : public juce::DocumentWindow, public juce::DeletedAtShutdown
{
public:
    // Opens the window (or brings the existing one to the front and reloads). docsDir = folder with the TESTPROTOKOLL files;
    // empty = <repo>/docs from the build definition.
    static TestWindow& show (const juce::File& docsDir = {});
    static TestWindow* instance();
    ~TestWindow() override;

    void closeButtonPressed() override { setVisible (false); }

    // What the buttons do; also used by the tests.
    int rowCount() const;                                   // test rows (headings not counted)
    const sqn::protocol::Row& row (int i) const;
    void setResult (int i, const juce::String& ok);         // "ok", "nok" or "" (clears), saved at once
    void setNote (int i, const juce::String& note);         // saved after a short pause, or at once with flush()
    void flush();                                           // saves pending changes now
    void reload();
    juce::File currentFile() const;
    juce::String statusText() const;

private:
    class Content;
    explicit TestWindow (const juce::File& docsDir);
    Content* content = nullptr;
};
}  // namespace ui::dev
#endif
