// SPDX-License-Identifier: AGPL-3.0-only
#if defined(SQN_DEV_TOOLS)
#include "TestWindow.h"

#include "Ui.h"

namespace ui::dev
{
namespace
{
TestWindow* gInstance = nullptr;
// A string in the binary that only a build with SQN_DEV_TOOLS contains: tools/check_dev_tools_absent.py (ctest sqn_dev_tools_guard)
// looks for it in the normal build.
const char* const kDevMarker = "SQN-DEV-TOOLS-MARKER";

juce::File repoDocs()
{
#if defined(SQN_DEV_REPO_DIR)
    return juce::File (juce::CharPointer_UTF8 (SQN_DEV_REPO_DIR)).getChildFile ("docs");
#else
    return {};
#endif
}

std::string toStd (const juce::String& s) { return s.toStdString(); }
juce::String fromStd (const std::string& s) { return juce::String::fromUTF8 (s.c_str(), int (s.size())); }
}  // namespace

class TestWindow::Content : public juce::Component,
                            public juce::ListBoxModel,
                            private juce::Timer
{
public:
    explicit Content (const juce::File& docsDir) : dir (docsDir)
    {
        setName (kDevMarker);
        addAndMakeVisible (fileBox);
        addAndMakeVisible (onlyOpen);
        addAndMakeVisible (reloadButton);
        addAndMakeVisible (statusLabel);
        addAndMakeVisible (list);
        onlyOpen.setButtonText (tr (Text::testwin_only_open));
        reloadButton.setButtonText (tr (Text::testwin_reload));
        statusLabel.setJustificationType (juce::Justification::centredLeft);
        list.setModel (this);
        list.setRowHeight (72);
        fileBox.onChange = [this] { flushNow(); loadSelected(); };
        onlyOpen.onClick = [this] { rebuildItems(); };
        reloadButton.onClick = [this] { flushNow(); loadSelected(); };
        refreshFiles();
        loadSelected();
        applyTheme();
        startTimer (1500);
        setSize (640, 520);
    }

    ~Content() override { flushNow(); list.setModel (nullptr); }

    // ---- model
    juce::File file() const { return current; }
    int testRowCount() const { return int (rows.size()); }
    const sqn::protocol::Row& testRow (int i) const { return rows[size_t (i)]; }
    juce::String status() const { return statusLabel.getText(); }

    void setDir (const juce::File& d)
    {
        if (d != juce::File() && d != dir)
        {
            flushNow();
            dir = d;
            refreshFiles();
            loadSelected();
        }
    }

    void setResult (int i, const juce::String& v)
    {
        if (i < 0 || i >= testRowCount() || !rows[size_t (i)].editable)
            return;
        rows[size_t (i)].result = toStd (v);
        dirty = true;
        flushNow();
        list.repaint();
        updateStatus();
    }

    void setNote (int i, const juce::String& v)
    {
        if (i < 0 || i >= testRowCount() || !rows[size_t (i)].editable)
            return;
        rows[size_t (i)].note = toStd (v);
        dirty = true;
        noteDueAt = juce::Time::getMillisecondCounterHiRes() + 800.0;
    }

    void flushNow()
    {
        if (!dirty || current == juce::File())
            return;
        std::vector<sqn::protocol::Edit> edits;
        for (size_t i = 0; i < rows.size(); ++i)
            if (rows[i].editable && (rows[i].result != base[i].result || rows[i].note != base[i].note))
                edits.push_back ({ rows[i].nr, rows[i].step, base[i].result, base[i].note, rows[i].result, rows[i].note });
        dirty = false;
        noteDueAt = 0.0;
        if (edits.empty())
            return;
        const auto rep = sqn::protocol::save (toStd (current.getFullPathName()), loadedText, edits);
        if (!rep.error.empty())
        {
            setStatus (tr (Text::testwin_error, { { "error", fromStd (rep.error) } }), true);
            dirty = true;
            return;
        }
        // The disk is the truth again: reload it (a conflicting row shows what is in the file now).
        loadSelected (false);
        if (!rep.conflicts.empty())
        {
            juce::StringArray nrs;
            for (auto& c : rep.conflicts)
                nrs.add (fromStd (c));
            setStatus (tr (Text::testwin_conflict, { { "nr", nrs.joinIntoString (", ") } }), true);
        }
        else if (!rep.missing.empty())
            setStatus (tr (Text::testwin_missing), true);
        else
            updateStatus();
    }

    void loadSelected (bool resetStatus = true)
    {
        current = selectedFile();
        rows.clear();
        base.clear();
        loadedText.clear();
        if (current == juce::File() || !sqn::protocol::readFile (toStd (current.getFullPathName()), loadedText))
        {
            current = juce::File();
            setStatus (tr (Text::testwin_no_file), true);
        }
        else
        {
            rows = sqn::protocol::parse (loadedText);
            base = rows;
            if (resetStatus)
                updateStatus();
        }
        dirty = false;
        rebuildItems();
    }

    // ---- layout and look
    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (28);
        reloadButton.setBounds (top.removeFromRight (90));
        top.removeFromRight (8);
        onlyOpen.setBounds (top.removeFromRight (130));
        top.removeFromRight (8);
        fileBox.setBounds (top);
        r.removeFromTop (6);
        statusLabel.setBounds (r.removeFromBottom (24));
        list.setBounds (r);
    }

