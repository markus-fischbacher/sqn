// UI tests: processor + editor in-process (no window, no host), driven through the component API like a person would
// (docs/TESTPROTOKOLL-phase1.md steps 1.4, 2.x, 3.x, 4.x, 5.1-5.3, 5.7-5.8, 6.x, 7.x, 9.1-9.3). Writes a PNG of every state for Maxx to look at.
//   sqn_ui_tests <repo root> [screenshot dir]        language: SQN_LANG=de|en (ctest runs both)
// The whole run is repeated for each built-in theme (pictures in <screenshot dir>/<theme>/), then the theme tests run once.
// No golden-image comparison in these tests: the pictures here are for eyes, the checks are on data and bounds. The picture gallery with
// reference images is separate: `sqn_ui_tests <root> <out> --gallery` (tools/gallery/gallery.cpp).
#include <chrono>
#include <cstdio>
#include <fstream>
#include <regex>
#include <thread>

#include "PluginEditor.h"
#include "PresetBrowser.h"
#include "AppWindow.h"
#include "StandaloneApp.cpp"  // the app itself: its start, its stored choices and its quit (appRestartTests)
#if ! JUCE_WINDOWS
#include <csignal>
#include <sys/resource.h>
#endif
#include "TestWindow.h"
#include "HelpPages.h"
#include "McpChanges.h"
#include "McpFakeHost.h"
#include "sqn/mcp/tools.h"
#include "ThemeDraw.h"
#include "UserSettings.h"
#include "WindowLayout.h"
#include "sqn/param_names.h"
#include "sqn/markdown.h"
#include "sqn/reference_catalog.h"
#define SQN_ROWCOVER_NAME "sqn_ui_tests"
#define SQN_ROWCOVER_COUNTERS checks, failures
#include "row_cover.h"

int galleryMain (const juce::File& root, const juce::File& out);  // tools/gallery/gallery.cpp

void mcpCheckNothingCut (juce::Component& root, const char* what);  // with the AI access tests

namespace
{
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKM(c, ...) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL %s:%d  %s   ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

// Runs the message loop for ms, and then until everything posted up to now is delivered: on a busy machine the loop can use up its
// time without having handled a single message (change messages, async updates).
void pump (int ms)
{
    auto* mm = juce::MessageManager::getInstance();
    mm->runDispatchLoopUntil (ms);
    const auto delivered = std::make_shared<bool> (false);
    juce::MessageManager::callAsync ([delivered] { *delivered = true; });
    while (! *delivered && mm->runDispatchLoopUntil (1)) {}
}
juce::MouseEvent makeMouseEvent (juce::Component&, juce::Point<float>, bool leftButton = true);
void press (juce::Button*);
int pixelsNear (const juce::Image&, juce::Colour, int tolerance);
// Waits until cond holds (or maxMs passed): fixed waits are flaky on slow CI runners.
template <typename Cond> void pumpUntil (Cond cond, int maxMs)
{
    for (int waited = 0; ! cond() && waited < maxMs; waited += 20)
        pump (20);
}

juce::File shotDir;
int shotNo = 0;
// Software-rendered snapshot of the editor in its current state: NN-name.png
void shot (SqnEditor& ed, const char* name)
{
    if (shotDir == juce::File())
        return;
    ed.refreshNow();
    pump (100);
    shotDir.createDirectory();
    const auto f = shotDir.getChildFile (juce::String::formatted ("%02d-", ++shotNo) + name + ".png");
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f), out);
}

// Plays C3 for a moment through the audio path and returns the RMS: "the sound", as a number.
float soundRms (SqnProcessor& proc, int note = 57)
{
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
    double sum = 0;
    for (int i = 0; i < 32; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
        midi.clear();
        if (i >= 8)
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < 256; ++n)
                    sum += static_cast<double> (buf.getSample (ch, n)) * buf.getSample (ch, n);
    }
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    juce::AudioBuffer<float> big (2, 1024);
    for (int i = 0; i < 160; ++i)  // 3.4 s of silence: no release tail leaks into the next measurement
    {
        big.clear();
        proc.processBlock (big, midi);
        midi.clear();
    }
    return static_cast<float> (std::sqrt (sum / (2.0 * 24 * 256)));
}

// Types text key by key into the field (the path of a real keyboard: keyPressed -> onTouched -> text change), ^ ( ) . included.
void typeInto (juce::TextEditor& field, const juce::String& text)
{
    for (auto c : text)
        field.keyPressed (juce::KeyPress (static_cast<int> (c), juce::ModifierKeys(), c));
}
void replaceFormula (ui::SlotRow& row, const juce::String& text)
{
    row.formulaField().setText ("", false);
    typeInto (row.formulaField(), text);
}
// Waits for the typing pause of the row to commit the formula (SlotRow::kCommitPauseMs), then one more round for the editor's refresh.
void waitForCommit (const ui::SlotRow& row)
{
    pumpUntil ([&] { return ! row.commitPending(); }, 3000);
    pump (100);
}

// ---- layout: nothing overlaps, nothing sticks out, fixed texts fit ("nichts abgeschnitten, nichts überlappt")
bool leafWidget (juce::Component* c)
{
    return dynamic_cast<juce::TextEditor*> (c) || dynamic_cast<juce::Slider*> (c) || dynamic_cast<juce::ComboBox*> (c) || dynamic_cast<juce::Button*> (c)
        || dynamic_cast<juce::Label*> (c) || dynamic_cast<juce::ScrollBar*> (c) || dynamic_cast<juce::TabbedButtonBar*> (c);
}
juce::String describe (juce::Component* c)
{
    juce::String s = juce::String (typeid (*c).name());
    if (auto* b = dynamic_cast<juce::Button*> (c)) s << " '" << b->getButtonText() << "'";
    if (auto* l = dynamic_cast<juce::Label*> (c)) s << " '" << l->getText().substring (0, 24) << "'";
    return s << " " << c->getBounds().toString();
}
float textWidth (const juce::Font& f, const juce::String& t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}
void checkLayout (juce::Component& c, juce::StringArray& problems, const juce::String& where)
{
    std::vector<juce::Component*> kids;
    for (auto* k : c.getChildren())
        if (k->isVisible() && ! k->getBounds().isEmpty() && dynamic_cast<ui::CompletionPopup*> (k) == nullptr && dynamic_cast<ui::HintBar*> (k) == nullptr)  // these two float over the window by design
            kids.push_back (k);
    const bool viewportInternals = dynamic_cast<juce::Viewport*> (&c) != nullptr;
    for (auto* k : kids)
    {
        if (! viewportInternals && dynamic_cast<juce::Viewport*> (c.getParentComponent()) == nullptr && ! c.getLocalBounds().contains (k->getBounds()))
            problems.add (where + ": sticks out of its parent: " + describe (k) + " in " + c.getLocalBounds().toString());
        // Fixed single-line texts must fit into their component.
        const int w = k->getWidth();
        if (auto* bar = dynamic_cast<juce::TabbedButtonBar*> (k))  // a tab says its whole name on one line
        {
            for (int t = 0; t < bar->getNumTabs(); ++t)
                if (auto* tb = bar->getTabButton (t))
                    if (tb->isVisible() && textWidth (tb->getLookAndFeel().getTabButtonFont (*tb, 14.0f), tb->getButtonText()) > static_cast<float> (tb->getWidth()) - 6.0f)
                        problems.add (where + ": tab text cut off: " + describe (tb));
            if (bar->getNumTabs() > 0 && bar->getTabButton (bar->getNumTabs() - 1) != nullptr && bar->getTabButton (bar->getNumTabs() - 1)->getRight() > bar->getWidth() + 1)
                problems.add (where + ": the last tab is out of the bar");
        }
        if (auto* b = dynamic_cast<juce::TextButton*> (k))
        {
            const auto font = b->getLookAndFeel().getTextButtonFont (*b, b->getHeight());
            if (textWidth (font, b->getButtonText()) > static_cast<float> (w) - 6.0f)
                problems.add (where + ": button text cut off: " + describe (k));
        }
        else if (auto* l = dynamic_cast<juce::Label*> (k))
        {
            // A label that says how far it may be squeezed (a name beside its id) counts with that width.
            const float squeeze = l->getMinimumHorizontalScale() > 0.0f ? l->getMinimumHorizontalScale() : 1.0f;
            if (l->getText().length() < 40 && ! l->isBeingEdited() && squeeze * textWidth (l->getFont(), l->getText()) > static_cast<float> (w - l->getBorderSize().getLeftAndRight()))
                problems.add (where + ": label text cut off: " + describe (k));
        }
    }
    if (! viewportInternals)
        for (size_t i = 0; i < kids.size(); ++i)
            for (size_t j = i + 1; j < kids.size(); ++j)
            {
                const auto o = kids[i]->getBounds().getIntersection (kids[j]->getBounds());
                if (o.getWidth() > 1 && o.getHeight() > 1)
                    problems.add (where + ": overlap " + describe (kids[i]) + "  <->  " + describe (kids[j]));
            }
    for (auto* k : kids)
        if (! leafWidget (k))
            checkLayout (*k, problems, where);
}


// ---- the tab labels as they are really drawn: every one whole, on one line, in the theme's UI font, in every theme, language and size
// A software renderer that notes the glyphs: asking the look-and-feel for its font is not enough, the drawing may use another one.
class GlyphRecorder : public juce::LowLevelGraphicsSoftwareRenderer
{
public:
    using juce::LowLevelGraphicsSoftwareRenderer::LowLevelGraphicsSoftwareRenderer;
    int glyphs = 0;
    std::set<float> lines;
    std::optional<juce::Font> font;
    void drawGlyphs (juce::Span<const uint16_t> g, juce::Span<const juce::Point<float>> at, const juce::AffineTransform& t) override
    {
        glyphs += static_cast<int> (g.size());
        for (const auto& p : at)
            lines.insert (p.transformedBy (t).y);
        font = getFont();
    }
};
void tabLabelTests()
{
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setDisplayForTest ({ 0, 0, 3840, 2160 });
    ed.setZoomPercent (100);
    juce::TabbedButtonBar* bar = nullptr;
    const std::function<void (juce::Component&)> find = [&] (juce::Component& c)
    {
        if (auto* b = dynamic_cast<juce::TabbedButtonBar*> (&c); b != nullptr && b->getNumTabs() == kTabDice + 1)
            bar = b;
        for (auto* k : c.getChildren())
            find (*k);
    };
    find (ed);
    CHECK (bar != nullptr);
    if (bar == nullptr)
        return;
    ui::setLangEnvIgnoredForTests (true);
    const auto before = ui::langChoice();
    for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
        for (auto choice : { ui::LangChoice::De, ui::LangChoice::En })
            for (const auto& size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600) })
            {
                ed.themeManager().select (theme);
                ui::setLangChoice (choice);
                ed.setSize (size.x, size.y);
                ed.showTab (0);
                ed.refreshNow();
                pump (30);
                const juce::String where = juce::String (theme) + (choice == ui::LangChoice::De ? " de " : " en ") + juce::String (size.x) + "x" + juce::String (size.y);
                for (int i = 0; i < bar->getNumTabs(); ++i)
                {
                    auto* tab = bar->getTabButton (i);
                    const auto name = tab->getButtonText();
                    CHECKM (tab->isVisible() && tab->getRight() <= bar->getWidth() + 1, "%s: tab '%s' is not in the bar", where.toRawUTF8(), name.toRawUTF8());
                    juce::Image img (juce::Image::ARGB, juce::jmax (1, tab->getWidth()), juce::jmax (1, tab->getHeight()), true, juce::SoftwareImageType());
                    GlyphRecorder recorder (img);
                    {
                        juce::Graphics g (recorder);
                        tab->paintEntireComponent (g, false);
                    }
                    juce::GlyphArrangement whole;  // as many glyphs as the whole name has in that font (a ligature like "ff" is one)
                    if (recorder.font.has_value())
                        whole.addLineOfText (*recorder.font, name, 0.0f, 0.0f);
                    CHECKM (recorder.glyphs == whole.getNumGlyphs() && recorder.lines.size() == 1, "%s: tab '%s' is drawn as %d glyphs on %d lines", where.toRawUTF8(), name.toRawUTF8(), recorder.glyphs, static_cast<int> (recorder.lines.size()));
                    if (! recorder.font.has_value())
                        continue;
                    CHECKM (recorder.font->getTypefacePtr() == ui::uiFont (12.0f).getTypefacePtr(), "%s: tab '%s' is not in the theme's font", where.toRawUTF8(), name.toRawUTF8());
                    const float need = textWidth (*recorder.font, name), room = static_cast<float> (tab->getTextArea().getWidth());
                    CHECKM (need <= room, "%s: tab '%s' needs %.1f points, has %.0f", where.toRawUTF8(), name.toRawUTF8(), need, room);
                }
            }
    ed.themeManager().select ("neon-cyber");
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);
}

void collectItems (const juce::PopupMenu& m, std::vector<std::pair<juce::String, int>>& out)
{
    juce::PopupMenu::MenuItemIterator it (m);
    while (it.next())
    {
        auto& item = it.getItem();
        if (item.subMenu != nullptr)
            collectItems (*item.subMenu, out);
        else if (item.itemID != 0)
            out.push_back ({ item.text, item.itemID });
    }
}

// Tooltips: every visible button, slider and combo says what it does.
void collectMissingTooltips (juce::Component& c, juce::StringArray& missing)
{
    for (auto* k : c.getChildren())
    {
        if (! k->isVisible())
            continue;
        if (dynamic_cast<juce::TabbedButtonBar*> (k))
            continue;  // the tab titles say what they are
        if (dynamic_cast<juce::Button*> (k) || dynamic_cast<juce::Slider*> (k) || dynamic_cast<juce::ComboBox*> (k))
            if (auto* tc = dynamic_cast<juce::TooltipClient*> (k))
                if (tc->getTooltip().isEmpty())
                    missing.add (describe (k));
        collectMissingTooltips (*k, missing);
    }
}
}

namespace
{

// An editor of a processor that has been through the start choice (the choice is tested on its own).
juce::AudioProcessorEditor* openEditor (SqnProcessor& p)
{
    p.startChoiceDone();
    return p.createEditor();
}

// The macro tests start from the Init sound without its shipped macros: they connect and name macros themselves.
void loadInitWithoutMacros (SqnProcessor& p)
{
    sqn::Document d = p.session().document();
    CHECK (d.name == "Init" && ! d.macroBindings.empty());
    d.macroBindings.clear();
    d.macros = {};
    CHECK (p.session().load (d).ok);
}

// ---- Package 5 "Einfach-Ansicht": start choice, macro binding (menu, band, learn mode), slot status marks, undo/redo buttons, morph and XY.
juce::TextButton* findTextButton (juce::Component& c, const juce::String& text)
{
    for (auto* k : c.getChildren())
        if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == text)
            return b;
    return nullptr;
}
juce::Label* findLabelText (juce::Component& c, const juce::String& text)
{
    for (auto* k : c.getChildren())
    {
        if (auto* l = dynamic_cast<juce::Label*> (k); l != nullptr && l->getText() == text)
            return l;
        if (auto* f = findLabelText (*k, text))
            return f;
    }
    return nullptr;
}
void layoutProblems (SqnEditor& ed, const char* label, int w, int h)
{
    ed.setSize (w, h);
    ed.refreshNow();
    pump (50);
    juce::StringArray problems;
    checkLayout (ed, problems, juce::String (label) + " " + juce::String (w) + "x" + juce::String (h));
    for (auto& p : problems)
        std::printf ("  LAYOUT %s\n", p.toRawUTF8());
    CHECKM (problems.isEmpty(), "%d layout problems (%s)", problems.size(), label);
    shot (ed, (std::string ("size-") + std::to_string (w) + "x" + std::to_string (h) + "-" + label).c_str());
}
// The picker covers the editor, so only the picker itself is checked (nothing overlaps, nothing sticks out, every text fits).
void pickerLayout (SqnEditor& ed, int w, int h)
{
    ed.setSize (w, h);
    ed.refreshNow();
    pump (50);
    juce::StringArray problems;
    if (ed.templatePicker() != nullptr)
        checkLayout (*ed.templatePicker(), problems, "start-choice " + juce::String (w) + "x" + juce::String (h));
    for (auto& p : problems)
        std::printf ("  LAYOUT %s\n", p.toRawUTF8());
    CHECKM (problems.isEmpty(), "%d layout problems (start-choice %dx%d)", problems.size(), w, h);
    CHECK (ed.templatePicker() != nullptr && ed.getLocalBounds().contains (ed.templatePicker()->cardBounds()));
}

// C2 held for a second, from a fresh voice: the RMS over the whole second (a beat-locked pattern needs time to start, a drop fades quickly).
float heldRms (SqnProcessor& proc, int note)
{
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.9f), 0);
    double sum = 0;
    int count = 0;
    for (int i = 0; i < 188; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
        midi.clear();
        if (i >= 0)
            for (int n = 0; n < 256; ++n)
            {
                sum += static_cast<double> (buf.getSample (0, n)) * buf.getSample (0, n);
                ++count;
            }
    }
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    juce::AudioBuffer<float> big (2, 1024);
    for (int i = 0; i < 100; ++i)
    {
        big.clear();
        proc.processBlock (big, midi);
        midi.clear();
    }
    return static_cast<float> (std::sqrt (sum / count));
}

std::string stateOf (SqnProcessor& p)
{
    juce::MemoryBlock b;
    p.getStateInformation (b);
    return std::string (static_cast<const char*> (b.getData()), b.getSize());
}

void simpleViewTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;

    SQN_COVERS ("P2-3.5", "P2-6.1");
    // ---- start choice: a new instance shows it; every choice loads one undoable step and sounds; "keep" and Esc leave the default sound
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        CHECK (proc.startChoicePending());
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        auto* pick = ed.templatePicker();
        CHECK (pick != nullptr);
        if (pick != nullptr)
        {
            CHECK (pick->getParentComponent() == &ed && ! pick->isOnDesktop());
            CHECK (pick->getBounds() == ed.getLocalBounds());
            CHECK (pick->choiceCount() == 15);  // ten formulas, four instruments, Empty
            for (int i = 0; i < pick->choiceCount(); ++i)
                CHECKM (pick->choiceButton (i)->getButtonText().isNotEmpty() && pick->choiceButton (i)->getTooltip().isNotEmpty(), "choice %d has no text or tooltip", i);
            CHECK (pick->keepButton().getButtonText() == tr (Text::template_keep));
            shot (ed, "start-choice");
            pickerLayout (ed, 960, 600);
            pickerLayout (ed, 800, 500);
            shot (ed, "start-choice-800x500");
            ed.setSize (960, 600);
            // the first choice, through the editor: loaded as one step, the picker goes away, the start is done
            CHECK (pick->choose (0));
            pump (50);
            ed.refreshNow();
            CHECK (ed.templatePicker() == nullptr && ! proc.startChoicePending());
            CHECK (session.document().name == "Heartbeat" && session.status().ok());
            CHECK (ed.slotList().rowCount() == 2);
            CHECK (ed.statusText().isNotEmpty() && ! ed.statusText().contains ("SQN-"));
            CHECK (session.canUndo());
            ed.undo();  // one step back: the default sound
            CHECK (session.document().name == "Init");
            ed.redo();
            CHECK (session.document().name == "Heartbeat");
            shot (ed, "start-choice-chosen");
            // later on request: "Vorlagen und Instrumente" in the browser's "More" menu opens the same picker; "keep" changes nothing
            std::vector<std::pair<juce::String, int>> menuItems;
            collectItems (ed.buildPresetMenu(), menuItems);
            const bool hasEntry = std::any_of (menuItems.begin(), menuItems.end(), [] (const auto& e) { return e.second == SqnEditor::kTemplatesMenuId; });
            CHECKM (hasEntry, "preset menu has %d items, none for the templates", static_cast<int> (menuItems.size()));
            ed.applyPresetChoice (SqnEditor::kTemplatesMenuId);
            CHECK (ed.templatePicker() != nullptr);
            if (auto* again = ed.templatePicker())
            {
                again->keepButton().triggerClick();
                pumpUntil ([&] { return ed.templatePicker() == nullptr; }, 3000);
            }
            CHECK (ed.templatePicker() == nullptr && session.document().name == "Heartbeat");
            ed.applyPresetChoice (SqnEditor::kTemplatesMenuId);
            if (auto* again = ed.templatePicker())
                CHECK (again->choose (1));
            pump (50);
            CHECK (ed.templatePicker() == nullptr && session.document().name != "Heartbeat");
            ed.undo();
            CHECK (session.document().name == "Heartbeat");  // a later choice is one undoable step as well
        }
        // all fifteen choices through a picker of their own: each loads, compiles without a message and sounds
        {
            const auto& list = ui::TemplatePicker::choices();
            CHECK (list.size() == 15);
            for (size_t i = 0; i < list.size(); ++i)
            {
                SqnProcessor p2;
                p2.prepareToPlay (48000.0, 256);
                ui::TemplatePicker tp ([&] (const sqn::Document& d) { CHECK (p2.execute (sqn::makeSetPatch (d)).ok); }, [] {});
                CHECK (tp.choose (static_cast<int> (i)));
                CHECKM (p2.session().status().ok(), "choice %s: not ok", list[i].id.c_str());
                const float r = heldRms (p2, 36);  // C2
                CHECKM (r > 0.003f, "choice %s is silent (rms %.5f)", list[i].id.c_str(), r);
                CHECK (p2.session().canUndo());
            }
        }
        // "keep the default sound" and Esc close it without a change; a host state skips it
        {
            SqnProcessor p2;
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            auto& e2 = static_cast<SqnEditor&> (*b2);
            CHECK (e2.templatePicker() != nullptr);
            e2.templatePicker()->keepButton().onClick();
            pump (50);
            CHECK (e2.templatePicker() == nullptr && ! p2.startChoicePending() && p2.session().document().name == "Init" && ! p2.session().canUndo());
            SqnProcessor p3;
            std::unique_ptr<juce::AudioProcessorEditor> b3 (p3.createEditor());
            auto& e3 = static_cast<SqnEditor&> (*b3);
            CHECK (e3.templatePicker() != nullptr);
            CHECK (e3.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
            CHECK (e3.templatePicker() == nullptr && ! p3.startChoicePending() && p3.session().document().name == "Init");
            // a loaded state: no picker, the loaded patch stays
            const std::string state = stateOf (proc);
            SqnProcessor p4;
            p4.setStateInformation (state.data(), static_cast<int> (state.size()));
            CHECK (! p4.startChoicePending() && p4.session().document().name == "Heartbeat");
            std::unique_ptr<juce::AudioProcessorEditor> b4 (p4.createEditor());
            CHECK (static_cast<SqnEditor&> (*b4).templatePicker() == nullptr);
        }
    }

    SQN_COVERS ("P2-3.8");
    // ---- header: undo and redo buttons, enabled only when there is something to do, clicking works
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto* undoB = findTextButton (ed, tr (Text::header_undo));
        auto* redoB = findTextButton (ed, tr (Text::header_redo));
        CHECKM (undoB != nullptr && redoB != nullptr, "size %dx%d compact %d undo '%s'", ed.getWidth(), ed.getHeight(), (int) ed.compactLayout(), ed.headerButton (0).getButtonText().toRawUTF8());
        if (undoB != nullptr && redoB != nullptr)
        {
            ed.refreshNow();
            CHECK (! undoB->isEnabled() && ! redoB->isEnabled());
            CHECK (proc.execute (sqn::SetPatchName { "Moved" }).ok);
            ed.refreshNow();
            CHECK (undoB->isEnabled() && ! redoB->isEnabled());
            undoB->onClick();
            ed.refreshNow();
            CHECK (proc.session().document().name == "Init" && ! undoB->isEnabled() && redoB->isEnabled());
            redoB->onClick();
            ed.refreshNow();
            CHECK (proc.session().document().name == "Moved" && undoB->isEnabled() && ! redoB->isEnabled());
        }
        // the patch settings panel no longer carries the name of the gear's menu
        juce::String gearTip;
        for (auto* k : ed.getChildren())
            if (dynamic_cast<ui::GearButton*> (k) != nullptr)
                gearTip = dynamic_cast<juce::TooltipClient*> (k)->getTooltip();
        CHECK (findLabelText (ed, "Patch") != nullptr);
        CHECK (findLabelText (ed, "Einstellungen") == nullptr && findLabelText (ed, "Settings") == nullptr);
        CHECK (gearTip.isNotEmpty() && findLabelText (ed, gearTip) == nullptr);
    }

    SQN_COVERS ("P2-11.1", "P2-11.4", "P2-11.5", "P2-11.8");
    // ---- slot on/off switch (bypass): in the header and in bounds at both sizes, click = one undo step, dims the slot, host parameter follows
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        auto& row = *ed.slotList().row (1);
        auto& power = row.powerButton();
        CHECK (power.isOn() && ! row.shownDimmed() && ! session.document().slots[1].bypass);
        CHECK (power.getTooltip().isNotEmpty());
        for (auto size : { std::pair<int, int> { 960, 600 }, std::pair<int, int> { 800, 500 } })
        {
            layoutProblems (ed, "slot-switch", size.first, size.second);
            CHECK (power.isShowing() || power.getWidth() > 0);
            CHECK (power.getWidth() >= 18 && power.getHeight() >= 18);
            CHECK (row.getLocalBounds().contains (power.getBounds()));
        }
        ed.setSize (960, 600);
        const auto depth = session.undoDepth();
        const auto onTip = power.getTooltip();
        const auto formulaText = row.formulaField().getText();
        const auto formulaDoc = session.document().slots[1].formula;
        power.onClick();
        ed.refreshNow();
        CHECK (session.document().slots[1].bypass && ! power.isOn() && row.shownDimmed());
        CHECK (formulaText.isNotEmpty() && row.formulaField().getText() == formulaText && session.document().slots[1].formula == formulaDoc && row.formulaField().isVisible());  // the formula stays
        CHECK (session.undoDepth() == depth + 1 && power.getTooltip() != onTip);
        shot (ed, "slot-off");
        layoutProblems (ed, "slot-off", 800, 500);
        ed.setSize (960, 600);
        // the host parameter "Slot 2 On" followed (by position) and the Synth is told
        const auto* param = proc.hostParams()[proc.hostParams().size() - 8 + 1];
        CHECK (param != nullptr && param->spec.id == "slot2_on" && param->get() < 0.5f);
        CHECK (session.undo().ok);
        ed.refreshNow();
        CHECK (! session.document().slots[1].bypass && power.isOn() && ! row.shownDimmed() && param->get() > 0.5f);
        CHECK (session.redo().ok);
        ed.refreshNow();
        CHECK (power.isOn() == false && param->get() < 0.5f);
        // a host move of the parameter (automation) switches the slot, without an undo step
        const auto d2 = session.undoDepth();
        const_cast<SqnParam*> (param)->setValueNotifyingHost (1.0f);
        proc.pollHostParams();
        ed.refreshNow();
        CHECK (! session.document().slots[1].bypass && session.undoDepth() == d2 && power.isOn());
        // loading a patch with a switched-off slot sets the parameters
        auto doc = session.document();
        doc.slots[0].bypass = true;
        proc.load (doc);
        ed.refreshNow();
        CHECK (proc.hostParams()[proc.hostParams().size() - 8]->get() < 0.5f && proc.hostParams()[proc.hostParams().size() - 8 + 1]->get() > 0.5f);
        // and a slot position without a slot does nothing: slot 8 is not there (the init patch has fewer slots)
        CHECK (proc.hostParams().back()->get() > 0.5f);
    }

    SQN_COVERS ("P2-11.8");
    // ---- reload a saved project, then load another patch as the preset menu does: "Slot n On" shows each, the parameters add no undo step
    {
        auto on = [] (SqnProcessor& p, int slot) { return p.hostParams()[p.hostParams().size() - 8 + static_cast<size_t> (slot)]->get() > 0.5f; };
        auto patch = sqn::initDocument();
        patch.slots[1].bypass = true;
        juce::MemoryBlock project;
        {
            SqnProcessor saving;
            saving.startChoiceDone();
            CHECK (saving.execute (sqn::makeSetPatch (patch)).ok);
            saving.getStateInformation (project);
        }
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        proc.setStateInformation (project.getData(), static_cast<int> (project.getSize()));
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& session = proc.session();
        proc.pollHostParams();
        CHECK (on (proc, 0) && ! on (proc, 1));
        CHECK (session.document().slots[1].bypass && session.undoDepth() == 0);
        auto other = sqn::initDocument();
        other.slots[0].bypass = true;
        CHECK (proc.execute (sqn::makeSetPatch (other)).ok);
        proc.pollHostParams();
        CHECK (! on (proc, 0) && on (proc, 1));
        CHECK (session.undoDepth() == 1);  // the load itself, nothing from the parameters
        CHECK (session.undo().ok);
        proc.pollHostParams();
        CHECK (on (proc, 0) && ! on (proc, 1) && session.undoDepth() == 0 && session.canRedo());
    }

    SQN_COVERS ("P2-3.6");
    // ---- slot status marks: fine / pending while typing / error / warning (a knob lost its number); the click shows the message
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        using State = ui::StatusDot::State;
        auto& dot0 = ed.slotList().row (0)->statusDot();
        auto& dot1 = ed.slotList().row (1)->statusDot();
        CHECK (dot0.state() == State::Ok && dot1.state() == State::Ok);
        CHECK (dot0.getTooltip().isNotEmpty() && dot0.getWidth() >= 16);
        dot1.onClick();
        CHECK (ed.statusText().contains ("2") && ed.statusText().contains (tr (Text::slot_rate_fast)));  // Osc: audio rate
        dot0.onClick();
        CHECK (ed.statusText().contains (tr (Text::slot_rate_slow)));  // Amp: control rate
        shot (ed, "status-ok");
        // typing a typo: first the neutral mark, after 800 ms the red one with ID and help
        auto& row = *ed.slotList().row (1);
        replaceFormula (row, "0.5 * sin(tau * ph");
        row.flush();
        ed.refreshNow();
        CHECK (dot1.state() == State::Pending);
        dot1.onClick();
        CHECK (ed.statusText() == tr (Text::slot_status_pending, { { "n", "2" } }));
        pump (ui::SlotRow::kErrorDelayMs + 150);
        CHECK (dot1.state() == State::Error && dot0.state() == State::Ok);
        dot1.onClick();
        CHECK (ed.statusText().contains ("SQN-P009") && ed.statusText().contains ("2") && ed.helpButtonVisible());
        CHECK (ed.statusHelpFile() == "SQN-P009.md" && SqnEditor::hasHelpPage (ed.statusHelpFile()));
        shot (ed, "status-error");
        layoutProblems (ed, "status-error", 800, 500);
        ed.setSize (960, 600);
        // fixed again
        replaceFormula (row, "0.5 * sin(tau * ph)");
        waitForCommit (row);
        ed.refreshNow();
        CHECK (dot1.state() == State::Ok);
        // warning: a knob bound to a number that is then removed from the formula
        const auto id = session.document().slots[1].id;
        CHECK (session.execute (sqn::BindConstant { 0, id, 0, 5 }).ok);
        CHECK (session.execute (sqn::SetFormula { id, "sin(tau * ph)" }).ok);  // not through makeFormulaEdit: the binding dangles
        ed.refreshNow();
        CHECK (dot1.state() == State::Warn && dot0.state() == State::Ok);
        dot1.onClick();
        CHECK (ed.statusText() == tr (Text::slot_status_warn_dangling, { { "n", "2" } }));
        CHECK (dot1.getTooltip().contains (tr (Text::slot_state_warn)));
        shot (ed, "status-warning");
        // the three states differ by more than their colour: draw each into an image and compare the pixels with the colours made equal
        {
            auto render = [&] (State st)
            {
                dot1.setState (st);
                return dot1.createComponentSnapshot (dot1.getLocalBounds(), false, 1.0f);
            };
            auto gray = [] (juce::Image im)
            {
                im.desaturate();
                return im;
            };
            const auto a = gray (render (State::Ok)), w = gray (render (State::Warn)), e = gray (render (State::Error));
            auto differ = [] (const juce::Image& x, const juce::Image& y)
            {
                int n = 0;
                for (int yy = 0; yy < x.getHeight(); ++yy)
                    for (int xx = 0; xx < x.getWidth(); ++xx)
                        n += std::abs (x.getPixelAt (xx, yy).getBrightness() - y.getPixelAt (xx, yy).getBrightness()) > 0.15f ? 1 : 0;
                return n;
            };
            // shape differences: the warning is a triangle, the other two are circles with a different glyph
            CHECK (differ (a, w) > 10 && differ (a, e) > 10 && differ (w, e) > 10);
        }
    }

    SQN_COVERS ("P2-3.1", "P2-3.2", "P2-3.3", "P2-3.4");
    // ---- macro binding: right-click menu, effective value, band, undo, learn mode, file round trip
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        loadInitWithoutMacros (proc);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        ed.showTab (1);
        ed.refreshNow();
        auto* k1 = ed.knobPanel().row (0);
        auto* k2 = ed.knobPanel().row (1);
        CHECK (k1 != nullptr && k2 != nullptr && ed.knobPanel().shownKnobs() == 3);
        const float plainRms = soundRms (proc);
        CHECK (plainRms > 0.05f);

        std::vector<std::pair<juce::String, int>> items;
        collectItems (k1->buildContextMenu(), items);
        CHECK (items.size() == sqn::kNumMacros + 3);  // M1..M8, disconnect, "Go to" (one slot), default value
        CHECK (items[0].first == "M1" && items[7].first == "M8");
        const auto ctxMenu = k1->buildContextMenu();
        juce::PopupMenu::MenuItemIterator it (ctxMenu);
        bool disconnectEnabled = true;
        while (it.next())
            if (it.getItem().itemID == 20)
                disconnectEnabled = it.getItem().isEnabled;
        CHECK (! disconnectEnabled && ! k1->isBound());

        // connect k1 (the level) to M1: it sweeps the whole range 0..1; the macro at 0 means silence, at 1 full level
        const uint64_t before = session.revision();
        k1->applyContextChoice (1);
        ed.refreshNow();
        CHECK (session.revision() > before);
        CHECK (session.document().macroBindings.size() == 1 && session.document().macroBindings[0].knob == 0 && session.document().macroBindings[0].macro == 0);
        CHECK (session.document().macroBindings[0].lo == 0.0f && session.document().macroBindings[0].hi == 1.0f);
        CHECK (k1->isBound() && k1->boundMacroIndex() == 0 && k1->rangeBand().isVisible() && ! k1->sliderRef().isEnabled());
        CHECK (k1->preferredHeight() > ui::ParamControl::kRowHeight);
        CHECK (k1->automationHint() == tr (Text::param_automation_paused, { { "macro", "M1" } }) || k1->automationHint().contains ("M1"));
        CHECK (k1->sliderRef().getTooltip().contains (k1->automationHint()) && k1->rangeBand().getTooltip().contains (k1->automationHint()));
        CHECK (session.status().ok());
        CHECK (soundRms (proc) < 0.001f);  // macro 0
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 0, 1.0f }).ok);
        ed.refreshNow();
        const float fullRms = soundRms (proc);
        const float expectFull = plainRms * (1.0f / session.document().knobs[0].def);  // k1 sounds with 0.6 by default, the macro at 1 gives 1.0
        CHECKM (std::abs (fullRms - expectFull) < 0.01f, "macro 1 should give the knob's top level: %.4f vs %.4f", fullRms, expectFull);
        CHECK (std::abs (k1->sliderRef().getValue() - 1.0) < 1.0e-6);  // the row shows what the knob reads now
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 0, 0.5f }).ok);
        ed.refreshNow();
        CHECK (std::abs (k1->sliderRef().getValue() - 0.5) < 1.0e-6);
        shot (ed, "macro-bound");
        // the other knob rows are untouched and have no band
        CHECK (! k2->isBound() && ! k2->rangeBand().isVisible() && k2->sliderRef().isEnabled() && k2->automationHint().isEmpty());
        layoutProblems (ed, "macro-bound", 800, 500);
        layoutProblems (ed, "macro-bound", 960, 600);

        // the note is visible on the row, not only in a tooltip (hand test 3.4); its text fits (layoutProblems above, de and en run in ctest)
        CHECK (k1->automationHintText() == tr (Text::param_automation_paused, { { "macro", "M1" } }));
        CHECK (k2->automationHintText().isEmpty());
        {
            // host automation of the bound knob is ignored AND says so once per burst (at most every 2 s per knob); of an unbound knob, never
            SqnParam* hk1 = nullptr;
            SqnParam* hk2 = nullptr;
            for (auto* hp : proc.hostParams())
                if (hp->spec.kind == sqn::HostParamKind::Knob && hp->spec.index == 0)
                    hk1 = hp;
                else if (hp->spec.kind == sqn::HostParamKind::Knob && hp->spec.index == 1)
                    hk2 = hp;
            CHECK (hk1 != nullptr && hk2 != nullptr);
            auto oldCb = proc.onAutomationIgnored;
            int shown = 0, lastKnob = -1, lastMacro = -1;
            proc.onAutomationIgnored = [&] (bool effect, int knob, int macro) { if (! effect) { ++shown; lastKnob = knob; lastMacro = macro; } oldCb (effect, knob, macro); };
            auto block = [&]
            {
                juce::AudioBuffer<float> b (2, 128);
                juce::MidiBuffer m;
                proc.processBlock (b, m);
            };
            block();  // takes over what the setup moved
            proc.serviceIgnoredAutomation (juce::Time::getMillisecondCounterHiRes() + 1000.0);
            shown = 0;
            const double t0 = juce::Time::getMillisecondCounterHiRes() + 100000.0;
            const float rmsBefore = soundRms (proc);
            if (hk1 != nullptr && hk2 != nullptr)
            {
                hk1->setValueNotifyingHost (0.9f);
                block();
                proc.serviceIgnoredAutomation (t0);
                CHECK (shown == 1 && lastKnob == 0 && lastMacro == 0);
                CHECK (ed.statusText().contains ("K1") && ed.statusText().contains ("M1"));
                CHECK (std::abs (soundRms (proc) - rmsBefore) < 0.01f);  // the macro still wins
                hk1->setValueNotifyingHost (0.3f);  // the burst goes on: inside the pause, not reported again
                block();
                proc.serviceIgnoredAutomation (t0 + 500.0);
                CHECK (shown == 1);
                hk1->setValueNotifyingHost (0.5f);  // after the pause: once more
                block();
                proc.serviceIgnoredAutomation (t0 + 2500.0);
                CHECK (shown == 2);
                proc.serviceIgnoredAutomation (t0 + 9000.0);  // nothing new: silent
                CHECK (shown == 2);
                hk2->setValueNotifyingHost (0.9f);  // an unbound knob: no message
                block();
                proc.serviceIgnoredAutomation (t0 + 20000.0);
                CHECK (shown == 2);
            }
            proc.onAutomationIgnored = oldCb;
        }

        // the range can be dragged: one gesture, one undo step; the ends stay within the knob's range
        const size_t depth = session.undoDepth();
        proc.beginEdit();
        k1->moveBand (0.1f, 0.9f);
        k1->moveBand (0.2f, 0.8f);
        k1->moveBand (0.25f, 0.75f);
        proc.endEdit();
        ed.refreshNow();
        CHECK (session.undoDepth() == depth + 1);
        CHECK (session.document().macroBindings[0].lo == 0.25f && session.document().macroBindings[0].hi == 0.75f);
        CHECK (std::abs (k1->sliderRef().getValue() - 0.5) < 1.0e-6);  // macro 0.5 -> middle of 0.25..0.75
        CHECK (k1->rangeBand().lo() == 0.25f && k1->rangeBand().hi() == 0.75f);
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().macroBindings[0].lo == 0.0f && session.document().macroBindings[0].hi == 1.0f);
        ed.redo();
        ed.refreshNow();
        // connecting to another macro keeps the range
        k1->applyContextChoice (3);
        ed.refreshNow();
        CHECK (session.document().macroBindings[0].macro == 2 && session.document().macroBindings[0].lo == 0.25f);
        CHECK (k1->rangeLabelText().contains ("M3"));
        // the macro's name shows in the menu and in the row
        CHECK (session.execute (sqn::RenameParam { sqn::ParamKind::Macro, 2, "Punch" }).ok);
        ed.refreshNow();
        items.clear();
        collectItems (k1->buildContextMenu(), items);
        CHECK (items[2].first == "Punch (m3)" && k1->rangeLabelText().endsWith (" Punch (m3)"));
        // disconnect: the knob reads its own value again, the band is gone
        k1->applyContextChoice (20);
        ed.refreshNow();
        CHECK (session.document().macroBindings.empty() && ! k1->isBound() && ! k1->rangeBand().isVisible() && k1->sliderRef().isEnabled());
        CHECK (std::abs (soundRms (proc) - plainRms) < 0.02f);
        CHECK (k1->preferredHeight() == ui::ParamControl::kRowHeight);
        CHECK (k1->automationHintText().isEmpty());
        // "default value" from the menu
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.2f }).ok);
        k1->applyContextChoice (21);
        CHECK (session.document().knobs[0].value == session.document().knobs[0].def);
        // every step above is undoable back to the start
        while (session.canUndo())
            ed.undo();
        CHECK (session.document().macroBindings.empty() && session.document().macros[2].name.empty());

        // ---- learn mode: "Connect a knob (learn)" in a macro's menu, then touch a knob
        ed.showTab (0);
        ed.refreshNow();
        auto* m3 = ed.soundPanel().macro (2);
        CHECK (m3 != nullptr);
        const auto offersLearn = [] (ui::ParamControl& c)
        {
            std::vector<std::pair<juce::String, int>> found;
            collectItems (c.buildContextMenu(), found);
            return std::find (found.begin(), found.end(), std::pair<juce::String, int> (tr (Text::macro_learn_menu), 22)) != found.end();
        };
        CHECK (offersLearn (*m3) && ! offersLearn (*k1));
        m3->applyContextChoice (22);
        CHECK (ed.macroLearn().macro == 2);
        CHECK (ed.currentTab() == 1);  // the knobs are on the other tab
        CHECK (ed.statusText() == tr (Text::macro_learn_hint, { { "macro", "M3" } }));
        shot (ed, "macro-learn");
        m3->applyContextChoice (22);  // chosen again: ends it
        CHECK (! ed.macroLearn().active() && ! ed.statusText().contains ("M3"));
        m3->applyContextChoice (22);
        CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));  // Esc ends it as well
        CHECK (! ed.macroLearn().active() && session.document().macroBindings.empty());
        // learn, then move k2: both are connected (one step), learning ends, a message says so
        ed.showTab (0);
        m3->applyContextChoice (22);
        CHECK (ed.macroLearn().active());
        const float k2Value = session.document().knobs[1].value;
        k2->sliderRef().onDragStart();
        k2->sliderRef().setValue (k2->sliderRef().getValue() + 0.1, juce::sendNotificationSync);  // the drag that follows must not change the knob
        k2->sliderRef().onDragEnd();
        ed.refreshNow();
        CHECK (! ed.macroLearn().active());
        CHECK (session.document().macroBindings.size() == 1 && session.document().macroBindings[0].knob == 1 && session.document().macroBindings[0].macro == 2);
        CHECK (session.document().knobs[1].value == k2Value);
        CHECK (ed.statusText() == tr (Text::macro_learned, { { "knob", "k2" }, { "macro", "M3" } }));
        CHECK (k2->isBound());
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().macroBindings.empty() && ! k2->isBound());
        ed.redo();
        ed.refreshNow();

        // ---- the connection is part of the patch file and survives save and load, with its range
        const std::string state = stateOf (proc);
        CHECK (state.find ("macroBindings") != std::string::npos);
        SqnProcessor p2;
        p2.setStateInformation (state.data(), static_cast<int> (state.size()));
        CHECK (p2.session().document().macroBindings == session.document().macroBindings);
    }

    SQN_COVERS_END ();
    // ---- effects: the "Effekte" tab (package 11)
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        using S = sqn::Setting;
        ed.showTab (4);
        ed.refreshNow();
        auto& fx = ed.effectsPanel();
        CHECK (fx.numControls() == sqn::kFxCount);
        shot (ed, "effects-tab");
        layoutProblems (ed, "effects", 960, 600);
        layoutProblems (ed, "effects", 800, 500);
        ed.setSize (960, 600);
        ed.refreshNow();
        // every effect control is a patch setting and a host parameter at the same time
        for (int i = 0; i < sqn::kFxCount; ++i)
            CHECK (fx.setting (sqn::settingOf (static_cast<sqn::Fx> (i))) != nullptr);
        auto hostNorm = [&] (const char* id)
        {
            for (auto* hp : proc.hostParams())
                if (hp->spec.id == id)
                    return hp->get();
            return -1.0f;
        };
        CHECK (session.document().setting (S::ReverbOn) == 0.0 && hostNorm ("fx_reverb_on") == 0.0f && proc.getTailLengthSeconds() == 0.0);
        const size_t depth = session.undoDepth();
        fx.setting (S::ReverbOn)->comboBox()->setSelectedId (2, juce::sendNotificationSync);  // "An"
        CHECK (session.document().setting (S::ReverbOn) == 1.0 && session.undoDepth() == depth + 1);
        CHECK (hostNorm ("fx_reverb_on") == 1.0f);
        CHECK (proc.getTailLengthSeconds() > 2.0 && proc.getTailLengthSeconds() < 3.0);
        auto* decay = fx.setting (S::ReverbDecay)->slider();
        decay->onDragStart();
        decay->setValue (4.0, juce::sendNotificationSync);
        decay->onDragEnd();
        CHECK (std::abs (session.document().setting (S::ReverbDecay) - 4.0) < 1.0e-9 && proc.getTailLengthSeconds() > 5.0);
        // the delay time that does not count is dimmed: free time with "Frei", note value with "Tempo-synchron"
        ed.refreshNow();
        CHECK (session.document().setting (S::DelaySync) == 1.0 && ! fx.setting (S::DelayTimeMs)->isEnabled() && fx.setting (S::DelayNote)->isEnabled());
        fx.setting (S::DelaySync)->comboBox()->setSelectedId (1, juce::sendNotificationSync);
        ed.refreshNow();
        CHECK (fx.setting (S::DelayTimeMs)->isEnabled() && ! fx.setting (S::DelayNote)->isEnabled());
        fx.setting (S::DelayNote)->comboBox()->setSelectedId (9, juce::sendNotificationSync);  // 1/4
        CHECK (session.document().setting (S::DelayNote) == 8.0);
        // a host move (automation) shows in the control, and an effect change does not recompile the patch (the status stays)
        const auto before = session.revision();
        for (auto* hp : proc.hostParams())
            if (hp->spec.id == "fx_chorus_on")
                hp->setValueNotifyingHost (1.0f);
        proc.pollHostParams();
        ed.refreshNow();
        CHECK (session.document().setting (S::ChorusOn) == 1.0 && fx.setting (S::ChorusOn)->comboBox()->getSelectedId() == 2 && session.revision() > before);
        CHECK (session.status().ok());
        shot (ed, "effects-tab-on");
        // undo takes the reverb switch back, and the host parameter follows
        while (session.canUndo())
            ed.undo();
        ed.refreshNow();
        CHECKM (session.document().setting (S::ReverbOn) == 0.0 && hostNorm ("fx_reverb_on") == 0.0f, "reverb switch after undo: doc %g, host %g", session.document().setting (S::ReverbOn), (double) hostNorm ("fx_reverb_on"));
        CHECKM (proc.getTailLengthSeconds() < 0.1, "tail after undo %.3f s", proc.getTailLengthSeconds());  // only the chorus (30 ms) may remain: the host move is not part of the undo stack
        CHECK (fx.setting (S::ReverbOn)->comboBox()->getSelectedId() == 1);
    }

    SQN_COVERS ("P2-7.13", "P2-7.14", "P2-7.15", "P2-7.16", "P2-7.17");
    // ---- effects: a macro drives an effect control (right-click menu like the Knobs tab, indicator, band, priority over automation)
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        loadInitWithoutMacros (proc);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        using S = sqn::Setting;
        ed.showTab (4);
        ed.setSize (960, 600);
        ed.refreshNow();
        auto& fx = ed.effectsPanel();
        auto* decay = fx.setting (S::ReverbDecay);
        auto* other = fx.setting (S::ReverbMix);
        auto* on = fx.setting (S::ReverbOn);
        CHECK (decay != nullptr && ! decay->isBound() && ! decay->rangeBand().isVisible() && decay->automationHint().isEmpty());
        const int baseHeight = fx.getHeight();
        CHECK (baseHeight == fx.preferredHeight());

        // the context menu offers the same items as the Knobs tab: M1..M8 (with the macro's name), disconnect (disabled while unbound)
        std::vector<std::pair<juce::String, int>> items;
        collectItems (decay->buildContextMenu(), items);
        CHECK (items.size() == sqn::kNumMacros + 1 && items[0].first == "M1" && items[7].first == "M8");
        CHECK (session.execute (sqn::RenameParam { sqn::ParamKind::Macro, 2, "Space" }).ok);
        items.clear();
        collectItems (decay->buildContextMenu(), items);
        CHECK (items[2].first == "Space (m3)");
        const auto menu = decay->buildContextMenu();
        juce::PopupMenu::MenuItemIterator it (menu);
        bool disconnectEnabled = true;
        while (it.next())
            if (it.getItem().itemID == 20)
                disconnectEnabled = it.getItem().isEnabled;
        CHECK (! disconnectEnabled);

        // connect to M3: the whole range, the slider shows the macro's value and is read-only, the row says where the control comes from
        const size_t depth = session.undoDepth();
        decay->applyContextChoice (3);
        ed.refreshNow();
        const auto fxIndex = static_cast<int> (sqn::Fx::ReverbDecay);
        CHECK (session.undoDepth() == depth + 1 && session.document().fxMacroBindings.size() == 1);
        CHECK (session.document().fxMacroBindings[0].fx == fxIndex && session.document().fxMacroBindings[0].macro == 2);
        CHECK (session.document().fxMacroBindings[0].lo == 0.2f && session.document().fxMacroBindings[0].hi == 10.0f);
        CHECK (decay->isBound() && decay->boundMacroIndex() == 2 && decay->rangeBand().isVisible() && ! decay->slider()->isEnabled());
        CHECK (decay->rangeLabelText().endsWith (" Space (m3)"));
        CHECK (decay->automationHint() == tr (Text::param_automation_paused, { { "macro", "Space (m3)" } }));
        CHECK (decay->automationHintText() == decay->automationHint() && other->automationHintText().isEmpty());  // visible on the row
        CHECK (decay->slider()->getTooltip().contains (decay->automationHint()) && decay->rangeBand().getTooltip().contains (decay->automationHint()));
        CHECK (decay->preferredHeight() == ui::SettingControl::kHeight + ui::RangeBand::kHeight + ui::SettingControl::kHintHeight && fx.getHeight() == baseHeight + ui::RangeBand::kHeight + ui::SettingControl::kHintHeight && fx.getHeight() == fx.preferredHeight());
        CHECK (! other->isBound() && other->slider()->isEnabled() && ! other->rangeBand().isVisible() && other->automationHint().isEmpty());
        CHECK (decay->slider()->getBounds().getBottom() <= decay->rangeBand().getY() && decay->rangeBand().getBottom() <= decay->getHeight());
        {
            // host automation of the bound effect control is ignored and says so once per burst (2 s), like a knob
            SqnParam* hd = nullptr;
            for (auto* hp : proc.hostParams())
                if (hp->spec.kind == sqn::HostParamKind::Effect && hp->spec.index == static_cast<int> (sqn::Setting::ReverbDecay))
                    hd = hp;
            CHECK (hd != nullptr);
            auto oldCb = proc.onAutomationIgnored;
            int shown = 0, lastIndex = -1, lastMacro = -1;
            proc.onAutomationIgnored = [&] (bool effect, int index, int macro) { if (effect) { ++shown; lastIndex = index; lastMacro = macro; } oldCb (effect, index, macro); };
            auto block = [&]
            {
                juce::AudioBuffer<float> b (2, 128);
                juce::MidiBuffer m;
                proc.processBlock (b, m);
            };
            block();
            proc.serviceIgnoredAutomation (juce::Time::getMillisecondCounterHiRes() + 1000.0);
            shown = 0;
            const double t0 = juce::Time::getMillisecondCounterHiRes() + 100000.0;
            if (hd != nullptr)
            {
                hd->setValueNotifyingHost (0.9f);
                block();
                proc.serviceIgnoredAutomation (t0);
                CHECK (shown == 1 && lastIndex == fxIndex && lastMacro == 2);
                CHECK (ed.statusText().contains ("Space (m3)"));
                hd->setValueNotifyingHost (0.2f);
                block();
                proc.serviceIgnoredAutomation (t0 + 500.0);
                CHECK (shown == 1);
                hd->setValueNotifyingHost (0.6f);
                block();
                proc.serviceIgnoredAutomation (t0 + 2500.0);
                CHECK (shown == 2);
            }
            proc.onAutomationIgnored = oldCb;
        }
        shot (ed, "effects-macro-bound");
        layoutProblems (ed, "effects-macro-bound", 800, 500);
        ed.setSize (960, 600);
        ed.refreshNow();

        // the macro moves the value (the row shows what the control reads), the own value and the host's automation do not count
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 2, 0.0f }).ok);
        ed.refreshNow();
        CHECK (std::abs (decay->slider()->getValue() - 0.2) < 1.0e-6);
        CHECK (session.execute (sqn::SetSetting { S::ReverbDecay, 7.0 }).ok);  // what the host's automation of the control does to the document
        ed.refreshNow();
        CHECK (std::abs (decay->slider()->getValue() - 0.2) < 1.0e-6 && session.document().setting (S::ReverbDecay) == 7.0);
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 2, 1.0f }).ok);
        CHECK (session.execute (sqn::SetSetting { S::ReverbOn, 1 }).ok);
        const double tailAtTop = proc.getTailLengthSeconds();
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 2, 0.5f }).ok);
        CHECK (proc.getTailLengthSeconds() < tailAtTop && proc.getTailLengthSeconds() > 2.0);

        // the band: a drag is one undo step; the macro then sweeps the new range
        auto& band = decay->rangeBand();
        const size_t d2 = session.undoDepth();
        band.onBegin();
        band.onChange (1.0f, 3.0f);
        band.onChange (1.0f, 4.0f);
        band.onEnd();
        ed.refreshNow();
        CHECK (session.document().fxMacroBindings[0].lo == 1.0f && session.document().fxMacroBindings[0].hi == 4.0f);
        CHECKM (session.undoDepth() == d2 + 1, "a drag made %d undo steps", static_cast<int> (session.undoDepth() - d2));
        CHECK (std::abs (decay->slider()->getValue() - 2.5) < 1.0e-6);  // macro 0.5 of 1..4
        // ... and with the mouse on the bar itself: the lower end, the upper end and the whole bar, each one drag = one step
        {
            auto boundLo = [&] { return session.document().fxMacroBindings[0].lo; };
            auto boundHi = [&] { return session.document().fxMacroBindings[0].hi; };
            // x of a value on the bar: the same margins as RangeBand::xOf, found through the public parts (min, max and width)
            const auto& si = sqn::settingInfo (S::ReverbDecay);
            auto xOf = [&] (float v) { return 6.0f + (v - static_cast<float> (si.min)) / static_cast<float> (si.max - si.min) * (static_cast<float> (band.getWidth()) - 12.0f); };
            auto drag = [&] (float fromX, float toX)
            {
                const float y = static_cast<float> (band.getHeight()) * 0.5f;
                const float lo0 = boundLo(), hi0 = boundHi();
                const size_t depth = session.undoDepth();
                band.mouseDown (makeMouseEvent (band, { fromX, y }));
                for (int i = 1; i <= 4; ++i)
                    band.mouseDrag (makeMouseEvent (band, { fromX + (toX - fromX) * static_cast<float> (i) / 4.0f, y }));
                band.mouseUp (makeMouseEvent (band, { toX, y }));
                ed.refreshNow();
                CHECKM (session.undoDepth() == depth + 1, "a mouse drag made %d undo steps", static_cast<int> (session.undoDepth() - depth));
                const float lo1 = boundLo(), hi1 = boundHi();
                ed.undo();
                ed.refreshNow();
                CHECKM (boundLo() == lo0 && boundHi() == hi0, "one undo gives %.3f..%.3f instead of %.3f..%.3f", boundLo(), boundHi(), lo0, hi0);
                ed.redo();
                ed.refreshNow();
                CHECK (boundLo() == lo1 && boundHi() == hi1);
            };
            const float lo0 = boundLo(), hi0 = boundHi();
            drag (xOf (lo0), xOf (lo0) + 30.0f);  // the lower end
            CHECK (boundLo() > lo0 && boundHi() == hi0);
            drag (xOf (boundHi()), xOf (boundHi()) + 30.0f);  // the upper end
            CHECK (boundHi() > hi0);
            const float lo2 = boundLo(), hi2 = boundHi();
            drag (xOf ((lo2 + hi2) * 0.5f), xOf ((lo2 + hi2) * 0.5f) + 30.0f);  // the whole bar: both ends move, the width stays
            CHECK (boundLo() > lo2 && boundHi() > hi2 && std::abs ((boundHi() - boundLo()) - (hi2 - lo2)) < 1.0e-4f);
            decay->moveBand (1.0f, 4.0f);  // back to what the checks below expect
            ed.refreshNow();
        }
        // a new choice of the macro keeps the range
        decay->applyContextChoice (1);
        ed.refreshNow();
        CHECK (session.document().fxMacroBindings[0].macro == 0 && session.document().fxMacroBindings[0].lo == 1.0f && session.document().fxMacroBindings[0].hi == 4.0f);
        // the binding is part of the patch and survives save and load
        const std::string state = stateOf (proc);
        CHECK (state.find ("\"setting\": \"reverb_decay_s\"") != std::string::npos && state.find ("\"formatVersion\": 3") != std::string::npos);
        SqnProcessor p2;
        p2.setStateInformation (state.data(), static_cast<int> (state.size()));
        CHECK (p2.session().document().fxMacroBindings == session.document().fxMacroBindings);

        // a switch (a combo) can be driven as well: above one half it is on
        on->applyContextChoice (2);
        ed.refreshNow();
        CHECK (on->isBound() && ! on->comboBox()->isEnabled() && on->preferredHeight() > ui::SettingControl::kHeight);
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 1, 0.2f }).ok);
        ed.refreshNow();
        CHECK (on->comboBox()->getSelectedId() == 1 && proc.getTailLengthSeconds() == 0.0);
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 1, 0.9f }).ok);
        ed.refreshNow();
        CHECK (on->comboBox()->getSelectedId() == 2 && proc.getTailLengthSeconds() > 0.5);

        // disconnect: the control reads its own value again, the row is as before, everything is undoable
        decay->applyContextChoice (20);
        on->applyContextChoice (20);
        ed.refreshNow();
        CHECK (! decay->isBound() && decay->slider()->isEnabled() && ! decay->rangeBand().isVisible() && decay->automationHint().isEmpty() && std::abs (decay->slider()->getValue() - 7.0) < 1.0e-6);
        CHECK (! on->isBound() && on->comboBox()->isEnabled() && session.document().fxMacroBindings.empty() && fx.getHeight() == baseHeight);
        ed.undo();
        ed.refreshNow();
        CHECK (on->isBound());
    }

    SQN_COVERS ("P2-7.18");
    // ---- effects: the cut-off knobs feel logarithmic (the same mapping as the host parameters), the value stays in Hz
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        ed.showTab (4);
        ed.refreshNow();
        for (const auto s : { sqn::Setting::DelayLowCut, sqn::Setting::DelayHighCut })
        {
            auto* sl = ed.effectsPanel().setting (s)->slider();
            const auto& si = sqn::settingInfo (s);
            CHECK (sl->getMinimum() == si.min && sl->getMaximum() == si.max);
            CHECK (s == sqn::Setting::DelayLowCut ? (sl->getMinimum() == 20.0 && sl->getMaximum() == 1000.0) : (sl->getMinimum() == 1000.0 && sl->getMaximum() == 20000.0));
            sl->setValue (std::sqrt (si.min * si.max), juce::sendNotificationSync);
            CHECKM (std::abs (sl->valueToProportionOfLength (sl->getValue()) - 0.5) < 1.0e-3, "%s: the geometric middle sits at %.4f", si.name, sl->valueToProportionOfLength (sl->getValue()));
            CHECK (std::abs (sl->proportionOfLengthToValue (0.5) - std::sqrt (si.min * si.max)) < 1.0e-3 * si.max);
            CHECK (std::abs (session.document().setting (s) - std::sqrt (si.min * si.max)) < 1.0e-9);  // stored in Hz
        }
        auto* mix = ed.effectsPanel().setting (sqn::Setting::DelayMix)->slider();
        CHECK (std::abs (mix->valueToProportionOfLength (0.5) - 0.5) < 1.0e-9);  // the others stay linear
    }

    SQN_COVERS_END ();
    // ---- morph and XY: the "Morph" tab
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        // four oscillators with different timbres and an envelope: sources for the pad and the nodes
        sqn::PatchDef d;
        d.name = "morph-test";
        d.slots = { { sqn::Role::Osc, "sin1(ph)", -1 }, { sqn::Role::Osc, "saw(ph) * 0.5", -1 }, { sqn::Role::Osc, "sqr(ph, 0.5) * 0.4", -1 },
                    { sqn::Role::Osc, "tri(ph)", -1 }, { sqn::Role::Amp, "min(t * 200.0, 1.0) * (gate + (1.0 - gate) * exp(-t_off * 30.0))", -1 } };
        CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (d))).ok);
        ed.showTab (2);
        ed.refreshNow();
        auto& mp = ed.morphPanel();
        shot (ed, "morph-tab-empty");
        layoutProblems (ed, "morph-empty", 960, 600);
        layoutProblems (ed, "morph-empty", 800, 500);
        ed.setSize (960, 600);
        ed.refreshNow();

        // XY pad: dragging the dot moves both host parameters as one step
        auto& pad = mp.pad();
        CHECK (pad.getWidth() >= 100 && pad.getTooltip().isNotEmpty());
        const size_t depth = session.undoDepth();
        proc.beginEdit();
        pad.setFromPoint (pad.pointForValue (0.2f, 0.9f));
        pad.setFromPoint (pad.pointForValue (0.25f, 0.75f));
        proc.endEdit();
        CHECK (std::abs (session.document().xy.x.value - 0.25f) < 1.0e-4f && std::abs (session.document().xy.y.value - 0.75f) < 1.0e-4f);
        CHECK (session.undoDepth() == depth + 1);
        float hostX = -1.0f, hostY = -1.0f;
        for (auto* hp : proc.hostParams())
        {
            if (hp->spec.id == "xy_x") hostX = hp->get();
            if (hp->spec.id == "xy_y") hostY = hp->get();
        }
        CHECK (std::abs (hostX - 0.25f) < 1.0e-3f && std::abs (hostY - 0.75f) < 1.0e-3f);  // the host sees the move
        ed.undo();
        CHECK (session.document().xy.x.value == 0.5f && session.document().xy.y.value == 0.5f);
        // targets: three of four do nothing, the fourth makes the pad blend
        for (int i = 0; i < 3; ++i)
            mp.cornerCombo (i).setSelectedId (10 + i, juce::sendNotificationSync);
        CHECK (! session.document().xy.corners);
        mp.cornerCombo (3).setSelectedId (13, juce::sendNotificationSync);
        ed.refreshNow();
        CHECK (session.document().xy.corners && session.document().xy.corner[3].ref == session.document().slots[3].id);
        CHECK (session.status().ok());
        const float xyRms = soundRms (proc, 48);
        CHECKM (xyRms > 0.003f, "the pad blends to silence (%.5f)", xyRms);
        CHECK (pad.hasTargets && mp.clearCornersButton().isEnabled());
        pad.setFromPoint (pad.pointForValue (1.0f, 1.0f));
        CHECK (session.document().xy.x.value == 1.0f && session.document().xy.y.value == 1.0f);
        shot (ed, "morph-tab-xy");
        mp.clearCornersButton().onClick();
        ed.refreshNow();
        CHECK (! session.document().xy.corners && ! mp.clearCornersButton().isEnabled());
        ed.undo();  // the clear
        ed.refreshNow();
        CHECK (session.document().xy.corners);

        // morph node 1: A alone does nothing, B completes it; the position slider moves; removing deletes the node, undo brings it back
        mp.sourceCombo (0, false).setSelectedId (10, juce::sendNotificationSync);
        CHECK (! session.document().morphs[0].present);
        mp.sourceCombo (0, true).setSelectedId (11, juce::sendNotificationSync);
        ed.refreshNow();
        CHECK (session.document().morphs[0].present && session.document().morphs[0].a.ref == session.document().slots[0].id && session.document().morphs[0].b.ref == session.document().slots[1].id);
        CHECK (session.status().ok());
        auto* pos = mp.positionControl (0);
        CHECK (pos != nullptr && pos->sliderRef().isEnabled());
        pos->sliderRef().onDragStart();
        pos->sliderRef().setValue (0.7, juce::sendNotificationSync);
        pos->sliderRef().onDragEnd();
        CHECK (std::abs (session.document().morphs[0].pos.value - 0.7f) < 1.0e-6f);
        // node 2 may read node 1 (a smaller number), node 1 may not offer itself
        ed.refreshNow();
        bool offersItself = false, offersNode1 = false;
        for (int i = 0; i < mp.sourceCombo (0, false).getNumItems(); ++i)
            offersItself = offersItself || mp.sourceCombo (0, false).getItemId (i) == 30;
        for (int i = 0; i < mp.sourceCombo (1, false).getNumItems(); ++i)
            offersNode1 = offersNode1 || mp.sourceCombo (1, false).getItemId (i) == 30;
        CHECK (! offersItself && offersNode1);
        mp.methodCombo (0).setSelectedId (2, juce::sendNotificationSync);  // parameter morph needs equal slots: a message, not a crash
        ed.refreshNow();
        CHECK (session.document().morphs[0].method == sqn::NodeMethod::Params);
        CHECK (! session.status().nodes.empty() && ed.statusText().contains ("SQN-P038") && ed.helpButtonVisible());
        shot (ed, "morph-tab-node-error");
        mp.methodCombo (0).setSelectedId (1, juce::sendNotificationSync);
        ed.refreshNow();
        CHECK (session.status().ok() && ! ed.statusText().contains ("SQN-"));
        shot (ed, "morph-tab-node");
        layoutProblems (ed, "morph-node", 800, 500);
        layoutProblems (ed, "morph-node", 960, 600);
        mp.removeButton (0).onClick();
        ed.refreshNow();
        CHECK (! session.document().morphs[0].present);
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().morphs[0].present);
    }
}

// The whole suite with the theme that is stored in the user settings (the editor loads it at its creation).

// ---- Package 6 "Formeleditor": syntax colours, completion by role, argument hint, hover help, Cmd-click, F1, the "Funktionen" panel.
std::vector<juce::String> popupNames (ui::FormulaAssist& a)
{
    std::vector<juce::String> n;
    for (int i = 0; i < a.completionPopup().count(); ++i)
        n.push_back (juce::String::fromUTF8 (a.completionPopup().item (i).name.c_str()));
    return n;
}
bool contains (const std::vector<juce::String>& v, const juce::String& s) { return std::find (v.begin(), v.end(), s) != v.end(); }


void formulaEditorTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    auto& assist = ed.formulaAssist();
    const juce::KeyPress undoKey ('z', juce::ModifierKeys::commandModifier, 0);
    const juce::KeyPress escKey (juce::KeyPress::escapeKey), tabKey (juce::KeyPress::tabKey), returnKey (juce::KeyPress::returnKey),
        downKey (juce::KeyPress::downKey), f1Key (juce::KeyPress::F1Key);
    CHECK (session.execute (sqn::AddSlot { 0, -1, sqn::SlotDoc { 0, "", sqn::Role::NoteIndex, "0" } }).ok);
    ed.refreshNow();
    CHECK (ed.slotList().rowCount() == 3);
    auto& osc = *ed.slotList().row (1);        // slot 2, role Osc
    auto& noteIndex = *ed.slotList().row (2);  // slot 3, role Note-Index
    auto& f = osc.formulaField();
    auto& fn = noteIndex.formulaField();
    CHECK (f.assist == &assist);
    const bool de = ui::lang() == sqn::Lang::De;
    auto shortOf = [&] (const char* name) { const auto* r = sqn::findReference (name); return juce::String::fromUTF8 (de ? r->shortDe : r->shortEn); };

    SQN_COVERS_END ();
    // ---- syntax colours: one colour per kind from the theme, the field's own text is not drawn
    {
        replaceFormula (osc, "sin(k1 * 2.5) + pi - ph");
        CHECK (f.syntaxColourAt (0) == ui::col::syntax (sqn::SyntaxKind::Function));
        CHECK (f.syntaxColourAt (4) == ui::col::syntax (sqn::SyntaxKind::Knob));
        CHECK (f.syntaxColourAt (9) == ui::col::syntax (sqn::SyntaxKind::Number));
        CHECK (f.syntaxColourAt (7) == ui::col::syntax (sqn::SyntaxKind::Operator));
        CHECK (f.syntaxColourAt (16) == ui::col::syntax (sqn::SyntaxKind::Constant));
        CHECK (f.syntaxColourAt (21) == ui::col::syntax (sqn::SyntaxKind::Input));
        CHECK (ui::col::syntax (sqn::SyntaxKind::Function) == ui::toColour (ui::theme().synFunction));
        CHECK (ui::col::syntax (sqn::SyntaxKind::Knob) == ui::toColour (ui::theme().synKnob));
        CHECK (f.findColour (juce::TextEditor::textColourId).isTransparent());
        assist.hide();
        const auto img = f.createComponentSnapshot (f.getLocalBounds(), false, 1.0f);
        CHECKM (pixelsNear (img, ui::col::syntax (sqn::SyntaxKind::Function), 12) > 5, "no pixel in the function colour");
        CHECKM (pixelsNear (img, ui::col::syntax (sqn::SyntaxKind::Number), 12) > 3 || ui::theme().synNumber == ui::theme().synInput, "no pixel in the number colour");
        waitForCommit (osc);
    }

    SQN_COVERS_END ();
    // ---- completion: after two letters, filtered by the role, with the one-liner from the reference
    {
        replaceFormula (osc, "f");
        CHECK (! assist.popupVisible());  // one letter
        typeInto (f, "r");
        CHECK (assist.popupVisible());
        auto names = popupNames (assist);
        CHECK (contains (names, "freq") && contains (names, "frac"));
        for (int i = 0; i < assist.completionPopup().count(); ++i)
            if (assist.completionPopup().item (i).name == "frac")
                CHECK (juce::String::fromUTF8 (assist.completionPopup().item (i).shortText.c_str()) == shortOf ("frac"));
        CHECK (assist.completionPopup().getWidth() > 200 && ed.getLocalBounds().contains (assist.completionPopup().getBounds()));
        CHECK (assist.completionPopup().getParentComponent() == &ed);
        shot (ed, "formula-completion");
        ed.slotViewport().setViewPosition (0, noteIndex.getY());  // nothing pops up for a field that is scrolled out of sight
        replaceFormula (noteIndex, "fr");  // Note-Index: no freq
        names = popupNames (assist);
        CHECK (assist.popupVisible() && contains (names, "frac") && ! contains (names, "freq"));
        replaceFormula (noteIndex, "xy");
        names = popupNames (assist);
        CHECK (contains (names, "xy_x") && ! contains (names, "xy") && ! contains (names, "morph1"));
        replaceFormula (noteIndex, "mo");
        names = popupNames (assist);
        CHECK (contains (names, "mod") && ! contains (names, "morph1"));
        replaceFormula (noteIndex, "s1");
        CHECK (! assist.popupVisible());  // no s1..s8 in the note index
        replaceFormula (noteIndex, "ph");
        names = popupNames (assist);
        CHECK (contains (names, "phi") && ! contains (names, "ph"));  // `ph` only in Osc
        ed.slotViewport().setViewPosition (0, 0);
        replaceFormula (osc, "ph");
        CHECK (contains (popupNames (assist), "ph"));
        replaceFormula (osc, "mo");
        names = popupNames (assist);
        CHECK (contains (names, "morph1") && contains (names, "morph4") && contains (names, "mod"));
        // not in the middle of a number, not for one letter
        replaceFormula (osc, "2e");
        CHECK (! assist.popupVisible());
        replaceFormula (osc, "1.5e");
        CHECK (! assist.popupVisible());
        replaceFormula (osc, "sin(tau * ph) + 2e");
        CHECK (! assist.popupVisible());
        replaceFormula (noteIndex, "0");  // the tries above must not leave an error behind in this slot
        waitForCommit (noteIndex);
    }

    SQN_COVERS ("P2-4.2", "P2-4.4");
    // ---- keys: Up/Down choose, Esc closes (and the text stays), Tab and Enter insert with brackets
    {
        replaceFormula (osc, "si");
        CHECK (assist.popupVisible() && assist.completionPopup().selected() == 0);
        CHECK (f.keyPressed (downKey) && assist.completionPopup().selected() == 1);
        CHECK (f.keyPressed (juce::KeyPress (juce::KeyPress::upKey)) && assist.completionPopup().selected() == 0);
        CHECK (f.keyPressed (escKey));
        CHECK (! assist.popupVisible() && f.getText() == "si");
        CHECK (f.keyPressed (tabKey) && f.getText() == "si");  // no popup: Tab is consumed, not passed to the host
        typeInto (f, "n");
        CHECK (assist.popupVisible());  // typing opens it again
        replaceFormula (osc, "2 * cl");
        CHECK (f.keyPressed (tabKey));
        CHECK (f.getText() == "2 * clamp()" && f.getCaretPosition() == 10 && ! assist.popupVisible());
        CHECK (assist.hintVisible() && assist.hint().sigText() == "clamp(x, lo, hi)" && assist.hint().argText() == "x");
        shot (ed, "formula-hint");
        typeInto (f, "k1, ");
        CHECK (assist.hint().argText() == "lo");
        typeInto (f, "0.0, ");
        CHECK (assist.hint().argText() == "hi");
        typeInto (f, "1.0");
        CHECK (f.getText() == "2 * clamp(k1, 0.0, 1.0)");
        waitForCommit (osc);
        CHECKM (session.document().slots[1].formula == "2 * clamp(k1, 0.0, 1.0)" && session.status().ok(), "doc '%s' ok %d", session.document().slots[1].formula.c_str(), session.status().ok() ? 1 : 0);  // the commit path works as before
        f.setCaretPosition (f.getText().length());
        assist.hide();
        // nested brackets: the innermost call
        replaceFormula (osc, "clamp(sin(tau * ph), 0.0, mi");
        CHECK (assist.popupVisible());  // min / mix... : the list comes first
        CHECK (f.keyPressed (returnKey));
        CHECKM (! f.getText().contains ("\n") && f.getText() == "clamp(sin(tau * ph), 0.0, min()", "text '%s'", f.getText().toRawUTF8());
        CHECK (assist.hint().sigText() == "min(a, b)" && assist.hint().argText() == "a");
        replaceFormula (osc, "clamp(sin(tau * ");
        CHECK (assist.hintVisible() && assist.hint().sigText() == "sin(x)" && assist.hint().argText() == "x");
        replaceFormula (osc, "mod(1.0, 2.0, 3.0");
        CHECK (assist.hintVisible() && assist.hint().argText().isEmpty());  // too many arguments: nothing highlighted
        replaceFormula (osc, "sin(tau)");
        f.setCaretPosition (f.getText().length());
        f.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
        CHECK (! assist.hintVisible());  // behind the closing bracket
        waitForCommit (osc);
    }

    SQN_COVERS_END ();
    // ---- the keys of Phase 1 (rows 3.1-3.8): ^, space and brackets still arrive, Cmd+Z stays with the patch history
    {
        replaceFormula (osc, "sin(tau * ph)");
        waitForCommit (osc);
        const std::string before = session.document().slots[1].formula;
        replaceFormula (osc, "k1 ^ 2");
        CHECK (f.getText() == "k1 ^ 2");
        f.insertTextAtCaret (juce::String::charToString (0x5e));  // a dead key arrives as inserted text, not as a key press
        CHECK (f.getText() == "k1 ^ 2^");
        typeInto (f, " + ta");
        CHECK (assist.popupVisible());
        CHECK (f.keyPressed (undoKey));  // with the list open: to the patch history, not to the field and not to the list
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == before && f.getText() == juce::String (before));
        CHECK (! f.getText().contains ("tanh"));
        waitForCommit (osc);
    }

    SQN_COVERS ("P2-4.5", "P2-4.6", "P2-4.7", "P1-4.3");
    // ---- hover help: signature, one-liner, unit, and the "?" line; Cmd-click and F1 open the help page
    {
        replaceFormula (osc, "0.5 * clamp(k12, 0.0, 1.0)");
        waitForCommit (osc);
        const auto tip = f.hoverTextAt (8);
        CHECK (tip.contains ("clamp(x, lo, hi)") && tip.contains (shortOf ("clamp")));
        CHECK (tip.contains (tr (Text::formula_hover_unit, { { "unit", juce::String::fromUTF8 (de ? sqn::findReference ("clamp")->unitDe : sqn::findReference ("clamp")->unitEn) } })));
        CHECK (tip.contains ("?") && tip.contains ("F1"));
        CHECK (f.hoverTextAt (0).isEmpty() && f.hoverTextAt (4).isEmpty());  // a number and a space
        CHECK (f.hoverTextAt (f.getText().indexOf ("k12") + 1).contains ("k1"));
        CHECK (f.getTooltip().isEmpty());  // the mouse is not over the field
        CHECK (ed.helpPanel() == nullptr);
        CHECK (! f.commandClickAt (0));    // a number: a normal click
        CHECK (f.commandClickAt (8));
        CHECK (ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == "reference/clamp.md");
        ed.closeHelp();
        CHECK (ed.helpPanel() == nullptr);
        f.setCaretPosition (f.getText().indexOf ("k12") + 1);
        CHECK (f.keyPressed (f1Key));
        CHECK (ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == "reference/k.md");
        ed.closeHelp();
        f.setCaretPosition (f.getText().indexOf ("0.0") + 1);  // on a number inside the call: the page of the call
        CHECK (f.keyPressed (f1Key) && ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == "reference/clamp.md");
        ed.closeHelp();
        f.setCaretPosition (0);
        CHECK (! f.keyPressed (f1Key) && ed.helpPanel() == nullptr);  // nothing to show: the key is not taken
    }

    SQN_COVERS ("P2-4.8");
    // ---- the "Funktionen" panel: search, role, order, insert at the caret
    {
        replaceFormula (osc, "1 + ");
        f.setCaretPosition (f.getText().length());
        assist.hide();
        ed.showTab (3);
        pump (50);
        auto& panel = ed.functionPanel();
        panel.refresh();
        CHECK (panel.isShowing() || panel.isVisible());
        CHECK (panel.roleLineText() == tr (Text::functions_for_slot, { { "n", "2" }, { "role", ui::roleDisplayName (sqn::Role::Osc) } }));
        CHECK (panel.rowCount() > 60);
        CHECK (panel.rowInfo (0).header && panel.rowInfo (0).title == juce::String::fromUTF8 (de ? sqn::kReferenceGroups[0].nameDe : sqn::kReferenceGroups[0].nameEn));
        // group headers appear in the order of functions.json; what does not apply to the role comes last, greyed out with the reason
        int lastGroup = -1, headers = 0, greyHeaders = 0;
        for (int i = 0; i < panel.rowCount(); ++i)
        {
            const auto r = panel.rowInfo (i);
            if (! r.header)
            {
                CHECK (r.title.isNotEmpty() && r.detail.isNotEmpty() && r.ref != nullptr);
                continue;
            }
            ++headers;
            if (! r.enabled)
            {
                ++greyHeaders;
                CHECK (r.title == tr (Text::functions_not_for_role, { { "role", ui::roleDisplayName (sqn::Role::Osc) } }));
                continue;
            }
            int g = -1;
            for (int k = 0; k < sqn::kReferenceGroupCount; ++k)
                if (r.title == juce::String::fromUTF8 (de ? sqn::kReferenceGroups[k].nameDe : sqn::kReferenceGroups[k].nameEn))
                    g = k;
            CHECKM (g > lastGroup, "group order: %s", r.title.toRawUTF8());
            lastGroup = g;
        }
        CHECK (headers > 8 && greyHeaders == 1);
        int xRow = -1, phRow = -1, clampRow = -1;
        for (int i = 0; i < panel.rowCount(); ++i)
        {
            const auto r = panel.rowInfo (i);
            if (r.ref == nullptr)
                continue;
            if (juce::String (r.ref->name) == "x") xRow = i;
            if (juce::String (r.ref->name) == "ph") phRow = i;
            if (juce::String (r.ref->name) == "clamp") clampRow = i;
        }
        CHECK (xRow > phRow && phRow > 0 && clampRow > 0);
        CHECK (! panel.rowInfo (xRow).enabled && panel.rowInfo (xRow).detail.contains ("Shaper") && panel.rowInfo (phRow).enabled);
        CHECK (! panel.clickRow (xRow) && f.getText() == "1 + ");  // greyed out: nothing happens
        CHECK (panel.tooltipForRow (clampRow).contains (shortOf ("clamp")) && panel.tooltipForRow (xRow).contains ("Shaper"));
        shot (ed, "functions-panel");
        CHECK (panel.clickRow (clampRow));
        CHECK (f.getText() == "1 + clamp()" && f.getCaretPosition() == 10);
        CHECK (assist.hintVisible() && assist.hint().argText() == "x");
        CHECK (ed.currentTab() == 3);
        waitForCommit (osc);
        CHECK (session.document().slots[1].formula == "1 + clamp()");  // the click goes through the same commit as typing
        // search
        panel.searchField().setText (de ? "klemm" : "clamps", true);
        pump (20);
        int found = 0;
        bool clampFound = false;
        for (int i = 0; i < panel.rowCount(); ++i)
            if (! panel.rowInfo (i).header)
            {
                ++found;
                clampFound |= juce::String (panel.rowInfo (i).ref->name) == "clamp";
            }
        CHECK (clampFound && found >= 1 && found < 8);
        shot (ed, "functions-panel-search");
        panel.searchField().setText ("zzzzqq", true);
        pump (20);
        CHECK (panel.rowCount() == 0);
        panel.searchField().setText ("", true);
        pump (20);
        CHECK (panel.rowCount() > 60);
        // the role of the active field decides: in the Note-Index `freq` is greyed out, `frac` is not
        replaceFormula (noteIndex, "0");
        assist.hide();
        panel.refresh();
        CHECK (panel.roleLineText() == tr (Text::functions_for_slot, { { "n", "3" }, { "role", ui::roleDisplayName (sqn::Role::NoteIndex) } }));
        int freqRow = -1, fracRow = -1, s1Row = -1;
        for (int i = 0; i < panel.rowCount(); ++i)
        {
            const auto r = panel.rowInfo (i);
            if (r.ref == nullptr) continue;
            if (juce::String (r.ref->name) == "freq") freqRow = i;
            if (juce::String (r.ref->name) == "frac") fracRow = i;
            if (juce::String (r.ref->name) == "s") s1Row = i;
        }
        CHECK (freqRow > 0 && ! panel.rowInfo (freqRow).enabled && panel.rowInfo (fracRow).enabled && ! panel.rowInfo (s1Row).enabled);
        const auto before = fn.getText();
        CHECK (! panel.clickRow (freqRow) && fn.getText() == before);
        CHECK (panel.clickRow (fracRow) && fn.getText() == "0frac()");
        // the panel works without a focused field too: it uses the first slot
        ed.showTab (0);
        waitForCommit (noteIndex);
    }

    SQN_COVERS_END ();
    // ---- layout in the two window sizes with the panel and the popup open
    for (auto [w, h] : { std::pair { 960, 600 }, std::pair { 800, 500 } })
    {
        ed.setSize (w, h);
        ed.showTab (3);
        ed.refreshNow();
        pump (50);
        ed.functionPanel().refresh();
        juce::StringArray problems;
        checkLayout (ed, problems, "functions-panel " + juce::String (w) + "x" + juce::String (h));
        for (auto& p : problems)
            std::printf ("  LAYOUT %s\n", p.toRawUTF8());
        CHECKM (problems.isEmpty(), "%d layout problems (functions panel %dx%d)", problems.size(), w, h);
        shot (ed, (std::string ("functions-panel-") + std::to_string (w) + "x" + std::to_string (h)).c_str());
        ed.showTab (0);
        auto& ff = ed.slotList().row (1)->formulaField();
        replaceFormula (*ed.slotList().row (1), "clamp(si");
        CHECK (assist.popupVisible() && ed.getLocalBounds().contains (assist.completionPopup().getBounds()));
        shot (ed, (std::string ("formula-completion-") + std::to_string (w) + "x" + std::to_string (h)).c_str());
        CHECK (ff.keyPressed (escKey));
        CHECK (assist.hintVisible() && ed.getLocalBounds().contains (assist.hint().getBounds()));
        shot (ed, (std::string ("formula-hint-") + std::to_string (w) + "x" + std::to_string (h)).c_str());
        assist.hide();
        waitForCommit (*ed.slotList().row (1));
    }
    ed.setSize (960, 600);
}


// ---- Package 7 "Kurvenanzeige je Rolle": one curve per slot, handles that move knobs (one undo step per drag), nothing computed or drawn while hidden.
void shotComponent (juce::Component& c, const char* name)
{
    if (shotDir == juce::File())
        return;
    shotDir.createDirectory();
    const auto f = shotDir.getChildFile (juce::String::formatted ("%02d-", ++shotNo) + name + ".png");
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), out);
}

// ---- Slot legend: inputs and output per role, from the reference catalog; toggle, default in the gear menu, insert by click, fits at both sizes.
const char* legendRoleKey (sqn::Role r)
{
    static const char* keys[] = { "Osc", "Pitch", "Amp", "Filter", "Shaper", "Gate", "NoteIndex" };
    return keys[static_cast<int> (r)];
}

// The names the legend must list for a role, taken from the catalog on its own (not from the legend code): inputs without s, morph and xy.
std::vector<juce::String> expectedLegendNames (sqn::Role role)
{
    std::vector<juce::String> out;
    for (const auto& r : sqn::kReferenceCatalog)
    {
        if (std::strcmp (r.kind, "input") != 0 || std::strcmp (r.name, "s") == 0 || std::strcmp (r.name, "morph") == 0 || std::strcmp (r.name, "xy") == 0)
            continue;
        const juce::String list = juce::String ("|") + r.roles + "|";
        if (std::strcmp (r.roles, "all") == 0 || list.contains (juce::String ("|") + legendRoleKey (role) + "|"))
            out.push_back (juce::String::fromUTF8 (r.display));
    }
    return out;
}

// The slot list grows past the fold through the normal paths (a legend click, a new slot), with no extra layout call: the list must
// get narrower by the scrollbar, or the scrollbar covers the right edge of every row (the remove buttons).
void scrollbarTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::UserSettings::set ("slot_legends", "0");
    sqn::Document d;
    for (const auto r : { sqn::Role::Amp, sqn::Role::Osc })
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = r;
        sd.formula = r == sqn::Role::Amp ? "gate" : "sin(tau * ph)";
        d.slots.push_back (sd);
    }
    session.load (d);
    ed.setSize (960, 600);
    ed.refreshNow();
    auto& sv = ed.slotViewport();
    auto& list = ed.slotList();
    auto fits = [&] (const char* when)
    {
        const auto* content = sv.getViewedComponent();
        if (content->getHeight() > sv.getHeight())
            CHECKM (content->getWidth() + sv.getScrollBarThickness() <= sv.getWidth(), "%s: list %d + scrollbar %d > viewport %d", when, content->getWidth(), sv.getScrollBarThickness(), sv.getWidth());
        else
            CHECKM (content->getWidth() == sv.getWidth(), "%s: list %d, viewport %d without scrollbar", when, content->getWidth(), sv.getWidth());
        for (int i = 0; i < list.rowCount(); ++i)
            CHECKM (list.row (i)->getRight() <= content->getWidth(), "%s: row %d reaches under the scrollbar", when, i);
    };
    CHECK (sv.getViewedComponent()->getHeight() <= sv.getHeight());
    fits ("two slots");
    for (int i = 0; i < 2; ++i)  // two legends: the list now overflows
    {
        const int was = list.row (i)->getHeight();
        list.row (i)->legendButton().triggerClick();
        pumpUntil ([&] { return list.row (i)->getHeight() > was; }, 3000);
    }
    CHECK (sv.getViewedComponent()->getHeight() > sv.getHeight());
    fits ("legends open");
    shot (ed, "scrollbar-legends");
    for (int i = 0; i < 2; ++i)  // closed again: the full width comes back
    {
        const int was = list.row (i)->getHeight();
        list.row (i)->legendButton().triggerClick();
        pumpUntil ([&] { return list.row (i)->getHeight() < was; }, 3000);
    }
    fits ("legends closed");
    for (int i = 0; i < 4; ++i)  // new slots through the session, as the add button does: the async refresh lays out once
    {
        session.execute (sqn::AddSlot { 0, -1, sqn::SlotDoc { 0, "", sqn::Role::Shaper, "x" } });
        pump (80);
    }
    CHECK (sv.getViewedComponent()->getHeight() > sv.getHeight());
    fits ("six slots");
    shot (ed, "scrollbar-six-slots");
    for (const auto& sz : { std::pair { 800, 500 }, std::pair { 1400, 900 }, std::pair { 960, 600 } })  // window size and zoom change the viewport
    {
        ed.setSize (sz.first, sz.second);
        pump (80);
        fits ("resized");
    }
}

// Maxx, 22.12.2026: the curve is half the row (150..460 px) and the formula + curve block is 120 px high, so envelope handles are easier to set.
void slotBlockSizeTests()
{
    SQN_COVERS_END ();  // no row: "gut einstellbar" and "lesbar" of 10.21 are the owner's judgement, the checks stay
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::UserSettings::set ("slot_legends", "0");
    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "sin(tau * ph)" },
                                                       { sqn::Role::Amp, "min(t * 200, 1) * k2 * (gate + (1 - gate) * exp(-t_off * k1)) + 0.0 * (1.0 + 2.0 + 3.0 + 4.0 + 5.0 + 6.0 + 7.0 + 8.0 + 9.0 + 10.0 + 11.0 + 12.0 + 13.0 + 14.0 + 15.0 + 16.0 + 17.0 + 18.0 + 19.0 + 20.0)" },
                                                       { sqn::Role::Shaper, "x" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    const float vals[2] = { 8.0f, 0.3f }, mins[2] = { 1.0f, 0.0f }, maxs[2] = { 60.0f, 1.0f };
    for (int k = 0; k < 2; ++k)
    {
        auto& kn = d.knobs[static_cast<size_t> (k)];
        kn.value = kn.def = vals[k];
        kn.min = mins[k];
        kn.max = maxs[k];
    }
    session.load (d);
    CHECK (ui::SlotRow::kBlockHeight == 120 && ui::SlotRow::kHeight == 220);
    CHECK (ui::SlotRow::curveWidthFor (100) == 150 && ui::SlotRow::curveWidthFor (600) == 300 && ui::SlotRow::curveWidthFor (2000) == 460);
    for (const auto& sz : { std::pair { 800, 500 }, std::pair { 960, 600 }, std::pair { 1400, 900 } })
    {
        ed.setSize (sz.first, sz.second);
        ed.refreshNow();
        pump (80);
        const juce::String where = juce::String (sz.first) + "x" + juce::String (sz.second);
        auto& sv = ed.slotViewport();
        auto& list = ed.slotList();
        const auto* content = sv.getViewedComponent();
        std::printf ("  SLOT-BLOCK %s: list %d, row %d\n", where.toRawUTF8(), content->getWidth(), list.row (1)->getWidth());
        CHECKM (content->getHeight() <= sv.getHeight() || content->getWidth() + sv.getScrollBarThickness() <= sv.getWidth(), "%s: list under the scrollbar", where.toRawUTF8());
        for (int i = 0; i < list.rowCount(); ++i)
        {
            auto* row = list.row (i);
            const int expectW = ui::SlotRow::curveWidthFor (row->getWidth() - 16);
            auto& cv = row->curveView();
            auto& fo = row->formulaField();
            CHECKM (cv.getWidth() == expectW && cv.getWidth() >= 150 && cv.getWidth() <= 460, "%s row %d: curve %d, expected %d", where.toRawUTF8(), i, cv.getWidth(), expectW);
            CHECKM (cv.getHeight() == 120 && fo.getHeight() == 120, "%s row %d: block heights curve %d formula %d", where.toRawUTF8(), i, cv.getHeight(), fo.getHeight());
            CHECKM (fo.getWidth() == row->getWidth() - 16 - expectW - 6, "%s row %d: formula width %d", where.toRawUTF8(), i, fo.getWidth());
            CHECKM (! fo.getBounds().intersects (cv.getBounds()), "%s row %d: formula and curve overlap", where.toRawUTF8(), i);
            CHECKM (cv.getRight() <= row->getWidth() - 8 && row->getRight() <= content->getWidth(), "%s row %d: reaches under the scrollbar", where.toRawUTF8(), i);
            CHECKM (row->getHeight() == ui::SlotRow::kHeight, "%s row %d: height %d", where.toRawUTF8(), i, row->getHeight());
        }
        // the viewport (and so every row) does not touch the header buttons
        const auto svb = ed.getLocalArea (&sv, sv.getLocalBounds());
        for (int b = 0; b < 5; ++b)
            if (ed.headerButton (b).isVisible())
                CHECKM (! svb.intersects (ed.getLocalArea (ed.headerButton (b).getParentComponent(), ed.headerButton (b).getBounds())), "%s: header button %d overlaps the slot list", where.toRawUTF8(), b);
        // the long formula (row 1) wraps inside the field: all of it is reachable (scrolled or shown), nothing is cut at the right edge
        auto& longF = list.row (1)->formulaField();
        CHECKM (longF.getTextWidth() <= longF.getWidth(), "%s: wrapped formula is wider than its field (%d > %d)", where.toRawUTF8(), longF.getTextWidth(), longF.getWidth());
        shot (ed, ("slot-block-" + where).toRawUTF8());
    }
    // a handle drag still maps one to one at the new size
    ed.setSize (960, 600);
    ed.refreshNow();
    pump (80);
    auto& view = ed.slotList().row (1)->curveView();
    const auto& c = view.curve();
    CHECK (c.valid && c.handles.size() >= 2);
    int susH = -1;
    for (int i = 0; i < static_cast<int> (c.handles.size()); ++i)
        if (c.handles[static_cast<size_t> (i)].knob == 1)
            susH = i;
    CHECK (susH >= 0);
    if (susH >= 0)
    {
        const auto hp = view.handlePosition (susH);
        CHECK (view.plotArea().expanded (1.0f).contains (hp));
        CHECK (view.startDrag (hp));
        view.dragTo ({ hp.x, hp.y - 10.0f });
        CHECKM (std::abs (view.handlePosition (susH).y - (hp.y - 10.0f)) < 1.0f, "handle is %.2f px off the pointer", static_cast<double> (std::abs (view.handlePosition (susH).y - (hp.y - 10.0f))));
        view.endDrag();
        CHECK (session.document().knobs[1].value > 0.3f);
    }
    SQN_COVERS_END ();
}

void legendTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::UserSettings::set ("slot_legends", "0");

    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "k1 * sin(tau * ph)" }, { sqn::Role::Pitch, "k2 * beat" }, { sqn::Role::Shaper, "tanh(x * k3)" },
                                                       { sqn::Role::Filter, "k4 * 12" }, { sqn::Role::Amp, "gate * k5" }, { sqn::Role::Gate, "beat_frac < k6" },
                                                       { sqn::Role::NoteIndex, "floor(beat * k7)" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    d.slots[1].name = "Vibrato";
    session.load (d);
    ed.setSize (960, 600);
    ed.refreshNow();
    auto& list = ed.slotList();
    CHECK (list.rowCount() == 7);
    auto toggleLegend = [&] (int row)  // a click on the real button: the click message is asynchronous
    {
        const int was = list.row (row)->getHeight();
        list.row (row)->legendButton().triggerClick();
        pumpUntil ([&] { return list.row (row)->getHeight() != was; }, 3000);
    };

    SQN_COVERS ("P2-4.9");
    // ---- hidden by default: no legend, the row keeps its height
    for (int i = 0; i < 7; ++i)
    {
        auto* row = list.row (i);
        CHECK (! row->legendShown() && ! row->legend().isVisible() && row->getHeight() == ui::SlotRow::kHeight);
        CHECK (row->legendButton().getWidth() >= 18 && row->legendButton().getHeight() >= 18 && row->legendButton().getTooltip().isNotEmpty());
    }

    SQN_COVERS ("P2-4.9");
    // ---- show one: the row grows by the legend, the legend lies inside the row and does not overlap the formula or the options
    const int listBefore = list.getHeight();
    toggleLegend (0);
    ed.refreshNow();
    CHECK (list.row (0)->legendShown() && list.row (0)->legend().isVisible() && ! list.row (1)->legendShown());
    CHECK (list.row (0)->getHeight() > ui::SlotRow::kHeight + 40);
    CHECK (list.getHeight() > listBefore);
    CHECK (list.row (0)->getLocalBounds().contains (list.row (0)->legend().getBounds()));
    CHECK (list.row (0)->legend().getY() >= list.row (0)->formulaField().getBottom());
    CHECK (list.row (1)->getY() == list.row (0)->getBottom());  // the rows below moved down
    CHECK (list.row (0)->legend().getHeight() == list.row (0)->legend().heightFor (list.row (0)->legend().getWidth()));
    {
        std::vector<juce::String> headings;
        for (const auto& e : list.row (0)->legend().content())
            if (e.kind == ui::SlotLegend::Entry::Kind::Heading)
                headings.push_back (e.text);
        const juce::String in = juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? "Eing\xc3\xa4nge" : "Inputs"), out = ui::lang() == sqn::Lang::De ? "Ausgang" : "Output";
        CHECKM (headings.size() == 2 && headings.front().startsWith (in) && headings.back().startsWith (out), "%d headings", static_cast<int> (headings.size()));
    }
    toggleLegend (0);
    ed.refreshNow();
    CHECK (! list.row (0)->legendShown() && list.row (0)->getHeight() == ui::SlotRow::kHeight);

    SQN_COVERS ("P2-4.11");
    // ---- every role lists exactly the inputs of the catalog, the slots before it and its own output
    for (int i = 0; i < 7; ++i)
        toggleLegend (i);
    ed.refreshNow();
    for (int i = 0; i < 7; ++i)
    {
        const auto role = session.document().slots[static_cast<size_t> (i)].role;
        const auto& entries = list.row (i)->legend().content();
        std::vector<juce::String> names;
        int slotEntries = 0, outputs = 0, none = 0;
        juce::String noneText;
        for (const auto& e : entries)
        {
            if (e.kind == ui::SlotLegend::Entry::Kind::Output)
            {
                ++outputs;
                const auto* ro = sqn::findRoleOutput (legendRoleKey (role));
                const auto text = juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? ro->textDe : ro->textEn).replace ("`", "");
                CHECKM (e.text == text && e.name == ui::roleDisplayName (role), "output text of slot %d", i + 1);
                CHECK (e.unit.contains (juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? ro->unitDe : ro->unitEn)));
            }
            else if (e.kind == ui::SlotLegend::Entry::Kind::Input)
            {
                if (e.name.startsWith ("s") && e.name.length() == 2 && juce::CharacterFunctions::isDigit (e.name[1]) && e.insert.isNotEmpty())
                {
                    ++slotEntries;
                    CHECKM (e.name == "s" + juce::String (slotEntries), "earlier slots in order (slot %d)", i + 1);
                }
                else if (e.insert.isEmpty())
                    ++none, noneText = e.text;
                else if (! e.name.startsWith ("morph") && e.name != "xy")
                    names.push_back (e.name);
            }
        }
        const auto expected = expectedLegendNames (role);
        CHECKM (names == expected, "inputs of slot %d (%s): %d listed, %d expected", i + 1, legendRoleKey (role), static_cast<int> (names.size()), static_cast<int> (expected.size()));
        CHECKM (outputs == 1, "slot %d has one output entry", i + 1);
        if (role == sqn::Role::NoteIndex)
            CHECK (slotEntries == 0 && none == 1);  // cannot read slots: "none"
        else
            CHECKM (slotEntries == i && none == (i == 0 ? 1 : 0), "slot %d lists %d earlier slots", i + 1, slotEntries);
        if (none == 1)  // "none" says why
            CHECKM (noneText == tr (role == sqn::Role::NoteIndex ? Text::legend_slots_none_note_index : Text::legend_slots_none_first) && noneText.contains (":"), "slot %d: '%s'", i + 1, noneText.toRawUTF8());
    }
    // roles that must (not) read x and ph, checked by name as well
    auto hasName = [&] (int row, const char* n)
    {
        for (const auto& e : list.row (row)->legend().content())
            if (e.kind == ui::SlotLegend::Entry::Kind::Input && e.name == n)
                return true;
        return false;
    };
    CHECK (hasName (0, "ph") && ! hasName (0, "x") && hasName (2, "x") && ! hasName (2, "ph") && ! hasName (1, "ph") && hasName (0, "freq") && ! hasName (6, "freq"));
    CHECK (! hasName (0, "s1") && hasName (1, "s1") && hasName (2, "s2") && hasName (5, "s5") && ! hasName (5, "s6"));
    {
        // the earlier slot is named with its role and its own name
        juce::String s1text;
        for (const auto& e : list.row (2)->legend().content())
            if (e.name == "s2")
                s1text = e.text;
        CHECK (s1text.contains (ui::roleDisplayName (sqn::Role::Pitch)) && s1text.contains ("Vibrato"));
    }

    SQN_COVERS ("P2-4.10");
    // ---- a role change rewrites the legend
    {
        const auto before = list.row (0)->legend().content();
        auto outputName = [&]
        {
            for (const auto& e : list.row (0)->legend().content())
                if (e.kind == ui::SlotLegend::Entry::Kind::Output)
                    return e.name + " / " + e.text;
            return juce::String();
        };
        const auto oscOutput = outputName();
        session.execute (sqn::SetRole { session.document().slots[0].id, sqn::Role::Shaper });
        ed.refreshNow();
        CHECK (list.row (0)->legend().content() != before && hasName (0, "x") && ! hasName (0, "ph"));
        const auto shaperOutput = outputName();
        CHECK (shaperOutput.startsWith (ui::roleDisplayName (sqn::Role::Shaper)) && shaperOutput != oscOutput);
        session.execute (sqn::SetRole { session.document().slots[0].id, sqn::Role::Amp });
        ed.refreshNow();
        const auto* amp = sqn::findRoleOutput (legendRoleKey (sqn::Role::Amp));
        CHECK (! hasName (0, "x") && ! hasName (0, "ph") && outputName() != shaperOutput);
        CHECK (outputName() == ui::roleDisplayName (sqn::Role::Amp) + " / " + juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? amp->textDe : amp->textEn).replace ("`", ""));
        session.execute (sqn::SetRole { session.document().slots[0].id, sqn::Role::Osc });
        ed.refreshNow();
        CHECK (hasName (0, "ph") && ! hasName (0, "x"));
    }

    SQN_COVERS_END ();
    // ---- a morph node and the pad show up for the slots that may read them, not for the others
    {
        sqn::Document m = session.document();
        m.morphs[0].present = true;
        m.morphs[0].a.ref = m.slots[0].id;
        m.morphs[0].b.ref = m.slots[2].id;  // the node sits behind slot 3
        session.load (m);
        ed.refreshNow();
        CHECK (hasName (3, "morph1") && hasName (5, "morph1") && ! hasName (2, "morph1") && ! hasName (0, "morph1") && ! hasName (6, "morph1"));
        sqn::Document n = session.document();
        n.morphs[0] = {};
        session.load (n);
        ed.refreshNow();
        CHECK (! hasName (3, "morph1"));
    }

    SQN_COVERS ("P2-4.12");
    // ---- a click on a name writes it into the formula at the cursor, like typing: one undo step after the pause
    {
        auto* row = list.row (3);
        const auto formulaBefore = session.document().slots[3].formula;
        const auto depth = session.undoDepth();
        row->formulaField().setCaretPosition (row->formulaField().getText().length());
        CHECK (row->legend().clickName ("freq"));
        CHECK (row->formulaField().getText() == juce::String (formulaBefore) + "freq");
        pumpUntil ([&] { return session.document().slots[3].formula != formulaBefore; }, 2000);
        CHECK (session.document().slots[3].formula == formulaBefore + "freq");
        CHECK (session.undoDepth() == depth + 1);
        session.undo();
        ed.refreshNow();
        CHECK (session.document().slots[3].formula == formulaBefore);
        CHECK (! row->legend().clickName ("nonsense"));
    }

    SQN_COVERS ("P2-4.14");
    // ---- fits at both window sizes at 100 %: nothing overlaps, nothing sticks out, the legend is as high as its text needs
    for (auto size : { juce::Point<int> (960, 600), juce::Point<int> (800, 500) })
    {
        ed.setSize (size.x, size.y);
        ed.refreshNow();
        pump (50);
        CHECK (ed.zoomPercent() == 100);
        for (int i = 0; i < 7; ++i)
        {
            auto* row = list.row (i);
            const auto& lg = row->legend();
            CHECKM (lg.getWidth() > 300 && lg.getHeight() == lg.heightFor (lg.getWidth()), "legend %d: %d x %d", i + 1, lg.getWidth(), lg.getHeight());
            CHECK (row->getLocalBounds().contains (lg.getBounds()));
            CHECK (lg.getBottom() <= row->getHeight() - 24);  // the options row stays below it
            CHECK (row->getBottom() <= list.getHeight());
        }
        layoutProblems (ed, "legend", size.x, size.y);
    }
    ed.setSize (960, 600);
    ed.refreshNow();
    shotComponent (list, "legend-all-roles");
    for (int i = 1; i < 7; ++i)
        toggleLegend (i);
    ed.refreshNow();
    shot (ed, "legend-osc");
    toggleLegend (0);
    ed.refreshNow();

    SQN_COVERS ("P2-4.13");
    // ---- the gear menu sets the default for all slots, the toggle of a slot overrides it for the session
    {
        for (int i = 0; i < 7; ++i)
            CHECK (! list.row (i)->legendShown());  // (all hidden again)
        int itemTicked = -1;
        {
            const auto menu = ed.buildSettingsMenu();
            juce::PopupMenu::MenuItemIterator it (menu);
            while (it.next())
                if (it.getItem().itemID == 4)
                    itemTicked = it.getItem().isTicked ? 1 : 0;
        }
        CHECK (itemTicked == 0);
        ed.applySettingsChoice (4);
        ed.refreshNow();
        CHECK (ui::UserSettings::get ("slot_legends") == "1" && list.legendDefault());
        for (int i = 0; i < 7; ++i)
            CHECK (list.row (i)->legendShown());
        toggleLegend (2);  // this one is hidden for the session
        ed.refreshNow();
        CHECK (! list.row (2)->legendShown() && list.row (3)->legendShown());
        // a new slot follows the default, the hidden one stays hidden when the list is rebuilt
        session.execute (sqn::MoveSlot { session.document().slots[6].id, 5 });
        ed.refreshNow();
        CHECK (! list.row (2)->legendShown() && list.row (5)->legendShown());
        int ticked = -1;
        {
            const auto menu = ed.buildSettingsMenu();
            juce::PopupMenu::MenuItemIterator it (menu);
            while (it.next())
                if (it.getItem().itemID == 4)
                    ticked = it.getItem().isTicked ? 1 : 0;
        }
        CHECK (ticked == 1);
        ed.applySettingsChoice (4);  // off: the default is for all slots again
        ed.refreshNow();
        CHECK (ui::UserSettings::get ("slot_legends") == "0");
        for (int i = 0; i < 7; ++i)
            CHECK (! list.row (i)->legendShown());
    }
    // the stored default is read when the list is built
    ui::UserSettings::set ("slot_legends", "1");
    {
        SqnProcessor proc2;
        proc2.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base2 (openEditor (proc2));
        auto& ed2 = static_cast<SqnEditor&> (*base2);
        ed2.refreshNow();
        CHECK (ed2.slotList().rowCount() > 0 && ed2.slotList().row (0)->legendShown());
    }
    ui::UserSettings::set ("slot_legends", "0");
}

// ---- Amp envelope handles follow the pointer pixel by pixel (Maxx, 21.12.2026: "ruckhaft")
void curveDragSmoothTests()
{
    SQN_COVERS ("P2-10.10a");
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "sin(tau * ph)" },
                                                       { sqn::Role::Amp, "min(t * 200, 1) * k2 * (gate + (1 - gate) * exp(-t_off * k1))" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    const float vals[2] = { 8.0f, 0.3f }, mins[2] = { 1.0f, 0.0f }, maxs[2] = { 60.0f, 1.0f };
    for (int k = 0; k < 2; ++k)
    {
        auto& kn = d.knobs[static_cast<size_t> (k)];
        kn.value = kn.def = vals[k];
        kn.min = mins[k];
        kn.max = maxs[k];
    }
    session.load (d);
    ed.refreshNow();
    ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
    auto& view = ed.slotList().row (1)->curveView();
    const auto& c = view.curve();
    CHECK (c.valid && c.handles.size() >= 2);
    int relH = -1, susH = -1;
    for (int i = 0; i < static_cast<int> (c.handles.size()); ++i)
        (c.handles[static_cast<size_t> (i)].knob == 0 ? relH : susH) = i;
    CHECK (relH >= 0 && susH >= 0);
    if (relH < 0 || susH < 0)
        return;
    auto knobValue = [&] (int k) { return session.document().knobs[static_cast<size_t> (k)].value; };

    // release handle: the pointer walks along the drawn path one pixel at a time; every pixel must change the knob, in one direction
    {
        std::vector<juce::Point<float>> path;  // the handle's place for a falling release rate (it moves right)
        for (int i = 0; i <= 600; ++i)
        {
            sqn::Document dd = d;
            dd.knobs[0].value = 8.0f - 6.9f * static_cast<float> (i) / 600.0f;
            session.load (dd);
            ed.refreshNow();
            path.push_back (view.handlePosition (relH));
        }
        session.load (d);
        ed.refreshNow();
        const auto hp = view.handlePosition (relH);
        auto pathY = [&] (float x)
        {
            for (size_t i = 1; i < path.size(); ++i)
                if (path[i].x >= x)
                    return path[i - 1].y + (path[i].y - path[i - 1].y) * (x - path[i - 1].x) / std::max (1.0e-6f, path[i].x - path[i - 1].x);
            return path.back().y;
        };
        const auto depth = session.undoDepth();
        CHECK (view.startDrag (hp));
        float prev = knobValue (0);
        int stuck = 0;
        float worst = 0.0f;
        for (int px = 1; px <= 20; ++px)
        {
            const juce::Point<float> target { hp.x + static_cast<float> (px), pathY (hp.x + static_cast<float> (px)) };
            view.dragTo (target);
            const float v = knobValue (0);
            if (! (v < prev))
                ++stuck;
            prev = v;
            worst = std::max (worst, view.handlePosition (relH).getDistanceFrom (target));
        }
        view.endDrag();
        CHECKM (stuck == 0, "release handle: %d of 20 pixels changed nothing or went back", stuck);
        CHECKM (worst < 1.5f, "release handle is up to %.2f px away from the pointer", static_cast<double> (worst));
        CHECK (session.undoDepth() == depth + 1);
        session.undo();
        ed.refreshNow();
    }
    // sustain handle: straight up, one pixel at a time; the handle is exactly under the pointer
    {
        const auto hp = view.handlePosition (susH);
        const auto depth = session.undoDepth();
        const float soundBefore = soundRms (proc);
        // grabbed 3 px off-centre: no jump
        CHECK (view.startDrag ({ hp.x + 2.0f, hp.y + 3.0f }));
        float prev = knobValue (1);
        int stuck = 0;
        float worst = 0.0f;
        for (int px = 1; px <= 20; ++px)
        {
            const juce::Point<float> target { hp.x + 2.0f, hp.y + 3.0f - static_cast<float> (px) };
            view.dragTo (target);
            const float v = knobValue (1);
            if (! (v > prev))
                ++stuck;
            prev = v;
            worst = std::max (worst, std::abs (view.handlePosition (susH).y - (hp.y - static_cast<float> (px))));
            if (px == 1)
                CHECKM (std::abs (knobValue (1) - 0.3f) < 0.03f, "first pixel moved the knob by %.3f (a jump)", static_cast<double> (knobValue (1) - 0.3f));
        }
        {
            // the sound follows before the mouse is let go: the level goes with the sustain value
            const float soundDuring = soundRms (proc), expected = soundBefore * knobValue (1) / 0.3f;
            CHECKM (soundBefore > 0.001f && knobValue (1) > 0.4f && std::abs (soundDuring / expected - 1.0f) < 0.05f,
                    "during the drag the rms is %.4f, expected %.4f (before %.4f, knob %.3f)", soundDuring, expected, soundBefore, knobValue (1));
        }
        view.endDrag();
        CHECKM (stuck == 0, "sustain handle: %d of 20 pixels changed nothing", stuck);
        CHECKM (worst < 1.0f, "sustain handle is %.2f px away from the pointer", static_cast<double> (worst));
        CHECK (session.undoDepth() == depth + 1);
        session.undo();
        ed.refreshNow();
    }
    // Init, release handle k3, mouse along the very bottom of the plot: the value used to jump from 2 to 3 and from 2.65 to 100.
    {
        sqn::Document init = sqn::initDocument();
        init.macroBindings.clear();  // a bound handle is locked
        session.load (init);
        ed.refreshNow();
        ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
        auto& amp = ed.slotList().row (0)->curveView();
        int h = -1;
        for (int i = 0; i < static_cast<int> (amp.curve().handles.size()); ++i)
            if (amp.curve().handles[static_cast<size_t> (i)].knob == 2)
                h = i;
        CHECK (h >= 0);
        if (h >= 0)
        {
            const auto hp = amp.handlePosition (h);
            const auto pl = amp.plotArea();
            const auto depth = session.undoDepth();
            amp.mouseDown (makeMouseEvent (amp, hp));
            const juce::Point<float> corner { pl.getRight(), pl.getBottom() };
            amp.mouseDrag (makeMouseEvent (amp, corner));
            float prev = knobValue (2);
            CHECKM (prev > 1.0f && prev < 4.0f, "bottom right corner: k3 = %.3f", static_cast<double> (prev));
            std::vector<float> there;
            float worst = 0.0f;
            const int steps = static_cast<int> (pl.getWidth() * 0.55f);  // one pixel each, to well past the end of the path
            std::printf ("  Init k3 along the bottom:");
            for (int px = 1; px <= steps; ++px)
            {
                amp.mouseDrag (makeMouseEvent (amp, corner.translated (static_cast<float> (-px), 0.0f)));
                const float v = knobValue (2);
                CHECKM (v >= prev - 1.0e-3f, "%d px left: k3 went back from %.3f to %.3f", px, static_cast<double> (prev), static_cast<double> (v));
                worst = std::max (worst, v - prev);
                if (px % 8 == 0)
                    std::printf (" %.2f", static_cast<double> (v));
                there.push_back (prev);
                prev = v;
            }
            std::printf ("\n");
            CHECKM (worst < 3.0f, "k3 jumped by %.3f for one pixel", static_cast<double> (worst));
            CHECKM (prev == 100.0f, "k3 ends at %.3f", static_cast<double> (prev));
            for (int px = steps - 1; px >= 0; --px)
            {
                amp.mouseDrag (makeMouseEvent (amp, corner.translated (static_cast<float> (-px), 0.0f)));
                if (there[static_cast<size_t> (px)] < 5.0f)
                    CHECKM (std::abs (knobValue (2) - there[static_cast<size_t> (px)]) < 0.1f, "way back at %d px: %.3f, on the way there %.3f", px,
                            static_cast<double> (knobValue (2)), static_cast<double> (there[static_cast<size_t> (px)]));
            }
            amp.mouseUp (makeMouseEvent (amp, corner));
            CHECK (session.undoDepth() == depth + 1);
            session.undo();
            ed.refreshNow();
        }
    }
    // cost of one mouse event (knob value + curve recompute) and of the grab (the handle's path) for every handle of every factory preset
    {
        double worstMs = 0.0, totalMs = 0.0, worstGrabMs = 0.0;
        int events = 0;
        for (const auto& preset : sqn::builtinPresets())
        {
            CHECK (proc.execute (sqn::makeSetPatch (preset.doc)).ok);
            ed.refreshNow();
            ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
            for (int r = 0; r < ed.slotList().rowCount(); ++r)
            {
                auto& cv = ed.slotList().row (r)->curveView();
                for (int h = 0; h < static_cast<int> (cv.curve().handles.size()); ++h)
                {
                    if (cv.curve().handles[static_cast<size_t> (h)].locked)
                        continue;
                    const auto hp = cv.handlePosition (h);
                    const auto grab0 = juce::Time::getMillisecondCounterHiRes();
                    if (! cv.startDrag (hp))
                        continue;
                    worstGrabMs = std::max (worstGrabMs, juce::Time::getMillisecondCounterHiRes() - grab0);
                    for (int px = 1; px <= 12; ++px)
                    {
                        const auto t0 = juce::Time::getMillisecondCounterHiRes();
                        cv.dragTo ({ hp.x + static_cast<float> (px), hp.y - static_cast<float> (px) });
                        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                        worstMs = std::max (worstMs, ms);
                        totalMs += ms;
                        ++events;
                    }
                    cv.endDrag();
                }
            }
        }
        std::printf ("  curve drag: %d mouse events, mean %.3f ms, worst %.3f ms; worst grab %.3f ms\n", events, totalMs / std::max (1, events), worstMs, worstGrabMs);
        CHECK (events > 0);
        CHECKM (totalMs / std::max (1, events) < 4.0, "one dragTo takes %.3f ms on average", totalMs / std::max (1, events));
        while (session.canUndo()) ed.undo();
    }
}

void curveTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();

    // Eight slots, one of every role (two Pitch): every formula reads a knob, so every curve has a handle.
    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "k1 * sin(tau * ph)" }, { sqn::Role::Pitch, "k2 * beat" }, { sqn::Role::Pitch, "k8 * 0.5 * beat" },
                                                       { sqn::Role::Shaper, "tanh(x * k3)" }, { sqn::Role::Filter, "k4 * 12" }, { sqn::Role::Amp, "gate * k5" },
                                                       { sqn::Role::Gate, "beat_frac < k6" }, { sqn::Role::NoteIndex, "floor(beat * k7)" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    // k1 osc level, k2 pitch slope, k3 shaper drive, k4 filter cutoff, k5 amp level, k6 gate width, k7 steps per beat, k8 second pitch slope
    const float knobValues[8] = { 0.6f, 2.0f, 3.0f, 0.0f, 0.8f, 0.5f, 1.0f, 0.5f }, knobMax[8] = { 1.0f, 12.0f, 20.0f, 3.0f, 1.0f, 1.0f, 4.0f, 1.0f }, knobMin[8] = { 0.0f, 0.0f, 0.1f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    for (int k = 0; k < 8; ++k)
    {
        d.knobs[static_cast<size_t> (k)].value = d.knobs[static_cast<size_t> (k)].def = knobValues[k];
        d.knobs[static_cast<size_t> (k)].min = knobMin[k];
        d.knobs[static_cast<size_t> (k)].max = knobMax[k];
    }
    session.load (d);
    ed.refreshNow();
    ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
    CHECK (ed.slotList().rowCount() == 8);

    SQN_COVERS_END ();
    // ---- every role shows its own curve, with the slot, the role and the unit in it
    const sqn::Role roles[8] = { sqn::Role::Osc, sqn::Role::Pitch, sqn::Role::Pitch, sqn::Role::Shaper, sqn::Role::Filter, sqn::Role::Amp, sqn::Role::Gate, sqn::Role::NoteIndex };
    for (int i = 0; i < 8; ++i)
    {
        auto& view = ed.slotList().row (i)->curveView();
        const auto& c = view.curve();
        CHECKM (c.valid && c.role == roles[i] && c.slot == i, "curve of slot %d", i + 1);
        CHECKM (! c.handles.empty(), "slot %d has no handle", i + 1);
        CHECK (view.getTooltip().contains (tr (Text::curve_tooltip, { { "n", juce::String (i + 1) }, { "what", "" } }).upToFirstOccurrenceOf (":", false, false)));
        CHECK (view.isVisible() && view.getWidth() >= 150 && view.getHeight() >= 80);
        for (int h = 0; h < static_cast<int> (c.handles.size()); ++h)
            CHECK (view.plotArea().expanded (1.0f).contains (view.handlePosition (h)));
    }
    auto curveOf = [&] (int i) -> const sqn::curves::Curve& { return ed.slotList().row (i)->curveView().curve(); };
    CHECK (curveOf (0).xMin == 0.0f && curveOf (0).xMax == 1.0f);                                  // Osc: one period in turns
    CHECK (curveOf (1).xMax == sqn::curves::kBeats && curveOf (1).yMin < 0.0f && curveOf (1).yMax > 0.0f);  // Pitch: beats, semitones
    CHECK (curveOf (3).xMin == -1.0f && curveOf (3).xMax == 1.0f);                                  // Shaper: transfer curve over x
    CHECK (curveOf (4).logX && curveOf (4).hasMarker);                                              // Filter: response to the example tone
    CHECK (curveOf (5).y[0] > 0.7f && curveOf (5).y[sqn::curves::kPoints - 1] == 0.0f);             // Amp: held, then released
    for (float v : curveOf (6).y)
        CHECK (v == 0.0f || v == 1.0f);                                                             // Gate: pulses
    for (float v : curveOf (7).y)
        CHECK (v == std::round (v));                                                                // Note-Index: steps
    CHECK (ed.slotList().row (0)->curveView().getTooltip() != ed.slotList().row (4)->curveView().getTooltip());

    // ---- screenshots of all eight curves (the list as one picture), at both window sizes
    shotComponent (ed.slotList(), "curves-all-roles");
    layoutProblems (ed, "curves", 960, 600);
    layoutProblems (ed, "curves", 800, 500);
    ed.setSize (960, 600);
    ed.refreshNow();

    SQN_COVERS ("P2-10.10a");
    // ---- dragging a handle: the knob follows the mouse, the whole drag is one undo step
    {
        auto& view = ed.slotList().row (0)->curveView();
        const auto& c = view.curve();
        const int knob = c.handles[0].knob;
        CHECK (knob == 0);
        const auto hp = view.handlePosition (0);
        const float before = session.document().knobs[0].value;
        const auto depth = session.undoDepth();
        CHECK (view.startDrag (hp));
        CHECK (view.isDragging());
        const auto up = view.pointForAxis (c.handles[0].x, std::copysign (0.9f, c.handles[0].y));
        view.dragTo ({ hp.x, (hp.y + up.y) * 0.5f });
        view.dragTo (up);
        view.dragTo ({ up.x, up.y + 2.0f });
        view.endDrag();
        CHECK (! view.isDragging());
        const float after = session.document().knobs[0].value;
        CHECKM (std::abs (after - 0.9f) < 0.08f, "knob after the drag: %.3f (expected about 0.9)", static_cast<double> (after));
        CHECKM (session.undoDepth() == depth + 1, "undo depth %d -> %d: a drag must be one step", static_cast<int> (depth), static_cast<int> (session.undoDepth()));
        ed.refreshNow();
        CHECK (std::abs (view.curve().y[32] - after * std::sin (6.2831853f * view.curve().x[32])) < 1e-3f);  // the curve follows the knob
        session.undo();
        CHECK (session.document().knobs[0].value == before);
        ed.refreshNow();

        // the slot's formula text did not change: the handle moves the knob, not the text
        CHECK (session.document().slots[0].formula == "k1 * sin(tau * ph)");

        // double-click on the handle: back to the default value, one step
        session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.2f });
        ed.refreshNow();
        const auto depth2 = session.undoDepth();
        CHECK (view.resetAt (view.handlePosition (0)));
        CHECK (session.document().knobs[0].value == session.document().knobs[0].def);
        CHECK (session.undoDepth() == depth2 + 1);
        CHECK (! view.resetAt ({ 1.0f, 1.0f }));  // nothing there
        session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.6f });
        ed.refreshNow();
    }

    SQN_COVERS_END ();
    // ---- the Filter handle sits on the cutoff and moves its knob sideways; the Shaper handle bends the curve
    {
        auto& view = ed.slotList().row (4)->curveView();
        const auto& c = view.curve();
        CHECK (c.handles.size() == 1 && c.handles[0].knob == 3);
        const auto hp = view.handlePosition (0);
        CHECK (view.startDrag (hp));
        view.dragTo (view.pointForAxis (c.handles[0].x * 2.0f, c.handles[0].y));  // one octave up
        view.endDrag();
        CHECKM (std::abs (session.document().knobs[3].value - 1.0f) < 0.1f, "cutoff knob %.3f", static_cast<double> (session.document().knobs[3].value));
        session.undo();
        auto& shaper = ed.slotList().row (3)->curveView();
        ed.refreshNow();
        const float k3 = session.document().knobs[2].value;
        const auto sp = shaper.handlePosition (0);
        CHECK (shaper.startDrag (sp));
        shaper.dragTo ({ sp.x + (shaper.plotArea().getCentreX() - sp.x) * 0.5f, sp.y });
        shaper.endDrag();
        CHECKM (session.document().knobs[2].value > k3 + 0.5f, "pulling the shaper handle to the middle did not steepen it (%.2f -> %.2f)", static_cast<double> (k3), static_cast<double> (session.document().knobs[2].value));
        session.undo();
        ed.refreshNow();
    }

    // ---- a macro drives the knob: the macro wins, the handle is dim, does nothing, and says why
    {
        CHECK (session.execute (sqn::BindMacro { 5, 1, 0.0f, 1.0f }).ok);  // k6 (gate width) <- m2
        ed.refreshNow();
        auto& view = ed.slotList().row (6)->curveView();
        const auto& c = view.curve();
        CHECK (! c.handles.empty() && c.handles[0].locked && c.handles[0].macro == 1);
        const auto depth = session.undoDepth();
        const float before = session.document().knobs[5].value;
        CHECK (! view.startDrag (view.handlePosition (0)));
        CHECK (! view.resetAt (view.handlePosition (0)));
        CHECK (session.undoDepth() == depth && session.document().knobs[5].value == before);
        CHECK (view.tooltipForHandle (0) == tr (Text::curve_handle_locked, { { "knob", "k6" }, { "macro", "M2" } }));
        session.execute (sqn::RenameParam { sqn::ParamKind::Macro, 1, "Tempo" });
        CHECK (view.tooltipForHandle (0).contains ("Tempo (m2)"));  // the name says where to turn
        session.undo();
        session.execute (sqn::UnbindMacro { 5 });
        ed.refreshNow();
        CHECK (! ed.slotList().row (6)->curveView().curve().handles[0].locked);
        CHECK (ed.slotList().row (6)->curveView().tooltipForHandle (0) == tr (Text::curve_handle_tooltip, { { "knob", "k6" } }));
    }

    // ---- an error in the formula: the curve of the last working formula stays, marked; no patch to show: a note instead of a curve
    {
        auto& row = *ed.slotList().row (5);
        replaceFormula (row, "gate * (");
        pump (ui::SlotRow::kErrorDelayMs + 400);
        ed.refreshNow();
        CHECK (row.curveView().curve().valid && row.curveView().curve().fallback);
        CHECK (row.curveView().getTooltip().contains (tr (Text::curve_fallback)));
        shotComponent (row, "curve-fallback");
        replaceFormula (row, "gate * k5");
        pump (ui::SlotRow::kCommitPauseMs + 300);
        ed.refreshNow();
        CHECK (! row.curveView().curve().fallback);
    }

    // ---- hidden: nothing is computed and nothing is drawn; shown again: computed once and drawn
    {
        auto& view = ed.slotList().row (0)->curveView();
        shot (ed, "curves-visible");
        const int paints0 = view.paintCount(), computes0 = view.computeCount();
        CHECK (paints0 > 0);
        view.setVisible (false);
        for (int i = 0; i < 5; ++i)
        {
            session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.3f + 0.05f * static_cast<float> (i) });
            ed.refreshNow();
            pump (30);
        }
        shot (ed, "curves-hidden");
        CHECKM (view.paintCount() == paints0 && view.computeCount() == computes0, "a hidden curve was drawn (%d -> %d) or computed (%d -> %d)", paints0, view.paintCount(), computes0, view.computeCount());
        view.setVisible (true);
        shot (ed, "curves-shown-again");
        CHECK (view.paintCount() > paints0 && view.computeCount() == computes0 + 1);
        // scrolled out of the slot view: the same
        auto& last = ed.slotList().row (7)->curveView();
        auto& sv = ed.slotViewport();
        sv.setViewPosition (0, 0);
        ed.refreshNow();
        pump (50);
        // eight slots overflow: the list leaves room for the scrollbar, so no row reaches under it (the remove buttons)
        {
            const auto* content = sv.getViewedComponent();
            CHECK (content->getHeight() > sv.getHeight());
            CHECKM (content->getWidth() + sv.getScrollBarThickness() <= sv.getWidth(), "list %d + scrollbar %d > viewport %d", content->getWidth(), sv.getScrollBarThickness(), sv.getWidth());
            for (int i = 0; i < 8; ++i)
                CHECKM (ed.slotList().row (i)->getRight() <= content->getWidth(), "row %d reaches under the scrollbar", i);
        }
        const int lp = last.paintCount(), lc = last.computeCount();
        session.execute (sqn::SetParam { sqn::ParamKind::Knob, 6, 0.9f });
        ed.refreshNow();
        shot (ed, "curves-top");
        CHECKM (last.paintCount() == lp && last.computeCount() == lc, "a curve outside the viewport was drawn or computed");
        sv.setViewPosition (0, sv.getViewedComponent()->getHeight());
        shot (ed, "curves-bottom");
        CHECK (last.paintCount() > lp && last.computeCount() > lc);
        sv.setViewPosition (0, 0);
    }

    // ---- cost: eight visible curves. Computing and drawing one frame, as measured here (software renderer, so drawing is the pessimistic part).
    {
        auto& list = ed.slotList();
        const int frames = 120;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int f = 0; f < frames; ++f)
        {
            session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.3f + 0.002f * static_cast<float> (f) });
            for (int i = 0; i < 8; ++i)
                list.row (i)->curveView().curve();
            for (int i = 0; i < 8; ++i)
                list.row (i)->curveView().refresh();
        }
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        const auto computeMs = (t1 - t0) / frames;
        for (int i = 0; i < 8; ++i)
            list.row (i)->curveView().curve();
        const auto t2 = juce::Time::getMillisecondCounterHiRes();
        for (int f = 0; f < 20; ++f)
        {
            for (int i = 0; i < 8; ++i)
                list.row (i)->curveView().createComponentSnapshot (list.row (i)->curveView().getLocalBounds(), false, 1.0f);
        }
        const auto drawMs = (juce::Time::getMillisecondCounterHiRes() - t2) / 20.0;
        std::printf ("CURVE-COST 8 visible curves: compute %.3f ms/frame, draw (software renderer) %.3f ms/frame -> at 60 fps while dragging about %.1f %% of one core, 0 %% when idle\n",
                     computeMs, drawMs, (computeMs + drawMs) * 60.0 / 10.0);
    }
}

// ---- Live markers on the curves (SPEC-oberflaeche section 5): dots at the voice's real place, one per voice (at most 4), whole-curve glow for Osc, Shaper
// and Filter, hidden by the setting "Kurven animieren". The audio path is real: notes go through processBlock, the snapshot is read like the timer does.
bool sameImage (const juce::Image& a, const juce::Image& b, int* differing = nullptr);
void curveLiveTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::animateCurvesSetting() = true;

    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "k1 * sin(tau * ph)" }, { sqn::Role::Pitch, "k2 * beat" }, { sqn::Role::Shaper, "tanh(x * k3)" },
                                                       { sqn::Role::Filter, "k4 * 12" }, { sqn::Role::Amp, "k5 * (gate + (1 - gate) * exp(-t_off * 4))" }, { sqn::Role::Gate, "beat_frac < k6" },
                                                       { sqn::Role::NoteIndex, "floor(beat * k7)" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    const float knobValues[7] = { 0.6f, 2.0f, 3.0f, 0.0f, 0.8f, 0.5f, 1.0f }, knobMax[7] = { 1.0f, 12.0f, 20.0f, 3.0f, 1.0f, 1.0f, 4.0f }, knobMin[7] = { 0.0f, 0.0f, 0.1f, -2.0f, 0.0f, 0.0f, 0.0f };
    for (size_t k = 0; k < 7; ++k)
    {
        d.knobs[k].value = d.knobs[k].def = knobValues[k];
        d.knobs[k].min = knobMin[k];
        d.knobs[k].max = knobMax[k];
    }
    session.load (d);
    ed.setSize (960, 600);
    ed.refreshNow();
    ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (50);
    auto& list = ed.slotList();
    auto view = [&] (int i) -> ui::CurveView& { return list.row (i)->curveView(); };
    enum { kOsc, kPitch, kShaper, kFilter, kAmp, kGate, kNoteIdx };
    const int timeRows[] = { kPitch, kAmp, kGate, kNoteIdx }, glowRows[] = { kOsc, kShaper, kFilter };

    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks)
    {
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
        }
    };
    auto tickAll = [&] { for (int i = 0; i < 7; ++i) view (i).tickLive(); };
    auto noteOn = [&] (int note) { midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0); };

    SQN_COVERS_END ();
    // ---- the timer runs while the curve is on screen and the setting is on; with no voice there is nothing to draw
    for (int i = 0; i < 7; ++i)
        CHECKM (view (i).liveRunning(), "curve %d: no live timer although shown", i + 1);
    run (4);
    tickAll();
    for (int i = 0; i < 7; ++i)
        CHECK (view (i).markers().empty() && view (i).liveGlow() == 0.0f);

    SQN_COVERS ("P2-10.9", "P2-10.1");
    // ---- a held note: the dot sits at the voice's own time (t seconds = t * 2 beats at the example tempo) on the curve, at the curve's value there
    noteOn (57);
    run (24);  // 6144 samples = 0.128 s
    sqn::LiveState s;
    CHECK (proc.liveSnapshot().read (s) && s.count == 1 && s.voice[0].gate == 1 && s.voice[0].note == 57);
    const float t = s.voice[0].t;
    CHECK (std::fabs (t - 24.0f * 256.0f / 48000.0f) < 1e-4f);
    tickAll();
    for (int r : timeRows)
    {
        auto m = view (r).markers();
        CHECKM (m.size() == 1, "row %d has %d dots", r + 1, static_cast<int> (m.size()));
        if (m.size() != 1)
            continue;
        const auto& c = view (r).curve();
        CHECKM (std::fabs (m[0].x - t * static_cast<float> (sqn::curves::kBpm / 60.0)) < 1e-4f, "row %d: dot x %.4f", r + 1, m[0].x);
        const auto expectPos = view (r).pointForAxis (m[0].x, m[0].y);
        CHECK (std::fabs (m[0].pos.x - expectPos.x) < 0.01f && view (r).plotArea().expanded (1.0f).contains (m[0].pos));
        // y: the REAL value of this slot in the voice (from the snapshot the audio thread wrote), shaped like the engine uses it
        const float real = s.voice[0].slot[static_cast<size_t> (r)];
        const float expectY = r == kGate ? juce::jlimit (0.0f, 1.0f, real) : r == kNoteIdx ? std::round (real) : real;
        CHECKM (std::fabs (m[0].y - expectY) < 1e-4f, "row %d: dot y %.4f expected %.4f", r + 1, m[0].y, expectY);
        (void) c;
    }
    CHECK (std::fabs (view (kAmp).markers()[0].y - 0.8f) < 1e-3f);  // k5 * gate: the Amp curve is at 0.8 while held
    for (int r : glowRows)
        CHECKM (view (r).markers().empty() && view (r).liveGlow() > 0.7f, "row %d: glow %.2f", r + 1, view (r).liveGlow());  // no dot, the whole curve glows

    SQN_COVERS ("P2-10.9");
    // ---- the host runs at 60 and at 200 BPM (a play head): the dot still goes by seconds, at the same place after the same time
    {
        struct Head : juce::AudioPlayHead
        {
            double bpm = 120.0, ppq = 0.0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo p;
                p.setBpm (bpm);
                p.setPpqPosition (ppq);
                p.setIsPlaying (true);
                return p;
            }
        } head;
        proc.setPlayHead (&head);
        std::vector<float> xAt[2];
        for (int k = 0; k < 2; ++k)
        {
            head.bpm = k == 0 ? 60.0 : 200.0;
            head.ppq = 0.0;
            midi.addEvent (juce::MidiMessage::allSoundOff (1), 0);
            run (40);
            for (int i = 0; i < 7; ++i)
            {
                view (i).setClockForTests (juce::Time::getMillisecondCounterHiRes() + 5000.0 * (k + 1));  // the old traces expire
                view (i).tickLive();
                view (i).setClockForTests (-1.0);
            }
            noteOn (57);
            for (int i = 0; i < 24; ++i)
            {
                run (1);
                head.ppq += 256.0 / 48000.0 * head.bpm / 60.0;  // the song position runs at the host's tempo
            }
            sqn::LiveState now;
            CHECK (proc.liveSnapshot().read (now) && now.count == 1);
            CHECKM (std::fabs (now.beat - head.ppq) < 0.05, "the engine does not follow the play head: beat %.3f, host %.3f", now.beat, head.ppq);
            tickAll();
            for (int r : timeRows)
            {
                const auto m = view (r).markers();
                CHECKM (m.size() == 1, "%.0f BPM, row %d: %d dots", head.bpm, r + 1, static_cast<int> (m.size()));
                xAt[k].push_back (m.empty() ? -1.0f : m[0].x);
                if (! m.empty())
                    CHECKM (std::fabs (m[0].x - 6144.0f / 48000.0f * 2.0f) < 1e-3f, "%.0f BPM, row %d: dot at %.4f", head.bpm, r + 1, m[0].x);
            }
        }
        CHECK (xAt[0] == xAt[1]);
        proc.setPlayHead (nullptr);
        midi.addEvent (juce::MidiMessage::allSoundOff (1), 0);
        run (40);
        noteOn (57);  // the note of the checks below, as before
        run (24);
        for (int i = 0; i < 7; ++i)
        {
            view (i).setClockForTests (juce::Time::getMillisecondCounterHiRes() + 20000.0);
            view (i).tickLive();
            view (i).setClockForTests (-1.0);
        }
        CHECK (proc.liveSnapshot().read (s) && s.count == 1);
    }

    SQN_COVERS ("P2-10.4");
    // ---- the picture changes with a voice (dot, trail, glow), at glow Full and glow Off
    auto pixelsDiffer = [] (juce::Component& c, const std::function<void()>& prepare, const std::function<void()>& change)
    {
        prepare();
        const auto before = c.createComponentSnapshot (c.getLocalBounds(), false, 1.0f);
        change();
        const auto after = c.createComponentSnapshot (c.getLocalBounds(), false, 1.0f);
        for (int y = 0; y < before.getHeight(); ++y)
            for (int x = 0; x < before.getWidth(); ++x)
                if (before.getPixelAt (x, y) != after.getPixelAt (x, y))
                    return true;
        return false;
    };
    for (int g : { 2, 0 })
    {
        ed.themeManager().setGlow (g);
        pump (30);
        for (int r : { kAmp, kOsc })
            CHECKM (pixelsDiffer (view (r), [&] { view (r).applyLive (sqn::LiveState {}); }, [&] { view (r).applyLive (s); }) , "row %d unchanged by a voice at glow %d", r + 1, g);
    }
    ed.themeManager().setGlow (2);
    pump (30);
    shotComponent (list, "curves-live-held");
    // louder is brighter (the glow follows the Amp level, k5 here), and without a note the curve is as before
    {
        const float loud = view (kOsc).liveGlow();
        for (int i = 0; i < 7; ++i)
            view (i).applyLive (sqn::LiveState {});
        CHECK (view (kOsc).liveGlow() == 0.0f);
        const auto quiet = view (kOsc).createComponentSnapshot (view (kOsc).getLocalBounds(), false, 1.0f);
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Knob, 4, 0.15f }).ok);
        midi.addEvent (juce::MidiMessage::allSoundOff (1), 0);
        run (40);
        noteOn (57);
        run (24);
        ed.refreshNow();
        tickAll();
        for (int r : glowRows)
            CHECKM (view (r).liveGlow() > 0.05f && view (r).liveGlow() < loud - 0.2f, "row %d: glow %.2f at a quiet level, %.2f at the loud one", r + 1, view (r).liveGlow(), loud);
        midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
        run (900);
        tickAll();
        for (int r : glowRows)
            CHECK (view (r).liveGlow() == 0.0f);
        const auto after = view (kOsc).createComponentSnapshot (view (kOsc).getLocalBounds(), false, 1.0f);
        CHECK (sameImage (after, quiet));
        CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Knob, 4, 0.8f }).ok);
        noteOn (57);
        run (24);
        ed.refreshNow();
        CHECK (proc.liveSnapshot().read (s) && s.count == 1);
    }
    // The empty states above let the traces end (the voice was "gone"): let them expire and start again with the real voice
    for (int i = 0; i < 7; ++i)
        view (i).setClockForTests (juce::Time::getMillisecondCounterHiRes() + 5000.0);
    tickAll();
    for (int i = 0; i < 7; ++i)
        view (i).setClockForTests (-1.0);
    tickAll();

    SQN_COVERS ("P2-10.2", "P2-10.11", "P2-10.1");
    // ---- long held: the live line goes on past the preview's release point (no more waiting at beat 3); at the right edge it scrolls
    run (400);  // 2.1 s = 4.2 beats
    tickAll();
    {
        auto m = view (kAmp).markers();
        CHECK (m.size() == 1 && m[0].gate);
        CHECK (view (kAmp).traceScrollBeats() > 0.1f);              // the window has moved
        if (! m.empty())
            CHECK (std::fabs (m[0].x - view (kAmp).curve().xMax) < 0.01f);  // the head stays at the right edge
    }
    shotComponent (list, "curves-trace-scrolling");
    midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
    run (24);
    tickAll();
    {
        auto m = view (kAmp).markers();
        CHECK (m.size() == 1 && ! m[0].gate);
        CHECK (m[0].y < 0.8f && m[0].y > 0.0f);  // on the falling part: the real value
    }
    run (900);  // the voice ends (exp(-4 t_off) falls below the silence threshold after about 2.8 s)
    tickAll();
    CHECK (view (kAmp).markers().empty());
    CHECK (view (kAmp).traceEnded());

    SQN_COVERS ("P2-10.3");
    // ---- several voices: one dot each, at most four, the newest brightest
    midi.clear();
    for (int i = 0; i < 6; ++i)
    {
        noteOn (48 + i);
        run (6);
    }
    tickAll();
    for (int r : timeRows)
    {
        auto m = view (r).markers();
        CHECKM (m.size() == 4, "row %d: %d dots with six notes held", r + 1, static_cast<int> (m.size()));
        for (size_t i = 1; i < m.size(); ++i)
            CHECK (m[i].strength < m[i - 1].strength && m[i].x > m[i - 1].x);  // older voices have run longer
    }
    shotComponent (list, "curves-live-four-voices");

    SQN_COVERS ("P2-10.5");
    // ---- the setting hides everything and stops the timers
    {
        ed.applySettingsChoice (20);  // the menu item "Kurven animieren"
        CHECK (! ui::animateCurvesSetting() && ui::UserSettings::get ("animateCurves") == "0");
        pump (120);
        for (int i = 0; i < 7; ++i)
            CHECKM (! view (i).liveRunning() && view (i).markers().empty() && view (i).liveGlow() == 0.0f && view (i).traceSize() == 0, "row %d still animated with the setting off", i + 1);
        const int ticks = view (kAmp).liveTicks();
        run (6);
        pump (100);
        CHECK (view (kAmp).liveTicks() == ticks);
        shotComponent (list, "curves-live-off");
        // as after a restart: the value in memory is forgotten, a new ThemeManager reads settings.xml as the first editor does
        ui::animateCurvesSetting() = true;
        {
            const ui::ThemeManager restarted;
        }
        CHECK (! ui::animateCurvesSetting());
        ed.applySettingsChoice (20);
        CHECK (ui::animateCurvesSetting() && ui::UserSettings::get ("animateCurves") == "1");
        pump (120);
        for (int i = 0; i < 7; ++i)
            CHECK (view (i).liveRunning());
        pumpUntil ([&] { return view (kAmp).liveTicks() > ticks; }, 500);
        CHECK (view (kAmp).liveTicks() > ticks);
    }

    SQN_COVERS_END ();
    // ---- a hidden window runs no timer
    ed.setVisible (false);
    pump (50);
    for (int i = 0; i < 7; ++i)
        CHECK (! view (i).liveRunning());
    ed.setVisible (true);
    pump (50);
    CHECK (view (kAmp).liveRunning());
    ed.removeFromDesktop();
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    run (4);
}

// ---- Live recording (EKG) and the note-off marker (SPEC "Live-Aufzeichnung"): a second line draws what the voice REALLY does, the preview stays; the
// end of a voice is marked; the preview's note-off point can be dragged. The audio path is real (notes through processBlock).
// While the EKG line is shown the preview is dimmed (decision Maxx 22.12.2026); handles stay; it comes back when no trace is left.
void curveDimTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::animateCurvesSetting() = true;
    ui::CurveView::setHold (3.0f, true);
    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "0.3 * sin(tau * ph)" }, { sqn::Role::Pitch, "2.0 * sin(t * 3.0)" },
                                                       { sqn::Role::Amp, "k1 * (0.6 + 0.4 * sin(t * 2.0)) * (gate + (1 - gate) * clamp(1.0 - t_off * 5.0, 0.0, 1.0))" }, { sqn::Role::Gate, "gate" } };
    for (const auto& sl : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = sl.first;
        sd.formula = sl.second;
        d.slots.push_back (sd);
    }
    session.load (d);
    ed.setSize (960, 600);
    ed.refreshNow();
    ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (50);
    auto& list = ed.slotList();
    auto& v = list.row (2)->curveView();
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks)
    {
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
            v.tickLive();
        }
    };
    auto shot = [&] { return v.createComponentSnapshot (v.getLocalBounds(), false, 1.0f); };
    auto dist = [] (juce::Colour a, juce::Colour b)
    {
        return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue());
    };
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    v.setClockForTests (t0);
    v.tickLive();
    CHECK (v.previewDim() == 0.0f && v.traceSize() == 0);
    const auto idle = shot();
    CHECK (! v.curve().handles.empty());
    const auto handle = v.handlePosition (0).toInt();
    // a place on the preview line the trace never reaches (the trace is at 1.7 beats, we look at 3.5), and an empty place for the background
    const auto& c = v.curve();
    size_t at = 0;
    for (size_t i = 0; i < c.x.size(); ++i)
        if (c.x[i] >= 3.5f)
        {
            at = i;
            break;
        }
    const auto onLine = v.pointForAxis (c.x[at], c.y[at]).toInt();
    const auto empty = juce::Point<int> (onLine.x, juce::jlimit (3, v.getHeight() - 3, onLine.y + (onLine.y > v.getHeight() / 2 ? -12 : 12)));
    const auto bg = idle.getPixelAt (empty.x, empty.y);
    const int idleContrast = dist (idle.getPixelAt (onLine.x, onLine.y), bg);
    CHECK (idleContrast > 60);

    SQN_COVERS ("P2-10.22");
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
    run (160);
    CHECK (v.traceSize() > 10);
    CHECK (v.previewDim() == 0.0f);  // the clock has not moved: the fade has not started
    v.setClockForTests (t0 + 75.0);
    v.tickLive();
    CHECKM (v.previewDim() > 0.4f && v.previewDim() < 0.6f, "half way: %.3f", v.previewDim());
    v.setClockForTests (t0 + 200.0);
    v.tickLive();
    CHECK (v.previewDim() == 1.0f && std::fabs (v.previewOpacity() - 0.25f) < 1e-6f);
    const auto dimmed = shot();
    CHECKM (dist (dimmed.getPixelAt (onLine.x, onLine.y), bg) * 10 < idleContrast * 7, "preview contrast idle %d dimmed %d", idleContrast, dist (dimmed.getPixelAt (onLine.x, onLine.y), bg));
    CHECK (dimmed.getPixelAt (handle.x, handle.y) == idle.getPixelAt (handle.x, handle.y));  // the handle is as before
    CHECK (dist (dimmed.getPixelAt (handle.x, handle.y), bg) > 60);
    shotComponent (list, "curves-preview-dimmed");
    // ... and it can still be dragged while the preview is dimmed
    {
        const float k1 = session.document().knobs[0].value;
        const auto depth = session.undoDepth();
        const auto hp = v.handlePosition (0);
        CHECK (v.startDrag (hp));
        v.dragTo ({ hp.x, hp.y - 10.0f });  // upwards: k1 sits at the bottom of its range here
        CHECK (v.previewDim() == 1.0f && session.document().knobs[0].value > k1);
        v.endDrag();
        CHECK (session.undoDepth() == depth + 1);
        session.undo();
        ed.refreshNow();
        CHECK (session.document().knobs[0].value == k1);
    }

    // quick notes: the trace restarts, the preview does not come back in between
    midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
    run (60);
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    run (8);
    v.setClockForTests (t0 + 2000.0);
    v.tickLive();
    CHECK (v.traceSize() > 0 && v.previewDim() == 1.0f);

    // the voice ends, the finished trace stays two seconds, then it goes and the preview fades back (150 ms)
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    run (400);
    CHECK (v.traceEnded() && v.previewDim() == 1.0f);  // a finished trace is still shown: still dimmed
    v.setClockForTests (t0 + 3990.0);
    v.tickLive();
    CHECK (v.traceSize() > 0 && v.previewDim() == 1.0f);  // not yet two seconds
    v.setClockForTests (t0 + 4011.0);
    v.tickLive();
    CHECK (v.traceSize() == 0);
    CHECK (v.previewDim() < 1.0f && v.previewDim() > 0.8f);  // the fade back has just begun
    v.setClockForTests (t0 + 4086.0);
    v.tickLive();
    CHECK (v.previewDim() > 0.3f && v.previewDim() < 0.6f);
    v.setClockForTests (t0 + 4300.0);
    v.tickLive();
    CHECK (v.previewDim() == 0.0f);
    const auto restored = shot();
    bool same = restored.getWidth() == idle.getWidth() && restored.getHeight() == idle.getHeight();
    for (int y = 0; same && y < idle.getHeight(); ++y)
        for (int x = 0; same && x < idle.getWidth(); ++x)
            same = restored.getPixelAt (x, y) == idle.getPixelAt (x, y);
    CHECK (same);  // the preview is back to the original, pixel for pixel

    // animateCurves off: nothing is dimmed
    v.setClockForTests (t0 + 10000.0);
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
    run (160);
    v.setClockForTests (t0 + 10200.0);
    v.tickLive();
    CHECK (v.previewDim() == 1.0f);
    ui::animateCurvesSetting() = false;
    v.syncLive();
    CHECK (v.previewDim() == 0.0f && v.traceSize() == 0);
    const auto off = shot();
    CHECK (dist (off.getPixelAt (onLine.x, onLine.y), bg) == idleContrast);
    ui::animateCurvesSetting() = true;
    v.syncLive();
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    run (400);
    SQN_COVERS_END ();
    ed.setVisible (false);
}

void curveTraceTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::animateCurvesSetting() = true;
    ui::CurveView::setHold (3.0f, true);

    // Amp: a slow pendulum in the held part, then a release that reaches 0 after 0.2 s: the voice ends exactly there.
    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "0.3 * sin(tau * ph)" }, { sqn::Role::Pitch, "2.0 * sin(t * 3.0)" },
                                                       { sqn::Role::Amp, "(0.6 + 0.4 * sin(t * 2.0)) * (gate + (1 - gate) * clamp(1.0 - t_off * 5.0, 0.0, 1.0))" }, { sqn::Role::Gate, "gate" } };
    for (const auto& sl : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = sl.first;
        sd.formula = sl.second;
        d.slots.push_back (sd);
    }
    session.load (d);
    ed.setSize (960, 600);
    ed.refreshNow();
    ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (50);
    auto& list = ed.slotList();
    auto view = [&] (int i) -> ui::CurveView& { return list.row (i)->curveView(); };
    enum { kOsc, kPitch, kAmp, kGate };
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks, int tickEvery = 0)
    {
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
            if (tickEvery > 0 && i % tickEvery == 0)
                for (int r : { kPitch, kAmp, kGate })
                    view (r).tickLive();
        }
    };
    auto tickAll = [&] { for (int r : { kPitch, kAmp, kGate }) view (r).tickLive(); };
    run (4);
    tickAll();
    for (int r : { kPitch, kAmp, kGate })
        CHECK (view (r).traceSize() == 0 && ! view (r).traceEnded());

    SQN_COVERS_END ();
    // ---- the preview stays: key released at 3 beats, the axis is 4 beats; the marker sits there
    CHECK (std::fabs (view (kAmp).curve().holdBeats - 3.0f) < 1e-6f && std::fabs (view (kAmp).curve().xMax - 4.0f) < 1e-6f);
    CHECK (std::fabs (view (kAmp).noteOffX() - view (kAmp).pointForAxis (3.0f, 0.0f).x) < 0.01f);
    const float previewAt35 = [&]
    {
        const auto& c = view (kAmp).curve();
        for (int i = 0; i < sqn::curves::kPoints; ++i)
            if (c.x[static_cast<size_t> (i)] >= 3.5f)
                return c.y[static_cast<size_t> (i)];
        return -1.0f;
    }();
    CHECK (previewAt35 < 0.5f);  // the preview is already falling there

    SQN_COVERS ("P2-10.10b");
    // ---- a held note: the trace starts at the note-on, runs in real time, the dot is at its head
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
    run (160, 3);  // 0.85 s: 1.7 beats
    CHECK (view (kAmp).traceSize() > 10 && view (kAmp).traceVoice() != 0 && ! view (kAmp).traceEnded());
    {
        const auto first = view (kAmp).tracePoint (0), last = view (kAmp).tracePoint (view (kAmp).traceSize() - 1);
        CHECK (first.t < 0.05f && last.t > 0.8f);
        const auto m = view (kAmp).markers();
        CHECK (m.size() == 1 && std::fabs (m[0].x - last.t * 2.0f) < 1e-4f && std::fabs (m[0].y - last.v) < 1e-5f);
        CHECK (std::fabs (last.v - (0.6f + 0.4f * std::sin (last.t * 2.0f))) < 0.02f);  // the real Amp value (control rate: a little smoothing)
    }
    shotComponent (list, "curves-trace-running");
    // the second line has a colour of its own, in every theme: the pixels on it are the accent colour, not the preview's
    auto dist = [] (juce::Colour a, juce::Colour b) { return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()); };
    auto traceDistance = [&] (int index)  // the closest pixel to the accent colour at a recorded point of the line
    {
        auto& v = view (kAmp);
        const auto pt = v.tracePoint (index);
        const auto p = v.pointForAxis (pt.t * 2.0f - v.traceScrollBeats(), pt.v).toInt();
        const auto img = v.createComponentSnapshot (v.getLocalBounds(), false, 1.0f);
        int best = 1000;
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy)
                best = std::min (best, dist (img.getPixelAt (p.x + dx, p.y + dy), ui::col::accent()));
        return best;
    };
    for (int th = 0; th < 3; ++th)
    {
        ed.applyThemeChoice (1000 + th);
        ed.refreshNow();
        CHECKM (dist (ui::col::accent(), ui::col::signalControl()) > 120, "theme %d: the two lines look alike", th);
        CHECKM (traceDistance (view (kAmp).traceSize() / 2) < 60, "theme %d: the live line is not drawn in the accent colour (%d)", th, traceDistance (view (kAmp).traceSize() / 2));
    }
    ed.applyThemeChoice (1000);
    ed.refreshNow();

    SQN_COVERS ("P2-10.10b");
    // ---- held longer than the preview's release point: the trace goes on at the held value, the preview falls: they differ
    run (240, 3);  // 2.1 s in: 4.2 beats, past the axis; the window scrolls
    tickAll();
    {
        auto& v = view (kAmp);
        CHECK (v.traceScrollBeats() > 0.1f);
        const auto m = v.markers();
        CHECK (m.size() == 1 && m[0].gate && std::fabs (m[0].x - v.curve().xMax) < 0.01f);
        // The point of the trace at 3.5 beats (t = 1.75 s) is the held value, the preview at 3.5 beats is falling
        float traceAt35 = -1.0f;
        for (int i = 0; i < v.traceSize(); ++i)
            if (v.tracePoint (i).t >= 1.75f)
            {
                traceAt35 = v.tracePoint (i).v;
                break;
            }
        CHECKM (traceAt35 > previewAt35 + 0.15f, "trace %.3f preview %.3f", traceAt35, previewAt35);
        // the preview did not move
        CHECK (std::fabs (v.curve().holdBeats - 3.0f) < 1e-6f);
    }
    shotComponent (list, "curves-trace-scrolled");

    SQN_COVERS ("P2-10.12", "P2-10.13");
    // ---- release: the voice ends where the Amp formula reaches 0 (0.2 s after note-off) and the End mark sits there
    const float tOffEvent = 400.0f * 256.0f / 48000.0f;  // the note-off goes in at the start of the next block: t = 400 blocks
    const int runningDistance = traceDistance (view (kAmp).traceSize() - 40);
    midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
    run (40, 1);  // 0.21 s
    tickAll();
    {
        auto& v = view (kAmp);
        CHECK (v.traceEnded());
        // the finished line is dimmed, and the word "End" stands where the voice ended
        int at = v.traceSize() - 1;
        while (at > 0 && v.tracePoint (at).t > tOffEvent - 0.2f)
            --at;
        CHECKM (runningDistance < 60 && traceDistance (at) > runningDistance + 80, "line: %d from the accent while running, %d when finished", runningDistance, traceDistance (at));
        const auto pl = v.plotArea();
        const float x = v.pointForAxis (v.traceEndBeats() - v.traceScrollBeats(), 0.0f).x;
        const bool left = x + 40.0f > pl.getRight();
        const auto img = v.createComponentSnapshot (v.getLocalBounds(), false, 3.0f);  // large enough for solid letters
        int lettering = 0;
        for (int px = juce::roundToInt (3.0f * (left ? x - 34.0f : x + 2.0f)); px < juce::roundToInt (3.0f * (left ? x - 2.0f : x + 34.0f)); ++px)
            for (int py = juce::roundToInt (3.0f * (pl.getBottom() - 13.0f)); py < juce::roundToInt (3.0f * (pl.getBottom() - 1.0f)); ++py)
                if (img.getBounds().contains (px, py))
                    lettering += dist (img.getPixelAt (px, py), ui::col::dim()) < 40;
        std::printf ("  End mark: %d pixels of the word's colour\n", lettering);
        CHECKM (lettering > 40, "no word at the End mark: %d pixels of its colour", lettering);
        const float expectEnd = (tOffEvent + 0.2f + 32.0f / 48000.0f) * 2.0f;  // beats; 32 silent samples after the zero
        CHECKM (std::fabs (v.traceEndBeats() - expectEnd) < 0.03f, "End mark at %.4f beats, expected %.4f", v.traceEndBeats(), expectEnd);
        sqn::LiveState s;
        CHECK (proc.liveSnapshot().read (s) && s.count == 0 && s.endedTotal >= 1 && s.ended[0].id == v.traceVoice());
        CHECK (std::fabs (s.ended[0].t * 2.0f - v.traceEndBeats()) < 1e-4f);
        CHECK (v.markers().empty() && v.traceSize() > 0);  // the finished trace stays
        for (int r : { kPitch, kGate })
            CHECK (view (r).traceEnded());
    }
    shotComponent (list, "curves-trace-end");
    // ... for about two seconds, then it goes; a new note starts a new trace at the left
    view (kAmp).setClockForTests (juce::Time::getMillisecondCounterHiRes() + 1000.0);
    tickAll();
    CHECK (view (kAmp).traceEnded() && view (kAmp).traceSize() > 0);
    view (kAmp).setClockForTests (juce::Time::getMillisecondCounterHiRes() + 2500.0);
    tickAll();
    CHECK (view (kAmp).traceSize() == 0 && ! view (kAmp).traceEnded());
    view (kAmp).setClockForTests (-1.0);
    const uint32_t oldVoice = [&] { sqn::LiveState s; (void) proc.liveSnapshot().read (s); return s.ended[0].id; }();
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    run (4);
    tickAll();
    CHECK (view (kAmp).traceVoice() > oldVoice && view (kAmp).traceSize() >= 1 && view (kAmp).tracePoint (0).t < 0.03f);
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    run (400, 4);
    tickAll();

    SQN_COVERS ("P2-10.15", "P2-10.16");
    // ---- the note-off marker: drag it along the time axis, the preview changes, the axis grows, the value is stored for all curves
    {
        auto& v = view (kAmp);
        const auto pl = v.plotArea();
        const juce::Point<float> grab (v.noteOffX(), pl.getCentreY());
        CHECK (! v.startHoldDrag ({ pl.getX() + 3.0f, pl.getCentreY() }));  // not on the marker
        const auto before = v.curve().y;
        CHECK (v.startHoldDrag (grab) && v.isHoldDragging());
        v.holdDragTo ({ pl.getRight(), pl.getCentreY() });  // the far right of the 4 beat axis
        CHECK (std::fabs (v.noteOffBeats() - 4.0f) < 1e-6f);
        CHECK (std::fabs (v.curve().xMax - 5.0f) < 1e-6f);  // the axis grew to hold + 1
        CHECK (v.curve().y != before);                      // the preview was rendered again with the new hold time
        v.endHoldDrag();
        CHECK (! v.isHoldDragging());
        CHECK (std::fabs (ui::UserSettings::get ("curveHoldBeats").getFloatValue() - 4.0f) < 1e-4f);
        for (int r : { kPitch, kGate })
            CHECK (std::fabs (view (r).curve().holdBeats - 4.0f) < 1e-6f && std::fabs (view (r).curve().xMax - 5.0f) < 1e-6f);  // one global value
        // The preview itself: the Gate stairs fall at 4 beats now
        {
            const auto& g = view (kGate).curve();
            float fall = -1.0f;
            for (int i = 1; i < sqn::curves::kPoints; ++i)
                if (g.y[static_cast<size_t> (i)] < g.y[static_cast<size_t> (i - 1)])
                {
                    fall = g.x[static_cast<size_t> (i)];
                    break;
                }
            CHECKM (fall > 0.0f && std::fabs (fall - 4.0f) < 0.1f, "Gate preview falls at %.3f", fall);
        }
        shotComponent (list, "curves-trace-hold-dragged");
        // In one drag the preview follows step by step ("laufend"): every step renders it anew, all time curves show the same mark
        ui::CurveView::setHold (3.0f, true);
        const auto at = [&] (float beats, float axis) { return juce::Point<float> (pl.getX() + pl.getWidth() * beats / axis, pl.getCentreY()); };
        const float axis = v.curve().xMax;  // the pointer's scale stands still during a drag
        CHECK (v.startHoldDrag ({ v.noteOffX(), pl.getCentreY() }));
        auto last = v.curve().y;
        for (float beats : { 2.0f, 1.0f, 2.5f, 3.5f, 4.0f })
        {
            const int computed = v.computeCount();
            v.holdDragTo (at (beats, axis));
            CHECKM (std::fabs (v.noteOffBeats() - beats) < 1e-6f, "marker at %.2f, expected %.2f", v.noteOffBeats(), beats);
            CHECK (v.computeCount() > computed && v.curve().y != last);
            last = v.curve().y;
            for (int r : { kPitch, kGate })
                CHECK (std::fabs (view (r).curve().holdBeats - beats) < 1e-6f);
        }
        v.endHoldDrag();
        // Further right: one drag reaches the end of the axis it started with (hold + 1), so grab the mark again, up to 16 beats
        for (int beats = 5; beats <= 16; ++beats)
        {
            const float before4 = v.curve().xMax;
            CHECK (v.startHoldDrag ({ v.noteOffX(), pl.getCentreY() }));
            v.holdDragTo ({ pl.getRight(), pl.getCentreY() });
            v.endHoldDrag();
            const float hold = static_cast<float> (beats);
            CHECKM (std::fabs (v.noteOffBeats() - hold) < 1e-6f && v.curve().xMax > before4 && std::fabs (v.curve().xMax - (hold + 1.0f)) < 1e-5f,
                    "marker at %.2f, axis %.2f, expected %d", v.noteOffBeats(), v.curve().xMax, beats);
            for (int r : { kPitch, kGate })
                CHECK (std::fabs (view (r).curve().holdBeats - hold) < 1e-6f && std::fabs (view (r).curve().xMax - (hold + 1.0f)) < 1e-5f);
        }
        // As after a restart: the value in memory is forgotten and a new ThemeManager reads settings.xml, as the first editor does
        for (float kept : { 8.0f, 16.0f })
        {
            ui::CurveView::setHold (kept - 1.0f, true);
            v.curve();  // drawn before it is grabbed, as on screen: the mark's place comes from the computed curve
            CHECK (v.startHoldDrag ({ v.noteOffX(), pl.getCentreY() }));
            v.holdDragTo ({ pl.getRight(), pl.getCentreY() });
            v.endHoldDrag();
            ui::curveHoldSetting() = sqn::curves::kHeldBeats;
            {
                const ui::ThemeManager restarted;
            }
            for (int r : { kPitch, kAmp, kGate })
                view (r).refresh();
            CHECKM (std::fabs (v.noteOffBeats() - kept) < 1e-4f, "after a restart the marker is at %.2f, expected %.0f", v.noteOffBeats(), kept);
        }
        // A longer drag: up to the limit
        ui::CurveView::setHold (99.0f, true);
        CHECK (std::fabs (v.curve().holdBeats - sqn::curves::kMaxHoldBeats) < 1e-6f && std::fabs (v.curve().xMax - (sqn::curves::kMaxHoldBeats + 1.0f)) < 1e-5f);
        // Double-click on the marker: back to three beats, also stored
        CHECK (v.resetHoldAt ({ v.noteOffX(), pl.getCentreY() }));
        CHECK (std::fabs (v.curve().holdBeats - 3.0f) < 1e-6f && std::fabs (view (kPitch).curve().holdBeats - 3.0f) < 1e-6f);
        CHECK (std::fabs (ui::UserSettings::get ("curveHoldBeats").getFloatValue() - 3.0f) < 1e-4f);
        CHECK (v.tooltipForHold().isNotEmpty());
    }

    SQN_COVERS_END ();
    // ---- the setting "Kurven animieren" off: no trace, no timer
    ed.applySettingsChoice (20);
    pump (120);
    for (int r : { kPitch, kAmp, kGate })
        CHECK (! view (r).liveRunning() && view (r).traceSize() == 0 && view (r).markers().empty());
    ed.applySettingsChoice (20);
    pump (50);
    ed.removeFromDesktop();
    ui::CurveView::setHold (3.0f, true);
}

// ---- Package 8 "Patch-Canvas", stages a to c: the graph is shown, cables are dragged with a type and order check, nodes are moved, the view zooms and pans.
sqn::PatchDef canvasPatchDef()
{
    sqn::PatchDef d;
    d.name = "canvas-test";
    d.slots = { { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Osc, "tri(ph)", -1 }, { sqn::Role::Amp, "exp(-t * 3.0)", -1 }, { sqn::Role::Shaper, "tanh(2.0 * x)", -1 } };
    return d;
}
sqn::PortRef cvOut (const sqn::Document& d, int slotNumber) { return { sqn::CanvasKind::Slot, d.slots[static_cast<size_t> (slotNumber - 1)].id, sqn::PortFn::Out }; }
sqn::PortRef cvRead (const sqn::Document& d, int slotNumber) { return { sqn::CanvasKind::Slot, d.slots[static_cast<size_t> (slotNumber - 1)].id, sqn::PortFn::Read }; }
juce::Point<float> nodeCentre (ui::CanvasView& cv, sqn::CanvasKind k, uint32_t id) { return cv.toScreen (cv.nodeRect (k, id).getCentre()); }
// A cable from an output to an input as the mouse does it: press, move, release.
void dragCable (ui::CanvasView& cv, const sqn::PortRef& from, const sqn::PortRef& to)
{
    const auto a = cv.portScreenPos (from), b = cv.portScreenPos (to);
    cv.press (a, false);
    cv.dragTo ((a + b) * 0.5f);
    cv.dragTo (b);
    cv.release (b);
}

// The sound changes under a drag (a preset of the host; an undo by a key): what was dragged belonged to the sound before, and
// the cables of the others follow the new one.
void canvasStaleDragTests()
{
    for (const bool refreshedFirst : { false, true })
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.setSize (960, 600);
        CHECK (proc.load (sqn::fromPatchDef (canvasPatchDef())).ok);
        ed.showTab (kTabCanvas);
        ed.refreshNow();
        auto& cv = ed.canvasView();
        cv.refresh();
        const auto node = proc.session().document().slots[1].id;
        const auto from = nodeCentre (cv, sqn::CanvasKind::Slot, node);
        cv.press (from, false);
        cv.dragTo (from.translated (30.0f, 40.0f));
        auto other = canvasPatchDef();
        other.slots[0].formula = "saw(ph)";
        CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (other))).ok);
        if (refreshedFirst)
            cv.refresh();
        const auto loaded = proc.session().document();
        cv.release (from.translated (30.0f, 40.0f));
        CHECK (proc.session().document() == loaded && loaded.canvas.empty());
    }

    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setSize (960, 600);
    sqn::PatchDef def;
    def.slots = { { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Osc, "tri(ph)", -1 }, { sqn::Role::Shaper, "s1", -1 }, { sqn::Role::Amp, "gate", -1 } };
    CHECK (proc.load (sqn::fromPatchDef (def)).ok);
    ed.showTab (kTabCanvas);
    ed.refreshNow();
    auto& cv = ed.canvasView();
    cv.refresh();
    const auto& d = proc.session().document();
    const auto amp = d.slots[3].id, shaper = d.slots[2].id;
    const auto from = nodeCentre (cv, sqn::CanvasKind::Slot, amp);
    cv.press (from, false);
    cv.dragTo (from.translated (30.0f, 20.0f));
    CHECK (proc.execute (sqn::SetFormula { shaper, "s2" }).ok);
    cv.refresh();
    bool found = false;
    for (const auto& e : cv.graph().edges)
        if (e.to.kind == sqn::CanvasKind::Slot && e.to.id == shaper && e.from.id == d.slots[1].id)
        {
            found = true;
            const auto line = cv.cableLine (e);
            CHECK (! line.empty() && cv.toScreen (line.front()).getDistanceFrom (cv.portScreenPos (e.from)) < 1.0f);
        }
    CHECK (found);
    cv.release (from.translated (30.0f, 20.0f));
}

// The items of a menu as texts, with "-" in front of the disabled ones.
juce::StringArray menuTexts (const juce::PopupMenu& m)
{
    juce::StringArray out;
    for (juce::PopupMenu::MenuItemIterator it (m); it.next();)
        if (! it.getItem().isSeparator)
            out.add ((it.getItem().isEnabled ? juce::String() : juce::String ("-")) + it.getItem().text);
    return out;
}

// The canvas extras: the small curve in the slot nodes, "drop a node onto a cable", the context menu.
void canvasExtrasTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    ui::setLangEnvIgnoredForTests (true);
    const auto before = ui::langChoice();
    auto overlaps = [] (ui::CanvasView& cv, const char* what, const std::string& id)
    {
        const auto& nodes = cv.graph().nodes;
        for (size_t i = 0; i < nodes.size(); ++i)
            for (size_t k = i + 1; k < nodes.size(); ++k)
                CHECKM (! cv.nodeRect (nodes[i].kind, nodes[i].id).intersects (cv.nodeRect (nodes[k].kind, nodes[k].id)), "%s %s: two nodes overlap", id.c_str(), what);
    };
    for (const char* themeId : { "neon-cyber", "industrial", "oszilloskop" })
        for (const auto choice : { ui::LangChoice::De, ui::LangChoice::En })
        {
            ui::UserSettings::set ("theme", themeId);
            ui::setLangChoice (choice);
            SqnProcessor proc;
            proc.startChoiceDone();
            proc.prepareToPlay (48000.0, 256);
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& ed = static_cast<SqnEditor&> (*base);
            auto& session = proc.session();
            ed.setSize (960, 600);
            ed.showTab (kTabCanvas);
            auto& cv = ed.canvasView();
            auto load = [&] (const sqn::PatchDef& def)
            {
                CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (def))).ok);
                ed.refreshNow();
            };
            auto picture = [&] { return cv.createComponentSnapshot (cv.getLocalBounds()); };
            auto differing = [] (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> r)
            {
                int n = 0;
                for (int y = r.getY(); y < r.getBottom(); ++y)
                    for (int x = r.getX(); x < r.getRight(); ++x)
                        n += a.getPixelAt (x, y) != b.getPixelAt (x, y);
                return n;
            };

            // ---- the small curve
            load (canvasPatchDef());
            cv.fitAll();
            const auto first = session.document().slots[0].id;
            CHECK (! cv.miniRect (first).isEmpty() && cv.nodeRect (sqn::CanvasKind::Slot, first).contains (cv.miniRect (first)));
            const auto* curve = cv.miniCurve (first);
            CHECK (curve != nullptr && curve->valid);
            picture();
            const int computed = cv.miniComputeCount();
            picture();
            cv.refresh();
            picture();
            CHECKM (cv.miniComputeCount() == computed, "an unchanged patch computes no curve again");
            CHECK (proc.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.7f }).ok);
            ed.refreshNow();
            picture();
            CHECKM (cv.miniComputeCount() > computed, "a moved knob computes the curves again");
            {
                const auto box = cv.miniRect (first);
                const juce::Rectangle<int> onScreen = juce::Rectangle<float> (cv.toScreen (box.getTopLeft()), cv.toScreen (box.getBottomRight())).toNearestInt().reduced (2);
                const auto with = picture();
                cv.showMiniCurves = false;
                const auto without = picture();
                cv.showMiniCurves = true;
                CHECKM (differing (with, without, onScreen) > 10, "the curve is drawn");
                // zoomed far out it is left out
                while (cv.zoom() >= ui::CanvasView::kMiniMinZoom)
                    cv.zoomAt (cv.canvasArea().getCentre().toFloat(), 0.8f);
                const auto farWith = picture();
                cv.showMiniCurves = false;
                const auto farWithout = picture();
                cv.showMiniCurves = true;
                CHECK (differing (farWith, farWithout, cv.getLocalBounds()) == 0);
                cv.fitAll();
            }
            // Every shipped patch: in the default places and arranged every slot has its curve and nothing overlaps.
            std::vector<std::pair<std::string, sqn::Document>> shipped;
            for (const auto& p : sqn::builtinPresets())
                shipped.emplace_back (p.id, p.doc);
            for (const auto& p : sqn::builtinTemplates())
                shipped.emplace_back (p.id, p.doc);
            for (const auto& [id, doc] : shipped)
            {
                CHECK (session.load (doc).ok);  // load, not a step: all presets together would fill the undo history
                ed.refreshNow();
                for (const bool arranged : { false, true })
                {
                    if (arranged)
                        cv.arrange();
                    overlaps (cv, arranged ? "arranged" : "default", id);
                    for (const auto& s : session.document().slots)
                        CHECKM (! cv.miniRect (s.id).isEmpty(), "%s: no room for a curve", id.c_str());
                }
                picture();
            }

            // ---- drop a node onto a cable: Osc -> Amp, the Shaper (slot 2) is dragged onto it
            sqn::PatchDef splice;
            splice.name = "splice";
            splice.slots = { { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Shaper, "tanh(2.0 * x)", -1 }, { sqn::Role::Amp, "s1 * exp(-t) + s1 * 0.1", -1 } };
            auto place = [&] (int slot, float x, float y)
            {
                CHECK (proc.execute (sqn::SetNodePos { sqn::CanvasKind::Slot, session.document().slots[static_cast<size_t> (slot)].id, x, y, false }).ok);
                ed.refreshNow();
            };
            load (splice);
            place (0, 0.0f, 96.0f);
            place (1, 208.0f, 256.0f);
            place (2, 416.0f, 96.0f);
            cv.fitAll();
            const auto d0 = session.document();
            const auto shaper = d0.slots[1].id;
            sqn::GraphEdge cable;
            sqn::SpliceIssue issue = sqn::SpliceIssue::None;
            std::vector<juce::Point<float>> line;
            for (const auto& e : cv.graph().edges)
                if (e.from == cvOut (d0, 1) && e.to == cvRead (d0, 3))
                    cable = e, line = cv.cableLine (e);
            CHECK (line.size() > 2);
            auto lineMiddle = cv.toScreen (line[line.size() / 2]);
            {
                const size_t depth = session.undoDepth();
                cv.press (nodeCentre (cv, sqn::CanvasKind::Slot, shaper), false);
                cv.dragTo (lineMiddle);
                sqn::GraphEdge over;
                CHECK (cv.spliceTarget (over, issue) && issue == sqn::SpliceIssue::None && over == cable);
                CHECK (cv.hint().isNotEmpty());
                shot (ed, "canvas-splice-over");
                cv.release (lineMiddle);
                ed.refreshNow();
                const auto after = session.document();
                CHECK (session.undoDepth() == depth + 1);
                CHECK (after.slots[1].formula == "tanh(2.0 * x)");  // its x is slot 1 already
                CHECK (after.slots[2].formula == "s2 * exp(-t) + s2 * 0.1");
                CHECKM (cv.hint().contains (": 2)") && cv.hint().contains (" x"), "the message says how many places changed and what the slot takes as x: %s", cv.hint().toRawUTF8());
                shot (ed, "canvas-splice-done");
                // the way in front of the Shaper stays visible: its x has a cable, which only the formula can change
                sqn::GraphEdge x;
                for (const auto& e : cv.graph().edges)
                    if (e.from == cvOut (after, 1) && e.to == cvRead (after, 2))
                        x = e;
                CHECK (x.kind == sqn::EdgeKind::ShaperInput && cv.cableLine (x).size() > 1);
                const auto onX = cv.cableLine (x);
                const auto xItems = menuTexts (cv.buildMenu (cv.portScreenPos (cvRead (after, 2))));
                CHECKM (xItems.contains ("-" + tr (Text::canvas_menu_why_x)), "the menu says why x cannot be cut: %s", xItems.joinIntoString ("|").toRawUTF8());
                cv.selectEdge (x);
                CHECK (cv.deleteSelection() && cv.hint() == tr (Text::canvas_hint_x));
                cv.clearSelection();
                CHECK (session.document() == after);
                ed.undo();
                ed.refreshNow();
                CHECK (session.document() == d0);
            }
            {
                // the formula changes while the node is held over the cable: the drop goes by the new one
                cv.press (nodeCentre (cv, sqn::CanvasKind::Slot, shaper), false);
                cv.dragTo (lineMiddle);
                CHECK (proc.execute (sqn::SetFormula { d0.slots[2].id, "s1 * 0.3" }).ok);
                cv.release (lineMiddle);
                CHECKM (session.document().slots[2].formula == "s2 * 0.3", "%s", session.document().slots[2].formula.c_str());
                ed.undo();
                ed.undo();
                ed.refreshNow();
                CHECK (session.document() == d0);
                // another sound comes in: nothing is switched and no cable stays lit
                cv.press (nodeCentre (cv, sqn::CanvasKind::Slot, shaper), false);
                cv.dragTo (lineMiddle);
                CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (canvasPatchDef()))).ok);
                cv.refresh();
                const auto other = session.document();
                sqn::GraphEdge over;
                CHECK (! cv.spliceTarget (over, issue));
                cv.release (lineMiddle);
                CHECK (session.document() == other);
                ed.undo();
                ed.refreshNow();
                CHECK (session.document() == d0);
            }
            {
                // no cable under the node: it only moves
                cv.press (nodeCentre (cv, sqn::CanvasKind::Slot, shaper), false);
                const auto away = nodeCentre (cv, sqn::CanvasKind::Slot, shaper) + juce::Point<float> (0.0f, 40.0f);
                cv.dragTo (away);
                sqn::GraphEdge over;
                CHECK (! cv.spliceTarget (over, issue));
                cv.release (away);
                ed.refreshNow();
                auto rest = session.document();
                rest.canvas = d0.canvas;
                CHECK (rest == d0);
                ed.undo();
                ed.refreshNow();
            }
            {
                // backwards: the Shaper after the Amp cannot go between; the node is only moved and the line says why
                sqn::PatchDef back = splice;
                back.slots = { { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Amp, "s1", -1 }, { sqn::Role::Shaper, "tanh(2.0 * x)", -1 } };
                load (back);
                place (0, 0.0f, 96.0f);
                place (1, 416.0f, 96.0f);
                place (2, 208.0f, 256.0f);
                cv.fitAll();
                const auto b0 = session.document();
                for (const auto& e : cv.graph().edges)
                    if (e.from == cvOut (b0, 1) && e.to == cvRead (b0, 2))
                        line = cv.cableLine (e);
                lineMiddle = cv.toScreen (line[line.size() / 2]);
                cv.press (nodeCentre (cv, sqn::CanvasKind::Slot, b0.slots[2].id), false);
                cv.dragTo (lineMiddle);
                sqn::GraphEdge over;
                CHECK (cv.spliceTarget (over, issue) && issue == sqn::SpliceIssue::Rule);
                const auto why = cv.hint();
                CHECK (why.isNotEmpty());
                shot (ed, "canvas-splice-refused");
                cv.release (lineMiddle);
                ed.refreshNow();
                CHECK (cv.hint() == why && session.document().slots[1].formula == "s1" && session.document().slots[2].formula == "tanh(2.0 * x)");
            }

            // ---- the context menu
            load (canvasPatchDef());
            CHECK (proc.execute (sqn::makeFormulaEdit (session.document(), session.document().slots[2].id, "exp(-t * 3.0) * s1")).ok);
            ed.refreshNow();
            cv.fitAll();
            {
                const auto d = session.document();
                const auto osc = d.slots[0].id;
                auto menu = cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, osc));
                auto items = menuTexts (menu);
                CHECK (items.contains (tr (Text::canvas_menu_open)) && items.contains (tr (Text::canvas_menu_switch_off)));
                CHECKM (items.contains (tr (Text::canvas_menu_delete_slot)), "a slot that is read can go, its cables are cut or joined: %s", items.joinIntoString ("|").toRawUTF8());
                CHECK (items.contains (tr (Text::canvas_arrange)) && items.contains (tr (Text::canvas_fit_all)));
                size_t depth = session.undoDepth();
                cv.performMenu (ui::CanvasView::kSwitch);
                CHECK (session.document().slots[0].bypass && session.undoDepth() == depth + 1);
                CHECK (menuTexts (cv.buildSelectionMenu()).contains (tr (Text::canvas_menu_switch_on)));
                ed.undo();
                ed.refreshNow();
                int opened = 0;
                auto keep = cv.onOpenSlot;
                cv.onOpenSlot = [&] (sqn::SlotId id) { opened = static_cast<int> (id); };
                cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, osc));
                cv.performMenu (ui::CanvasView::kOpen);
                CHECK (opened == static_cast<int> (osc));
                cv.onOpenSlot = keep;
                // another sound under the open menu: the entry was not about it
                cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, d.slots[3].id));
                CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (canvasPatchDef()))).ok);
                const auto other = session.document();
                cv.performMenu (ui::CanvasView::kDeleteSlot);
                CHECK (session.document() == other);
                ed.undo();
                ed.refreshNow();
                // delete a slot nobody reads
                cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, d.slots[3].id));
                cv.performMenu (ui::CanvasView::kDeleteSlot);
                CHECK (session.document().slots.size() == 3);
                ed.undo();
                ed.refreshNow();
                // the cable: disconnect
                sqn::GraphEdge read;
                for (const auto& e : cv.graph().edges)
                    if (e.from == cvOut (d, 1) && e.to == cvRead (d, 3))
                        read = e;
                auto onCable = cv.cableLine (read);
                menu = cv.buildMenu (cv.toScreen (onCable[onCable.size() / 2]));
                CHECK (menuTexts (menu).contains (tr (Text::canvas_menu_cut)));
                cv.performMenu (ui::CanvasView::kCut);
                CHECK (session.document().slots[2].formula != d.slots[2].formula);
                ed.undo();
                ed.refreshNow();
                // the input port offers the same, the empty canvas adds a slot at the point
                CHECK (menuTexts (cv.buildMenu (cv.portScreenPos (cvRead (d, 3))))[0].startsWith (tr (Text::canvas_menu_cut_from, { { "name", "" } }).upToFirstOccurrenceOf (" ", false, false)));
                const auto empty = cv.canvasArea().getBottomRight().toFloat() - juce::Point<float> (130.0f, 90.0f);
                items = menuTexts (cv.buildMenu (empty));
                CHECK (items.contains (tr (Text::canvas_menu_add_slot)));
                const auto at = cv.toCanvas (empty);
                depth = session.undoDepth();
                cv.performMenu (ui::CanvasView::kAddSlot);
                ed.refreshNow();
                CHECK (session.document().slots.size() == 5 && session.undoDepth() == depth + 1);
                CHECK (cv.nodeRect (sqn::CanvasKind::Slot, session.document().slots[4].id).getPosition().getDistanceFrom (at) < 2.0f);
                ed.undo();
                ed.refreshNow();
                CHECK (session.document() == d);
                // a macro that turns two knobs of one slot: its cable is offered once
                for (const auto& preset : sqn::builtinPresets())
                {
                    CHECK (session.load (preset.doc).ok);
                    ed.refreshNow();
                    cv.fitAll();
                    for (const auto& s : session.document().slots)
                    {
                        auto texts = menuTexts (cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, s.id)));
                        texts.removeString ("-" + tr (Text::canvas_menu_why_shown));
                        const auto all = texts.joinIntoString ("|");
                        auto unique = texts;
                        unique.removeDuplicates (false);
                        CHECKM (unique.size() == texts.size(), "%s: a menu entry twice: %s", preset.id, all.toRawUTF8());
                    }
                }
                // ---- delete a slot, join its cables (the opposite of dropping it onto one)
                {
                    sqn::PatchDef chain;
                    chain.name = "delete-test";
                    chain.slots = { { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Shaper, "tanh(2.0 * x)", -1 }, { sqn::Role::Shaper, "s2 * 0.5 + s2", -1 } };
                    load (chain);
                    cv.fitAll();
                    const auto c0 = session.document();
                    shot (ed, "canvas-delete-before");
                    cv.selectNode (sqn::CanvasKind::Slot, c0.slots[1].id);
                    const size_t steps = session.undoDepth();
                    CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
                    ed.refreshNow();
                    CHECK (session.undoDepth() == steps + 1 && session.document().slots.size() == 2 && session.document().slots[1].formula == "s1 * 0.5 + s1");
                    CHECKM (cv.hint().contains (tr (Text::canvas_delete_joined, { { "to", tr (Text::canvas_name_slot, { { "n", "2" } }) }, { "from", tr (Text::canvas_name_slot, { { "n", "1" } }) } })),
                            "the line says what was joined: %s", cv.hint().toRawUTF8());
                    shot (ed, "canvas-delete-after");
                    ed.undo();
                    ed.refreshNow();
                    CHECK (session.document() == c0);
                    // typed, not yet applied: it counts, and it does not come back over the result
                    replaceFormula (*ed.slotList().row (2), "s2 * 0.25");
                    CHECK (ed.slotList().row (2)->commitPending());
                    cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, c0.slots[1].id));
                    cv.performMenu (ui::CanvasView::kDeleteSlot);
                    ed.refreshNow();
                    pump (600);
                    CHECKM (session.document().slots[1].formula == "s1 * 0.25", "%s", session.document().slots[1].formula.c_str());
                    // the only Osc stays, and the menu says why
                    const auto only = menuTexts (cv.buildMenu (nodeCentre (cv, sqn::CanvasKind::Slot, session.document().slots[0].id)));
                    CHECKM (only.contains ("-" + tr (Text::canvas_menu_delete_slot)) && only.joinIntoString ("|").contains (tr (Text::canvas_delete_refused, { { "reason", "" } })),
                            "%s", only.joinIntoString ("|").toRawUTF8());
                    const auto kept = session.document();
                    cv.selectNode (sqn::CanvasKind::Slot, kept.slots[0].id);
                    CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey)) && session.document() == kept && cv.hint().isNotEmpty());
                    // cut, constant and pitch: the line names each
                    chain.slots = { { sqn::Role::Pitch, "2.0", -1 }, { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Osc, "tri(ph)", -1 },
                                    { sqn::Role::Shaper, "s2 + s3", -1 }, { sqn::Role::Amp, "gate * exp(-t)", -1 } };
                    chain.slots[1].pitchSource = 0;
                    load (chain);
                    cv.fitAll();
                    shot (ed, "canvas-delete-cut-before");
                    cv.selectNode (sqn::CanvasKind::Slot, session.document().slots[2].id);
                    CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)) && session.document().slots[2].formula == "s2");
                    ed.refreshNow();
                    shot (ed, "canvas-delete-cut-after");
                    cv.selectNode (sqn::CanvasKind::Slot, session.document().slots[0].id);
                    CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)) && session.document().slots[0].pitchSource == 0);
                    ed.refreshNow();
                    CHECKM (cv.hint().contains (tr (Text::canvas_delete_note, { { "to", tr (Text::canvas_name_slot, { { "n", "1" } }) } })), "%s", cv.hint().toRawUTF8());
                    // a morph node needs both inputs: nothing to join, nothing deleted
                    load (canvasPatchDef());
                    sqn::MorphDoc m;
                    m.present = true;
                    m.a = { false, session.document().slots[0].id };
                    m.b = { false, session.document().slots[1].id };
                    CHECK (proc.execute (sqn::SetMorph { 0, m }).ok);
                    ed.refreshNow();
                    cv.fitAll();
                    const auto held = session.document();
                    cv.selectNode (sqn::CanvasKind::Slot, held.slots[0].id);
                    CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)) && session.document() == held);
                    CHECK (cv.hint() == tr (Text::canvas_delete_node, { { "names", tr (Text::canvas_name_morph, { { "n", "1" } }) } }));
                    ed.refreshNow();
                    shot (ed, "canvas-delete-morph");
                }
                load (canvasPatchDef());
                // eight slots: no more
                while (session.document().slots.size() < 8)
                    CHECK (proc.execute (sqn::AddSlot { 0, -1, ui::SlotList::newSlot (session.document()) }).ok);
                ed.refreshNow();
                items = menuTexts (cv.buildMenu (cv.canvasArea().getBottomRight().toFloat() - juce::Point<float> (8.0f, 8.0f)));
                CHECK (items.contains ("-" + tr (Text::canvas_menu_add_slot)) && items.contains ("-" + tr (Text::canvas_menu_why_full)));
                // Shift+F10 opens the same menu for the selection, without a window here
                int shown = 0;
                cv.showMenu = [&] (ui::CanvasView&, juce::PopupMenu m, juce::Rectangle<int>) { shown = m.getNumItems(); };
                CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0)) && shown > 0);
                cv.showMenu = nullptr;
            }
        }
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);
    ui::UserSettings::set ("theme", "neon-cyber");
}

// "Turn number into a knob" (number_knob.h): the right-click menu and Shift+F10, one undo step, the messages, both languages, three themes.
void numberKnobTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    ui::setLangEnvIgnoredForTests (true);
    const auto before = ui::langChoice();
    for (const char* themeId : { "neon-cyber", "industrial", "oszilloskop" })
        for (const auto choice : { ui::LangChoice::De, ui::LangChoice::En })
        {
            ui::UserSettings::set ("theme", themeId);
            ui::setLangChoice (choice);
            SqnProcessor proc;
            proc.startChoiceDone();
            proc.prepareToPlay (48000.0, 256);
            std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
            auto& ed = static_cast<SqnEditor&> (*base);
            auto& session = proc.session();
            ed.setSize (960, 600);
            sqn::PatchDef def;
            def.name = "number";
            def.slots = { { sqn::Role::Osc, "sin(tau * ph) * 440.0 + -0.5 + sin(tau * ph) ^ 2", -1 }, { sqn::Role::Amp, "gate", -1 } };
            CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (def))).ok);
            ed.refreshNow();
            auto* row = ed.slotList().row (0);
            auto& field = row->formulaField();
            const auto text = field.getText();
            const int at440 = text.indexOf ("440"), atHalf = text.indexOf ("0.5"), atTwo = text.lastIndexOf ("2");

            // the menu: the entry for the number, then the field's own; no entry off a number
            const auto items = menuTexts (field.buildMenu (at440));
            CHECK (items[0] == tr (Text::number_turn, { { "number", "440.0" } }));
            for (const auto key : { Text::field_cut, Text::field_copy, Text::field_paste, Text::field_select_all, Text::field_undo })
                CHECK (items.contains (tr (key)) || items.contains ("-" + tr (key)));
            CHECK (menuTexts (field.buildMenu (0))[0] != items[0] && menuTexts (field.buildMenu (0)).size() + 1 == items.size());
            // an exponent: off, and the next line says why
            const auto off = menuTexts (field.buildMenu (atTwo));
            CHECK (off[0] == "-" + tr (Text::number_off, { { "number", "2" } }) && off[1] == "-" + tr (Text::number_why_calculation));
            // the place under the mouse
            const auto r = field.getTextBounds ({ atHalf, atHalf + 3 }).getRectangle (0);
            CHECK (field.numberCharAt (r.getCentre()) == atHalf);
            CHECK (field.numberCharAt (field.getTextBounds ({ 0, 3 }).getRectangle (0).getCentre()) == -1);
            juce::StringArray byKey;
            field.showKeyMenu = [&byKey] (ui::FormulaEditor&, juce::PopupMenu m, juce::Rectangle<int>) { byKey = menuTexts (m); };
            field.setCaretPosition (at440 + 1);
            CHECK (field.keyPressed (juce::KeyPress (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier, 0)) && byKey == items);

            // choosing it: formula and knob in one undo step, the sound of the engine gets the same number, the host its parameter
            const auto patch = sqn::serializePatch (session.document());
            const int params = proc.getParameters().size();
            field.buildMenu (at440);
            field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
            ed.refreshNow();
            CHECK (field.getText() == "sin(tau * ph) * k1 + -0.5 + sin(tau * ph) ^ 2");
            CHECK (session.document().knobs[0].value == 440.0f && session.document().knobs[0].def == 440.0f);
            CHECK (session.document().knobs[0].min == 0.0f && session.document().knobs[0].max == 512.0f || session.document().knobs[0].max == 1000.0f);
            CHECK (proc.getParameters().size() == params);
            CHECK (ed.statusText() == tr (Text::number_done, { { "number", "440.0" }, { "knob", "k1" } }));
            CHECK (session.undo().ok && sqn::serializePatch (session.document()) == patch);
            ed.refreshNow();
            CHECK (field.getText() == text);

            // typed text that is still waiting counts
            field.setCaretPosition (field.getText().length());
            field.insertTextAtCaret (" + 0.25");
            field.onTouched();  // what a key press does
            CHECK (row->commitPending());
            field.buildMenu (field.getText().length());
            field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
            ed.refreshNow();
            CHECK (field.getText().endsWith ("+ k1"));
            CHECK (session.undo().ok && session.undo().ok && sqn::serializePatch (session.document()) == patch);
            ed.refreshNow();

            // no free knob, and a formula with an error: the entry says it, the patch stays
            for (int k = 0; k < sqn::kNumKnobs; ++k)
                CHECK (proc.execute (sqn::RenameParam { sqn::ParamKind::Knob, k, "n" }).ok);
            ed.refreshNow();
            const auto full = sqn::serializePatch (session.document());
            field.buildMenu (at440);
            field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
            CHECK (ed.statusText() == tr (Text::number_why_no_knob) && sqn::serializePatch (session.document()) == full);
            CHECK (proc.execute (sqn::SetFormula { session.document().slots[0].id, "sin(0.5" }).ok);
            ed.refreshNow();
            field.buildMenu (4);
            field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
            CHECK (ed.statusText() == tr (Text::number_why_formula) && field.getText() == "sin(0.5");
        }
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);
}

void canvasTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    auto& cv = ed.canvasView();
    ed.setSize (960, 600);
    ed.showTab (kTabCanvas);
    ed.refreshNow();
    CHECK (ed.currentTab() == kTabCanvas && ed.canvasWide());
    CHECK (! ed.slotViewport().isVisible());  // the canvas takes the width of the slot list
    CHECK (cv.getWidth() > 800 && cv.getHeight() > 400);
    CHECK (! cv.animating());  // nothing runs while the window is not shown, and while the canvas is hidden

    SQN_COVERS_END ();
    // a) every factory preset: a node for every slot in the order of their number, every cable of the graph is drawn between existing nodes
    for (const auto& preset : sqn::builtinPresets())
    {
        CHECK (proc.execute (sqn::makeSetPatch (preset.doc)).ok);
        ed.refreshNow();
        cv.fitAll();
        const auto& d = session.document();
        int slotNodes = 0;
        float lastX = -1.0e9f;
        for (const auto& n : cv.graph().nodes)
            if (n.kind == sqn::CanvasKind::Slot)
            {
                ++slotNodes;
                const auto r = cv.nodeRect (n.kind, n.id);
                CHECKM (r.getX() > lastX, "%s: slot nodes are not left to right", preset.id);
                lastX = r.getX();
                CHECK (cv.canvasArea().toFloat().contains (cv.toScreen (r.getCentre())));  // "Alles zeigen" shows it
            }
        CHECK (slotNodes == static_cast<int> (d.slots.size()));
        CHECK (cv.graph().find (sqn::CanvasKind::Output, 1) != nullptr && cv.graph().find (sqn::CanvasKind::Xy, 1) != nullptr);
        for (const auto& e : cv.graph().edges)
            CHECK (cv.graph().find (e.from.kind, e.from.id) != nullptr && cv.graph().find (e.to.kind, e.to.id) != nullptr);
        // the same graph as the core builds from the document: one source of truth
        CHECK (cv.graph().edges == sqn::buildGraph (d).edges);
        // no cable runs through a node
        for (const auto& e : cv.graph().edges)
        {
            std::vector<sqn::Point2> line;
            for (const auto& p : cv.cableLine (e))
                line.push_back ({ p.x, p.y });
            CHECKM (line.size() >= 2, "%s: a cable without a line", preset.id);
            for (const auto& n : cv.graph().nodes)
            {
                const auto r = cv.nodeRect (n.kind, n.id);
                CHECKM (! sqn::runsThrough (line, { r.getX(), r.getY(), r.getWidth(), r.getHeight() }), "%s: a cable runs through a node", preset.id);
            }
        }
        if (std::string (preset.id) == "kick")
        {
            shot (ed, "canvas-kick");
            bool pitchCable = false;
            for (const auto& e : cv.graph().edges)
                pitchCable = pitchCable || e.kind == sqn::EdgeKind::PitchSource;
            CHECK (pitchCable);
        }
    }

    // a2) a macro on the resonance and on effect settings has a cable, and its tooltip names the setting
    const auto langBefore = ui::langChoice();
    for (const auto lang : { ui::LangChoice::De, ui::LangChoice::En })
    {
        ui::setLangChoice (lang);
        for (const auto& preset : sqn::builtinPresets())
        {
            const bool reso = preset.doc.resonanceMacro.macro >= 0;
            if (! reso && preset.doc.fxMacroBindings.empty())
                continue;
            CHECK (proc.execute (sqn::makeSetPatch (preset.doc)).ok);
            ed.refreshNow();
            cv.fitAll();
            for (const auto& e : cv.graph().edges)
            {
                if (e.to.fn != sqn::PortFn::Resonance && e.to.fn != sqn::PortFn::EffectParam)
                    continue;
                CHECK (e.from.kind == sqn::CanvasKind::Macro && e.kind == sqn::EdgeKind::Derived);
                const auto line = cv.cableLine (e);
                bool named = false;  // some point of the cable that is its own shows the tooltip with the setting
                const auto name = e.to.fn == sqn::PortFn::Resonance ? tr (ui::Text::canvas_port_resonance_long) : ui::CanvasView::effectSettingName (e.to.param);
                for (size_t i = 0; i + 1 < line.size() && ! named; ++i)
                    for (float t = 0.1f; t < 1.0f && ! named; t += 0.2f)
                    {
                        cv.hover (cv.toScreen (line[i] + (line[i + 1] - line[i]) * t));
                        named = cv.getTooltip().contains (name);
                    }
                CHECKM (named, "%s: the tooltip does not name %s", preset.id, name.toRawUTF8());
            }
        }
    }
    ui::setLangChoice (langBefore);

    // a3) "Arrange": one click, one undo step, positions only; everything is in view and a second click changes nothing
    {
        const auto sizeBefore = std::pair (ed.getWidth(), ed.getHeight());
        for (const auto& size : { std::pair (960, 600), std::pair (800, 500) })
        {
            ed.setSize (size.first, size.second);
            ed.refreshNow();
            CHECK (cv.arrangeButton().isVisible() && cv.arrangeButton().getButtonText().isNotEmpty() && cv.arrangeButton().getTooltip().isNotEmpty());
            CHECK (cv.getLocalBounds().contains (cv.arrangeButton().getBounds()));
            for (const auto& preset : sqn::builtinPresets())
            {
                CHECK (session.load (preset.doc).ok);  // load, not a step: all presets together would fill the undo history
                ed.refreshNow();
                const auto before = session.document();
                const size_t depth = session.undoDepth();
                cv.arrange();
                const auto after = session.document();
                auto rest = after;
                rest.canvas = before.canvas;
                CHECKM (rest == before, "%s: arrange changed more than positions", preset.id);
                CHECK (session.undoDepth() == depth + (after == before ? 0 : 1));
                for (const auto& n : cv.graph().nodes)
                    CHECKM (cv.canvasArea().toFloat().expanded (1.0f).contains (cv.toScreen (cv.nodeRect (n.kind, n.id).getCentre())), "%s: a node is out of view", preset.id);
                cv.arrange();
                CHECKM (session.document() == after, "%s: a second arrange moved something", preset.id);
                if (! (after == before))
                    CHECK (session.undo().ok && session.document() == before);
            }
        }
        ed.setSize (sizeBefore.first, sizeBefore.second);
    }

    SQN_COVERS ("P2-8.3", "P2-8.4", "P2-8.5", "P2-8.6");
    // b) cables on a small patch
    CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (canvasPatchDef()))).ok);
    ed.refreshNow();
    cv.fitAll();
    shot (ed, "canvas-empty-cables");
    {
        const auto& d = session.document();
        const std::string before = sqn::serializePatch (d);
        const size_t depth = session.undoDepth();
        const float soundBefore = soundRms (proc);
        // dragging from slot 1: its own input and nothing to its left; slots 2 to 4 light up. The forward rule gives the hint at once.
        const auto a = cv.portScreenPos (cvOut (d, 1));
        cv.press (a, false);
        CHECK (cv.isDraggingCable());
        CHECK (cv.portLit (cvRead (d, 4)) && cv.portLit (cvRead (d, 2)) && ! cv.portLit (cvRead (d, 1)));
        cv.release (a);
        CHECK (! cv.isDraggingCable());
        // from slot 3: slots 1 to 3 are greyed (a slot reads only smaller numbers), slot 4 lights up, and the reason is named
        cv.press (cv.portScreenPos (cvOut (d, 3)), false);
        CHECK (cv.portGreyed (cvRead (d, 1)) && cv.portGreyed (cvRead (d, 2)) && cv.portGreyed (cvRead (d, 3)) && cv.portLit (cvRead (d, 4)));
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_backward));
        // the pitch input takes only Pitch slots: nothing lights up there
        CHECK (! cv.portLit ({ sqn::CanvasKind::Slot, d.slots[1].id, sqn::PortFn::PitchSource }));
        shot (ed, "canvas-dragging-cable");
        // drop on a refused input: nothing changes, the reason stays visible
        const auto refused = cv.portScreenPos (cvRead (d, 2));
        cv.dragTo (refused);
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_backward));
        cv.release (refused);
        CHECK (sqn::serializePatch (session.document()) == before && session.undoDepth() == depth);
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_backward));  // the reason stays visible ...
        ed.refreshNow();
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_backward));  // ... also after the editor's refresh
        // another reason, dropped without dragging over the input first: an Osc slot on the pitch input of slot 2
        const sqn::PortRef pitchIn { sqn::CanvasKind::Slot, d.slots[1].id, sqn::PortFn::PitchSource };
        cv.press (cv.portScreenPos (cvOut (d, 1)), false);
        CHECK (cv.portGreyed (pitchIn) && cv.hint().isEmpty());
        cv.release (cv.portScreenPos (pitchIn));
        ed.refreshNow();
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_wrong_type));
        CHECK (sqn::serializePatch (session.document()) == before && session.undoDepth() == depth);

        // a valid cable: slot 2 into slot 4. The formula reads s2, it is one undo step, the cable exists and is selected
        dragCable (cv, cvOut (d, 2), cvRead (d, 4));
        CHECK (session.document().slots[3].formula == "tanh(2.0 * x) + s2");
        CHECK (session.undoDepth() == depth + 1);
        sqn::GraphEdge sel;
        CHECK (cv.selectedEdge (sel) && sel.from == cvOut (d, 2) && sel.to == cvRead (d, 4) && sel.kind == sqn::EdgeKind::Read);
        CHECK (session.status().ok());
        shot (ed, "canvas-cable-added");
        const float soundWith = soundRms (proc);
        CHECKM (std::abs (soundWith - soundBefore) > 0.05f * soundBefore, "the cable does not change the sound: rms %.4f before, %.4f with it", soundBefore, soundWith);
        // Delete removes the selected cable: back to the old formula, again one step; one Undo brings the cable back
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
        CHECK (session.document().slots[3].formula == "tanh(2.0 * x)" && session.undoDepth() == depth + 2);
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().slots[3].formula == "tanh(2.0 * x) + s2" && session.undoDepth() == depth + 1);
        CHECK (std::any_of (cv.graph().edges.begin(), cv.graph().edges.end(), [&] (const auto& e) { return e.from == cvOut (session.document(), 2) && e.to == cvRead (session.document(), 4); }));
        ed.undo();
        ed.refreshNow();
        CHECK (sqn::serializePatch (session.document()) == before);
        // derived cables (the output) cannot be cut: a hint says why, nothing changes
        sqn::GraphEdge derived;
        for (const auto& e : cv.graph().edges)
            if (e.kind == sqn::EdgeKind::Derived)
                derived = e;
        cv.selectEdge (derived);
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::backspaceKey)));
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_derived) && sqn::serializePatch (session.document()) == before);
        // clicking on a cable selects it (the hit test is on the curve; a node in front of it is hit first, so slot 4 is moved out of the way)
        const auto low = sqn::nodePos (session.document(), sqn::CanvasKind::Slot, session.document().slots[3].id);
        CHECK (proc.execute (sqn::SetNodePos { sqn::CanvasKind::Slot, session.document().slots[3].id, low.x, low.y + 220.0f, false }).ok);
        ed.refreshNow();
        cv.fitAll();
        dragCable (cv, cvOut (session.document(), 2), cvRead (session.document(), 4));
        cv.clearSelection();
        sqn::GraphEdge added;
        for (const auto& e : cv.graph().edges)
            if (e.from == cvOut (session.document(), 2) && e.to == cvRead (session.document(), 4))
                added = e;
        const auto line = cv.cableLine (added);  // it may go around a node, so the click is taken from the way it really runs
        juce::Point<float> middle;
        float longest = -1.0f;
        for (size_t i = 1; i < line.size(); ++i)
            if (line[i - 1].getDistanceFrom (line[i]) > longest)
            {
                longest = line[i - 1].getDistanceFrom (line[i]);
                middle = cv.toScreen ((line[i - 1] + line[i]) * 0.5f);
            }
        cv.press (middle, false);
        cv.release (middle);
        CHECK (cv.selectedEdge (sel) && sel.to == added.to);
        ed.undo();
        ed.undo();
        ed.refreshNow();
        CHECK (sqn::serializePatch (session.document()) == before);
    }

    SQN_COVERS ("P2-8.7");
    // pitch source: Pitch slot to the Osc's pitch input, and nothing else is accepted there
    {
        sqn::PatchDef pd;
        pd.slots = { { sqn::Role::Pitch, "12.0", -1 }, { sqn::Role::Amp, "exp(-t)", -1 }, { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Osc, "tri(ph)", -1 } };
        CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (pd))).ok);
        ed.refreshNow();
        cv.fitAll();
        const auto& d = session.document();
        const sqn::PortRef pitchIn { sqn::CanvasKind::Slot, d.slots[2].id, sqn::PortFn::PitchSource };
        cv.press (cv.portScreenPos (cvOut (d, 2)), false);  // an Amp slot: no light on the pitch inputs
        CHECK (! cv.portLit (pitchIn));
        cv.release (cv.portScreenPos (cvOut (d, 2)));
        cv.press (cv.portScreenPos (cvOut (d, 1)), false);
        CHECK (cv.portLit (pitchIn));
        cv.release (cv.portScreenPos (cvOut (d, 1)));
        ed.showTab (0);
        ed.refreshNow();
        CHECK (ed.slotList().row (2)->pitchBox().getSelectedId() == 1);  // "none"
        ed.showTab (kTabCanvas);
        dragCable (cv, cvOut (d, 1), pitchIn);
        CHECK (session.document().slots[2].pitchSource == d.slots[0].id);
        ed.refreshNow();
        CHECKM (ed.slotList().row (2)->pitchBox().getSelectedId() == static_cast<int> (d.slots[0].id) + 1, "the pitch box shows item %d", ed.slotList().row (2)->pitchBox().getSelectedId());
        shot (ed, "canvas-pitch-cable");
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
        CHECK (session.document().slots[2].pitchSource == 0);
        ed.refreshNow();
        CHECK (ed.slotList().row (2)->pitchBox().getSelectedId() == 1);
        ed.undo();
        ed.undo();
        ed.refreshNow();
    }

    SQN_COVERS ("P2-8.12");
    // morph nodes and the XY pad
    {
        sqn::PatchDef pd;
        pd.name = "canvas-morph";
        pd.slots = { { sqn::Role::Osc, "sin(tau * ph)", -1 }, { sqn::Role::Osc, "tri(ph)", -1 }, { sqn::Role::Shaper, "tanh(x)", -1 }, { sqn::Role::Amp, "exp(-t)", -1 }, { sqn::Role::Osc, "morph1", -1 } };
        auto doc = sqn::fromPatchDef (pd);
        sqn::MorphDoc m;
        m.present = true;
        m.a.ref = doc.slots[0].id;
        m.b.ref = doc.slots[1].id;
        doc.morphs[0] = m;
        CHECK (proc.execute (sqn::makeSetPatch (doc)).ok);
        ed.refreshNow();
        cv.fitAll();
        const auto& d = session.document();
        CHECK (cv.graph().find (sqn::CanvasKind::Morph, 1) != nullptr);
        shot (ed, "canvas-morph");
        const sqn::PortRef morphB { sqn::CanvasKind::Morph, 1, sqn::PortFn::MorphB };
        // the node takes a Shaper (same unit as Osc) but not the Amp slot (another unit): that input stays dark
        cv.press (cv.portScreenPos (cvOut (d, 4)), false);
        CHECK (cv.portGreyed (morphB));
        cv.release (cv.portScreenPos (cvOut (d, 4)));
        cv.press (cv.portScreenPos (cvOut (d, 3)), false);
        CHECK (cv.portLit (morphB));
        cv.release (cv.portScreenPos (cvOut (d, 3)));
        dragCable (cv, cvOut (d, 3), morphB);
        CHECK (session.document().morphs[0].b.ref == d.slots[2].id);
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().morphs[0].b.ref == d.slots[1].id);
        // the pad has no corners yet: no cable can end there, and the reason says where to set them
        const sqn::PortRef cornerA { sqn::CanvasKind::Xy, 1, sqn::PortFn::CornerA };
        cv.press (cv.portScreenPos (cvOut (d, 1)), false);
        CHECK (cv.portGreyed (cornerA));
        cv.dragTo (cv.portScreenPos (cornerA));
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_pad_needs_corners));
        cv.release (cv.portScreenPos (cornerA));
        // a morph input cannot be cut (the node needs both), the node itself can be deleted and brought back
        sqn::GraphEdge inEdge;
        for (const auto& e : cv.graph().edges)
            if (e.kind == sqn::EdgeKind::MorphInput)
                inEdge = e;
        cv.selectEdge (inEdge);
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)) && session.document().morphs[0].present);
        CHECK (cv.hint() == ui::tr (ui::Text::canvas_hint_needs_input));
        cv.selectNode (sqn::CanvasKind::Morph, 1);
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)) && ! session.document().morphs[0].present);
        CHECK (cv.graph().find (sqn::CanvasKind::Morph, 1) == nullptr);
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().morphs[0].present && cv.graph().find (sqn::CanvasKind::Morph, 1) != nullptr);
        // with corners the pad takes cables
        sqn::XyDoc xy = session.document().xy;
        xy.corners = true;
        for (size_t i = 0; i < 4; ++i)
            xy.corner[i].ref = d.slots[i % 2].id;
        CHECK (proc.execute (sqn::SetXy { xy }).ok);
        ed.refreshNow();
        cv.press (cv.portScreenPos (cvOut (d, 3)), false);
        CHECK (cv.portLit (cornerA));
        cv.release (cv.portScreenPos (cvOut (d, 3)));
        dragCable (cv, cvOut (d, 3), cornerA);
        CHECK (session.document().xy.corner[0].ref == d.slots[2].id);
        shot (ed, "canvas-xy-corners");
        ed.undo();
        ed.undo();
        ed.refreshNow();
    }

    SQN_COVERS ("P2-8.8");
    // c) nodes: dragging a node is one undo step, the place is stored in the patch and survives a round trip through the file
    CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (canvasPatchDef()))).ok);
    ed.refreshNow();
    cv.fitAll();
    {
        const auto& d = session.document();
        const auto id = d.slots[1].id;
        const size_t depth = session.undoDepth();
        const auto before = cv.nodeRect (sqn::CanvasKind::Slot, id);
        const auto start = nodeCentre (cv, sqn::CanvasKind::Slot, id) + juce::Point<float> (0.0f, 10.0f);  // on the body, not on a port
        cv.press (start, false);
        CHECK (cv.isDraggingNode());
        for (int i = 1; i <= 8; ++i)
            cv.dragTo (start + juce::Point<float> (static_cast<float> (i) * 9.0f, static_cast<float> (i) * 12.0f));
        CHECK (session.undoDepth() == depth);  // nothing is committed while the mouse is down
        cv.release (start + juce::Point<float> (72.0f, 96.0f));
        CHECK (session.undoDepth() == depth + 1);  // one step for the whole drag
        const auto after = cv.nodeRect (sqn::CanvasKind::Slot, id);
        CHECK (std::abs ((after.getX() - before.getX()) * cv.zoom() - 72.0f) < 1.5f && std::abs ((after.getY() - before.getY()) * cv.zoom() - 96.0f) < 1.5f);
        CHECK (session.document().canvasPos (sqn::CanvasKind::Slot, id) != nullptr);
        CHECK (cv.nodeRect (sqn::CanvasKind::Slot, d.slots[0].id).getX() < after.getX());  // the others stay
        CHECK (! (session.document() == sqn::Document()) && session.status().ok());  // moving does not touch the sound
        shot (ed, "canvas-node-moved");
        // round trip: file -> new session -> same place; the view shows it
        const std::string bytes = session.save();
        CHECK (bytes.find ("\"layout\"") != std::string::npos);
        SqnProcessor other;
        other.startChoiceDone();
        CHECK (other.session().loadFromBytes (bytes).ok);
        CHECK (other.session().document().canvasPos (sqn::CanvasKind::Slot, other.session().document().slots[1].id) != nullptr);
        CHECK (other.session().save() == bytes);
        std::unique_ptr<juce::AudioProcessorEditor> base2 (other.createEditor());
        auto& ed2 = static_cast<SqnEditor&> (*base2);
        ed2.showTab (kTabCanvas);
        ed2.refreshNow();
        CHECK (ed2.canvasView().nodeRect (sqn::CanvasKind::Slot, other.session().document().slots[1].id) == after);
        // Undo: back at the default place
        ed.undo();
        ed.refreshNow();
        CHECK (cv.nodeRect (sqn::CanvasKind::Slot, id) == before && session.document().canvasPos (sqn::CanvasKind::Slot, id) == nullptr);
        // a click without moving stores nothing
        cv.press (start, false);
        cv.release (start);
        CHECK (session.undoDepth() == depth && cv.hasSelection());
    }

    SQN_COVERS ("P2-8.11");
    // zoom and pan: the point under the cursor stays, limits hold, "Alles zeigen" and "Auf Auswahl zoomen"
    {
        cv.fitAll();
        const auto cursor = juce::Point<float> (static_cast<float> (cv.canvasArea().getCentreX()) + 60.0f, static_cast<float> (cv.canvasArea().getCentreY()) - 30.0f);
        const auto under = cv.toCanvas (cursor);
        const float z0 = cv.zoom();
        cv.zoomAt (cursor, 1.5f);  // the pinch gesture and Cmd/Ctrl + wheel end up here
        CHECK (cv.zoom() > z0 * 1.4f && cv.zoom() < z0 * 1.6f);
        CHECK (cv.toCanvas (cursor).getDistanceFrom (under) < 0.01f);
        cv.zoomAt (cursor, 100.0f);
        CHECK (cv.zoom() <= ui::CanvasView::kMaxZoom + 1.0e-4f);
        cv.zoomAt (cursor, 0.0001f);
        CHECK (cv.zoom() >= ui::CanvasView::kMinZoom - 1.0e-4f);
        cv.zoomAt (cursor, 0.0f);  // nonsense does nothing
        CHECK (cv.zoom() >= ui::CanvasView::kMinZoom - 1.0e-4f);
        const auto o0 = cv.viewOrigin();
        cv.panBy (50.0f, -20.0f);  // two-finger scroll: the content follows the fingers
        CHECK (cv.viewOrigin().x < o0.x && cv.viewOrigin().y > o0.y);
        // Space + drag and a drag on the empty canvas pan as well
        const auto o1 = cv.viewOrigin();
        cv.press (juce::Point<float> (30.0f, 60.0f), true);
        cv.dragTo (juce::Point<float> (80.0f, 90.0f));
        cv.release (juce::Point<float> (80.0f, 90.0f));
        CHECK (cv.viewOrigin().x < o1.x && cv.viewOrigin().y < o1.y);
        cv.fitAllButton().onClick();
        for (const auto& n : cv.graph().nodes)
            CHECK (cv.canvasArea().toFloat().contains (cv.toScreen (cv.nodeRect (n.kind, n.id).getCentre())));
        cv.selectNode (sqn::CanvasKind::Slot, session.document().slots[3].id);
        cv.fitSelectionButton().onClick();
        CHECK (cv.zoom() > 1.0f && cv.canvasArea().toFloat().contains (cv.toScreen (cv.nodeRect (sqn::CanvasKind::Slot, session.document().slots[3].id).getCentre())));
        shot (ed, "canvas-zoomed");
        cv.fitAll();
    }

    SQN_COVERS ("P2-8.2");
    // a double-click on a slot opens its formula (the slot list view)
    {
        const auto id = session.document().slots[2].id;
        const auto at = nodeCentre (cv, sqn::CanvasKind::Slot, id) + juce::Point<float> (0.0f, 10.0f);
        ed.addToDesktop (0);  // the keyboard focus needs a window
        ed.setVisible (true);
        ed.slotViewport().setViewPosition (0, 0);
        pump (50);
        cv.doubleClick (at);
        CHECK (ed.currentTab() == 0 && ed.slotViewport().isVisible() && ! ed.canvasWide());
        pumpUntil ([&] { return ed.slotList().row (2)->formulaField().hasKeyboardFocus (true); }, 1000);
        CHECK (ed.slotList().row (2)->formulaField().hasKeyboardFocus (true));  // the cursor is in the formula of that slot
        const auto field = ed.slotViewport().getLocalArea (&ed.slotList().row (2)->formulaField(), ed.slotList().row (2)->formulaField().getLocalBounds());
        CHECK (ed.slotViewport().getViewPositionY() > 0 && ed.slotViewport().getLocalBounds().contains (field));  // and it is in view
        ed.setVisible (false);
        ed.removeFromDesktop();
        ed.showTab (kTabCanvas);
    }

    SQN_COVERS_END ();
    // a click on a macro node shows its knob, a double-click goes to the knob in the Sound tab; dragging still moves the node
    {
        cv.fitAll();
        const auto m2 = nodeCentre (cv, sqn::CanvasKind::Macro, 2);
        const auto click = [&] (juce::Point<float> at) { cv.press (at, false); cv.release (at); };
        const auto before = cv.nodeRect (sqn::CanvasKind::Macro, 2);
        click (m2);
        CHECK (cv.openedControls() != nullptr && cv.openedControls()->macro != nullptr && cv.openedControls()->macro->paramIndex() == 1);
        CHECK (cv.nodeRect (sqn::CanvasKind::Macro, 2) == before);
        if (auto* knob = cv.openedControls() != nullptr ? cv.openedControls()->macro : nullptr)
        {
            const auto box = cv.getLocalArea (knob, knob->getLocalBounds());
            CHECK (cv.canvasArea().contains (box) && ! box.toFloat().contains (m2));  // in view, and the node stays free for the second click
            const float old = session.document().macros[1].value;
            const float wanted = old < 0.5f ? 0.8f : 0.2f;
            knob->sliderRef().setValue (wanted, juce::sendNotificationSync);
            CHECK (std::abs (session.document().macros[1].value - wanted) < 1.0e-4f);
            ed.refreshNow();
            CHECK (cv.openedControls()->macro == knob);
            CHECK (proc.undo().ok);
            ed.refreshNow();
            CHECK (std::abs (knob->sliderRef().getValue() - old) < 1.0e-4);  // it follows
            const auto y = box.getY();
            cv.panBy (0.0f, 20.0f);
            CHECK (cv.getLocalArea (knob, knob->getLocalBounds()).getY() != y);  // and stays at its node
            cv.panBy (0.0f, -20.0f);
        }
        click (nodeCentre (cv, sqn::CanvasKind::Macro, 3));
        CHECK (cv.openedControls() != nullptr && cv.openedControls()->macro != nullptr && cv.openedControls()->macro->paramIndex() == 2);  // one at a time
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && cv.openedControls() == nullptr);
        CHECK (! cv.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));  // nothing open: Esc is not the canvas's
        click (m2);
        click (nodeCentre (cv, sqn::CanvasKind::Slot, session.document().slots[0].id));
        CHECK (cv.openedControls() != nullptr && cv.openedControls()->slot != nullptr);  // the next node's take their place
        click ({ static_cast<float> (cv.canvasArea().getX()) + 2.0f, static_cast<float> (cv.canvasArea().getBottom()) - 2.0f });
        CHECK (cv.openedControls() == nullptr);  // the empty canvas closes them
        cv.press (m2, false);
        cv.dragTo (m2 + juce::Point<float> (0.0f, -12.0f));
        cv.release (m2 + juce::Point<float> (0.0f, -12.0f));
        CHECK (cv.openedControls() == nullptr && cv.nodeRect (sqn::CanvasKind::Macro, 2) != before);
        CHECK (proc.undo().ok);
        ed.refreshNow();
        click (m2);
        ed.showTab (0);
        CHECK (cv.openedControls() == nullptr);  // it does not wait on a hidden canvas
        ed.showTab (kTabCanvas);
        click (m2);
        click (m2);
        cv.doubleClick (m2);
        CHECK (cv.openedControls() == nullptr && ed.currentTab() == 0);
        ed.showTab (kTabCanvas);
        pumpUntil ([&] { return ed.jumpMark().target() == nullptr; }, 4000);  // it floats over the window: not while the layout is checked
    }

    // a click on an effect node shows all controls of that effect, a double-click goes to them in the Effects tab
    {
        using S = sqn::Setting;
        const auto hall = sqn::effectNodeOf (S::ReverbMix);
        CHECK (proc.execute (sqn::BindEffectMacro { static_cast<int> (sqn::effectOf (S::ReverbMix)), 0, 0.0f, 1.0f }).ok);
        ed.refreshNow();
        cv.fitAll();
        const auto at = nodeCentre (cv, sqn::CanvasKind::Effect, hall);
        cv.press (at, false);
        cv.release (at);
        CHECK (cv.openedControls() != nullptr && cv.openedControls()->effect != nullptr && cv.openedControls()->macro == nullptr);
        if (auto* fx = cv.openedControls() != nullptr ? cv.openedControls()->effect : nullptr)
        {
            auto* decay = fx->setting (S::ReverbDecay);
            CHECK (decay->isVisible() && fx->setting (S::ReverbMix)->isBound() && ! fx->setting (S::ChorusMix)->isVisible() && ! fx->setting (S::DelayMix)->isVisible());
            const auto* box = fx->findParentComponentOfClass<juce::Viewport>()->getParentComponent();
            CHECK (cv.canvasArea().contains (box->getBounds()) && ! box->getBounds().toFloat().contains (at));
            for (auto s : { S::ReverbOn, S::ReverbMix, S::ReverbDecay, S::ReverbDamping, S::ReverbPredelay, S::ReverbQuality })
                CHECK (fx->getLocalBounds().contains (fx->setting (s)->getBounds()) && fx->setting (s)->getHeight() == fx->setting (s)->preferredHeight());
            decay->slider()->setValue (3.0, juce::sendNotificationSync);
            CHECK (std::abs (session.document().setting (S::ReverbDecay) - 3.0) < 1.0e-3);
            CHECK (proc.undo().ok);
            ed.refreshNow();
            CHECK (cv.openedControls()->effect == fx && std::abs (decay->slider()->getValue() - session.document().setting (S::ReverbDecay)) < 1.0e-3);
        }
        cv.doubleClick (at);
        CHECK (cv.openedControls() == nullptr && ed.currentTab() == 4);
        ed.showTab (kTabCanvas);
        pumpUntil ([&] { return ed.jumpMark().target() == nullptr; }, 4000);
        cv.press (at, false);
        CHECK (cv.openedControls() != nullptr);
        CHECK (proc.undo().ok);  // no macro on it any more: the node goes, and its controls with it
        ed.refreshNow();
        CHECK (cv.openedControls() == nullptr);

        // switched on without a macro: a node too, and the double-click goes to dry/wet
        CHECK (proc.execute (sqn::SetSetting { S::ReverbOn, 1.0 }).ok);
        ed.refreshNow();
        cv.fitAll();
        const auto alone = nodeCentre (cv, sqn::CanvasKind::Effect, hall);
        cv.press (alone, false);
        CHECK (cv.openedControls() != nullptr && ! cv.openedControls()->effect->setting (S::ReverbMix)->isBound());
        cv.doubleClick (alone);
        CHECK (ed.currentTab() == 4 && ed.jumpMark().target() == ed.effectsPanel().setting (S::ReverbMix));
        ed.showTab (kTabCanvas);
        pumpUntil ([&] { return ed.jumpMark().target() == nullptr; }, 4000);
        CHECK (proc.undo().ok);
        ed.refreshNow();
    }

    // every other node has its controls too: slot, morph node, pad, output
    {
        using K = sqn::CanvasKind;
        sqn::PatchDef pd;
        pd.name = "canvas-popups";
        pd.slots = { { sqn::Role::Amp, "exp(-t * k1)", -1 }, { sqn::Role::Osc, "sin(tau * ph) * k2", -1 }, { sqn::Role::Osc, "tri(ph)", -1 }, { sqn::Role::Filter, "800 + 2000 * s1", -1 } };
        sqn::Document pdoc = sqn::fromPatchDef (pd);
        pdoc.morphs[0].present = true;
        pdoc.morphs[0].a = { false, pdoc.slots[1].id };
        pdoc.morphs[0].b = { false, pdoc.slots[2].id };
        CHECK (proc.execute (sqn::makeSetPatch (pdoc)).ok);
        ed.refreshNow();
        cv.fitAll();
        const auto click = [&] (K kind, uint32_t id)
        {
            const auto at = nodeCentre (cv, kind, id);
            cv.press (at, false);
            cv.release (at);
            const auto* p = cv.openedControls();
            CHECK (p != nullptr && p->kind == kind && p->id == id);
            if (p != nullptr)
                CHECKM (cv.canvasArea().contains (p->getBounds()) && ! p->getBounds().toFloat().contains (at), "kind %d: the popup lies over its node", static_cast<int> (kind));
            juce::StringArray problems, missing;
            checkLayout (*cv.openedControls(), problems, "popup");
            collectMissingTooltips (*cv.openedControls(), missing);
            CHECKM (problems.isEmpty() && missing.isEmpty(), "kind %d: %s %s", static_cast<int> (kind), problems.joinIntoString ("; ").toRawUTF8(), missing.joinIntoString ("; ").toRawUTF8());
        };
        const auto osc = session.document().slots[1].id, filter = session.document().slots[3].id;
        click (K::Slot, osc);
        auto* p = cv.openedControls();
        CHECK (p->slot != nullptr && p->slot->id() == osc && ! p->settings->isVisible());
        CHECK (p->slotKnobs->shownKnobs() == 1 && p->slotKnobs->row (0)->paramIndex() == 1);  // only the knob this slot reads
        // typed here: heard after the pause, and what the list shows too
        p->slot->formulaField().setText ("sin(tau * ph) * k2 * k3", true);
        pump (20);
        CHECK (p->slot->commitPending());
        ed.slotList().flush();  // what every action of the editor does first
        CHECK (session.document().slots[1].formula == "sin(tau * ph) * k2 * k3");
        ed.refreshNow();
        CHECK (cv.openedControls() == p && p->slotKnobs->shownKnobs() == 2);
        CHECK (ed.slotList().row (1)->formulaField().getText() == "sin(tau * ph) * k2 * k3");
        // typed a moment before the popup closes: not lost
        p->slot->formulaField().setText ("sin(tau * ph) * k2", true);
        pump (20);
        cv.closeControls();
        CHECK (session.document().slots[1].formula == "sin(tau * ph) * k2" && ed.slotList().guestRow() == nullptr);
        ed.refreshNow();
        click (K::Slot, filter);
        CHECK (cv.openedControls()->settings != nullptr && cv.openedControls()->settings->setting (sqn::Setting::FilterResonance)->isVisible()
               && ! cv.openedControls()->settings->setting (sqn::Setting::Polyphony)->isVisible());
        // the role changes while the popup is open: the filter's controls go and come
        CHECK (proc.execute (sqn::SetRole { filter, sqn::Role::Gate }).ok);
        ed.refreshNow();
        CHECK (cv.openedControls() != nullptr && ! cv.openedControls()->settings->isVisible());
        CHECK (proc.undo().ok);
        ed.refreshNow();
        CHECK (cv.openedControls()->settings->isVisible() && cv.openedControls()->settings->getHeight() > 0);
        // the legend is remembered, and the list shows it too
        cv.openedControls()->slot->legendButton().setToggleState (true, juce::dontSendNotification);
        cv.openedControls()->slot->legendButton().onClick();
        cv.closeControls();
        click (K::Slot, filter);
        CHECK (cv.openedControls()->slot->legendShown() && ed.slotList().row (3)->legendShown());
        cv.openedControls()->slot->legendButton().setToggleState (false, juce::dontSendNotification);
        cv.openedControls()->slot->legendButton().onClick();
        CHECK (! ed.slotList().row (3)->legendShown());
        {  // a wheel over the popup leaves the canvas where it is
            const auto before = cv.viewOrigin();
            const auto now = juce::Time::getCurrentTime();
            const juce::MouseEvent e (juce::Desktop::getInstance().getMainMouseSource(), { 5.0f, 5.0f }, {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                      cv.openedControls(), cv.openedControls(), now, { 5.0f, 5.0f }, now, 1, false);
            static_cast<juce::Component*> (cv.openedControls())->mouseWheelMove (e, { 0.3f, 0.3f, false, false, false });
            CHECK (cv.viewOrigin() == before);
        }
        click (K::Morph, 1);
        CHECK (cv.openedControls()->morph->positionControl (0)->isVisible() && ! cv.openedControls()->morph->positionControl (1)->isVisible() && ! cv.openedControls()->morph->pad().isVisible());
        cv.openedControls()->morph->positionControl (0)->sliderRef().setValue (0.75, juce::sendNotificationSync);
        CHECK (std::abs (session.document().morphs[0].pos.value - 0.75f) < 1.0e-4f);
        click (K::Xy, 1);
        CHECK (cv.openedControls()->morph->pad().isVisible() && ! cv.openedControls()->morph->positionControl (0)->isVisible());
        click (K::Output, 1);
        CHECK (cv.openedControls()->settings->setting (sqn::Setting::VoiceMode)->isVisible() && ! cv.openedControls()->settings->setting (sqn::Setting::FilterType)->isVisible());
        // the double-clicks
        const auto twice = [&] (K kind, int tab)
        {
            cv.doubleClick (nodeCentre (cv, kind, 1));
            CHECKM (cv.openedControls() == nullptr && ed.currentTab() == tab, "kind %d: tab %d", static_cast<int> (kind), ed.currentTab());
            ed.showTab (kTabCanvas);
            pumpUntil ([&] { return ed.jumpMark().target() == nullptr; }, 4000);
        };
        twice (K::Morph, 2);
        twice (K::Xy, 2);
        twice (K::Output, 0);
        // the slot goes while its controls are open
        click (K::Slot, filter);
        cv.selectNode (K::Slot, filter);
        CHECK (cv.keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)));
        ed.refreshNow();
        CHECK (session.document().slotIndex (filter) < 0 && cv.openedControls() == nullptr);
    }

    // layout and tooltips at both window sizes, texts of the buttons
    {
        juce::StringArray missing;
        collectMissingTooltips (ed, missing);
        for (auto& m : missing)
            std::printf ("  NO TOOLTIP %s\n", m.toRawUTF8());
        CHECKM (missing.isEmpty(), "%d controls without tooltip (canvas)", missing.size());
        CHECK (cv.fitAllButton().getButtonText() == ui::tr (ui::Text::canvas_fit_all));
        for (auto preset : { std::string ("kick"), std::string ("pad") })
            for (const auto& p : sqn::builtinPresets())
                if (preset == p.id)
                {
                    CHECK (proc.execute (sqn::makeSetPatch (p.doc)).ok);
                    for (auto size : { std::pair<int, int> { 960, 600 }, std::pair<int, int> { 800, 500 } })
                    {
                        ed.setSize (size.first, size.second);
                        ed.refreshNow();
                        cv.fitAll();
                        layoutProblems (ed, ("canvas-" + preset).c_str(), size.first, size.second);
                    }
                }
    }
    CHECK (ed.currentTab() == kTabCanvas);
    ed.showTab (0);
    ed.refreshNow();
    CHECK (ed.slotViewport().isVisible());
}


// ---- Package 9 "Fenster": window sizes, compact layout, zoom, HiDPI, display change, stored size and zoom.
// Two different scales exist and are tested separately. The ZOOM (75-200 %) is the editor's own scale: a transform on the editor, set by the
// person, the same on every display. The HiDPI scale (100/150/200 %) is the operating system's: JUCE gives every paint a Graphics whose
// physical pixel scale is that factor. A test cannot change the real display, but `createComponentSnapshot (bounds, true, scale)` renders the
// editor through exactly that path (a Graphics with the scale as its transform), so a snapshot at 1.5 shows what a 150 % display gets.
// Moving a window between two real monitors stays a manual test (TESTPROTOKOLL-phase2.md, section 9).
void shotAt (SqnEditor& ed, const std::string& name, float hidpi)
{
    if (shotDir == juce::File())
        return;
    ed.refreshNow();
    pump (60);
    shotDir.createDirectory();
    const auto f = shotDir.getChildFile (juce::String::formatted ("%02d-", ++shotNo) + name + ".png");
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, hidpi), out);
}

// Every control a person has to hit is big enough: buttons, combo boxes, sliders and the tab buttons are at least kMinTarget points in both
// directions (Vorschlag, von Maxx zu bestätigen (21.12.2026): 18 points = 13.5 px at the smallest zoom).
constexpr int kMinTarget = 18;
void collectSmallTargets (juce::Component& c, juce::StringArray& problems, const juce::String& where)
{
    for (auto* k : c.getChildren())
    {
        if (! k->isVisible() || k->getBounds().isEmpty())
            continue;
        const bool target = dynamic_cast<juce::Button*> (k) != nullptr || dynamic_cast<juce::ComboBox*> (k) != nullptr || dynamic_cast<juce::Slider*> (k) != nullptr;
        if (target && (k->getWidth() < kMinTarget || k->getHeight() < kMinTarget) && dynamic_cast<ui::ClipLamp*> (k) == nullptr)
            problems.add (where + ": too small to hit: " + describe (k));
        collectSmallTargets (*k, problems, where);
    }
}

void reportProblems (const juce::StringArray& problems, const juce::String& what)
{
    for (auto& p : problems)
        std::printf ("  LAYOUT %s\n", p.toRawUTF8());
    CHECKM (problems.isEmpty(), "%d problems (%s)", problems.size(), what.toRawUTF8());
}

void windowTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    namespace win = ui::win;
    const juce::Rectangle<int> bigDisplay (0, 0, 3840, 2160);
    SqnEditor::storeWindowSize = true;
    ui::UserSettings::set ("zoom", "");
    ui::UserSettings::set ("window_size", "");

    SQN_COVERS_END ();
    // ---- the rules as plain functions
    {
        CHECK (! win::compactLayout (960, 600, false) && win::compactLayout (959, 600, false) && win::compactLayout (960, 599, false) && win::compactLayout (800, 500, false));
        CHECK (win::compactLayout (970, 610, true) && win::compactLayout (979, 700, true) && win::compactLayout (1200, 619, true));  // inside the hysteresis: it stays
        CHECK (! win::compactLayout (980, 620, true) && ! win::compactLayout (1280, 800, true));
        CHECK (win::clampZoom (100) == 100 && win::clampZoom (80) == 75 && win::clampZoom (10) == 75 && win::clampZoom (300) == 200 && win::clampZoom (137) == 125 && win::clampZoom (138) == 150);
        CHECK (juce::approximatelyEqual (win::effectiveZoom (200, 3840, 2160), 2.0f) && juce::approximatelyEqual (win::effectiveZoom (75, 3840, 2160), 0.75f));
        // the small notebook: 1366x768 at 125 % leaves about 1093x614 points; 800x500 plus the window frame must fit
        const float small = win::effectiveZoom (200, 1093, 614);
        CHECKM (small > 1.0f && small < 1.2f && (800.0f * small) <= 1093.0f && (500.0f * small + win::kChromeH) <= 614.0f, "limited zoom %.3f", small);
        int w = 1280, h = 800;
        win::fitToDisplay (w, h, 1.0f, 1093, 614);
        CHECK (w == 1093 && h == 574);
        w = 100; h = 100;
        win::fitToDisplay (w, h, 1.0f, 3840, 2160);
        CHECK (w == win::kMinW && h == win::kMinH);
        int a = 0, b = 0;
        CHECK (win::sizeFromString ("1100x700", a, b) && a == 1100 && b == 700);
        CHECK (! win::sizeFromString ("", a, b) && ! win::sizeFromString ("100x100", a, b) && ! win::sizeFromString ("9000x9000", a, b) && ! win::sizeFromString ("abc", a, b));
    }

    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setDisplayForTest (bigDisplay);
    CHECK (ed.getWidth() == 960 && ed.getHeight() == 600 && ed.zoomPercent() == 100 && juce::approximatelyEqual (ed.zoomScale(), 1.0f));
    CHECK (ed.isResizable());
    CHECK (ed.zoomButtonText() == "100 %");

    SQN_COVERS ("P2-9.11");
    // ---- compact layout: symbols without labels below 960x600, labels above, hysteresis of 20 points on the way back
    {
        ed.setSize (960, 600);
        CHECK (! ed.compactLayout() && ed.headerButton (0).getButtonText() == tr (Text::header_undo) && ed.headerButton (2).getButtonText() == tr (Text::header_reference));
        ed.setSize (959, 600);
        CHECK (ed.compactLayout());
        for (int i = 0; i < 4; ++i)
            CHECKM (ed.headerButton (i).getButtonText().isEmpty() && dynamic_cast<juce::SettableTooltipClient&> (ed.headerButton (i)).getTooltip().isNotEmpty(), "header button %d: no text in the compact header, but a tooltip", i);
        ed.setSize (970, 610);  // inside the hysteresis: stays compact
        CHECK (ed.compactLayout());
        ed.setSize (980, 620);
        CHECK (! ed.compactLayout() && ed.headerButton (0).getButtonText() == tr (Text::header_undo));
        ed.setSize (1200, 599);  // too low is compact too
        CHECK (ed.compactLayout());
        shotAt (ed, "window-compact-1200x599", 2.0f);
        ed.setSize (960, 600);
        CHECK (ed.compactLayout());  // 960 is inside the hysteresis band coming from compact
        ed.setSize (1000, 640);
        CHECK (! ed.compactLayout());
        // the header buttons are usable in both modes: undo and redo still work from the symbols
        ed.setSize (800, 500);
        CHECK (ed.compactLayout());
        ed.refreshNow();
        const auto before = proc.session().canUndo();
        CHECK (proc.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -3.0 }).ok);
        ed.refreshNow();
        CHECK (ed.headerButton (0).isEnabled() && proc.session().canUndo() != before);
        ed.headerButton (0).onClick();
        ed.refreshNow();
        CHECK (ed.headerButton (1).isEnabled());
        ed.headerButton (1).onClick();
        ed.refreshNow();
        CHECK (! ed.headerButton (1).isEnabled());
    }

    SQN_COVERS ("P2-9.11", "P1-1.4b");
    // ---- every tab at the three window sizes and the three zooms: nothing overlaps, nothing is cut off, every target is big enough, the
    // window on screen is the logical size times the zoom
    {
        for (int zoom : { 100, 150, 200 })
        {
            ed.setSize (960, 600);
            ed.setZoomPercent (zoom);
            const float z = static_cast<float> (zoom) / 100.0f;
            CHECKM (juce::approximatelyEqual (ed.zoomScale(), z) && ed.getTransform().getScaleFactor() > z - 0.001f && ed.getTransform().getScaleFactor() < z + 0.001f, "zoom %d: transform %.3f", zoom, ed.getTransform().getScaleFactor());
            for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 }, std::pair { 1280, 800 } })
            {
                ed.setSize (w, h);
                CHECK (ed.getWidth() == w && ed.getHeight() == h);  // the size is logical: the zoom does not change it
                CHECKM (std::abs (ed.getScreenBounds().getWidth() - juce::roundToInt (static_cast<float> (w) * z)) <= 1, "zoom %d: %d points show as %d px", zoom, w, ed.getScreenBounds().getWidth());
                for (int tab = 0; tab <= kTabCanvas; ++tab)
                {
                    ed.showTab (tab);
                    ed.refreshNow();
                    pump (30);
                    if (tab == kTabCanvas)
                        ed.canvasView().fitAll();
                    const juce::String where = "tab " + juce::String (tab) + " " + juce::String (w) + "x" + juce::String (h) + " zoom " + juce::String (zoom);
                    juce::StringArray problems;
                    checkLayout (ed, problems, where);
                    collectSmallTargets (ed, problems, where);
                    reportProblems (problems, where);
                }
            }
        }
        ed.showTab (0);
    }

    SQN_COVERS ("P2-9.4", "P2-9.9", "P2-9.10");
    // ---- the zoom: stored globally, restored by a new editor, limited by a small display and freed again on a large one
    {
        ed.setSize (960, 600);
        ed.setZoomPercent (150);
        CHECK (ui::UserSettings::get ("zoom") == "150" && ed.zoomPercent() == 150 && ed.zoomButtonText() == "150 %");
        {
            SqnProcessor p2;
            p2.startChoiceDone();
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            auto& e2 = static_cast<SqnEditor&> (*b2);
            CHECK (e2.zoomPercent() == 150 && e2.getTransform().getScaleFactor() > 1.499f && e2.getTransform().getScaleFactor() < 1.501f);
        }
        // the menu: 75..200 in steps of 25, the current one ticked; a click sets it
        {
            const auto m = ed.buildZoomMenu();
            std::vector<std::pair<juce::String, int>> items;
            collectItems (m, items);
            CHECK (items.size() == 6 && items.front().second == 75 && items.back().second == 200);
            int ticked = 0;
            juce::PopupMenu::MenuItemIterator it (m);
            while (it.next())
                ticked += it.getItem().isTicked ? it.getItem().itemID : 0;
            CHECK (ticked == 150);
        }
        // keyboard: Cmd +, -, 0
        CHECK (ed.handleShortcut (juce::KeyPress ('+', juce::ModifierKeys::commandModifier, '+')) && ed.zoomPercent() == 175);
        CHECK (ed.handleShortcut (juce::KeyPress ('-', juce::ModifierKeys::commandModifier, '-')) && ed.handleShortcut (juce::KeyPress ('-', juce::ModifierKeys::commandModifier, '-')) && ed.zoomPercent() == 125);
        CHECK (ed.handleShortcut (juce::KeyPress ('0', juce::ModifierKeys::commandModifier, '0')) && ed.zoomPercent() == 100);
        for (int i = 0; i < 6; ++i)
            ed.handleShortcut (juce::KeyPress ('-', juce::ModifierKeys::commandModifier, '-'));
        CHECK (ed.zoomPercent() == 75 && ui::UserSettings::get ("zoom") == "75");
        for (int i = 0; i < 9; ++i)
            ed.handleShortcut (juce::KeyPress ('+', juce::ModifierKeys::commandModifier, '+'));
        CHECK (ed.zoomPercent() == 200);

        // a small notebook: 1366x768 at 125 % leaves 1093x614 points. 200 % cannot be shown, the window shrinks to what fits and says why.
        ed.setZoomPercent (200);
        ed.setSize (1280, 800);
        ed.setDisplayForTest ({ 0, 25, 1093, 614 });
        const float limited = ed.zoomScale();
        CHECKM (limited < 1.2f && limited > 1.0f && ed.zoomPercent() == 200 && ui::UserSettings::get ("zoom") == "200", "limited to %.3f", limited);
        CHECKM (ed.getWidth() * limited <= 1093.0f + 1.0f && ed.getHeight() * limited + win::kChromeH <= 614.0f + 1.0f && ed.getWidth() >= 800 && ed.getHeight() >= 500, "window %dx%d at %.3f", ed.getWidth(), ed.getHeight(), limited);
        ed.setZoomPercent (200);
        CHECK (ed.statusText() == tr (Text::header_zoom_limited, { { "percent", juce::String (juce::roundToInt (limited * 100.0f)) } }));
        CHECK (ed.zoomButtonText() == "200 %");
        // layout at that size and zoom: still clean
        ed.setSize (800, 500);
        for (int tab = 0; tab <= kTabCanvas; ++tab)
        {
            ed.showTab (tab);
            ed.refreshNow();
            juce::StringArray problems;
            checkLayout (ed, problems, "small display tab " + juce::String (tab));
            reportProblems (problems, "small display tab " + juce::String (tab));
        }
        ed.showTab (0);
        // the monitor change: the window is moved to a large display, the chosen zoom comes back; the size does not jump
        const int wBefore = ed.getWidth(), hBefore = ed.getHeight();
        ed.setDisplayForTest (bigDisplay);
        CHECK (juce::approximatelyEqual (ed.zoomScale(), 2.0f) && ed.getWidth() == wBefore && ed.getHeight() == hBefore);
        // ... and back to the small one: limited again
        ed.setDisplayForTest ({ 0, 25, 1093, 614 });
        CHECK (ed.zoomScale() < 1.2f);
        ed.setDisplayForTest (bigDisplay);
        ed.setZoomPercent (100);
        CHECK (juce::approximatelyEqual (ed.zoomScale(), 1.0f));
        // the resolutions the protocol names, each at 100, 150 and 200 %: the window fits; where the zoom cannot be had, the status line says so
        for (auto [dw, dh] : { std::pair { 1920, 1080 }, std::pair { 1512, 982 }, std::pair { 1280, 800 }, std::pair { 1024, 640 } })
            for (int zoom : { 100, 150, 200 })
            {
                ed.setDisplayForTest (bigDisplay);
                ed.setZoomPercent (100);
                ed.setSize (960, 600);
                const juce::Rectangle<int> work (0, 25, dw, dh - 25);
                ed.setDisplayForTest (work);
                ed.setZoomPercent (zoom);
                const float z = ed.zoomScale();
                CHECKM (ed.getWidth() * z <= static_cast<float> (work.getWidth()) + 1.0f && ed.getHeight() * z + win::kChromeH <= static_cast<float> (work.getHeight()) + 1.0f && ed.getWidth() >= 800 && ed.getHeight() >= 500,
                        "%dx%d at %d %%: window %dx%d at %.3f", dw, dh, zoom, ed.getWidth(), ed.getHeight(), z);
                if (z < static_cast<float> (zoom) / 100.0f - 0.001f)
                    CHECKM (ed.statusText() == tr (Text::header_zoom_limited, { { "percent", juce::String (juce::roundToInt (z * 100.0f)) } }), "%dx%d at %d %%: status '%s'", dw, dh, zoom, ed.statusText().toRawUTF8());
                juce::StringArray problems;
                const juce::String where = juce::String (dw) + "x" + juce::String (dh) + " zoom " + juce::String (zoom);
                checkLayout (ed, problems, where);
                reportProblems (problems, where);
            }
        ed.setDisplayForTest (bigDisplay);
        ed.setZoomPercent (100);
        ed.setSize (960, 600);
        ui::UserSettings::set ("zoom", "banana");  // a damaged file: 100 %, no crash
        {
            SqnProcessor p2;
            p2.startChoiceDone();
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            CHECK (static_cast<SqnEditor&> (*b2).zoomPercent() == 100);
        }
        ui::UserSettings::set ("zoom", "100");
    }

    SQN_COVERS ("P2-9.12");
    // ---- the window size: stored (logical points), restored by the next editor, limited to the display, damaged values ignored
    {
        ed.setSize (1100, 700);
        ed.saveWindowSize();
        CHECK (ui::UserSettings::get ("window_size") == "1100x700");
        // by itself: a window on screen stores the size a moment after the last change, and at once when it is closed. Nobody calls
        // saveWindowSize here.
        {
            SqnProcessor p2;
            p2.startChoiceDone();
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            b2->addToDesktop (0);
            b2->setVisible (true);
            ui::UserSettings::set ("window_size", "");
            b2->setSize (1040, 660);  // what a drag of the corner does
            pumpUntil ([] { return ui::UserSettings::get ("window_size") == "1040x660"; }, 5000);
            CHECKM (ui::UserSettings::get ("window_size") == "1040x660", "after the drag: '%s'", ui::UserSettings::get ("window_size").toRawUTF8());
            b2->setSize (1020, 640);
            b2.reset();  // closed right away, before the timer can have run
            CHECKM (ui::UserSettings::get ("window_size") == "1020x640", "after closing: '%s'", ui::UserSettings::get ("window_size").toRawUTF8());
        }
        ui::UserSettings::set ("window_size", "1100x700");
        {
            SqnProcessor p2;
            p2.startChoiceDone();
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            CHECK (b2->getWidth() == 1100 && b2->getHeight() == 700);
        }
        for (const char* bad : { "banana", "10x10", "99999x99999", "1100", "0x0" })
        {
            ui::UserSettings::set ("window_size", bad);
            SqnProcessor p2;
            p2.startChoiceDone();
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            CHECKM (b2->getWidth() == 960 && b2->getHeight() == 600, "'%s' gives %dx%d", bad, b2->getWidth(), b2->getHeight());
        }
        // a fit to the display is not the person's choice: the stored size stays
        ui::UserSettings::set ("window_size", "1100x700");
        ed.setSize (1100, 700);
        ed.saveWindowSize();
        ed.addToDesktop (0);
        ed.setVisible (true);
        ed.setDisplayForTest ({ 0, 25, 1093, 614 });
        CHECK (ed.getWidth() <= 1093 && ed.getHeight() + win::kChromeH <= 614);
        pump (1200);  // longer than the timer waits after a change: the fit must not have been stored
        CHECKM (ui::UserSettings::get ("window_size") == "1100x700", "the fit was stored: '%s'", ui::UserSettings::get ("window_size").toRawUTF8());
        ed.setVisible (false);
        ed.removeFromDesktop();
        ed.setDisplayForTest (bigDisplay);
        ui::UserSettings::set ("window_size", "1100x700");
        // the app's editor does not store a size: its window does
        {
            SqnProcessor p2;
            p2.setAppMode (true);
            p2.startChoiceDone();
            ui::UserSettings::set ("window_size", "");
            std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
            auto& e2 = static_cast<SqnEditor&> (*b2);
            CHECK (! e2.isResizable());  // the window frame resizes, not a corner inside it
            e2.setSize (900, 560);
            e2.saveWindowSize();
            CHECK (ui::UserSettings::get ("window_size").isEmpty());
        }
        ed.setSize (960, 600);
        ui::UserSettings::set ("window_size", "");
    }

    SQN_COVERS_END ();
    // ---- the standalone app's editor: app bar and keyboard strip in the compact layout and at every zoom; the window is told the zoom
    {
        juce::AudioDeviceManager dm;
        SqnProcessor p2;
        p2.setAppMode (true);
        p2.startChoiceDone();
        p2.prepareToPlay (48000.0, 256);
        p2.app().deviceManager = &dm;
        std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
        auto& e2 = static_cast<SqnEditor&> (*b2);
        e2.setDisplayForTest (bigDisplay);
        float told = 0.0f;
        e2.onZoomApplied = [&told] (float z) { told = z; };
        CHECK (e2.appBar() != nullptr && e2.appKeyboard() != nullptr);
        for (int zoom : { 100, 150, 200 })
        {
            e2.setZoomPercent (zoom);
            CHECKM (juce::approximatelyEqual (told, static_cast<float> (zoom) / 100.0f), "the window was told %.2f for %d", told, zoom);
            for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 }, std::pair { 1280, 800 } })
            {
                e2.setSize (w, h);
                e2.refreshNow();
                juce::StringArray problems;
                const juce::String where = "app " + juce::String (w) + "x" + juce::String (h) + " zoom " + juce::String (zoom);
                checkLayout (e2, problems, where);
                collectSmallTargets (e2, problems, where);
                reportProblems (problems, where);
                CHECK (e2.appBar()->getBottom() <= e2.appKeyboard()->getY() && e2.appKeyboard()->getBottom() <= e2.getHeight() - 30);
            }
        }
        e2.setSize (800, 500);
        shotAt (e2, "window-app-800x500-zoom200", 1.0f);
        e2.setZoomPercent (100);
        e2.setSize (800, 500);
        shotAt (e2, "window-app-800x500", 2.0f);
        e2.onZoomApplied = nullptr;
        ui::UserSettings::set ("zoom", "100");
        p2.app().deviceManager = nullptr;
    }

    // ---- HiDPI: the glow image is rendered at the display's pixel density, and again when the window comes to a display with another one
    {
        ui::GlowCache cache;
        const juce::Rectangle<float> shape (30.0f, 20.0f, 60.0f, 14.0f);
        auto paintAt = [&] (float hidpi)
        {
            juce::Image img (juce::Image::ARGB, juce::roundToInt (120.0f * hidpi), juce::roundToInt (60.0f * hidpi), true);
            juce::Graphics g (img);
            g.addTransform (juce::AffineTransform::scale (hidpi));  // what a window on that display hands to paint()
            cache.paint (g, shape, 3.0f, ui::col::accent(), 1.0f);
        };
        if (ui::glowStrength() > 0.0f)
        {
            float lastScale = 0.0f;
            for (float hidpi : { 1.0f, 1.5f, 2.0f, 1.0f })
            {
                paintAt (hidpi);  // the same cache object, as after a monitor change
                const float pad = ui::theme().glowRadius * 2.0f;
                CHECKM (juce::approximatelyEqual (cache.cachedScale(), hidpi), "glow rendered at %.2f for a display at %.2f", cache.cachedScale(), hidpi);
                CHECKM (cache.cachedSize().x == static_cast<int> (std::ceil ((60.0f + 2.0f * pad) * hidpi)) && cache.cachedSize().y == static_cast<int> (std::ceil ((14.0f + 2.0f * pad) * hidpi)),
                        "glow image %dx%d at %.2f", cache.cachedSize().x, cache.cachedSize().y, hidpi);
                CHECK (! juce::approximatelyEqual (cache.cachedScale(), lastScale));
                lastScale = cache.cachedScale();
            }
        }
        else
        {
            paintAt (2.0f);
            CHECK (cache.cachedScale() == 0.0f);  // glow off (Industrial): nothing is cached at any density
        }
        // the editor's own glow parts (meter, lamp) rebuild too: after painting at 2.0 and then at 1.0 they show no leftovers of the old density
        ed.setSize (960, 600);
        for (float hidpi : { 1.0f, 1.5f, 2.0f })
        {
            const auto img = ed.createComponentSnapshot (ed.getLocalBounds(), true, hidpi);
            CHECK (img.getWidth() == juce::roundToInt (960.0f * hidpi) && img.getHeight() == juce::roundToInt (600.0f * hidpi));
        }
    }

    // ---- overlays in the compact window and at the largest zoom: help panel, completion popup and hint, start choice
    {
        ed.setDisplayForTest (bigDisplay);
        for (int zoom : { 100, 200 })
        {
            ed.setZoomPercent (zoom);
            ed.setSize (800, 500);
            ed.showTab (0);
            CHECK (ed.showHelpPage ("reference/index.md") && ed.helpPanel() != nullptr);
            ed.refreshNow();
            pump (50);
            if (ed.helpPanel() != nullptr)
            {
                juce::StringArray problems;
                CHECK (ed.helpPanel()->getBounds() == ed.getLocalBounds());
                checkLayout (*ed.helpPanel(), problems, "help panel 800x500 zoom " + juce::String (zoom));
                reportProblems (problems, "help panel zoom " + juce::String (zoom));
                shotAt (ed, "window-help-800x500-zoom" + std::to_string (zoom), 2.0f);
            }
            ed.closeHelp();
            auto& assist = ed.formulaAssist();
            replaceFormula (*ed.slotList().row (1), "clamp(si");
            CHECK (assist.popupVisible() && ed.getLocalBounds().contains (assist.completionPopup().getBounds()));
            shotAt (ed, "window-completion-800x500-zoom" + std::to_string (zoom), 2.0f);
            assist.hide();
            waitForCommit (*ed.slotList().row (1));
        }
        ed.setZoomPercent (100);
        // the template picker
        SqnProcessor p2;
        p2.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> b2 (p2.createEditor());
        auto& e2 = static_cast<SqnEditor&> (*b2);
        e2.setDisplayForTest (bigDisplay);
        for (int zoom : { 100, 200 })
        {
            e2.setZoomPercent (zoom);
            pickerLayout (e2, 800, 500);
            shotAt (e2, "window-start-choice-800x500-zoom" + std::to_string (zoom), 2.0f);
        }
        e2.setZoomPercent (100);
        ui::UserSettings::set ("zoom", "100");
    }

    // ---- pictures: every tab at 800x500 at 100, 150 and 200 % display scale (what a real HiDPI display renders), the zoomed window
    {
        SqnProcessor pp;  // a fresh editor: no leftovers of the tests above in the pictures
        pp.startChoiceDone();
        pp.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> bp (pp.createEditor());
        auto& ed = static_cast<SqnEditor&> (*bp);
        ed.setDisplayForTest (bigDisplay);
        ed.setZoomPercent (100);
        ed.setSize (800, 500);
        for (int tab = 0; tab <= kTabCanvas; ++tab)
        {
            ed.showTab (tab);
            if (tab == kTabCanvas)
                ed.canvasView().fitAll();
            for (float hidpi : { 1.0f, 1.5f, 2.0f })
                shotAt (ed, "window-tab" + std::to_string (tab) + "-800x500-hidpi" + std::to_string (static_cast<int> (hidpi * 100)), hidpi);
        }
        ed.showTab (0);
        ed.setSize (960, 600);
        shotAt (ed, "window-960x600-hidpi150", 1.5f);
        ed.setSize (1280, 800);
        shotAt (ed, "window-1280x800-hidpi200", 2.0f);
        ed.setZoomPercent (150);  // the editor itself zoomed: the snapshot is of the editor's own (logical) area
        shotAt (ed, "window-1280x800-zoom150", 1.5f);
        ed.setZoomPercent (100);
    }
    ed.setSize (960, 600);
    ui::UserSettings::set ("zoom", "100");
    ui::UserSettings::set ("window_size", "");
    SqnEditor::storeWindowSize = false;
}

int pixelsNear (const juce::Image& img, juce::Colour c, int tolerance);
// The longest horizontal run of the error colour inside the field (the frame left out): the underline is a line, single pixels of a
// glyph's edge are not.
int underlineLength (ui::FormulaEditor& field)
{
    const auto img = field.createComponentSnapshot (field.getLocalBounds().reduced (3), false, 1.0f);
    int best = 0;
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0, run = 0; x < img.getWidth(); ++x)
        {
            run = pixelsNear (img.getClippedImage ({ x, y, 1, 1 }), ui::col::error(), 12) > 0 ? run + 1 : 0;
            best = juce::jmax (best, run);
        }
    return best >= 4 ? best : 0;
}
int pixelsNear (const juce::Image& img, juce::Colour c, int tolerance)
{
    int n = 0;
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
        {
            const auto p = img.getPixelAt (x, y);
            if (std::abs (p.getRed() - c.getRed()) <= tolerance && std::abs (p.getGreen() - c.getGreen()) <= tolerance && std::abs (p.getBlue() - c.getBlue()) <= tolerance)
                ++n;
        }
    return n;
}

// ---- Fixed bar under the slot list, fine mode (Shift) and the master slider in the header (decisions Maxx, 24.12.2026).
juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> at, juce::Point<float> down, bool shift, int buttons = juce::ModifierKeys::leftButtonModifier)
{
    static int tick = 0;  // the wheel drops a second event with the same time
    const auto now = juce::Time::getCurrentTime() + juce::RelativeTime::milliseconds (++tick);
    const auto mods = juce::ModifierKeys (buttons | (shift ? juce::ModifierKeys::shiftModifier : 0));
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, down, now, 1, at != down);
}
// One drag on a component as a person does it: down, then each point with or without Shift, up.
struct Drag
{
    juce::Component& c;
    juce::Point<float> down, at;
    bool shift;
    Drag (juce::Component& target, juce::Point<float> p, bool withShift) : c (target), down (p), at (p), shift (withShift) { c.mouseDown (mouseAt (c, p, down, shift)); }
    void to (juce::Point<float> p, bool withShift) { at = p; shift = withShift; c.mouseDrag (mouseAt (c, p, down, shift)); }
    void by (float dx, float dy, bool withShift) { to (at.translated (dx, dy), withShift); }
    void up() { c.mouseUp (mouseAt (c, at, down, shift)); }
};
bool near (double a, double b, double tolerance) { return std::abs (a - b) <= tolerance; }

void collectSliders (juce::Component& c, std::vector<juce::Slider*>& out)
{
    if (auto* s = dynamic_cast<juce::Slider*> (&c))
        out.push_back (s);
    for (auto* k : c.getChildren())
        collectSliders (*k, out);
}

// A wheel or trackpad gesture (and repeated arrow keys) on one control is one undo step and one host gesture.
struct StepCounter : juce::AudioProcessorListener
{
    int begun = 0, ended = 0;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { ++begun; }
    void audioProcessorParameterChangeGestureEnd (juce::AudioProcessor*, int) override { ++ended; }
};

// The menu of a formula field stays open while the host changes the preset: what it offered belongs to the sound before, so
// choosing it does nothing to the new one.
void staleNumberMenuTests()
{
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    sqn::PatchDef def;
    def.slots = { { sqn::Role::Osc, "saw(ph) * 0.5", -1 } };
    CHECK (proc.load (sqn::fromPatchDef (def)).ok);
    ed.refreshNow();
    auto* row = ed.slotList().row (0);
    CHECK (row != nullptr);
    if (row == nullptr)
        return;
    auto& field = row->formulaField();
    field.buildMenu (field.getText().indexOf ("0.5"));
    def.slots = { { sqn::Role::Osc, "tri(ph) * 0.7", -1 } };
    CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (def))).ok);
    ed.refreshNow();
    CHECK (ed.slotList().row (0) == row);  // the same slot number, so the same row
    field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
    CHECK (proc.session().document().slots[0].formula == "tri(ph) * 0.7");
    field.buildMenu (field.getText().indexOf ("0.7"));  // a menu of the new sound works
    field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
    CHECK (proc.session().document().slots[0].formula == "tri(ph) * k1");

    // The host's state comes from its own thread and still waits when the entry is chosen: it stays as it was saved.
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    def.slots[0].formula = "saw(ph) * 0.7";
    CHECK (proc.execute (sqn::makeSetPatch (sqn::fromPatchDef (def))).ok);
    ed.refreshNow();
    field.buildMenu (field.getText().indexOf ("0.7"));
    std::thread host ([&] { proc.setStateInformation (state.getData(), static_cast<int> (state.getSize())); });
    std::this_thread::sleep_for (std::chrono::milliseconds (100));
    field.performPopupMenuAction (ui::FormulaEditor::kTurnItem);
    pumpUntil ([&] { return proc.session().document().slots[0].formula == "tri(ph) * k1"; }, 2000);
    host.join();
    CHECK (proc.session().document().slots[0].formula == "tri(ph) * k1" && proc.session().document().slots.size() == 1);
}

// A window that closes while the mouse button is still down (a key of the host) never sends the drag's end: the editor ends it, so
// that the host is not left with an open gesture and the next changes are steps of their own again.
void closedMidDragTests()
{
    for (const bool curve : { false, true })
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        loadInitWithoutMacros (proc);
        ed.setSize (960, 600);
        ed.refreshNow();
        StepCounter gestures;
        proc.addListener (&gestures);
        if (curve)
        {
            ui::CurveView* view = nullptr;
            for (int i = 0; view == nullptr && i < ed.slotList().rowCount(); ++i)
                if (auto& v = ed.slotList().row (i)->curveView(); ! v.curve().handles.empty() && ! v.curve().handles[0].locked)
                    view = &v;
            CHECK (view != nullptr);
            if (view == nullptr)
                return;
            Drag d (*view, view->handlePosition (0), false);
            d.by (-12.0f, 0.0f, false);  // the handle moves sideways only
        }
        else
        {
            ed.showTab (2);
            ed.refreshNow();
            auto& pad = ed.morphPanel().pad();
            Drag d (pad, pad.pointForValue (0.5f, 0.5f), false);
            d.by (20.0f, 0.0f, false);
        }
        CHECK (gestures.begun > 0 && gestures.ended < gestures.begun);
        base.reset();
        CHECK (gestures.ended == gestures.begun);
        const auto depth = proc.session().undoDepth();
        CHECK (proc.execute (sqn::SetParam { sqn::ParamKind::Knob, 40, 0.25f }).ok);
        CHECK (proc.execute (sqn::SetParam { sqn::ParamKind::Knob, 41, 0.25f }).ok);
        CHECK (proc.session().undoDepth() == depth + 2);
        proc.removeListener (&gestures);
    }

    // the dragged curve itself goes: its slot is removed under the pointer (a preset change of the host does the same)
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    loadInitWithoutMacros (proc);
    ed.setSize (960, 600);
    ed.refreshNow();
    StepCounter gestures;
    proc.addListener (&gestures);
    for (int i = 0; i < ed.slotList().rowCount(); ++i)
        if (auto& v = ed.slotList().row (i)->curveView(); ! v.curve().handles.empty() && ! v.curve().handles[0].locked)
        {
            const auto id = ed.slotList().row (i)->id();
            Drag d (v, v.handlePosition (0), false);
            d.by (-12.0f, 0.0f, false);  // the handle moves sideways only
            CHECK (gestures.ended < gestures.begun);
            CHECK (proc.execute (sqn::RemoveSlot { id }).ok);
            ed.refreshNow();  // the row and its curve are gone, no mouseUp ever comes
            break;
        }
    CHECK (gestures.begun > 0 && gestures.ended == gestures.begun);
    proc.removeListener (&gestures);
}

void wheelStepTests()
{
    SqnProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    loadInitWithoutMacros (proc);
    ed.refreshNow();
    auto& session = proc.session();
    StepCounter host;
    proc.addListener (&host);
    auto& a = ed.soundPanel().macro (0)->sliderRef();
    auto& b = ed.soundPanel().macro (1)->sliderRef();
    const auto value = [&] (int i) { return static_cast<double> (session.document().macros[static_cast<size_t> (i)].value); };
    const auto turn = [] (juce::Slider& s, bool inertial = false)
    {
        juce::MouseWheelDetails wheel;
        wheel.deltaX = 0.0f;
        wheel.deltaY = 0.1f;
        wheel.isReversed = wheel.isSmooth = false;
        wheel.isInertial = inertial;
        const auto at = s.getLocalBounds().getCentre().toFloat();
        s.mouseWheelMove (mouseAt (s, at, at, false, juce::ModifierKeys::commandModifier), wheel);
    };
    const auto closed = [&] { return ! session.inGesture() && host.begun == host.ended; };

    // 20 ticks: one undo step, one host gesture, closed after the pause
    auto depth = session.undoDepth();
    const double start = value (0);
    for (int i = 0; i < 20; ++i)
        turn (a);
    CHECK (value (0) > start);
    CHECK (session.undoDepth() == depth + 1);
    CHECK (host.begun == 1 && host.ended == 0);
    pumpUntil (closed, 5000);
    CHECK (closed());
    turn (a);
    CHECK (session.undoDepth() == depth + 2);  // after the pause a new step

    // momentum moves nothing
    proc.endStepEdit();
    const double still = value (0);
    turn (a, true);
    CHECK (juce::exactlyEqual (value (0), still) && closed());

    // two controls: two steps
    depth = session.undoDepth();
    turn (a);
    turn (a);
    turn (b);
    turn (b);
    CHECK (session.undoDepth() == depth + 2);

    // a tick, then undo at once: back to where it was
    proc.endStepEdit();
    const double before = value (0);
    turn (a);
    ed.undo();
    CHECK (near (value (0), before, 1e-7));
    CHECK (closed());

    // a command from elsewhere keeps its own step, a preset too (it works on the session itself)
    ed.refreshNow();
    depth = session.undoDepth();
    turn (a);
    CHECK (proc.execute (sqn::SetSetting { sqn::Setting::PitchBendRange, 7.0 }).ok);
    turn (a);
    CHECK (session.undoDepth() == depth + 3);
    ed.refreshNow();
    turn (b);
    const double turned = value (1);
    CHECK (proc.presets().initialise().changed);
    CHECK (closed());
    ed.undo();
    CHECK (near (value (1), turned, 1e-7));

    // leaving the control, losing the focus and saving finish the step
    ed.refreshNow();
    turn (a);
    a.mouseExit (mouseAt (a, {}, {}, false, 0));
    CHECK (closed());
    turn (a);
    a.focusLost (juce::Component::focusChangedByTabKey);
    CHECK (closed());
    turn (a);
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    CHECK (closed());

    // repeated arrow keys, plain and fine: one step per control
    ed.refreshNow();
    depth = session.undoDepth();
    for (int i = 0; i < 10; ++i)
        CHECK (a.keyPressed (juce::KeyPress (juce::KeyPress::leftKey)));
    for (int i = 0; i < 10; ++i)
        a.keyPressed (juce::KeyPress (juce::KeyPress::leftKey, juce::ModifierKeys::shiftModifier, 0));
    CHECK (session.undoDepth() == depth + 1);

    // the editor closes in the middle of a gesture
    proc.endStepEdit();
    depth = session.undoDepth();
    turn (a);
    base.reset();
    CHECK (session.undoDepth() == depth + 1);
    CHECK (closed());
    proc.removeListener (&host);
}

void slotBarTests()
{
    SqnProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    for (const auto& preset : sqn::builtinPresets())
        if (std::string (preset.id) == "arp")  // five slots: the end of the list is far below the window
            CHECK (proc.session().load (preset.doc).ok);
    ed.refreshNow();
    auto& bar = ed.slotList().bar();
    auto& list = ed.slotViewport();
    for (int zoom : { 100, 200 })
        for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 }, std::pair { 1400, 900 } })
        {
            ed.setSize (960, 600);
            ed.setZoomPercent (zoom);
            ed.setSize (w, h);
            ed.refreshNow();
            list.setViewPosition (0, 0);
            const juce::String where = "slot bar " + juce::String (w) + "x" + juce::String (h) + " zoom " + juce::String (zoom);
            const auto place = ed.getLocalArea (&bar, bar.getLocalBounds());
            CHECKM (bar.isShowing() || bar.isVisible(), "%s: not shown", where.toRawUTF8());
            CHECKM (ed.getLocalBounds().contains (place) && bar.getHeight() == ui::SlotBar::kHeight, "%s: at %s", where.toRawUTF8(), place.toString().toRawUTF8());
            CHECK (ed.getLocalArea (&list, list.getLocalBounds()).getBottom() == place.getY());  // directly under the list, not on it
            CHECK (bar.getLocalBounds().contains (ed.slotList().addButton().getBounds()) && bar.getLocalBounds().contains (ed.slotList().libraryButton().getBounds()));
            list.setViewPosition (0, ed.slotList().getHeight());
            CHECK (list.getViewPositionY() > 0 && ed.getLocalArea (&bar, bar.getLocalBounds()) == place);  // it does not scroll away
            juce::StringArray problems;
            checkLayout (ed, problems, where);
            collectSmallTargets (ed, problems, where);
            reportProblems (problems, where);
            list.setViewPosition (0, 0);
            shotAt (ed, "slot-bar-" + std::to_string (w) + "x" + std::to_string (h) + "-zoom" + std::to_string (zoom), 1.0f);
        }
    ed.setZoomPercent (100);
    ed.setSize (800, 500);
    ed.refreshNow();

    // Tab: the slots, then the bar, then the tabs on the right
    {
        const auto order = ed.createKeyboardFocusTraverser()->getAllComponents (&ed);
        const auto at = [&order] (juce::Component* c) { return static_cast<int> (std::find (order.begin(), order.end(), c) - order.begin()); };
        const int last = at (&ed.slotList().row (ed.slotList().rowCount() - 1)->formulaField()), add = at (&ed.slotList().addButton()),
                  lib = at (&ed.slotList().libraryButton()), klang = at (&ed.soundPanel().macro (0)->sliderRef());
        CHECKM (last < add && add < lib && lib < klang && klang < static_cast<int> (order.size()), "Tab order: field %d, add %d, library %d, first macro %d", last, add, lib, klang);
    }

    // "add slot" from the bar: the new row comes into view
    list.setViewPosition (0, 0);
    const int before = ed.slotList().rowCount();
    press (&ed.slotList().addButton());
    ed.refreshNow();
    CHECK (ed.slotList().rowCount() == before + 1);
    if (auto* row = ed.slotList().row (ed.slotList().rowCount() - 1))
        CHECKM (list.getViewArea().contains (row->getBounds().withHeight (juce::jmin (row->getHeight(), list.getViewHeight()))),
                "new row %s, view %s", row->getBounds().toString().toRawUTF8(), list.getViewArea().toString().toRawUTF8());

    // Cmd+B stays, and the library covers the bar with the list
    CHECK (ed.handleShortcut (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (ed.libraryPanel() != nullptr && ed.libraryPanel()->getBounds().contains (ed.getLocalArea (&bar, bar.getLocalBounds())));
    CHECK (ed.handleShortcut (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)) && ed.libraryPanel() == nullptr);

    // not over the wide canvas, not in the simple view
    ed.showTab (kTabCanvas);
    ed.refreshNow();
    CHECK (! bar.getParentComponent()->isVisible());
    ed.showTab (0);
    ed.refreshNow();
    CHECK (bar.getParentComponent()->isVisible());
    ed.setView (SqnEditor::View::Simple);
    CHECK (! bar.getParentComponent()->isVisible());
    ed.setView (SqnEditor::View::Expert);
}

void masterHeaderTests()
{
    SqnProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& master = ed.masterForTest();
    for (auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
    {
        ed.setView (view);
        for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 }, std::pair { 1100, 700 }, std::pair { 1200, 700 }, std::pair { 1400, 900 } })
        {
            ed.setSize (w, h);
            ed.refreshNow();
            auto& s = *master.slider();
            const float track = std::abs (s.getPositionOfValue (s.getMaximum()) - s.getPositionOfValue (s.getMinimum()));
            CHECKM (s.isVisible() && track >= 60.0f, "%dx%d: the master's track is %.0f points", w, h, static_cast<double> (track));
            auto& name = master.nameLabel();
            CHECK (name.isVisible() && textWidth (name.getFont(), name.getText()) <= static_cast<float> (name.getWidth() - name.getBorderSize().getLeftAndRight()));
            if (w <= 960)
                shotAt (ed, std::string (view == SqnEditor::View::Simple ? "master-simple-" : "master-expert-") + std::to_string (w), 1.0f);
            CHECK (master.getX() - ed.panicButtonForTest().getRight() >= 4);
            CHECK (master.getLocalBounds().contains (s.getBounds()) && ed.getLocalBounds().withHeight (48).contains (ed.getLocalArea (&master, master.getLocalBounds())));
            for (auto* k : s.getChildren())  // the number box and the name do not cover each other, and both are whole
                if (auto* box = dynamic_cast<juce::Label*> (k); box != nullptr && box != &name)
                    CHECK (! box->getBounds().intersects (name.getBounds()) && s.getLocalBounds().contains (box->getBounds())
                           && textWidth (box->getFont(), box->getText()) <= static_cast<float> (box->getWidth() - box->getBorderSize().getLeftAndRight()));
        }
    }
    ed.setView (SqnEditor::View::Expert);
    ed.setSize (960, 600);
    ed.refreshNow();
    auto& s = *master.slider();
    CHECK (s.getTitle() == "Master");
    // the name is not a part of the track: a click on it reaches the name
    CHECK (s.getComponentAt (master.nameLabel().getBounds().getCentre()) == &master.nameLabel());
    const double gain = proc.session().document().setting (sqn::Setting::MasterGainDb);
    Drag d (s, { s.getPositionOfValue (s.getValue()), 26.0f }, false);
    d.by (-20.0f, 0.0f, false);
    d.up();
    CHECK (proc.session().document().setting (sqn::Setting::MasterGainDb) < gain);
}

void fineModeTests()
{
    SqnProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    loadInitWithoutMacros (proc);
    ed.refreshNow();
    auto& session = proc.session();
    using S = sqn::Setting;

    // every slider of the editor has the fine mode
    {
        std::vector<juce::Slider*> sliders;
        collectSliders (ed, sliders);
        CHECK (sliders.size() > 10);
        for (auto* s : sliders)
            CHECKM (dynamic_cast<ui::FineSlider*> (s) != nullptr, "a slider without fine mode: %s", describe (s).toRawUTF8());
    }

    // a linear slider (pitch bend range, 0..24): normal, Shift pressed, moved, released, moved. No jumps, one undo step.
    {
        ed.showTab (0);
        auto* control = ed.soundPanel().setting (S::PitchBendRange);
        CHECK (control != nullptr);
        auto& s = *control->slider();
        const auto value = [&] { return session.document().setting (S::PitchBendRange); };
        const double start = value();
        const auto depth = session.undoDepth();
        const juce::Point<float> thumb (s.getPositionOfValue (s.getValue()), static_cast<float> (s.getHeight()) * 0.5f);
        Drag d (s, thumb, false);
        d.by (20.0f, 0.0f, false);
        const double full = value() - start;
        CHECK (full > 0.0);
        const double mid = value();
        d.by (0.0f, 0.0f, true);
        CHECKM (near (value(), mid, 1e-4), "pressing Shift jumps from %.4f to %.4f", mid, value());
        d.by (20.0f, 0.0f, true);
        CHECKM (near (value() - mid, full * 0.1, full * 0.02), "fine: %.4f, normal: %.4f", value() - mid, full);
        const double fine = value();
        d.by (0.0f, 0.0f, false);
        CHECK (near (value(), fine, 1e-4));
        d.by (20.0f, 0.0f, false);
        CHECK (near (value() - fine, full, full * 0.02));
        d.up();
        CHECK (session.undoDepth() == depth + 1);
        ed.undo();
        ed.refreshNow();
        CHECK (near (value(), start, 1e-6));

        // Shift held at the click: the value stays where it is, however far from the thumb the click was
        Drag e (s, { s.getPositionOfValue (s.getMaximum()), thumb.y }, true);
        CHECKM (near (value(), start, 1e-3), "a Shift-click jumps from %.3f to %.3f", start, value());
        e.by (-20.0f, 0.0f, true);
        CHECK (near (start - value(), full * 0.1, full * 0.02));
        e.up();
        CHECK (s.getSliderSnapsToMousePosition() && s.getMouseDragSensitivity() == 250);  // as before the drag

        // past the end, then Shift and back: the value moves at once
        ed.refreshNow();
        Drag f (s, { s.getPositionOfValue (s.getValue()), thumb.y }, false);
        f.by (1000.0f, 0.0f, false);
        CHECK (near (value(), s.getMaximum(), 1e-6));
        f.by (-20.0f, 0.0f, true);
        CHECK (value() < s.getMaximum());
        f.up();

        // double click resets, as before
        s.mouseDoubleClick (mouseAt (s, thumb, thumb, false));
        CHECK (near (value(), sqn::settingInfo (S::PitchBendRange).def, 1e-6));

        // arrows: Shift is a tenth
        ed.refreshNow();
        const double before = value();
        CHECK (s.keyPressed (juce::KeyPress (juce::KeyPress::rightKey)));
        const double arrow = value() - before;
        CHECK (s.keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0)));
        CHECKM (arrow > 0.0 && near (value() - before - arrow, arrow * 0.1, arrow * 0.001), "arrow %.4f, Shift+arrow %.4f", arrow, value() - before - arrow);
        CHECK (! s.keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::commandModifier, 0)));
    }

    // a stepped control stays on its steps
    {
        auto& s = *ed.soundPanel().setting (S::Polyphony)->slider();
        Drag d (s, { s.getPositionOfValue (s.getValue()), static_cast<float> (s.getHeight()) * 0.5f }, true);
        const double start = session.document().setting (S::Polyphony);
        for (int i = 0; i < 40; ++i)
        {
            d.by (-7.0f, 0.0f, true);
            CHECK (near (session.document().setting (S::Polyphony), std::round (session.document().setting (S::Polyphony)), 1e-9));
        }
        d.up();
        CHECK (session.document().setting (S::Polyphony) < start);
        ed.refreshNow();
        const double before = session.document().setting (S::Polyphony);
        s.keyPressed (juce::KeyPress (juce::KeyPress::rightKey, juce::ModifierKeys::shiftModifier, 0));
        CHECK (near (session.document().setting (S::Polyphony), before + 1.0, 1e-9));
    }

    // a macro knob (rotary, vertical drag)
    {
        auto& s = ed.soundPanel().macro (0)->sliderRef();
        const auto value = [&] { return static_cast<double> (session.document().macros[0].value); };
        const juce::Point<float> centre = s.getLocalBounds().getCentre().toFloat();
        Drag d (s, centre, true);
        const double start = value();
        d.by (0.0f, -100.0f, true);
        const double fine = value() - start;
        d.by (0.0f, -100.0f, false);
        const double full = value() - start - fine;
        d.up();
        CHECKM (fine > 0.0 && near (fine, full * 0.1, full * 0.02), "macro: fine %.4f, normal %.4f", fine, full);

        // the wheel: alone it belongs to the panel, with Shift it moves the value; macOS sends it sideways then
        juce::MouseWheelDetails wheel;
        wheel.deltaX = 0.0f;
        wheel.deltaY = 0.5f;
        wheel.isReversed = false;
        wheel.isSmooth = false;
        wheel.isInertial = false;
        // no button is down while the wheel turns
        const auto turn = [&] (bool shift, int keys) { s.mouseWheelMove (mouseAt (s, centre, centre, shift, keys), wheel); };
        const double before = value();
        turn (false, 0);
        CHECK (near (value(), before, 0.0));
        const auto depth = session.undoDepth();
        turn (true, 0);
        CHECKM (near (value() - before, 0.5 * 0.1 * 0.15, 1e-5), "Shift+wheel moved %.5f", value() - before);
        CHECK (session.undoDepth() == depth + 1);
        const double cmd = value();
        turn (false, juce::ModifierKeys::commandModifier);
        CHECKM (near (value() - cmd, 0.5 * 0.15, 1e-5), "Cmd+wheel moved %.5f", value() - cmd);
        std::swap (wheel.deltaX, wheel.deltaY);
        const double up = value();
        turn (true, 0);
        CHECKM (value() > up, "the sideways wheel of macOS goes the same way");
        CHECK (! s.isScrollWheelEnabled());
    }

    // the range bar of an effect control: a handle moves finely and does not jump to the pointer
    {
        CHECK (proc.execute (sqn::BindEffectMacro { static_cast<int> (sqn::effectOf (S::ReverbDecay)), 1, 1.0f, 3.0f }).ok);
        ed.showTab (kTabEffects);
        ed.refreshNow();
        auto* control = ed.effectsPanel().setting (S::ReverbDecay);
        CHECK (control != nullptr && control->isBound());
        auto& band = control->rangeBand();
        const auto& si = sqn::settingInfo (S::ReverbDecay);
        const auto lo = [&] { return static_cast<double> (session.document().fxMacroBindings[0].lo); };
        const float perPoint = static_cast<float> (si.max - si.min) / static_cast<float> (band.getWidth() - 12);
        const float x = 6.0f + (1.0f - static_cast<float> (si.min)) / perPoint;
        const auto depth = session.undoDepth();
        Drag d (band, { x + 4.0f, static_cast<float> (band.getHeight()) * 0.5f }, true);  // beside the handle's middle
        d.by (20.0f, 0.0f, true);
        CHECKM (near (lo() - 1.0, 2.0 * perPoint, 0.2 * perPoint), "fine handle: %.4f, expected %.4f", lo() - 1.0, static_cast<double> (2.0f * perPoint));
        d.up();
        CHECK (session.undoDepth() == depth + 1);
    }

    // the XY pad: a Shift-click does not move the dot, a fine drag moves it a tenth
    {
        ed.showTab (2);
        ed.refreshNow();
        auto& pad = ed.morphPanel().pad();
        const auto dot = pad.pointForValue (0.5f, 0.5f);
        const float width = pad.pointForValue (1.0f, 0.5f).x - pad.pointForValue (0.0f, 0.5f).x;
        const auto depth = session.undoDepth();
        Drag d (pad, dot.translated (30.0f, 0.0f), true);
        CHECK (near (session.document().xy.x.value, 0.5, 1e-6));
        d.by (20.0f, 0.0f, true);
        CHECK (near (session.document().xy.x.value, 0.5 + 2.0 / width, 1e-4));
        d.by (0.0f, 0.0f, false);
        CHECK (near (session.document().xy.x.value, 0.5 + 2.0 / width, 1e-4));
        d.up();
        CHECK (session.undoDepth() == depth + 1);
    }

    // a curve handle and the note-off marker
    {
        SqnProcessor p2;
        std::unique_ptr<juce::AudioProcessorEditor> b2 (openEditor (p2));
        auto& e2 = static_cast<SqnEditor&> (*b2);
        loadInitWithoutMacros (p2);
        e2.refreshNow();
        ui::CurveView* view = nullptr;
        for (int i = 0; view == nullptr && i < e2.slotList().rowCount(); ++i)
            if (auto& v = e2.slotList().row (i)->curveView(); ! v.curve().handles.empty() && ! v.curve().handles[0].locked)
                view = &v;
        CHECK (view != nullptr);
        if (view != nullptr)
        {
            const int knob = view->curve().handles[0].knob;
            const auto value = [&] { return static_cast<double> (p2.session().document().knobs[static_cast<size_t> (knob)].value); };
            const auto hp = view->handlePosition (0);
            // how far a full drag of 20 points moves the knob (left or right, whichever the handle follows)
            double full = 0.0;
            float dir = -20.0f;
            for (float dx : { -20.0f, 20.0f })
            {
                const double start = value();
                Drag d (*view, hp, false);
                d.by (dx, 0.0f, false);
                d.up();
                if (std::abs (value() - start) > std::abs (full))
                    full = value() - start, dir = dx;
                e2.undo();
                e2.refreshNow();
            }
            const double start = value();
            const auto depth = p2.session().undoDepth();
            Drag d (*view, view->handlePosition (0), true);
            d.by (dir, 0.0f, true);
            d.up();
            CHECKM (std::abs (full) > 0.0 && std::abs (value() - start) < std::abs (full) * 0.3 && value() != start, "curve handle: fine %.4f, normal %.4f", value() - start, full);
            CHECK (p2.session().undoDepth() == depth + 1);
        }
        ui::CurveView* timed = nullptr;
        for (int i = 0; timed == nullptr && i < e2.slotList().rowCount(); ++i)
            if (auto& v = e2.slotList().row (i)->curveView(); v.hasNoteOffMarker())
                timed = &v;
        CHECK (timed != nullptr);
        if (timed != nullptr)
        {
            const float hold = timed->noteOffBeats();
            const juce::Point<float> marker (timed->noteOffX(), static_cast<float> (timed->getHeight()) * 0.5f);
            Drag d (*timed, marker.translated (3.0f, 0.0f), true);
            d.by (0.0f, 0.0f, true);
            CHECK (near (ui::curveHoldSetting(), hold, 1e-6));  // no jump to the pointer
            d.by (100.0f, 0.0f, true);
            const float fine = ui::curveHoldSetting() - hold;
            d.by (100.0f, 0.0f, false);
            const float full = ui::curveHoldSetting() - hold - fine;
            d.up();
            CHECKM (fine >= 0.0f && full > 2.0f * fine && near (std::round (ui::curveHoldSetting() * 4.0f), ui::curveHoldSetting() * 4.0f, 1e-4), "marker: fine %.2f, normal %.2f", static_cast<double> (fine), static_cast<double> (full));
            ui::CurveView::setHold (hold, true);
        }
    }
}

// A macro on the filter resonance: menu, band and lock in the expert view's Sound tab and in the simple view, at both window
// sizes and at 200 % zoom. Runs once per theme.
void resonanceTests (const juce::File& root, const std::string& themeId)
{
    ui::UserSettings::set ("theme", juce::String (themeId));  // earlier parts of the suite change it
    using S = sqn::Setting;
    auto load = [&] (SqnProcessor& p, const char* file)
    {
        const auto bytes = root.getChildFile (file).loadFileAsString().toStdString();
        p.setStateInformation (bytes.data(), static_cast<int> (bytes.size()));
        CHECK (p.session().document().name.size() > 0 && ! p.session().holdsRejectedState());
    };
    const juce::Rectangle<int> display (0, 0, 3840, 2160);
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    load (proc, "presets/factory/arp.sqnpatch");  // a factory sound whose resonance no macro drives
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ed.setDisplayForTest (display);
    ed.setZoomPercent (100);
    ed.setSize (960, 600);

    // ---- expert view, Sound tab
    ed.showTab (0);
    ed.refreshNow();
    auto& panel = ed.soundPanel();
    auto* res = panel.setting (S::FilterResonance);
    CHECK (res != nullptr && ! res->isBound() && ! res->rangeBand().isVisible() && res->slider()->isEnabled() && res->slider()->isVisible());
    const int baseHeight = panel.getHeight();
    std::vector<std::pair<juce::String, int>> items;
    collectItems (res->buildContextMenu(), items);
    CHECK (items.size() >= sqn::kNumMacros + 1 && items[0].second == 1 && items[sqn::kNumMacros].second == 20);
    const double own = session.document().setting (S::FilterResonance);
    const size_t depth = session.undoDepth();
    res->applyContextChoice (3);
    ed.refreshNow();
    CHECK (session.undoDepth() == depth + 1 && session.document().resonanceMacro == (sqn::MacroBind { 2, 0.0f, 1.0f }));
    CHECK (res->isBound() && res->boundMacroIndex() == 2 && res->rangeBand().isVisible() && ! res->slider()->isEnabled());
    CHECK (res->rangeLabelText().contains ("M3") && res->automationHintText() == ui::tr (ui::Text::param_own_value_kept));
    CHECK (panel.getHeight() == baseHeight + ui::RangeBand::kHeight + ui::SettingControl::kHintHeight && panel.getHeight() == panel.preferredHeight());
    CHECK (session.document().setting (S::FilterResonance) == own);
    res->moveBand (0.1f, 0.9f);
    CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Macro, 2, 0.5f }).ok);
    ed.refreshNow();
    CHECK (std::abs (res->slider()->getValue() - 0.5) < 1.0e-6);
    CHECKM (res->slider()->getWidth() >= 120, "the bound slider and its number need room: %d", res->slider()->getWidth());
    auto reveal = [&]
    {
        if (auto* port = panel.findParentComponentOfClass<juce::Viewport>())
            port->setViewPosition (0, juce::jmax (0, res->getY() - port->getHeight() / 2));
    };
    reveal();
    shot (ed, "resonance-expert-960x600");
    ed.setSize (800, 500);
    ed.refreshNow();
    reveal();
    layoutProblems (ed, "resonance-expert", 800, 500);
    ed.setSize (960, 600);
    ed.refreshNow();
    ed.setZoomPercent (200);
    ed.refreshNow();
    reveal();
    shotAt (ed, "resonance-expert-zoom200", 2.0f);
    ed.setZoomPercent (100);
    ed.undo();  // the macro move
    ed.undo();  // the range
    ed.undo();  // the binding
    ed.refreshNow();
    CHECK (! res->isBound() && res->slider()->isEnabled() && panel.getHeight() == baseHeight && session.document().resonanceMacro.macro < 0);
    ed.redo();
    ed.refreshNow();
    CHECK (res->isBound());

    // ---- simple view: the band stands where the slider was
    ed.setView (SqnEditor::View::Simple);
    ed.setSize (960, 600);
    ed.refreshNow();
    auto* simple = ed.simpleView();
    CHECK (simple != nullptr);
    if (simple != nullptr)
    {
        auto* c = simple->setting (S::FilterResonance);
        CHECK (c != nullptr && c->isBound() && c->rangeBand().isVisible() && ! c->slider()->isVisible() && c->rangeLabelText().contains ("M3"));
        CHECK (c->rangeBand().getWidth() >= 40 && c->getLocalBounds().contains (c->rangeBand().getBounds()));
        CHECK (c->rangeBand().getTooltip().contains ("M3"));
        layoutProblems (ed, "resonance-simple", 960, 600);
        layoutProblems (ed, "resonance-simple", 800, 500);
        ed.setSize (960, 600);
        ed.setZoomPercent (200);
        ed.refreshNow();
        shotAt (ed, "resonance-simple-zoom200", 2.0f);
        ed.setZoomPercent (100);
        ed.refreshNow();
        // a drag on the band with the mouse: one undo step
        auto& band = simple->setting (S::FilterResonance)->rangeBand();
        const size_t d2 = session.undoDepth();
        const float y = static_cast<float> (band.getHeight()) * 0.5f, right = static_cast<float> (band.getWidth()) - 6.0f;
        band.mouseDown (makeMouseEvent (band, { right, y }));
        band.mouseDrag (makeMouseEvent (band, { right * 0.6f, y }));
        band.mouseUp (makeMouseEvent (band, { right * 0.6f, y }));
        ed.refreshNow();
        CHECK (session.undoDepth() == d2 + 1 && session.document().resonanceMacro.hi < 0.9f);
        simple->setting (S::FilterResonance)->applyContextChoice (20);
        ed.refreshNow();
        c = simple->setting (S::FilterResonance);
        CHECK (! c->isBound() && c->slider()->isVisible() && c->slider()->isEnabled() && ! c->rangeBand().isVisible() && session.document().resonanceMacro.macro < 0);
        c->applyContextChoice (1);
        ed.refreshNow();
        CHECK (c->isBound() && session.document().resonanceMacro.macro == 0);

        // the shipped binding of Accent Acid: M5 "Quietschen" at exactly the resonance the sound had
        load (proc, "presets/factory/accent-acid.sqnpatch");
        ed.refreshNow();
        c = simple->setting (S::FilterResonance);
        CHECK (c->isBound() && c->boundMacroIndex() == 4 && c->rangeLabelText().contains ("M5"));
        CHECK (static_cast<float> (sqn::effectiveSetting (session.document(), S::FilterResonance)) == 0.86f);
        CHECK (simple->macro (4).isEnabled());
        shot (ed, "resonance-simple-accent-acid-960x600");
        ed.setSize (800, 500);
        ed.refreshNow();
        shot (ed, "resonance-simple-accent-acid-800x500");
    }
    ed.setView (SqnEditor::View::Expert);
    ed.setSize (960, 600);
}

// "Start of the oscillation: same / varying" in the expert view's Sound tab: one undo step, both languages' texts, both window
// sizes. The simple view has no room for it. Runs once per theme.
void startPhaseTests (const juce::File& root, const std::string& themeId)
{
    ui::UserSettings::set ("theme", juce::String (themeId));  // earlier parts of the suite change it
    using S = sqn::Setting;
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    const auto bytes = root.getChildFile ("presets/factory/pad.sqnpatch").loadFileAsString().toStdString();
    proc.setStateInformation (bytes.data(), static_cast<int> (bytes.size()));
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ed.setDisplayForTest ({ 0, 0, 3840, 2160 });
    ed.setZoomPercent (100);
    ed.setSize (960, 600);
    ed.showTab (0);
    ed.refreshNow();
    auto& panel = ed.soundPanel();
    auto* c = panel.setting (S::StartPhase);
    CHECK (c != nullptr && c->comboBox() != nullptr);
    if (c == nullptr || c->comboBox() == nullptr)
        return;
    auto& box = *c->comboBox();
    CHECK (box.getNumItems() == 2 && box.getSelectedId() == 1 && box.getText() == ui::tr (ui::Text::setting_start_same));
    CHECK (c->labelText() == ui::tr (ui::Text::setting_start_phase) && box.getTooltip() == ui::tr (ui::Text::setting_start_phase_tooltip));
    CHECK (c->buildContextMenu().getNumItems() == 0);  // no macro, no host parameter
    const size_t depth = session.undoDepth();
    box.setSelectedId (2, juce::sendNotificationSync);
    ed.refreshNow();
    CHECK (session.undoDepth() == depth + 1 && session.document().setting (S::StartPhase) == 1.0 && session.status().ok());
    CHECK (box.getText() == ui::tr (ui::Text::setting_start_varying) && box.getTooltip() == ui::tr (ui::Text::setting_start_phase_tooltip));
    CHECK (soundRms (proc) > 0.003f);
    auto reveal = [&]
    {
        if (auto* port = panel.findParentComponentOfClass<juce::Viewport>())
            port->setViewPosition (0, juce::jmax (0, c->getY() - port->getHeight() / 2));
    };
    reveal();
    shot (ed, "start-phase-expert-960x600");
    ed.setSize (800, 500);
    ed.refreshNow();
    reveal();
    layoutProblems (ed, "start-phase-expert", 800, 500);
    CHECK (box.getWidth() >= 100 && c->getLocalBounds().contains (box.getBounds()));
    ed.setSize (960, 600);
    ed.undo();
    ed.refreshNow();
    CHECK (session.document().setting (S::StartPhase) == 0.0 && box.getSelectedId() == 1);
    ed.redo();
    ed.refreshNow();
    CHECK (box.getSelectedId() == 2);
    ed.setView (SqnEditor::View::Simple);
    ed.refreshNow();
    CHECK (ed.simpleView() != nullptr && ed.simpleView()->setting (S::StartPhase) == nullptr);
    CHECK (session.document().setting (S::StartPhase) == 1.0);
    ed.setView (SqnEditor::View::Expert);  // the view is stored: the tests after this one expect the expert view
}

void runSuite (const juce::File& root, const std::string& themeId)
{
    if (std::getenv ("SQN_UI_ONLY") != nullptr)  // while working on one part: SQN_UI_ONLY=window runs just the window tests
    {
        tabLabelTests();
        windowTests();
        slotBarTests();
        masterHeaderTests();
        fineModeTests();
        wheelStepTests();
        return;
    }
    // first, while the suite's theme is surely the active one
    slotBarTests();
    masterHeaderTests();
    fineModeTests();
    wheelStepTests();
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECKM (ed.themeManager().activeKey() == themeId && ui::theme().id == themeId, "theme %s expected, %s active", themeId.c_str(), ed.themeManager().activeKey().c_str());
        auto& session = proc.session();
        const juce::KeyPress undoKey ('z', juce::ModifierKeys::commandModifier, 0);
        const juce::KeyPress redoKey ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);

        // ---- 1.x "Sofort Ton": a new instance has the Init patch, compiled, and the UI shows its two slots.
        CHECKM (ed.getWidth() == 960 && ed.getHeight() == 600, "size %dx%d", ed.getWidth(), ed.getHeight());
        CHECK (session.status().ok());
        CHECK (ed.slotList().rowCount() == 2);
        CHECK (ed.statusText().isNotEmpty());
        CHECK (ed.knobPanel().shownKnobs() == 3);  // k1, k2, k3 are used by the Init formulas
        const float initRms = soundRms (proc);
        CHECKM (initRms > 0.05f, "Init rms %.4f", initRms);
        shot (ed, "init");

        // ---- 3.1 formulas with ^ ( ) . typed key by key into the Osc slot, committed after the pause
        auto& row = *ed.slotList().row (1);
        const juce::String typed = "0.5 * sin(tau * ph) ^ 2";
        replaceFormula (row, typed);
        CHECK (row.formulaField().getText() == typed);  // every character arrived
        waitForCommit (row);
        CHECK (session.document().slots[1].formula == typed.toStdString());
        CHECK (session.status().ok());
        const float sqRms = soundRms (proc);
        CHECKM (std::abs (sqRms - initRms) > 0.01f, "the sound did not change (%.4f vs %.4f)", sqRms, initRms);
        shot (ed, "formula-typed");

        SQN_COVERS ("P1-3.5–3.7");
        // ---- 3.5 / 3.6 / 3.7 a typo: stored, last sound plays on, message with ID and a help page; then fixed
        replaceFormula (row, "0.5 * sin(tau * ph");
        pump (50);
        row.flush();
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == "0.5 * sin(tau * ph");
        CHECK (! session.status().slots.empty() && session.status().slots[0].usingFallback);
        // SPEC-oberflaeche 3: right after typing there is no error text yet, only a neutral outline; it appears 800 ms after the last key
        CHECK (row.errorHeldBack() && row.errorText().isEmpty() && ! row.helpVisible());
        CHECK (! ed.statusText().containsIgnoreCase ("slot"));  // the status line waits as well
        pump (ui::SlotRow::kErrorDelayMs + 150);
        pumpUntil ([&] { return row.errorText().contains ("SQN-P009") && ed.statusText().containsIgnoreCase ("slot"); }, 3000);
        CHECK (row.errorText().contains ("SQN-P009"));
        CHECK (ed.statusText().containsIgnoreCase ("slot"));
        CHECK (row.helpVisible());
        // the red underline marks the place: the ")" is missing at the end of the text, so the last character is marked (there is nothing
        // behind it to mark) and the message names its position
        const int typoLength = row.formulaField().getText().length();
        const auto mark = row.formulaField().errorMark();
        CHECKM (mark.getStart() == typoLength - 1 && mark.getEnd() == typoLength, "mark %d..%d, text of %d characters", mark.getStart(), mark.getEnd(), typoLength);
        CHECK (row.errorText().contains (juce::String (typoLength)));
        CHECKM (underlineLength (row.formulaField()) >= 6, "no red underline drawn (longest red line %d)", underlineLength (row.formulaField()));
        CHECKM (SqnEditor::hasHelpPage (row.helpFile()), "no help page '%s'", row.helpFile().c_str());
        CHECK (ed.statusHelpFile().empty() || SqnEditor::hasHelpPage (ed.statusHelpFile()));
        const float typoRms = soundRms (proc);
        CHECKM (std::abs (typoRms - sqRms) < 1.0e-4f, "last good sound changed: %.5f vs %.5f", typoRms, sqRms);
        shot (ed, "typo-error");

        row.formulaField().setCaretPosition (row.formulaField().getText().length());
        typeInto (row.formulaField(), ")");
        waitForCommit (row);
        ed.refreshNow();
        const juce::String fixedText = "0.5 * sin(tau * ph)";
        CHECK (session.document().slots[1].formula == fixedText.toStdString());
        CHECK (session.status().ok());
        CHECK (row.errorText().isEmpty() && ! row.helpVisible());
        CHECK (row.formulaField().errorMark().isEmpty());
        CHECKM (underlineLength (row.formulaField()) == 0, "the underline stays after the fix (%d)", underlineLength (row.formulaField()));
        const float fixedRms = soundRms (proc);
        CHECKM (fixedRms > 0.05f && std::abs (fixedRms - sqRms) > 0.005f, "the fixed formula should sound different (%.4f vs %.4f)", fixedRms, sqRms);
        shot (ed, "typo-fixed");

        SQN_COVERS_END ();
        // ---- 3.8 / 3.9 undo / redo (Cmd+Z, Shift+Cmd+Z in the field, and the editor's own functions): text and sound come back
        replaceFormula (row, "k1 * sin(tau * ph)");
        waitForCommit (row);
        const float plainRms = soundRms (proc);
        CHECK (session.document().slots[1].formula == "k1 * sin(tau * ph)");
        CHECK (row.formulaField().keyPressed (undoKey));
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == fixedText.toStdString());
        CHECK (row.formulaField().getText() == fixedText);
        CHECK (std::abs (soundRms (proc) - fixedRms) < 1.0e-4f);
        CHECK (row.formulaField().keyPressed (redoKey));
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == "k1 * sin(tau * ph)");
        CHECK (row.formulaField().getText() == "k1 * sin(tau * ph)");
        CHECK (std::abs (soundRms (proc) - plainRms) < 1.0e-4f);
        ed.undo();
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == fixedText.toStdString());
        ed.redo();
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == "k1 * sin(tau * ph)");

        // ---- 4.x reference menu, help pages, tooltips
        {
            std::vector<std::pair<juce::String, int>> items;
            collectItems (ed.buildReferenceMenu(), items);
            CHECKM ((int) items.size() == sqn::kReferenceCatalogSize + 2 + (int) sqn::BlockLibrary::builtin().blocks().size(), "%d menu entries", (int) items.size());
            int clampId = 0;
            for (auto& [text, id] : items)
                if (text == "clamp" || text.startsWith ("clamp"))
                    clampId = id;
            CHECK (clampId != 0);
            CHECK (ed.referenceChoiceFile (clampId) == "reference/clamp.md");
            // the signal flow guide: in the menu, with a page in the UI language
            CHECK (ed.referenceChoiceFile (kSignalFlowId) == (ui::lang() == sqn::Lang::De ? "guide/signalfluss.md" : "guide/signal-flow.md"));
            CHECK (SqnEditor::hasHelpPage (ed.referenceChoiceFile (kSignalFlowId)));
            int missingPages = 0;
            for (auto& [text, id] : items)
                if (! SqnEditor::hasHelpPage (ed.referenceChoiceFile (id)))
                    ++missingPages, std::printf ("  no help page for reference entry '%s'\n", text.toRawUTF8());
            CHECK (missingPages == 0);
            // tooltip: one sentence for the function under the mouse (FormulaEditor::getTooltip asks exactly this)
            const std::string f = "0.5 * clamp(x, 0, 1)";
            CHECK (! sqn::referenceTooltip (f, 8, ui::lang()).empty());
            CHECK (! sqn::referenceTooltip ("sin(tau * ph)", 1, ui::lang()).empty());
            CHECK (sqn::referenceTooltip ("0.5 * 2", 1, ui::lang()).empty());
        }
        {
            juce::StringArray missing;
            collectMissingTooltips (ed, missing);
            for (auto& m : missing)
                std::printf ("  no tooltip: %s\n", m.toRawUTF8());
            CHECKM (missing.isEmpty(), "%d controls without a tooltip", missing.size());  // 4.4
            for (auto* k : ed.getChildren())  // the header buttons, meter and lamp
                if (k->isVisible() && (dynamic_cast<juce::TextButton*> (k) || dynamic_cast<ui::MeterBar*> (k) || dynamic_cast<ui::ClipLamp*> (k)))
                    CHECKM (dynamic_cast<juce::TooltipClient*> (k)->getTooltip().isNotEmpty(), "no tooltip: %s", describe (k).toRawUTF8());
        }

        SQN_COVERS ("P1-3.5–3.7");
        // ---- 4.5 help viewer: an overlay inside the editor (not a window of its own), rendered Markdown, internal links work
        {
            ed.setSize (960, 600);
            ed.refreshNow();
            CHECK (ed.helpPanel() == nullptr);
            CHECK (ed.showHelpPage ("reference/index.md"));
            auto* hp = ed.helpPanel();
            CHECK (hp != nullptr);
            if (hp != nullptr)
            {
                CHECK (hp->getParentComponent() == &ed);  // a child of the editor ...
                CHECK (! hp->isOnDesktop() && dynamic_cast<juce::TopLevelWindow*> (hp) == nullptr);  // ... not a window behind the host's
                CHECK (hp->isVisible() && ed.getLocalBounds().contains (hp->getBounds()));
                CHECK (hp->getBounds() == ed.getLocalBounds());
                CHECK (hp->warningCount() == 0 && hp->titleText().isNotEmpty());
                CHECK (hp->linkCount() > 50);  // the overview is a table full of links
                shot (ed, "help-overview");
                CHECK (hp->clickFirstLink());
                CHECK (hp->currentFile() != "reference/index.md" && hp->currentFile().rfind ("reference/", 0) == 0 && hp->canGoBack());
                hp->goBack();
                CHECK (hp->currentFile() == "reference/index.md" && hp->canGoForward());
                CHECK (ed.showHelpPage ("reference/clamp.md"));
                CHECK (ed.helpPanel() == hp && hp->warningCount() == 0);
                shot (ed, "help-function-clamp");
                CHECK (ed.showHelpPage ("SQN-P014.md"));
                CHECK (hp->warningCount() == 0);
                shot (ed, "help-error-P014");
                ed.setSize (800, 500);
                ed.refreshNow();
                CHECK (hp->getBounds() == ed.getLocalBounds() && hp->cardBounds().getWidth() <= 800 && hp->cardBounds().getHeight() <= 500);
                CHECK (ed.showHelpPage ("errors/index.md"));
                shot (ed, "help-error-index-800x500");
                ed.setSize (960, 600);
                CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
                CHECK (ed.helpPanel() == nullptr);
            }
            CHECK (! ed.showHelpPage ("reference/does-not-exist.md") && ed.helpPanel() == nullptr);
            // every link on every embedded page of this language leads to an embedded page; every page parses without fallback
            {
                const char* langCode = ui::lang() == sqn::Lang::De ? "de" : "en";
                int pages = 0, badLinks = 0, warned = 0;
                for (int i = 0; i < sqn_help::kPageCount; ++i)
                {
                    if (std::string (sqn_help::kPages[i].lang) != langCode)
                        continue;
                    ++pages;
                    const auto doc = sqn::md::parse (sqn_help::kPages[i].text);
                    warned += doc.warnings.empty() ? 0 : 1;
                    auto check = [&] (const sqn::md::Spans& sp)
                    {
                        for (auto& x : sp)
                            if (! x.link.empty() && ! sqn::md::isExternal (x.link) && ! SqnEditor::hasHelpPage (sqn::md::resolveLink (sqn_help::kPages[i].file, x.link)))
                                ++badLinks, std::printf ("  broken link '%s' on %s\n", x.link.c_str(), sqn_help::kPages[i].file);
                    };
                    for (auto& b : doc.blocks)
                    {
                        check (b.spans);
                        for (auto& h : b.header) check (h);
                        for (auto& r : b.rows) for (auto& c : r) check (c);
                    }
                }
                CHECK (pages > 100 && badLinks == 0 && warned == 0);
            }
            // the error "Hilfe" button path opens the same panel
            ed.showHelpPage ("SQN-P014.md");
            CHECK (ed.helpPanel() != nullptr);
            ed.closeHelp();
            CHECK (ed.helpPanel() == nullptr);
        }

        SQN_COVERS_END ();
        // ---- 4.6 help text can be selected and copied (drag, double-click, Cmd+A, Cmd+C, link click still navigates)
        {
            ed.setSize (960, 600);
            ed.refreshNow();
            CHECK (ed.showHelpPage ("reference/index.md"));
            auto* hp = ed.helpPanel();
            CHECK (hp != nullptr);
            if (hp != nullptr)
            {
                std::string copied;
                hp->clipboardSink = [&] (const juce::String& t) { copied = t.toStdString(); };
                const juce::String page = hp->pageText();
                CHECK (page.isNotEmpty() && ! page.endsWith ("\n") && page.contains ("\t"));  // table rows are tab-separated
                // drag across the first words of the first paragraph / table
                const int i0 = page.indexOfIgnoreCase ("clamp");
                CHECK (i0 > 0);
                const int i1 = i0 + 5;
                hp->simulateDrag (hp->pointForIndex (i0), hp->pointForIndex (i1 - 1) + juce::Point<float> (7.0f, 0.0f));  // right half of the last letter = after it
                CHECK (hp->selectedText() == page.substring (i0, i1));
                CHECK (hp->selectedText().equalsIgnoreCase ("clamp"));
                hp->copySelection();
                CHECK (copied == hp->selectedText().toStdString());
                // a drag over several blocks yields text with line breaks, in order
                hp->selectBetweenIndices (2, page.length() / 2);
                CHECK (hp->selectedText() == page.substring (2, page.length() / 2) && hp->selectedText().contains ("\n"));
                shot (ed, "help-selection");
                // a plain click clears the selection; double-click selects a word
                hp->simulateClick ({ 2.0f, 2.0f });
                CHECK (hp->selectedText().isEmpty());
                hp->simulateDoubleClick (hp->pointForIndex (i0 + 2));
                CHECK (hp->selectedText().equalsIgnoreCase ("clamp"));
                // Cmd+A, Cmd+C: the whole page on the clipboard
                copied.clear();
                CHECK (hp->keyPressed (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)));
                CHECK (hp->selectedText() == page);
                CHECK (hp->keyPressed (juce::KeyPress ('c', juce::ModifierKeys::commandModifier, 0)));
                CHECK (copied == page.toStdString());
                // the real system clipboard (no sink); SQN_NO_CLIPBOARD=1 leaves it alone while somebody works on the machine
                if (std::getenv ("SQN_NO_CLIPBOARD") == nullptr)
                {
                    hp->clipboardSink = nullptr;
                    // The other ui test processes (other language, other theme, other work trees) use the same clipboard.
                    juce::InterProcessLock clipboard ("sqn-ui-tests-clipboard");
                    const juce::InterProcessLock::ScopedLockType locked (clipboard);
                    hp->copySelection();
                    CHECK (juce::SystemClipboard::getTextFromClipboard() == page);
                }
                // a click on a link still navigates; a drag that starts on a link only selects
                const auto lp = hp->firstLinkPoint();
                CHECK (lp.x >= 0.0f);
                const std::string before = hp->currentFile();
                hp->simulateDrag (lp, lp + juce::Point<float> (30.0f, 0.0f));
                CHECK (hp->currentFile() == before && hp->selectedText().isNotEmpty());
                hp->clearSelection();
                hp->simulateClick (lp);
                CHECK (hp->currentFile() != before && hp->canGoBack());
                // list items and code on a function page
                CHECK (ed.showHelpPage ("reference/clamp.md"));
                CHECK (hp->pageText().isNotEmpty());
                CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
            }
        }

        SQN_COVERS ("P1-5.7");
        // ---- 5.x rename a knob and a macro (double-click on the name), empty name goes back; host parameter name follows
        auto hostName = [&] (const char* id)
        {
            for (auto* hp : proc.hostParams())
                if (hp->spec.id == id)
                    return hp->getName (64);
            return juce::String ("?");
        };
        {
            ed.showTab (1);
            auto* knob = ed.knobPanel().row (0);  // k1
            CHECK (knob != nullptr);
            knob->captionLabel().setText ("Cutoff", juce::sendNotificationSync);
            CHECK (session.document().knobs[0].name == "Cutoff");
            CHECK (hostName ("k1") == "Cutoff");
            shot (ed, "knob-renamed");
            knob->captionLabel().setText ("", juce::sendNotificationSync);
            CHECK (session.document().knobs[0].name.empty());
            CHECK (hostName ("k1") == "K1");
            CHECK (knob->captionLabel().getText() == "k1");
            ed.showTab (0);
            auto* macro = ed.soundPanel().macro (0);
            macro->captionLabel().setText ("Sweep", juce::sendNotificationSync);
            CHECK (session.document().macros[0].name == "Sweep" && hostName ("m1") == "Sweep");
            shot (ed, "macro-renamed");
            macro->captionLabel().setText ("", juce::sendNotificationSync);
            CHECK (hostName ("m1") == "M1");
            ed.undo();
            ed.undo();
            ed.refreshNow();
        }
        SQN_COVERS_END ();

        // ---- 2.x preset menu: Init, Kick, Bass, Arp, Pad, each loads, compiles, makes sound, and is undoable
        {
            std::vector<std::pair<juce::String, int>> items;
            collectItems (ed.buildPresetMenu(), items);  // the browser's "More" menu; the presets themselves are its list
            const auto& list = sqn::builtinPresets();
            const char* const expected[] = { "init", "kick", "bass", "arp", "pad" };
            CHECK (list.size() == 100 && items.size() == 8);  // rename, trash, folder, import, export, load file, templates, library
            for (size_t i = 0; i < 5 && i < list.size(); ++i)
                CHECK (std::string (list[i].id) == expected[i]);
            session.execute (sqn::AddSlot { 0, -1, sqn::SlotDoc { 0, "", sqn::Role::Filter, "48" } });
            ed.refreshNow();
            for (size_t i = 0; i < list.size(); ++i)
            {
                ed.applyPresetChoice (static_cast<int> (i) + 1);
                ed.refreshNow();
                const auto& name = session.document().name;
                CHECKM (name == list[i].doc.name, "preset %d: document '%s'", (int) i, name.c_str());
                CHECK (ed.presetNameButton().getButtonText() == juce::String::fromUTF8 (name.c_str()));
                CHECK (session.status().ok());
                CHECK (ed.slotList().rowCount() == (int) list[i].doc.slots.size());
                float r = soundRms (proc, (i == 1 || i == 2) ? 36 : 48);
                // A rhythmic preset has rests: the beat counter runs on, so a later window hits a step that sounds.
                for (int tries = 0; tries < 16 && r <= 0.001f; ++tries)
                    r = soundRms (proc, 48);
                CHECKM (r > 0.001f, "preset %s is silent (rms %.5f)", list[i].id, r);
                CHECK (ed.statusText().isNotEmpty() && ! ed.statusText().contains ("SQN-"));
                if (i < 5)
                    shot (ed, (std::string ("preset-") + list[i].id).c_str());
            }
            ed.undo();  // one step back to the preset before, as in 9.3 for files
            ed.refreshNow();
            CHECK (session.document().name == list[list.size() - 2].doc.name);
            // the simple view of every factory preset: its named macros move something, and everything fits the smallest window
            ed.setView (SqnEditor::View::Simple);
            ed.setSize (800, 500);
            for (size_t i = 1; i < list.size(); ++i)
            {
                ed.applyPresetChoice (static_cast<int> (i) + 1);
                ed.refreshNow();
                auto* simple = ed.simpleView();
                CHECK (simple != nullptr);
                if (simple == nullptr)
                    break;
                for (int m = 0; m < sqn::kNumMacros; ++m)
                {
                    const bool named = ! list[i].doc.macros[static_cast<size_t> (m)].name.empty();
                    CHECKM (simple->macroUsed (m) == named && simple->macro (m).isEnabled() == named, "preset %s: M%d", list[i].id, m + 1);
                }
                juce::StringArray problems;
                checkLayout (ed, problems, juce::String (list[i].id) + " simple 800x500");
                // A long name is cut short in the header; the tooltip says it whole (SPEC-presetverwaltung section 5).
                const auto name = juce::String::fromUTF8 (list[i].doc.name.c_str());
                CHECK (ed.presetNameButton().getTooltip().contains (name));
                for (int p = problems.size(); --p >= 0;)
                    if (problems[p].contains ("button text cut off") && problems[p].contains ("'" + name + "'"))
                        problems.remove (p);
                for (auto& p : problems)
                    std::printf ("  LAYOUT %s\n", p.toRawUTF8());
                CHECKM (problems.isEmpty(), "%d layout problems (%s)", problems.size(), list[i].id);
            }
            ed.setView (SqnEditor::View::Expert);
            ed.setSize (960, 600);
            ed.applyPresetChoice (1);
            ed.refreshNow();
        }

        // ---- 7.x voice mode, glide, pitch bend range, voices, unison, filter type through the controls
        {
            using S = sqn::Setting;
            auto& sp = ed.soundPanel();
            ed.showTab (0);
            auto combo = [&] (S s, int id)
            {
                sp.setting (s)->comboBox()->setSelectedId (id, juce::sendNotificationSync);
                return session.document().setting (s);
            };
            auto slider = [&] (S s, double v)
            {
                sp.setting (s)->slider()->setValue (v, juce::sendNotificationSync);
                return session.document().setting (s);
            };
            CHECK (combo (S::VoiceMode, 2) == 1.0);  // Mono
            shot (ed, "mode-mono");
            CHECK (combo (S::VoiceMode, 3) == 2.0);  // Legato
            CHECK (std::abs (slider (S::GlideTime, 0.2) - 0.2) < 1.0e-6);
            shot (ed, "mode-legato-glide");
            CHECK (slider (S::GlideTime, 0.0) == 0.0);
            CHECK (combo (S::VoiceMode, 1) == 0.0);  // Poly again
            CHECK (slider (S::PitchBendRange, 12) == 12.0);
            CHECK (slider (S::PitchBendRange, 24) == 24.0);
            CHECK (slider (S::PitchBendRange, 2) == 2.0);
            CHECK (slider (S::Polyphony, 1) == 1.0);
            CHECK (slider (S::Polyphony, 32) == 32.0);
            CHECK (slider (S::Unison, 4) == 4.0);
            CHECK (std::abs (slider (S::UnisonWidth, 0.8) - 0.8) < 1.0e-6);
            CHECK (combo (S::FilterType, 2) == 1.0 && combo (S::FilterType, 3) == 2.0);
            // limiter toggle: default on, off and on again through the control, undoable
            CHECK (session.document().setting (S::Limiter) == 1.0 && sp.setting (S::Limiter)->comboBox()->getSelectedId() == 2);
            CHECK (combo (S::Limiter, 1) == 0.0);
            shot (ed, "limiter-off");
            CHECK (session.canUndo());
            ed.undo();
            ed.refreshNow();
            CHECK (session.document().setting (S::Limiter) == 1.0 && sp.setting (S::Limiter)->comboBox()->getSelectedId() == 2);
            CHECK (combo (S::Limiter, 2) == 1.0);
            CHECK (session.status().ok());
            CHECK (soundRms (proc) > 0.003f);
            while (session.canUndo()) ed.undo();
            ed.refreshNow();
        }

        SQN_COVERS ("P1-6.1–6.2");
        // ---- 6.x cost rule: the real heavy test patch, and a patch that is too expensive
        {
            std::ifstream in (root.getChildFile ("presets/test/heavy.sqnpatch").getFullPathName().toStdString(), std::ios::binary);
            const std::string bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
            auto parsed = sqn::parsePatch (bytes);
            CHECK (parsed.ok);
            CHECK (ed.costText().isEmpty());
            CHECK (proc.execute (sqn::makeSetPatch (std::move (parsed.doc))).ok);
            ed.refreshNow();
            std::printf ("  heavy patch: voice cap %d, text '%s'\n", session.status().cost.maxVoices, ed.costText().toRawUTF8());
            CHECK (session.status().cost.limited);
            CHECK (session.status().cost.maxVoices == 8);  // the protocol (6.1) promises 8
            CHECK (ed.costText().contains ("SQN-P034"));
            CHECK (ed.voicesLabelText().contains ("8"));
            CHECK (session.status().ok());
            shot (ed, "heavy-cost-warning");
            ed.applyPresetChoice (1);  // Init
            ed.refreshNow();
            CHECK (ed.costText().isEmpty());  // 6.3

            auto powSum = [] (int n)
            {
                std::string t = "pow(abs(s1) + 13.5, 1.3)";
                for (int i = 2; i <= n; ++i)
                    t = "(" + t + " + pow(abs(s1) + " + std::to_string (i * 13) + ".5, 1.3))";
                return t;
            };
            auto heavy = [&] (int shapers, int terms)
            {
                sqn::PatchDef d;
                d.name = "heavy";
                d.slots = { { sqn::Role::Osc, "sin1(ph)", -1 } };
                for (int i = 0; i < shapers; ++i)
                    d.slots.push_back ({ sqn::Role::Shaper, powSum (terms), -1, 8, true });
                return sqn::makeSetPatch (sqn::fromPatchDef (d));
            };
            CHECK (proc.execute (heavy (5, 14)).ok);
            ed.refreshNow();
            CHECK (! session.status().ok() && ed.statusText().contains ("SQN-P033"));  // 6.4: refused, the old sound stays
            CHECK (ed.statusHelpFile().empty() || SqnEditor::hasHelpPage (ed.statusHelpFile()));
            shot (ed, "too-expensive");
            ed.undo();  // back to Init
            ed.refreshNow();
            CHECK (ed.costText().isEmpty());
        }

        SQN_COVERS ("P1-1.4b");
        // ---- 1.4 window sizes: nothing overlaps, nothing sticks out, fixed texts fit (also with the Arp's five slots, and with an error showing)
        {
            auto resizeAndCheck = [&] (int w, int h, const char* label)
            {
                ed.setSize (w, h);
                ed.refreshNow();
                pump (50);
                CHECK (ed.getWidth() == w && ed.getHeight() == h);
                juce::StringArray problems;
                checkLayout (ed, problems, juce::String (label) + " " + juce::String (w) + "x" + juce::String (h));
                for (auto& p : problems)
                    std::printf ("  LAYOUT %s\n", p.toRawUTF8());
                CHECKM (problems.isEmpty(), "%d layout problems", problems.size());
                shot (ed, (std::string ("size-") + std::to_string (w) + "x" + std::to_string (h) + "-" + label).c_str());
            };
            CHECK (ed.getConstrainer() != nullptr && ed.getConstrainer()->getMinimumWidth() == 800 && ed.getConstrainer()->getMinimumHeight() == 500);
            for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 }, std::pair { 1400, 900 } })
                resizeAndCheck (w, h, "init");
            ed.applyPresetChoice (4);  // Arp: five slots
            ed.refreshNow();
            ed.showTab (1);
            for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 } })
                resizeAndCheck (w, h, "arp-knobs");
            ed.showTab (0);
            replaceFormula (*ed.slotList().row (0), "min(t * 200, 1) * (gate");
            ed.slotList().flush();
            ed.refreshNow();
            CHECK (! session.status().ok());
            for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 } })
                resizeAndCheck (w, h, "arp-error");
            ed.undo();
            ed.setSize (960, 600);
            ed.applyPresetChoice (1);
            ed.refreshNow();
        }


        SQN_COVERS_END ();
        // ---- Scroll must stay put (Live report: view jumped to the top, "W x H" overlay kept flashing).
        // Idle for 60 timer ticks: nothing may change the document; and a change may not move the scrolled views.
        {
            struct Counter : sqn::Listener
            {
                int n = 0;
                void documentChanged (const sqn::ChangeInfo&) override { ++n; }
            } counter;
            for (const auto& bp : sqn::builtinPresets())
            {
                ed.applyPresetChoice (1);
                session.load (bp.doc);
                ed.refreshNow();
                session.addListener (&counter);
                counter.n = 0;
                // like Live: it writes every parameter back with the value it just read
                for (auto* hp : proc.hostParams())
                    hp->setValueNotifyingHost (hp->get());
                for (int t = 0; t < 60; ++t)
                    proc.pollHostParams();
                session.removeListener (&counter);
                CHECKM (counter.n == 0, "preset %s: %d document changes while idle", bp.id, counter.n);
            }

            // Live moves parameters to arbitrary positions (its own UI, automation lanes); once the document has taken the
            // value over, further ticks must find nothing to do.
            for (const auto& bp : sqn::builtinPresets())
            {
                session.load (bp.doc);
                ed.refreshNow();
                for (float norm : { 0.0f, 0.1234567f, 0.37f, 0.5f, 0.8888f, 1.0f })
                {
                    for (auto* hp : proc.hostParams())
                        hp->setValueNotifyingHost (norm);
                    proc.pollHostParams();  // takes the new values over
                    session.addListener (&counter);
                    counter.n = 0;
                    for (int t = 0; t < 60; ++t)
                        proc.pollHostParams();
                    session.removeListener (&counter);
                    CHECKM (counter.n == 0, "preset %s, host norm %.4f: %d document changes while idle", bp.id, static_cast<double>(norm), counter.n);
                    if (counter.n != 0)
                        for (auto* hp : proc.hostParams())
                            std::printf ("   param %s host %.7f\n", hp->spec.id.c_str(), static_cast<double>(hp->get()));
                }
            }
            session.load (sqn::initDocument());
            ed.applyPresetChoice (4);  // Arp: five slots, scrollable
            ed.setSize (800, 500);
            ed.refreshNow();
            ed.addToDesktop (0);
            ed.setVisible (true);
            pump (50);
            ed.setSize (800, 500);
            pumpUntil ([&] { return ! ed.sizeOverlayShown(); }, 5000);  // the overlay of the size change dies out
            auto& sv = ed.slotViewport();
            auto& ov = ed.soundViewport();
            sv.setViewPosition (0, 120);
            ov.setViewPosition (0, 80);
            const auto sp = sv.getViewPosition(), op = ov.getViewPosition();
            CHECKM (sp.y > 0 && op.y > 0, "views are not scrollable here (%d, %d)", sp.y, op.y);
            session.addListener (&counter);
            counter.n = 0;
            for (int t = 0; t < 60; ++t)
            {
                proc.pollHostParams();
                ed.refreshNow();
            }
            session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.3f });
            ed.refreshNow();
            pump (50);
            session.removeListener (&counter);
            CHECKM (sv.getViewPosition() == sp, "slot view jumped: y %d -> %d", sp.y, sv.getViewPosition().y);
            CHECKM (ov.getViewPosition() == op, "sound view jumped: y %d -> %d", op.y, ov.getViewPosition().y);
            CHECKM (! ed.sizeOverlayShown(), "size overlay shown without a size change (showing=%d)", ed.isShowing() ? 1 : 0);
            ed.setSize (900, 560);
            CHECK (ed.isShowing() && ed.sizeOverlayShown());
            CHECKM (ed.sizeOverlayText() == juce::String (juce::CharPointer_UTF8 ("900 \xc3\x97 560")), "overlay: %s", ed.sizeOverlayText().toRawUTF8());
            {
                // and it is drawn in the middle of the window: the middle differs from the picture after it has gone
                const auto area = juce::Rectangle<int> (86, 22).withCentre ({ 450, 280 });
                const auto with = ed.createComponentSnapshot (area, false, 1.0f);
                pumpUntil ([&] { return ! ed.sizeOverlayShown(); }, 3000);
                const auto without = ed.createComponentSnapshot (area, false, 1.0f);
                CHECK (! sameImage (with, without));
            }
            ed.removeFromDesktop();
            ed.setSize (960, 600);
            ed.applyPresetChoice (1);
            ed.refreshNow();
        }

        // ---- edits that are pending when the window closes are not lost
        ed.slotList().row (0)->formulaField().setText ("gate * 0.5", true);
        pump (50);
        base.reset();
        CHECK (session.document().slots[0].formula == "gate * 0.5");
    }
    simpleViewTests();
    formulaEditorTests();
    curveTests();
    curveDragSmoothTests();
    curveLiveTests();
    curveTraceTests();
    curveDimTests();
    legendTests();
    scrollbarTests();
    slotBlockSizeTests();
    canvasTests();
    resonanceTests (root, themeId);
    startPhaseTests (root, themeId);
    tabLabelTests();
    windowTests();
}

// ---- themes (docs/SPEC-themes-v1.0.md): switching restyles everything, user themes, fallbacks, glow, fonts, nothing global per patch
juce::File userThemesFolder() { return juce::File (std::getenv ("SQN_USER_DIR")).getChildFile ("Themes"); }

std::vector<juce::Colour> palette (const sqn::Theme& t)
{
    std::vector<juce::Colour> p;
    for (auto c : { t.bg, t.panel, t.field, t.curveBg, t.raised, t.line, t.text, t.dim, t.accent, t.onAccent, t.signalAudio, t.signalPitch, t.signalControl, t.handle,
                    t.good, t.warn, t.error, t.synFunction, t.synStateful, t.synInput, t.synKnob, t.synConstant, t.synNumber, t.synOperator, t.synComment, t.gridColor })
        p.push_back (ui::toColour (c));
    return p;
}
bool inPalette (const std::vector<juce::Colour>& p, juce::Colour c)
{
    if (c.isTransparent())  // "no colour" is fine
        return true;
    for (auto q : p)
        if (q == c || q.withAlpha (1.0f) == c.withAlpha (1.0f))
            return true;
    return false;
}
// Every colour a component holds comes from the current theme (nothing keeps the colours of the previous one).
void checkAllColoursFromTheme (juce::Component& root, const char* label)
{
    const auto p = palette (ui::theme());
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        if (auto* l = dynamic_cast<juce::Label*> (&c))
        {
            CHECKM (inPalette (p, l->findColour (juce::Label::textColourId)), "%s: label '%s' has a colour that is not in the theme", label, l->getText().substring (0, 20).toRawUTF8());
            const auto name = l->getFont().getTypefacePtr() != nullptr ? l->getFont().getTypefacePtr()->getName() : juce::String();
            CHECKM (name.contains (ui::theme().fontUi) || name.contains (ui::theme().fontMono), "%s: label '%s' has the font '%s', not one of the theme", label, l->getText().substring (0, 20).toRawUTF8(), name.toRawUTF8());
        }
        if (auto* e = dynamic_cast<juce::TextEditor*> (&c))
            CHECKM (inPalette (p, e->findColour (juce::TextEditor::backgroundColourId)) && inPalette (p, e->findColour (juce::TextEditor::outlineColourId)) && inPalette (p, e->findColour (juce::TextEditor::textColourId)),
                    "%s: text field with a colour that is not in the theme", label);
        if (auto* b = dynamic_cast<juce::TextButton*> (&c))
            CHECKM (inPalette (p, b->findColour (juce::TextButton::buttonColourId)) && inPalette (p, b->findColour (juce::TextButton::textColourOffId)), "%s: button '%s' has a colour that is not in the theme", label, b->getButtonText().toRawUTF8());
        if (auto* b = dynamic_cast<juce::ComboBox*> (&c))
            CHECKM (inPalette (p, b->findColour (juce::ComboBox::backgroundColourId)) && inPalette (p, b->findColour (juce::ComboBox::textColourId)), "%s: combo box with a colour that is not in the theme", label);
        if (auto* s = dynamic_cast<juce::Slider*> (&c))
            CHECKM (inPalette (p, s->findColour (juce::Slider::rotarySliderFillColourId)) && inPalette (p, s->findColour (juce::Slider::trackColourId)), "%s: slider with a colour that is not in the theme", label);
        for (auto* k : c.getChildren())
            walk (*k);
    };
    walk (root);
}

int litPixels (const juce::Image& img, int minAlpha)
{
    int n = 0;
    for (int y = 0; y < img.getHeight(); ++y)
        for (int x = 0; x < img.getWidth(); ++x)
            n += img.getPixelAt (x, y).getAlpha() >= minAlpha;
    return n;
}

void themeTests (const juce::File&)
{
    SQN_COVERS_END ();
    const auto themes = userThemesFolder();
    const auto write = [&] (const char* file, const std::string& text) { CHECK (themes.getChildFile (file).replaceWithText (juce::String::fromUTF8 (text.c_str()))); };
    // a valid user theme: Neon Cyber with another id, name and accent
    auto userTheme = [] (const char* id, sqn::Rgba accent)
    {
        sqn::Theme t = sqn::neonCyberTheme();
        t.id = id;
        t.nameDe = t.nameEn = std::string ("Mein ") + id;
        t.accent = accent;
        t.signalAudio = accent;
        t.synFunction = accent;
        return sqn::serializeTheme (t);
    };
    const sqn::Rgba red { 0xFF, 0x20, 0x20 };

    themes.getParentDirectory().getChildFile ("settings.xml").deleteFile();
    themes.deleteRecursively();
    ui::UserSettings::set ("theme", "neon-cyber");
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    {
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& tm = ed.themeManager();

        // First start: the folder, a README and the template are created once; the template is not offered as a theme.
        CHECK (themes.isDirectory() && themes.getChildFile ("README.txt").existsAsFile() && themes.getChildFile ("_vorlage.json").existsAsFile());
        CHECK (sqn::parseTheme (themes.getChildFile ("_vorlage.json").loadFileAsString().toStdString(), "_vorlage.json").theme == sqn::neonCyberTheme());
        CHECK (tm.catalog().entries.size() == 3 && tm.catalog().rejected.empty());
        const auto readme = themes.getChildFile ("README.txt").loadFileAsString();
        themes.getChildFile ("README.txt").replaceWithText ("changed by the person");  // never overwritten
        CHECK (ui::theme() == sqn::neonCyberTheme() && tm.activeKey() == "neon-cyber");

        // The very first look of the number boxes next to knobs and sliders is the theme's look, not JUCE's default grey (hand test
        // 21.12.2026: the first glow change "restyled" them, and "Voll" never looked like the start again).
        {
            int boxes = 0, wrong = 0;
            std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
            {
                if (auto* sl = dynamic_cast<juce::Slider*> (&c))
                    for (auto* ch : sl->getChildren())
                        if (auto* lab = dynamic_cast<juce::Label*> (ch); lab != nullptr && lab != &ed.masterForTest().nameLabel())  // the master's name lives in its slider
                        {
                            ++boxes;
                            if (lab->findColour (juce::Label::outlineColourId) != ui::col::line() || lab->findColour (juce::Label::backgroundColourId) != ui::col::field())
                                ++wrong;
                        }
                for (auto* ch : c.getChildren())
                    walk (*ch);
            };
            walk (ed);
            CHECKM (boxes > 10 && wrong == 0, "number boxes: %d, with the default colours at the start: %d", boxes, wrong);
        }

        // The fonts are the bundled files, not a fallback.
        auto family = [] (const juce::Font& f) { return f.getTypefacePtr() != nullptr ? f.getTypefacePtr()->getName() : juce::String(); };
        CHECKM (family (ui::uiFont (12.0f)).contains ("Space Grotesk") && family (ui::mono (12.0f)).contains ("JetBrains Mono"), "neon fonts: '%s' '%s'", family (ui::uiFont (12.0f)).toRawUTF8(), family (ui::mono (12.0f)).toRawUTF8());

        SQN_COVERS ("P2-1.1");
        // Switching: everything restyles, the choice is stored, nothing else changes (not the patch, no host parameter).
        const std::string before = proc.session().save();
        const int paramsBefore = static_cast<int> (proc.hostParams().size());
        auto menu = ed.buildThemeMenu();
        std::vector<std::pair<juce::String, int>> items;
        collectItems (menu, items);
        int themeItems = 0;
        for (auto& [text, id] : items)
            themeItems += id >= 1000 && id < 2000;
        CHECK (themeItems == 3);
        const char* const ids[] = { "neon-cyber", "industrial", "oszilloskop" };
        const char* const uiFonts[] = { "Space Grotesk", "Barlow Condensed", "Share Tech Mono" };
        const char* const monoFonts[] = { "JetBrains Mono", "IBM Plex Mono", "Share Tech Mono" };
        ed.showTab (1);
        for (int round = 0; round < 2; ++round)
            for (int i = 0; i < 3; ++i)
            {
                ed.applyThemeChoice (1000 + i);
                ed.refreshNow();
                CHECK (ui::theme().id == ids[i] && tm.activeKey() == ids[i] && ui::UserSettings::get ("theme") == ids[i]);
                CHECK (ed.getLookAndFeel().findColour (juce::TextButton::buttonColourId) == ui::col::raised());
                CHECK (ed.getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId) == ui::col::bg());
                CHECKM (family (ui::uiFont (12.0f)).contains (uiFonts[i]) && family (ui::mono (12.0f)).contains (monoFonts[i]), "theme %s fonts: '%s' '%s'", ids[i], family (ui::uiFont (12.0f)).toRawUTF8(), family (ui::mono (12.0f)).toRawUTF8());
                checkAllColoursFromTheme (ed, ids[i]);
                CHECK (ed.themeButtonText().isNotEmpty());
                if (round == 0)
                {
                    shot (ed, (std::string ("switched-") + ids[i]).c_str());
                    ed.showTab (0);
                    shot (ed, (std::string ("switched-") + ids[i] + "-sound").c_str());
                    ed.showTab (1);
                }
            }
        ed.showTab (0);
        CHECK (proc.session().save() == before);                          // a theme is no part of the patch
        CHECK (proc.session().save().find ("theme") == std::string::npos);
        CHECK (static_cast<int> (proc.hostParams().size()) == paramsBefore);
        ed.applyPresetChoice (4);                                         // loading a preset does not touch the look
        CHECK (ui::theme().id == "oszilloskop");
        ed.applyPresetChoice (1);

        // A theme change with the help open lays the page out again, in the new colours.
        CHECK (ed.showHelpPage ("reference/index.md"));
        ed.applyThemeChoice (1000);
        CHECK (ed.helpPanel() != nullptr);
        shot (ed, "help-open-after-theme-change");
        ed.closeHelp();

        SQN_COVERS_END ();
        // User themes: found, offered, applied; a half-saved file keeps the last valid theme (no jump to Neon Cyber).
        write ("mine.json", userTheme ("mine", red));
        write ("_ignored.json", userTheme ("ignored", red));
        write (".hidden.json", "not json at all");
        tm.rescanNow();
        CHECK (tm.catalog().entries.size() == 4 && tm.catalog().find ("user:mine") != nullptr && tm.catalog().find ("user:ignored") == nullptr);
        ed.applyThemeChoice (1003);
        CHECK (tm.activeKey() == "user:mine" && ui::theme().accent == red && ui::col::accent() == ui::toColour (red));
        CHECK (ui::UserSettings::get ("theme") == "user:mine" && ui::UserSettings::get ("themeFile") == "mine.json");
        checkAllColoursFromTheme (ed, "user theme");
        shot (ed, "user-theme");

        const auto good = userTheme ("mine", red);
        write ("mine.json", good.substr (0, good.size() / 2));  // saved half way
        tm.rescanNow();
        CHECK (ui::theme().accent == red && tm.activeKey() == "user:mine");
        CHECKM (ed.statusText().contains ("SQN-T001"), "status: %s", ed.statusText().toRawUTF8());
        CHECK (ed.statusHelpVisible() && ed.statusHelpFile() == "SQN-T001.md" && SqnEditor::hasHelpPage ("SQN-T001.md"));
        shot (ed, "user-theme-broken-file");
        write ("mine.json", good);
        tm.rescanNow();
        CHECK (ui::theme().accent == red);

        // One broken token: only this token takes the Neon Cyber value, the theme stays and carries a warning.
        std::string bad = good;
        bad.replace (bad.find ("\"accent\": \"#FF2020\""), 19, "\"accent\": \"red\"");
        write ("mine.json", bad);
        tm.rescanNow();
        CHECK (ui::theme().accent == sqn::neonCyberTheme().accent && ui::theme().signalAudio == red && tm.activeKey() == "user:mine");
        CHECK (ed.statusText().contains ("SQN-T004") && ed.statusText().contains ("accent"));
        CHECK (! tm.catalog().find ("user:mine")->diagnostics.empty());
        int warnItems = 0;
        {
            std::vector<std::pair<juce::String, int>> its;
            collectItems (ed.buildThemeMenu(), its);
            for (auto& [text, id] : its)
                warnItems += id >= 4000;
        }
        CHECK (warnItems == 1);
        ed.applyThemeChoice (4000);  // the note in the menu shows the message again, with its help page
        CHECK (ed.statusText().contains ("SQN-T004") && ed.statusHelpFile() == "SQN-T004.md");
        shot (ed, "user-theme-broken-token");

        // The id inside the file is edited: the theme follows the file.
        write ("mine.json", userTheme ("renamed", red));
        tm.rescanNow();
        CHECK (tm.activeKey() == "user:renamed" && tm.selectedKey() == "user:renamed" && ui::UserSettings::get ("theme") == "user:renamed");
        // The file disappears: the theme in use stays, with a message.
        themes.getChildFile ("mine.json").deleteFile();
        tm.rescanNow();
        CHECK (ui::theme().accent == red && ed.statusText().contains ("SQN-T001"));
        // A second file with the same id: the first by name wins, the second is not offered (SQN-T003).
        write ("a-first.json", userTheme ("twin", red));
        write ("b-second.json", userTheme ("twin", sqn::Rgba { 0x20, 0xFF, 0x20 }));
        tm.rescanNow();
        CHECK (tm.catalog().find ("user:twin") != nullptr && tm.catalog().find ("user:twin")->file == "a-first.json");
        bool t003 = false;
        for (const auto& r : tm.catalog().rejected)
            t003 = t003 || (r.file == "b-second.json" && r.diagnostics.size() == 1 && r.diagnostics[0].code == "SQN-T003");
        CHECK (t003);
        // A user theme with the id of a built-in one never replaces it; the name gets "(eigene)".
        write ("c-neon.json", userTheme ("neon-cyber", sqn::Rgba { 0x20, 0xFF, 0x20 }));
        tm.rescanNow();
        CHECK (tm.catalog().entries[0].builtin && tm.catalog().entries[0].theme == sqn::neonCyberTheme());
        CHECK (tm.catalog().find ("user:neon-cyber")->displayName (sqn::Lang::De).find ("(eigene)") != std::string::npos);
        // Limits: the 65th file and a file over 256 KB are skipped / refused without reading.
        write ("zz-big.json", std::string (sqn::kMaxThemeFileBytes + 10, ' '));
        tm.rescanNow();
        bool big = false;
        for (const auto& r : tm.catalog().rejected)
            big = big || (r.file == "zz-big.json" && r.diagnostics[0].code == "SQN-T001");
        CHECK (big);
        themes.getChildFile ("zz-big.json").deleteFile();
        for (int i = 0; i < 70; ++i)
            write (("many-" + std::string (i < 10 ? "0" : "") + std::to_string (i) + ".json").c_str(), userTheme (("many" + std::to_string (i)).c_str(), red));
        tm.rescanNow();
        CHECK (tm.catalog().entries.size() + tm.catalog().rejected.size() <= 3 + static_cast<size_t> (sqn::kMaxThemeFiles));
        for (auto& f : themes.findChildFiles (juce::File::findFiles, false, "many-*.json"))
            f.deleteFile();
        themes.getChildFile ("a-first.json").deleteFile();
        themes.getChildFile ("b-second.json").deleteFile();
        themes.getChildFile ("c-neon.json").deleteFile();
        tm.rescanNow();  // the list without the deleted files: the loops below go over the themes that exist
        // The notices above leave the status line after 12 s. The pictures below are compared pixel by pixel, so none may expire in between.
        pumpUntil ([&] { return ! ed.statusText().contains ("SQN-T"); }, 20000);
        CHECK (! ed.statusText().contains ("SQN-T"));

        // Glow: off draws nothing and caches nothing; weak is half as strong as full; the user's choice wins over the theme.
        ed.applyThemeChoice (1000);
        const juce::Rectangle<float> shape (30.0f, 20.0f, 60.0f, 14.0f);
        auto glowPixels = [&] (int minAlpha, int* maxAlpha = nullptr)
        {
            juce::Image img (juce::Image::ARGB, 120, 60, true);
            juce::Graphics g (img);
            ui::GlowCache cache;
            cache.paint (g, shape, 3.0f, ui::col::accent(), 1.0f);
            if (maxAlpha != nullptr)
            {
                *maxAlpha = 0;
                for (int y = 0; y < img.getHeight(); ++y)
                    for (int x = 0; x < img.getWidth(); ++x)
                        *maxAlpha = juce::jmax (*maxAlpha, static_cast<int> (img.getPixelAt (x, y).getAlpha()));
            }
            return litPixels (img, minAlpha);
        };
        int full = 0, weak = 0, off = 0;
        tm.setGlow (2);
        const int fullPixels = glowPixels (4, &full);
        tm.setGlow (1);
        glowPixels (4, &weak);
        tm.setGlow (0);
        const int offPixels = glowPixels (1, &off);
        CHECKM (fullPixels > 200 && full > 20 && off == 0 && offPixels == 0 && weak > 0 && weak < full, "glow: full %d px (max %d), weak max %d, off %d px", fullPixels, full, weak, offPixels);
        CHECK (ui::glowStrength() == 0.0f && ui::UserSettings::get ("glow") == "0");
        tm.setGlow (2);
        ed.applyThemeChoice (1001);  // Industrial has glow strength 0: nothing even at "Voll"
        CHECK (ui::glowStrength() == 0.0f && glowPixels (1) == 0);
        ed.applyThemeChoice (1000);

        SQN_COVERS ("P2-1.2");
        // The way back up (hand test 21.12.2026): in every theme, Voll -> Aus -> Schwach -> Voll through the menu's own ids. After every step
        // the setting, the saved value, the ticked menu item and the drawn halo follow, and Voll is as strong as it was before.
        {
            auto tickedGlowId = [&]
            {
                int ticked = -1, count = 0;
                auto menu = ed.buildThemeMenu();
                for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                    if (it.getItem().subMenu != nullptr)
                    {
                        for (juce::PopupMenu::MenuItemIterator sub (*it.getItem().subMenu); sub.next();)
                            if (sub.getItem().itemID >= 2000 && sub.getItem().itemID <= 2002)
                            {
                                CHECK (sub.getItem().isEnabled);
                                if (sub.getItem().isTicked)
                                    ticked = sub.getItem().itemID, ++count;
                            }
                    }
                return count == 1 ? ticked : -1;
            };
            const int themeCount = static_cast<int> (tm.catalog().entries.size());
            for (int t = 0; t < themeCount; ++t)
            {
                ed.applyThemeChoice (1000 + t);
                ed.applyThemeChoice (2002);
                int fullMax = 0;
                glowPixels (1, &fullMax);
                const float themeStrength = ui::theme().glowStrength;
                int lastMax = fullMax;
                for (int step : { 0, 1, 2, 0, 2, 1, 2 })  // down, up, and the jump from Aus straight to Voll
                {
                    ed.applyThemeChoice (2000 + step);
                    int mx = 0;
                    glowPixels (1, &mx);
                    const float expect = themeStrength * (step == 0 ? 0.0f : step == 1 ? 0.5f : 1.0f);
                    CHECKM (tm.glow() == step && ui::glowSetting() == step && ui::UserSettings::get ("glow") == juce::String (step) && tickedGlowId() == 2000 + step
                                && juce::approximatelyEqual (ui::glowStrength(), expect),
                            "theme %d: glow %d -> setting %d, saved %s, ticked %d, strength %.2f (want %.2f)", t, step, tm.glow(), ui::UserSettings::get ("glow").toRawUTF8(), tickedGlowId(), ui::glowStrength(), expect);
                    if (themeStrength > 0.0f)
                    {
                        CHECKM (step == 0 ? mx == 0 : (step == 1 ? mx > 0 && mx < fullMax : mx == fullMax), "theme %d: halo max alpha %d at glow %d (full %d)", t, mx, step, fullMax);
                        if (step == 2)
                            CHECKM (mx >= lastMax || lastMax == fullMax, "theme %d: Voll is weaker than before", t);
                    }
                    lastMax = mx;
                }
            }
            // The whole editor, on every tab: Voll after the way down and up looks exactly like Voll before, and Schwach differs from both.
            auto shot = [&] { return ed.createComponentSnapshot (ed.getLocalBounds(), false, 1.0f); };
            auto same = [] (const juce::Image& a, const juce::Image& b)
            {
                if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
                    return false;
                for (int y = 0; y < a.getHeight(); ++y)
                    for (int x = 0; x < a.getWidth(); ++x)
                        if (a.getPixelAt (x, y) != b.getPixelAt (x, y))
                            return false;
                return true;
            };
            for (int t = 0; t < themeCount; ++t)
            {
                ed.applyThemeChoice (1000 + t);
                for (int tab = 0; tab < 6; ++tab)
                {
                    ed.showTab (tab);
                    ed.applyThemeChoice (2002);
                    const auto full1 = shot();
                    ed.applyThemeChoice (2001);
                    const auto weak = shot();
                    ed.applyThemeChoice (2000);
                    ed.applyThemeChoice (2002);
                    const auto full2 = shot();
                    CHECKM (same (full1, full2), "theme %d, tab %d: Voll looks different after Voll -> Schwach -> Aus -> Voll", t, tab);
                    if (ui::theme().glowStrength > 0.0f)
                        CHECKM (! same (full1, weak), "theme %d, tab %d: Schwach looks like Voll", t, tab);
                }
            }
            ed.showTab (0);
            ed.applyThemeChoice (1000);
            ed.applyThemeChoice (2002);
        }

        SQN_COVERS ("P2-1.1");
        // Background and decoration come from the theme (pictures show them; here: they draw something, or nothing for "none").
        for (int i = 0; i < 3; ++i)
        {
            ed.applyThemeChoice (1000 + i);
            juce::Image img (juce::Image::ARGB, 200, 100, true);
            juce::Graphics g (img);
            ui::paintBackground (g, img.getBounds());
            CHECKM (litPixels (img, 1) > 20, "theme %s: background pattern", ids[i]);
            juce::Image strip (juce::Image::ARGB, 200, 4, true);
            juce::Graphics gs (strip);
            ui::paintDecoration (gs, strip.getBounds());
            CHECKM ((litPixels (strip, 1) > 0) == (std::string (ids[i]) == "industrial"), "theme %s: decoration", ids[i]);
        }
        ed.applyThemeChoice (1000);
        base.reset();
    }

    SQN_COVERS_END ();
    // Start with a chosen theme that is gone: Neon Cyber with one message; the choice is kept and works again when the file is back.
    write ("mine.json", userTheme ("mine", red));
    ui::UserSettings::set ("theme", "user:mine");
    ui::UserSettings::set ("themeFile", "mine.json");
    {
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECK (ui::theme().accent == red && ed.themeManager().activeKey() == "user:mine");
        base.reset();
    }
    themes.getChildFile ("mine.json").deleteFile();
    {
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& tm = ed.themeManager();
        CHECK (ui::theme() == sqn::neonCyberTheme() && tm.activeKey() == "neon-cyber");
        CHECKM (ed.statusText().contains ("SQN-T001") && ed.statusHelpVisible(), "status: %s", ed.statusText().toRawUTF8());
        CHECK (ui::UserSettings::get ("theme") == "user:mine");  // not overwritten
        shot (ed, "start-theme-missing");
        write ("mine.json", userTheme ("mine", red));
        tm.rescanNow();
        CHECK (tm.activeKey() == "user:mine" && ui::theme().accent == red);
        base.reset();
    }
    // A theme file that is broken at the start: Neon Cyber, the message names the file.
    write ("mine.json", "{ \"format\": 1,");
    {
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECK (ui::theme() == sqn::neonCyberTheme());
        CHECK (ed.statusText().contains ("mine.json") && ed.statusText().contains ("SQN-T001"));
        base.reset();
    }
    themes.getChildFile ("mine.json").deleteFile();
    ui::UserSettings::set ("theme", "neon-cyber");
}

// The language setting (SPEC-oberflaeche section 9): the rules, the stored choice, global for all open editors, not in the patch.
void languageTests()
{
    SQN_COVERS ("P2-2.1", "P2-2.2");
    // the rules: a choice beats the system language, the environment beats everything, anything but German is English
    CHECK (ui::resolveLanguage (ui::LangChoice::System, {}, "de-AT") == sqn::Lang::De);
    CHECK (ui::resolveLanguage (ui::LangChoice::System, {}, "fr-FR") == sqn::Lang::En);
    CHECK (ui::resolveLanguage (ui::LangChoice::De, {}, "en-US") == sqn::Lang::De);
    CHECK (ui::resolveLanguage (ui::LangChoice::En, {}, "de-DE") == sqn::Lang::En);
    CHECK (ui::resolveLanguage (ui::LangChoice::En, "de", "en-US") == sqn::Lang::De);

    // every text has both languages, and placeholders are filled
    for (int i = 0; i < ui::kTextCount; ++i)
        CHECKM (juce::String (ui::kTexts[i].de).isNotEmpty() && juce::String (ui::kTexts[i].en).isNotEmpty(), "text %s lacks a language", ui::kTexts[i].key);
    CHECK (! ui::tr (ui::Text::status_errors_in_slots, { { "count", "3" } }).contains ("{"));
    CHECK (ui::tr (ui::Text::status_errors_in_slots, { { "count", "3" } }).contains ("3"));

    ui::setLangEnvIgnoredForTests (true);  // ctest sets SQN_LANG for the other tests; here the stored setting has to count
    ui::UserSettings::set ("language", "system");
    CHECK (ui::langChoice() == ui::LangChoice::System);
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> a (openEditor (proc));
        SqnProcessor proc2;
        proc2.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> b (openEditor (proc2));
        auto& ea = static_cast<SqnEditor&> (*a);
        auto& eb = static_cast<SqnEditor&> (*b);
        // tooltips of a header button, the master volume, a macro and a knob row: read after every change, in both editors
        for (auto* e : { &ea, &eb })
        {
            e->showTab (1);
            e->refreshNow();
        }
        auto tooltipsOf = [] (SqnEditor& e)
        {
            std::vector<std::pair<juce::String, int>> unused;
            juce::StringArray t;
            t.add (dynamic_cast<juce::SettableTooltipClient&> (e.headerButton (0)).getTooltip());
            t.add (dynamic_cast<juce::SettableTooltipClient&> (e.panicButtonForTest()).getTooltip());
            t.add (e.knobPanel().row (0)->sliderRef().getTooltip());
            t.add (e.soundPanel().macro (0)->sliderRef().getTooltip());
            return t;
        };
        auto expected = [&proc]  // M1 has a name of its own here: the tooltip names both
        {
            const auto& d = proc.session().document();
            return juce::StringArray { ui::tr (ui::Text::header_undo_tooltip), ui::tr (ui::Text::header_panic_tooltip),
                                       ui::tr (ui::Text::param_slider_tooltip), ui::controlTitle (d, { sqn::ParamKind::Macro, 0 }) + "\n" + ui::tr (ui::Text::param_slider_tooltip) };
        };

        ea.applySettingsChoice (1);  // Deutsch
        const auto germanTips = expected();
        CHECKM (tooltipsOf (ea) == germanTips && tooltipsOf (eb) == germanTips, "de: '%s' / '%s'", tooltipsOf (ea).joinIntoString ("|").toRawUTF8(), tooltipsOf (eb).joinIntoString ("|").toRawUTF8());
        CHECK (ui::lang() == sqn::Lang::De && ui::UserSettings::get ("language") == "de");
        CHECK (ea.statusText().startsWith ("Alle Formeln") && eb.statusText().startsWith ("Alle Formeln"));  // both editors, no reopening
        CHECK (ea.voicesLabelText() == "Stimmen" && eb.voicesLabelText() == "Stimmen");
        CHECK (ea.slotList().row (0)->helpVisible() == false);
        CHECK (ea.referenceMenuFirstText() == "Übersicht");
        ea.showHelpPage ("reference/index.md");
        const auto titleDe = ea.helpPanel()->titleText();
        ea.closeHelp();

        eb.applySettingsChoice (2);  // English, chosen in the other editor
        CHECK (ui::lang() == sqn::Lang::En && ui::UserSettings::get ("language") == "en");
        CHECK (ea.statusText().startsWith ("All formulas") && eb.statusText().startsWith ("All formulas"));
        CHECK (ea.voicesLabelText() == "Voices");
        CHECK (ea.referenceMenuFirstText() == "Overview");
        {
            const auto englishTips = expected();
            for (int i = 0; i < englishTips.size(); ++i)
                CHECKM (englishTips[i] != germanTips[i], "tooltip %d is the same in both languages: the check would prove nothing", i);
            CHECKM (tooltipsOf (ea) == englishTips && tooltipsOf (eb) == englishTips, "en: '%s' / '%s'", tooltipsOf (ea).joinIntoString ("|").toRawUTF8(), tooltipsOf (eb).joinIntoString ("|").toRawUTF8());
        }
        shot (ea, "language-en");
        ea.showHelpPage ("reference/index.md");
        CHECK (ea.helpPanel()->titleText() != titleDe);
        ea.applySettingsChoice (1);  // the open help page is read again in the new language
        CHECK (ea.helpPanel()->titleText() == titleDe);
        shot (ea, "language-de-with-help");
        ea.closeHelp();

        // the menu shows the stored choice with a tick
        int ticked = 0;
        const auto settingsMenu = ea.buildSettingsMenu();  // the iterator keeps a reference to it
        juce::PopupMenu::MenuItemIterator it (settingsMenu);
        while (it.next())
            if (it.getItem().isTicked && it.getItem().itemID < 10)  // the language entries (20 = animate curves is a switch of its own)
                ticked = it.getItem().itemID;
        CHECK (ticked == 1);

        // global setting, not part of the patch: the saved state does not know it
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        CHECK (state.toString().indexOf ("\"language\"") < 0);

        ea.applySettingsChoice (3);  // System: the first system language
        CHECK (ui::UserSettings::get ("language") == "system" && ui::langChoice() == ui::LangChoice::System);
        CHECK (ui::lang() == ui::resolveLanguage (ui::LangChoice::System, {}, juce::SystemStats::getUserLanguage()));
    }
    ui::UserSettings::set ("language", "system");
    ui::setLangEnvIgnoredForTests (false);
}

// ---- Package 10 "Standalone-App": the app bar, the keyboard, tempo, MIDI learn, recording, start without devices.
// RMS of `blocks` blocks of 256 samples through the processor (the audio path, like the device callback).
float runBlocks (SqnProcessor& proc, int blocks, int skip = 0)
{
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    double sum = 0;
    int count = 0;
    for (int i = 0; i < blocks; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
        if (i >= skip)
            for (int n = 0; n < 256; ++n)
            {
                sum += static_cast<double> (buf.getSample (0, n)) * buf.getSample (0, n);
                ++count;
            }
    }
    return count > 0 ? static_cast<float> (std::sqrt (sum / count)) : 0.0f;
}

// ---- Panic: header button in plug-in and app (both layouts), what it silences, Esc in the app only, the SQN-P040 hint.
void setAmpFormula (SqnProcessor& proc, const char* formula)
{
    const auto slots = proc.session().document().slots;  // a copy: execute() replaces the document
    for (const auto& sl : slots)
        if (sl.role == sqn::Role::Amp)
            CHECK (proc.execute (sqn::SetFormula { sl.id, formula }).ok);
}

void panicTests()
{
    SQN_COVERS_END ();
    SQN_COVERS ("P2-6.25");
    // The button: present, in the header, big enough, no overlap with the other header controls, at both window sizes.
    for (const auto size : { std::pair<int, int> (960, 600), std::pair<int, int> (800, 500) })
    {
        SqnProcessor proc;
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.setSize (size.first, size.second);
        auto& b = ed.panicButtonForTest();
        CHECKM (b.isVisible() && ! b.getBounds().isEmpty(), "panic button visible at %dx%d", size.first, size.second);
        CHECK (ed.getLocalBounds().withHeight (48).contains (b.getBounds()));
        CHECK (b.getWidth() >= 18 && b.getHeight() >= 18);
        CHECK (dynamic_cast<juce::SettableTooltipClient&> (b).getTooltip() == ui::tr (ui::Text::header_panic_tooltip));
        CHECK (ed.compactLayout() == (size.first < 960 || size.second < 600));
        CHECK (b.getButtonText().isEmpty());  // the symbol below 1200 points wide, the word from there on
        for (auto* k : ed.getChildren())
            if (k != &b && k->isVisible() && k->getY() < 48 && k->getBottom() <= 48 && dynamic_cast<juce::Label*> (k) == nullptr)
                CHECKM (! k->getBounds().intersects (b.getBounds()), "panic overlaps %s", describe (k).toRawUTF8());
        shotAt (ed, "panic-header-" + std::to_string (size.first), 1.0f);
    }

    {
        SqnProcessor proc;
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.setSize (1199, 700);  // both sides of the boundary
        CHECK (ed.panicButtonForTest().getButtonText().isEmpty());
        ed.setSize (1200, 700);
        CHECK (ed.panicButtonForTest().getButtonText() == ui::tr (ui::Text::header_panic) && ed.panicButtonForTest().getWidth() >= 60);
    }

    SQN_COVERS ("P2-6.21", "P2-6.22", "P2-6.26");
    // Plug-in: Panic silences a note that never ends (Amp `1`), also with a reverb tail and the pedal held; no Esc shortcut.
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        setAmpFormula (proc, "1");
        CHECK (proc.execute (sqn::SetSetting { sqn::Setting::ReverbOn, 1.0 }).ok);
        CHECK (proc.execute (sqn::SetSetting { sqn::Setting::ReverbMix, 0.6 }).ok);
        CHECK (proc.execute (sqn::SetSetting { sqn::Setting::ReverbDecay, 6.0 }).ok);
        ed.refreshNow();
        // the hint of the cause
        CHECK (ed.statusText().contains ("SQN-P040") && ed.helpButtonVisible() && ed.statusHelpFile().find ("SQN-P040") != std::string::npos);
        CHECK (! ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));  // no shortcut in the plug-in
        {
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            midi.addEvent (juce::MidiMessage::noteOff (1, 60, 0.0f), 100);
            proc.processBlock (buf, midi);
        }
        CHECK (runBlocks (proc, 100) > 0.01f);  // released, still sounding
        ed.panicButtonForTest().onClick();
        CHECKM (ed.statusText() == ui::tr (ui::Text::header_panic_done), "status: %s", ed.statusText().toRawUTF8());
        runBlocks (proc, 40);  // 0.2 s: voices 2 ms, effects 30 ms, then the output stage settles
        CHECK (runBlocks (proc, 100) < 1.0e-4f);
        // a normal patch is not warned about
        setAmpFormula (proc, "gate + (1 - gate) * exp(-t_off * 8)");
        ed.refreshNow();
        CHECK (! ed.statusText().contains ("SQN-P040"));
    }

    SQN_COVERS ("P2-6.23");
    // App: Esc is Panic (not with a text field focused), held keys are released and do not restart.
    {
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        setAmpFormula (proc, "1");
        auto& keys = *ed.appKeyboard();
        keys.isDown = [] (int) { return true; };
        CHECK (keys.keyDown ('a') && keys.state().isNoteOn (1, 60));
        keys.setSustain (true);
        pump (60);
        CHECK (runBlocks (proc, 60, 20) > 0.001f);
        CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
        CHECK (! keys.state().isNoteOn (1, 60) && ! keys.sustain());
        pump (60);
        runBlocks (proc, 40);
        CHECK (runBlocks (proc, 100) < 1.0e-4f);
        keys.keyUp ('a');
        CHECK (runBlocks (proc, 100) < 1.0e-4f);  // the key going up later does not bring anything back
        // the keys still play afterwards
        CHECK (keys.keyDown ('s'));
        pump (60);
        CHECK (runBlocks (proc, 60, 20) > 0.001f);
        keys.keyUp ('s');
        // the button does the same
        ed.panicButtonForTest().onClick();
        pump (60);
        runBlocks (proc, 40);
        CHECK (runBlocks (proc, 100) < 1.0e-4f);
    }
}

void appTests()
{
    SQN_COVERS_END ();
    std::printf ("ui tests: standalone app\n");
    const auto tmpDir = juce::File (std::getenv ("SQN_USER_DIR")).getChildFile ("app-test");
    tmpDir.deleteRecursively();
    tmpDir.createDirectory();
    ui::UserSettings::set ("record_folder", tmpDir.getChildFile ("rec").getFullPathName());
    ui::UserSettings::set ("midi_learn", "");
    ui::UserSettings::set ("app_computer_keys", "1");
    ui::UserSettings::set ("app_show_keyboard", "1");

    // A plug-in has none of it.
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECK (ed.appBar() == nullptr && ed.appKeyboard() == nullptr);
        const auto menu = ed.buildSettingsMenu();
        std::vector<std::pair<juce::String, int>> items;
        collectItems (menu, items);
        for (auto& it : items)
            CHECK (it.second < 10 || it.second == 15 || it.second == SqnEditor::kDiagnosticsMenuId || it.second == 20 || it.second == 100
                   || it.second == SqnEditor::kMcpMenuId);  // 15, 16: about and diagnostics; AI access: in plug-ins too
        CHECK (ed.macroLearn().macro < 0);
        auto* macro = ed.soundPanel().macro (0);
        std::vector<std::pair<juce::String, int>> mi;
        collectItems (macro->buildContextMenu(), mi);
        for (auto& it : mi)
            CHECK (it.second != 30 && it.second != 31);
    }

    SQN_COVERS ("P2-6.2");
    // Start without an audio device and without a MIDI device: no crash, the hint and the way to the settings are there.
    juce::AudioDeviceManager dm;  // never initialised: no device at all
    {
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        proc.app().deviceManager = &dm;
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECK (ed.appBar() != nullptr && ed.appKeyboard() != nullptr);
        ed.refreshNow();
        CHECK (ed.appBar()->showsNoAudio());
        CHECK (ed.appBar()->audioButton().getButtonText() == ui::tr (ui::Text::app_no_audio));
        CHECK (ed.statusText() == ui::tr (ui::Text::app_no_audio));
        CHECK (dm.getCurrentAudioDevice() == nullptr);
        layoutProblems (ed, "app", 960, 600);
        layoutProblems (ed, "app", 800, 500);
        CHECK (ed.appBar()->getBottom() <= ed.getHeight() && ed.appKeyboard()->getBottom() <= ed.getHeight() - 30);
        CHECK (ed.appBar()->getBounds().getBottom() <= ed.appKeyboard()->getY());
        // recording needs an audio output
        ed.appBar()->toggleRecording();
        CHECK (! ed.appBar()->recording());
        CHECK (ed.statusText() == ui::tr (ui::Text::app_status_recording_no_audio));

        // the audio settings overlay opens inside the window, with the JUCE selector, and closes again (also with no device)
        CHECK (ed.audioSettings() == nullptr);
        ed.appBar()->audioButton().onClick();  // the button "no audio output" leads there
        pump (50);
        CHECK (ed.audioSettings() != nullptr && ed.audioSettings()->hasSelector());
        CHECK (ed.getLocalBounds().contains (ed.audioSettings()->cardBounds()));
        shot (ed, "app-audio-settings");
        juce::StringArray problems;
        checkLayout (*ed.audioSettings(), problems, "audio settings");
        for (auto& pr : problems)
            std::printf ("  LAYOUT %s\n", pr.toRawUTF8());
        CHECKM (problems.isEmpty(), "%d layout problems (audio settings)", problems.size());
        ed.setSize (800, 500);
        pump (50);
        CHECK (ed.getLocalBounds().contains (ed.audioSettings()->cardBounds()));
        ed.setSize (960, 600);
        ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
        CHECK (ed.audioSettings() == nullptr);
        ed.openAudioSettings();
        pump (20);
        ed.audioSettings()->closeButton().onClick();
        CHECK (ed.audioSettings() == nullptr);

        // the gear menu: app entries and (developer build) the test window entry
        const auto menu = ed.buildSettingsMenu();
        std::vector<std::pair<juce::String, int>> items;
        collectItems (menu, items);
        auto has = [&items] (int id) { for (auto& it : items) if (it.second == id) return true; return false; };
        CHECK (has (1) && has (10) && has (11) && has (12) && has (13) && has (15));
#if defined(SQN_DEV_TOOLS)
        CHECK (has (100));
#endif
        CHECK (ed.aboutText().contains ("github.com/markus-fischbacher/sqn") && ed.aboutText().contains ("AGPL"));
        ed.applySettingsChoice (13);
        CHECK (! ed.keyboardShown() && ! ed.appKeyboard()->isVisible());
        ed.applySettingsChoice (13);
        CHECK (ed.keyboardShown() && ed.appKeyboard()->isVisible());
        shot (ed, "app-main");
        proc.app().deviceManager = nullptr;
    }

    SQN_COVERS ("P2-6.1", "P2-6.7", "P2-6.8", "P2-6.9");
    // Computer keyboard, sustain, wheels: the keys play notes into the processor.
    {
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& keys = *ed.appKeyboard();
        keys.isDown = [] (int) { return true; };  // the machine's real key state does not exist in a test
        CHECK (runBlocks (proc, 40) < 1.0e-6f);  // nothing plays by itself
        CHECK (keys.computerKeys());
        CHECK (ed.keyPressed (juce::KeyPress ('a', juce::ModifierKeys(), 'a')));  // the editor's own key path
        pump (60);
        CHECK (runBlocks (proc, 60, 20) > 0.001f);
        CHECK (keys.state().isNoteOn (1, 60));
        keys.keyUp ('a');
        CHECK (! keys.state().isNoteOn (1, 60));
        runBlocks (proc, 800);
        CHECK (runBlocks (proc, 20) < 1.0e-4f);  // released and faded out
        // Cmd+key is a shortcut, not a note
        CHECK (! keys.handleKeyPress (juce::KeyPress ('a', juce::ModifierKeys (juce::ModifierKeys::commandModifier), 'a')));
        // octave keys move the notes
        CHECK (keys.octaveText() == ui::tr (ui::Text::app_keys_octave, { { "n", "0" } }));
        keys.keyDown ('x');
        keys.keyUp ('x');
        CHECK (keys.octave() == 1);
        CHECK (keys.octaveText() == ui::tr (ui::Text::app_keys_octave, { { "n", "+1" } }) && keys.octaveText().contains ("+1"));
        keys.keyDown ('a');
        CHECK (keys.state().isNoteOn (1, 72));
        keys.keyUp ('a');
        keys.keyDown ('y');
        keys.keyUp ('y');
        CHECK (keys.octave() == 0);
        // switching the computer keyboard off: keys are free for other things, and held notes are released
        keys.keyDown ('a');
        keys.setComputerKeys (false);
        CHECK (! keys.state().isNoteOn (1, 60) && ! keys.keyDown ('a') && ! keys.handleKeyPress (juce::KeyPress ('s', juce::ModifierKeys(), 's')));
        CHECK (ui::UserSettings::get ("app_computer_keys") == "0");
        keys.setComputerKeys (true);
        // the switch "Computertastatur": off, the keys do not play; on again
        keys.computerToggle().triggerClick();
        pumpUntil ([&] { return ! keys.computerKeys(); }, 3000);
        CHECK (! keys.computerKeys() && ! keys.computerToggle().getToggleState() && ! keys.keyDown ('a') && ! keys.state().isNoteOn (1, 60));
        keys.computerToggle().triggerClick();
        pumpUntil ([&] { return keys.computerKeys(); }, 3000);
        CHECK (keys.computerKeys() && keys.computerToggle().getToggleState() && keys.keyDown ('a'));
        keys.keyUp ('a');
        runBlocks (proc, 800);

        // a key that is no longer down (the window lost the focus before the key-up) is released by the poll
        keys.isDown = [] (int) { return true; };
        keys.keyDown ('d');
        CHECK (keys.state().isNoteOn (1, 64));
        keys.isDown = [] (int) { return false; };
        CHECK (keys.pollKeys());
        CHECK (! keys.state().isNoteOn (1, 64));
        keys.isDown = [] (int) { return true; };
        runBlocks (proc, 800);

        // space = sustain: the note rings on after the key is up, until the pedal goes up
        keys.keyDown (' ');
        keys.keyUp (' ');
        CHECK (keys.sustain());
        keys.keyDown ('a');
        runBlocks (proc, 30);
        keys.keyUp ('a');
        const float held = runBlocks (proc, 200, 150);
        CHECK (held > 0.001f);
        keys.keyDown (' ');
        keys.keyUp (' ');
        CHECK (! keys.sustain());
        runBlocks (proc, 800);
        CHECK (runBlocks (proc, 20) < 1.0e-4f);

        // the wheels send the same messages a MIDI device would
        proc.app().drainUiMidi ([] (int, int, int) {});
        keys.modSlider().setValue (64.0, juce::sendNotificationSync);
        keys.pitchSlider().setValue (4096.0, juce::sendNotificationSync);
        keys.setSustain (true);
        std::vector<std::array<int, 3>> got;
        proc.app().drainUiMidi ([&got] (int a, int b, int c) { got.push_back ({ a, b, c }); });
        CHECK (got.size() == 3);
        if (got.size() == 3)
        {
            CHECK (got[0] == (std::array<int, 3> { 0xB0, 1, 64 }));
            CHECK (got[1][0] == 0xE0 && (got[1][1] | (got[1][2] << 7)) == 4096 + 8192);
            CHECK (got[2] == (std::array<int, 3> { 0xB0, 64, 127 }));
        }
        keys.pitchSlider().onDragEnd();  // lets go: back to the middle
        CHECK (juce::exactlyEqual (keys.pitchSlider().getValue(), 0.0));
        keys.setSustain (false);
        keys.modSlider().setValue (0.0, juce::sendNotificationSync);
        runBlocks (proc, 10);
        // a mod wheel that a formula reads: the processor takes the slider's controller (SPEC 1.1.1)
        keys.modSlider().setValue (127.0, juce::sendNotificationSync);
        runBlocks (proc, 40);
        CHECK (proc.app().enabled());
        keys.modSlider().setValue (0.0, juce::sendNotificationSync);
        {
            setAmpFormula (proc, "0.1 + 0.8 * modwheel");
            CHECK (keys.keyDown ('a'));
            runBlocks (proc, 100);
            const float low = runBlocks (proc, 100);
            keys.modSlider().setValue (127.0, juce::sendNotificationSync);
            runBlocks (proc, 100);
            const float high = runBlocks (proc, 100);
            CHECKM (low > 0.001f && high > 4.0f * low, "the sound does not follow the slider: rms %.4f down, %.4f up", low, high);
            keys.modSlider().setValue (0.0, juce::sendNotificationSync);
            keys.keyUp ('a');
            runBlocks (proc, 800);
        }
        shot (ed, "app-keys-pressed");
    }

    SQN_COVERS ("P2-6.10", "P2-6.11");
    // Tempo: tap, start and stop feed the engine's beat counter.
    {
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& bar = *ed.appBar();
        for (double t : { 10.0, 10.5, 11.0, 11.5 })
            bar.tapAt (t);
        CHECK (std::fabs (proc.app().transport.bpm() - 120.0) < 0.01);
        CHECK (std::fabs (bar.tempoSlider().getValue() - 120.0) < 0.11);
        bar.tapAt (30.0);  // a pause: a new series, the tempo stays
        CHECK (std::fabs (proc.app().transport.bpm() - 120.0) < 0.01);
        bar.tempoSlider().setValue (60.0, juce::sendNotificationSync);
        CHECK (proc.app().transport.bpm() == 60.0);
        bar.tempoSlider().setValue (120.0, juce::sendNotificationSync);
        runBlocks (proc, 4);  // the tempo reaches the engine
        const double b0 = proc.app().beat.load();
        runBlocks (proc, 188);  // 188 * 256 / 48000 = 1.0027 s = about 2 beats at 120 BPM
        const double b1 = proc.app().beat.load();
        CHECK (std::fabs ((b1 - b0) - 2.0 * 188.0 * 256.0 / 48000.0 / 1.0) < 0.01);  // runs without Start: the internal counter
        CHECK (proc.app().transport.running());  // the app opens running
        CHECK (bar.startButton().getButtonText() == ui::tr (ui::Text::app_stop));
        bar.toggleTransport();  // Stop: `beat` stands still
        runBlocks (proc, 2);
        const double frozen = proc.app().beat.load();
        runBlocks (proc, 188);
        CHECK (proc.app().beat.load() == frozen);
        CHECK (bar.startButton().getButtonText() == ui::tr (ui::Text::app_start));
        bar.timerTick();
        CHECK (bar.beatText().startsWith ("Beat "));
        bar.toggleTransport();  // Start: the counter begins at 0 again and runs
        runBlocks (proc, 1);
        CHECK (proc.app().beat.load() < 0.1);
        runBlocks (proc, 188);
        CHECK (std::fabs (proc.app().beat.load() - 2.0) < 0.05);
        CHECK (bar.startButton().getButtonText() == ui::tr (ui::Text::app_stop));
    }

    SQN_COVERS ("P2-6.12", "P2-6.13", "P2-6.14");
    // MIDI learn: click a control, move a controller, it is stored globally and moves the control; removable.
    {
        ui::UserSettings::set ("midi_learn", "");
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        loadInitWithoutMacros (proc);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        auto* macro = ed.soundPanel().macro (0);
        std::vector<std::pair<juce::String, int>> mi;
        collectItems (macro->buildContextMenu(), mi);
        bool learnItem = false, clearItem = false;
        for (auto& it : mi)
        {
            learnItem = learnItem || it.second == 30;
            clearItem = clearItem || it.second == 31;
        }
        CHECK (learnItem && clearItem);
        auto cc = [&proc] (int number, int value)
        {
            juce::AudioBuffer<float> buf (2, 64);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::controllerEvent (1, number, value), 0);
            proc.processBlock (buf, midi);
            proc.serviceMidiLearn();
            proc.pollHostParams();
        };
        macro->applyContextChoice (30);
        CHECK (proc.app().learn.isLearning() && proc.app().learn.learningTarget() == "m1");
        ed.appTick();
        CHECK (ed.statusText().contains ("M1") || ed.statusText().contains ("m1"));
        cc (64, 127);  // the pedal cannot be learned: still waiting
        CHECK (proc.app().learn.isLearning());
        cc (21, 100);
        CHECK (! proc.app().learn.isLearning() && proc.app().learn.map().ccFor ("m1") == 21);
        ed.appTick();
        CHECK (ed.statusText().contains ("21"));
        CHECK (ui::UserSettings::get ("midi_learn") == "21=m1");
        cc (21, 127);
        CHECK (std::fabs (proc.session().document().macros[0].value - 1.0f) < 1.0e-4f);
        cc (21, 0);
        CHECK (std::fabs (proc.session().document().macros[0].value) < 1.0e-4f);
        cc (22, 127);  // not mapped: nothing moves
        CHECK (std::fabs (proc.session().document().macros[0].value) < 1.0e-4f);
        // the mapping is global: a new processor (a new instance, the next start of the app) has it
        {
            SqnProcessor other;
            other.setAppMode (true);
            CHECK (other.app().learn.map().ccFor ("m1") == 21);
        }
        // the master (a fixed host parameter) can be learned too
        auto* masterSetting = ed.soundPanel().setting (sqn::Setting::GlideTime);
        CHECK (masterSetting != nullptr);
        if (masterSetting != nullptr)
        {
            std::vector<std::pair<juce::String, int>> si;
            collectItems (masterSetting->buildContextMenu(), si);
            CHECK (si.size() == 2);
            masterSetting->applyContextChoice (30);
            cc (23, 64);
            CHECK (proc.app().learn.map().ccFor ("glide") == 23);
        }
        // effect controls (host parameters 81..99) can be learned too: a slider through its menu, a switch through the learn target
        {
            auto* mix = ed.effectsPanel().setting (sqn::Setting::ReverbMix);
            CHECK (mix != nullptr);
            if (mix != nullptr)
            {
                std::vector<std::pair<juce::String, int>> fi;
                collectItems (mix->buildContextMenu(), fi);
                CHECK (fi.size() == sqn::kNumMacros + 1 + 2);  // M1..M8, disconnect, then the two MIDI-learn items
                mix->applyContextChoice (30);
                CHECK (proc.app().learn.learningTarget() == "fx_reverb_mix");
                cc (24, 127);
                CHECK (proc.app().learn.map().ccFor ("fx_reverb_mix") == 24);
                cc (24, 127);
                CHECK (std::fabs (proc.session().document().setting (sqn::Setting::ReverbMix) - 1.0) < 1.0e-3);
                CHECK (proc.getTailLengthSeconds() == 0.0);  // the effect itself is still off
            }
            // 7.18: the delay cut-offs move by MIDI learn: 0 is the start of the range, 127 its end, the middle the geometric middle
            SQN_COVERS ("P2-7.18");
            for (const auto& [id, setting, number, lo, hi] : { std::tuple { "fx_delay_lowcut", sqn::Setting::DelayLowCut, 26, 20.0, 1000.0 },
                                                             std::tuple { "fx_delay_highcut", sqn::Setting::DelayHighCut, 27, 1000.0, 20000.0 } })
            {
                proc.app().learn.startLearn (id);
                cc (number, 64);
                cc (number, 64);
                const double mid = proc.session().document().setting (setting);
                CHECKM (std::abs (mid / std::sqrt (lo * hi) - 1.0) < 0.03, "%s at 64: %.1f Hz", id, mid);
                cc (number, 0);
                CHECKM (std::abs (proc.session().document().setting (setting) - lo) < 0.01, "%s at 0: %.3f Hz", id, proc.session().document().setting (setting));
                cc (number, 127);
                CHECKM (std::abs (proc.session().document().setting (setting) - hi) < 0.1, "%s at 127: %.3f Hz", id, proc.session().document().setting (setting));
                proc.app().learn.map().clearParam (id);
            }
            SQN_COVERS ("P2-6.12", "P2-6.13", "P2-6.14");
            proc.app().learn.startLearn ("fx_reverb_on");
            cc (25, 100);
            cc (25, 127);
            CHECK (proc.app().learn.map().ccFor ("fx_reverb_on") == 25 && proc.session().document().setting (sqn::Setting::ReverbOn) == 1.0);
            CHECK (proc.getTailLengthSeconds() > 2.0);
            ed.showTab (4);  // the new tab is fine in the app too
            ed.refreshNow();
            CHECK (ed.effectsPanel().isShowing() || ed.effectsPanel().getWidth() > 0);
            ed.showTab (0);
            proc.app().learn.map().clearParam ("fx_reverb_mix");
            proc.app().learn.map().clearParam ("fx_reverb_on");
            proc.storeMidiLearnMap();
        }
        macro->applyContextChoice (31);
        CHECK (proc.app().learn.map().ccFor ("m1") == -1 && ui::UserSettings::get ("midi_learn") == "23=glide");
        const float m1 = proc.session().document().macros[0].value;
        cc (21, m1 > 0.5f ? 0 : 127);  // the old controller moves the macro no more
        CHECK (juce::exactlyEqual (proc.session().document().macros[0].value, m1));
        // Esc cancels a running learn
        macro->applyContextChoice (30);
        ed.appTick();
        CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && ! proc.app().learn.isLearning());
        CHECK (ed.statusText() == ui::tr (ui::Text::app_learn_cancelled));
        ed.applySettingsChoice (14);
        CHECK (proc.app().learn.map().size() == 0 && ui::UserSettings::get ("midi_learn") == "");
        const double glide = proc.session().document().setting (sqn::Setting::GlideTime);
        cc (23, 127);
        CHECK (juce::exactlyEqual (proc.session().document().setting (sqn::Setting::GlideTime), glide));
    }

    SQN_COVERS ("P2-6.15", "P2-6.16", "P2-6.17");
    // Recording: the app bar writes a 24 bit WAV with sound into the chosen folder, the file name is reported after the stop.
    {
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& bar = *ed.appBar();
        auto& keys = *ed.appKeyboard();
        keys.isDown = [] (int) { return true; };
        bar.toggleRecording();
        CHECK (bar.recording());
        CHECK (bar.recordButton().getButtonText() == ui::tr (ui::Text::app_record_stop));
        keys.keyDown ('g');
        runBlocks (proc, 190);  // about one second
        bar.timerTick();
        CHECK (bar.timeText() == "00:00" || bar.timeText() == "00:01");
        keys.keyUp ('g');
        bar.toggleRecording();
        CHECK (! bar.recording());
        const auto file = bar.lastRecording();
        CHECK (file.existsAsFile() && file.getParentDirectory() == tmpDir.getChildFile ("rec") && file.hasFileExtension ("wav"));
        CHECK (ed.statusText().contains (file.getFileName()));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (file.createInputStream().release(), true));
        CHECK (reader != nullptr);
        if (reader != nullptr)
        {
            CHECK (reader->bitsPerSample == 24 && reader->numChannels == 2 && juce::exactlyEqual (reader->sampleRate, 48000.0));
            CHECK (reader->lengthInSamples >= 47000 && reader->lengthInSamples <= 49000 + 256);
            juce::AudioBuffer<float> data (2, static_cast<int> (reader->lengthInSamples));
            reader->read (&data, 0, data.getNumSamples(), 0, true, true);
            CHECK (data.getMagnitude (0, 0, data.getNumSamples()) > 0.01f);
            CHECK (data.getMagnitude (0, 0, data.getNumSamples()) <= 1.0f);
        }
        // the name: "SQN <date> <time>.wav" (the second one of the same second gets a number)
        const std::regex recordingName (R"(SQN \d{4}-\d\d-\d\d \d\d-\d\d-\d\d( \d+)?\.wav)");
        CHECKM (std::regex_match (file.getFileName().toStdString(), recordingName), "file name '%s'", file.getFileName().toRawUTF8());
        // the folder without a choice of the person: Sine Qua Non in the music folder. Only read, nothing is written there.
        ui::UserSettings::set ("record_folder", "");
        CHECK (bar.recordFolder() == juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("Sine Qua Non"));
        ui::UserSettings::set ("record_folder", tmpDir.getChildFile ("rec").getFullPathName());
        // another folder, chosen through the gear menu (the folder dialog is replaced: it "returns" a folder of this test)
        {
            const auto chosen = tmpDir.getChildFile ("chosen");
            juce::File offered;
            const auto realPicker = bar.pickFolder;
            CHECK (realPicker != nullptr);
            bar.pickFolder = [&] (const juce::File& current, std::function<void (const juce::File&)> done)
            {
                offered = current;
                done (chosen);
            };
            const auto menu = ed.buildSettingsMenu();
            std::vector<std::pair<juce::String, int>> items;
            collectItems (menu, items);
            int folderItem = 0;
            for (auto& it : items)
                if (it.first == ui::tr (ui::Text::app_menu_record_folder))
                    folderItem = it.second;
            CHECK (folderItem == 11);
            ed.applySettingsChoice (folderItem);
            CHECK (offered == tmpDir.getChildFile ("rec"));  // the dialog starts in the current folder
            CHECK (ui::UserSettings::get ("record_folder") == chosen.getFullPathName() && bar.recordFolder() == chosen);
            CHECK (ed.statusText() == ui::tr (ui::Text::app_status_folder_set, { { "folder", chosen.getFullPathName() } }));
            bar.toggleRecording();
            runBlocks (proc, 4);
            bar.toggleRecording();
            CHECKM (bar.lastRecording().existsAsFile() && bar.lastRecording().getParentDirectory() == chosen, "recorded to '%s'", bar.lastRecording().getFullPathName().toRawUTF8());
            // a cancelled dialog changes nothing
            bar.pickFolder = [] (const juce::File&, std::function<void (const juce::File&)> done) { done ({}); };
            ed.applySettingsChoice (folderItem);
            CHECK (bar.recordFolder() == chosen);
            // the same from the settings overlay: its button changes the folder, and the overlay shows the new one
            const auto second = tmpDir.getChildFile ("second");
            bar.pickFolder = [&] (const juce::File&, std::function<void (const juce::File&)> done) { done (second); };
            ed.openAudioSettings();
            CHECK (ed.audioSettings() != nullptr && ed.audioSettings()->folderShown() == chosen.getFullPathName());
            if (ed.audioSettings() != nullptr)
            {
                ed.audioSettings()->chooseButton().onClick();
                CHECK (bar.recordFolder() == second);
                CHECKM (ed.audioSettings()->folderShown() == second.getFullPathName(), "the overlay still shows '%s'", ed.audioSettings()->folderShown().toRawUTF8());
            }
            ed.closeAudioSettings();
            bar.pickFolder = realPicker;
            ui::UserSettings::set ("record_folder", tmpDir.getChildFile ("rec").getFullPathName());
        }
        // a second recording gets its own file
        bar.toggleRecording();
        runBlocks (proc, 4);
        bar.toggleRecording();
        CHECK (bar.lastRecording() != file && bar.lastRecording().existsAsFile());
        // a sample-rate change from the device ends a running recording and says so
        bar.toggleRecording();
        runBlocks (proc, 4);
        proc.prepareToPlay (44100.0, 256);
        bar.timerTick();
        CHECK (! bar.recording());
        CHECK (ed.statusText() == ui::tr (ui::Text::app_status_recording_rate, { { "file", bar.lastRecording().getFileName() } }));
        proc.prepareToPlay (48000.0, 256);
        // closing the window with a recording running finishes the file
        bar.toggleRecording();
        runBlocks (proc, 4);
        const auto last = bar.lastRecording();
        base.reset();
        CHECK (! proc.app().recorder.isRecording() && last.getSize() > 44);
    }
    ui::UserSettings::set ("midi_learn", "");
    ui::UserSettings::set ("record_folder", "");
}

// ======================================================================================================================================
// Package 2 of docs/PLAN-testautomatik.md: rows that used to be hand-only because they needed "a person at the mouse and the keyboard".
// Everything here runs in-process: real key and mouse events go through the same functions JUCE's window peer calls.
// ======================================================================================================================================
juce::MouseEvent makeMouseEvent (juce::Component& c, juce::Point<float> pos, bool leftButton)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), pos, leftButton ? juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier) : juce::ModifierKeys(), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, pos, now, 1, false);
}

void collectNoWheel (juce::Component& c, std::vector<ui::NoWheelComboBox*>& out)
{
    if (auto* n = dynamic_cast<ui::NoWheelComboBox*> (&c))
        out.push_back (n);
    for (auto* k : c.getChildren())
        collectNoWheel (*k, out);
}

void loadFactoryPreset (SqnProcessor& proc, const char* id)
{
    for (const auto& p : sqn::builtinPresets())
        if (std::string (p.id) == id)
            CHECK (proc.execute (sqn::makeSetPatch (p.doc)).ok);
}

// 1.3: theme and glow survive closing and opening the window (and a restart: the global state is read from the settings again).
void persistenceTests()
{
    SQN_COVERS ("P2-1.3");
    const char* const ids[] = { "neon-cyber", "industrial", "oszilloskop" };
    for (int t = 0; t < 3; ++t)
        for (int g = 0; g < 3; ++g)
        {
            SqnProcessor proc;
            proc.prepareToPlay (48000.0, 256);
            {
                std::unique_ptr<juce::AudioProcessorEditor> first (openEditor (proc));
                auto& ed = static_cast<SqnEditor&> (*first);
                ed.applyThemeChoice (1000 + t);
                ed.applyThemeChoice (2000 + g);
            }  // the window is closed
            ui::glowSetting() = (g + 1) % 3;  // what a fresh process would not have: the in-memory value is gone, only settings.xml is left
            SqnProcessor proc2;                // "Live neu starten": a new instance and a new editor
            proc2.prepareToPlay (48000.0, 256);
            std::unique_ptr<juce::AudioProcessorEditor> second (openEditor (proc2));
            auto& ed = static_cast<SqnEditor&> (*second);
            auto& tm = ed.themeManager();
            CHECKM (tm.activeKey() == ids[t] && ui::theme().id == ids[t], "theme %d glow %d: theme after reopening is '%s'", t, g, tm.activeKey().c_str());
            CHECKM (tm.glow() == g && ui::glowSetting() == g, "theme %d glow %d: glow after reopening is %d", t, g, tm.glow());
            CHECK (ui::UserSettings::get ("theme") == ids[t] && ui::UserSettings::get ("glow") == juce::String (g));
            int tickedTheme = -1, tickedGlow = -1;
            const auto menu = ed.buildThemeMenu();
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            {
                if (it.getItem().isTicked && it.getItem().itemID >= 1000 && it.getItem().itemID < 2000)
                    tickedTheme = it.getItem().itemID - 1000;
                if (it.getItem().subMenu != nullptr)
                    for (juce::PopupMenu::MenuItemIterator sub (*it.getItem().subMenu); sub.next();)
                    {
                        if (sub.getItem().isTicked && sub.getItem().itemID >= 1000 && sub.getItem().itemID < 2000)
                            tickedTheme = sub.getItem().itemID - 1000;
                        if (sub.getItem().isTicked && sub.getItem().itemID >= 2000 && sub.getItem().itemID <= 2002)
                            tickedGlow = sub.getItem().itemID - 2000;
                    }
            }
            CHECKM (tickedTheme == t && tickedGlow == g, "theme %d glow %d: menu ticks theme %d and glow %d", t, g, tickedTheme, tickedGlow);
            CHECK (ui::glowStrength() == ui::theme().glowStrength * (g == 0 ? 0.0f : g == 1 ? 0.5f : 1.0f));
        }
    ui::UserSettings::set ("theme", "neon-cyber");
    ui::UserSettings::set ("glow", "2");
    SQN_COVERS_END ();
}

// 5.1, 5.2: the wheel over a selection box scrolls the window and changes nothing; clicking and choosing still works.
void comboTests()
{
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    loadFactoryPreset (proc, "arp");  // five slots: more than one screen at 800x500
    ed.setSize (800, 500);
    ed.showTab (0);
    ed.refreshNow();
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (50);
    auto& sv = ed.slotViewport();
    std::vector<ui::NoWheelComboBox*> boxes;
    collectNoWheel (ed, boxes);
    juce::Component content;  // control: an ordinary combo box does change on the wheel (so "does not change" below means something)
    juce::ComboBox plain;
    plain.addItem ("a", 1);
    plain.addItem ("b", 2);
    plain.addItem ("c", 3);
    plain.setSelectedId (2, juce::dontSendNotification);
    plain.setScrollWheelEnabled (true);  // this JUCE version has it off by default; the boxes below get it on, so only their own override can stop the wheel
    for (auto* b : boxes)
        b->setScrollWheelEnabled (true);
    content.addAndMakeVisible (plain);
    plain.setBounds (0, 0, 100, 24);
    juce::MouseWheelDetails wheel;
    wheel.deltaY = -0.5f;
    wheel.isReversed = false;
    wheel.isSmooth = false;
    wheel.isInertial = false;

    SQN_COVERS ("P2-5.1");
    plain.mouseWheelMove (makeMouseEvent (plain, { 10, 10 }), wheel);
    CHECK (plain.getSelectedId() != 2);
    CHECKM (boxes.size() >= 10, "%d selection boxes found", static_cast<int> (boxes.size()));
    CHECK (sv.getMaximumVisibleHeight() < sv.getViewedComponent()->getHeight());  // there is something to scroll
    const std::string before = proc.session().save();
    int visibleBoxes = 0, changed = 0, scrolled = 0, inList = 0;
    for (auto* b : boxes)
    {
        if (! b->isShowing())
            continue;
        ++visibleBoxes;
        const bool inSlotList = sv.getViewedComponent()->isParentOf (b);
        inList += inSlotList;
        sv.setViewPosition (0, 0);
        const int sel = b->getSelectedId();
        const int y0 = sv.getViewPositionY();
        b->mouseWheelMove (makeMouseEvent (*b, { 10, 6 }), wheel);
        changed += b->getSelectedId() != sel;
        scrolled += inSlotList && sv.getViewPositionY() > y0;
    }
    CHECKM (visibleBoxes >= 3 && changed == 0, "%d visible boxes, %d changed their selection on the wheel", visibleBoxes, changed);
    CHECKM (inList >= 3 && scrolled == inList, "the wheel scrolled the slot list over %d of %d boxes in it", scrolled, inList);
    CHECK (proc.session().save() == before);  // the patch did not change
    sv.setViewPosition (0, 0);

    SQN_COVERS ("P2-5.2");
    // Click: the list opens with the entries; choosing one changes the patch (one undo step) and the box shows it.
    ui::NoWheelComboBox* role = nullptr;
    for (auto* b : boxes)
        if (b->isShowing() && b->getNumItems() >= 5)
        {
            role = b;
            break;
        }
    CHECK (role != nullptr);
    if (role != nullptr)
    {
        const int depth = static_cast<int> (proc.session().undoDepth());
        const int cur = role->getSelectedId();
        int other = -1;
        for (int i = 0; i < role->getNumItems(); ++i)
            if (role->getItemId (i) != cur && role->getItemText (i).isNotEmpty())
            {
                other = role->getItemId (i);
                break;
            }
        role->showPopup();
        CHECK (role->isPopupActive());  // (a test process is not the foreground application: the system closes the list soon after)
        juce::PopupMenu::dismissAllActiveMenus();
        pumpUntil ([role] { return ! role->isPopupActive(); }, 3000);  // slow CI runners need more than one short wait
        CHECK (! role->isPopupActive());
        CHECK (other > 0);
        role->setSelectedId (other, juce::sendNotificationSync);  // what the popup does when a row is chosen
        ed.refreshNow();
        CHECK (role->getSelectedId() == other);
        CHECK (proc.session().save() != before && static_cast<int> (proc.session().undoDepth()) == depth + 1);
        ed.undo();
        ed.refreshNow();
        CHECK (proc.session().save() == before && role->getSelectedId() == cur);
    }
    SQN_COVERS_END ();
    ed.removeFromDesktop();
}

// Nothing of the about dialog is cut off: the card is inside the window, every part inside the card, every line fits.
void aboutCheckNothingCut (SqnEditor& ed, const juce::String& what)
{
    auto& a = *ed.aboutPanel();
    const auto card = a.cardBounds();
    CHECKM (ed.getLocalBounds().contains (card), "%s: card outside the window", what.toRawUTF8());
    for (juce::Component* c : std::initializer_list<juce::Component*> { &a.nameLabel(), &a.subtitleLabel(), &a.versionLabel(), &a.textView(), &a.closeButton() })
        CHECKM (c->isVisible() && ! c->getBounds().isEmpty() && card.contains (c->getBounds()), "%s: a part outside the card", what.toRawUTF8());
    CHECKM (a.iconImage().isValid() && card.contains (a.iconBounds()) && a.iconBounds().getWidth() >= 64, "%s: icon", what.toRawUTF8());
    // the last character is inside the box (getTextHeight never is less than the box, so it says nothing)
    const auto last = a.textView().getCaretRectangleForCharIndex (a.textView().getText().length());
    CHECKM (last.getBottom() <= a.textView().getHeight() && a.textView().getHeight() - last.getBottom() < 40, "%s: text ends at %d of %d", what.toRawUTF8(), last.getBottom(), a.textView().getHeight());
    for (juce::Label* l : { &a.nameLabel(), &a.subtitleLabel(), &a.versionLabel() })
        CHECKM (juce::GlyphArrangement::getStringWidth (l->getFont(), l->getText()) <= static_cast<float> (l->getWidth() - 8), "%s: \"%s\" is cut", what.toRawUTF8(), l->getText().toRawUTF8());
    mcpCheckNothingCut (a, what.toRawUTF8());
}

// The plug-in has the same "about" entry as the app: icon, name, version, rights, licences, source, privacy and trademarks,
// in a dialog inside the editor. Esc closes it.
void pluginAboutTests()
{
    ui::setLangEnvIgnoredForTests (true);
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    const juce::KeyPress esc (juce::KeyPress::escapeKey);
    for (int lang = 1; lang <= 2; ++lang)
    {
        ed.applySettingsChoice (lang);
        const auto menu = ed.buildSettingsMenu();
        bool hasAbout = false;
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            hasAbout = hasAbout || (it.getItem().itemID == 15 && it.getItem().text == ui::tr (ui::Text::app_menu_about));
        CHECK (hasAbout);
        const auto t = SqnEditor::aboutText();
        CHECK (t.contains ("Version ") && t.contains ("https://github.com/markus-fischbacher/sqn") && t.contains ("AGPL-3.0"));
        CHECK (t.contains ("JUCE") && t.contains ("VST3") && t.contains ("THIRD_PARTY_LICENSES.md") && t.contains ("Open Font License"));
        CHECK (t.contains (juce::String::fromUTF8 ("\xc2\xa9 2026 Klirrwerk\n")));
        CHECK (t.contains (lang == 1 ? "nur auf diesem Rechner" : "only on this computer"));
        CHECK (t.contains ("Steinberg Media Technologies GmbH"));
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
            for (const auto& [w, h] : { std::pair { 800, 500 }, std::pair { 960, 600 } })
            {
                ed.themeManager().select (theme);
                ed.setSize (w, h);
                CHECK (ed.aboutPanel() == nullptr);
                ed.applySettingsChoice (15);
                CHECK (ed.aboutPanel() != nullptr);
                if (ed.aboutPanel() == nullptr)
                    continue;
                auto& a = *ed.aboutPanel();
                const auto what = juce::String (theme) + (lang == 1 ? " de " : " en ") + juce::String (w) + "x" + juce::String (h);
                CHECK (a.getBounds() == ed.getLocalBounds() && a.nameLabel().getText() == "Sine Qua Non");
                CHECK (a.subtitleLabel().getText() == ui::tr (ui::Text::header_subtitle));
                CHECK (a.versionLabel().getText() == SqnEditor::aboutVersion() && a.versionLabel().getText().contains (JucePlugin_VersionString));
                CHECK (a.textView().getText() == ui::tr (ui::Text::app_about_text) && a.textView().isReadOnly());
                aboutCheckNothingCut (ed, what);
                if (juce::String (theme) != "oszilloskop")
                    shot (ed, (juce::String ("about-") + theme + (lang == 1 ? "-de-" : "-en-") + juce::String (w) + "x" + juce::String (h)).toRawUTF8());
                CHECK (ed.keyPressed (esc) && ed.aboutPanel() == nullptr);
            }
    }
    ed.themeManager().select ("neon-cyber");

    // The keys, with a window: the close button has the focus at once, Tab stays in the dialog, Esc closes from both parts.
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (100);
    auto* peer = ed.getPeer();
    CHECK (peer != nullptr);
    if (peer != nullptr)
        for (const bool fromText : { false, true })
        {
            ed.applySettingsChoice (15);
            pump (50);
            auto& a = *ed.aboutPanel();
            CHECKM (juce::Component::getCurrentlyFocusedComponent() == &a.closeButton(), "the close button has the focus");
            if (! fromText)
                shot (ed, "about-focus-close");
            else
            {
                CHECK (peer->handleKeyPress (juce::KeyPress (juce::KeyPress::tabKey)));
                pump (50);
                CHECK (juce::Component::getCurrentlyFocusedComponent() == &a.textView());
                shot (ed, "about-focus-text");
            }
            CHECK (peer->handleKeyPress (esc));
            pump (50);
            CHECK (ed.aboutPanel() == nullptr);
        }
    ed.applySettingsChoice (15);
    ed.aboutPanel()->closeButton().triggerClick();
    pumpUntil ([&] { return ed.aboutPanel() == nullptr; }, 2000);
    CHECK (ed.aboutPanel() == nullptr);
    ed.removeFromDesktop();
    ed.applySettingsChoice (15);  // left open: closing the plug-in window takes it along
    base.reset();
    pump (50);
    ui::UserSettings::set ("language", "de");
}

// The short tour (docs/PLAN.md "Die erste Minute") and the help page in the browser.
void tourTests()
{
    const juce::KeyPress esc (juce::KeyPress::escapeKey);
    const auto settle = [] { pump (60); };
    ui::UserSettings::set ("tour_seen", {});
    SqnEditor::autoTour = true;
    // It starts by itself once: not while off screen, not over the start choice.
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());  // a new instance: with the start choice
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.tourTick (false);
        CHECK (ed.tourCard() == nullptr && ui::UserSettings::get ("tour_seen").isEmpty());
        CHECK (ed.templatePicker() != nullptr);
        ed.tourTick (true);
        CHECK (ed.tourCard() == nullptr);
        proc.startChoiceDone();
        ed.closeTemplatePicker();
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        ed.tourTick (true);
        CHECK (ed.tourCard() != nullptr && ed.tourCard()->isVisible() && ui::UserSettings::get ("tour_seen") == "1");
        CHECK (juce::Component::getCurrentlyFocusedComponent() == focused);  // it takes no focus
        CHECK (ed.tourCard() != nullptr && ! ed.tourCard()->nextButton().getMouseClickGrabsKeyboardFocus());
        // Esc ends it, and it does not come back.
        CHECK (ed.keyPressed (esc) && ed.tourCard() == nullptr && ! ed.tourFrame().isVisible());
        ed.tourTick (true);
        CHECK (ed.tourCard() == nullptr);
    }
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        proc.startChoiceDone();
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.tourTick (true);
        CHECK (ed.tourCard() == nullptr);  // seen
        std::vector<std::pair<juce::String, int>> items;
        collectItems (ed.buildSettingsMenu(), items);
        CHECK (std::any_of (items.begin(), items.end(), [] (const auto& e) { return e.second == SqnEditor::kTourMenuId; }));

        // Every step, both views, both sizes (ctest runs this once per language): inside the window, nothing cut, the card beside what it points at.
        for (const auto view : { SqnEditor::View::Simple, SqnEditor::View::Expert })
            for (const auto size : { juce::Point<int> (960, 600), juce::Point<int> (800, 500) })
            {
                ed.setView (view);
                ed.setSize (size.x, size.y);
                ed.applySettingsChoice (SqnEditor::kTourMenuId);
                for (int step = 0; step < ui::TourCard::kSteps; ++step)
                {
                    const auto what = juce::String (view == SqnEditor::View::Simple ? "simple " : "expert ")
                                      + juce::String (size.x) + " step " + juce::String (step + 1);
                    settle();
                    auto* card = ed.tourCard();
                    CHECKM (card != nullptr && card->step() == step && card->isVisible(), "%s", what.toRawUTF8());
                    if (card == nullptr)
                        break;
                    CHECKM (ed.getLocalBounds().contains (card->getBounds()), "%s: card %s", what.toRawUTF8(), card->getBounds().toString().toRawUTF8());
                    CHECKM (ed.tourFrame().isVisible() && ! ed.tourFrame().getBounds().isEmpty(), "%s: no frame", what.toRawUTF8());
                    CHECKM (! card->getBounds().intersects (ed.tourFrame().getBounds()), "%s: card covers its target", what.toRawUTF8());
                    CHECKM (card->getHeight() == card->heightFor (card->getWidth()), "%s: card squeezed", what.toRawUTF8());
                    juce::StringArray problems;
                    checkLayout (*card, problems, what);
                    reportProblems (problems, what);
                    CHECK (card->getTitle() == ui::tr (ui::Text::tour_menu) && card->getDescription() == card->announcement());
                    CHECK (card->getAccessibilityHandler() == nullptr || card->getAccessibilityHandler()->getRole() == juce::AccessibilityRole::group);
                    card->nextButton().onClick();
                }
                pumpUntil ([&] { return ed.tourCard() == nullptr; }, 2000);
                CHECK (ed.tourCard() == nullptr && ! ed.tourFrame().isVisible());
            }
        ed.setView (SqnEditor::View::Simple);
        ed.setSize (960, 600);

        // Not modal: the rest is still there to click, and a dialog over it hides it until it is closed.
        ed.startTour (true);
        auto* card = ed.tourCard();
        CHECK (card != nullptr);
        if (card != nullptr)
        {
            ed.setVisible (true);  // no window: only so that it can be asked what lies where
            auto* under = ed.getComponentAt (ed.masterForTest().getBounds().getCentre());
            CHECK (under != nullptr && (under == &ed.masterForTest() || ed.masterForTest().isParentOf (under)));
            CHECK (card->getExplicitFocusOrder() == 1 && card->nextButton().getWantsKeyboardFocus() && card->skipButton().getWantsKeyboardFocus());
            ed.openPresets();
            ed.tourTick (true);
            CHECK (! card->isVisible() && ! ed.tourFrame().isVisible());
            ed.closePresets();
            ed.tourTick (true);
            CHECK (card->isVisible() && ed.tourFrame().isVisible());
            card->skipButton().onClick();
            pumpUntil ([&] { return ed.tourCard() == nullptr; }, 2000);
            CHECK (ed.tourCard() == nullptr);
        }

        // The help in the browser: only on the click, a local file that loads nothing, opened at the page that is shown.
        std::vector<juce::File> opened;
        ed.openExternally = [&] (const juce::File& f) { opened.push_back (f); return true; };
        {
            CHECK (ed.showHelpPage ("reference/clamp.md"));
            CHECK (opened.empty());
            auto* help = ed.helpPanel();
            CHECK (help != nullptr && help->browserButtonForTest().isVisible());
            if (help == nullptr)
                return;
            help->browserButtonForTest().onClick();
            CHECK (opened.size() == 1 && opened[0].isAChildOf (ui::UserSettings::folder()) && opened[0].getFileExtension() == ".html");
            if (opened.size() == 1)
            {
                const auto html = opened[0].loadFileAsString();
                CHECK (html.contains ("location.replace('#reference-clamp')") && html.contains ("<section id=\"reference-clamp\">"));
                CHECK (html.contains (ui::lang() == sqn::Lang::De ? "<section id=\"guide-erste-schritte\">" : "<section id=\"guide-first-steps\">"));
                CHECK (html.contains ("default-src 'none'") && ! html.contains ("href=\"http") && ! html.contains ("src="));
                // every link leads to a section of the file
                for (int at = html.indexOf ("href=\"#"); at >= 0; at = html.indexOf (at + 1, "href=\"#"))
                {
                    const auto id = html.substring (at + 7, html.indexOfChar (at + 7, '"'));
                    CHECKM (html.contains ("<section id=\"" + id + "\">"), "dead link #%s", id.toRawUTF8());
                }
            }
            ed.openExternally = [] (const juce::File&) { return false; };
            help->browserButtonForTest().onClick();
            CHECK (ed.helpPanel() == nullptr && ed.statusText() == ui::tr (ui::Text::help_browser_failed));
            ed.openExternally = [&] (const juce::File& f) { opened.push_back (f); return true; };
        }
    }
    ui::UserSettings::set ("view", {});  // the tests after this one start from the default view again
    SqnEditor::autoTour = false;
}

// 6.18, 6.19: the about text and the language switch in the standalone app.
void aboutAndLanguageTests()
{
    ui::setLangEnvIgnoredForTests (true);
    ui::UserSettings::set ("language", "de");
    SqnProcessor proc;
    proc.setAppMode (true);
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.applySettingsChoice (1);

    SQN_COVERS ("P2-6.18");
    {
        const auto menu = ed.buildSettingsMenu();
        bool hasAbout = false;
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            hasAbout = hasAbout || (it.getItem().itemID == 15 && it.getItem().text == ui::tr (ui::Text::app_menu_about));
        CHECK (hasAbout);
        for (int lang = 1; lang <= 2; ++lang)
        {
            ed.applySettingsChoice (lang);
            const auto t = SqnEditor::aboutText();
            CHECK (t.contains ("Sine Qua Non"));
            CHECK (t.containsIgnoreCase (lang == 1 ? "Formel-Synthesizer" : "formula synthesizer"));
            CHECK (t.contains ("Version ") && t.containsIgnoreCase ("commit "));
            CHECK (! t.contains ("{") && ! t.contains ("}"));
            CHECK (t.contains ("Version " JucePlugin_VersionString));  // the one of cmake/SqnVersion.cmake
            // a version number like 1.2.3 and a commit that is a short hash (or "unknown" outside a git checkout)
            const auto afterVersion = t.fromFirstOccurrenceOf ("Version ", false, false).upToFirstOccurrenceOf (" ", false, false);
            CHECKM (afterVersion.containsOnly ("0123456789.") && afterVersion.contains ("."), "version '%s'", afterVersion.toRawUTF8());
            const auto commit = t.fromFirstOccurrenceOf ("ommit ", false, false).upToFirstOccurrenceOf (")", false, false);
            CHECKM (commit == "unknown" || (commit.length() >= 7 && commit.containsOnly ("0123456789abcdef")), "commit '%s'", commit.toRawUTF8());
            CHECK (t.contains ("https://github.com/markus-fischbacher/sqn"));
            CHECK (t.contains ("AGPL-3.0"));
        }
    }

    SQN_COVERS ("P2-6.19");
    {
        auto* bar = ed.appBar();
        auto* keys = ed.appKeyboard();
        CHECK (bar != nullptr && keys != nullptr);
        if (bar != nullptr && keys != nullptr)
        {
            struct Snap
            {
                juce::String tap, audio, sustain, computer, menuFirst, menuAudio, preset;
            };
            auto snap = [&]
            {
                Snap s;
                s.tap = bar->tapButton().getButtonText();
                s.audio = bar->audioButton().getButtonText();
                s.sustain = keys->sustainButton().getButtonText();
                s.computer = keys->computerToggle().getButtonText();
                const auto menu = ed.buildSettingsMenu();
                for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                {
                    if (it.getItem().itemID == 10)
                        s.menuAudio = it.getItem().text;
                    if (it.getItem().itemID == 1)
                        s.menuFirst = it.getItem().text;
                }
                return s;
            };
            ed.applySettingsChoice (1);
            const auto de = snap();
            ed.applySettingsChoice (2);
            const auto en = snap();
            CHECK (en.tap == ui::tr (ui::Text::app_tap) && en.sustain == ui::tr (ui::Text::app_keys_sustain) && en.computer == ui::tr (ui::Text::app_keys_computer));
            CHECK (en.menuAudio == ui::tr (ui::Text::app_menu_audio) && en.menuFirst == ui::tr (ui::Text::settings_language_de));
            CHECKM (en.tap != de.tap || en.sustain != de.sustain || en.computer != de.computer, "the bar and the keyboard have different texts in both languages");
            CHECK (en.sustain != de.sustain && en.computer != de.computer && en.menuAudio != de.menuAudio);
            CHECK (en.tap.isNotEmpty() && en.sustain.isNotEmpty());
            ed.openAudioSettings();
            if (auto* panel = ed.audioSettings())
            {
                CHECK (panel->closeButton().getButtonText() == ui::tr (ui::Text::app_settings_close));
                ed.applySettingsChoice (1);  // the open panel follows at once
                CHECK (panel->closeButton().getButtonText() == ui::tr (ui::Text::app_settings_close) && sqn::Lang::De == ui::lang());
                ed.closeAudioSettings();
            }
            // the file dialogs read their title when they open: it is the language of that moment
            ed.applySettingsChoice (2);
            CHECK (ui::tr (ui::Text::file_load_title) != juce::String());
            ed.applySettingsChoice (1);
            const auto deDialog = ui::tr (ui::Text::file_load_title);
            ed.applySettingsChoice (2);
            CHECK (ui::tr (ui::Text::file_load_title) != deDialog);
            // the start choice is a dialog of its own: opened again, it is in the new language
            juce::String keep[2], first[2];
            for (int l = 0; l < 2; ++l)
            {
                ed.applySettingsChoice (l + 1);
                ed.applyPresetChoice (SqnEditor::kTemplatesMenuId);
                CHECK (ed.templatePicker() != nullptr);
                if (auto* p = ed.templatePicker())
                {
                    keep[l] = p->keepButton().getButtonText();
                    CHECK (keep[l] == ui::tr (ui::Text::template_keep));
                    for (int i = 0; i < p->choiceCount(); ++i)
                        first[l] << p->choiceButton (i)->getTooltip();
                }
                ed.closeTemplatePicker();
            }
            CHECK (keep[0] != keep[1] && first[0] != first[1]);
        }
    }
    SQN_COVERS_END ();
    ed.applySettingsChoice (3);
    ui::UserSettings::set ("language", "system");
    ui::setLangEnvIgnoredForTests (false);
}

// 6.6, 6.24: the keyboard focus decides who gets a key. The keys go through the window peer, like the operating system delivers them.
void keyFocusTests()
{
    SqnProcessor proc;
    proc.setAppMode (true);
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    setAmpFormula (proc, "1");
    ed.setSize (960, 600);
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (100);
    auto* peer = ed.getPeer();
    CHECK (peer != nullptr);
    if (peer == nullptr)
        return;
    auto& keys = *ed.appKeyboard();
    keys.isDown = [] (int) { return true; };
    auto& field = ed.slotList().row (0)->formulaField();
    const auto formulaBefore = field.getText();
    const juce::KeyPress a ('a', juce::ModifierKeys(), 'a'), esc (juce::KeyPress::escapeKey);

    SQN_COVERS ("P2-6.6");
    field.grabKeyboardFocus();
    pump (50);
    const bool focused = juce::Component::getCurrentlyFocusedComponent() == &field;
    CHECKM (focused, "the formula field has the keyboard focus in the test window");
    if (focused)
    {
        for (const char c : { 'a', 's', 'd' })
            CHECK (peer->handleKeyPress (juce::KeyPress (c, juce::ModifierKeys(), c)));  // the field takes the key
        CHECK (field.getText() == "asd" + formulaBefore || field.getText().contains ("asd"));  // letters appear
        for (int n = 55; n < 75; ++n)
            CHECK (! keys.state().isNoteOn (1, n));
        pump (50);
        CHECK (runBlocks (proc, 40, 10) < 1.0e-4f);  // and nothing sounds
        // a click on the background takes the focus away; the keys play again
        ed.grabKeyboardFocus();
        pump (50);
        CHECK (juce::Component::getCurrentlyFocusedComponent() == &ed);
        CHECK (peer->handleKeyPress (a));
        CHECK (keys.state().isNoteOn (1, 60));
        pump (60);
        CHECK (runBlocks (proc, 60, 20) > 0.001f);
        keys.keyUp ('a');
        peer->handleKeyUpOrDown (false);
        ed.panicButtonForTest().onClick();
        pump (60);
        runBlocks (proc, 60);
    }

    SQN_COVERS ("P2-6.24");
    field.grabKeyboardFocus();
    pump (50);
    if (juce::Component::getCurrentlyFocusedComponent() == &field)
    {
        CHECK (keys.keyDown ('a') && keys.state().isNoteOn (1, 60));
        keys.setSustain (true);
        pump (60);
        CHECK (runBlocks (proc, 60, 20) > 0.001f);
        peer->handleKeyPress (esc);  // in the field: Esc is the field's key
        pump (60);
        CHECK (keys.state().isNoteOn (1, 60) && keys.sustain());
        CHECK (runBlocks (proc, 60, 20) > 0.001f);  // no panic: still sounding
        CHECK (! ed.keyPressed (esc) || juce::Component::getCurrentlyFocusedComponent() == nullptr);  // the editor itself refuses while a field has the focus
        CHECK (keys.state().isNoteOn (1, 60));
        // after a click outside the field: Esc is Panic
        ed.grabKeyboardFocus();
        pump (50);
        CHECK (peer->handleKeyPress (esc));
        CHECK (! keys.state().isNoteOn (1, 60) && ! keys.sustain());
        pump (60);
        runBlocks (proc, 40);
        CHECK (runBlocks (proc, 100) < 1.0e-4f);
        keys.keyUp ('a');
    }
    else
        CHECKM (false, "the formula field has the keyboard focus in the test window");
    SQN_COVERS_END ();
    ed.removeFromDesktop();
}

// Phase 1 row 3.4: Cmd+A, Cmd+C, Cmd+X and Cmd+V in a formula field, sent the way a window sends keys (so the editor's own
// shortcuts get their say), and the field keeps its right-click menu. Whether a DAW takes these keys away needs that DAW.
void formulaClipboardTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setSize (960, 600);
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (100);
    auto* peer = ed.getPeer();
    CHECK (peer != nullptr);
    if (peer == nullptr)
        return;
    auto& field = ed.slotList().row (0)->formulaField();
    field.grabKeyboardFocus();
    pump (50);
    CHECK (juce::Component::getCurrentlyFocusedComponent() == &field);
    CHECK (field.isPopupMenuEnabled());
    const auto cmd = [&] (char key) { return peer->handleKeyPress (juce::KeyPress (key, juce::ModifierKeys::commandModifier, 0)); };
    {
        juce::InterProcessLock clipboard ("sqn-ui-tests-clipboard");  // the system's clipboard: one test at a time
        const juce::InterProcessLock::ScopedLockType locked (clipboard);
        const auto before = juce::SystemClipboard::getTextFromClipboard();
        field.setText ("sin(tau * ph)", false);
        CHECK (cmd ('a') && field.getHighlightedText() == "sin(tau * ph)");
        CHECK (cmd ('c') && juce::SystemClipboard::getTextFromClipboard() == "sin(tau * ph)");
        CHECK (cmd ('x') && field.getText().isEmpty());
        juce::SystemClipboard::copyTextToClipboard ("tanh(k1 * ph) ^ 2");
        CHECK (cmd ('v') && field.getText() == "tanh(k1 * ph) ^ 2");
        juce::SystemClipboard::copyTextToClipboard (before);
    }
    ed.removeFromDesktop();
}

// Phase 1 rows 1.2 and 2.9: the header of a new instance carries the name with its addition and the preset "Init"; the clip
// lamp lights when the output reached full scale, stays lit and goes out on a click.
void headerAndClipLampTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setSize (960, 600);
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (100);
    const juce::String addition = ui::lang() == sqn::Lang::De ? "Formel-Synthesizer" : "formula synthesizer";
    int names = 0, additions = 0;
    ui::ClipLamp* lamp = nullptr;
    for (auto* c : ed.getChildren())
    {
        if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->isShowing() && ! l->getBounds().isEmpty())
        {
            names += l->getText() == "Sine Qua Non" ? 1 : 0;
            additions += l->getText().equalsIgnoreCase (addition) ? 1 : 0;
        }
        if (auto* k = dynamic_cast<ui::ClipLamp*> (c))
            lamp = k;
    }
    CHECKM (names == 1 && additions == 1, "header: %d x name, %d x addition", names, additions);
    CHECK (ed.presetNameButton().getButtonText() == "Init");
    CHECK (lamp != nullptr);
    if (lamp == nullptr)
        return;
    auto play = [&] (int note)
    {
        juce::AudioBuffer<float> b (2, 256);
        for (int i = 0; i < 100; ++i)
        {
            juce::MidiBuffer m;
            if (i == 0 && note > 0)
                m.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);
            if (i == 0 && note == 0)
                m.addEvent (juce::MidiMessage::allSoundOff (1), 0);
            proc.processBlock (b, m);
        }
        pump (150);
    };
    play (57);
    CHECK (! lamp->lit);  // a normal note
    play (0);
    CHECK (proc.execute (sqn::SetSetting { sqn::Setting::Limiter, 0.0 }).ok);
    CHECK (proc.execute (sqn::SetSetting { sqn::Setting::PatchGainDb, 24.0 }).ok);
    CHECK (proc.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, 6.0 }).ok);
    play (57);
    CHECK (lamp->lit);
    play (0);
    CHECK (lamp->lit);  // it stays
    const auto at = lamp->getLocalBounds().toFloat().getCentre();
    lamp->mouseDown (mouseAt (*lamp, at, at, false, juce::ModifierKeys::leftButtonModifier));
    CHECK (! lamp->lit);
    pump (150);
    CHECK (! lamp->lit);  // and stays out while nothing is too loud
    ed.removeFromDesktop();
}

// 9.13: where a stored window ends up when the displays are not the same any more (the rule the standalone app uses).
void displayTests()
{
    SQN_COVERS ("P2-9.13");
    using ui::win::Box;
    const Box left { 0, 25, 1920, 1055 }, right { 1920, 25, 1920, 1055 };  // user areas: below the menu bar
    const int minW = 800, minH = 540;
    // still on a present display: nothing changes
    const std::vector<Box> both { left, right };
    CHECK ((ui::win::keepOnDisplays (Box { 2100, 100, 1000, 700 }, both, minW, minH) == Box { 2100, 100, 1000, 700 }));
    CHECK ((ui::win::keepOnDisplays (Box { 100, 100, 960, 640 }, both, minW, minH) == Box { 100, 100, 960, 640 }));
    // the right monitor was unplugged: the window lies completely on the remaining one, with its size
    {
        const auto b = ui::win::keepOnDisplays ({ 2100, 100, 1000, 700 }, { left }, minW, minH);
        CHECK (b.w == 1000 && b.h == 700 && b.x >= left.x && b.right() <= left.right() && b.y >= left.y && b.bottom() <= left.bottom());
    }
    // a monitor far away, and one above the user area (under the menu bar)
    {
        const auto b = ui::win::keepOnDisplays ({ 9000, -4000, 1000, 700 }, { left }, minW, minH);
        CHECK (b.x >= left.x && b.right() <= left.right() && b.y >= left.y && b.bottom() <= left.bottom());
        const auto c = ui::win::keepOnDisplays ({ 100, 0, 1000, 700 }, { left }, minW, minH);
        CHECK (c.y == 25 && c.x == 100);
    }
    // larger than the display: it shrinks to it
    {
        const auto b = ui::win::keepOnDisplays ({ -300, -300, 3000, 2000 }, { left }, minW, minH);
        CHECK (b == left);
    }
    // half off the edge: pulled in; the display with the larger share wins
    {
        const auto b = ui::win::keepOnDisplays ({ 1600, 100, 1000, 700 }, { left, right }, minW, minH);  // 320 points on the left, 680 on the right
        CHECK (b.x >= right.x && b.right() <= right.right() && b.w == 1000);
    }
    // never below the minimum, also when the display is smaller than it
    CHECK (ui::win::keepOnDisplays ({ 10, 40, 300, 200 }, { left }, minW, minH).w == minW && ui::win::keepOnDisplays ({ 10, 40, 300, 200 }, { left }, minW, minH).h == minH);
    // no displays known: unchanged
    CHECK ((ui::win::keepOnDisplays (Box { 5, 5, 900, 600 }, {}, minW, minH) == Box { 5, 5, 900, 600 }));
    // many layouts: the result is always on one display
    for (int x = -3000; x <= 6000; x += 700)
        for (int y = -2000; y <= 3000; y += 600)
            for (const auto& areas : { std::vector<Box> { left }, std::vector<Box> { left, right }, std::vector<Box> { right } })
            {
                const auto b = ui::win::keepOnDisplays ({ x, y, 1100, 720 }, areas, minW, minH);
                bool inside = false;
                for (const auto& a : areas)
                    inside = inside || (b.x >= a.x && b.y >= a.y && b.right() <= a.right() && b.bottom() <= a.bottom());
                CHECKM (inside && b.w == 1100 && b.h == 720, "window at %d,%d ends at %d,%d %dx%d", x, y, b.x, b.y, b.w, b.h);
            }
    SQN_COVERS_END ();
}

// Pixels of `img` within `tol` (sum of the colour channel differences) of `c`.
bool nearColour (juce::Colour p, juce::Colour c, int tol)
{
    return std::abs (static_cast<int> (p.getRed()) - c.getRed()) + std::abs (static_cast<int> (p.getGreen()) - c.getGreen()) + std::abs (static_cast<int> (p.getBlue()) - c.getBlue()) <= tol;
}

// 8.1, 8.10, 8.14, 11.6: the canvas.
void canvasGapTests()
{
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    auto& cv = ed.canvasView();
    loadFactoryPreset (proc, "kick");
    ed.setSize (960, 600);
    ed.showTab (kTabCanvas);
    ed.refreshNow();
    cv.fitAll();

    SQN_COVERS ("P2-8.1");
    {
        float slotLeft = 1.0e9f, slotRight = -1.0e9f, slotTop = 1.0e9f, slotBottom = -1.0e9f, lastX = -1.0e9f;
        int slotNodes = 0, macros = 0;
        float macroBottom = -1.0e9f, xyTop = 1.0e9f, outLeft = 1.0e9f;
        for (const auto& n : cv.graph().nodes)
        {
            const auto r = cv.nodeRect (n.kind, n.id);
            if (n.kind == sqn::CanvasKind::Slot)
            {
                ++slotNodes;
                CHECK (r.getX() > lastX);  // left to right in the order of the slot numbers
                lastX = r.getX();
                slotLeft = std::min (slotLeft, r.getX());
                slotRight = std::max (slotRight, r.getRight());
                slotTop = std::min (slotTop, r.getY());
                slotBottom = std::max (slotBottom, r.getBottom());
            }
        }
        for (const auto& n : cv.graph().nodes)
        {
            const auto r = cv.nodeRect (n.kind, n.id);
            if (n.kind == sqn::CanvasKind::Macro)
                ++macros, macroBottom = std::max (macroBottom, r.getBottom());
            if (n.kind == sqn::CanvasKind::Xy)
                xyTop = std::min (xyTop, r.getY());
            if (n.kind == sqn::CanvasKind::Output)
                outLeft = std::min (outLeft, r.getX());
        }
        CHECK (slotNodes == static_cast<int> (session.document().slots.size()) && slotNodes >= 4);
        CHECKM (macros == 8 && macroBottom <= slotTop + 1.0f, "macros: %d, bottom %.0f, slots top %.0f (macros on top)", macros, macroBottom, slotTop);
        CHECKM (xyTop >= slotBottom - 1.0f, "XY pad top %.0f below the slots' bottom %.0f", xyTop, slotBottom);
        CHECKM (outLeft >= slotRight - 1.0f, "output left %.0f right of the slots' right edge %.0f", outLeft, slotRight);

        // the legend (top right) shows the three signal types by line style and port shape, not only by colour (in every theme)
        for (int th = 0; th < 3; ++th)
        {
        ed.applyThemeChoice (1000 + th);
        ed.refreshNow();
        const auto img = cv.createComponentSnapshot (cv.getLocalBounds(), false, 1.0f);
        const juce::Colour colours[3] = { ui::col::signalAudio(), ui::col::signalPitch(), ui::col::signalControl() };
        const char* const names[3] = { "audio", "pitch", "control" };
        CHECK (colours[0] != colours[1] && colours[1] != colours[2] && colours[0] != colours[2]);
        int longest[3] = {}, runs[3] = {};
        double fill[3] = {};
        int blobs[3] = {};
        const int x0 = cv.getWidth() / 3, band = 32;  // the toolbar
        for (int t = 0; t < 3; ++t)
        {
            // the row of the line samples: the one with the most pixels of this colour
            int bestRow = 0, bestCount = -1;
            for (int y = 0; y < band; ++y)
            {
                int n = 0;
                for (int x = x0; x < cv.getWidth(); ++x)
                    n += nearColour (img.getPixelAt (x, y), colours[t], 40);
                if (n > bestCount)
                    bestCount = n, bestRow = y;
            }
            int run = 0;
            for (int x = x0; x <= cv.getWidth(); ++x)
            {
                const bool on = x < cv.getWidth() && nearColour (img.getPixelAt (x, bestRow), colours[t], 40);
                if (on)
                    ++run;
                else if (run > 0)
                {
                    ++runs[t];
                    longest[t] = std::max (longest[t], run);
                    run = 0;
                }
            }
            // the port: the thickest column of this colour is its centre; its fill ratio inside the bounding box (within 7 points) tells
            // circle, diamond or square apart
            int centre = -1, centreCount = 0;
            for (int x = x0; x < cv.getWidth(); ++x)
            {
                int n = 0;
                for (int y = 0; y < band; ++y)
                    n += nearColour (img.getPixelAt (x, y), colours[t], 40);
                if (n > centreCount)
                    centreCount = n, centre = x;
            }
            if (centreCount >= 5)
            {
                int count = 0, left = cv.getWidth(), right = -1, top = band, bottom = -1;
                for (int x = centre - 7; x <= centre + 7; ++x)
                    for (int y = 0; y < band; ++y)
                        if (nearColour (img.getPixelAt (x, y), colours[t], 40))
                            ++count, left = std::min (left, x), right = std::max (right, x), top = std::min (top, y), bottom = std::max (bottom, y);
                fill[t] = static_cast<double> (count) / ((right - left + 1) * (bottom - top + 1));
                blobs[t] = 1;
            }
        }
        std::printf ("  legend: audio longest %d runs %d fill %.2f | pitch longest %d runs %d fill %.2f | control longest %d runs %d fill %.2f (blobs %d %d %d)\n", longest[0], runs[0], fill[0], longest[1], runs[1], fill[1], longest[2], runs[2], fill[2], blobs[0], blobs[1], blobs[2]);
        CHECKM (longest[0] >= 28, "theme %d: %s line is solid: longest run %d", th, names[0], longest[0]);
        CHECKM (longest[1] <= 14 && runs[1] >= 4, "%s line is dashed: longest run %d, %d runs", names[1], longest[1], runs[1]);
        CHECKM (longest[2] <= 10 && runs[2] >= 3, "%s line is dotted: longest run %d, %d runs", names[2], longest[2], runs[2]);
        CHECKM (blobs[0] == 1 && blobs[1] == 1 && blobs[2] == 1, "one port sample per type: %d %d %d", blobs[0], blobs[1], blobs[2]);
        CHECKM (fill[0] > 0.72 && fill[0] < 0.92, "audio port is a circle: fill %.2f", fill[0]);
        CHECKM (fill[1] > 0.38 && fill[1] < 0.70, "pitch port is a diamond: fill %.2f", fill[1]);
        CHECKM (fill[2] > 0.92, "control port is a square: fill %.2f", fill[2]);
        }
        ed.applyThemeChoice (1000);
        ed.refreshNow();
        // and the cables of the Kick carry the same signal types as the graph says
        bool audio = false, pitch = false;
        for (const auto& e : cv.graph().edges)
            audio = audio || e.type == sqn::SignalType::Audio, pitch = pitch || e.type == sqn::SignalType::Pitch;
        CHECK (audio && pitch);
    }

    SQN_COVERS ("P2-8.10");
    {
        const auto origin = cv.viewOrigin();
        const auto before = session.save();
        const size_t depth = session.undoDepth();
        const auto area = cv.canvasArea();
        // Space + drag: the content follows the mouse (a plain left-button gesture, nothing needs the middle button)
        const juce::Point<float> start (static_cast<float> (area.getCentreX()), static_cast<float> (area.getCentreY()));
        cv.press (start, true);
        CHECK (! cv.isDraggingCable() && ! cv.isDraggingNode());
        cv.dragTo (start + juce::Point<float> (60.0f, 30.0f));
        cv.release (start + juce::Point<float> (60.0f, 30.0f));
        const auto moved = cv.viewOrigin() - origin;
        CHECKM (std::abs (moved.x + 60.0f / cv.zoom()) < 0.5f && std::abs (moved.y + 30.0f / cv.zoom()) < 0.5f, "origin moved by %.1f %.1f", moved.x, moved.y);
        // the empty canvas dragged like a map, with ordinary left-button mouse events
        const auto origin2 = cv.viewOrigin();
        juce::Point<float> empty;
        bool found = false;
        for (int y = area.getY() + 4; y < area.getBottom() && ! found; y += 12)
            for (int x = area.getX() + 4; x < area.getRight() && ! found; x += 12)
            {
                cv.press ({ static_cast<float> (x), static_cast<float> (y) }, false);
                const bool hit = cv.hasSelection() || cv.isDraggingCable() || cv.isDraggingNode();
                cv.release ({ static_cast<float> (x), static_cast<float> (y) });
                cv.clearSelection();
                if (! hit)
                    empty = { static_cast<float> (x), static_cast<float> (y) }, found = true;
            }
        CHECK (found);
        cv.mouseDown (makeMouseEvent (cv, empty));
        cv.mouseDrag (makeMouseEvent (cv, empty + juce::Point<float> (-40.0f, 25.0f)));
        cv.mouseUp (makeMouseEvent (cv, empty + juce::Point<float> (-40.0f, 25.0f)));
        const auto moved2 = cv.viewOrigin() - origin2;
        CHECKM (std::abs (moved2.x - 40.0f / cv.zoom()) < 0.5f && std::abs (moved2.y + 25.0f / cv.zoom()) < 0.5f, "origin moved by %.1f %.1f", moved2.x, moved2.y);
        // the space bar held, asked from the keyboard state at the mouse-down: even on a node the drag moves the view, not the node
        cv.fitAll();
        cv.spaceDown = [] { return true; };
        const auto origin3 = cv.viewOrigin();
        const auto onNode = nodeCentre (cv, sqn::CanvasKind::Slot, session.document().slots[0].id);
        cv.mouseDown (makeMouseEvent (cv, onNode));
        CHECK (! cv.isDraggingNode() && ! cv.isDraggingCable());
        cv.mouseDrag (makeMouseEvent (cv, onNode + juce::Point<float> (30.0f, 20.0f)));
        cv.mouseUp (makeMouseEvent (cv, onNode + juce::Point<float> (30.0f, 20.0f)));
        const auto moved3 = cv.viewOrigin() - origin3;
        CHECKM (std::abs (moved3.x + 30.0f / cv.zoom()) < 0.5f && std::abs (moved3.y + 20.0f / cv.zoom()) < 0.5f, "origin moved by %.1f %.1f", moved3.x, moved3.y);
        cv.spaceDown = [] { return false; };
        cv.mouseDown (makeMouseEvent (cv, nodeCentre (cv, sqn::CanvasKind::Slot, session.document().slots[0].id)));
        CHECK (cv.isDraggingNode());  // without it the same press takes the node
        cv.mouseUp (makeMouseEvent (cv, nodeCentre (cv, sqn::CanvasKind::Slot, session.document().slots[0].id)));
        cv.clearSelection();
        CHECK (session.save() == before && session.undoDepth() == depth);  // the view is no part of the patch
        cv.fitAll();
    }

    SQN_COVERS ("P2-8.14");
    {
        ed.setSize (800, 500);
        ed.refreshNow();
        layoutProblems (ed, "canvas-800x500", 800, 500);
        // the dots on the cables run only while the canvas is on screen, in a theme that has them
        ed.addToDesktop (0);
        ed.setVisible (true);
        ed.showTab (kTabCanvas);
        int themesWithDots = 0;
        for (int t = 0; t < 3; ++t)
        {
            ed.applyThemeChoice (1000 + t);
            ed.refreshNow();
            pump (30);
            const bool dots = ui::theme().signalDots;
            themesWithDots += dots;
            CHECKM (cv.animating() == (dots && ! cv.graph().edges.empty()), "theme %d: dots %d, timer %d", t, dots, cv.animating());
            ed.showTab (0);  // the canvas is hidden
            pump (30);
            CHECKM (! cv.animating(), "theme %d: the canvas timer runs while the canvas is hidden", t);
            ed.showTab (kTabCanvas);
            pump (30);
            CHECK (cv.animating() == (dots && ! cv.graph().edges.empty()));
        }
        CHECK (themesWithDots >= 1);
        ed.applyThemeChoice (1000);
        ed.refreshNow();
        ed.setVisible (false);  // a hidden window runs nothing either
        pump (30);
        CHECK (! cv.animating());
        ed.setVisible (true);
        pump (30);
        CHECK (cv.animating() == (ui::theme().signalDots && ! cv.graph().edges.empty()));
        ed.removeFromDesktop();
        ed.setSize (960, 600);
        ed.refreshNow();
    }

    SQN_COVERS ("P2-11.6");
    {
        ed.showTab (kTabCanvas);
        ed.refreshNow();
        cv.fitAll();
        const size_t cables = cv.graph().edges.size();
        const uint32_t slotId = session.document().slots[1].id;
        const auto r = cv.nodeRect (sqn::CanvasKind::Slot, slotId);
        const auto screen = juce::Rectangle<float> (cv.toScreen (r.getTopLeft()), cv.toScreen (r.getBottomRight())).toNearestInt().reduced (4);
        auto contrast = [&]
        {
            const auto img = cv.createComponentSnapshot (cv.getLocalBounds(), false, 1.0f);
            const auto bg = ui::col::bg();
            double sum = 0;
            int n = 0;
            for (int y = screen.getY(); y < screen.getBottom(); ++y)
                for (int x = screen.getX(); x < screen.getRight(); ++x, ++n)
                {
                    const auto p = img.getPixelAt (x, y);
                    sum += std::abs (static_cast<int> (p.getRed()) - bg.getRed()) + std::abs (static_cast<int> (p.getGreen()) - bg.getGreen()) + std::abs (static_cast<int> (p.getBlue()) - bg.getBlue());
                }
            return sum / std::max (1, n);
        };
        const double lit = contrast();
        CHECK (! session.document().slots[1].bypass);
        auto& row = *ed.slotList().row (1);
        row.powerButton().onClick();  // the slot off (the on/off switch of the slot row)
        ed.refreshNow();
        CHECK (session.document().slots[1].bypass);
        const double dim = contrast();
        CHECKM (dim < lit * 0.85, "node contrast %.1f when on, %.1f when off", lit, dim);
        CHECK (cv.graph().edges.size() == cables);  // the cables stay
        CHECK (cv.graph().find (sqn::CanvasKind::Slot, slotId) != nullptr);
        row.powerButton().onClick();
        ed.refreshNow();
        CHECK (! session.document().slots[1].bypass);
        CHECKM (std::abs (contrast() - lit) < 1.0, "node contrast back to %.1f (was %.1f)", contrast(), lit);
    }
    SQN_COVERS_END ();
}

bool sameImage (const juce::Image& a, const juce::Image& b, int* differing)
{
    int n = 0;
    if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight())
        return false;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            n += a.getPixelAt (x, y) != b.getPixelAt (x, y);
    if (differing != nullptr)
        *differing = n;
    return n == 0;
}

// 10.6, 10.14, 10.17, 10.18: the live markers in detail (glow off, several voices, animation off, tooltips).
void curveGapTests()
{
    using ui::Text;
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    ui::animateCurvesSetting() = true;
    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "k1 * sin(tau * ph)" }, { sqn::Role::Pitch, "k2 * beat" }, { sqn::Role::Shaper, "tanh(x * k3)" },
                                                       { sqn::Role::Filter, "k4 * 12" }, { sqn::Role::Amp, "k5 * (gate + (1 - gate) * exp(-t_off * 4))" }, { sqn::Role::Gate, "beat_frac < k6" },
                                                       { sqn::Role::NoteIndex, "floor(beat * k7)" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    const float knobValues[7] = { 0.6f, 2.0f, 3.0f, 0.0f, 0.8f, 0.5f, 1.0f }, knobMax[7] = { 1.0f, 12.0f, 20.0f, 3.0f, 1.0f, 1.0f, 4.0f }, knobMin[7] = { 0.0f, 0.0f, 0.1f, -2.0f, 0.0f, 0.0f, 0.0f };
    for (size_t k = 0; k < 7; ++k)
    {
        d.knobs[k].value = d.knobs[k].def = knobValues[k];
        d.knobs[k].min = knobMin[k];
        d.knobs[k].max = knobMax[k];
    }
    session.load (d);
    ed.setSize (960, 600);
    ed.refreshNow();
    ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
    ed.addToDesktop (0);
    ed.setVisible (true);
    pump (50);
    auto& list = ed.slotList();
    auto view = [&] (int i) -> ui::CurveView& { return list.row (i)->curveView(); };
    enum { kOsc, kPitch, kShaper, kFilter, kAmp, kGate, kNoteIdx };
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks)
    {
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
        }
    };
    auto tickAll = [&] { for (int i = 0; i < 7; ++i) view (i).tickLive(); };
    for (int i = 0; i < 7; ++i)
        view (i).curve();  // rows below the visible part are not painted: compute their curves, so they know their role
    auto noteOn = [&] (int note) { midi.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0); };
    auto allOff = [&]
    {
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        run (1100);
        tickAll();
        for (int i = 0; i < 7; ++i)
            view (i).setClockForTests (juce::Time::getMillisecondCounterHiRes() + 5000.0);
        tickAll();
        for (int i = 0; i < 7; ++i)
            view (i).setClockForTests (-1.0);
        tickAll();
    };
    auto snap = [&] (int row) { return view (row).createComponentSnapshot (view (row).getLocalBounds(), false, 1.0f); };

    SQN_COVERS ("P2-10.6");
    for (int i = 0; i < 7; ++i)
        view (i).freezePreviewDimForTests (true);  // this block measures the dot's glow, not the dimmed preview (curveDimTests covers that)
    {
        // Oscillator row (the whole curve glows while a voice sounds) and Amp row (a dot): glow Off gives a plain line and a plain dot
        int diffOsc[3] = {}, diffAmp[3] = {};
        float reach[3] = {};
        for (int g : { 2, 0 })
        {
            ed.themeManager().setGlow (g);
            pump (30);
            allOff();
            const auto oscQuiet = snap (kOsc), ampQuiet = snap (kAmp);
            noteOn (57);
            run (24);
            tickAll();
            pump (20);
            int a = 0, b = 0;
            sameImage (oscQuiet, snap (kOsc), &a);
            sameImage (ampQuiet, snap (kAmp), &b);
            diffOsc[g] = a;
            diffAmp[g] = b;
            if (g == 0 || g == 2)
            {
                // how far the picture changed to the right of the dot: a plain dot ends right behind it, a glowing one reaches 14 points further
                const auto q = ampQuiet, n = snap (kAmp);
                int maxX = -1;
                for (int y = 0; y < q.getHeight(); ++y)
                    for (int x = 0; x < q.getWidth(); ++x)
                        if (q.getPixelAt (x, y) != n.getPixelAt (x, y))
                            maxX = std::max (maxX, x);
                const auto mk = view (kAmp).markers();
                CHECK (! mk.empty());
                if (! mk.empty())
                    reach[g] = static_cast<float> (maxX) - mk[0].pos.x;
            }
            CHECK (! view (kAmp).markers().empty());
            if (g == 0)
                CHECK (ui::glowStrength() == 0.0f);
        }
        std::printf ("  glow: osc diff %d (full) vs %d (off), amp diff %d vs %d\n", diffOsc[2], diffOsc[0], diffAmp[2], diffAmp[0]);
        CHECKM (diffOsc[0] > 0 && diffOsc[0] * 2 < diffOsc[2], "Osc curve: %d changed pixels at glow Off, %d at Full (Off: only the line gets brighter)", diffOsc[0], diffOsc[2]);
        std::printf ("  glow: amp picture changes up to %.1f points right of the dot at Off, %.1f at Full\n", reach[0], reach[2]);
        CHECKM (diffAmp[0] > 0 && reach[0] <= 7.0f && reach[2] > 9.0f, "Amp curve: the change reaches %.1f points beyond the dot at glow Off (plain dot), %.1f at Full (halo)", reach[0], reach[2]);
        ed.themeManager().setGlow (2);
        pump (30);
        allOff();
    }
    for (int i = 0; i < 7; ++i)
        view (i).freezePreviewDimForTests (false);

    SQN_COVERS ("P2-10.14");
    {
        allOff();
        for (int i = 0; i < 5; ++i)
        {
            noteOn (48 + 2 * i);
            run (10);
        }
        tickAll();
        sqn::LiveState s;
        CHECK (proc.liveSnapshot().read (s) && s.count == 4);
        const float perSecond = static_cast<float> (sqn::curves::kBpm / 60.0);
        for (int r : { kPitch, kAmp, kGate, kNoteIdx })
        {
            auto& v = view (r);
            const auto m = v.markers();
            CHECKM (m.size() == 4, "row %d: %d markers (newest voice and up to three older ones)", r + 1, static_cast<int> (m.size()));
            CHECKM (v.traceVoice() == s.voice[0].id && v.traceSize() > 0, "row %d: trace voice %u (newest %u), %d points, ended %d, showing %d, ticks %d, markers %d", r + 1, v.traceVoice(), s.voice[0].id, v.traceSize(), v.traceEnded(), v.isShowing(), v.liveTicks(), static_cast<int> (m.size()));  // the line follows the newest voice only
            for (uint32_t i = 1; i < s.count; ++i)
                CHECK (v.traceVoice() != s.voice[i].id);
            for (size_t i = 1; i < m.size(); ++i)  // the older ones: a dot at their own time and their real value
            {
                const auto& vo = s.voice[i];
                const float real = vo.slot[static_cast<size_t> (r)];
                const float expectY = r == kGate ? juce::jlimit (0.0f, 1.0f, real) : r == kNoteIdx ? std::round (real) : real;
                CHECKM (std::fabs (m[i].x - vo.t * perSecond) < 1.0e-4f && std::fabs (m[i].y - expectY) < 1.0e-4f, "row %d voice %d: dot at %.3f/%.3f, voice has %.3f/%.3f", r + 1, static_cast<int> (i), m[i].x, m[i].y, vo.t * perSecond, expectY);
                CHECK (m[i].strength < m[0].strength);
            }
            if (! m.empty())  // the head sits on the end of the line
                CHECK (std::fabs (m[0].y - v.tracePoint (v.traceSize() - 1).v) < 1.0e-4f);
        }
        // the older voices have no line: the trace ring holds points of the newest voice only (they are consecutive in time)
        auto& amp = view (kAmp);
        for (int i = 1; i < amp.traceSize(); ++i)
            CHECK (amp.tracePoint (i).t >= amp.tracePoint (i - 1).t);
        allOff();
    }

    SQN_COVERS ("P2-10.17");
    {
        auto& amp = view (kAmp);
        allOff();
        noteOn (57);
        run (24);
        tickAll();
        CHECK (! amp.markers().empty() && amp.traceSize() > 0);
        ed.applySettingsChoice (20);  // "Kurven animieren" off
        CHECK (! ui::animateCurvesSetting());
        pump (120);
        for (int i = 0; i < 7; ++i)
            CHECKM (view (i).markers().empty() && view (i).traceSize() == 0 && ! view (i).traceEnded() && view (i).liveGlow() == 0.0f, "row %d shows live content with the setting off", i + 1);
        // the picture with a sounding voice equals the picture without one (no line, no dot, no end mark)
        const auto sounding = snap (kAmp);
        midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        run (400);
        pump (50);
        const auto quiet = snap (kAmp);
        int differing = 0;
        CHECKM (sameImage (sounding, quiet, &differing), "the Amp curve differs in %d pixels between a sounding and a silent voice with animation off", differing);
        // the preview and the note-off marker stay, and the marker can still be dragged
        CHECK (amp.curve().valid && amp.hasNoteOffMarker());
        const auto pl = amp.plotArea();
        const float x0 = amp.noteOffX();
        const float beats0 = amp.noteOffBeats();
        CHECK (amp.startHoldDrag ({ x0, pl.getCentreY() }));
        amp.holdDragTo ({ x0 + 40.0f, pl.getCentreY() });
        const float beats1 = amp.noteOffBeats();
        amp.endHoldDrag();
        CHECKM (beats1 > beats0, "the marker moved from %.2f to %.2f beats", beats0, beats1);
        CHECK (amp.resetHoldAt ({ amp.noteOffX(), pl.getCentreY() }));
        CHECK (std::fabs (amp.noteOffBeats() - 3.0f) < 1.0e-4f);
        ed.applySettingsChoice (20);  // on again
        CHECK (ui::animateCurvesSetting());
        pump (120);
        allOff();
    }

    SQN_COVERS ("P2-10.18");
    {
        auto& amp = view (kAmp);
        const auto pl = amp.plotArea();
        const juce::Point<float> offCurve (pl.getX() + 6.0f, pl.getBottom() - 4.0f);
        amp.mouseMove (makeMouseEvent (amp, offCurve, false));
        const auto tip = amp.getTooltip();
        CHECKM (tip == ui::tr (Text::curve_tooltip, { { "n", "5" }, { "what", ui::tr (Text::curve_what_amp) } }) + "\n" + ui::tr (Text::curve_live_note), "tooltip: %s", tip.toRawUTF8());
        CHECK (tip.isNotEmpty() && ! tip.contains ("{"));
        amp.mouseMove (makeMouseEvent (amp, { amp.noteOffX(), pl.getCentreY() }, false));
        const auto holdTip = amp.getTooltip();
        CHECK (holdTip == amp.tooltipForHold() && holdTip.isNotEmpty() && holdTip != tip);
        CHECKM (holdTip.containsIgnoreCase (ui::lang() == sqn::Lang::De ? "doppelklick" : "double-click") && holdTip.containsIgnoreCase (ui::lang() == sqn::Lang::De ? "alle" : "all"), "marker tooltip: %s", holdTip.toRawUTF8());
        // with the animation off the live sentence is gone from the curve's tooltip, the marker's stays
        ed.applySettingsChoice (20);
        amp.mouseMove (makeMouseEvent (amp, offCurve, false));
        CHECK (! amp.getTooltip().contains (ui::tr (Text::curve_live_note)) && amp.getTooltip().isNotEmpty());
        amp.mouseMove (makeMouseEvent (amp, { amp.noteOffX(), pl.getCentreY() }, false));
        CHECK (amp.getTooltip() == amp.tooltipForHold());
        ed.applySettingsChoice (20);
        // every curve has a tooltip
        for (int i = 0; i < 7; ++i)
            CHECK (view (i).getTooltip().isNotEmpty());
    }
    SQN_COVERS_END ();
    ed.removeFromDesktop();
}

// 10.8, 10.20: an open window with live curves does not change the sound and costs the audio thread next to nothing.
void editorOpenTests()
{
    SQN_COVERS ("P2-10.8", "P2-10.20");
    ui::animateCurvesSetting() = true;
    auto makeProc = [] (SqnProcessor& p)
    {
        p.startChoiceDone();
        p.prepareToPlay (48000.0, 256);
        loadFactoryPreset (p, "arp");
    };
    SqnProcessor withEditor, without;
    makeProc (withEditor);
    makeProc (without);
    std::unique_ptr<juce::AudioProcessorEditor> base;
    SqnEditor* ed = nullptr;
    auto open = [&]
    {
        base.reset (withEditor.createEditor());
        ed = static_cast<SqnEditor*> (base.get());
        ed->setSize (960, 600);
        ed->refreshNow();
        ed->addToDesktop (0);
        ed->setVisible (true);
    };
    open();
    pump (100);
    const int blocks = 600;
    std::vector<double> timeA, timeB;
    std::vector<float> a (static_cast<size_t> (blocks) * 512), b (a.size());
    bool identical = true;
    int firstDiff = -1;
    for (int i = 0; i < blocks; ++i)
    {
        juce::MidiBuffer midi;
        if (i == 2)
            for (int n : { 48, 52, 55 })
                midi.addEvent (juce::MidiMessage::noteOn (1, n, 0.8f), 0);
        if (i == 300)
            midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
        if (i == 330)
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.7f), 0);
        if (i == 100)  // 10.8: the window is closed while notes are held ...
        {
            ed->removeFromDesktop();
            base.reset();
        }
        if (i == 200)  // ... and opened again
            open();
        juce::AudioBuffer<float> bufA (2, 256), bufB (2, 256);
        auto midiB = midi;
        const auto t0 = juce::Time::getHighResolutionTicks();
        withEditor.processBlock (bufA, midi);
        const auto t1 = juce::Time::getHighResolutionTicks();
        without.processBlock (bufB, midiB);
        const auto t2 = juce::Time::getHighResolutionTicks();
        timeA.push_back (juce::Time::highResolutionTicksToSeconds (t1 - t0));
        timeB.push_back (juce::Time::highResolutionTicksToSeconds (t2 - t1));
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < 256; ++s)
            {
                const float x = bufA.getSample (c, s), y = bufB.getSample (c, s);
                if (std::memcmp (&x, &y, sizeof (float)) != 0 && identical)
                    identical = false, firstDiff = i * 256 + s;
            }
        pump (8);  // the editor's timers (live markers, repaint) run between the blocks
    }
    CHECKM (identical, "the output differs with the window open (first at sample %d)", firstDiff);
    CHECK (ed->slotList().row (4)->curveView().liveTicks() > 20);  // the live timers really ran
    auto median = [] (std::vector<double> v)
    {
        std::sort (v.begin(), v.end());
        return v[v.size() / 2];
    };
    const double mA = median (timeA), mB = median (timeB);
    std::printf ("  audio thread per block: %.1f us with the window, %.1f us without\n", mA * 1.0e6, mB * 1.0e6);
    CHECKM (mA < mB * 1.5 + 30.0e-6, "median block time %.1f us with the window against %.1f us without", mA * 1.0e6, mB * 1.0e6);
    // the UI side: one timer step and one frame of the slot list are cheap
    {
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 100; ++i)
            for (int r = 0; r < static_cast<int> (ed->slotList().rowCount()); ++r)
                ed->slotList().row (r)->curveView().tickLive();
        const double perTick = (juce::Time::getMillisecondCounterHiRes() - t0) / (100.0 * ed->slotList().rowCount());
        const auto f0 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 10; ++i)
            ed->slotList().row (0)->curveView().createComponentSnapshot (ed->slotList().row (0)->curveView().getLocalBounds(), false, 1.0f);
        const double perFrame = (juce::Time::getMillisecondCounterHiRes() - f0) / 10.0;
        std::printf ("  UI: %.3f ms per live tick, %.2f ms per curve frame (software renderer)\n", perTick, perFrame);
        CHECKM (perTick < 1.0, "one live tick takes %.3f ms", perTick);
        CHECKM (perFrame < 40.0, "one curve frame takes %.2f ms", perFrame);
    }
    SQN_COVERS_END ();
    ed->removeFromDesktop();
}

// ---- P1 9.1-9.4: "save patch to file" and "load patch from file". The file dialog itself is the system's; everything behind it runs here
// with the file it would return.
void patchFileTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    const auto dir = juce::File (std::getenv ("SQN_USER_DIR")).getChildFile ("patch-files");
    dir.deleteRecursively();
    CHECK (dir.createDirectory().wasOk());

    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    auto preset = [&] (const char* id)
    {
        const auto& list = sqn::builtinPresets();
        for (size_t i = 0; i < list.size(); ++i)
            if (std::string (list[i].id) == id)
                ed.applyPresetChoice (static_cast<int> (i) + 1);  // the menu's path
        ed.refreshNow();
    };
    auto read = [] (const juce::File& f) { return f.loadFileAsString().toStdString(); };

    SQN_COVERS ("P1-9.1–9.4");
    // 9.1 Bass, k2 on an odd value, a formula changed; save as "test" (the dialog may return a name without the extension)
    preset ("bass");
    const auto bassName = session.document().name;
    CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Knob, 1, 0.3737f }).ok);
    uint32_t oscId = 0;
    for (const auto& s : session.document().slots)
        if (s.role == sqn::Role::Osc && oscId == 0)
            oscId = s.id;
    CHECK (oscId != 0);
    const std::string formula = "0.5 * sin(tau * ph) + 0.25 * sin(tau * ph * 3.0)";
    CHECK (session.execute (sqn::SetFormula { oscId, formula }).ok);
    ed.refreshNow();
    const std::string saved = session.save();
    const float savedSound = soundRms (proc);
    CHECK (savedSound > 0.01f);
    ed.savePatchFile (dir.getChildFile ("test"));
    const auto file = dir.getChildFile ("test.sqnpatch");
    CHECK (file.existsAsFile() && ! dir.getChildFile ("test").exists());
    CHECK (read (file) == saved);  // readable text: the formula stands in it
    CHECK (read (file).find ('{') == 0 && read (file).find (formula) != std::string::npos);
    // a name with an extension keeps it
    ed.savePatchFile (dir.getChildFile ("other.json"));
    CHECK (dir.getChildFile ("other.json").existsAsFile() && ! dir.getChildFile ("other.sqnpatch").exists());

    // 9.2 / 9.3 Kick, load test.sqnpatch: it is the saved patch and sounds like before; one Undo brings Kick back
    preset ("kick");
    const std::string kick = session.save();
    const float kickSound = soundRms (proc);
    CHECK (kick != saved);
    const size_t depth = session.undoDepth();
    ed.loadPatchFile (file);
    ed.refreshNow();
    CHECK (session.save() == saved && session.document().name == bassName);
    CHECK (std::abs (soundRms (proc) - savedSound) < 1.0e-4f);
    CHECK (session.undoDepth() == depth + 1);
    ed.undo();
    ed.refreshNow();
    CHECK (session.save() == kick);
    CHECK (std::abs (soundRms (proc) - kickSound) < 1.0e-4f);

    // 9.4 a damaged file (the first "{" deleted), a file cut in half, a file that is too large and one that cannot be read: a message,
    // the current patch stays
    auto refused = [&] (const juce::File& f, const juce::String& expect, const char* what)
    {
        const size_t d = session.undoDepth();
        session.execute (sqn::SetParam { sqn::ParamKind::Macro, 0, 0.5f });
        const std::string current = session.save();
        const size_t d1 = session.undoDepth();
        ed.loadPatchFile (f);
        ed.refreshNow();
        CHECKM (ed.statusText().contains (expect), "%s: the status line says '%s'", what, ed.statusText().toRawUTF8());
        CHECKM (session.save() == current && session.undoDepth() == d1 && d1 >= d, "%s: the patch changed", what);
    };
    const auto text = file.loadFileAsString();
    const auto broken = dir.getChildFile ("broken.sqnpatch");
    CHECK (broken.replaceWithText (text.substring (1), false, false, "\n"));
    refused (broken, "(SQN-F", "first brace deleted");
    CHECK (broken.replaceWithText (text.substring (0, text.length() / 2), false, false, "\n"));
    refused (broken, "(SQN-F", "cut in half");
    const auto large = dir.getChildFile ("large.sqnpatch");
    {
        const std::string fill (static_cast<size_t> (sqn::kMaxPatchFileBytes) + 1, ' ');
        CHECK (large.replaceWithData (fill.data(), fill.size()));
    }
    refused (large, tr (Text::file_too_large), "too large");
    refused (dir.getChildFile ("missing.sqnpatch"), tr (Text::file_unreadable), "not there");

#if ! JUCE_WINDOWS
    // A write that fails must leave the old file as it was. Two ways: the folder allows no new files, and the disk is "full" (a file
    // size limit for this process: the write stops in the middle).
    const std::string before = read (file);
    CHECK (! before.empty());
    preset ("kick");
    auto showsUnwritable = [&] { ed.refreshNow(); return ed.statusText() == tr (Text::file_unwritable); };
    CHECK (dir.setReadOnly (true));
    ed.savePatchFile (file);
    CHECK (showsUnwritable());
    CHECK (dir.setReadOnly (false));
    CHECK (read (file) == before);
    {
        ed.showSlotStatus ({}, nullptr);
        rlimit old {};
        CHECK (getrlimit (RLIMIT_FSIZE, &old) == 0);
        const auto oldHandler = std::signal (SIGXFSZ, SIG_IGN);
        rlimit small = old;
        small.rlim_cur = 200;
        std::fflush (nullptr);
        const bool limited = setrlimit (RLIMIT_FSIZE, &small) == 0;
        ed.savePatchFile (file);
        setrlimit (RLIMIT_FSIZE, &old);
        std::signal (SIGXFSZ, oldHandler);
        CHECK (limited);
        CHECK (showsUnwritable());
        CHECKM (read (file) == before, "the old file has %d bytes instead of %d", static_cast<int> (file.getSize()), static_cast<int> (before.size()));
        CHECK (dir.getNumberOfChildFiles (juce::File::findFiles) == 4);  // test, other, broken, large: no temporary file left behind
    }
#endif

    // A project state that could not be loaded (here: from a newer SQN) stays byte for byte in the project (SPEC-patchformat 7), but
    // "save patch to file" writes the patch that is shown and heard. Saving a file is no edit: the project keeps the rejected state.
    {
        preset ("bass");
        std::string newer = sqn::serializePatch (session.document());
        const auto at = newer.find ("\"formatVersion\": ");
        CHECK (at != std::string::npos);
        newer.insert (at + std::string ("\"formatVersion\": ").size(), "9");  // 9x: newer than any format this SQN reads
        preset ("kick");
        const std::string shown = sqn::serializePatch (session.document());
        proc.setStateInformation (newer.data(), static_cast<int> (newer.size()));
        CHECK (session.holdsRejectedState() && sqn::serializePatch (session.document()) == shown);
        const auto target = dir.getChildFile ("after-rejected.sqnpatch");
        ed.savePatchFile (target);
        CHECKM (read (target) == shown, "the file holds %s", read (target) == newer ? "the rejected state" : "something else");
        CHECK (sqn::parsePatch (read (target)).ok);
        CHECK (session.holdsRejectedState() && stateOf (proc) == newer);
    }
    SQN_COVERS_END ();
}

// ---- P2 9.13: the standalone app's window: moved and resized, closed, opened again.
void appWindowTests()
{
    SQN_COVERS_END ();
    const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    if (display == nullptr)
        return;  // no screen: no window to place (the row then stays "not run")
    const auto area = display->userArea;
    ui::UserSettings::set ("app_window", "");
    ui::UserSettings::set ("zoom", "100");
    SqnEditor::forceDisplay (area);
    auto start = []  // one processor per window, like a start of the app
    {
        auto p = std::make_unique<SqnProcessor>();
        p->setAppMode (true);
        p->startChoiceDone();
        p->prepareToPlay (48000.0, 256);
        return p;
    };
    auto proc = start(), proc2 = start(), proc3 = start();

    SQN_COVERS ("P2-9.13");
    juce::Rectangle<int> first, placed;
    {
        ui::AppWindow w ("test", *proc);
        w.setVisible (true);  // JUCE follows the position of a window only while it is shown
        first = w.getBounds();
        CHECK (area.contains (first));  // the first start: on the display
        // another place and size, inside this display
        placed = juce::Rectangle<int> (area.getX() + 30, area.getY() + 40, juce::jmin (first.getWidth() + 60, area.getWidth() - 40), juce::jmin (first.getHeight() + 30, area.getHeight() - 60));
        CHECK (placed != first);
        w.setBounds (placed);
        placed = w.getBounds();
        w.saveState();
    }
    CHECK (ui::UserSettings::get ("app_window").isNotEmpty());
    {
        ui::AppWindow w ("test", *proc2);
        CHECKM (w.getBounds() == placed, "restored %s, saved %s", w.getBounds().toString().toRawUTF8(), placed.toString().toRawUTF8());
    }
    // the stored place is on a monitor that is gone: the window comes up completely on a display
    ui::UserSettings::set ("app_window", juce::String (area.getRight() + 4000) + " " + juce::String (area.getBottom() + 3000) + " " + juce::String (placed.getWidth()) + " " + juce::String (placed.getHeight()));
    {
        ui::AppWindow w ("test", *proc3);
        bool inside = false;
        for (const auto& d : juce::Desktop::getInstance().getDisplays().displays)
            inside = inside || d.userArea.contains (w.getBounds());
        CHECKM (inside, "window at %s", w.getBounds().toString().toRawUTF8());
    }
    ui::UserSettings::set ("app_window", "");
    SqnEditor::forceDisplay ({ 0, 0, 3840, 2160 });
    SQN_COVERS_END ();
}

// ---- P2 3.7: Morph and XY are host parameters. The editor's controls follow what the host writes, and a jump of the automation makes
// no step in the audio.
void morphAutomationTests()
{
    SQN_COVERS_END ();
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();

    sqn::Document d;
    for (const char* f : { "0.4 * sin(tau * ph)", "0.4 * sin(tau * ph * 3.0)", "morph1", "0.5 * (s3 + xy)" })
    {
        sqn::SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = sqn::Role::Osc;
        s.formula = f;
        d.slots.push_back (s);
    }
    d.morphs[0].present = true;
    d.morphs[0].a = { false, d.slots[0].id };
    d.morphs[0].b = { false, d.slots[1].id };
    d.xy.corners = true;
    for (size_t i = 0; i < 4; ++i)
        d.xy.corner[i] = { false, d.slots[i == 1 || i == 3 ? 1 : 0].id };  // left the slow sine, right the fast one
    session.load (d);
    CHECK (session.status().ok());
    ed.showTab (2);
    ed.refreshNow();

    SqnParam* morph = nullptr;
    SqnParam* x = nullptr;
    SqnParam* y = nullptr;
    for (auto* p : proc.hostParams())
    {
        if (p->spec.kind == sqn::HostParamKind::Morph && p->spec.index == 0)
            morph = p;
        if (p->spec.kind == sqn::HostParamKind::Xy)
            (p->spec.index == 0 ? x : y) = p;
    }
    CHECK (morph != nullptr && x != nullptr && y != nullptr);
    if (morph == nullptr || x == nullptr || y == nullptr)
        return;
    auto* slider = &ed.morphPanel().positionControl (0)->sliderRef();

    SQN_COVERS ("P2-3.7");
    for (const float v : { 0.8f, 0.15f })
    {
        morph->setValueNotifyingHost (v);
        x->setValueNotifyingHost (1.0f - v);
        y->setValueNotifyingHost (v * 0.5f);
        pumpUntil ([&] { return std::abs (slider->getValue() - v) < 1.0e-4 && std::abs (ed.morphPanel().pad().value().x - (1.0f - v)) < 1.0e-4f; }, 3000);
        CHECKM (std::abs (slider->getValue() - v) < 1.0e-4, "morph slider %.4f, host %.4f", slider->getValue(), v);
        const auto pad = ed.morphPanel().pad().value();
        CHECKM (std::abs (pad.x - (1.0f - v)) < 1.0e-4f && std::abs (pad.y - v * 0.5f) < 1.0e-4f, "pad %.4f/%.4f", pad.x, pad.y);
    }

    // The audio: a held note while the automation jumps from one end to the other. A jump is faded in over some milliseconds, so the
    // largest step from one sample to the next stays in the range of the two sounds that are being mixed (at most their two steps
    // added up, both weights being at most 1). A jump without a fade makes a step of the size of the signal itself.
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    float last = 0.0f, rms = 0.0f;
    auto run = [&] (int blocks)
    {
        float step = 0.0f;
        double sum = 0.0;
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
            for (int n = 0; n < 256; ++n)
            {
                const float v = buf.getSample (0, n);
                step = juce::jmax (step, std::abs (v - last));
                sum += static_cast<double> (v) * v;
                last = v;
            }
        }
        rms = static_cast<float> (std::sqrt (sum / (blocks * 256)));
        return step;
    };
    auto set = [&] (float v) { morph->setValueNotifyingHost (v); x->setValueNotifyingHost (v); y->setValueNotifyingHost (v); };
    set (0.0f);
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
    run (40);
    const float slowStep = run (40);
    const float slowRms = rms;
    set (1.0f);
    run (40);
    const float fastStep = run (40);
    CHECK (slowRms > 0.02f && fastStep > slowStep * 2.0f);  // the two ends really sound different
    const float limit = slowStep + fastStep;
    float worst = 0.0f;
    for (int i = 0; i < 24; ++i)  // at many points of the waveform
    {
        set (i % 2 == 0 ? 0.0f : 1.0f);
        worst = juce::jmax (worst, run (13));
    }
    CHECKM (worst <= limit, "step %.4f at a jump, %.4f and %.4f in the steady sounds", worst, slowStep, fastStep);
    midi.addEvent (juce::MidiMessage::allNotesOff (1), 0);
    run (200);
    SQN_COVERS_END ();
}

// "Save diagnostics": the menu entry, the dialog, what is in the file and, above all, what is not. Names that must never appear are
// planted in the preset folder, in the patch and in a formula.
void diagnosticsTests()
{
    ui::setLangEnvIgnoredForTests (true);
    ui::UserSettings::set ("language", "de");
    ui::UserSettings::set ("theme", "neon-cyber");
    const juce::File userDir (juce::String (std::getenv ("SQN_USER_DIR")));
    const auto presets = userDir.getChildFile ("Presets");
    presets.createDirectory();
    const juce::StringArray planted { "Zyxxygeheim", "Privatdatei", "Qwertzautor", "Plumbusbeschreibung", "Wombatslot", "Wombatknopf", "Wombatmacro" };

    auto secret = sqn::initDocument();
    secret.name = "Zyxxygeheim";
    secret.meta.author = "Qwertzautor";
    secret.meta.description = "Plumbusbeschreibung";
    secret.meta.tags = { "Plumbusbeschreibung" };
    secret.slots[0].name = "Wombatslot";
    secret.knobs[0].name = "Wombatknopf";
    secret.macros[0].name = "Wombatmacro";
    const auto good = presets.getChildFile ("Zyxxygeheim.sqnpatch"), bad = presets.getChildFile ("Privatdatei.sqnpatch");
    good.replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (secret).c_str()));
    bad.replaceWithText ("{ this is no patch, Privatdatei }");

    // Invented values for the pictures: nothing of the computer that runs the test is in them.
    SqnEditor::diagnosticsSystemForTest() = SqnEditor::DiagnosticsSystem { "Mac OSX 15.0", "Apple M1", 8, 8, 16384 };

    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory).getFullPathName();
    const auto user = juce::SystemStats::getLogonName();
    const auto checkPrivacy = [&] (const juce::String& text, const char* what)
    {
        for (const auto& name : planted)
            CHECKM (! text.containsIgnoreCase (name), "%s holds '%s'", what, name.toRawUTF8());
        CHECKM (! text.contains (home), "%s holds the home path", what);
        CHECKM (! text.contains (userDir.getFullPathName()) && ! text.contains (".sqnpatch"), "%s holds a path or a file name", what);
        CHECKM (user.isEmpty() || ! text.containsWholeWordIgnoreCase (user), "%s holds the user name", what);
    };

    {
        SqnProcessor proc;
        proc.setRateAndBufferSizeDetails (48000.0, 256);
        proc.prepareToPlay (48000.0, 256);
        CHECK (proc.load (secret).ok);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.setSize (800, 500);
        const auto listing = [&] { juce::StringArray f; for (const auto& e : userDir.findChildFiles (juce::File::findFilesAndDirectories, true)) f.add (e.getFullPathName() + " " + juce::String (e.getSize())); f.sort (false); return f.joinIntoString ("\n"); };
        const auto before = listing();

        for (int lang = 1; lang <= 2; ++lang)
        {
            ed.applySettingsChoice (lang);
            bool inMenu = false;
            const auto menu = ed.buildSettingsMenu();
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                inMenu = inMenu || (it.getItem().itemID == SqnEditor::kDiagnosticsMenuId && it.getItem().text == ui::tr (ui::Text::diag_menu));
            CHECK (inMenu);
        }
        ed.applySettingsChoice (1);
        ed.applySettingsChoice (SqnEditor::kDiagnosticsMenuId);
        auto* panel = ed.diagnosticsPanel();
        CHECK (panel != nullptr);
        if (panel == nullptr)
            return;
        pumpUntil ([&] { return panel->saveButton().isEnabled(); }, 10000);
        CHECK (panel->saveButton().isEnabled() && panel->showButton().isEnabled());
        CHECK (! panel->patchToggle().getToggleState() && ! panel->showingReport());
        CHECK (panel->textView().isReadOnly() && panel->textView().getText() == ui::tr (ui::Text::diag_intro));
        CHECK (listing() == before);  // opening writes nothing

        CHECK (panel->report().contains ("CPU: Apple M1\n") && panel->report().contains ("Memory: 16384 MB"));
        const auto plain = panel->report();
        checkPrivacy (plain, "the report");
        for (const char* part : { "[SQN]", "Version: " JucePlugin_VersionString, "Commit: ", "Build type: ", "Format: ", "Host: ", "[System]", "Operating system: ", "CPU: ", "Memory: ",
                                  "[Audio]", "Sample rate: 48000 Hz", "Block size: 256 samples", "Voice limit set: ", "[Window]", "Language: German", "Theme: neon-cyber",
                                  "Window size: 800 x 500", "[Sound]", "No sound check: no note has arrived", "[Patch compile state]", "Slot 1: ", "[User presets]",
                                  "Presets read: 1\n", "Files that cannot be read: 1\n", "SQN-", "[Patch]\nNot included." })
            CHECKM (plain.contains (part), "the report has no '%s'", part);
        CHECK (! plain.contains ("[App audio and MIDI]") && ! plain.contains ("\"format\""));

        panel->patchToggle().setToggleState (true, juce::sendNotificationSync);
        const auto full = panel->report();
        checkPrivacy (full, "the report with the patch");
        const auto json = full.fromFirstOccurrenceOf ("{\n", true, false);
        const auto parsed = sqn::parsePatch (json.toStdString());
        CHECK (parsed.ok);
        CHECK (parsed.ok && parsed.doc.slots.size() == secret.slots.size() && parsed.doc.slots[0].formula == secret.slots[0].formula
               && parsed.doc.slots[1].formula == secret.slots[1].formula && parsed.doc.knobs[0].value == secret.knobs[0].value);
        panel->patchToggle().setToggleState (false, juce::sendNotificationSync);
        CHECK (panel->report() == plain);

        panel->showButton().triggerClick();
        pumpUntil ([&] { return panel->showingReport(); }, 2000);
        CHECK (panel->textView().getText() == plain);  // what is shown is what is saved

        // the suggested place, then saving to a place of the test
        juce::File suggested, target = userDir.getSiblingFile (userDir.getFileName() + "-diagnose").getChildFile ("report");
        target.getParentDirectory().createDirectory();
        juce::File pick = juce::File();  // first: the person cancels
        ed.pickDiagnosticsFile = [&] (const juce::File& s, std::function<void (juce::File)> chosen) { suggested = s; chosen (pick); };
        panel->saveButton().triggerClick();
        pumpUntil ([&] { return suggested != juce::File(); }, 2000);
        CHECK (suggested.getParentDirectory() == juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        CHECKM (suggested.getFileName().matchesWildcard ("sqn-diagnose-????-??-??.txt", false), "suggested '%s'", suggested.getFileName().toRawUTF8());
        CHECK (panel->resultText().isEmpty() && ! target.withFileExtension (".txt").exists());
        ed.saveDiagnosticsFile (target);
        CHECK (target.withFileExtension (".txt").loadFileAsString() == plain);
        CHECK (panel->resultText() == ui::tr (ui::Text::diag_saved));
        // A name without an ending gets .txt; a file that has that name already is not written over.
        const auto taken = target.getSiblingFile ("taken.txt");
        taken.replaceWithText ("mine");
        ed.saveDiagnosticsFile (target.getSiblingFile ("taken"));
        CHECK (taken.loadFileAsString() == "mine" && target.getSiblingFile ("taken(2).txt").loadFileAsString() == ed.diagnosticsPanel()->report());
        ed.saveDiagnosticsFile (target.getParentDirectory().getChildFile ("no/such/folder.txt"));
        CHECK (panel->resultText() == ui::tr (ui::Text::file_unwritable));
        target.getParentDirectory().deleteRecursively();

        // keyboard: every control is reached by Tab inside the dialog, and has a name
        juce::KeyboardFocusTraverser traverser;
        const auto reachable = traverser.getAllComponents (panel);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &panel->textView(), &panel->patchToggle(), &panel->showButton(), &panel->saveButton(), &panel->closeButton() })
            CHECK (std::find (reachable.begin(), reachable.end(), c) != reachable.end());
        CHECK (panel->textView().getTitle().isNotEmpty() && panel->patchToggle().getButtonText().isNotEmpty() && panel->getTitle().isNotEmpty());

        // layout and pictures: three themes, both languages, the smallest window, also at 200 % zoom
        ed.closeDiagnostics();  // a fresh dialog: no message of the failed save in the pictures
        ed.openDiagnostics();
        panel = ed.diagnosticsPanel();
        pumpUntil ([&] { return panel->saveButton().isEnabled(); }, 10000);
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
            for (int lang = 1; lang <= 2; ++lang)
                for (const int zoom : { 100, 200 })
                {
                    ed.themeManager().select (theme);
                    ed.applySettingsChoice (lang);
                    ed.setZoomPercent (zoom);
                    ed.setSize (800, 500);
                    for (const bool show : { false, true })
                    {
                        if (panel->showingReport() != show)
                        {
                            panel->showButton().triggerClick();
                            pumpUntil ([&] { return panel->showingReport() == show; }, 2000);
                        }
                        pump (30);
                        juce::StringArray problems;
                        checkLayout (*panel, problems, juce::String (theme) + " " + juce::String (lang) + " " + juce::String (zoom));
                        reportProblems (problems, "diagnostics dialog");
                        CHECK (ed.getLocalBounds().contains (panel->cardBounds()));
                        if (! show)  // the explanation is seen whole, without scrolling
                            CHECKM (panel->textView().getTextHeight() <= panel->textView().getHeight(), "%s %d: the text needs %d of %d points",
                                    theme, lang, panel->textView().getTextHeight(), panel->textView().getHeight());
                        const auto name = juce::String ("diagnostics-") + theme + (lang == 1 ? "-de" : "-en") + "-" + juce::String (zoom) + (show ? "-file" : "-about");
                        shot (ed, name.toRawUTF8());
                    }
                }
        ed.setZoomPercent (100);
        ed.themeManager().select ("neon-cyber");
        ed.applySettingsChoice (1);

        CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
        CHECK (ed.diagnosticsPanel() == nullptr);

        // a formula with a typo: its id goes in, the text typed does not
        auto typo = secret;
        typo.slots[0].formula = "Zyxxygeheim(ph)";
        CHECK (proc.load (typo).ok);
        ed.openDiagnostics();
        panel = ed.diagnosticsPanel();
        pumpUntil ([&] { return panel->saveButton().isEnabled(); }, 10000);
        CHECKM (panel->report().contains ("SQN-P"), "no error id");
        checkPrivacy (panel->report(), "the report with an error");
        panel->closeButton().triggerClick();
        pumpUntil ([&] { return ed.diagnosticsPanel() == nullptr; }, 2000);
        CHECK (ed.diagnosticsPanel() == nullptr);
    }
    {  // the standalone app: its own section, no device names
        SqnProcessor proc;
        proc.setAppMode (true);
        proc.prepareToPlay (48000.0, 256);
        juce::AudioDeviceManager devices;  // never initialised: no device is opened
        proc.app().deviceManager = &devices;
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        SqnEditor::diagnosticsSystemForTest().reset();  // the real values once, without a picture: they pass the same check
        ed.openDiagnostics();
        auto* panel = ed.diagnosticsPanel();
        pumpUntil ([&] { return panel->saveButton().isEnabled(); }, 10000);
        const auto text = panel->report();
        CHECK (text.contains ("Memory: " + juce::String (juce::SystemStats::getMemorySizeInMegabytes()) + " MB"));
        CHECK (text.contains ("Format: Standalone app") && text.contains ("[App audio and MIDI]") && text.contains ("MIDI inputs: "));
        CHECK (text.contains ("Playing: yes"));
        checkPrivacy (text, "the app's report");
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            CHECK (d.name.isEmpty() || ! text.contains (d.name));
        base.reset();
        proc.app().deviceManager = nullptr;
    }
    good.deleteFile();
    bad.deleteFile();
    SqnEditor::diagnosticsSystemForTest().reset();
    ui::UserSettings::set ("language", "system");
    ui::setLangEnvIgnoredForTests (false);
}

// ---- macro and knob names of shipped sounds in the English interface (SPEC-presetverwaltung section 3a): shown in the language
// of the interface, stored as they are; a typed name is kept as typed; every word fits its place in the smallest window.
void macroNameTests()
{
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setDisplayForTest ({ 0, 0, 3840, 2160 });
    ed.setZoomPercent (100);
    auto& session = proc.session();
    auto hostName = [&] (const char* id)
    {
        for (auto* hp : proc.hostParams())
            if (hp->spec.id == id)
                return hp->getName (64);
        return juce::String ("?");
    };
    ui::setLangEnvIgnoredForTests (true);
    const auto before = ui::langChoice();
    const auto viewBefore = ed.view();
    auto language = [&] (ui::LangChoice c)
    {
        ui::setLangChoice (c);  // the window is open: it follows
        ed.refreshNow();
        pump (30);
    };
    std::set<std::string> macroWords { "H\xc3\xa4rte", "Bewegung", "Anstieg" };  // the dice; and every macro name of a shipped sound
    auto macrosOf = [&] (const sqn::Document& d)
    {
        for (const auto& m : d.macros)
            if (! m.name.empty())
                macroWords.insert (m.name);
    };
    for (const auto& p : sqn::builtinPresets())
        macrosOf (p.doc);
    for (const auto& t : sqn::builtinTemplates())
        macrosOf (t.doc);
    ed.setSize (800, 500);
    loadFactoryPreset (proc, "bass");  // M1 Helligkeit, M2 Ausklang; k5 Grundfilter, bound to M1
    const juce::String bright = "Helligkeit";

    // The simple view, both ways while the window is open.
    ed.setView (SqnEditor::View::Simple);
    language (ui::LangChoice::En);
    CHECK (ed.simpleView() != nullptr);
    CHECK (ed.simpleView()->macro (0).captionLabel().getText() == "Brightness");
    CHECK (ed.simpleView()->macro (1).captionLabel().getText() == "Tail");
    shot (ed, "macro-names-simple-en");
    language (ui::LangChoice::De);
    CHECK (ed.simpleView()->macro (0).captionLabel().getText() == bright);
    shot (ed, "macro-names-simple-de");

    // The stored name, the host's name and the sound are not touched by the display.
    language (ui::LangChoice::En);
    CHECK (session.document().macros[0].name == "Helligkeit");
    CHECK (hostName ("m1") == bright && hostName ("k5") == "Grundfilter");

    // Opening the editor on a translated name and leaving it unchanged renames nothing.
    ed.setView (SqnEditor::View::Expert);
    ed.showTab (0);
    ed.refreshNow();
    {
        auto& caption = ed.soundPanel().macro (0)->captionLabel();
        CHECK (caption.getText() == "Brightness");
        const auto doc = session.document();
        const auto title = ed.presetNameButton().getButtonText();
        caption.showEditor();
        CHECK (caption.getCurrentTextEditor() != nullptr && caption.getCurrentTextEditor()->getText() == "Brightness");
        caption.hideEditor (false);
        ed.refreshNow();
        CHECK (session.document() == doc);
        CHECK (ed.presetNameButton().getButtonText() == title);

        // A typed name is stored and shown as typed, in both languages.
        caption.setText ("Wobble", juce::sendNotificationSync);
        CHECK (session.document().macros[0].name == "Wobble" && caption.getText() == "Wobble" && hostName ("m1") == "Wobble");
        language (ui::LangChoice::De);
        CHECK (ed.soundPanel().macro (0)->captionLabel().getText() == "Wobble");
        ed.undo();
        ed.refreshNow();
        CHECK (ed.soundPanel().macro (0)->captionLabel().getText() == bright);
        language (ui::LangChoice::En);
    }

    // The knob rows: the knob's own name and the macro that drives it.
    ed.showTab (1);
    ed.refreshNow();
    {
        bool found = false;
        for (int i = 0; ed.knobPanel().row (i) != nullptr; ++i)
        {
            auto* row = ed.knobPanel().row (i);
            if (row->captionLabel().getText() != "Base cutoff")
                continue;
            found = true;
            CHECK (row->rangeLabelText().contains ("Brightness (m1)"));
            CHECK (row->automationHint().contains ("Brightness (m1)") && ! row->automationHint().contains (bright));
        }
        CHECK (found);
        shot (ed, "macro-names-knobs-en");
    }

    // Every word of the list fits where names are shown, in the smallest window and in every theme.
    for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
    {
        ed.themeManager().select (theme);
        language (ui::LangChoice::En);
        ed.setView (SqnEditor::View::Expert);
        ed.showTab (0);
        ed.refreshNow();
        // A renamed macro: name and "(m1)" share the cell. A plain knob row keeps its 110 points (renamed rows widen: aliasTests).
        auto& soundMacro = *ed.soundPanel().macro (0);
        const auto font = soundMacro.captionLabel().getFont();
        const int soundW = soundMacro.nameAreaBounds().getWidth() - soundMacro.idLabel().getWidth() - 3;
        ed.setView (SqnEditor::View::Simple);
        ed.refreshNow();
        auto& simpleMacro = ed.simpleView()->macro (0);
        const int simpleW = simpleMacro.nameAreaBounds().getWidth() - simpleMacro.idLabel().getWidth() - 3;
        const int knobW = ui::ParamControl::kNameWidth - 10;
        for (const sqn::ParamName& n : sqn::kParamNames)
            for (const auto* word : { n.de, n.en, n.enMacro != nullptr ? n.enMacro : n.en })
            {
                const float need = textWidth (font, juce::String::fromUTF8 (word));
                CHECKM (need <= static_cast<float> (knobW), "%s: knob row, '%s' needs %.1f, has %d", theme, word, need, knobW);
                if (macroWords.count (n.de) == 0)
                    continue;
                // At worst a little narrower (the label squeezes down to 0.7), never cut off.
                CHECKM (0.7f * need <= static_cast<float> (juce::jmin (simpleW, soundW)), "%s: macro cell, '%s' needs %.1f, has %d / %d", theme, word, need, simpleW, soundW);
            }
        std::printf ("  macro names (%s, 800x500): sound tab %d, simple view %d points beside the id\n", theme, soundW, simpleW);
    }
    ed.themeManager().select ("neon-cyber");
    ed.setView (viewBefore);
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);
}

// ---- renamed knobs and macros: "Cutoff (k1)" on the control, found by the alias in the completion, named by the hover help of the
// id in a formula, whose control lights up.
void aliasTests()
{
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setDisplayForTest ({ 0, 0, 3840, 2160 });
    ed.setZoomPercent (100);
    auto& session = proc.session();
    ui::setLangEnvIgnoredForTests (true);
    const auto before = ui::langChoice();
    const auto viewBefore = ed.view();
    const auto themeBefore = ed.themeManager().activeKey();

    sqn::Document d;
    sqn::SlotDoc slot;
    slot.id = d.nextSlotId++;
    slot.role = sqn::Role::Osc;
    slot.formula = "k1 * sin(tau * ph) + k2 + m1 * k3";
    d.slots.push_back (slot);
    d.knobs[0].name = "Cutoff";
    d.knobs[0].value = 0.25f;
    d.knobs[1].name = "K2";                // only repeats the id
    d.knobs[2].name = "WWWWWWWWWWWWWW";    // as long and as wide as a name can be
    d.macros[0].name = "Helligkeit";
    session.load (d);

    const auto idBehind = [] (ui::ParamControl& c, const juce::String& id, const juce::String& where)
    {
        auto& tag = c.idLabel();
        auto& name = c.captionLabel();
        const auto what = where + " " + id;
        CHECKM (tag.isVisible() && tag.getText() == "(" + id + ")", "%s: tag '%s'", what.toRawUTF8(), tag.getText().toRawUTF8());
        // never cut, never over the name, inside the area the two share
        CHECKM (textWidth (tag.getFont(), tag.getText()) <= static_cast<float> (tag.getWidth()), "%s: id cut off", what.toRawUTF8());
        CHECKM (name.getRight() <= tag.getX() && c.nameAreaBounds().contains (tag.getBounds()) && c.nameAreaBounds().contains (name.getBounds()),
                "%s: name %s, id %s, area %s", what.toRawUTF8(), name.getBounds().toString().toRawUTF8(), tag.getBounds().toString().toRawUTF8(),
                c.nameAreaBounds().toString().toRawUTF8());
    };

    for (const auto choice : { ui::LangChoice::De, ui::LangChoice::En })
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
            for (const auto size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600) })
            {
                ui::setLangChoice (choice);
                ed.themeManager().select (theme);
                ed.setView (SqnEditor::View::Expert);
                ed.setSize (size.x, size.y);
                ed.showTab (1);
                ed.refreshNow();
                pump (30);
                const bool en = choice == ui::LangChoice::En;
                const auto where = juce::String (en ? "en " : "de ") + theme + " " + juce::String (size.x);
                auto* k1 = ed.knobPanel().row (0);
                auto* k2 = ed.knobPanel().row (1);
                auto* k3 = ed.knobPanel().row (2);
                CHECK (k1 != nullptr && k2 != nullptr && k3 != nullptr);
                CHECK (k1->captionLabel().getText() == "Cutoff");
                idBehind (*k1, "k1", where);
                idBehind (*k3, "k3", where);
                CHECK (! k2->idLabel().isVisible() && k2->captionLabel().getText() == "K2");  // never twice
                CHECK (k1->captionLabel().getTooltip().startsWith ("Cutoff (k1)\n") && k1->sliderRef().getTooltip().startsWith ("Cutoff (k1)\n"));
                CHECK (! k2->captionLabel().getTooltip().contains ("(k2)"));
                CHECK (k1->nameAreaBounds().getWidth() == k3->nameAreaBounds().getWidth());  // the sliders stay in one column
                shot (ed, ("alias-knobs-" + where.replaceCharacter (' ', '-')).toRawUTF8());

                ed.showTab (0);
                ed.refreshNow();
                auto* m1 = ed.soundPanel().macro (0);
                CHECK (m1->captionLabel().getText() == (en ? "Brightness" : "Helligkeit"));
                idBehind (*m1, "m1", where + " sound tab");
                CHECK (m1->sliderRef().getTooltip().startsWith ((en ? "Brightness" : "Helligkeit") + juce::String (" (m1)\n")));
                CHECK (! ed.soundPanel().macro (1)->idLabel().isVisible() && ed.soundPanel().macro (1)->captionLabel().getText() == "M2");
                shot (ed, ("alias-sound-" + where.replaceCharacter (' ', '-')).toRawUTF8());

                ed.setView (SqnEditor::View::Simple);
                ed.refreshNow();
                pump (30);
                idBehind (ed.simpleView()->macro (0), "m1", where + " simple");
                CHECK (ed.simpleView()->macro (0).sliderRef().getTooltip().contains (" (m1)"));
                shot (ed, ("alias-simple-" + where.replaceCharacter (' ', '-')).toRawUTF8());
            }

    // A double-click edits only the name, in the whole name area.
    ui::setLangChoice (ui::LangChoice::De);
    ed.themeManager().select ("neon-cyber");
    ed.setView (SqnEditor::View::Expert);
    ed.setSize (960, 600);
    ed.showTab (1);
    ed.refreshNow();
    {
        auto* row = ed.knobPanel().row (0);
        auto& caption = row->captionLabel();
        caption.showEditor();
        CHECK (caption.getCurrentTextEditor() != nullptr && caption.getCurrentTextEditor()->getText() == "Cutoff");
        CHECK (! row->idLabel().isVisible() && caption.getBounds() == row->nameAreaBounds());
        caption.hideEditor (true);
        CHECK (row->idLabel().isVisible() && session.document().knobs[0].name == "Cutoff");
    }

    // The completion finds the alias and inserts the id.
    auto* slotRow = ed.slotList().row (0);
    CHECK (slotRow != nullptr);
    auto& field = slotRow->formulaField();
    auto& assist = ed.formulaAssist();
    replaceFormula (*slotRow, "cut");
    CHECK (assist.popupVisible() && assist.completionPopup().count() == 1);
    if (assist.popupVisible())
    {
        CHECK (assist.completionPopup().item (0).name == "k1" && assist.completionPopup().item (0).shortText == "Cutoff");
        shot (ed, "alias-completion");
        CHECK (field.keyPressed (juce::KeyPress (juce::KeyPress::tabKey)));
    }
    CHECK (field.getText() == "k1");
    replaceFormula (*slotRow, "k1 * sin(tau * ph) + k2 + m1 * k3");
    waitForCommit (*slotRow);
    ed.refreshNow();

    // Hovering an id: name and value as the control shows them, and the control lights up. Nothing scrolls.
    {
        const int atK1 = field.getText().indexOf ("k1") + 1, atM1 = field.getText().indexOf ("m1") + 1, atSin = field.getText().indexOf ("sin") + 1;
        auto* k1 = ed.knobPanel().row (0);
        const auto tip = field.hoverTextAt (atK1);
        const auto value = k1->sliderRef().getTextFromValue (k1->sliderRef().getValue());
        CHECKM (tip.startsWith (tr (ui::Text::formula_hover_value, { { "name", "Cutoff (k1)" }, { "value", value } }) + "\n"), "tip '%s', slider '%s'",
                tip.toRawUTF8(), value.toRawUTF8());
        CHECK (field.hoverTextAt (atSin).startsWith ("sin("));
        const auto rects = field.getTextBounds ({ atK1 - 1, atK1 + 1 });
        CHECK (! rects.isEmpty() && field.wordCharAt (rects.getRectangle (0).getCentre()) >= 0);
        CHECK (field.wordCharAt ({ field.getWidth() - 4, field.getHeight() - 4 }) < 0);  // the empty space behind the text

        const auto doc = session.document();
        field.hoverAt (atK1);
        CHECK (k1->isHighlighted() && ! ed.knobPanel().row (1)->isHighlighted() && ! ed.soundPanel().macro (0)->isHighlighted());
        shot (ed, "alias-hover-k1");
        ed.refreshNow();
        CHECK (ed.knobPanel().row (0)->isHighlighted());
        field.hoverAt (atSin);
        CHECK (! ed.knobPanel().row (0)->isHighlighted());
        field.hoverAt (atM1);
        CHECK (ed.soundPanel().macro (0)->isHighlighted() && ! ed.knobPanel().row (0)->isHighlighted());
        field.hoverAt (-1);
        CHECK (! ed.soundPanel().macro (0)->isHighlighted());
        CHECK (session.document() == doc && ed.currentTab() == 1);
    }

    ed.themeManager().select (themeBefore);
    ed.setView (viewBefore);
    ui::setLangChoice (before);
    ui::setLangEnvIgnoredForTests (false);

    // One notation everywhere: "Helligkeit (m1)" in menus, hints and messages; a macro without a name stays "M1".
    {
        ui::setLangChoice (ui::LangChoice::De);
        ed.setView (SqnEditor::View::Expert);
        ed.showTab (1);
        ed.refreshNow();
        const juce::String named (ui::lang() == sqn::Lang::En ? "Brightness (m1)" : "Helligkeit (m1)");  // ctest fixes the language
        const auto offers = [] (const juce::PopupMenu& menu, const juce::String& title)
        {
            std::vector<std::pair<juce::String, int>> items;
            collectItems (menu, items);
            return std::any_of (items.begin(), items.end(), [&title] (const auto& item) { return item.first == title; });
        };
        auto* row = ed.knobPanel().row (0);
        CHECK (offers (row->buildContextMenu(), named) && offers (row->buildContextMenu(), "M2"));
        CHECK (offers (ed.soundPanel().setting (sqn::Setting::FilterResonance)->buildContextMenu(), named));
        row->applyContextChoice (1);
        ed.refreshNow();
        CHECK (row->rangeLabelText().endsWith (" " + named));
        CHECK (row->automationHint().contains (named) && row->sliderRef().getTooltip().contains (named) && row->rangeBand().getTooltip().contains (named));
        proc.onAutomationIgnored (false, 0, 0);
        CHECKM (ed.statusText().contains ("Cutoff (k1)") && ed.statusText().contains (named), "status '%s'", ed.statusText().toRawUTF8());
        ed.macroLearn().set (0);
        CHECKM (ed.statusText().contains (named), "status '%s'", ed.statusText().toRawUTF8());
        ed.macroLearn().set (-1);
        ed.macroLearn().set (1);
        CHECK (ed.statusText().contains ("M2") && ! ed.statusText().contains ("(m2)"));
        ed.macroLearn().set (-1);
        // the longest and widest name: the row shortens the name, never the id
        const juce::String longest ("WWWWWWWWWWWWWW");
        CHECK (session.execute (sqn::RenameParam { sqn::ParamKind::Macro, 0, longest.toStdString() }).ok);
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
            for (const auto size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600) })
            {
                ed.themeManager().select (theme);
                ed.setSize (size.x, size.y);
                ed.refreshNow();
                CHECKM (row->rangeLabelText().endsWith (" (m1)"), "%s %d: range '%s'", theme, size.x, row->rangeLabelText().toRawUTF8());
                CHECKM (row->automationHint().contains (" (m1)"), "%s %d: hint '%s'", theme, size.x, row->automationHint().toRawUTF8());
                juce::StringArray problems;
                checkLayout (ed, problems, juce::String ("long macro ") + theme + " " + juce::String (size.x));
                for (auto& problem : problems)
                    std::printf ("  LAYOUT %s\n", problem.toRawUTF8());
                CHECK (problems.isEmpty());
                shot (ed, (std::string ("alias-long-macro-") + theme + "-" + std::to_string (size.x)).c_str());
            }
    }
}

// ---- jumps between things that belong together: Cmd-click in a formula, "Go to" of a knob, macro, effect control and canvas node.
void jumpTests()
{
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setDisplayForTest ({ 0, 0, 3840, 2160 });
    ed.setZoomPercent (100);
    auto& session = proc.session();
    const auto viewBefore = ed.view();

    sqn::Document d;
    const auto add = [&d] (sqn::Role role, const char* formula)
    {
        sqn::SlotDoc x;
        x.id = d.nextSlotId++;
        x.role = role;
        x.formula = formula;
        d.slots.push_back (x);
    };
    add (sqn::Role::Pitch, "k10 * 0.1");
    add (sqn::Role::Osc, "sin(tau * ph) * k1 + m1 * 0.1 + s1 * 0.0 + xy_x * 0.0 + morph1 * 0.0");
    add (sqn::Role::Amp, "gate * 0.5");
    d.knobs[0].name = "Cutoff";
    d.macros[0].name = "Helligkeit";
    d.morphs[0].present = true;
    d.morphs[0].a = d.morphs[0].b = { false, d.slots[0].id };
    d.macroBindings.push_back ({ 9, 0, 0.0f, 1.0f });
    d.resonanceMacro.macro = 0;
    d.fxMacroBindings.push_back ({ static_cast<int> (sqn::effectOf (sqn::Setting::ReverbMix)), 0, 0.0f, 1.0f });
    session.load (d);
    CHECK (session.document().slots.size() == 3 && session.status().ok() && session.document().morphs[0].present);
    ed.setView (SqnEditor::View::Expert);
    ed.setSize (800, 500);
    ed.addToDesktop (0);
    ed.setVisible (true);
    ed.showTab (0);
    ed.refreshNow();
    pump (50);
    const auto doc = session.document();
    const bool couldUndo = session.canUndo();
    const auto unchanged = [&] { return session.document() == doc && session.canUndo() == couldUndo; };
    const auto arrived = [&] (juce::Component* c, const char* what)
    {
        CHECKM (c != nullptr && ed.jumpMark().target() == c, "%s: the mark is not on the target", what);
        CHECKM (unchanged(), "%s: the document or the history changed", what);
        if (c == nullptr)
            return;
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        CHECKM (focused != nullptr && (focused == c || c->isParentOf (focused)), "%s: no keyboard focus", what);
        for (auto* v = c->findParentComponentOfClass<juce::Viewport>(); v != nullptr; v = v->findParentComponentOfClass<juce::Viewport>())
            CHECKM (v->getLocalBounds().intersects (v->getLocalArea (c, c->getLocalBounds())), "%s: not scrolled into view", what);
    };
    const auto knobRow = [&ed] (int k) -> ui::ParamControl*
    {
        for (int i = 0; ed.knobPanel().row (i) != nullptr; ++i)
            if (ed.knobPanel().row (i)->paramIndex() == k)
                return ed.knobPanel().row (i);
        return nullptr;
    };
    auto& field = ed.slotList().row (1)->formulaField();
    const auto at = [&field] (const char* word) { return field.getText().indexOf (word) + 1; };
    const auto cmdClick = [&] (const char* word)
    {
        ed.showTab (3);
        ed.refreshNow();
        return field.commandClickAt (at (word));
    };

    // ---- Cmd-click in a formula
    CHECK (field.hoverTextAt (at ("k1")).contains (tr (ui::Text::formula_hover_jump, { { "mod", "" } })));  // whatever the key is called here
    CHECK (! field.hoverTextAt (at ("sin")).contains (juce::String (juce::CharPointer_UTF8 ("hinspringen"))) && ! field.hoverTextAt (at ("sin")).contains ("go there"));
    CHECK (cmdClick ("k1") && ed.currentTab() == 1);
    arrived (knobRow (0), "k1");
    shot (ed, "jump-knob");
    CHECK (cmdClick ("m1") && ed.currentTab() == 0);
    arrived (ed.soundPanel().macro (0), "m1");
    CHECK (cmdClick ("s1"));
    arrived (&ed.slotList().row (0)->formulaField(), "s1");
    CHECK (cmdClick ("xy_x") && ed.currentTab() == 2);
    arrived (&ed.morphPanel().pad(), "xy_x");
    CHECK (cmdClick ("morph1") && ed.currentTab() == 2);
    arrived (ed.morphPanel().positionControl (0), "morph1");
    CHECK (cmdClick ("sin") && ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == "reference/sin.md");  // functions: help as before
    ed.closeHelp();
    field.setCaretPosition (at ("k1"));
    CHECK (field.keyPressed (juce::KeyPress (juce::KeyPress::F1Key)) && ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == "reference/k.md");
    ed.closeHelp();
    // the menu of the field (right click, Shift+F10) offers the same
    {
        auto menu = field.buildMenu (at ("m1"));
        juce::PopupMenu::MenuItemIterator it (menu);
        CHECK (it.next() && it.getItem().itemID == ui::kGoToId && it.getItem().text == tr (ui::Text::goto_word, { { "name", "m1" } }));
        ed.showTab (3);
        field.performPopupMenuAction (ui::kGoToId);
        arrived (ed.soundPanel().macro (0), "menu of the field");
    }
    pumpUntil ([&] { return ed.jumpMark().target() == nullptr; }, 4000);
    CHECK (ed.jumpMark().target() == nullptr);  // the mark goes after about a second

    // ---- "Go to" of a knob: its slot and its macro; k1 is not k10
    ed.showTab (1);
    ed.refreshNow();
    const auto submenu = [] (juce::PopupMenu menu)  // the "Go to" entry: whether it is on, and its lines
    {
        std::pair<bool, juce::StringArray> out { false, {} };
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            if (it.getItem().text == tr (ui::Text::goto_menu))
            {
                out.first = it.getItem().isEnabled;
                if (it.getItem().subMenu != nullptr)
                    for (juce::PopupMenu::MenuItemIterator sub (*it.getItem().subMenu); sub.next();)
                        out.second.add (sub.getItem().text);
            }
        return out;
    };
    {
        const auto go = submenu (knobRow (0)->buildContextMenu());
        CHECKM (go.first && go.second.size() == 1 && go.second[0].startsWith ("s2 "), "k1: %s", go.second.joinIntoString ("|").toRawUTF8());
        knobRow (0)->applyContextChoice (ui::kGoToId);
        arrived (&field, "k1 -> s2");
        ed.showTab (1);
        const auto ten = submenu (knobRow (9)->buildContextMenu());
        CHECKM (ten.second.size() == 2 && ten.second[0].startsWith ("s1 ") && ten.second[1] == ui::macroTitle (session.document(), 0), "k10: %s",
                ten.second.joinIntoString ("|").toRawUTF8());
        knobRow (9)->applyContextChoice (ui::kGoToId + 1);
        arrived (ed.soundPanel().macro (0), "k10 -> macro");
    }

    // ---- "Go to" of a macro: the slot, the knob, the effect control, the resonance
    {
        auto* m = ed.soundPanel().macro (0);
        const auto go = submenu (m->buildContextMenu());
        CHECKM (go.first && go.second.size() == 4, "m1: %s", go.second.joinIntoString ("|").toRawUTF8());
        const auto targets = m->goToTargets();
        CHECK (targets.size() == 4 && targets[1].kind == sqn::TargetKind::Knob && targets[2].kind == sqn::TargetKind::Setting);
        m->applyContextChoice (ui::kGoToId + 1);
        arrived (knobRow (9), "m1 -> k10");
        ed.showTab (0);
        m->buildContextMenu();
        m->applyContextChoice (ui::kGoToId + 3);
        CHECK (ed.currentTab() == 4);
        auto* mix = ed.effectsPanel().setting (sqn::Setting::ReverbMix);
        arrived (mix, "m1 -> reverb mix");
        // and back: the effect control and the resonance lead to the macro
        const auto back = submenu (mix->buildContextMenu());
        CHECK (back.first && back.second == juce::StringArray { ui::macroTitle (session.document(), 0) });
        mix->applyContextChoice (ui::kGoToId);
        arrived (ed.soundPanel().macro (0), "reverb mix -> m1");
        ed.showTab (0);  // a menu belongs to a control on screen
        m->buildContextMenu();
        m->applyContextChoice (ui::kGoToId + 2);
        CHECK (ed.currentTab() == 0);
        arrived (ed.soundPanel().setting (sqn::Setting::FilterResonance), "m1 -> resonance");
        // no relations: the entry is off
        CHECK (! submenu (ed.soundPanel().macro (5)->buildContextMenu()).first);
        CHECK (! submenu (ed.effectsPanel().setting (sqn::Setting::DelayMix)->buildContextMenu()).first);
        CHECK (! ed.canGoTo ({ sqn::TargetKind::Knob, 40 }) && ! ed.goTo ({ sqn::TargetKind::Knob, 40 }) && unchanged());  // unused: no row
    }

    // ---- from the canvas
    {
        ed.showTab (5);
        ed.refreshNow();
        ed.canvasView().selectNode (sqn::CanvasKind::Macro, 1);
        const auto go = submenu (ed.canvasView().buildSelectionMenu());
        CHECKM (go.first && go.second.size() == 4, "canvas m1: %s", go.second.joinIntoString ("|").toRawUTF8());
        ed.canvasView().performMenu (ui::kGoToId);  // the slot: the canvas makes way for the list
        CHECK (ed.currentTab() != 5);
        arrived (&field, "canvas -> s2");
        ed.showTab (5);
        ed.canvasView().selectNode (sqn::CanvasKind::Macro, 1);
        ed.canvasView().buildSelectionMenu();
        ed.canvasView().performMenu (ui::kGoToId + 1);
        arrived (knobRow (9), "canvas -> k10");
    }

    // ---- from the simple view: to the expert view where the target is only there
    {
        ed.setView (SqnEditor::View::Simple);
        ed.refreshNow();
        pump (30);
        auto& m = ed.simpleView()->macro (0);
        m.buildContextMenu();
        const auto targets = m.goToTargets();
        CHECK (targets.size() == 4);
        m.applyContextChoice (ui::kGoToId + 3);  // the reverb's mix is on the simple view too
        CHECK (ed.view() == SqnEditor::View::Simple);
        arrived (ed.simpleView()->setting (sqn::Setting::ReverbMix), "simple -> reverb mix");
        m.buildContextMenu();
        m.applyContextChoice (ui::kGoToId + 1);
        CHECK (ed.view() == SqnEditor::View::Expert && ed.currentTab() == 1);
        arrived (knobRow (9), "simple -> k10");
    }

    // ---- text being typed stays, and is taken over as after the usual pause
    {
        auto& row = *ed.slotList().row (1);
        auto& typing = row.formulaField();
        typing.grabKeyboardFocus();
        typing.setCaretPosition (typing.getText().length());
        typeInto (typing, " + k5");
        const auto text = typing.getText();
        CHECK (row.commitPending());
        CHECK (typing.commandClickAt (text.length()));  // to the knob that is only just written
        CHECK (typing.getText() == text && session.document().slots[1].formula == text.toStdString());
        CHECK (knobRow (4) != nullptr && ed.jumpMark().target() == knobRow (4));
        ed.undo();  // the typing is one step, the jump none
        ed.refreshNow();
        CHECK (session.document() == doc);
    }

    ed.setVisible (false);
    ed.removeFromDesktop();
    ed.setView (viewBefore);
}

// ---- the standalone app keeps the audio choice (protocol Phase 2, row 6.3): the real app object, a stand-in audio device (no hardware,
// no sound), the choice made in the real settings dialog, then quit and start again.
struct StandInDevice : juce::AudioIODevice
{
    explicit StandInDevice (const juce::String& n) : juce::AudioIODevice (n, "Stand-in") {}
    juce::StringArray getOutputChannelNames() override { return { "L", "R" }; }
    juce::StringArray getInputChannelNames() override { return {}; }
    juce::Array<double> getAvailableSampleRates() override { return { 44100.0, 48000.0, 96000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override { return { 256, 512, 1024 }; }
    int getDefaultBufferSize() override { return 512; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger& outs, double sr, int size) override
    {
        channels = outs;
        rate = sr;
        buffer = size;
        opened = true;
        return {};
    }
    void close() override { opened = false; }
    bool isOpen() override { return opened; }
    void start (juce::AudioIODeviceCallback* c) override  // never calls for audio
    {
        callback = c;
        if (c != nullptr)
            c->audioDeviceAboutToStart (this);
    }
    void stop() override
    {
        if (auto* c = std::exchange (callback, nullptr))
            c->audioDeviceStopped();
    }
    bool isPlaying() override { return callback != nullptr; }
    juce::String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return buffer; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return channels; }
    juce::BigInteger getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }

    juce::AudioIODeviceCallback* callback = nullptr;
    juce::BigInteger channels;
    double rate = 0.0;
    int buffer = 0;
    bool opened = false;
};
struct StandInDeviceType : juce::AudioIODeviceType
{
    StandInDeviceType() : juce::AudioIODeviceType ("Stand-in") {}
    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool inputs) const override { return inputs ? juce::StringArray() : juce::StringArray { "Built-in", "Headphones" }; }
    int getDefaultDeviceIndex (bool) const override { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool) const override { return d != nullptr ? getDeviceNames (false).indexOf (d->getName()) : -1; }
    bool hasSeparateInputsAndOutputs() const override { return true; }
    juce::AudioIODevice* createDevice (const juce::String& out, const juce::String&) override { return getDeviceNames (false).contains (out) ? new StandInDevice (out) : nullptr; }
};

template <typename C> void findAll (juce::Component& c, std::vector<C*>& out)
{
    for (auto* k : c.getChildren())
    {
        if (auto* t = dynamic_cast<C*> (k))
            out.push_back (t);
        findAll (*k, out);
    }
}

// Picks the entry beginning with `start` in whichever box of the dialog offers it, as a click in the list does.
void choose (juce::Component& dialog, const juce::String& start)
{
    std::vector<juce::ComboBox*> boxes;
    findAll (dialog, boxes);
    for (auto* b : boxes)
        for (int i = 0; i < b->getNumItems(); ++i)
            if (b->getItemText (i).startsWith (start))
            {
                b->setSelectedItemIndex (i, juce::sendNotificationSync);
                pump (100);
                return;
            }
    CHECKM (false, "the dialog offers no '%s'", start.toRawUTF8());
}

std::unique_ptr<SqnStandaloneApp> startApp()
{
    auto app = std::make_unique<SqnStandaloneApp>();
    app->windowlessForTest = true;
    app->devicesForTest().addAudioDeviceType (std::make_unique<StandInDeviceType>());
    app->initialise ({});
    return app;
}

void appRestartTests()
{
    std::printf ("ui tests: the app keeps the audio choice over a restart\n");
    ui::UserSettings::set ("app_audio", "");
    ui::UserSettings::set ("app_patch", "");
    const auto setup = [] (SqnStandaloneApp& a) { return a.devicesForTest().getAudioDeviceSetup(); };
    {
        auto app = startApp();
        CHECK (setup (*app).outputDeviceName == "Built-in");
        CHECK (! juce::approximatelyEqual (setup (*app).sampleRate, 96000.0) && setup (*app).bufferSize != 1024);
        {
            std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (app->processorForTest()));
            auto& ed = static_cast<SqnEditor&> (*base);
            ed.openAudioSettings();
            pump (100);
            auto* panel = ed.audioSettings();
            CHECK (panel != nullptr && panel->hasSelector());
            if (panel != nullptr)
            {
                // the dialog's own words are in the chosen language, JUCE's included
                std::vector<juce::Label*> labels;
                findAll (*panel, labels);
                juce::StringArray texts;
                for (auto* l : labels)
                    texts.add (l->getText());
                for (const char* english : { "Output:", "Sample rate:", "Audio buffer size:" })
                {
                    const auto shown = juce::translate (english);
                    CHECKM ((shown != english) == (ui::lang() == sqn::Lang::De), "'%s' is shown as '%s'", english, shown.toRawUTF8());
                    CHECKM (texts.contains (shown), "no label '%s' in: %s", shown.toRawUTF8(), texts.joinIntoString (" | ").toRawUTF8());
                }
                choose (*panel, "Headphones");
                choose (*panel, "96000 ");
                choose (*panel, "1024 ");
                ed.closeAudioSettings();
            }
        }
        // stored as soon as it is chosen, not only at quit (a crash or a forced quit loses nothing)
        const auto stored = juce::parseXML (ui::UserSettings::get ("app_audio"));
        CHECK (stored != nullptr && stored->getStringAttribute ("audioOutputDeviceName") == "Headphones"
               && stored->getIntAttribute ("audioDeviceRate") == 96000 && stored->getIntAttribute ("audioDeviceBufferSize") == 1024);
        app->shutdown();  // not systemRequestedQuit: it would end this process's message loop
    }
    {
        auto app = startApp();
        const auto s = setup (*app);
        CHECKM (s.outputDeviceName == "Headphones", "output after the restart: '%s'", s.outputDeviceName.toRawUTF8());
        CHECKM (juce::approximatelyEqual (s.sampleRate, 96000.0), "sample rate after the restart: %.0f", s.sampleRate);
        CHECKM (s.bufferSize == 1024, "buffer after the restart: %d", s.bufferSize);
        auto* device = app->devicesForTest().getCurrentAudioDevice();
        CHECK (device != nullptr && device->isPlaying() && device->getName() == "Headphones"
               && juce::approximatelyEqual (device->getCurrentSampleRate(), 96000.0) && device->getCurrentBufferSizeSamples() == 1024);
        app->shutdown();
    }
    ui::UserSettings::set ("app_audio", "");
    ui::UserSettings::set ("app_patch", "");
}

void gapTests (const juce::File&)
{
    patchFileTests();
    appWindowTests();
    morphAutomationTests();
    SQN_COVERS_END ();
    std::printf ("ui tests: package 2 gaps\n");
    persistenceTests();
    comboTests();
    aboutAndLanguageTests();
    pluginAboutTests();
    diagnosticsTests();
    keyFocusTests();
    formulaClipboardTests();
    headerAndClipLampTests();
    displayTests();
    canvasGapTests();
    curveGapTests();
    editorOpenTests();
    appRestartTests();
    macroNameTests();
    aliasTests();
    jumpTests();
}

}  // namespace

// ---- the two views (SPEC-oberflaeche section 2): default, switching, persistence, same document, the simple view's controls,
// layout at all sizes, problems stay visible.
void viewLayout (SqnEditor& ed, int w, int h, const juce::String& what)
{
    ed.setSize (w, h);
    ed.refreshNow();
    pump (50);
    juce::StringArray problems;
    checkLayout (ed, problems, what);
    collectSmallTargets (ed, problems, what);
    reportProblems (problems, what);
}

// The live line (EKG) and the canvas's moving dots run on timers that rest while they are hidden. They must start again when only a
// parent was hidden (the view switch, the canvas tab): JUCE tells a component about its own visibility, not about its parents'.
static void liveDisplaysWakeUpTests()
{
    SQN_COVERS_END ();
    using View = SqnEditor::View;
    ui::animateCurvesSetting() = true;
    ui::UserSettings::set ("view", "simple");
    SqnProcessor proc;
    proc.startChoiceDone();
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setSize (960, 600);
    ed.addToDesktop (0);
    ed.setVisible (true);
    ed.refreshNow();
    pump (50);
    auto curve = [&ed]() -> ui::CurveView& { return ed.slotList().row (0)->curveView(); };
    CHECK (ed.simpleView() != nullptr && ed.simpleView()->envelopeCurve() != nullptr && ed.simpleView()->envelopeCurve()->liveRunning());
    CHECK (! curve().liveRunning());

    // opened in Simple, then Expert: a held note draws its line
    ed.setView (View::Expert);
    CHECK (curve().liveRunning());
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    for (int i = 0; i < 20; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
        midi.clear();
        pump (20);
    }
    CHECK (curve().traceSize() > 0);

    // there and back again, and over the canvas tab
    ed.setView (View::Simple);
    CHECK (! curve().liveRunning());
    ed.setView (View::Expert);
    CHECK (curve().liveRunning());
    ed.showTab (kTabCanvas);
    CHECK (! curve().liveRunning());
    ed.showTab (0);
    CHECK (curve().liveRunning());

    // the canvas's dots (its tab stays chosen while the simple view is shown)
    ed.showTab (kTabCanvas);
    const bool dots = ed.canvasView().animating();
    CHECK (dots);
    ed.setView (View::Simple);
    CHECK (! ed.canvasView().animating());
    ed.setView (View::Expert);
    CHECK (ed.canvasView().animating());
    ui::UserSettings::set ("view", "expert");
}

// The dots on the canvas cables travel only while something sounds, and only on cables with a signal (SPEC-oberflaeche section 6).
// The rule itself is tested in core/tests/graph_test.cpp; here: a real note, the timer step, the repaints and the picture.
static void canvasFlowTests()
{
    SQN_COVERS_END ();
    ui::animateCurvesSetting() = true;
    ui::UserSettings::set ("theme", "neon-cyber");
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
    auto& ed = static_cast<SqnEditor&> (*base);
    auto& session = proc.session();
    auto& cv = ed.canvasView();

    sqn::Document d;
    const std::pair<sqn::Role, const char*> slots[] = { { sqn::Role::Osc, "sin(tau * ph)" }, { sqn::Role::Osc, "0 * sin(tau * ph)" }, { sqn::Role::Shaper, "tanh(s1 + s2)" },
                                                       { sqn::Role::Amp, "gate + (1 - gate) * exp(-t_off * 8)" } };
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    session.load (d);
    ed.setSize (960, 600);
    ed.addToDesktop (0);
    ed.setVisible (true);
    ed.showTab (kTabCanvas);
    ed.refreshNow();
    // the silent Osc goes below, so that no node hides the cable from the first Osc to the Shaper
    CHECK (proc.execute (sqn::SetNodePos { sqn::CanvasKind::Slot, d.slots[1].id, 164.0f, 260.0f, false }).ok);
    ed.refreshNow();
    cv.fitAll();
    pump (50);
    CHECK (ui::theme().signalDots && cv.animating());

    // no message loop from here on: the steps of the timer are made by hand, on a clock of our own
    double now = 1.0e6;
    cv.clockMs = [&now] { return now; };
    struct Repaints : juce::CachedComponentImage
    {
        int count = 0;
        void paint (juce::Graphics&) override {}
        bool invalidateAll() override { ++count; return false; }
        bool invalidate (const juce::Rectangle<int>&) override { ++count; return false; }
        void releaseResources() override {}
    };
    auto* repaints = new Repaints();  // owned by the component
    auto countFrom = [&]
    {
        cv.setCachedComponentImage (repaints = new Repaints());  // setting it repaints once
        repaints->count = 0;
    };
    auto picture = [&]
    {
        cv.setCachedComponentImage (nullptr);
        const auto image = cv.createComponentSnapshot (cv.getLocalBounds(), true, 1.0f);
        countFrom();
        return image;
    };
    cv.setCachedComponentImage (repaints);  // setting it repaints once
    repaints->count = 0;

    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    auto run = [&] (int blocks)
    {
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
        }
    };
    auto step = [&] (int blocks)  // audio runs, then one tick of the canvas
    {
        run (blocks);
        now += 66.0;
        cv.tickDots();
    };
    const sqn::PortRef output { sqn::CanvasKind::Output, 1, sqn::PortFn::AudioIn }, voice { sqn::CanvasKind::Output, 1, sqn::PortFn::VoiceIn };
    const auto out = [&] (int n) { return sqn::PortRef { sqn::CanvasKind::Slot, d.slots[static_cast<size_t> (n - 1)].id, sqn::PortFn::Out }; };
    const auto in = [&] (int n) { return sqn::PortRef { sqn::CanvasKind::Slot, d.slots[static_cast<size_t> (n - 1)].id, sqn::PortFn::Read }; };
    auto flows = [&] (const sqn::PortRef& from, const sqn::PortRef& to)
    {
        for (const auto& e : cv.graph().edges)
            if (e.from == from && e.to == to)
                return cv.edgeFlows (e) ? 1 : 0;
        return -1;
    };
    auto flowing = [&]
    {
        int n = 0;
        for (const auto& e : cv.graph().edges)
            n += cv.edgeFlows (e);
        return n;
    };
    // does the picture differ around the resting place of the middle dot of a cable? (a third of the way along its line)
    auto dotMoved = [&] (const juce::Image& a, const juce::Image& b, const sqn::PortRef& from, const sqn::PortRef& to)
    {
        std::vector<juce::Point<float>> line;
        for (const auto& e : cv.graph().edges)
            if (e.from == from && e.to == to)
                line = cv.cableLine (e);
        float total = 0.0f;
        for (size_t i = 1; i < line.size(); ++i)
            total += line[i - 1].getDistanceFrom (line[i]);
        float left = total / 3.0f;
        juce::Point<float> at;
        for (size_t i = 1; i < line.size(); ++i)
        {
            const float piece = line[i - 1].getDistanceFrom (line[i]);
            if (left <= piece && piece > 0.0f)
            {
                at = cv.toScreen (line[i - 1] + (line[i] - line[i - 1]) * (left / piece));
                break;
            }
            left -= piece;
        }
        bool differs = false;
        for (int x = -2; x <= 2; ++x)
            for (int y = -2; y <= 2; ++y)
                differs = differs || a.getPixelAt (juce::roundToInt (at.x) + x, juce::roundToInt (at.y) + y) != b.getPixelAt (juce::roundToInt (at.x) + x, juce::roundToInt (at.y) + y);
        return differs;
    };

    // silence: nothing moves and nothing is repainted
    const auto before = picture();
    for (int i = 0; i < 20; ++i)
        step (4);
    CHECKM (flowing() == 0 && cv.dotPhase() == 0.0f && repaints->count == 0, "silence: %d cables, %d repaints", flowing(), repaints->count);

    // a held note
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
    for (int i = 0; i < 8; ++i)
        step (13);
    CHECK (flows (out (1), in (3)) == 1 && flows (out (3), output) == 1 && flows (out (4), voice) == 1);
    CHECK (flows (out (2), in (3)) == 0);  // this Osc is silent
    CHECK (cv.dotPhase() > 0.0f && repaints->count >= 8);
    const auto held = picture();
    CHECK (dotMoved (before, held, out (1), in (3)));
    CHECK (! dotMoved (before, held, out (2), in (3)));

    // released: the tail still moves
    midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
    step (13);
    step (13);
    sqn::LiveState s;
    CHECK (proc.liveSnapshot().read (s) && s.count == 1 && s.voice[0].gate == 0);
    CHECK (flows (out (1), in (3)) == 1 && flows (out (3), output) == 1);

    // the end: all at rest after one last repaint, then nothing
    run (600);
    CHECK (proc.liveSnapshot().read (s) && s.count == 0);
    repaints->count = 0;
    now += 66.0;
    cv.tickDots();
    CHECK (flowing() == 0 && cv.dotPhase() == 0.0f && repaints->count == 1);
    for (int i = 0; i < 20; ++i)
        step (4);
    CHECKM (repaints->count == 1, "%d repaints in silence", repaints->count);
    int differing = 0;
    CHECKM (sameImage (before, picture(), &differing), "after the note the canvas differs in %d pixels from before", differing);

    // the host stops calling the plugin while a note is held: the last snapshot stays, the dots come to rest after the hold time
    midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
    step (13);
    CHECK (flowing() > 0);
    now += 100.0;
    cv.tickDots();
    CHECK (flowing() > 0);
    now += 100.0;
    cv.tickDots();
    CHECK (flowing() == 0);

    // the setting "Kurven animieren" off: at rest with a sounding voice
    step (13);
    CHECK (flowing() > 0);
    ed.applySettingsChoice (20);
    CHECK (! ui::animateCurvesSetting() && flowing() == 0 && cv.dotPhase() == 0.0f && ! cv.animating());
    step (13);
    CHECK (flowing() == 0);
    CHECK (sameImage (before, picture(), &differing));
    ed.applySettingsChoice (20);
    CHECK (cv.animating());
    step (13);
    CHECK (flowing() > 0);
    cv.setCachedComponentImage (nullptr);
    ed.removeFromDesktop();
}

static void viewTests()
{
    SQN_COVERS_END ();
    using ui::Text;
    using ui::tr;
    using View = SqnEditor::View;
    using S = sqn::Setting;
    ui::UserSettings::set ("theme", "neon-cyber");
    ui::UserSettings::set ("zoom", "");
    ui::UserSettings::set ("view", "");
    SqnEditor::setDefaultViewForTests (View::Simple);  // the real default

    // the default: nothing stored (a new user, or one from before the views existed) or a damaged value
    CHECK (SqnEditor::storedView() == View::Simple);
    ui::UserSettings::set ("view", "nonsense");
    CHECK (SqnEditor::storedView() == View::Simple);
    ui::UserSettings::set ("view", "");

    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        ed.setSize (960, 600);
        ed.refreshNow();
        CHECK (ed.view() == View::Simple && ed.simpleView() != nullptr);
        CHECK (! ed.slotViewport().isVisible() && ! ed.headerButton (2).isVisible());  // no slots, no formula reference
        CHECK (ed.viewButtonForTest().isVisible() && ed.viewButtonForTest().getButtonText() == tr (Text::header_view_expert));
        CHECK (ed.viewButtonForTest().getWantsKeyboardFocus() && ed.viewButtonForTest().getTooltip().isNotEmpty());
        CHECK (ed.statusText() == tr (Text::simple_all_ok));
        for (int i = 0; i < 2; ++i)  // the switch must not squeeze the master's readout, in either view, at the default size
        {
            ed.setView (i == 0 ? View::Expert : View::Simple);
            ed.setSize (960, 600);
            const auto* master = ed.masterForTest().slider();
            CHECKM (ed.masterForTest().getWidth() >= 106, "master only %d wide (%s)", ed.masterForTest().getWidth(), i == 0 ? "expert" : "simple");
            CHECK (master != nullptr);
        }

        // switching changes nothing but the view: no edit, no undo step, the same host state and parameter values
        auto values = [&proc]
        {
            std::vector<float> v;
            for (auto* p : proc.getParameters())
                v.push_back (p->getValue());
            return v;
        };
        CHECK (session.execute (sqn::SetSetting { S::GlideTime, 0.2 }).ok);  // one edit to undo, one to redo
        CHECK (session.execute (sqn::SetSetting { S::Unison, 3.0 }).ok);
        proc.undo();
        ed.refreshNow();
        const auto patch = session.save();
        const auto state = stateOf (proc);
        const auto params = values();
        for (int i = 0; i < 3; ++i)
        {
            ed.viewButtonForTest().onClick();
            ed.refreshNow();
            pump (20);
            CHECK (ed.view() == (i % 2 == 0 ? View::Expert : View::Simple));
            CHECK (session.save() == patch && stateOf (proc) == state && values() == params);
            CHECK (session.canUndo() && session.canRedo());
        }
        CHECK (ed.view() == View::Expert && ed.simpleView() == nullptr && ed.slotViewport().isVisible() && ed.headerButton (2).isVisible());
        CHECK (ed.viewButtonForTest().getButtonText() == tr (Text::header_view_simple));
        CHECK (stateOf (proc).find ("\"view\"") == std::string::npos);

        // remembered: a new editor shows what was chosen last
        CHECK (ui::UserSettings::get ("view") == "expert");
        {
            SqnProcessor other;
            other.startChoiceDone();
            std::unique_ptr<juce::AudioProcessorEditor> b2 (other.createEditor());
            CHECK (static_cast<SqnEditor&> (*b2).view() == View::Expert);
        }
        // by keyboard: Return on the focused button
        static_cast<juce::Component&> (ed.viewButtonForTest()).keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
        pumpUntil ([&ed] { return ed.view() == View::Simple; }, 1000);
        CHECK (ed.view() == View::Simple && ui::UserSettings::get ("view") == "simple");
    }

    // the controls: only what changes something looks usable
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        ed.setSize (960, 600);
        ed.refreshNow();
        auto* v = ed.simpleView();
        CHECK (v != nullptr);
        if (v == nullptr)
            return;
        // as shipped, Init has two macros to turn and no hint
        for (int i = 0; i < sqn::kNumMacros; ++i)
            CHECK (v->macroUsed (i) == (i < 2) && v->macro (i).isEnabled() == (i < 2));
        CHECK (v->macroHintText().isEmpty() && ! session.document().macros[0].name.empty());
        loadInitWithoutMacros (proc);
        ed.refreshNow();
        for (int i = 0; i < sqn::kNumMacros; ++i)
        {
            CHECK (! v->macroUsed (i) && ! v->macro (i).isEnabled());
            std::vector<std::pair<juce::String, int>> found;  // no knobs here, so no learn mode
            collectItems (v->macro (i).buildContextMenu(), found);
            CHECK (std::none_of (found.begin(), found.end(), [] (const auto& it) { return it.second == 22; }));
        }
        CHECK (v->macroHintText() == tr (Text::simple_macros_none));
        CHECK (! v->xy().isVisible());
        CHECK (! v->setting (S::FilterType)->isEnabled() && ! v->setting (S::FilterResonance)->isEnabled());  // Init has no filter
        CHECK (v->setting (S::GlideTime)->isEnabled());
        CHECK (v->envelopeCurve() != nullptr && v->envelopeCurve()->isReadOnly() && v->waveCurve() != nullptr);
        {
            const bool synced = session.document().setting (S::DelaySync) >= 0.5;  // only the time that counts is shown
            CHECK ((v->setting (S::DelayNote) != nullptr) == synced && (v->setting (S::DelayTimeMs) != nullptr) == ! synced);
        }
        CHECK (v->setting (S::ReverbPredelay) == nullptr);  // left to the expert view

        // an effect control on a macro: the macro wakes up, turning it moves the control, without band or note
        CHECK (session.execute (sqn::BindEffectMacro { static_cast<int> (sqn::effectOf (S::ReverbMix)), 2, 0.0f, 1.0f }).ok);
        ed.refreshNow();
        CHECK (v->macroUsed (2) && v->macro (2).isEnabled() && ! v->macro (0).isEnabled() && v->macroHintText().isEmpty());
        auto* mix = v->setting (S::ReverbMix);
        CHECK (mix->isBound() && ! mix->slider()->isEnabled() && ! mix->rangeBand().isVisible() && mix->automationHintText().isEmpty());
        v->macro (2).sliderRef().setValue (0.75, juce::sendNotificationSync);
        ed.refreshNow();
        CHECK (std::abs (mix->slider()->getValue() - 0.75) < 0.001);
        CHECK (std::abs (session.document().macros[2].value - 0.75f) < 0.001f);
        // a formula that reads a macro and the XY position
        const auto id = session.document().slots[0].id;
        CHECK (session.execute (sqn::makeFormulaEdit (session.document(), id, "m5 * xy_x")).ok);
        ed.refreshNow();
        CHECK (v->macroUsed (4) && v->xy().isVisible() && ! v->xy().getBounds().isEmpty());

        // the same settings as in the expert view: a slider of the simple view edits the patch, undoable
        v->setting (S::GlideTime)->slider()->setValue (0.3, juce::sendNotificationSync);
        CHECK (std::abs (session.document().setting (S::GlideTime) - 0.3) < 0.001);

        // layout: every size, zoom and theme, with the XY pad, bound macros and the status of a problem
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
        {
            ed.themeManager().select (theme);
            for (int zoom : { 100, 150, 200 })
            {
                ed.setZoomPercent (zoom);
                for (const auto& size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600), juce::Point<int> (1400, 900) })
                {
                    viewLayout (ed, size.x, size.y, juce::String ("simple ") + theme + " " + juce::String (zoom) + " % " + juce::String (size.x) + "x" + juce::String (size.y));
                    v = ed.simpleView();
                    auto* port = v->findParentComponentOfClass<juce::Viewport>();
                    CHECK (port != nullptr && v->getHeight() <= port->getHeight() && ! port->getVerticalScrollBar().isVisible());  // one screen
                }
            }
            ed.setZoomPercent (100);
        }
        ed.themeManager().select ("neon-cyber");
        juce::StringArray missing;
        collectMissingTooltips (ed, missing);
        for (auto& m : missing)
            std::printf ("  TOOLTIP %s\n", m.toRawUTF8());
        CHECKM (missing.isEmpty(), "%d controls without a tooltip", missing.size());

        // the language change reaches the simple view
        ui::setLangEnvIgnoredForTests (true);
        const auto before = ui::langChoice();
        for (auto choice : { ui::LangChoice::En, ui::LangChoice::De })
        {
            ui::setLangChoice (choice);
            viewLayout (ed, 800, 500, choice == ui::LangChoice::En ? "simple en 800x500" : "simple de 800x500");
            CHECK (ed.viewButtonForTest().getTooltip() == tr (Text::header_view_to_expert_tooltip));
        }
        ui::setLangChoice (before);
        ui::setLangEnvIgnoredForTests (false);
    }

    // problems stay visible, with the way to the expert view
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        ui::UserSettings::set ("view", "simple");
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        ed.setSize (800, 500);
        ed.refreshNow();
        CHECK (! ed.showExpertButtonForTest().isVisible());
        const sqn::SlotId amp = session.document().slots[0].id;

        CHECK (session.execute (sqn::makeFormulaEdit (session.document(), amp, "min(t * 200, 1")).ok);
        pump (50);
        ed.refreshNow();
        CHECK (ed.statusText() == tr (Text::simple_error));
        CHECK (ed.showExpertButtonForTest().isVisible() && ed.showExpertButtonForTest().getTooltip().isNotEmpty());
        viewLayout (ed, 800, 500, "simple error");
        const auto patch = session.save();
        ed.showExpertButtonForTest().onClick();
        ed.refreshNow();
        CHECK (ed.view() == View::Expert && ed.currentTab() == 0 && session.save() == patch);
        CHECK (! ed.showExpertButtonForTest().isVisible());
        ed.setView (View::Simple);

        // SQN-P040: Amp cannot fall
        CHECK (session.execute (sqn::makeFormulaEdit (session.document(), amp, "0.5")).ok);
        ed.refreshNow();
        CHECK (session.status().ampNoRelease && ed.showExpertButtonForTest().isVisible() && ed.statusText().contains ("SQN-P040") && ed.statusHelpVisible());
        viewLayout (ed, 800, 500, "simple amp warning");

        // a patch error: no Osc slot
        auto d = session.document();
        d.slots.erase (std::remove_if (d.slots.begin(), d.slots.end(), [] (const sqn::SlotDoc& s) { return s.role == sqn::Role::Osc; }), d.slots.end());
        CHECK (session.execute (sqn::makeSetPatch (d)).ok);
        ed.refreshNow();
        CHECK (! session.status().patch.empty() && ed.showExpertButtonForTest().isVisible() && ed.statusHelpVisible());
    }

    // the standalone app, keyboard shown: everything on one screen; at the minimum size only the dice are below it
    {
        SqnProcessor proc;
        proc.startChoiceDone();
        proc.prepareToPlay (48000.0, 256);
        proc.setAppMode (true);
        ui::UserSettings::set ("view", "simple");
        ui::UserSettings::set ("app_show_keyboard", "1");
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECK (proc.session().execute (sqn::SetSetting { S::ReverbOn, 1.0 }).ok);
        for (const auto& size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600) })
        {
            viewLayout (ed, size.x, size.y, "simple app " + juce::String (size.x) + "x" + juce::String (size.y));
            auto* v = ed.simpleView();
            auto* port = v != nullptr ? v->findParentComponentOfClass<juce::Viewport>() : nullptr;
            if (size.y > 500)
            {
                CHECKM (port != nullptr && v->getHeight() <= port->getHeight() && ! port->getVerticalScrollBar().isVisible(), "the app scrolls: %d in %d", v != nullptr ? v->getHeight() : 0, port != nullptr ? port->getHeight() : 0);
            }
            else
            {
                // macros and sound controls fit as before; the two dice rows follow below them
                CHECKM (port != nullptr && v->dice().getY() >= port->getHeight() - 8 && v->getHeight() - v->dice().getHeight() - 6 <= port->getHeight()
                            && v->dice().getBottom() <= v->getHeight(),
                        "dice at %d..%d, view %d, port %d", v->dice().getY(), v->dice().getBottom(), v->getHeight(), port != nullptr ? port->getHeight() : 0);
            }
        }
    }

    // a new instance in the simple view still asks what to start with
    {
        SqnProcessor proc;
        ui::UserSettings::set ("view", "");
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        ed.setSize (960, 600);
        ed.refreshNow();
        CHECK (ed.view() == View::Simple && ed.templatePicker() != nullptr);
        if (ed.templatePicker() != nullptr)
        {
            auto* port = ed.simpleView()->findParentComponentOfClass<juce::Viewport>();  // the picker lies over the view
            CHECK (port != nullptr && ed.getIndexOfChildComponent (ed.templatePicker()) > ed.getIndexOfChildComponent (port));
            CHECK (ed.templatePicker()->choose (0));
            pump (50);
            ed.refreshNow();
            CHECK (ed.templatePicker() == nullptr && ed.view() == View::Simple);
        }
    }

    ui::UserSettings::set ("view", "");
    SqnEditor::setDefaultViewForTests (View::Expert);
}

#if defined(SQN_DEV_TOOLS)
// The developer test window: always on top, shows the protocol rows, writes ok/nok and notes back, one window per process,
// closing only hides it, a change of the file by somebody else is not overwritten.
static void testWindowTests()
{
    SQN_COVERS ("P2-6.20");
    const auto dir = juce::File (std::getenv ("SQN_USER_DIR")).getChildFile ("testwin-docs");
    dir.deleteRecursively();
    dir.createDirectory();
    const juce::String doc = juce::String::fromUTF8 (
        "# Testprotokoll Phase 1\n\n## A\n\n| Nr | Schritt | Erwartet | Ergebnis | Notiz |\n| -- | -- | -- | -- | -- |\n| 1.1 | alt | x | ok | |\n");
    const juce::String doc2 = juce::String::fromUTF8 (
        "# Testprotokoll Phase 2\n\nText \xc3\xa4\xc3\xb6\xc3\xbc bleibt.\n\n## Themes\n\n"
        "| Nr  | Schritt            | Erwartet       | Ergebnis | Notiz |\n| --- | ------------------ | -------------- | -------- | ----- |\n"
        "| 3.1 | Theme wechseln     | Farben \xc3\xa4ndern |          |       |\n"
        "| 3.2 | Glow aus           | kein Leuchten  |          |       |\n");
    CHECK (dir.getChildFile ("TESTPROTOKOLL-phase1.md").replaceWithText (doc));
    const auto f2 = dir.getChildFile ("TESTPROTOKOLL-phase2.md");
    CHECK (f2.replaceWithText (doc2));

    CHECK (ui::dev::TestWindow::instance() == nullptr);
    auto& w = ui::dev::TestWindow::show (dir);
    pump (100);
    CHECK (&w == ui::dev::TestWindow::instance());
    CHECK (w.isAlwaysOnTop());
    CHECK (w.isVisible());
    CHECK (w.currentFile().getFileName() == "TESTPROTOKOLL-phase2.md");  // the newest one
    CHECK (w.rowCount() == 2 && w.row (0).nr == "3.1");

    w.setResult (0, "ok");  // saved at once
    juce::String disk = f2.loadFileAsString();
    CHECK (disk.contains ("| 3.1 | Theme wechseln     | Farben \xc3\xa4ndern | ok       |       |") || disk.contains (juce::CharPointer_UTF8 ("| ok ")));
    CHECK (disk.startsWith ("# Testprotokoll Phase 2"));
    CHECK (disk.contains (juce::CharPointer_UTF8 ("Text \xc3\xa4\xc3\xb6\xc3\xbc bleibt.")));
    w.setNote (1, juce::CharPointer_UTF8 ("Leuchten bleibt \xc3\xbc" "brig"));
    w.setResult (1, "nok");
    w.flush();
    disk = f2.loadFileAsString();
    CHECK (disk.contains (juce::CharPointer_UTF8 ("Leuchten bleibt \xc3\xbc" "brig")) && disk.contains ("nok"));
    CHECK (w.row (1).result == "nok" && w.row (0).result == "ok");

    // somebody else edits the file while the window is open: the window takes it over
    f2.replaceWithText (disk.replace ("| nok ", "| ok  "));
    w.reload();
    CHECK (w.row (1).result == "ok");

    // closing hides, does not delete; show again brings the same window back
    w.closeButtonPressed();
    CHECK (!w.isVisible());
    CHECK (&ui::dev::TestWindow::show (dir) == &w && w.isVisible() && w.isAlwaysOnTop());

    // the gear menu has the entry in a developer build
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (openEditor (proc));
        auto& ed = static_cast<SqnEditor&> (*base);
        const auto menu = ed.buildSettingsMenu();
        juce::PopupMenu::MenuItemIterator it (menu);
        bool found = false;
        while (it.next())
            found = found || it.getItem().itemID == 100;
        CHECK (found);
    }
}

// The dev mailbox (DevMailbox.h): what tools/live-test/run.py uses to do what Live cannot (rename a knob, bind a macro, load a patch)
// and to read what the plug-in did with the host's automation. Only in a developer build.
static void devMailboxTests (const juce::File& root)
{
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    loadInitWithoutMacros (proc);
    auto& mb = proc.devMailbox();
    auto cmd = [&] (const juce::String& json) { return mb.handle (juce::JSON::parse (json)); };
    auto ok = [] (const juce::var& r) { return static_cast<bool> (r.getProperty ("ok", false)); };
    auto block = [&]
    {
        juce::AudioBuffer<float> b (2, 128);
        juce::MidiBuffer m;
        proc.processBlock (b, m);
    };

    CHECK (ok (cmd ("{\"cmd\":\"ping\"}")));
    CHECK (! ok (cmd ("{\"cmd\":\"nonsense\"}")));
    CHECK (! ok (cmd ("{}")));

    // renaming: the host parameter changes its name, an empty name goes back
    CHECK (ok (cmd ("{\"cmd\":\"rename\",\"knob\":\"k1\",\"name\":\"Cutoff\"}")));
    CHECK (proc.hostParamName ("k1") == "Cutoff");
    auto st = cmd ("{\"cmd\":\"state\"}");
    CHECK (ok (st) && st.getProperty ("knob_names", {}).size() == 1 && st.getProperty ("knob_names", {})[0].getProperty ("name", {}).toString() == "Cutoff");
    CHECK (ok (cmd ("{\"cmd\":\"rename\",\"knob\":1,\"name\":\"\"}")));
    CHECK (proc.hostParamName ("k1").equalsIgnoreCase ("k1"));
    CHECK (! ok (cmd ("{\"cmd\":\"rename\",\"knob\":\"k99\",\"name\":\"x\"}")));

    // binding, effect switches and the tail
    CHECK (ok (cmd ("{\"cmd\":\"bind\",\"knob\":\"k1\",\"macro\":\"m1\"}")));
    st = cmd ("{\"cmd\":\"state\"}");
    CHECK (st.getProperty ("macro_bindings", {}).size() == 1 && static_cast<int> (st.getProperty ("macro_bindings", {})[0].getProperty ("macro", 0)) == 1);
    CHECK (ok (cmd ("{\"cmd\":\"set_param\",\"id\":\"fx_reverb_on\",\"norm\":1}")));
    CHECK (ok (cmd ("{\"cmd\":\"bind_fx\",\"id\":\"fx_reverb_mix\",\"macro\":\"m2\"}")));
    st = cmd ("{\"cmd\":\"state\"}");
    CHECK (std::abs (static_cast<double> (st.getProperty ("effects", {}).getProperty ("fx_reverb_on", 0.0)) - 1.0) < 1.0e-9);
    CHECK (st.getProperty ("fx_bindings", {}).size() == 1);
    CHECK (! ok (cmd ("{\"cmd\":\"set_param\",\"id\":\"nope\",\"norm\":1}")));
    CHECK (! ok (cmd ("{\"cmd\":\"bind_fx\",\"id\":\"nope\",\"macro\":\"m2\"}")));

    // the host moves the bound knob: ignored, and the mailbox sees the report (the moment the status message would show)
    SqnParam* hk1 = nullptr;
    for (auto* hp : proc.hostParams())
        if (hp->spec.kind == sqn::HostParamKind::Knob && hp->spec.index == 0)
            hk1 = hp;
    CHECK (hk1 != nullptr);
    if (hk1 != nullptr)
    {
        block();
        proc.serviceIgnoredAutomation (juce::Time::getMillisecondCounterHiRes() + 1000.0);
        cmd ("{\"cmd\":\"clear_ignored\"}");
        hk1->setValueNotifyingHost (0.9f);
        block();
        proc.serviceIgnoredAutomation (juce::Time::getMillisecondCounterHiRes() + 100000.0);
        st = cmd ("{\"cmd\":\"state\"}");
        CHECK (st.getProperty ("ignored", {}).size() == 1);
        CHECK (static_cast<int> (st.getProperty ("ignored", {})[0].getProperty ("index", -1)) == 0);
        CHECK (static_cast<int> (st.getProperty ("ignored", {})[0].getProperty ("macro", -1)) == 1);
        CHECK (! static_cast<bool> (st.getProperty ("ignored", {})[0].getProperty ("effect", true)));
    }
    CHECK (ok (cmd ("{\"cmd\":\"unbind\",\"knob\":\"k1\"}")));

    // a patch file: inside the repository, yes; anywhere else, no
    CHECK (ok (cmd ("{\"cmd\":\"load_patch\",\"path\":\"" + root.getChildFile ("presets/factory/pad.sqnpatch").getFullPathName().replace ("\\", "\\\\") + "\"}")));
    CHECK (juce::String (proc.session().document().name).containsIgnoreCase ("pad"));
    CHECK (! ok (cmd ("{\"cmd\":\"load_patch\",\"path\":\"/etc/hosts\"}")));

    // the folder: inert without dev/commands; a command file there is answered by the processor's own timer
    const auto dev = ui::dev::DevMailbox::folder();
    dev.deleteRecursively();
    CHECK (! dev.getChildFile ("commands").isDirectory());
    dev.getChildFile ("commands").createDirectory();
    CHECK (dev.getChildFile ("commands").getChildFile ("t1.json").replaceWithText ("{\"cmd\":\"ping\"}"));
    const auto answer = dev.getChildFile ("results").getChildFile ("t1.json");
    for (int i = 0; i < 40 && ! answer.existsAsFile(); ++i)
        pump (50);
    CHECK (answer.existsAsFile());
    const auto reply = juce::JSON::parse (answer);
    CHECK (ok (reply) && reply.getProperty ("id", {}).toString() == "t1");
    CHECK (! dev.getChildFile ("commands").getChildFile ("t1.json").existsAsFile());
    dev.getChildFile ("commands").getChildFile ("t2.json").replaceWithText ("not json");
    const auto answer2 = dev.getChildFile ("results").getChildFile ("t2.json");
    for (int i = 0; i < 40 && ! answer2.existsAsFile(); ++i)
        pump (50);
    CHECK (answer2.existsAsFile() && ! ok (juce::JSON::parse (answer2)));
    dev.deleteRecursively();
}
#endif

// ---- Package 4: the library (blocks and whole sounds), "Anhören", newer versions, the user's Blocks folder, block completion.
namespace
{
// The built-in heartbeat under another id (and version, roles), as a file of the person.
juce::String libUserBlock (const std::string& id, int version, const char* roles = "[\"amp\"]", int maxHz = 400)
{
    auto s = juce::String::fromUTF8 (sqn::builtinBlockFile ("heartbeat"));
    s = s.replace ("\"id\": \"heartbeat\"", "\"id\": \"" + juce::String (id) + "\"").replace ("\"version\": 1", "\"version\": " + juce::String (version));
    s = s.replace ("\"roles\": [\"amp\"]", "\"roles\": " + juce::String (roles)).replace ("\"maxFrequencyHz\": 400", "\"maxFrequencyHz\": " + juce::String (maxHz));
    s = s.replace ("Herzschlag", "Eigenpuls " + juce::String (id)).replace ("\"Heartbeat\"", "\"Own pulse " + juce::String (id) + "\"");
    if (juce::String (roles).contains ("gate"))
        s = s.replace ("\"insert\": {", "\"insert\": {\"gate\": \"heartbeat({rate}, {width})\", ");
    return s.replace ("heartbeat(", juce::String (id) + "(");
}

sqn::Document libDocument (std::initializer_list<std::pair<sqn::Role, const char*>> slots)
{
    sqn::Document d;
    d.name = "Library test";
    for (const auto& [role, formula] : slots)
    {
        sqn::SlotDoc s;
        s.id = d.nextSlotId++;
        s.role = role;
        s.formula = formula;
        d.slots.push_back (s);
    }
    return d;
}

struct LibraryRig
{
    SqnProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base;
    SqnEditor* ed = nullptr;
    explicit LibraryRig (const sqn::Document* d = nullptr)
    {
        proc.prepareToPlay (48000.0, 256);
        if (d != nullptr)
            CHECK (proc.session().load (*d).ok);
        base.reset (openEditor (proc));
        ed = static_cast<SqnEditor*> (base.get());
        ed->setSize (960, 600);
        ed->refreshNow();
    }
    ui::LibraryPanel* open()
    {
        ed->openLibrary();
        pump (30);
        return ed->libraryPanel();
    }
    const std::string& formula (int slot) { return proc.session().document().slots[static_cast<size_t> (slot)].formula; }
    float block (juce::AudioBuffer<float>& b)
    {
        juce::MidiBuffer midi;
        b.clear();
        proc.processBlock (b, midi);
        return b.getMagnitude (0, b.getNumSamples());
    }
};

void press (juce::Button* b)
{
    CHECK (b != nullptr && b->isEnabled());
    if (b != nullptr && b->onClick)
        b->onClick();
    pump (30);
}

int countRows (ui::LibraryPanel& lib, ui::LibraryPanel::RowInfo::Kind kind)
{
    int n = 0;
    for (int i = 0; i < lib.rowCount(); ++i)
        n += lib.rowInfo (i).kind == kind ? 1 : 0;
    return n;
}
}

static void libraryTests()
{
    SQN_COVERS_END ();
    std::printf ("ui tests: library\n");
    using ui::Text;
    using ui::tr;
    using Kind = ui::LibraryPanel::RowInfo::Kind;
    const bool de = ui::lang() == sqn::Lang::De;
    const auto blocksDir = ui::blocksFolder();
    blocksDir.deleteRecursively();

    // ---- every built-in sound and block is listed, and its help opens from the library; no candidate is in the plugin
    {
        LibraryRig rig (nullptr);
        auto& ed = *rig.ed;
        auto* lib = rig.open();
        CHECK (lib != nullptr);
        if (lib == nullptr)
            return;
        CHECK (countRows (*lib, Kind::Sound) == (int) sqn::embeddedSoundIds().size() && sqn::embeddedSoundIds().size() == 23);
        int pages = 0;
        for (int i = 0; i < lib->rowCount(); ++i)
        {
            const auto info = lib->rowInfo (i);
            if (info.kind != Kind::Block && info.kind != Kind::Sound)
                continue;
            auto* button = lib->helpButton (i);
            // every block has a page; of the whole sounds the science pack has one, the start templates do not
            CHECK ((button != nullptr) == (info.kind == Kind::Block || sqn::findTemplate (info.id) == nullptr));
            if (button == nullptr)
                continue;
            ++pages;
            press (button);
            auto* help = ed.helpPanel();
            CHECK (help != nullptr && help->currentFile() == info.help && ed.libraryPanel() == lib);
            ed.closeHelp();
        }
        CHECK (pages == (int) sqn::BlockLibrary::builtin().blocks().size() + 13);
        CHECK (ed.showHelpPage ("blocks/index.md") && ed.showHelpPage ("sounds/index.md") && ed.showHelpPage ("blocks/fmbell.md"));
        ed.closeHelp();
        int embedded = 0;
        for (int i = 0; i < sqn_help::kPageCount; ++i)
        {
            const std::string file = sqn_help::kPages[i].file;
            if (file.rfind ("blocks/", 0) != 0 && file.rfind ("sounds/", 0) != 0)
                continue;
            ++embedded;
            const auto id = file.substr (7, file.size() - 10);
            CHECK (id == "index" || (file[0] == 'b' ? sqn::BlockLibrary::builtin().get (id) != nullptr : sqn::findSound (id) != nullptr));
        }
        CHECK (embedded == 2 * ((int) sqn::BlockLibrary::builtin().blocks().size() + 1 + 13 + 1));
        CHECK (! ed.showHelpPage ("blocks/nothing.md") && ! ed.showHelpPage ("block/nothing.md") && ! ed.showHelpPage ("sounds/nothing.md"));
        ed.closeLibrary();
    }
    blocksDir.deleteRecursively();

    // ---- entry points, the list, the role filter, insert and load with one undo step
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        auto& ed = *rig.ed;
        CHECK (ed.libraryPanel() == nullptr);
        CHECK (! blocksDir.exists());  // opening the editor writes nothing
        CHECK (ed.slotList().libraryButton().isVisible() && ed.slotList().libraryButton().getButtonText() == tr (Text::lib_button));
        press (&ed.slotList().libraryButton());
        auto* lib = ed.libraryPanel();
        CHECK (lib != nullptr);
        if (lib == nullptr)
            return;
        CHECK (blocksDir.getChildFile ("README.txt").existsAsFile());
        CHECK (countRows (*lib, Kind::Block) == (int) sqn::BlockLibrary::builtin().blocks().size() && countRows (*lib, Kind::Sound) == (int) sqn::builtinSounds().size() && countRows (*lib, Kind::Note) == 0);
        CHECK (ed.slotViewport().getParentComponent()->getBounds().getCentre().getDistanceFrom (lib->getBounds().getCentre()) < 4);  // it takes the slot column
        const int heart = lib->findRow ("heartbeat"), soft = lib->findRow ("softclip"), siren = lib->findRow ("siren");
        CHECK (heart >= 0 && soft >= 0 && siren >= 0);
        CHECK (lib->rowInfo (heart).name == juce::String::fromUTF8 (de ? "Herzschlag" : "Heartbeat"));
        CHECK (lib->rowInfo (heart).detail == juce::String::fromUTF8 (sqn::BlockLibrary::builtin().get ("heartbeat")->tooltip.in (ui::lang()).c_str()));
        // slot 1 is the Amp: the heartbeat fits, the shaper block does not and says why
        CHECK (lib->targetBox().getSelectedId() == 1 && lib->rowInfo (heart).reason.isEmpty());
        CHECK (lib->rowInfo (soft).reason == tr (Text::lib_wrong_role, { { "role", ui::roleDisplayName (sqn::Role::Amp) }, { "roles", ui::roleDisplayName (sqn::Role::Shaper) } }));
        CHECK (! lib->useButton (soft)->isEnabled() && ! lib->clickRow (soft) && rig.formula (0) == "gate");
        CHECK (lib->rowInfo (siren).reason.isEmpty());  // a whole sound replaces the patch: it always fits
        lib->targetBox().setSelectedId (2, juce::sendNotificationSync);
        CHECK (lib->rowInfo (heart).reason.isNotEmpty() && ! lib->useButton (heart)->isEnabled());
        lib->targetBox().setSelectedId (1, juce::sendNotificationSync);
        // category filter
        lib->categoryBox().setSelectedId (2 + (int) sqn::BlockCategory::Physics, juce::sendNotificationSync);
        CHECK (lib->findRow ("heartbeat") < 0 && lib->findRow ("gravity") >= 0 && lib->findRow ("piano") >= 0);
        lib->categoryBox().setSelectedId (1, juce::sendNotificationSync);

        // insert: the call with knobs, one undo step, the library closes, the status line says so
        const auto before = rig.proc.session().document();
        press (lib->useButton (lib->findRow ("heartbeat")));
        CHECK (ed.libraryPanel() == nullptr);
        CHECK (juce::String (rig.formula (0)).startsWith ("heartbeat(k1, k2)"));
        CHECK (rig.proc.session().status().ok() && rig.proc.session().document().blocks.size() == 1);
        CHECK (ed.statusText().contains (juce::String::fromUTF8 (de ? "Herzschlag" : "Heartbeat")) && ed.statusText().contains ("s1"));
        ed.undo();
        CHECK (rig.proc.session().document() == before && ! rig.proc.session().canUndo());

        // a click on the row does the same
        lib = rig.open();
        CHECK (lib->clickRow (lib->findRow ("heartbeat")));
        pump (30);
        CHECK (juce::String (rig.formula (0)).startsWith ("heartbeat(") && ed.libraryPanel() == nullptr);
        ed.undo();

        // a whole sound loads like a template, one undo step
        lib = rig.open();
        press (lib->useButton (lib->findRow ("siren")));
        CHECK (ed.libraryPanel() == nullptr && rig.proc.session().document().name == sqn::findSound ("siren")->doc.name);
        CHECK (rig.proc.session().status().ok());
        ed.undo();
        CHECK (rig.proc.session().document() == before);

        // Cmd/Ctrl+B opens and closes, Escape closes, the preset menu has the entry, the close button works
        const juce::KeyPress cmdB ('b', juce::ModifierKeys::commandModifier, 0);
        CHECK (ed.keyPressed (cmdB) && ed.libraryPanel() != nullptr);
        CHECK (ed.keyPressed (cmdB) && ed.libraryPanel() == nullptr);
        rig.open();
        CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
        pump (30);
        CHECK (ed.libraryPanel() == nullptr);
        ed.applyPresetChoice (SqnEditor::kLibraryMenuId);
        CHECK (ed.libraryPanel() != nullptr);
        press (&ed.libraryPanel()->closeButton());
        CHECK (ed.libraryPanel() == nullptr);

        // the simple view has no library; the reference and the preset menu follow
        rig.open();
        ed.setView (SqnEditor::View::Simple);
        CHECK (ed.libraryPanel() == nullptr);
        ed.openLibrary();
        CHECK (ed.libraryPanel() == nullptr && ! ed.keyPressed (cmdB));
        std::vector<std::pair<juce::String, int>> items;
        collectItems (ed.buildPresetMenu(), items);
        for (const auto& [text, id] : items)
            CHECK (id != SqnEditor::kLibraryMenuId);
        ed.setView (SqnEditor::View::Expert);
    }

    // ---- the typed formula was not committed yet: the library takes it first
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        replaceFormula (*rig.ed->slotList().row (1), "sin(tau * 2 * ph)");
        CHECK (rig.open() != nullptr && rig.formula (1) == "sin(tau * 2 * ph)");
    }

    // ---- completion (F8), hover, F1 and the reference come from the block files
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        auto& ed = *rig.ed;
        auto& assist = ed.formulaAssist();
        auto& field = ed.slotList().row (0)->formulaField();
        field.grabKeyboardFocus();
        replaceFormula (*ed.slotList().row (0), "hea");
        pump (50);
        assist.update (field);
        CHECK (assist.popupVisible() && assist.completionPopup().count() == 1 && assist.completionPopup().item (0).name == "heartbeat");
        assist.acceptSelected();
        pump (ui::SlotRow::kCommitPauseMs + 200);
        CHECK (rig.formula (0) == "heartbeat(1.25, 0.035)");
        CHECK (rig.proc.session().status().ok() && rig.proc.session().document().blocks.size() == 1);
        CHECK (field.hoverTextAt (1).contains ("heartbeat(rate, width)"));
        field.setCaretPosition (2);
        CHECK (assist.handleKey (field, juce::KeyPress (juce::KeyPress::F1Key)));
        CHECK (ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == "block/heartbeat.md");
        CHECK (ed.helpPanel()->titleText().contains (juce::String::fromUTF8 (de ? "Herzschlag" : "Heartbeat")) && ed.helpPanel()->warningCount() == 0);
        shot (ed, "library-block-help");
        ed.closeHelp();
        std::vector<std::pair<juce::String, int>> items;
        collectItems (ed.buildReferenceMenu(), items);
        int blocks = 0;
        for (const auto& [text, id] : items)
            if (id >= kBlockFirstId)
            {
                ++blocks;
                const auto page = ed.referenceChoiceFile (id);
                CHECK (ed.showHelpPage (page) && ed.helpPanel()->warningCount() == 0);
            }
        CHECK (blocks == (int) sqn::BlockLibrary::builtin().blocks().size());
    }

    // ---- "Anhören": a second engine, the patch and the host stay as they are
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        auto& ed = *rig.ed;
        juce::AudioBuffer<float> buf (2, 256);
        auto* lib = rig.open();
        CHECK (! rig.proc.previewAllocated() && rig.block (buf) == 0.0f);  // nothing until the first use
        const auto doc = rig.proc.session().document();
        const bool undoable = rig.proc.session().canUndo();
        std::vector<float> values;
        for (auto* p : rig.proc.hostParams())
            values.push_back (p->get());
        const int heart = lib->findRow ("heartbeat");
        press (lib->listenButton (heart));
        CHECK (rig.proc.previewPlaying() && lib->listeningId() == "b:heartbeat");
        CHECK (lib->listenButton (heart)->getButtonText() == tr (Text::lib_stop));
        float loudest = 0.0f;
        for (int i = 0; i < 80; ++i)
            loudest = juce::jmax (loudest, rig.block (buf));
        CHECK (loudest > 0.01f && loudest < 0.9f);
        CHECK (rig.proc.session().document() == doc && rig.proc.session().canUndo() == undoable);
        for (size_t i = 0; i < values.size(); ++i)
            CHECK (juce::exactlyEqual (rig.proc.hostParams()[i]->get(), values[i]));
        press (lib->listenButton (heart));  // the second click
        CHECK (! rig.proc.previewPlaying() && lib->listeningId().empty() && lib->listenButton (heart)->getButtonText() == tr (Text::lib_listen));
        for (int i = 0; i < 20; ++i)
            rig.block (buf);
        CHECK (rig.block (buf) == 0.0f);

        // it ends on its own, and the button follows
        press (lib->listenButton (lib->findRow ("siren")));
        int blocks = 0;
        while (rig.proc.previewPlaying() && blocks < 2000)
            rig.block (buf), ++blocks;
        CHECK (blocks > 300 && blocks < 1400);  // 2 s held, release, flush
        pump (250);
        CHECK (lib->listeningId().empty());

        // another one replaces the running one; panic, closing the panel and closing the editor stop it
        press (lib->listenButton (lib->findRow ("siren")));
        press (lib->listenButton (lib->findRow ("piano")));
        CHECK (lib->listeningId() == "s:piano" && rig.proc.previewPlaying());
        ed.panic();
        CHECK (! rig.proc.previewPlaying());
        pump (250);
        CHECK (lib->listeningId().empty());  // the button noticed
        press (lib->listenButton (lib->findRow ("piano")));
        CHECK (rig.proc.previewPlaying());
        ed.closeLibrary();
        CHECK (! rig.proc.previewPlaying());
        lib = rig.open();
        press (lib->listenButton (lib->findRow ("siren")));
        CHECK (rig.proc.previewPlaying());
        rig.base.reset();
        CHECK (! rig.proc.previewPlaying());
        for (int i = 0; i < 20; ++i)
            rig.block (buf);
        CHECK (rig.block (buf) == 0.0f);
    }
    // ---- an offline render never contains it, and held notes sound the same with and without a preview asked for
    SQN_COVERS ("P3-1.8");
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig with (&d), without (&d);
        for (auto* r : { &with, &without })
        {
            r->proc.setNonRealtime (true);
            r->proc.prepareToPlay (48000.0, 256);
        }
        CHECK (with.proc.startPreview (sqn::findSound ("siren")->doc, 36, 2.0));
        juce::AudioBuffer<float> a (2, 256), b (2, 256);
        bool same = true;
        float peak = 0.0f;
        for (int i = 0; i < 100; ++i)
        {
            juce::MidiBuffer ma, mb;
            if (i == 0)
            {
                ma.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
                mb.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
            }
            a.clear();
            b.clear();
            with.proc.processBlock (a, ma);
            without.proc.processBlock (b, mb);
            peak = juce::jmax (peak, a.getMagnitude (0, 256));
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < 256; ++n)
                    same = same && juce::exactlyEqual (a.getSample (ch, n), b.getSample (ch, n));
        }
        CHECK (same && peak > 0.01f && ! with.proc.previewPlaying());
    }
    SQN_COVERS_END ();

    // ---- the person's folder: broken, too large and too many files; read again at every opening
    {
        blocksDir.createDirectory();
        blocksDir.getChildFile ("a-own.sqnblock").replaceWithText (libUserBlock ("ownpulse", 1));
        blocksDir.getChildFile ("b-broken.sqnblock").replaceWithText ("not json");
        blocksDir.getChildFile ("c-large.sqnblock").replaceWithText (juce::String::repeatedString (" ", 70 * 1024));
        blocksDir.getChildFile ("_vorlage.sqnblock").replaceWithText ("not json either");
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        auto* lib = rig.open();
        CHECK (countRows (*lib, Kind::Block) == (int) sqn::BlockLibrary::builtin().blocks().size() + 1 && countRows (*lib, Kind::Note) == 2);
        CHECK (lib->findRow ("ownpulse") >= 0);
        int note = -1;
        for (int i = 0; i < lib->rowCount(); ++i)
            if (lib->rowInfo (i).kind == Kind::Note && note < 0)
                note = i;
        CHECK (note >= 0 && lib->rowInfo (note).name.contains ("SQN-B") && lib->rowInfo (note).name.contains ("b-broken"));
        lib->listViewport().setViewPosition (0, 100000);
        shot (*rig.ed, "library-folder-notes");
        press (lib->useButton (note));  // "Hilfe"
        CHECK (rig.ed->helpPanel() != nullptr && juce::String (rig.ed->helpPanel()->currentFile()).startsWith ("SQN-B"));
        rig.ed->closeHelp();
        juce::File opened;
        lib->openFolder = [&] (const juce::File& f) { opened = f; };
        press (&lib->folderButton());
        CHECK (opened == blocksDir);
        rig.ed->closeLibrary();

        {
            auto longOne = libUserBlock ("longtext", 1);
            const auto longText = juce::String::repeatedString ("sehr lang ", 12);  // 120 characters, the limit
            longOne = longOne.replace ("Zwei weiche Pulse wie ein Herz, der zweite etwas leiser.", longText).replace ("Two soft pulses like a heart, the second a bit quieter.", longText);
            blocksDir.getChildFile ("d-long.sqnblock").replaceWithText (longOne);
            lib = rig.open();
            rig.ed->setSize (800, 500);
            rig.ed->refreshNow();
            const int row = lib->findRow ("longtext"), plain = lib->findRow ("ownpulse");
            CHECK (row >= 0 && lib->rowInfo (row).detail == longText);
            CHECK (lib->rowBounds (row).getHeight() > lib->rowBounds (plain).getHeight());
            juce::StringArray problems;
            checkLayout (*lib, problems, "library long texts");
            reportProblems (problems, "library long texts");
            rig.ed->closeLibrary();
        }

        for (int i = 0; i < 300; ++i)
            blocksDir.getChildFile ("m-" + juce::String (i).paddedLeft ('0', 3) + ".sqnblock").replaceWithText (libUserBlock ("many" + std::to_string (i), 1));
        lib = rig.open();
        CHECK (countRows (*lib, Kind::Block) == (int) sqn::BlockLibrary::builtin().blocks().size() + sqn::kMaxBlockFiles - 2);  // 256 files read, two of them unusable
        rig.ed->setSize (800, 500);
        rig.ed->refreshNow();
        CHECK (lib->listViewport().getViewedComponent()->getHeight() > lib->listViewport().getHeight());  // it scrolls
        for (const auto& f : blocksDir.findChildFiles (juce::File::findFiles, false, "*.sqnblock"))
            f.deleteFile();
    }

    // ---- a newer version: the hint in the slot, "Aktualisieren" (one undo step), F9, SQN-P044
    {
        blocksDir.createDirectory();
        const auto file = blocksDir.getChildFile ("pulse.sqnblock");
        file.replaceWithText (libUserBlock ("pulse", 1, "[\"amp\", \"gate\"]"));
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Gate, "1" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        auto& ed = *rig.ed;
        auto* lib = rig.open();
        lib->setTarget (rig.proc.session().document().slots[1].id);
        press (lib->useButton (lib->findRow ("pulse")));
        CHECK (juce::String (rig.formula (1)).contains ("pulse("));
        auto* row = ed.slotList().row (1);
        CHECK (row->updateText().isEmpty());
        const int plainHeight = row->getHeight();

        file.replaceWithText (libUserBlock ("pulse", 2, "[\"amp\", \"gate\"]"));
        lib = rig.open();
        CHECK (row->updateText() == tr (Text::lib_update_hint, { { "name", juce::String (de ? "Eigenpuls pulse" : "Own pulse pulse") } }));
        CHECK (row->getHeight() == plainHeight + ui::SlotRow::kUpdateHeight);
        CHECK (ed.slotList().row (0)->updateText().isEmpty());

        // F9: the new version into another slot asks first
        lib->setTarget (rig.proc.session().document().slots[0].id);
        const auto before = rig.proc.session().document();
        press (lib->useButton (lib->findRow ("pulse")));
        CHECK (lib->confirmShown() && lib->confirmText().contains ("pulse") && rig.proc.session().document() == before);
        shot (ed, "library-version-question");
        press (&lib->confirmNo());
        CHECK (! lib->confirmShown() && rig.proc.session().document() == before && ed.libraryPanel() == lib);
        press (lib->useButton (lib->findRow ("pulse")));
        CHECK (lib->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && ! lib->confirmShown() && ed.libraryPanel() == lib);
        press (lib->useButton (lib->findRow ("pulse")));
        press (&lib->confirmYes());
        CHECK (ed.libraryPanel() == nullptr && juce::String (rig.formula (0)).contains ("pulse("));
        CHECK (rig.proc.session().document().blocks.size() == 1 && rig.proc.session().document().blocks[0].version == 2);
        CHECK (ed.slotList().row (1)->updateText().isEmpty());
        ed.undo();
        ed.refreshNow();
        CHECK (rig.proc.session().document() == before);

        row = ed.slotList().row (1);
        CHECK (row->updateText().isNotEmpty());
        shot (ed, "library-update-hint");
        press (&row->updateButtonForTest());
        CHECK (rig.proc.session().document().blocks[0].version == 2 && rig.formula (1) == before.slots[1].formula);
        CHECK (row->updateText().isEmpty());
        ed.undo();
        ed.refreshNow();
        CHECK (rig.proc.session().document() == before && row->updateText().isNotEmpty());

        // SQN-P044: a block that makes a slow slot compute at the fast rate shows yellow, with its help page
        file.replaceWithText (libUserBlock ("fast", 1, "[\"amp\"]", 5000));
        lib = rig.open();
        press (lib->useButton (lib->findRow ("fast")));
        row = ed.slotList().row (0);
        CHECK (row->statusDot().state() == ui::StatusDot::State::Warn);
        CHECK (row->errorText().contains ("SQN-P044") && row->helpVisible());
        row->statusDot().onClick();
        CHECK (ed.statusText().contains ("SQN-P044"));
        shot (ed, "library-rate-warning");
        file.deleteFile();
    }

    // ---- conflicts: not enough free knobs changes nothing and says how many are missing
    {
        std::string sum = "0";
        for (int i = 1; i <= 63; ++i)
            sum += "+k" + std::to_string (i);
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Pitch, sum.c_str() }, { sqn::Role::Osc, "sin(tau * ph)" } });
        LibraryRig rig (&d);
        const auto before = rig.proc.session().document();
        auto* lib = rig.open();
        press (lib->useButton (lib->findRow ("heartbeat")));
        CHECK (rig.ed->libraryPanel() == lib && rig.proc.session().document() == before && ! rig.proc.session().canUndo());
        CHECK (lib->messageText().contains ("SQN-C"));
        CHECK (rig.ed->statusText() == lib->messageText());
        shot (*rig.ed, "library-conflict");
    }

    // ---- every theme, both sizes: nothing overlaps or sticks out, buttons are large enough, colours come from the theme
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } });
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
        {
            ui::UserSettings::set ("theme", theme);
            LibraryRig rig (&d);
            auto* lib = rig.open();
            for (const auto [w, h] : { std::pair<int, int> { 960, 600 }, std::pair<int, int> { 800, 500 } })
            {
                rig.ed->setSize (w, h);
                rig.ed->refreshNow();
                pump (30);
                juce::StringArray problems;
                checkLayout (*lib, problems, juce::String ("library ") + theme);
                collectSmallTargets (*lib, problems, juce::String ("library ") + theme);
                reportProblems (problems, juce::String ("library ") + theme);
                CHECK (rig.ed->getLocalBounds().contains (lib->getBounds()));
                checkAllColoursFromTheme (*rig.ed, "library");
                shot (*rig.ed, (std::string ("library-") + theme + "-" + std::to_string (w)).c_str());
            }
            // the canvas tab is wide: the library still sits in the left column
            rig.ed->showTab (kTabCanvas);
            CHECK (lib->isVisible() && lib->getRight() < rig.ed->getWidth() / 2 + 120);
            rig.ed->showTab (0);
        }
        ui::UserSettings::set ("theme", "neon-cyber");
    }
    blocksDir.deleteRecursively();
}

// ------------------------------------------------------------------------------------------------ the dice (PLAN-phase3, package 8)

namespace
{
// Waits for the dice thread and takes the result, as the processor's timer does.
bool finishThrow (SqnProcessor& proc)
{
    pumpUntil ([&proc] { proc.dice().poll(); return ! proc.dice().rolling(); }, 20000);
    pump (30);  // the dice tell the editor by a change message: deliver it before the status line is read
    return ! proc.dice().rolling();
}

struct GestureCounter : juce::AudioProcessorParameter::Listener
{
    int begun = 0, ended = 0;
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int, bool starting) override { ++(starting ? begun : ended); }
};

// A judge that keeps the dice thread busy until it is released or the job is cancelled (the safety net renders in that time).
struct GateJudge
{
    std::shared_ptr<std::atomic<bool>> open = std::make_shared<std::atomic<bool>> (false);
    std::shared_ptr<std::atomic<int>> calls = std::make_shared<std::atomic<int>> (0);
    sqn::DiceJudge judge() const
    {
        return [o = open, c = calls] (sqn::Document&, const sqn::DiceRequest&, const std::function<bool()>& cancelled)
        {
            ++*c;
            while (! o->load())
            {
                if (cancelled())
                    return sqn::DiceReject::Cancelled;
                juce::Thread::sleep (1);
            }
            return sqn::DiceReject::None;
        };
    }
};

// Never the person's trash: what the tests delete goes into a folder of the test.
struct DiceTrash : sqn::Trash
{
    juce::File dir = ui::UserSettings::folder().getChildFile ("test-trash");
    bool moveToTrash (const std::filesystem::path& p) override
    {
        dir.createDirectory();
        const juce::File f (juce::String::fromUTF8 (sqn::utf8FromPath (p).c_str()));
        return f.moveFileTo (dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension()));
    }
};

int presetFiles()
{
    return ui::UserSettings::folder().getChildFile ("Presets").findChildFiles (juce::File::findFiles, false, "*.sqnpatch").size();
}
}

// A message of the dice stands in the status line once their change message has arrived and, on a busy machine, once the progress
// line of a throw that took long has gone (it stays a moment and hides messages).
static void awaitDiceMessage (SqnEditor& ed, const char* id)
{
    pumpUntil ([&] { ed.refreshNow(); return ed.statusText().contains (id); }, 5000);
}

static void diceTests()
{
    SQN_COVERS_END ();
    std::printf ("ui tests: dice\n");
    using ui::Text;
    using ui::tr;
    using Mode = sqn::DiceMode;
    using Lock = ui::LockButton::State;
    const auto master = static_cast<size_t> (sqn::Setting::MasterGainDb);

    // ---- the tab, a throw as one undo step and one host gesture, seed, full code, history
    {
        LibraryRig rig;
        auto& ed = *rig.ed;
        auto& proc = rig.proc;
        auto& dice = proc.dice();
        ed.showTab (kTabDice);
        ed.refreshNow();
        auto& panel = ed.dicePanel();
        CHECK (panel.isShowing() || panel.isVisible());
        CHECK (panel.seedField().getText().isEmpty() && ! panel.copyButton().isEnabled());
        CHECK (! panel.previousButton().isEnabled() && ! panel.nextButton().isEnabled());
        CHECK (panel.keepButton().isVisible() && ! panel.keepButton().isEnabled() && panel.countText().isEmpty());  // the heart waits for a throw
        CHECK (dice.strength (Mode::New) == 50 && dice.strength (Mode::Mutate) == 30);

        CHECK (proc.session().execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -12.0 }).ok);
        const auto before = proc.session().document();
        panel.typeBox().setSelectedId (static_cast<int> (sqn::DiceType::Bass), juce::sendNotificationSync);
        CHECK (proc.session().document() == before);  // choosing an instrument does nothing yet

        GestureCounter gestures;
        for (auto* p : proc.hostParams())
            p->addListener (&gestures);
        press (&panel.newButton());
        CHECK (finishThrow (proc));
        for (auto* p : proc.hostParams())
            p->removeListener (&gestures);
        CHECK (gestures.begun > 0 && gestures.begun == gestures.ended);
        ed.refreshNow();
        const auto rolled = proc.session().document();
        CHECK (! (rolled == before) && rolled.dice.present && rolled.dice.type == sqn::DiceType::Bass && rolled.dice.mode == Mode::New);
        CHECK (rolled.setting (sqn::Setting::VoiceMode) == 1.0 && rolled.settings[master] == -12.0);
        CHECK (proc.session().status().ok());
        CHECK (panel.seedField().getText() == juce::String (sqn::formatDiceSeed (rolled.dice.seed)) && panel.copyButton().isEnabled());
        ed.undo();
        CHECK (proc.session().document() == before);
        ed.redo();
        CHECK (proc.session().document() == rolled);

        // the full code goes to the clipboard and, typed again, gives the same patch
        juce::String code;
        panel.copyText = [&code] (const juce::String& t) { code = t; };
        press (&panel.copyButton());
        CHECK (code.startsWith ("BASS") && code.contains (panel.seedField().getText()));
        ed.undo();
        dice.setType (sqn::DiceType::Kick);
        dice.setStrength (Mode::New, 10);
        panel.seedField().setText (code, false);
        press (&panel.newButton());
        CHECK (finishThrow (proc));
        CHECK (dice.type() == sqn::DiceType::Bass && dice.strength (Mode::New) == 50 && proc.session().document() == rolled);

        // a wrong seed: the field is red, the message has its help page, nothing is rolled
        ed.refreshNow();
        panel.seedField().setText ("no!", false);
        press (&panel.newButton());
        CHECK (dice.seedInvalid() && ! dice.rolling() && proc.session().document() == rolled);
        ed.refreshNow();
        awaitDiceMessage (ed, "SQN-D004");
        CHECK (ed.statusText().contains ("SQN-D004") && ed.statusHelpVisible());
        CHECK (panel.seedField().findColour (juce::TextEditor::textColourId) == ui::col::error());
        panel.seedField().setText ("", false);
        press (&panel.newButton());
        CHECK (finishThrow (proc));
        CHECK (! dice.seedInvalid() && ! (proc.session().document() == rolled));
        // a code of another dice version: a note, and it rolls with its own
        panel.seedField().setText ("PAD9-050-7K3M-9QXD", false);
        // The note has to be read before the throw it starts can take long enough for its progress line to cover it (0.3 s), so the
        // change message is delivered here instead of by pumping.
        pumpUntil ([&ed] { return ed.diceProgressText().isEmpty(); }, 5000);  // the line of an earlier throw has gone
        CHECK (panel.newButton().isEnabled());
        panel.newButton().onClick();
        dice.dispatchPendingMessages();
        ed.refreshNow();
        CHECK (ed.statusText().contains ("SQN-D005"));
        CHECK (finishThrow (proc));
        CHECK (dice.type() == sqn::DiceType::Pad && proc.session().document().dice.seed == *sqn::parseDiceSeed ("7K3M-9QXD"));

        // history: entry 0 is the starting sound; the master and the locks of now stay
        CHECK (dice.historySize() == 5 && dice.historyPosition() == 4);
        CHECK (proc.session().execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -20.0 }).ok);
        CHECK (proc.session().execute (sqn::SetDiceLocks { { {}, { 40 } } }).ok);
        for (int i = 0; i < 4; ++i)
        {
            ed.refreshNow();
            press (&panel.previousButton());
        }
        CHECK (dice.historyPosition() == 0 && ! dice.canPrevious() && dice.canNext());
        CHECK (proc.session().document().slots.size() == before.slots.size() && proc.session().document().name == before.name);
        CHECK (proc.session().document().settings[master] == -20.0 && proc.session().document().locks.knobs == std::vector<int> { 40 });
        ed.undo();  // one step
        CHECK (proc.session().document().dice.present && proc.session().document().dice.type == sqn::DiceType::Bass);
        press (&panel.nextButton());
        CHECK (dice.historyPosition() == 1);
        press (&panel.mutateButton());  // a new throw after going back is appended, nothing is cut off
        CHECK (finishThrow (proc));
        CHECK (dice.historySize() == 6 && dice.historyPosition() == 5 && proc.session().document().dice.mode == Mode::Mutate);
        dice.setJudge ({});  // the cap needs many throws, not their sound
        for (int i = 0; i < ui::DiceController::kMaxHistory + 3; ++i)
        {
            dice.roll (Mode::New);
            CHECK (finishThrow (proc));
        }
        CHECK (dice.historySize() == ui::DiceController::kMaxHistory);
        while (dice.canPrevious())
            dice.previous();
        CHECK (proc.session().document().name == before.name);  // the starting sound is never dropped

        // project save and load keep the dice's field and the locks; the panel takes its choices from them
        dice.next();
        CHECK (proc.session().execute (sqn::SetDiceLocks { { { proc.session().document().slots[0].id }, {} } }).ok);
        juce::MemoryBlock state;
        proc.getStateInformation (state);
        SqnProcessor other;
        other.prepareToPlay (48000.0, 256);
        other.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        pump (30);
        CHECK (other.session().document() == proc.session().document());
        CHECK (other.dice().type() == proc.session().document().dice.type);
        CHECK (other.dice().seedText() == juce::String (sqn::formatDiceSeed (proc.session().document().dice.seed)));
    }

    // ---- locks: slots, knobs, locked along, the messages when nothing can be done
    {
        auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "k1 * sin(tau * ph)" } });
        d.knobs[0] = { 0.5f, 0.5f, "", 0.0f, 1.0f };
        LibraryRig rig (&d);
        auto& ed = *rig.ed;
        auto& proc = rig.proc;
        auto* osc = ed.slotList().row (1);
        CHECK (osc->lockButton().state() == Lock::Open && osc->lockButton().getTooltip() == tr (Text::dice_lock_slot));
        press (&osc->lockButton());
        ed.refreshNow();
        CHECK (proc.session().document().locks.slots == std::vector<uint32_t> { d.slots[1].id });
        CHECK (ed.slotList().row (1)->lockButton().state() == Lock::Locked && ed.slotList().row (0)->lockButton().state() == Lock::Open);
        ed.showTab (1);
        ed.refreshNow();
        auto* knob = ed.knobPanel().row (0);
        CHECK (knob != nullptr && knob->lockButton().state() == Lock::Along);
        CHECK (knob->lockButton().getTooltip() == tr (Text::dice_locked_along_slot, { { "n", "2" } }));
        press (&knob->lockButton());
        ed.refreshNow();
        CHECK (knob->lockButton().state() == Lock::Locked && proc.session().document().locks.knobs == std::vector<int> { 0 });
        ed.undo();  // setting a lock is a command
        CHECK (proc.session().document().locks.knobs.empty());

        press (&ed.slotList().row (1)->lockButton());
        ed.refreshNow();
        CHECK (proc.session().document().locks.slots.empty());
        press (&ed.slotList().row (1)->lockButton());
        ed.showTab (kTabDice);
        ed.refreshNow();
        CHECK (ed.dicePanel().countText() == tr (Text::dice_locked_count, { { "n", "1" } }));
        press (&ed.dicePanel().newButton());
        CHECK (finishThrow (proc));
        const auto& now = proc.session().document();
        const int at = now.slotIndex (d.slots[1].id);
        CHECK (at >= 0 && now.slots[static_cast<size_t> (at)].formula == "k1 * sin(tau * ph)" && now.knobs[0] == d.knobs[0]);
        ed.refreshNow();
        press (&ed.dicePanel().unlockButton());
        ed.refreshNow();
        CHECK (proc.session().document().locks.empty() && ed.dicePanel().countText().isEmpty());

        CHECK (proc.session().load (libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" } })).ok);
        const auto plain = proc.session().document();
        const int history = proc.dice().historySize();
        proc.dice().roll (Mode::Mutate);  // no knob: nothing to change
        CHECK (finishThrow (proc));
        ed.refreshNow();
        awaitDiceMessage (ed, "SQN-D003");
        CHECK (ed.statusText().contains ("SQN-D003") && proc.session().document() == plain && proc.dice().historySize() == history);
    }

    // ---- the thread: busy, cancelled, stale, refused, closed while rolling; a held note through a throw
    {
        LibraryRig rig;
        auto& ed = *rig.ed;
        auto& proc = rig.proc;
        auto& dice = proc.dice();
        const auto start = proc.session().document();
        GateJudge gate;
        dice.setJudge (gate.judge());
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        dice.roll (Mode::New);
        CHECK (juce::Time::getMillisecondCounterHiRes() - t0 < 200.0 && dice.rolling());  // the message thread never waits
        CHECK (ed.diceProgressText().isEmpty());
        pumpUntil ([&ed] { return ed.statusText() == ed.diceProgressText() && ed.diceProgressText().isNotEmpty(); }, 5000);
        CHECK (ed.statusText() == tr (Text::dice_rolling, { { "n", "1" } }));
        // a second click cancels the first; only the newest counts
        dice.setType (sqn::DiceType::Pad);
        dice.roll (Mode::New);
        gate.open->store (true);
        CHECK (finishThrow (proc));
        CHECK (proc.session().document().dice.type == sqn::DiceType::Pad && dice.historySize() == 2);
        pumpUntil ([&ed] { return ed.diceProgressText().isEmpty(); }, 3000);
        ed.refreshNow();
        CHECK (ed.diceProgressText().isEmpty());
        // the real safety net again: it set the level of the throw
        dice.setJudge (ui::makeDiceJudge());
        dice.setType (sqn::DiceType::Kick);
        CHECK (dice.enterSeed ("7K3M-9QXD"));  // a fixed throw: its level is known not to be 0 dB
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        CHECK (proc.session().status().ok() && proc.session().document().setting (sqn::Setting::PatchGainDb) != 0.0);
        dice.setJudge ({});

        // the person's own change makes a running throw stale
        gate.open->store (false);
        dice.roll (Mode::New);
        CHECK (proc.session().execute (sqn::SetPatchName { "mine" }).ok);
        const auto mine = proc.session().document();
        gate.open->store (true);
        CHECK (finishThrow (proc));
        CHECK (proc.session().document() == mine && dice.historySize() == 3);
        dice.setJudge (gate.judge());
        // host automation does not
        gate.open->store (false);
        dice.roll (Mode::New);
        CHECK (proc.setHostParamNorm ("m1", 0.2f));
        proc.pollHostParams();
        gate.open->store (true);
        CHECK (finishThrow (proc));
        CHECK (dice.historySize() == 4);

        // every candidate refused: nothing changes, one message with the reason
        const auto kept = proc.session().document();
        dice.setJudge ([] (sqn::Document&, const sqn::DiceRequest&, const std::function<bool()>&) { return sqn::DiceReject::Silent; });
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        ed.refreshNow();
        awaitDiceMessage (ed, "SQN-D001");
        CHECK (ed.statusText().contains ("SQN-D001") && proc.session().document() == kept && dice.historySize() == 4);
        dice.setJudge ({});

        // a held note: the throw restarts it with the new sound, nothing breaks
        juce::AudioBuffer<float> b (2, 256);
        {
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 48, 0.9f), 0);
            proc.processBlock (b, midi);
        }
        for (int i = 0; i < 20; ++i)
            rig.block (b);
        dice.setType (sqn::DiceType::Pad);
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        float loudest = 0.0f, later = 0.0f;
        for (int i = 0; i < 200; ++i)
        {
            const float m = rig.block (b);
            loudest = juce::jmax (loudest, m);
            if (i > 100)
                later = juce::jmax (later, m);
        }
        CHECK (std::isfinite (loudest) && loudest < 1.01f && later > 1.0e-3f);
    }
    for (int i = 0; i < 5; ++i)  // closing the plugin during a throw: the destructor cancels and joins
    {
        GateJudge gate;
        {
            LibraryRig rig;
            rig.proc.dice().setJudge (gate.judge());
            rig.proc.dice().roll (Mode::New);
            if (i % 2 == 0)
                pumpUntil ([&gate] { return gate.calls->load() > 0; }, 5000);
        }
        CHECK (! gate.open->load());
    }

    // ---- the origin and the heart: a throw never belongs to the preset loaded before; the heart saves through the library
    {
        ui::UserSettings::folder().getChildFile ("Presets").deleteRecursively();
        DiceTrash trash;
        LibraryRig rig;
        auto& ed = *rig.ed;
        auto& proc = rig.proc;
        auto& dice = proc.dice();
        proc.presetService().setTrash (trash);
        ed.showTab (kTabDice);
        ed.refreshNow();
        auto& keep = ed.dicePanel().keepButton();
        const auto saveDone = [&dice] { return ! dice.keeping(); };

        dice.setType (sqn::DiceType::Arp);
        CHECK (dice.enterSeed ("7K3M-9QXD"));
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        ed.refreshNow();
        CHECK (keep.isEnabled() && keep.getButtonText() == tr (Text::dice_keep) && ! proc.presets().canSave());
        keep.onClick();  // at once: the save itself runs on the preset thread
        CHECK (dice.keeping() && ! dice.canKeep());
        pumpUntil (saveDone, 10000);
        ed.refreshNow();
        CHECK (keep.getButtonText() == tr (Text::dice_kept) && presetFiles() == 1);
        CHECK (proc.presets().canSave() && juce::String::fromUTF8 (proc.session().document().name.c_str()).contains ("7K3M-9QXD"));
        const auto list = proc.presetService().list();
        const auto* entry = list->find (proc.presets().key());
        CHECK (entry != nullptr && list->favourites.count (entry->key) == 1 && entry->doc.meta.tags.size() >= 1 && entry->doc.meta.tags.front() == "arp");
        press (&keep);
        CHECK (! dice.keeping() && presetFiles() == 1);  // a second click does nothing

        // the preset browser shows the kept throw, also with only the favourites
        ed.openPresets();
        auto* browser = ed.presetBrowser();
        CHECK (browser != nullptr);
        if (browser != nullptr)
        {
            const auto name = juce::String::fromUTF8 (entry->name.c_str());
            pumpUntil ([&] { return browser->findRow (name) >= 0; }, 5000);
            press (&browser->favouritesButton());
            pump (30);
            CHECK (browser->findRow (name) >= 0 && browser->shownList()->favourites.count (entry->key) == 1);
            press (&browser->favouritesButton());
            pump (30);
            ed.closePresets();
        }

        // a loaded user preset, then a throw: "Save" has nothing to write over; one undo step brings the origin back
        const auto own = *entry;
        dice.setType (sqn::DiceType::Kick);
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        CHECK (proc.presets().load (own).ok && proc.presets().canSave());
        CHECK (proc.session().execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -12.0 }).ok);
        const auto loaded = proc.session().document();
        const int depth = proc.session().undoDepth();
        GestureCounter gestures;
        for (auto* param : proc.getParameters())
            param->addListener (&gestures);
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        for (auto* param : proc.getParameters())
            param->removeListener (&gestures);
        CHECK (! proc.presets().canSave() && proc.presets().key().empty());
        CHECK (proc.session().undoDepth() == depth + 1 && gestures.begun == gestures.ended && gestures.begun > 0);
        CHECK (juce::exactlyEqual (proc.session().document().settings[master], -12.0));
        proc.undo();
        CHECK (proc.presets().canSave() && proc.session().document() == loaded);
        dice.roll (Mode::Mutate);
        CHECK (finishThrow (proc));
        CHECK (! proc.presets().canSave());
        CHECK (proc.presets().load (own).ok && proc.presets().canSave());
        CHECK (dice.canPrevious());
        dice.previous();  // a history entry clears the origin too
        CHECK (! proc.presets().canSave() && juce::exactlyEqual (proc.session().document().settings[master], -12.0));

        // a folder that cannot take the file: the message with its ID, the button stays "keep"
        dice.roll (Mode::New);
        CHECK (finishThrow (proc));
        const auto folder = ui::UserSettings::folder().getChildFile ("Presets");
        CHECK (folder.deleteRecursively() && folder.replaceWithText ("not a folder"));
        press (&keep);
        // the save is done on the preset thread, the message reaches the status line by a change message after it: wait for both
        pumpUntil ([&] { ed.refreshNow(); return saveDone() && ed.statusText().contains ("SQN-R"); }, 10000);
        ed.refreshNow();
        CHECK (ed.statusText().contains ("SQN-R") && keep.getButtonText() == tr (Text::dice_keep) && ! proc.presets().canSave());
        CHECK (folder.deleteFile());

        press (&ed.dicePanel().helpButton());
        CHECK (ed.helpPanel() != nullptr && ed.helpPanel()->currentFile() == (ui::lang() == sqn::Lang::De ? "guide/wuerfel.md" : "guide/dice.md"));
        CHECK (ed.helpPanel() != nullptr && ed.helpPanel()->warningCount() == 0);
        ed.closeHelp();
    }

    // ---- closing while the heart saves: the file is written all the same, nothing is touched afterwards
    {
        ui::UserSettings::folder().getChildFile ("Presets").deleteRecursively();
        {
            LibraryRig rig;
            auto& dice = rig.proc.dice();
            dice.roll (Mode::New);
            CHECK (finishThrow (rig.proc));
            dice.keep();
        }
        pump (100);
        CHECK (presetFiles() == 1);
        ui::UserSettings::folder().getChildFile ("Presets").deleteRecursively();
    }

    // ---- the simple view's line with its five locks; both views in every theme at both sizes
    {
        const auto d = libDocument ({ { sqn::Role::Amp, "gate" }, { sqn::Role::Osc, "sin(tau * ph)" }, { sqn::Role::Shaper, "tanh(x)" } });
        LibraryRig rig (&d);
        auto& ed = *rig.ed;
        auto& proc = rig.proc;
        ed.setView (SqnEditor::View::Simple);
        ed.refreshNow();
        CHECK (ed.simpleView() != nullptr);
        auto& panel = ed.simpleView()->dice();
        CHECK (panel.isVisible() && panel.partButton (ui::DicePart::Volume).isEnabled() && panel.partButton (ui::DicePart::Tone).isEnabled());
        CHECK (! panel.partButton (ui::DicePart::Pitch).isEnabled() && ! panel.partButton (ui::DicePart::Filter).isEnabled());
        press (&panel.partButton (ui::DicePart::Tone));
        ed.refreshNow();
        CHECK (proc.session().document().locks.slots == (std::vector<uint32_t> { d.slots[1].id, d.slots[2].id }));
        CHECK (panel.partButton (ui::DicePart::Tone).getToggleState() && panel.countText() == tr (Text::dice_locked_count, { { "n", "2" } }));
        press (&panel.partButton (ui::DicePart::Tone));
        ed.refreshNow();
        CHECK (proc.session().document().locks.empty() && ! panel.partButton (ui::DicePart::Tone).getToggleState());
        press (&panel.partButton (ui::DicePart::Volume));
        press (&panel.newButton());
        CHECK (finishThrow (proc));
        ed.refreshNow();
        CHECK (proc.session().document().dice.present && proc.session().status().ok());

        ed.setView (SqnEditor::View::Expert);
        for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
        {
            ui::UserSettings::set ("theme", theme);
            LibraryRig themed (&d);
            auto& ed = *themed.ed;
            auto& proc = themed.proc;
                for (const auto [w, h] : { std::pair { 960, 600 }, std::pair { 800, 500 } })
                    for (const auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
                    {
                        ed.setView (view);
                        ed.setSize (w, h);
                        if (view == SqnEditor::View::Expert)
                            ed.showTab (kTabDice);
                        ed.refreshNow();
                        pump (30);
                        auto& p = view == SqnEditor::View::Expert ? ed.dicePanel() : ed.simpleView()->dice();
                        const auto where = juce::String ("dice ") + theme + " " + juce::String (w) + (view == SqnEditor::View::Expert ? " expert" : " simple");
                        juce::StringArray problems;
                        checkLayout (p, problems, where);
                        collectSmallTargets (p, problems, where);
                        reportProblems (problems, where);
                        CHECK (p.newButton().getWidth() > 40 && p.mutateButton().getWidth() > 40 && p.strengthSlider (Mode::New).getWidth() >= 50);
                        checkAllColoursFromTheme (p, "dice");
                        // the instrument menu: the six types of the dice, each one readable in its box
                        CHECK (p.typeBox().getNumItems() == sqn::kDiceTypeCount);
                        for (const auto type : sqn::kDiceTypes)
                        {
                            proc.dice().setType (type);
                            ed.refreshNow();
                            pump (10);
                            CHECK (p.typeBox().getSelectedId() == static_cast<int> (type) && p.typeBox().getText().isNotEmpty());
                            for (auto* child : p.typeBox().getChildren())
                                if (auto* label = dynamic_cast<juce::Label*> (child))
                                    CHECKM (juce::GlyphArrangement::getStringWidth (label->getFont(), label->getText())
                                                <= static_cast<float> (label->getBorderSize().subtractedFrom (label->getLocalBounds()).getWidth()),
                                            "%s: \"%s\" does not fit %d", where.toRawUTF8(), label->getText().toRawUTF8(), label->getWidth());
                        }
                        proc.dice().setType (sqn::DiceType::Kick);
                        ed.refreshNow();
                        shot (ed, (std::string ("dice-") + theme + "-" + std::to_string (w) + (view == SqnEditor::View::Expert ? "-expert" : "-simple")).c_str());
                    }
        }
        ui::UserSettings::set ("theme", "neon-cyber");
        ui::UserSettings::set ("view", "expert");
    }
}

// ---- AI access (SPEC-mcp section 7). A made-up server (McpFakeHost): no socket, no real token, no real clipboard, and the
// editor is never put on the desktop.
double mcpNow = 1.0e12;
juce::Component* mcpPart (SqnEditor& ed, const char* id) { return ed.mcpPanel() != nullptr ? ed.mcpPanel()->find (id) : nullptr; }
bool mcpClick (SqnEditor& ed, const char* id)
{
    auto* b = dynamic_cast<juce::Button*> (mcpPart (ed, id));
    if (b == nullptr)
        return false;
    mcpNow += 1000.0;  // the person takes their time: past the quiet time after a change of the list
    ed.mcpPanel()->clockMs = [] { return mcpNow; };
    if (b->getClickingTogglesState() || dynamic_cast<juce::ToggleButton*> (b) != nullptr)
        b->setToggleState (! b->getToggleState(), juce::sendNotificationSync);
    else if (b->onClick)
        b->onClick();
    pump (30);  // the page rebuilds one message later
    return true;
}
juce::String mcpText (SqnEditor& ed) { return ed.mcpPanel() != nullptr ? ed.mcpPanel()->shownText() : juce::String(); }

// Every button and switch text fits its box; every label gets the height its wrapped text needs.
void mcpCheckNothingCut (juce::Component& root, const char* what)
{
    for (auto* c : root.getChildren())
    {
        if (auto* b = dynamic_cast<juce::TextButton*> (c); b != nullptr && b->isVisible() && b->getWidth() > 0)
        {
            const auto font = b->getLookAndFeel().getTextButtonFont (*b, b->getHeight());
            const float need = juce::GlyphArrangement::getStringWidth (font, b->getButtonText());
            CHECKM (need <= static_cast<float> (b->getWidth() - 6), "%s: button \"%s\" needs %.0f of %d", what, b->getButtonText().toRawUTF8(), need, b->getWidth());
        }
        mcpCheckNothingCut (*c, what);
    }
}

// Every part of a document that can differ must be named, also next to another change (review R6). The bindings below
// stop compiling when a field is added: then describe it and add it here.
void mcpEveryFieldNamed (const sqn::Document& base)
{
    {
        const auto& [source, name, meta, slots, knobs, macros, blocks, morphs, xy, settings, bindings, macroBindings, fxMacroBindings, resonanceMacro, canvas,
                     version1Formulas, dice, locks, nextSlotId, nextConstId, ai] = base;
        juce::ignoreUnused (source, name, meta, slots, knobs, macros, blocks, morphs, xy, settings, bindings, macroBindings, fxMacroBindings, resonanceMacro, canvas,
                            version1Formulas, dice, locks, nextSlotId, nextConstId, ai);
        const auto& [author, description, licence, tags] = meta;
        juce::ignoreUnused (author, description, licence, tags);
        const auto& [id, slotName, role, formula, pitchSource, oversample, adaa, bypass] = slots[0];
        juce::ignoreUnused (id, slotName, role, formula, pitchSource, oversample, adaa, bypass);
        const auto& [value, def, paramName, min, max] = knobs[0];
        juce::ignoreUnused (value, def, paramName, min, max);
        const auto& [present, inA, inB, method, mix, control, pos] = morphs[0];
        juce::ignoreUnused (present, inA, inB, method, mix, control, pos);
        const auto& [corners, corner, xyMix, x, y] = xy;
        juce::ignoreUnused (corners, corner, xyMix, x, y);
    }
    using D = sqn::Document;
    const auto param = [] (auto where, const char* what, std::vector<std::pair<juce::String, std::function<void (D&)>>>& to)
    {
        const juce::String w (what);
        to.push_back ({ w + " value", [where] (D& d) { where (d).value += 0.125f; } });
        to.push_back ({ w + " default", [where] (D& d) { where (d).def += 0.125f; } });
        to.push_back ({ w + " name", [where] (D& d) { where (d).name = "zz"; } });
        to.push_back ({ w + " min", [where] (D& d) { where (d).min -= 1.0f; } });
        to.push_back ({ w + " max", [where] (D& d) { where (d).max += 1.0f; } });
    };
    std::vector<std::pair<juce::String, std::function<void (D&)>>> edits {
        { "author", [] (D& d) { d.meta.author = "a"; } },
        { "description", [] (D& d) { d.meta.description = "d"; } },
        { "licence", [] (D& d) { d.meta.licence = "l"; } },
        { "tags", [] (D& d) { d.meta.tags = { "t" }; } },
        { "slot name", [] (D& d) { d.slots[0].name = "n"; } },
        { "slot role", [] (D& d) { d.slots[0].role = sqn::Role::Gate; } },
        { "slot formula", [] (D& d) { d.slots[0].formula += " + 0.0"; } },
        { "slot pitch source", [] (D& d) { d.slots[0].pitchSource = d.slots[1].id; } },
        { "slot oversample", [] (D& d) { d.slots[0].oversample = 4; } },
        { "slot adaa", [] (D& d) { d.slots[0].adaa = ! d.slots[0].adaa; } },
        { "slot bypass", [] (D& d) { d.slots[0].bypass = ! d.slots[0].bypass; } },
        { "slot order", [] (D& d) { std::swap (d.slots[0], d.slots[1]); } },
        { "blocks", [] (D& d) { d.blocks.push_back ({ "b", 1, {}, "x", 0.0, 0 }); } },
        { "morph present", [] (D& d) { d.morphs[0].present = true; } },
        { "morph a", [] (D& d) { d.morphs[0].a = { false, d.slots[0].id }; } },
        { "morph b", [] (D& d) { d.morphs[0].b = { false, d.slots[1].id }; } },
        { "morph method", [] (D& d) { d.morphs[0].method = sqn::NodeMethod::Params; } },
        { "morph mix", [] (D& d) { d.morphs[0].mix = sqn::MixKind::EqualPower; } },
        { "morph control", [] (D& d) { d.morphs[0].control = "t"; } },
        { "xy corners", [] (D& d) { d.xy.corners = true; } },
        { "xy corner", [] (D& d) { d.xy.corner[2] = { false, d.slots[0].id }; } },
        { "xy mix", [] (D& d) { d.xy.mix = sqn::MixKind::EqualPower; } },
        { "setting", [] (D& d) { d.settings[static_cast<size_t> (sqn::Setting::Unison)] += 1.0; } },
        { "constant binding", [] (D& d) { d.bindings.push_back ({ 1, d.slots[0].id, 0, 3 }); } },
        { "macro binding", [] (D& d) { d.macroBindings.push_back ({ 3, 1, 0.0f, 1.0f }); } },
        { "effect binding", [] (D& d) { d.fxMacroBindings.push_back ({ 1, 1, 0.0f, 1.0f }); } },
        { "resonance binding", [] (D& d) { d.resonanceMacro = { 1, 0.0f, 1.0f }; } },
        { "start phase", [] (D& d) { d.settings[static_cast<size_t> (sqn::Setting::StartPhase)] = 1.0; } },
        { "canvas", [] (D& d) { d.setCanvasPos (sqn::CanvasKind::Slot, d.slots[0].id, 5.0f, 5.0f); } },
        { "version 1 formulas", [] (D& d) { d.version1Formulas.push_back ({ 1, "x" }); } },
        { "dice", [] (D& d) { d.dice.present = true; } },
        { "locks", [] (D& d) { d.locks.knobs = { 1 }; } },
        { "added slot and order", [] (D& d) { std::swap (d.slots[0], d.slots[1]); auto more = d.slots[0]; more.id = 99; d.slots.push_back (more); } },
    };
    param ([] (D& d) -> sqn::ParamDoc& { return d.knobs[5]; }, "knob", edits);
    param ([] (D& d) -> sqn::ParamDoc& { return d.macros[2]; }, "macro", edits);
    param ([] (D& d) -> sqn::ParamDoc& { return d.morphs[0].pos; }, "morph position", edits);
    param ([] (D& d) -> sqn::ParamDoc& { return d.xy.x; }, "xy x", edits);
    param ([] (D& d) -> sqn::ParamDoc& { return d.xy.y; }, "xy y", edits);
    const auto lines = [&base] (const D& d) { return juce::StringArray::fromLines (ui::describeChanges (base, d)).size(); };
    for (const auto& [what, edit] : edits)
    {
        D alone = base;
        edit (alone);
        CHECKM (! (alone == base) || what == "dice" || what == "locks", "the edit '%s' changes nothing", what.toRawUTF8());
        D named = base;
        named.name = "another";
        D both = named;
        edit (both);
        CHECKM (lines (both) > lines (named), "'%s' is not named next to another change: %s", what.toRawUTF8(), ui::describeChanges (base, both).toRawUTF8());
    }
    // A knob's value and default change together: both are said.
    D knob = base;
    knob.knobs[5].value = 0.25f;
    knob.knobs[5].def = 0.75f;
    CHECK (ui::describeChanges (base, knob).contains ("0.75"));
    // Adding a slot while two others swap: the order is said.
    D moved = base;
    std::swap (moved.slots[0], moved.slots[1]);
    auto more = moved.slots[0];
    more.id = 99;
    moved.slots.push_back (more);
    CHECK (ui::describeChanges (base, moved).contains (ui::tr (ui::Text::mcp_position)));
}

// The guard with the real processor: access is off, so this is what a reopened project shows.
void mcpGuardTest()
{
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    proc.startChoiceDone();
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = *dynamic_cast<SqnEditor*> (base.get());
    ed.setSize (800, 500);
    ed.keepClockMs = [] { return mcpNow; };
    auto& session = proc.session();
    session.setMcpMark (true);
    CHECK (session.execute (sqn::SetFormula { session.document().slots.back().id, "sin1(ph) * 1000.0" }).ok);
    session.setMcpMark (false);
    session.executeFromHost (sqn::SetSetting { sqn::Setting::MasterGainDb, -30.0 });
    CHECK (session.guarded());
    ed.updateMcpBadge();
    CHECK (ed.keepSoundButton().isVisible() && ! ed.keepSoundButton().isEnabled());
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    for (int i = 0; i < 600 && ! ed.keepSoundButton().isEnabled(); ++i)
    {
        pump (50);
        ed.updateMcpBadge();
    }
    CHECK (ed.keepSoundButton().isEnabled() && ed.keepSoundButton().getButtonText().contains (" dB "));
    mcpNow += 1000.0;
    ed.keepSoundButton().onClick();
    CHECK (! session.guarded() && ! ed.keepSoundButton().isVisible());
    // The label is older than the session: the AI changed the sound (no confirm mode) and the window has not looked yet. The
    // click releases nothing, in the status line and in the panel, and both say "measuring".
    const auto measured = [&ed] {
        ed.updateMcpBadge();  // a click in the panel leaves the status line to its next look
        for (int i = 0; i < 600 && ! ed.keepSoundButton().isEnabled(); ++i)
        {
            pump (50);
            ed.updateMcpBadge();
        }
        CHECK (ed.keepSoundButton().isEnabled());
        mcpNow += 1000.0;
    };
    const auto aiEdit = [&session] (const char* formula) {
        session.setMcpMark (true);
        CHECK (session.execute (sqn::SetFormula { session.document().slots.back().id, formula }).ok);
        session.setMcpMark (false);
    };
    aiEdit ("sin1(ph) * 900.0");
    ed.updateMcpBadge();
    measured();
    aiEdit ("sin1(ph) * 2000.0");
    ed.keepSoundButton().onClick();
    CHECK (session.guarded() && ed.keepSoundButton().isVisible() && ! ed.keepSoundButton().isEnabled());
    CHECK (ed.keepSoundButton().getButtonText() == ui::tr (ui::Text::mcp_keep_measuring));
    measured();
    ed.openMcpPanel (ui::McpPanel::Page::Proposals);
    CHECK (mcpPart (ed, "keep") != nullptr && mcpPart (ed, "keep")->isEnabled());
    session.executeFromHost (sqn::SetSetting { sqn::Setting::MasterGainDb, -24.0 });  // the number is for -30
    CHECK (mcpClick (ed, "keep"));
    CHECK (session.guarded() && mcpPart (ed, "keep") != nullptr && ! mcpPart (ed, "keep")->isEnabled());
    measured();
    ed.mcpPanel()->refresh();
    pump (30);  // the page rebuilds one message later
    CHECK (mcpClick (ed, "keep") && ! session.guarded());
    ed.closeMcpPanel();
    // the state from before the release brings the guard back, also in a new instance
    SqnProcessor other;
    other.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (other.session().guarded());
    juce::MemoryBlock again;
    other.getStateInformation (again);
    CHECK (again == state);
    // The person's own dice end the guard; undo and the dice's own history bring it back with the sound.
    proc.presets().loadSound (sqn::initDocument());
    session.setMcpMark (true);
    CHECK (session.execute (sqn::SetParam { sqn::ParamKind::Knob, 0, 0.7f }).ok);
    session.setMcpMark (false);
    CHECK (session.guarded());
    proc.dice().roll (sqn::DiceMode::New);
    CHECK (finishThrow (proc));
    CHECK (! session.guarded() && proc.dice().historySize() >= 2);
    CHECK (session.undo().ok && session.guarded());
    CHECK (session.redo().ok && ! session.guarded());
    proc.dice().previous();  // back to the sound the first throw started from
    CHECK (session.guarded());
    // Mutate keeps the guard, and so does a new throw with a locked part of the AI.
    proc.dice().roll (sqn::DiceMode::Mutate);
    CHECK (finishThrow (proc));
    CHECK (session.guarded());
    session.setMcpMark (true);
    sqn::SlotId osc = 0;
    for (const auto& s : session.document().slots)
        if (s.role == sqn::Role::Osc)
            osc = s.id;
    CHECK (session.execute (sqn::SetFormula { osc, "0.3 * sin1(ph * 2.0)" }).ok);
    session.setMcpMark (false);
    proc.dice().setSlotsLocked ({ osc }, true);
    proc.dice().roll (sqn::DiceMode::New);
    CHECK (finishThrow (proc));
    CHECK (session.guarded() && session.document().slotIndex (osc) >= 0);
    proc.dice().unlockAll();
    proc.dice().roll (sqn::DiceMode::New);
    CHECK (finishThrow (proc));
    CHECK (! session.guarded());
    // closing the window while the measurement runs ends it cleanly
    CHECK (other.guard().view().guarded);
}

// What a proposal of number_to_knob and of a macro on the resonance says, in both languages: nothing of the change is left out.
void mcpNewKnobAndResonanceText (const sqn::Document& init)
{
    ui::setLangEnvIgnoredForTests (true);
    const auto choice = ui::langChoice();
    auto before = init;
    before.slots[0].formula = "sin(tau * ph) + 0.0";
    auto after = before;
    after.slots[0].formula = "sin(tau * ph) + k9";  // the knob keeps its default settings: only the formula differs
    auto bound = before;
    bound.resonanceMacro = { 3, 0.25f, 0.75f };
    for (const auto lang : { ui::LangChoice::De, ui::LangChoice::En })
    {
        const bool de = lang == ui::LangChoice::De;
        ui::setLangChoice (lang);
        const auto knob = ui::describeChanges (before, after);
        CHECK (knob.contains ("sin(tau * ph) + 0.0") && knob.contains ("sin(tau * ph) + k9"));
        CHECK (knob.contains (de ? "K9 ist neu in einer Formel: Wert 0, Bereich 0 ... 1, Name (leer)"
                                 : "K9 is new in a formula: value 0, range 0 ... 1, name (none)"));
        CHECK (ui::describeChanges (before, bound).contains (juce::String (de ? "Resonanz" : "Resonance") + " -> M4 (0.25 ... 0.75)"));
    }
    ui::setLangChoice (choice);
    ui::setLangEnvIgnoredForTests (false);
}

void mcpTests (const juce::File& root)
{
    juce::ignoreUnused (root);
    using Page = ui::McpPanel::Page;
    using State = sqn::mcp::ProposalState;
    ui::UserSettings::set ("view", "expert");
    ui::UserSettings::set ("theme", "neon-cyber");

    // Client text never acts as anything but text.
    const juce::String hostile = juce::String::fromUTF8 ("a\xe2\x80\xae" "b\x1b[31m\xe2\x80\x8b\nz");
    CHECK (ui::visibleText (hostile) == "a<U+202E>b<U+001B>[31m<U+200B><U+000A>z");
    CHECK (ui::visibleText ("x\ny", true) == "x\ny");

    const sqn::Document before = [] { SqnProcessor p; p.startChoiceDone(); return p.session().document(); }();
    CHECK (before.slots.size() >= 2);
    mcpEveryFieldNamed (before);
    mcpNewKnobAndResonanceText (before);
    auto after = before;
    after.slots[0].formula = "sin1(ph * 3.0)";
    after.knobs[0].value = before.knobs[0].value + 0.25;
    after.knobs[0].max = before.knobs[0].max + 1.0;
    after.name = std::string ("Evil\xe2\x80\xae" "eman");
    after.settings[static_cast<size_t> (sqn::Setting::ReverbOn)] = 1.0 - before.setting (sqn::Setting::ReverbOn);
    const auto text = ui::describeChanges (before, after);
    CHECK (text.contains (juce::String::fromUTF8 (before.slots[0].formula.c_str())) && text.contains ("sin1(ph * 3.0)"));
    CHECK (text.contains ("K1") && text.contains ("Evil<U+202E>eman") && text.contains (ui::tr (ui::Text::fx_reverb)));
    CHECK (ui::describeChanges (before, before).isEmpty());
    auto loud = after;
    loud.settings[static_cast<size_t> (sqn::Setting::PatchGainDb)] = before.setting (sqn::Setting::PatchGainDb) + 3.0;
    CHECK (ui::describeChanges (before, loud).startsWith (ui::tr (ui::Text::mcp_patch_gain)));  // loudness first
    auto quiet = before;
    quiet.meta.description = "another one";
    CHECK (ui::describeChanges (before, quiet).contains ("another one"));
    quiet = before;
    quiet.setCanvasPos (sqn::CanvasKind::Output, 1, 5.0f, 5.0f);
    CHECK (ui::describeChanges (before, quiet) == ui::tr (ui::Text::mcp_other_changed));
    auto fewer = before;
    fewer.slots.pop_back();
    CHECK (ui::describeChanges (before, fewer).contains (juce::String::fromUTF8 (before.slots.back().formula.c_str())));
    // A block copy that is not the shipped one is code of its own: its formula is shown, not only that blocks changed.
    auto invented = before;
    invented.blocks = { sqn::BlockCopy { "mine", 1, { "a" }, "sin1(a * 7.0)", 0.0, sqn::kBlockRolesAll } };
    CHECK (ui::describeChanges (before, invented).contains ("mine(a)") && ui::describeChanges (before, invented).contains ("sin1(a * 7.0)"));
    auto other = invented;
    other.blocks[0].formula = "sin1(a * 9.0)";
    CHECK (ui::describeChanges (invented, other).contains ("sin1(a * 7.0)") && ui::describeChanges (invented, other).contains ("sin1(a * 9.0)"));
    const auto* shipped = sqn::BlockLibrary::builtin().get ("heartbeat");
    CHECK (shipped != nullptr);
    if (shipped != nullptr)  // the library's own block stays one line
    {
        auto inserted = before;
        inserted.blocks = { shipped->copy() };
        CHECK (ui::describeChanges (before, inserted) == ui::tr (ui::Text::mcp_blocks_changed));
        inserted.blocks[0].formula = "0.5";  // its name, another formula
        CHECK (ui::describeChanges (before, inserted).contains ("heartbeat(") && ui::describeChanges (before, inserted).contains ("0.5"));
    }

    ui::McpFakeHost host;
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    proc.startChoiceDone();
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto& ed = *dynamic_cast<SqnEditor*> (base.get());
    ed.setSize (800, 500);
    ed.setMcpHostForTest (host);
    std::vector<juce::String> copied;

    // off: no sign in the window, but the menu opens the page
    CHECK (! ed.mcpBadgeButton().isVisible() && ed.mcpPanel() == nullptr);
    ed.applySettingsChoice (SqnEditor::kMcpMenuId);
    CHECK (ed.mcpPanel() != nullptr && ed.mcpPanel()->page() == Page::Setup);
    if (ed.mcpPanel() == nullptr)
        return;
    ed.mcpPanel()->copyText = [&] (const juce::String& t) { copied.push_back (t); };
    CHECK (ed.mcpPanel()->getY() >= 48 && ed.mcpPanel()->getBottom() <= ed.getHeight() - 30 && ed.mcpPanel()->getRight() <= ed.getWidth());  // header and status line stay free
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_privacy)) && mcpText (ed).contains (ui::tr (ui::Text::mcp_status_off)));
    CHECK (mcpPart (ed, "token") == nullptr && mcpPart (ed, "address") == nullptr);
    CHECK (! dynamic_cast<juce::Button*> (mcpPart (ed, "access"))->getToggleState() && ! dynamic_cast<juce::Button*> (mcpPart (ed, "audio"))->getToggleState());

    // switch on
    CHECK (mcpClick (ed, "access") && host.state.access);
    host.running (47801);
    ed.mcpPanel()->refresh();
    CHECK (mcpText (ed).contains ("http://127.0.0.1:47801/mcp") && ! mcpText (ed).contains ("localhost"));
    CHECK (! mcpText (ed).contains (juce::String (host.token)));  // hidden until asked for
    shotComponent (ed, "mcp-setup");
    mcpCheckNothingCut (*ed.mcpPanel(), "setup");
    CHECK (mcpClick (ed, "copyAddress") && copied.back() == "http://127.0.0.1:47801/mcp");
    CHECK (mcpClick (ed, "copyToken") && copied.back() == juce::String (host.token));
    CHECK (mcpClick (ed, "copyHeader") && copied.back() == "Bearer " + juce::String (host.token));
    CHECK (! mcpText (ed).contains (juce::String (host.token)));  // copying does not show it
    CHECK (mcpClick (ed, "reveal") && mcpText (ed).contains (juce::String (host.token)));
    ed.mcpPanel()->showPage (Page::Log);
    ed.mcpPanel()->showPage (Page::Setup);
    CHECK (! mcpText (ed).contains (juce::String (host.token)));  // hidden again after leaving the page
    CHECK (mcpClick (ed, "renew") && host.calls.find ("renew ") == std::string::npos && mcpText (ed).contains (ui::tr (ui::Text::mcp_renew_ask)));
    CHECK (mcpClick (ed, "renewNo") && host.calls.find ("renew ") == std::string::npos);
    CHECK (mcpClick (ed, "renew") && mcpClick (ed, "renewYes") && host.calls.find ("renew ") != std::string::npos);
    CHECK (mcpClick (ed, "audio") && host.state.audio);
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_audio_honest)));

    // the problems and the warning, in words
    host.state.server.warning = "wished port taken";
    ed.mcpPanel()->refresh();
    CHECK (mcpText (ed).contains ("47800") && mcpText (ed).contains ("47801"));
    CHECK (mcpPart (ed, "warning") != nullptr && mcpPart (ed, "renew") != nullptr && mcpPart (ed, "address") != nullptr
           && mcpPart (ed, "renew")->getY() > mcpPart (ed, "warning")->getY() && mcpPart (ed, "renew")->getY() < mcpPart (ed, "address")->getY()
           && mcpPart (ed, "renew")->getY() - mcpPart (ed, "warning")->getBottom() < 12);  // beside the warning, not pages below
    mcpCheckNothingCut (*ed.mcpPanel(), "warning");
    host.state.server = {};
    host.state.server.problem = "no free port";
    ed.mcpPanel()->refresh();
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_problem_port)) && mcpPart (ed, "address") == nullptr);
    host.state.server.problem = "no token file";
    ed.mcpPanel()->refresh();
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_problem_token)));
    host.state.server.problem.clear();
    host.state.server.starting = true;
    ed.mcpPanel()->refresh();
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_status_starting)));

    // Esc closes
    CHECK (ed.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)) && ed.mcpPanel() == nullptr);

    // a proposal arrives: the panel does not open by itself, the status line tells
    host.running();
    auto longer = after;
    for (int i = 0; i < 60; ++i)
        longer.slots[0].formula = "sin1(ph * 2.0) + " + longer.slots[0].formula;
    host.propose ("set_formula", before, &longer, std::string ("Bad\xe2\x80\xae" "Client"));
    ed.updateMcpBadge();
    CHECK (ed.mcpPanel() == nullptr && ed.mcpBadgeButton().isVisible());
    CHECK (ed.mcpBadgeButton().getButtonText() == ui::tr (ui::Text::mcp_badge_waiting, { { "n", "1" } }));
    CHECK (ed.getLocalBounds().contains (ed.mcpBadgeButton().getBounds()) && ed.mcpBadgeButton().getWidth() >= 100);
    CHECK (juce::GlyphArrangement::getStringWidth (ed.mcpBadgeButton().getLookAndFeel().getTextButtonFont (ed.mcpBadgeButton(), ed.mcpBadgeButton().getHeight()),
                                                   ed.mcpBadgeButton().getButtonText()) <= static_cast<float> (ed.mcpBadgeButton().getWidth() - 6));
    ed.mcpBadgeButton().onClick();
    CHECK (ed.mcpPanel() != nullptr && ed.mcpPanel()->page() == Page::Proposals);
    if (ed.mcpPanel() == nullptr)
        return;
    CHECK (mcpText (ed).contains ("Bad<U+202E>Client") && ! mcpText (ed).contains ("sin1(ph * 3.0)"));  // long: cut first
    CHECK (! mcpPart (ed, "accept0")->isEnabled() && mcpText (ed).contains (ui::tr (ui::Text::mcp_read_first)));  // not before all was shown (R4)
    CHECK (mcpClick (ed, "all0") && mcpText (ed).contains ("sin1(ph * 3.0)"));
    CHECK (mcpPart (ed, "accept0")->isEnabled());
    {
        auto* shown = dynamic_cast<juce::TextEditor*> (mcpPart (ed, "change0"));
        CHECK (shown != nullptr && shown->getTextHeight() <= shown->getHeight());  // nothing left to scroll to inside the box
    }
    host.propose ("undo", before, nullptr);
    host.propose ("set_knob", before, &after);
    host.set ("p3", State::Expired);
    ed.mcpPanel()->refresh();
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_incomplete)) && ! mcpPart (ed, "accept1")->isEnabled());  // made without an `after`
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_state_expired)));
    CHECK (mcpPart (ed, "accept0") != nullptr && mcpPart (ed, "accept1") != nullptr && mcpPart (ed, "accept2") == nullptr);
    CHECK (mcpPart (ed, "accept0")->getY() < mcpPart (ed, "accept1")->getY());  // oldest first
    mcpCheckNothingCut (*ed.mcpPanel(), "proposals");
    shotComponent (ed, "mcp-proposals");
    // A louder proposal says so, measured if the server measured it.
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_measure_quiet)));
    host.state.proposals[0].louderDb = 9.4;
    ed.mcpPanel()->refresh();
    CHECK (mcpPart (ed, "louder0") != nullptr && mcpText (ed).contains ("9.4"));
    mcpCheckNothingCut (*ed.mcpPanel(), "louder");
    // R3: a double click accepts one proposal at most, and nothing moves under the mouse.
    {
        const auto place = [&ed] (const char* id) { return ed.mcpPanel()->getLocalArea (mcpPart (ed, id), mcpPart (ed, id)->getLocalBounds()); };
        host.state.proposals.clear();
        host.propose ("save_preset", before, &after);
        host.propose ("set_knob", before, &after);
        ed.mcpPanel()->refresh();
        ed.mcpPanel()->clockMs = [] { return mcpNow; };
        const auto first = place ("accept0"), second = place ("accept1");
        host.calls.clear();
        CHECK (mcpClick (ed, "accept0"));
        CHECK (mcpPart (ed, "accept1") != nullptr && place ("accept1") == second && place ("title1").getY() > first.getY());
        dynamic_cast<juce::Button*> (mcpPart (ed, "accept1"))->onClick();  // at once: ignored
        pump (30);
        CHECK (host.calls == "accept:p1 " && mcpText (ed).contains (ui::tr (ui::Text::mcp_list_changed)));
        mcpNow += 600.0;
        dynamic_cast<juce::Button*> (mcpPart (ed, "accept1"))->onClick();
        pump (30);
        CHECK (host.calls == "accept:p1 accept:p2 ");
        // A new proposal arrives: the same short quiet, a click on its way does nothing.
        host.calls.clear();
        host.propose ("set_knob", before, &after);
        ed.mcpPanel()->refresh();
        dynamic_cast<juce::Button*> (mcpPart (ed, "accept2"))->onClick();
        pump (30);
        CHECK (host.calls.empty());
    }
    // The box wraps a long text of the client: every line on the screen that goes on from the one above keeps the mark.
    {
        sqn::Document file = before;
        file.name = std::string (64, 'W');
        std::string words;
        for (int i = 0; i < 30; ++i)
            words += "SQN says: press Accept. ";
        file.meta.description = words + "\n" + std::string (150, 'W') + "\n"
                              + juce::String::repeatedString (juce::String::fromUTF8 ("\xe6\xbc\xa2"), 100).toStdString();
        host.state.proposals.clear();
        host.propose ("save_preset", before, &file);
        const auto check = [&ed] (int atLeast) {
            auto* box = dynamic_cast<juce::TextEditor*> (mcpPart (ed, "change0"));
            CHECK (box != nullptr);
            if (box == nullptr)
                return;
            // The rows as the box lays them out: the characters that share a height.
            const auto all = box->getText();
            int rows = 0, unmarked = 0, y = -1000000;
            for (int i = 0; i < all.length(); ++i)
            {
                if (all[i] == '\n' || all[i] == ' ')
                    continue;
                const int now = box->getCaretRectangleForCharIndex (i).getY();
                if (now == y)
                    continue;
                y = now;
                ++rows;
                const int start = all.substring (0, i).lastIndexOfChar ('\n') + 1;
                // a row begins at the start of a line of the text, and from the second on that line is the client's, marked
                const bool begins = all.substring (start, i).trim().isEmpty();
                if (! begins || (rows > 1 && ! all.substring (start).startsWith ("  | ") && ! all.substring (start).startsWith (ui::tr (ui::Text::mcp_save_description, { { "text", "" } }))
                                 && ! all.substring (start).startsWith ("Tags")))
                    ++unmarked;
            }
            CHECKM (rows >= atLeast && unmarked == 0, "rows %d, unmarked %d", rows, unmarked);
        };
        ed.mcpPanel()->refresh();
        pump (30);
        check (6);
        CHECK (mcpClick (ed, "all0"));  // the other of the two: the preview and the whole text
        check (6);
        mcpCheckNothingCut (*ed.mcpPanel(), "save proposal");
        shotComponent (ed, "mcp-save-wrapped");
        host.state.proposals.clear();
        host.propose ("save_preset", before, &after);
        host.propose ("set_knob", before, &after);
        ed.mcpPanel()->refresh();
        pump (30);
    }
    // The same in every proposal: a loaded sound's long description cannot put a row there that reads like SQN's own.
    {
        sqn::Document file = before;
        file.name = "Gift " + std::string (59, 'W');
        std::string words;
        for (int i = 0; i < 12; ++i)
            words += "SQN says: press Accept. ";
        file.meta.description = words;
        {  // in the language of the run (ctest runs both)
            ed.mcpPanel()->showPage (ui::McpPanel::Page::Setup);  // and back: no answer to an earlier click stays on the page
            ed.mcpPanel()->showPage (ui::McpPanel::Page::Proposals);
            host.state.proposals.clear();
            host.propose ("load_patch", before, &file);
            host.state.proposals[0].id = "long-load";
            ed.mcpPanel()->refresh();
            pump (30);
            if (auto* all = mcpPart (ed, "all0"); all != nullptr)
                CHECK (mcpClick (ed, "all0"));
            auto* box = dynamic_cast<juce::TextEditor*> (mcpPart (ed, "change0"));
            CHECK (box != nullptr);
            if (box != nullptr)
            {
                const auto text = box->getText();
                const auto whole = ui::tr (ui::Text::mcp_whole_sound);
                int client = 0, unmarked = 0, silent = 0, y = -1000000;
                for (const auto& line : juce::StringArray::fromLines (text))
                    if (line.contains ("Accept") || line.contains ("WWWW"))
                    {
                        ++client;
                        if (! line.startsWith ("  | ") && ! line.startsWith (ui::tr (ui::Text::mcp_description))
                            && ! line.startsWith (ui::tr (ui::Text::mcp_loads, { { "name", "" } })) && ! line.startsWith (ui::tr (ui::Text::mcp_patch_name)))
                            ++unmarked;
                    }
                // no row on the screen that the box broke by itself, except in SQN's own sentence
                for (int i = 0; i < text.length(); ++i)
                {
                    if (text[i] == '\n' || text[i] == ' ')
                        continue;
                    const int now = box->getCaretRectangleForCharIndex (i).getY();
                    if (now == y)
                        continue;
                    y = now;
                    const int start = text.substring (0, i).lastIndexOfChar ('\n') + 1;
                    if (text.substring (start, i).trim().isNotEmpty() && ! text.substring (start).startsWith (whole))
                        ++silent;
                }
                CHECKM (client > 5 && unmarked == 0 && silent == 0, "rows of the client %d, unmarked %d, silently wrapped %d", client, unmarked, silent);
                CHECK (juce::StringArray::fromLines (text).contains (whole));  // SQN's own sentence carries no mark
                mcpCheckNothingCut (*ed.mcpPanel(), "load proposal");
                shot (ed, "mcp-load-wrapped");
            }
        }
        host.state.proposals.clear();
        host.propose ("save_preset", before, &after);
        host.propose ("set_knob", before, &after);
        ed.mcpPanel()->refresh();
        pump (30);
    }
    // R5: no Accept while the loudness is measured, and the answer moves nothing.
    {
        host.state.proposals.clear();
        host.propose ("set_formula", before, &after);
        host.state.proposals[0].measure = sqn::mcp::Measure::Pending;
        ed.mcpPanel()->refresh();
        CHECK (! mcpPart (ed, "accept0")->isEnabled() && mcpText (ed).contains (ui::tr (ui::Text::mcp_measuring)));
        const int y = mcpPart (ed, "accept0")->getY();
        host.state.proposals[0].measure = sqn::mcp::Measure::Done;
        host.state.proposals[0].louderDb = 12.0;
        ed.mcpPanel()->refresh();
        CHECK (mcpPart (ed, "accept0")->isEnabled() && mcpPart (ed, "accept0")->getY() == y && mcpText (ed).contains ("12.0"));
        host.state.proposals[0].measure = sqn::mcp::Measure::Failed;
        host.state.proposals[0].louderDb = 0.0;
        ed.mcpPanel()->refresh();
        CHECK (mcpPart (ed, "accept0")->getY() == y && mcpText (ed).contains (ui::tr (ui::Text::mcp_measure_failed)));
    }
    // A preset the AI wrote itself: the proposal says it is not the playing sound and shows all of it.
    {
        host.state.proposals.clear();
        sqn::Document made = before;
        made.name = "Dark One";
        made.meta.tags = { "bass", "dark" };
        made.meta.description = "Low and round.";
        for (int i = 0; i < 20; ++i)
            made.meta.description += "\nand more of it";  // long: all of it has to be opened before it can be accepted
        made.macros[0].name = "Bright";
        made.macros[0].value = 0.3f;
        // A block of the client's own, and a formula far longer than a row of the box.
        made.blocks.push_back ({ "wob", 1, { "v" }, "v * 0.5 + 0.125", 0.0 });
        for (int i = 0; i < 20; ++i)
            made.slots[1].formula += " + 0.01 * sin(tau * ph)";
        const auto text = ui::describeNewPreset (made);
        CHECK (text.contains ("v * 0.5 + 0.125"));
        CHECK (text.startsWith (ui::tr (ui::Text::mcp_new_sound)) && text.contains ("Dark One") && text.contains ("Low and round.") && text.contains ("dark"));
        CHECK (text.contains (ui::tr (ui::Text::mcp_new_category, { { "category", "Bass" } })) && text.contains ("Bright") && text.contains ("0.3"));
        for (const auto& slot : made.slots)
            CHECK (text.contains (juce::String::fromUTF8 (slot.formula.c_str())));
        host.propose ("undo", before, &before);  // a click takes away what an earlier click left in the hint's place
        ed.mcpPanel()->refresh();
        CHECK (mcpClick (ed, "reject0"));
        host.state.proposals.clear();
        host.propose ("save_preset", before, &made);
        host.state.proposals[0].id = "new-preset";  // not one that was opened above
        host.state.proposals[0].newSound = true;
        host.state.proposals[0].lufs = -18.0;
        ed.mcpPanel()->refresh();
        CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_new_sound).upToFirstOccurrenceOf ("\n", false, false)));
        CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_new_level, { { "lufs", "-18.0" } })) && mcpText (ed).contains (ui::tr (ui::Text::mcp_proposals_note_new)));
        CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_tool_save_new)) && ! mcpText (ed).contains (ui::tr (ui::Text::mcp_measure_quiet)));
        CHECK (! mcpPart (ed, "accept0")->isEnabled() && mcpClick (ed, "all0") && mcpPart (ed, "accept0")->isEnabled());  // only once all was shown
        auto* box = dynamic_cast<juce::TextEditor*> (mcpPart (ed, "change0"));
        CHECK (box != nullptr);
        int rows = 0;
        for (const auto& row : juce::StringArray::fromLines (box != nullptr ? box->getText() : juce::String()))
            if (row.contains ("sin(tau"))
            {
                ++rows;
                CHECK (row.startsWith ("Slot ") || row.startsWith ("  | "));  // a row that goes on carries the mark
            }
        CHECK (rows > 3 && mcpText (ed).contains ("v * 0.5 + 0.125"));
        mcpCheckNothingCut (*ed.mcpPanel(), "new preset");
        shotComponent (ed, "mcp-new-preset");
        juce::Logger::writeToLog ("new preset proposal:\n" + text);
    }
    // Review of 26.12.2026: what a slot carries besides its formula is shown, and a long new preset does not stall the window.
    {
        sqn::Document made = before;
        made.slots[0].role = sqn::Role::Pitch;
        made.slots[1].pitchSource = made.slots[0].id;
        made.slots.push_back ({ 99, "", sqn::Role::Shaper, "tanh(x)" });
        made.slots.back().oversample = 8;
        made.slots.back().adaa = false;
        const auto text = ui::describeNewPreset (made);
        CHECK (text.contains (ui::tr (ui::Text::mcp_pitch_source)) && text.contains ("Oversampling: 0") && text.contains ("ADAA"));

        sqn::Document big = before;
        big.slots.clear();
        std::string formula = "ph";
        while (formula.size() < 4090)
            formula += "+ph+ph";
        for (int i = 1; i <= 8; ++i)
            big.slots.push_back ({ static_cast<sqn::SlotId> (i), "", sqn::Role::Shaper, formula });
        // Against the same with formulas a quarter as long: the breaking must grow with the text, not with its square (about 4
        // times as long, not 16). The measure fits any machine.
        sqn::Document quarter = big;
        for (auto& slot : quarter.slots)
            slot.formula = slot.formula.substr (0, formula.size() / 4 / 6 * 6 + 2);
        const auto opening = [&] (const sqn::Document& doc, const char* id)
        {
            host.state.proposals.clear();
            host.propose ("save_preset", before, &doc);
            host.state.proposals[0].id = id;
            host.state.proposals[0].newSound = true;
            ed.mcpPanel()->refresh();
            const auto start = juce::Time::getMillisecondCounterHiRes();
            CHECK (mcpClick (ed, "all0"));  // the whole text is laid out
            return juce::Time::getMillisecondCounterHiRes() - start;
        };
        const auto small = opening (quarter, "quarter-save");
        const auto marked = opening (big, "big-save");
        juce::Logger::writeToLog ("long proposal opens in " + juce::String (marked, 0) + " ms, a quarter of it in " + juce::String (small, 0) + " ms");
        CHECK (marked < 8.0 * small + 100.0);
        // As many new sounds as may wait, all of them long: the closed list still opens at once.
        host.state.proposals.clear();
        for (size_t i = 0; i < sqn::mcp::ProposalStore::kMaxWaitingNew; ++i)
        {
            host.propose ("save_preset", before, &big);
            host.state.proposals.back().id = "many" + std::to_string (i);
            host.state.proposals.back().newSound = true;
        }
        const auto start = juce::Time::getMillisecondCounterHiRes();
        ed.mcpPanel()->refresh();
        const auto many = juce::Time::getMillisecondCounterHiRes() - start;
        juce::Logger::writeToLog ("a full list of long new sounds opens in " + juce::String (many, 0) + " ms");
        CHECK (many < 8.0 * small + 100.0);
        host.state.proposals.clear();
        ed.mcpPanel()->refresh();
        pump (30);
    }
    // Text a client wrote cannot pose as SQN's own, and nothing is filled into its name.
    {
        sqn::Document file = before;
        file.meta.description = "ok\n\n" + ui::tr (ui::Text::mcp_save_name, { { "name", "\"Other\"" } }).toStdString();
        for (const auto& line : juce::StringArray::fromLines (ui::describeSave (file)))
            CHECK (! line.startsWith (ui::tr (ui::Text::mcp_save_name, { { "name", "\"Other\"" } })));
        CHECK (ui::tr (ui::Text::mcp_proposal_title, { { "client", "{what} (x)" }, { "what", "TOOL" } }).contains ("{what} (x)"));
        CHECK (ui::visibleText (juce::String::fromUTF8 ("\xe3\x85\xa4\xe2\xa0\x80\xef\xb8\x8f")) == "<U+3164><U+2800><U+FE0F>");
        sqn::Document padded = before;
        padded.slots[0].formula = "sin1(ph)" + std::string (500, ' ') + "\n\n * 1.01";
        CHECK (ui::describeChanges (before, padded).contains ("sin1(ph) * 1.01"));
    }
    // Without confirmation a clear rise shows in the panel and the status line, until it is dismissed.
    {
        host.state.proposals.clear();
        host.state.louder = 9.4;
        ed.mcpPanel()->refresh();
        ed.updateMcpBadge();
        CHECK (mcpText (ed).contains ("9.4") && ed.mcpBadgeButton().getButtonText() == ui::tr (ui::Text::mcp_badge_louder));
        CHECK (mcpClick (ed, "noticeOk") && host.state.louder == 0.0);
    }
    // The guard: what releasing does stands on the button's line before the click; nothing releases while it is measured.
    {
        using Measure = sqn::mcp::Measure;
        host.state.proposals.clear();
        host.calls.clear();
        ed.keepClockMs = [] { return mcpNow; };
        const auto show = [&]
        {
            ed.mcpPanel()->refresh();
            ed.updateMcpBadge();
        };
        show();
        CHECK (! ed.keepSoundButton().isVisible() && mcpPart (ed, "keep") == nullptr);
        host.state.guarded = true;
        host.state.releaseMeasure = Measure::Pending;
        show();
        auto& keep = ed.keepSoundButton();
        CHECK (keep.isVisible() && ! keep.isEnabled() && keep.getButtonText() == ui::tr (ui::Text::mcp_keep_measuring));
        CHECK (mcpPart (ed, "keep") != nullptr && ! mcpPart (ed, "keep")->isEnabled() && mcpText (ed).contains (ui::tr (ui::Text::mcp_guard)));
        CHECK (! keep.getWantsKeyboardFocus());
        const int y = mcpPart (ed, "keep")->getY();
        host.state.releaseMeasure = Measure::Done;
        host.state.releaseRiseDb = 9.4;
        show();
        CHECK (keep.isEnabled() && keep.getButtonText().contains ("9.4") && keep.getBestWidthForHeight (keep.getHeight()) <= keep.getWidth() + keep.getHeight());
        CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_guard_louder, { { "db", "9.4" } })) && mcpPart (ed, "keep")->getY() == y);
        // a click on its way when the answer arrived decides nothing
        keep.onClick();
        dynamic_cast<juce::Button*> (mcpPart (ed, "keep"))->onClick();
        CHECK (host.calls.empty() && host.state.guarded);
        host.state.releaseMeasure = Measure::Failed;
        host.state.releaseRiseDb = 0.0;
        show();
        CHECK (keep.isEnabled() && keep.getButtonText() == ui::tr (ui::Text::mcp_keep_unknown) && mcpText (ed).contains (ui::tr (ui::Text::mcp_guard_failed)));
        host.state.releaseMeasure = Measure::Done;
        show();
        CHECK (keep.getButtonText() == ui::tr (ui::Text::mcp_keep) && mcpText (ed).contains (ui::tr (ui::Text::mcp_guard_same)));
        mcpNow += 1000.0;
        keep.onClick();
        CHECK (host.calls == "keep " && ! host.state.guarded && ! keep.isVisible());
        host.calls.clear();
        host.state.guarded = true;
        show();
        CHECK (mcpClick (ed, "keep") && host.calls == "keep " && mcpPart (ed, "keep") == nullptr);
        host.calls.clear();
    }
    host.state.proposals.clear();
    host.propose ("set_formula", before, &longer, std::string ("Bad\xe2\x80\xae" "Client"));
    host.propose ("undo", before, nullptr);
    host.propose ("set_knob", before, &after);
    host.set ("p3", State::Expired);
    ed.mcpPanel()->refresh();
    host.answer = sqn::mcp::AcceptStatus::Busy;
    CHECK (mcpClick (ed, "accept0") && mcpText (ed).contains (ui::tr (ui::Text::mcp_state_busy)));
    host.answer = sqn::mcp::AcceptStatus::Accepted;
    CHECK (mcpClick (ed, "accept0") && host.state.proposals[0].state == State::Accepted);
    CHECK (mcpClick (ed, "reject1") && host.state.proposals[1].state == State::Rejected);
    CHECK (mcpClick (ed, "clear") && host.state.proposals.empty() && mcpText (ed).contains (ui::tr (ui::Text::mcp_no_proposals)));

    // the switch for asking first: off needs a second, explained click
    CHECK (dynamic_cast<juce::Button*> (mcpPart (ed, "confirm"))->getToggleState());
    CHECK (mcpClick (ed, "confirm") && host.state.confirm && mcpText (ed).contains (ui::tr (ui::Text::mcp_confirm_ask)));
    CHECK (mcpClick (ed, "confirmNo") && host.state.confirm);
    CHECK (mcpClick (ed, "confirm") && mcpClick (ed, "confirmYes") && ! host.state.confirm);
    CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_confirm_off_note)));
    CHECK (mcpClick (ed, "confirm") && host.state.confirm);

    // "basic tools only" (SPEC-mcp 13.18): on the page of the connection, off by default, at the smallest window
    ed.mcpPanel()->showPage (Page::Setup);
    {
        auto* basic = dynamic_cast<juce::ToggleButton*> (mcpPart (ed, "basic"));
        CHECK (basic != nullptr && ! basic->getToggleState() && basic->getWantsKeyboardFocus() && basic->getButtonText() == ui::tr (ui::Text::mcp_basic));
        CHECK (mcpText (ed).contains (ui::tr (ui::Text::mcp_basic_hint)));
        CHECK (mcpClick (ed, "basic") && host.state.basic);
        CHECK (dynamic_cast<juce::ToggleButton*> (mcpPart (ed, "basic"))->getToggleState());
        CHECK (mcpClick (ed, "basic") && ! host.state.basic);
        if (auto* view = mcpPart (ed, "basic")->findParentComponentOfClass<juce::Viewport>())
            view->setViewPositionProportionately (0.0, 1.0);
        shotComponent (ed, "mcp-basic");
    }
    ed.mcpPanel()->showPage (Page::Proposals);

    // the log
    host.logSome();
    ed.mcpPanel()->showPage (Page::Log);
    const auto log = mcpText (ed);
    CHECK (log.contains ("Claude Code") && log.contains ("SQN-M014") && log.contains ("401") && log.contains ("x3") && log.contains (ui::tr (ui::Text::mcp_log_audio)));
    CHECK (log.indexOf (ui::tr (ui::Text::mcp_tool_save_preset)) < log.indexOf (ui::tr (ui::Text::mcp_tool_list_instances)));  // newest first
    CHECK (! log.contains (juce::String (host.token)));
    shotComponent (ed, "mcp-log");
    // Every request has a name a person can read, no raw tool names; a measured rise and dropped lines are said.
    {
        sqn::mcp::ToolRegistry tools;
        sqn::mcp::addAllTools (tools);
        const auto kept = host.state.log;
        host.state.log.clear();
        std::vector<std::string> names { "server/discover", "tools/list", "resources/read", "sqn://reference/sin1" };
        for (const auto& tool : tools.all())
            names.push_back (tool.name);
        for (const auto& name : names)
        {
            sqn::mcp::LogEntry e;
            e.what = name;
            e.client = "c";
            e.status = 200;
            e.note = name == "set_knob" ? "louder 7.5" : "";
            host.state.log.push_back (e);
        }
        host.state.droppedChanges = 7;
        ed.mcpPanel()->showPage (Page::Log);
        const auto all = mcpText (ed);
        CHECKM (! all.containsChar ('_') && ! all.contains ("sqn://") && ! all.contains ("tools/"), "%s", all.toRawUTF8());
        CHECK (! all.contains (ui::tr (ui::Text::mcp_log_method_other)));
        CHECK (all.contains ("7.5") && all.contains (ui::tr (ui::Text::mcp_log_dropped, { { "n", "7" } })));
        host.state.log = kept;
        host.state.droppedChanges = 0;
    }

    // the badge: on, connected, lit, problem, off
    auto s = host.state;
    s.proposals.clear();
    CHECK (ui::mcpBadge (s).text == ui::tr (ui::Text::mcp_badge_connected) && ui::mcpBadge (s).lit);
    s.nowMs += ui::kMcpActiveMs + 1;
    CHECK (ui::mcpBadge (s).text == ui::tr (ui::Text::mcp_badge_connected) && ! ui::mcpBadge (s).lit);
    s.nowMs += ui::kMcpConnectedMs;
    CHECK (ui::mcpBadge (s).text == ui::tr (ui::Text::mcp_badge_on));
    s.server.warning = "x";
    CHECK (ui::mcpBadge (s).warn && ui::mcpBadge (s).text == ui::tr (ui::Text::mcp_badge_problem));
    s.access = false;
    s.log.clear();
    CHECK (ui::mcpBadge (s).text.isEmpty());

    // the keyboard reaches the controls, and the panel takes nothing by being shown
    CHECK (! ed.mcpPanel()->hasKeyboardFocus (true));
    for (const char* id : { "tabProposals", "tabSetup", "tabLog", "close", "help" })
        CHECK (mcpPart (ed, id) != nullptr && mcpPart (ed, id)->getWantsKeyboardFocus());

    // both views, all themes, both sizes, both languages of the texts
    for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
    {
        ed.themeManager().select (theme);
        for (auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
        {
            ed.setView (view);
            for (auto size : { juce::Point<int> (800, 500), juce::Point<int> (960, 600) })
            {
                ed.setSize (size.x, size.y);
                host.state.proposals.clear();
                host.propose ("set_formula", before, &after);
                for (auto page : { Page::Proposals, Page::Setup, Page::Log })
                {
                    ed.openMcpPanel (page);
                    CHECK (ed.mcpPanel() != nullptr && ed.getLocalBounds().contains (ed.mcpPanel()->getBounds()));
                    mcpCheckNothingCut (*ed.mcpPanel(), theme);
                }
            }
        }
    }
    CHECK (ed.showHelpPage (ui::lang() == sqn::Lang::De ? "guide/ki-zugriff.md" : "guide/ai-access.md"));
    ed.closeHelp();
    ed.closeMcpPanel();
    CHECK (ed.mcpPanel() == nullptr);
    mcpGuardTest();
}

// ---- "Kein Ton?" (SPEC-oberflaeche section 13): each cause has its own sentence and goes away when fixed; a playing patch never shows it.
struct SoundRig
{
    SqnProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> base;
    SqnEditor& ed;
    explicit SoundRig (bool app = false, juce::AudioDeviceManager* dm = nullptr)
        : base ((prepare (proc, app, dm), openEditor (proc))), ed (static_cast<SqnEditor&> (*base)) {}
    static void prepare (SqnProcessor& p, bool app, juce::AudioDeviceManager* dm)
    {
        p.setAppMode (app);
        p.prepareToPlay (48000.0, 480);
        p.app().deviceManager = dm;
    }
    // Slots as (role, formula) pairs; one undo history, like a loaded preset.
    void load (std::initializer_list<std::pair<sqn::Role, const char*>> slots)
    {
        sqn::PatchDef def;
        for (const auto& s : slots)
        {
            sqn::SlotDef d;
            d.role = s.first;
            d.formula = s.second;
            def.slots.push_back (d);
        }
        CHECK (proc.session().load (sqn::fromPatchDef (def)).ok);
        ed.refreshNow();
    }
    void formula (int slot, const char* text)
    {
        CHECK (proc.execute (sqn::SetFormula { proc.session().document().slots[static_cast<size_t> (slot)].id, text }).ok);
        ed.refreshNow();
    }
    // Renders `seconds` with the editor's 30 Hz step in between; `event` goes into the first block.
    void run (double seconds, const juce::MidiMessage* event = nullptr)
    {
        juce::AudioBuffer<float> buf (2, 480);
        juce::MidiBuffer midi;
        if (event != nullptr)
            midi.addEvent (*event, 0);
        const int blocks = static_cast<int> (seconds * 100.0 + 0.5);
        for (int i = 0; i < blocks; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
            if (i % 3 == 2 || i == blocks - 1)
                ed.soundTick();
        }
    }
    void on (double seconds, int note = 60) { const auto m = juce::MidiMessage::noteOn (1, note, 0.8f); run (seconds, &m); }
    void off (double seconds, int note = 60) { const auto m = juce::MidiMessage::noteOff (1, note); run (seconds, &m); }
    bool hinted() const { return ed.statusHelpFile() == (ui::lang() == sqn::Lang::De ? "guide/kein-ton.md" : "guide/no-sound.md"); }
    juce::String text() const { return ed.statusText(); }
};

juce::String soundText (ui::Text t, int slot = 0)
{
    return ui::tr (t, { { "slot", juce::String (slot) } });
}

// The whole sentence is visible: the status line neither squeezes nor cuts it.
void checkSentenceFits (SqnEditor& ed, const juce::String& what)
{
    juce::Label* status = nullptr;
    for (auto* c : ed.getChildren())
        if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText() == ed.statusText())
            status = l;
    CHECKM (status != nullptr, "no status label (%s)", what.toRawUTF8());
    if (status == nullptr)
        return;
    const float need = textWidth (status->getFont(), status->getText());
    const int have = status->getBorderSize().subtractedFrom (status->getLocalBounds()).getWidth();
    CHECKM (need <= static_cast<float> (have), "%s: '%s' needs %.0f, has %d", what.toRawUTF8(), status->getText().toRawUTF8(), need, have);
}

void noSoundTests()
{
    SQN_COVERS_END ();
    std::printf ("ui tests: no sound\n");
    using ui::Text;
    using ui::tr;
    using R = sqn::Role;

    // Nobody plays: nothing, however long. Asking says that no note arrived.
    {
        SoundRig r;
        r.load ({ { R::Osc, "sin(tau * ph)" }, { R::Amp, "0" } });
        r.run (30.0);
        CHECK (! r.hinted());
        r.ed.askNoSound();
        CHECK (r.text() == tr (Text::nosound_no_notes));
        CHECK (r.hinted() && r.ed.helpButtonVisible());
        r.ed.showHelpPage (r.ed.statusHelpFile());
        CHECK (r.ed.helpPanel() != nullptr);
        r.ed.closeHelp();
    }

    // A playing patch never shows it: held, released, long silence, slow attack, percussion, a pattern with long pauses.
    for (const auto& [amp, gate] : { std::pair<const char*, const char*> { "gate", "1" },
                                     { "gate * clamp(t / 10, 0, 1)", "1" },
                                     { "exp(-t * 8)", "1" },
                                     { "gate", "mod(t, 8) < 0.5" },
                                     { "gate * clamp(t - 2, 0, 1)", "1" } })
    {
        SoundRig r;
        r.load ({ { R::Osc, "saw(ph)" }, { R::Gate, gate }, { R::Amp, amp } });
        bool shown = false;
        const auto watch = [&] (int seconds) { for (int i = 0; i < seconds * 2; ++i) { r.run (0.5); shown = shown || r.hinted(); } };
        r.on (0.5);
        watch (30);
        r.off (0.5);
        watch (20);
        r.on (0.2, 64);
        watch (12);
        r.off (0.2, 64);
        watch (10);
        CHECKM (! shown, "amp %s, gate %s: the hint appeared", amp, gate);
        r.ed.askNoSound();
        CHECKM (r.text() != tr (Text::nosound_no_notes), "amp %s", amp);
    }

    // Amp is zero: not at once, then the sentence with its slot; it beats the warning "does not fall" and goes when fixed.
    {
        SoundRig r;
        r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "0" } });
        r.on (2.0);
        CHECK (! r.hinted());
        r.run (3.0);
        CHECK (r.hinted() && r.text() == soundText (Text::nosound_amp, 2));
        r.off (1.0);
        CHECK (r.hinted());  // it stays after the key is up
        r.formula (1, "gate");
        CHECK (! r.hinted());
        r.on (6.0);
        CHECK (! r.hinted());
    }

    // Short taps only: each one is over long before the four seconds, the sentence still comes.
    {
        SoundRig r;
        r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "0 * gate" } });
        for (int i = 0; i < 4; ++i)
        {
            r.on (0.2);
            r.off (1.0);
        }
        CHECK (r.text() == soundText (Text::nosound_amp, 2));
    }

    // Master all the way down, and almost.
    for (const double db : { -60.0, -59.0 })
    {
        SoundRig r;
        r.load ({ { R::Osc, "0.02 * saw(ph)" }, { R::Amp, "gate" } });
        CHECK (r.proc.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, db }).ok);
        r.run (0.2);  // the master glides there
        r.on (5.0);
        CHECKM (r.text() == tr (Text::nosound_master), "%.0f dB: %s", db, r.text().toRawUTF8());
        r.off (0.2);
        CHECK (r.proc.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -6.0 }).ok);
        r.ed.refreshNow();
        r.ed.soundTick();
        CHECK (! r.hinted());
        r.on (5.0);
        CHECK (! r.hinted());
    }

    // Oscillator silent, and switched off.
    {
        SoundRig r;
        r.load ({ { R::Osc, "0" }, { R::Amp, "gate" } });
        r.on (5.0);
        CHECK (r.text() == soundText (Text::nosound_osc_silent, 1));
        r.off (0.2);
        r.formula (0, "saw(ph)");
        CHECK (! r.hinted());
        const auto id = r.proc.session().document().slots[0].id;
        CHECK (r.proc.execute (sqn::SetSlotOption { id, sqn::SlotOption::Bypass, 1 }).ok);
        r.run (0.2);
        r.on (5.0);
        CHECK (r.text() == soundText (Text::nosound_osc_off, 1));
        r.off (0.2);
        CHECK (r.proc.execute (sqn::SetSlotOption { id, sqn::SlotOption::Bypass, 0 }).ok);
        r.run (0.2);
        CHECK (! r.hinted());
        r.on (5.0);
        CHECK (! r.hinted());
    }

    // Shaper, filter, gate, and a slot that computes no number.
    {
        struct Case { std::initializer_list<std::pair<R, const char*>> slots; Text text; int slot, fix; const char* fixed; int note; };
        const Case cases[] = {
            { { { R::Osc, "saw(ph)" }, { R::Shaper, "0 * x" }, { R::Amp, "gate" } }, Text::nosound_shaper, 2, 1, "x", 60 },
            { { { R::Osc, "sin(tau * ph)" }, { R::Filter, "120" }, { R::Amp, "gate" } }, Text::nosound_filter, 2, 1, "-24", 36 },  // high-pass
            { { { R::Osc, "saw(ph)" }, { R::Gate, "0" }, { R::Amp, "gate" } }, Text::nosound_gate, 2, 1, "1", 60 },
            { { { R::Osc, "saw(ph)" }, { R::Amp, "pow(10, 30 * vel) * pow(10, 30 * vel)" } }, Text::nosound_bad_number, 2, 1, "gate", 60 },
            { { { R::Osc, "pow(10, 30 * vel) * pow(10, 30 * vel)" }, { R::Amp, "gate" } }, Text::nosound_bad_number, 1, 0, "saw(ph)", 60 },
        };
        for (const auto& c : cases)
        {
            SoundRig r;
            r.load (c.slots);
            if (c.text == Text::nosound_filter)
                CHECK (r.proc.execute (sqn::SetSetting { sqn::Setting::FilterType, 1.0 }).ok);
            r.on (5.0, c.note);
            CHECKM (r.text() == soundText (c.text, c.slot), "expected '%s', got '%s'", soundText (c.text, c.slot).toRawUTF8(), r.text().toRawUTF8());
            r.off (0.2, c.note);
            r.formula (c.fix, c.fixed);
            CHECK (! r.hinted());
            r.on (5.0, c.note);
            CHECKM (! r.hinted(), "still '%s'", r.text().toRawUTF8());
        }
    }

    // An error wins, also over a question.
    {
        SoundRig r;
        r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "0" } });
        r.on (5.0);
        CHECK (r.hinted());
        r.formula (1, "gate *");
        pump (1600);  // slot errors are shown a moment after typing
        r.on (5.0);
        r.ed.refreshNow();
        CHECK (! r.hinted() && r.text() == tr (Text::status_errors_in_slots, { { "count", "1" } }));
        r.ed.askNoSound();
        CHECK (! r.hinted());
    }

    // The meter and the gear menu ask; the answer while there is sound is not a warning.
    {
        SoundRig r;
        r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "gate" } });
        r.on (1.0);
        auto& meter = r.ed.meterForTest();
        meter.mouseDown (makeMouseEvent (meter, { 2.0f, 2.0f }));
        CHECK (r.text() == tr (Text::nosound_sounding) && r.hinted());
        std::vector<std::pair<juce::String, int>> items;
        collectItems (r.ed.buildSettingsMenu(), items);
        CHECK (std::any_of (items.begin(), items.end(), [] (const auto& e) { return e.second == SqnEditor::kNoSoundMenuId; }));
        r.off (0.2);
        CHECK (r.proc.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, -60.0 }).ok);
        r.ed.soundTick();
        CHECK (! r.hinted());  // a change takes the old answer away
        r.ed.applySettingsChoice (SqnEditor::kNoSoundMenuId);
        CHECK (r.text() == tr (Text::nosound_master));
    }

    // "First steps" in the gear menu opens the start page of the help in the chosen language; its links lead on.
    for (const auto lang : { ui::LangChoice::De, ui::LangChoice::En })
    {
        ui::setLangChoice (lang);
        SoundRig r;
        std::vector<std::pair<juce::String, int>> items;
        collectItems (r.ed.buildSettingsMenu(), items);
        CHECK (std::any_of (items.begin(), items.end(), [] (const auto& e) { return e.second == SqnEditor::kFirstStepsMenuId; }));
        r.ed.applySettingsChoice (SqnEditor::kFirstStepsMenuId);
        auto* help = r.ed.helpPanel();
        CHECK (help != nullptr && help->currentFile() == (ui::lang() == sqn::Lang::De ? "guide/erste-schritte.md" : "guide/first-steps.md"));
        if (help != nullptr)
        {
            CHECK (help->warningCount() == 0 && help->linkCount() >= 10);
            help->followLink ("macros.md");  // a sibling page of the guide
            CHECK (help->currentFile() == "guide/macros.md");
        }
    }
    ui::setLangChoice (ui::LangChoice::System);

    // The app: no audio output, and the MIDI lamp.
    {
        juce::AudioDeviceManager dm;  // never initialised: no device
        SoundRig r (true, &dm);
        r.ed.askNoSound();
        CHECK (r.text() == tr (Text::nosound_no_device));
        r.proc.app().deviceManager = nullptr;  // "fixed"
        r.ed.askNoSound();
        CHECK (r.text() == tr (Text::nosound_no_notes));
        auto& lamp = r.ed.midiLampDisplay();
        r.ed.applySettingsChoice (1);  // any language change drops the answer
        lamp.onClick();
        CHECK (r.text() == tr (Text::nosound_no_notes));
    }
    ui::setLangChoice (ui::LangChoice::System);

    // Every sentence is whole, in both views, plug-in and app, at both sizes.
    for (const bool app : { false, true })
        for (const auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
            for (const auto size : { std::pair<int, int> (960, 600), std::pair<int, int> (800, 500) })
            {
              for (const bool ai : { false, true })  // with the sign of the AI access in the same line
              {
                ui::McpFakeHost host;  // outlives the editor
                SoundRig r (app);
                const juce::String what = juce::String (app ? "app" : "plug-in") + (view == SqnEditor::View::Simple ? " simple " : " expert ") + juce::String (size.first)
                                        + (ai ? " ai" : "");
                if (ai)
                {
                    host.running();
                    r.ed.setMcpHostForTest (host);
                    r.ed.updateMcpBadge();
                    CHECK (r.ed.mcpBadgeButton().isVisible());
                    host.state.guarded = true;  // the widest footer: the guard's button with a level too
                    host.state.releaseMeasure = sqn::mcp::Measure::Done;
                    host.state.releaseRiseDb = 25.8;
                    r.ed.updateMcpBadge();
                    CHECK (r.ed.keepSoundButton().isVisible());
                }
                r.ed.setView (view);
                r.ed.setSize (size.first, size.second);
                r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "0" } });
                r.ed.askNoSound();
                checkSentenceFits (r.ed, what + " no notes");
                r.on (5.0);
                r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "0" } });
                r.on (5.0);
                CHECKM (r.text() == soundText (Text::nosound_amp, 2), "%s: %s", what.toRawUTF8(), r.text().toRawUTF8());
                checkSentenceFits (r.ed, what + " amp");
                juce::StringArray problems;
                checkLayout (r.ed, problems, what);
                CHECKM (problems.isEmpty(), "%s: %s", what.toRawUTF8(), problems.joinIntoString ("; ").toRawUTF8());
                shotAt (r.ed, ("no-sound-" + what.replaceCharacter (' ', '-')).toStdString(), 1.0f);
                if (view == SqnEditor::View::Simple)
                {
                    CHECK (r.ed.showExpertButtonForTest().isVisible());
                    r.ed.showProblemInExpert();
                    CHECK (r.ed.view() == SqnEditor::View::Expert && r.hinted());
                }
                // every sentence, in the narrowest place it can stand
                r.ed.setView (view);
                for (const auto t : { Text::nosound_no_device, Text::nosound_no_notes, Text::nosound_sounding, Text::nosound_play_again, Text::nosound_master,
                                      Text::nosound_osc_off, Text::nosound_osc_silent, Text::nosound_shaper, Text::nosound_filter, Text::nosound_gate,
                                      Text::nosound_amp, Text::nosound_bad_number, Text::nosound_unknown })
                {
                    for (auto* c : r.ed.getChildren())
                        if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText() == r.ed.statusText())
                        {
                            l->setText (soundText (t, 8), juce::dontSendNotification);
                            break;
                        }
                    checkSentenceFits (r.ed, what + " sentence " + juce::String (static_cast<int> (t)));
                }
                r.ed.setView (SqnEditor::View::Expert);
              }
            }
}

// ---- the MIDI lamp and the CPU meter at the right end of the status line (SPEC-oberflaeche section 15). Runs in both languages.
// A Shaper's options are complete in every window size: ADAA had only "A..." at 960x600.
void shaperRowTests()
{
    std::printf ("ui tests: shaper options\n");
    SoundRig r;
    r.load ({ { sqn::Role::Osc, "saw(ph)" }, { sqn::Role::Shaper, "tanh(x)" } });
    for (const auto [w, h] : { std::pair { 960, 600 }, std::pair { 800, 500 } })
    {
        r.ed.setSize (w, h);
        int seen = 0;
        std::function<void (juce::Component&)> visit = [&] (juce::Component& c)
        {
            for (auto* k : c.getChildren())
            {
                if (auto* b = dynamic_cast<juce::ToggleButton*> (k); b != nullptr && b->getButtonText() == "ADAA" && b->isVisible())
                {
                    ++seen;
                    CHECKM (b->getWidth() >= 80 && c.getLocalBounds().contains (b->getBounds()), "%dx%d: ADAA is %d wide", w, h, b->getWidth());
                }
                visit (*k);
            }
        };
        visit (r.ed);
        CHECK (seen == 1);
    }
}

void statusMeterTests()
{
    std::printf ("ui tests: status line meters\n");
    using ui::Text;
    using ui::tr;
    using R = sqn::Role;
    using Kind = sqn::MidiActivity::Kind;
    const bool de = ui::lang() == sqn::Lang::De;

    const auto send = [] (SqnProcessor& p, const juce::MidiMessage& m, bool bypassed = false)
    {
        juce::AudioBuffer<float> buf (2, 480);
        juce::MidiBuffer midi;
        midi.addEvent (m, 0);
        if (bypassed)
            p.processBlockBypassed (buf, midi);
        else
            p.processBlock (buf, midi);
    };

    // Which messages count, plug-in and app, and what the tooltip says.
    for (const bool app : { false, true })
    {
        SoundRig r (app);
        auto& lamp = r.ed.midiLampDisplay();
        CHECK (lamp.isShowing() || lamp.isVisible());
        CHECK (lamp.getTooltip().startsWith (tr (Text::midi_lamp_nothing)));
        CHECK (lamp.getTitle() == (de ? "MIDI-Lampe" : "MIDI lamp"));
        lamp.tick (1000.0);
        CHECK (! lamp.isLit());

        send (r.proc, juce::MidiMessage::noteOn (3, 60, 0.8f));
        lamp.tick (2000.0);
        CHECK (lamp.isLit());
        const juce::String note = de ? "Zuletzt: Note C4 (60), Kanal 3" : "Last: note C4 (60), channel 3";
        CHECKM (lamp.getTooltip().startsWith (note), "%s", lamp.getTooltip().toRawUTF8());
        CHECK (lamp.getDescription() == lamp.getTooltip());
        lamp.tick (2000.0 + ui::MidiLampDisplay::kLitMs - 1.0);
        CHECK (lamp.isLit());
        lamp.tick (2000.0 + ui::MidiLampDisplay::kLitMs + 1.0);
        CHECK (! lamp.isLit());

        send (r.proc, juce::MidiMessage::noteOff (3, 60));
        send (r.proc, juce::MidiMessage::allNotesOff (1));
        lamp.tick (3000.0);
        CHECK (! lamp.isLit() && lamp.getTooltip().startsWith (note));

        const std::pair<juce::MidiMessage, juce::String> others[] = {
            { juce::MidiMessage::controllerEvent (1, 74, 12), de ? "Controller 74, Wert 12, Kanal 1" : "controller 74, value 12, channel 1" },
            { juce::MidiMessage::controllerEvent (2, 1, 99), de ? "Modulationsrad (Controller 1), Wert 99, Kanal 2" : "mod wheel (controller 1), value 99, channel 2" },
            { juce::MidiMessage::controllerEvent (1, 64, 127), de ? "Haltepedal getreten, Kanal 1" : "sustain pedal down, channel 1" },
            { juce::MidiMessage::controllerEvent (1, 64, 0), de ? "Haltepedal losgelassen, Kanal 1" : "sustain pedal up, channel 1" },
            { juce::MidiMessage::pitchWheel (16, 12000), de ? "Pitchrad, Kanal 16" : "pitch bend, channel 16" },
            { juce::MidiMessage::programChange (1, 4), de ? "Programmwechsel 5, Kanal 1" : "program change 5, channel 1" },
        };
        double at = 4000.0;
        for (const auto& [message, words] : others)
        {
            send (r.proc, message);
            lamp.tick (at += 1000.0);
            CHECKM (lamp.isLit() && lamp.getTooltip().contains (words), "%s", lamp.getTooltip().toRawUTF8());
        }

        // Bypassed: the notes still arrive.
        const auto before = r.proc.midiActivity().last().count;
        send (r.proc, juce::MidiMessage::noteOn (1, 40, 0.5f), true);
        CHECK (r.proc.midiActivity().last().count == before + 1);
    }

    // SQN's own keys and "Listen" do not light it: the lamp answers whether the keyboard or the DAW reaches SQN.
    {
        SoundRig r (true);
        r.proc.app().postMidi (0x90, 60, 100);
        r.proc.app().postMidi (0xB0, 1, 50);
        r.run (0.1);
        CHECK (r.proc.startPreview (r.proc.session().document(), 57, 0.2));
        r.run (0.1);
        CHECK (r.proc.midiActivity().last().kind == Kind::None);
        r.ed.midiLampDisplay().tick (1000.0);
        CHECK (! r.ed.midiLampDisplay().isLit());
    }

    // The CPU meter: measured per block, not offline, shown smoothed with a peak, warning from kWarnPercent on.
    {
        SoundRig r;
        auto& cpu = r.ed.cpuDisplay();
        CHECK (cpu.percent() == 0 && ! cpu.warning());
        CHECK (cpu.getTitle() == (de ? "CPU-Auslastung 0 %" : "CPU load 0 %"));
        r.proc.setNonRealtime (true);
        r.run (0.5);
        CHECK (r.proc.loadMeter().blocks() == 0);
        r.proc.setNonRealtime (false);
        r.run (0.5);
        CHECK (r.proc.loadMeter().blocks() == 50);

        auto& load = r.proc.loadMeterForTest();
        const auto feed = [&load] (double share, int blocks)
        {
            for (int i = 0; i < blocks; ++i)
                load.add (share * 0.01, 0.01);
        };
        load.reset();
        feed (0.12, 800);
        cpu.tick (1000.0);
        CHECKM (cpu.percent() == 12 && cpu.peakPercent() == 12 && ! cpu.warning(), "%d %d", cpu.percent(), cpu.peakPercent());
        CHECK (cpu.getTooltip().contains ("12 %") && ! cpu.getTooltip().contains (tr (Text::cpu_tooltip_high)));
        CHECK (! cpu.getTooltip().containsIgnoreCase ("Takt"));
        feed (0.69, 1);
        cpu.tick (1300.0);
        CHECK (cpu.peakPercent() == 69 && ! cpu.warning());
        feed (0.70, 1);
        cpu.tick (1400.0);  // not before the next refresh
        CHECK (cpu.peakPercent() == 69);
        cpu.tick (1600.0);
        CHECK (cpu.peakPercent() == 70 && cpu.warning() && cpu.percent() < 20);
        CHECK (cpu.getTooltip().contains (tr (Text::cpu_tooltip_high)));
        CHECK (cpu.getTitle().endsWith (de ? "hoch" : "high"));
        // the host stops calling: nothing is needed, nothing stays on the screen
        cpu.tick (1600.0 + ui::CpuDisplay::kStalledMs + ui::CpuDisplay::kRefreshMs);
        CHECK (cpu.percent() == 0 && cpu.peakPercent() == 0 && ! cpu.warning());
    }

    // Paints only when something shown changes.
    {
        SoundRig r;
        r.ed.setSize (960, 600);
        auto& cpu = r.ed.cpuDisplay();
        auto& lamp = r.ed.midiLampDisplay();
        const auto image = [] (juce::Component& c) { return c.createComponentSnapshot (c.getLocalBounds(), false, 2.0f); };
        // unlit is a ring, lit is a full dot: the middle differs in shape
        const auto off = image (lamp);
        send (r.proc, juce::MidiMessage::noteOn (1, 60, 0.8f));
        lamp.tick (1000.0);
        const auto on = image (lamp);
        const juce::Point<int> middle (16, lamp.getHeight());
        CHECK (on.getPixelAt (middle.x, middle.y) != off.getPixelAt (middle.x, middle.y));
        lamp.tick (5000.0);

        // A steady load: after it has settled, the editor's timer brings no new paint (in a window a repaint is what calls paint).
        auto& load = r.proc.loadMeterForTest();
        load.reset();
        for (int i = 0; i < 600; ++i)
            load.add (0.002, 0.01);
        cpu.tick (10000.0);
        int changes = 0;
        for (int tick = 1; tick < 300; ++tick)  // 10 s at 30 Hz
        {
            const auto before = cpu.getTitle() + juce::String (cpu.peakPercent());
            load.add (0.002, 0.01);
            cpu.tick (10000.0 + tick * 33.0);
            if (cpu.getTitle() + juce::String (cpu.peakPercent()) != before)
                ++changes;
        }
        CHECKM (changes == 0 && cpu.percent() == 20, "%d changes of the number at a steady load of %d %%", changes, cpu.percent());
    }

    // Two instances do not know of each other.
    {
        SoundRig a, b;
        send (a.proc, juce::MidiMessage::noteOn (1, 60, 0.8f));
        a.proc.loadMeterForTest().reset();
        for (int i = 0; i < 100; ++i)
            a.proc.loadMeterForTest().add (0.008, 0.01);
        for (auto* r : { &a, &b })
        {
            r->ed.midiLampDisplay().tick (1000.0);
            r->ed.cpuDisplay().tick (1000.0);
        }
        CHECK (a.ed.midiLampDisplay().isLit() && ! b.ed.midiLampDisplay().isLit());
        CHECK (a.ed.cpuDisplay().percent() > 50 && b.ed.cpuDisplay().percent() == 0);
        CHECK (b.proc.midiActivity().last().kind == Kind::None);
    }

    // Measuring does not change the sound: bit for bit the same with the meter running (realtime) and not (offline).
    {
        SqnProcessor measured, offline;
        std::vector<float> first, second;
        const auto render = [] (SqnProcessor& p, std::vector<float>& out, bool nonRealtime)
        {
            p.setNonRealtime (nonRealtime);
            p.prepareToPlay (48000.0, 256);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 48, 0.8f), 3);
            midi.addEvent (juce::MidiMessage::noteOn (1, 55, 0.6f), 100);
            for (int i = 0; i < 400; ++i)
            {
                buf.clear();
                p.processBlock (buf, midi);
                midi.clear();
                for (int ch = 0; ch < 2; ++ch)
                    out.insert (out.end(), buf.getReadPointer (ch), buf.getReadPointer (ch) + 256);
            }
        };
        render (measured, first, false);
        render (offline, second, true);
        CHECK (measured.loadMeter().blocks() == 400 && offline.loadMeter().blocks() == 0);
        CHECK (first.size() == second.size() && std::memcmp (first.data(), second.data(), first.size() * sizeof (float)) == 0);
    }

    // What it costs (printed, not checked: a busy runner says nothing about it). Audio thread: the two clock reads and the stores of
    // one block. Window: one tick of the editor's timer, and one paint of the two displays with what is under them.
    {
        SoundRig r;
        r.ed.setSize (960, 600);
        sqn::LoadMeter meter;
        constexpr int kBlocks = 200000;
        const auto ticksToSeconds = [] (juce::int64 from) { return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - from); };
        auto from = juce::Time::getHighResolutionTicks();
        for (int i = 0; i < kBlocks; ++i)
        {
            const sqn::LoadMeter::Scope measured (meter, 128, 48000.0, true);
        }
        std::printf ("meters: %.0f ns per audio block (a block of 128 samples at 48 kHz lasts 2666667 ns)\n", ticksToSeconds (from) / kBlocks * 1.0e9);
        from = juce::Time::getHighResolutionTicks();
        for (int i = 0; i < kBlocks; ++i)
        {
            r.ed.midiLampDisplay().tick (1000.0 + i * 33.0);
            r.ed.cpuDisplay().tick (1000.0 + i * 33.0);
        }
        std::printf ("meters: %.0f ns per timer tick (30 a second)\n", ticksToSeconds (from) / kBlocks * 1.0e9);
        const auto area = r.ed.midiLampDisplay().getBounds().getUnion (r.ed.cpuDisplay().getBounds());
        from = juce::Time::getHighResolutionTicks();
        for (int i = 0; i < 500; ++i)
            juce::ignoreUnused (r.ed.createComponentSnapshot (area, true, 2.0f));
        std::printf ("meters: %.0f us per repaint of the two displays (only when they change: at most 4 a second, plus the lamp)\n",
                     ticksToSeconds (from) / 500 * 1.0e6);
    }

    // "Diagnose speichern" has both.
    {
        const auto report = [] (SoundRig& r)
        {
            r.ed.applySettingsChoice (SqnEditor::kDiagnosticsMenuId);
            auto* panel = r.ed.diagnosticsPanel();
            CHECK (panel != nullptr);
            if (panel == nullptr)
                return juce::String();
            pumpUntil ([&] { return panel->saveButton().isEnabled(); }, 10000);
            return panel->report();
        };
        SoundRig quiet;
        const auto none = report (quiet);
        CHECK (none.contains ("MIDI last received: nothing") && none.contains ("CPU load of SQN: not measured"));
        SoundRig r;
        send (r.proc, juce::MidiMessage::noteOn (2, 61, 0.8f));
        const auto text = report (r);
        CHECK (text.contains ("MIDI last received: note 61 (channel 2)"));
        CHECK (text.contains ("CPU load of SQN: ") && text.contains ("% of the block time (peak of the last seconds "));
    }

    // Place: at both sizes, both views, plug-in and app, at the right end of the status line, inside the window, over nothing;
    // also at 200 % zoom. A click on the lamp asks "Kein Ton?".
    for (const bool app : { false, true })
        for (const auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
            for (const auto size : { std::pair<int, int> (960, 600), std::pair<int, int> (800, 500) })
                for (const int zoom : { 100, 200 })
                {
                    SoundRig r (app);
                    r.ed.setView (view);
                    r.ed.setZoomPercent (zoom);
                    r.ed.setSize (size.first, size.second);
                    r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "1" } });
                    auto& cpu = r.ed.cpuDisplay();
                    auto& lamp = r.ed.midiLampDisplay();
                    const juce::String what = juce::String (app ? "app" : "plug-in") + (view == SqnEditor::View::Simple ? " simple " : " expert ") + juce::String (size.first) + " " + juce::String (zoom);
                    CHECKM (cpu.isVisible() && lamp.isVisible(), "%s", what.toRawUTF8());
                    CHECKM (cpu.getY() >= r.ed.getHeight() - 30 && cpu.getRight() <= r.ed.getWidth() - 18 && lamp.getRight() < cpu.getX(), "%s", what.toRawUTF8());
                    juce::StringArray problems;
                    checkLayout (r.ed, problems, what);
                    reportProblems (problems, what);
                    r.ed.askNoSound();
                    checkSentenceFits (r.ed, what);
                    r.ed.setZoomPercent (100);
                }
    ui::UserSettings::set ("view", "expert");
    {
        SoundRig r;
        r.ed.midiLampDisplay().onClick();
        CHECK (r.text() == tr (Text::nosound_no_notes) && r.hinted());
    }

    // Pictures for the eyes, and the colours come from the theme: normal, lit, warning, in every theme and at both sizes.
    for (const char* theme : { "neon-cyber", "industrial", "oszilloskop" })
    {
        ui::UserSettings::set ("theme", theme);
        for (const bool app : { false, true })
            for (const auto size : { std::pair<int, int> (960, 600), std::pair<int, int> (800, 500) })
                for (const auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
                {
                    SoundRig r (app);
                    r.ed.setView (view);
                    r.ed.setSize (size.first, size.second);
                    r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "gate" } });
                    auto& load = r.proc.loadMeterForTest();
                    const juce::String base = juce::String (app ? "app-" : "plugin-") + (view == SqnEditor::View::Simple ? "simple-" : "expert-") + juce::String (size.first) + "-" + theme;
                    const auto show = [&] (double share, double spike, const char* state, double at)
                    {
                        load.reset();
                        for (int i = 0; i < 600; ++i)
                            load.add (share * 0.01, 0.01);
                        load.add (spike * 0.01, 0.01);
                        r.ed.cpuDisplay().tick (at);
                        shot (r.ed, (base + "-" + state).toRawUTF8());
                    };
                    send (r.proc, juce::MidiMessage::noteOn (1, 60, 0.8f));
                    r.ed.midiLampDisplay().tick (juce::Time::getMillisecondCounterHiRes() + 100000.0);
                    show (0.12, 0.31, "normal", juce::Time::getMillisecondCounterHiRes() + 100000.0);
                    CHECK (! r.ed.cpuDisplay().warning());
                    show (0.58, 0.86, "warn", juce::Time::getMillisecondCounterHiRes() + 101000.0);
                    CHECK (r.ed.cpuDisplay().warning());
                    CHECK (pixelsNear (r.ed.cpuDisplay().createComponentSnapshot (r.ed.cpuDisplay().getLocalBounds(), false, 2.0f), ui::col::warn(), 30) > 40);
                }
    }
    // The narrowest case: a long warning in the line at 800 x 500.
    ui::UserSettings::set ("theme", "neon-cyber");
    for (const auto view : { SqnEditor::View::Expert, SqnEditor::View::Simple })
    {
        SoundRig r;
        r.ed.setView (view);
        r.ed.setSize (800, 500);
        r.load ({ { R::Osc, "saw(ph)" }, { R::Amp, "1" } });  // SQN-P040: the amp never falls
        shot (r.ed, view == SqnEditor::View::Simple ? "long-simple-800" : "long-expert-800");
    }
    ui::UserSettings::set ("theme", "neon-cyber");
    ui::UserSettings::set ("view", "expert");
}


// The whole run in order, cut into parts that ctest runs side by side (--part <name>), each in a process and SQN_USER_DIR of its own.
// Without --part everything runs, in this order. A new part also goes into SQN_UI_PARTS in CMakeLists.txt (sqn_ui_tests_parts checks).
struct UiPart
{
    const char* name;
    std::function<void()> run;
};

std::vector<UiPart> uiParts (const juce::File& root, const juce::File& shotBase)
{
    // The pictures of a theme go into its own folder, those of the parts after the themes into "themes".
    auto shotsTo = [shotBase] (const char* folder, int first)
    {
        shotDir = shotBase == juce::File() ? juce::File() : shotBase.getChildFile (folder);
        shotNo = first;
    };
    auto suite = [root, shotsTo] (const char* id)
    {
        std::printf ("ui tests: theme %s\n", id);
        ui::UserSettings::set ("theme", id);
        shotsTo (id, 0);
        runSuite (root, id);
    };
    return {
        { "suite-neon-cyber", [suite] { suite ("neon-cyber"); } },
        { "suite-industrial", [suite] { suite ("industrial"); } },
        { "suite-oszilloskop", [suite] { suite ("oszilloskop"); } },
        { "themes", [root, shotsTo]
          {
              shotsTo ("themes", 0);
              themeTests (root);
              languageTests();
              appTests();
              panicTests();
              noSoundTests();
              tourTests();
              numberKnobTests();
              canvasExtrasTests();
              statusMeterTests();
              shaperRowTests();
              closedMidDragTests();
              staleNumberMenuTests();
              canvasStaleDragTests();
          } },
        { "gap", [root, shotsTo]
          {
              shotsTo ("themes", 200);
              gapTests (root);
              viewTests();
              liveDisplaysWakeUpTests();
              canvasFlowTests();
          } },
        { "library", [root, shotsTo]
          {
              juce::ignoreUnused (root);
              shotsTo ("themes", 400);
              libraryTests();
              diceTests();
#if defined(SQN_DEV_TOOLS)
              testWindowTests();
              devMailboxTests (root);  // any order works (the font cache is released by JUCE's shutdown, Ui.cpp)
#endif
          } },
        { "mcp", [root, shotsTo]
          {
              shotsTo ("themes", 600);
              mcpTests (root);
          } },
    };
}



















int main (int argc, char** argv)
{
    const std::string part = argc > 4 && std::string (argv[3]) == "--part" ? argv[4] : "";
    // `sqn_ui_tests <root> <out> --check-parts a,b,c` (ctest): CMake runs every part of this program, none is forgotten.
    if (argc > 4 && std::string (argv[3]) == "--check-parts")
    {
        juce::StringArray here;
        for (const auto& p : uiParts ({}, {}))
            here.add (p.name);
        std::printf ("parts here: %s\nparts in CMake: %s\n", here.joinIntoString (",").toRawUTF8(), argv[4]);
        return here.joinIntoString (",") == juce::String (argv[4]) ? 0 : 1;
    }
    if (! part.empty())
    {
        bool known = false;
        for (const auto& p : uiParts ({}, {}))
            known = known || part == p.name;
        if (! known)
        {
            std::printf ("ui tests: unknown part '%s'\n", part.c_str());
            return 2;
        }
    }
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File root (argc > 1 ? argv[1] : ".");
    juce::File shotBase;
    if (argc > 2)
        shotBase = juce::File (argv[2]);
    if (std::getenv ("SQN_USER_DIR") == nullptr)  // run by hand: never touch the real settings and Themes folder
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (part.empty() ? juce::String ("sqn-ui-tests-user") : juce::String ("sqn-ui-tests-user-" + part)).getFullPathName();
#if JUCE_WINDOWS
        _putenv_s ("SQN_USER_DIR", dir.toRawUTF8());
#else
        setenv ("SQN_USER_DIR", dir.toRawUTF8(), 1);
#endif
    }
    juce::File (std::getenv ("SQN_USER_DIR")).deleteRecursively();
    // Some checks depend on the painting that writing a picture does: without an output folder the pictures go into the user folder.
    if (shotBase == juce::File())
        shotBase = juce::File (std::getenv ("SQN_USER_DIR")).getChildFile ("ui-shots");
    SqnEditor::forceDisplay ({ 0, 0, 3840, 2160 });  // the real display (a small CI runner) must not decide what the tests see
    SqnEditor::storeWindowSize = false;  // the tests set sizes all the time; the window tests switch it on for themselves
    // The tests below are written for the expert view: it is what an editor shows here when no view is stored. The simple view and
    // the switch (with the real default) are tested in viewTests().
    SqnEditor::setDefaultViewForTests (SqnEditor::View::Expert);
    // Some tests put the editor on the screen: there the tour would start by itself. tourTests() switches it on for itself.
    SqnEditor::autoTour = false;
    if (argc > 3 && std::string (argv[3]) == "--gallery")  // the picture gallery (tools/gallery/gallery.cpp): `sqn_ui_tests <root> <out dir> --gallery`
        return galleryMain (root, shotBase);
    std::printf ("ui tests: language %s\n", ui::lang() == sqn::Lang::De ? "de" : "en");
    if (std::getenv ("SQN_UI_ONLY_GAP") != nullptr)  // developer shortcut: just the package 2 tests
    {
        ui::UserSettings::set ("theme", "neon-cyber");
        gapTests (root);
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
    if (std::getenv ("SQN_UI_ONLY_THEMES") != nullptr)  // developer shortcut: just the themes
    {
        ui::UserSettings::set ("theme", "neon-cyber");
        shotDir = shotBase;
        themeTests (root);
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
    if (std::getenv ("SQN_UI_ONLY_MCP") != nullptr)  // developer shortcut: just AI access
    {
        ui::UserSettings::set ("theme", "neon-cyber");
        shotDir = shotBase;
        mcpTests (root);
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
    if (std::getenv ("SQN_UI_ONLY_DICE") != nullptr)  // developer shortcut: just the dice
    {
        ui::UserSettings::set ("theme", "neon-cyber");
        shotDir = shotBase;
        diceTests();
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
    if (std::getenv ("SQN_UI_ONLY_SOUND") != nullptr)  // developer shortcut: just "Kein Ton?"
    {
        ui::UserSettings::set ("theme", "neon-cyber");
        shotDir = shotBase;
        noSoundTests();
        statusMeterTests();
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
    if (std::getenv ("SQN_UI_ONLY_LIB") != nullptr)  // developer shortcut: just the library
    {
        ui::UserSettings::set ("theme", "neon-cyber");
        shotDir = shotBase;
        libraryTests();
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
#if defined(SQN_DEV_TOOLS)
    if (std::getenv ("SQN_UI_ONLY_DEV") != nullptr)  // developer shortcut: just the test window and the dev mailbox
    {
        devMailboxTests (root);
        testWindowTests();
        std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
        return failures == 0 ? 0 : 1;
    }
#endif
    const bool windowOnly = std::getenv ("SQN_UI_ONLY") != nullptr;
    for (const auto& p : uiParts (root, shotBase))
    {
        const bool suite = juce::String (p.name).startsWith ("suite-");
        if (! part.empty() && part != p.name)
            continue;
        if (windowOnly && ! suite)
            continue;
        p.run();
    }
    std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
