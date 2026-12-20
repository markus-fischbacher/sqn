// UI tests: processor + editor in-process (no window, no host), driven through the component API like a person would
// (docs/TESTPROTOKOLL-phase1.md steps 1.4, 2.x, 3.x, 4.x, 5.1-5.3, 5.7-5.8, 6.x, 7.x, 9.1-9.3). Writes a PNG of every state for Maxx to look at.
//   sqn_ui_tests <repo root> [screenshot dir]        language: SQN_LANG=de|en (ctest runs both)
// No golden-image comparison on purpose (fonts differ between machines): the pictures are for eyes, the checks are on data and bounds.
#include <cstdio>
#include <fstream>

#include "PluginEditor.h"
#include "HelpPages.h"
#include "sqn/markdown.h"
#include "sqn/reference_catalog.h"

namespace
{
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKM(c, ...) do { ++checks; if (! (c)) { ++failures; std::printf ("FAIL %s:%d  %s   ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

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
        if (k->isVisible() && ! k->getBounds().isEmpty())
            kids.push_back (k);
    const bool viewportInternals = dynamic_cast<juce::Viewport*> (&c) != nullptr;
    for (auto* k : kids)
    {
        if (! viewportInternals && dynamic_cast<juce::Viewport*> (c.getParentComponent()) == nullptr && ! c.getLocalBounds().contains (k->getBounds()))
            problems.add (where + ": sticks out of its parent: " + describe (k) + " in " + c.getLocalBounds().toString());
        // Fixed single-line texts must fit into their component.
        const int w = k->getWidth();
        if (auto* b = dynamic_cast<juce::TextButton*> (k))
        {
            const auto font = b->getLookAndFeel().getTextButtonFont (*b, b->getHeight());
            if (textWidth (font, b->getButtonText()) > static_cast<float> (w) - 6.0f)
                problems.add (where + ": button text cut off: " + describe (k));
        }
        else if (auto* l = dynamic_cast<juce::Label*> (k))
        {
            if (l->getText().length() < 40 && ! l->isBeingEdited() && textWidth (l->getFont(), l->getText()) > static_cast<float> (w - l->getBorderSize().getLeftAndRight()))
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

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File root (argc > 1 ? argv[1] : ".");
    if (argc > 2)
        shotDir = juce::File (argv[2]);
    std::printf ("ui tests: language %s\n", ui::lang() == sqn::Lang::De ? "de" : "en");
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        auto& session = proc.session();
        const juce::KeyPress undoKey ('z', juce::ModifierKeys::commandModifier, 0);
        const juce::KeyPress redoKey ('z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0);

        // ---- 1.x "Sofort Ton": a new instance has the Init patch, compiled, and the UI shows its two slots.
        CHECK (ed.getWidth() == 960 && ed.getHeight() == 600);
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
        pump (600);
        CHECK (session.document().slots[1].formula == typed.toStdString());
        CHECK (session.status().ok());
        const float sqRms = soundRms (proc);
        CHECKM (std::abs (sqRms - initRms) > 0.01f, "the sound did not change (%.4f vs %.4f)", sqRms, initRms);
        shot (ed, "formula-typed");

        // ---- 3.5 / 3.6 / 3.7 a typo: stored, last sound plays on, message with ID and a help page; then fixed
        replaceFormula (row, "0.5 * sin(tau * ph");
        pump (50);
        row.flush();
        ed.refreshNow();
        CHECK (session.document().slots[1].formula == "0.5 * sin(tau * ph");
        CHECK (! session.status().slots.empty() && session.status().slots[0].usingFallback);
        CHECK (row.errorText().contains ("SQN-P009"));
        CHECK (ed.statusText().containsIgnoreCase ("slot"));
        CHECK (row.helpVisible());
        CHECKM (SqnEditor::hasHelpPage (row.helpFile()), "no help page '%s'", row.helpFile().c_str());
        CHECK (ed.statusHelpFile().empty() || SqnEditor::hasHelpPage (ed.statusHelpFile()));
        const float typoRms = soundRms (proc);
        CHECKM (std::abs (typoRms - sqRms) < 1.0e-4f, "last good sound changed: %.5f vs %.5f", typoRms, sqRms);
        shot (ed, "typo-error");

        row.formulaField().setCaretPosition (row.formulaField().getText().length());
        typeInto (row.formulaField(), ")");
        pump (600);
        ed.refreshNow();
        const juce::String fixedText = "0.5 * sin(tau * ph)";
        CHECK (session.document().slots[1].formula == fixedText.toStdString());
        CHECK (session.status().ok());
        CHECK (row.errorText().isEmpty() && ! row.helpVisible());
        const float fixedRms = soundRms (proc);
        CHECKM (fixedRms > 0.05f && std::abs (fixedRms - sqRms) > 0.005f, "the fixed formula should sound different (%.4f vs %.4f)", fixedRms, sqRms);
        shot (ed, "typo-fixed");

        // ---- 3.8 / 3.9 undo / redo (Cmd+Z, Shift+Cmd+Z in the field, and the editor's own functions): text and sound come back
        replaceFormula (row, "k1 * sin(tau * ph)");
        pump (600);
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
            CHECKM ((int) items.size() == sqn::kReferenceCatalogSize + 1, "%d menu entries", (int) items.size());
            int clampId = 0;
            for (auto& [text, id] : items)
                if (text == "clamp" || text.startsWith ("clamp"))
                    clampId = id;
            CHECK (clampId != 0);
            CHECK (ed.referenceChoiceFile (clampId) == "reference/clamp.md");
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
                // the real system clipboard (no sink)
                hp->clipboardSink = nullptr;
                hp->copySelection();
                CHECK (juce::SystemClipboard::getTextFromClipboard() == page);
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

        // ---- 2.x preset menu: Init, Kick, Bass, Arp, Pad, each loads, compiles, makes sound, and is undoable
        {
            std::vector<std::pair<juce::String, int>> items;
            collectItems (ed.buildPresetMenu(), items);
            const auto& list = sqn::builtinPresets();
            const char* const expected[] = { "init", "kick", "bass", "arp", "pad" };
            CHECK (list.size() == 5 && items.size() == 5 + 2);
            for (size_t i = 0; i < 5 && i < list.size(); ++i)
                CHECK (std::string (list[i].id) == expected[i]);
            session.execute (sqn::AddSlot { 0, -1, sqn::SlotDoc { 0, "", sqn::Role::Filter, "48" } });
            ed.refreshNow();
            for (size_t i = 0; i < 5 && i < items.size(); ++i)
            {
                ed.applyPresetChoice (items[i].second);
                ed.refreshNow();
                const auto& name = session.document().name;
                CHECKM (name == list[i].doc.name, "preset %d: document '%s'", (int) i, name.c_str());
                CHECK (items[i].first == juce::String::fromUTF8 (ui::lang() == sqn::Lang::De ? list[i].nameDe.c_str() : list[i].nameEn.c_str()));
                CHECK (session.status().ok());
                CHECK (ed.slotList().rowCount() == (int) list[i].doc.slots.size());
                const float r = soundRms (proc, (i == 1 || i == 2) ? 36 : 48);
                CHECKM (r > 0.003f, "preset %s is silent (rms %.5f)", list[i].id, r);
                CHECK (ed.statusText().isNotEmpty() && ! ed.statusText().contains ("SQN-"));
                shot (ed, (std::string ("preset-") + list[i].id).c_str());
            }
            ed.undo();  // the Pad load goes back to the Arp, as in 9.3 for files
            ed.refreshNow();
            CHECK (session.document().name == list[3].doc.name);
            ed.applyPresetChoice (items[0].second);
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
                    if (hp->spec.kind != sqn::HostParamKind::Xy)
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
                        if (hp->spec.kind != sqn::HostParamKind::Xy)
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
            pump (1500);  // the overlay of the size change dies out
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
            CHECK (ed.sizeOverlayShown() || ! ed.isShowing());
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
    std::printf ("ui tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