    void paint (juce::Graphics& g) override { g.fillAll (ui::col::bg()); }

    void lookAndFeelChanged() override { applyTheme(); }

    void applyTheme()
    {
        statusLabel.setFont (ui::uiFont (13.0f));
        statusLabel.setColour (juce::Label::textColourId, statusIsError ? ui::col::warn() : ui::col::dim());
        list.setColour (juce::ListBox::backgroundColourId, ui::col::panel());
        list.setColour (juce::ListBox::outlineColourId, ui::col::line());
        list.setOutlineThickness (1);
        list.repaint();
        for (auto* c : rowComps)
            c->applyTheme();
    }

    // ---- ListBoxModel
    int getNumRows() override { return int (items.size()); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool) override
    {
        if (row < 0 || row >= int (items.size()) || items[size_t (row)] >= 0)
            return;
        g.setColour (ui::col::raised());
        g.fillRect (0, 0, w, h);
        g.setColour (ui::col::accent());
        g.setFont (ui::uiFont (14.0f, true));
        g.drawText (fromStd (headings[size_t (-items[size_t (row)] - 1)]), 10, 0, w - 20, h, juce::Justification::centredLeft, true);
    }

    juce::Component* refreshComponentForRow (int row, bool, juce::Component* existing) override
    {
        auto* rc = static_cast<RowComp*> (existing);
        if (row < 0 || row >= int (items.size()) || items[size_t (row)] < 0)
        {
            if (rc != nullptr)
                rowComps.removeFirstMatchingValue (rc);
            delete rc;
            return nullptr;
        }
        if (rc == nullptr)
        {
            rc = new RowComp (*this);
            rowComps.add (rc);
        }
        rc->show (items[size_t (row)]);
        return rc;
    }

    int getRowHeight (int) { return 72; }

private:
    class RowComp : public juce::Component
    {
    public:
        explicit RowComp (Content& o) : owner (o)
        {
            for (auto* b : { &ok, &nok })
            {
                addAndMakeVisible (*b);
                b->setClickingTogglesState (false);
            }
            ok.setButtonText ("ok");
            nok.setButtonText ("nok");
            ok.onClick = [this] { choose ("ok"); };
            nok.onClick = [this] { choose ("nok"); };
            addAndMakeVisible (nr);
            addAndMakeVisible (text);
            addAndMakeVisible (note);
            note.setMultiLine (false);
            note.setTextToShowWhenEmpty (tr (Text::testwin_note_hint), ui::col::dim());
            note.onTextChange = [this] { if (!loading) owner.setNote (index, note.getText()); };
            note.onReturnKey = [this] { owner.flushNow(); };
            note.onFocusLost = [this] { owner.flushNow(); };
            text.setJustificationType (juce::Justification::topLeft);
            text.setMinimumHorizontalScale (1.0f);
            applyTheme();
        }

