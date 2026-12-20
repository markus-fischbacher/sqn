// UI smoke test: processor + editor in-process, driven through the component API. Checks that the UI edits the document
// through commands, that a typo keeps the last sound and shows the message, that undo works, and that the Init patch plays.
#include <cstdio>

#include "PluginEditor.h"

namespace
{
int failures = 0;
#define CHECK(c) do { if (! (c)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
}

// Optional: `sqn_ui_smoke <dir>` also writes screenshots (software-rendered snapshot of the editor) for the PR description.
static void snapshot (SqnEditor& ed, const juce::File& f)
{
    pump (100);
    f.deleteFile();
    juce::FileOutputStream out (f);
    juce::PNGImageFormat().writeImageToStream (ed.createComponentSnapshot (ed.getLocalBounds(), true, 2.0f), out);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    {
        SqnProcessor proc;
        proc.prepareToPlay (48000.0, 256);
        std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
        auto& ed = static_cast<SqnEditor&> (*base);
        CHECK (ed.getWidth() == 960 && ed.getHeight() == 600);

        // "Sofort Ton": a new instance has the Init patch, compiled, and the UI shows its two slots.
        CHECK (proc.session().status().ok());
        CHECK (ed.slotList().rowCount() == 2);
        CHECK (ed.statusText().isNotEmpty());
        CHECK (ed.knobPanel().shownKnobs() == 3);  // k1, k2, k3 are used by the Init formulas

        // A note makes sound (peak meter fed by the audio thread path).
        {
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 57, 1.0f), 0);
            for (int i = 0; i < 20; ++i)
            {
                buf.clear();
                proc.processBlock (buf, midi);
                midi.clear();
            }
            CHECK (proc.takePeak() > 0.05f);
        }

        // Typing a formula: committed after the pause, as one command.
        const auto id = proc.session().document().slots[1].id;
        const auto before = proc.session().document().slots[1].formula;
        auto& row = *ed.slotList().row (1);
        row.formulaField().setText ("k1 * sin(tau * ph) * 0.5", true);
        pump (600);
        CHECK (proc.session().document().slots[1].formula == "k1 * sin(tau * ph) * 0.5");
        CHECK (proc.session().status().ok());

        // A typo: stored, the last sound keeps playing, the message shows at the slot (in the UI language, with ID and position).
        row.formulaField().setText ("k1 * sin(tau * ph", true);
        pump (50);  // the text-change callback comes one message later
        row.flush();
        ed.refreshNow();
        CHECK (proc.session().document().slots[1].formula == "k1 * sin(tau * ph");
        CHECK (! proc.session().status().slots.empty() && proc.session().status().slots[0].usingFallback);
        CHECK (row.errorText().contains ("SQN-P009"));
        CHECK (ed.statusText().isNotEmpty() && ed.statusText().containsIgnoreCase ("slot"));

        if (argc > 1)
        {
            ed.setBounds (0, 0, 960, 600);
            ed.resized();
            snapshot (ed, juce::File (argv[1]).getChildFile ("error.png"));
        }

        // Cmd+Z through the formula field goes to the patch history and restores the text.
        const juce::KeyPress undoKey ('z', juce::ModifierKeys::commandModifier, 0);
        CHECK (row.formulaField().keyPressed (undoKey));
        ed.refreshNow();
        CHECK (proc.session().document().slots[1].formula == "k1 * sin(tau * ph) * 0.5");
        CHECK (row.formulaField().getText() == "k1 * sin(tau * ph) * 0.5");
        CHECK (proc.session().status().ok());
        (void) id; (void) before;

        if (argc > 1)
        {
            auto& pad = proc.session();
            pad.execute (sqn::makeSetPatch (sqn::builtinPresets()[4].doc));
            ed.refreshNow();
            ed.setBounds (0, 0, 960, 600);
            ed.resized();
            snapshot (ed, juce::File (argv[1]).getChildFile ("pad.png"));
            pad.undo();
            ed.refreshNow();
        }

        // Structure through the UI commands: add a slot, then the list follows.
        CHECK (proc.execute (sqn::AddSlot { 0, -1, sqn::SlotDoc { 0, "", sqn::Role::Filter, "48" } }).ok);
        ed.refreshNow();
        CHECK (ed.slotList().rowCount() == 3);

        // Presets replace the patch (undoable).
        CHECK (proc.execute (sqn::makeSetPatch (sqn::builtinPresets()[1].doc)).ok);
        ed.refreshNow();
        CHECK (proc.session().document().name == "Kick" && ed.slotList().rowCount() == 4);
        ed.undo();
        ed.refreshNow();
        CHECK (ed.slotList().rowCount() == 3);

        // Cost rule in the UI: a demanding patch lowers the voice count (yellow message SQN-P034, cap shown next to the voices
        // setting), a patch that is too demanding is refused (red SQN-P033, the last sound stays).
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
        CHECK (ed.costText().isEmpty());
        CHECK (proc.execute (heavy (1, 8)).ok);
        ed.refreshNow();
        CHECK (proc.session().status().cost.limited);
        CHECK (ed.costText().contains ("SQN-P034"));
        CHECK (ed.voicesLabelText().contains (juce::String (proc.session().status().cost.maxVoices)));
        CHECK (proc.execute (heavy (5, 14)).ok);
        ed.refreshNow();
        CHECK (! proc.session().status().ok() && ed.statusText().contains ("SQN-P033"));
        ed.undo();
        ed.undo();
        ed.refreshNow();
        CHECK (ed.costText().isEmpty());

        // Edits that are pending when the window closes are not lost.
        ed.slotList().row (0)->formulaField().setText ("gate * 0.5", true);
        pump (50);
        base.reset();
        CHECK (proc.session().document().slots[0].formula == "gate * 0.5");
    }
    std::printf (failures == 0 ? "ui smoke: ok\n" : "ui smoke: %d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