        void show (int rowIndex)
        {
            index = rowIndex;
            const auto& r = owner.testRow (rowIndex);
            loading = true;
            nr.setText (fromStd (r.nr), juce::dontSendNotification);
            text.setText (fromStd (r.step) + "\n\xe2\x86\x92 " + fromStd (r.expected), juce::dontSendNotification);
            if (!note.hasKeyboardFocus (true))
                note.setText (fromStd (r.note), false);
            loading = false;
            for (auto* c : std::initializer_list<juce::Component*> { &ok, &nok, &note })
                c->setEnabled (r.editable);
            ok.setToggleState (r.result == "ok", juce::dontSendNotification);
            nok.setToggleState (r.result == "nok", juce::dontSendNotification);
            ok.setColour (juce::TextButton::buttonOnColourId, ui::col::good());
            nok.setColour (juce::TextButton::buttonOnColourId, ui::col::error());
            text.setTooltip (fromStd (r.step));
        }

        void applyTheme()
        {
            for (auto* l : { &nr, &text })
            {
                l->setFont (ui::uiFont (12.0f));
                l->setColour (juce::Label::textColourId, ui::col::text());
            }
            nr.setFont (ui::uiFont (13.0f, true));
            note.setFont (ui::uiFont (13.0f));
            note.applyFontToAllText (ui::uiFont (13.0f));
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (6, 4);
            nr.setBounds (r.removeFromLeft (44));
            auto right = r.removeFromRight (260);
            auto buttons = right.removeFromTop (28);
            ok.setBounds (buttons.removeFromLeft (60));
            buttons.removeFromLeft (6);
            nok.setBounds (buttons.removeFromLeft (60));
            right.removeFromTop (4);
            note.setBounds (right.removeFromTop (28));
            text.setBounds (r.reduced (4, 0));
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (ui::col::line());
            g.drawHorizontalLine (getHeight() - 1, 0.0f, float (getWidth()));
        }

    private:
        void choose (const char* v)
        {
            const auto& r = owner.testRow (index);
            owner.setResult (index, r.result == v ? juce::String() : juce::String (v));  // a second click clears
            ok.setToggleState (owner.testRow (index).result == "ok", juce::dontSendNotification);
            nok.setToggleState (owner.testRow (index).result == "nok", juce::dontSendNotification);
        }

        Content& owner;
        int index = 0;
        bool loading = false;
        juce::Label nr, text;
        juce::TextButton ok, nok;
        juce::TextEditor note;
    };

    void timerCallback() override
    {
        if (dirty && noteDueAt > 0.0 && juce::Time::getMillisecondCounterHiRes() >= noteDueAt)
            flushNow();
        // Somebody (Maxx in an editor, git) changed the file: take it over as long as nothing is pending.
        if (!dirty && current != juce::File())
        {
            std::string now;
            if (sqn::protocol::readFile (toStd (current.getFullPathName()), now) && now != loadedText)
                loadSelected();
        }
    }

    juce::File selectedFile() const
    {
        const int id = fileBox.getSelectedId();
        return id >= 1 && id <= files.size() ? files[id - 1] : juce::File();
    }

    void refreshFiles()
    {
        files.clear();
        fileBox.clear (juce::dontSendNotification);
        juce::Array<juce::File> found;
        if (dir.isDirectory())
            dir.findChildFiles (found, juce::File::findFiles, false, "TESTPROTOKOLL-phase*.md");
        std::vector<juce::File> sorted (found.begin(), found.end());
        // newest first: the highest phase number
        std::sort (sorted.begin(), sorted.end(), [] (const juce::File& a, const juce::File& b) {
            return a.getFileName().compareNatural (b.getFileName()) > 0;
        });
        int id = 1;
        for (auto& f : sorted)
        {
            files.add (f);
            fileBox.addItem (f.getFileName(), id++);
        }
        if (files.size() > 0)
            fileBox.setSelectedId (1, juce::dontSendNotification);
    }

    void rebuildItems()
    {
        items.clear();
        headings.clear();
        std::string last = "\x01";
        for (size_t i = 0; i < rows.size(); ++i)
        {
            if (onlyOpen.getToggleState() && !rows[i].result.empty())
                continue;
            if (rows[i].section != last)
            {
                last = rows[i].section;
                headings.push_back (last);
                items.push_back (-int (headings.size()));
            }
            items.push_back (int (i));
        }
        list.updateContent();
        list.repaint();
        updateStatus();
    }

    void updateStatus()
    {
        int done = 0;
        for (auto& r : rows)
            if (!r.result.empty())
                ++done;
        setStatus (tr (Text::testwin_progress, { { "done", juce::String (done) }, { "total", juce::String (int (rows.size())) } }), false);
    }

    void setStatus (const juce::String& s, bool error)
    {
        statusIsError = error;
        statusLabel.setText (s, juce::dontSendNotification);
        statusLabel.setColour (juce::Label::textColourId, error ? ui::col::warn() : ui::col::dim());
    }

    juce::File dir, current;
    juce::Array<juce::File> files;
    juce::ComboBox fileBox;
    juce::ToggleButton onlyOpen;
    juce::TextButton reloadButton;
    juce::Label statusLabel;
    juce::ListBox list { {}, nullptr };
    juce::Array<RowComp*> rowComps;
    std::vector<sqn::protocol::Row> rows, base;
    std::vector<int> items;  // >= 0: index into rows; < 0: -(heading index + 1)
    std::vector<std::string> headings;
    std::string loadedText;
    bool dirty = false, statusIsError = false;
    double noteDueAt = 0.0;
};

TestWindow::TestWindow (const juce::File& docsDir)
    : juce::DocumentWindow (tr (Text::testwin_title), ui::col::bg(), juce::DocumentWindow::closeButton | juce::DocumentWindow::minimiseButton)
{
    gInstance = this;
    setUsingNativeTitleBar (true);
    content = new Content (docsDir.isDirectory() ? docsDir : repoDocs());
    setContentOwned (content, true);
    setResizable (true, false);
    setResizeLimits (480, 320, 1200, 1600);
    setAlwaysOnTop (true);
    centreWithSize (getWidth(), getHeight());
}

TestWindow::~TestWindow()
{
    gInstance = nullptr;
}

TestWindow* TestWindow::instance() { return gInstance; }

TestWindow& TestWindow::show (const juce::File& docsDir)
{
    if (gInstance == nullptr)
        new TestWindow (docsDir);  // deleted by DeletedAtShutdown
    else
    {
        gInstance->content->setDir (docsDir);
        gInstance->content->loadSelected();
    }
    auto& w = *gInstance;
    w.setBackgroundColour (ui::col::bg());
    w.setName (tr (Text::testwin_title));
    w.setVisible (true);
    w.setAlwaysOnTop (true);  // after the peer exists
    w.toFront (false);
    return w;
}

int TestWindow::rowCount() const { return content->testRowCount(); }
const sqn::protocol::Row& TestWindow::row (int i) const { return content->testRow (i); }
void TestWindow::setResult (int i, const juce::String& v) { content->setResult (i, v); }
void TestWindow::setNote (int i, const juce::String& v) { content->setNote (i, v); }
void TestWindow::flush() { content->flushNow(); }
void TestWindow::reload() { content->loadSelected(); }
juce::File TestWindow::currentFile() const { return content->file(); }
juce::String TestWindow::statusText() const { return content->status(); }
}  // namespace ui::dev
#endif
