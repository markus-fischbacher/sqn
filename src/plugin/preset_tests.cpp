// Preset management inside the plug-in (processor, editor paths and the file thread), without a host and without a window:
// the DAW program list, the master volume on a change (V16), nothing read while constructing, and the background service.
// SQN_USER_DIR must point to a folder of its own (ctest sets it); the trash is a folder inside it, never the real one.
#include "LibraryPanel.h"
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "UserSettings.h"
#include "sqn/ui_logic.h"

#include <cstdio>
#include <fstream>

namespace
{
int failures = 0, checks = 0;
#define CHECK(c) do { ++checks; if (! (c)) { ++failures; std::printf ("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

void pumpUntil (const std::function<bool()>& ready)
{
    for (int i = 0; i < 500 && ! ready(); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
}

double master (SqnProcessor& p) { return p.session().document().setting (sqn::Setting::MasterGainDb); }
void setMaster (SqnProcessor& p, double v) { p.execute (sqn::SetSetting { sqn::Setting::MasterGainDb, v }); }
std::string nameOf (SqnProcessor& p) { return p.session().document().name; }
std::string stateOf (SqnProcessor& p)
{
    juce::MemoryBlock b;
    p.getStateInformation (b);
    return { static_cast<const char*> (b.getData()), b.getSize() };
}

struct ProgramCounter : juce::AudioProcessorListener
{
    int changes = 0;
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { changes += d.programChanged ? 1 : 0; }
};

struct FolderTrash : sqn::Trash
{
    juce::File dir;
    bool moveToTrash (const std::filesystem::path& p) override
    {
        dir.createDirectory();
        const juce::File f (juce::String::fromUTF8 (sqn::utf8FromPath (p).c_str()));
        return f.moveFileTo (dir.getNonexistentChildFile (f.getFileNameWithoutExtension(), f.getFileExtension()));
    }
};

void programTests (const juce::String& root)
{
    std::printf ("program list\n");
    SqnProcessor p;
    ProgramCounter counter;
    p.addListener (&counter);
    CHECK (p.getNumPrograms() == 128);
    CHECK (p.getCurrentProgram() == 0);
    CHECK (p.getProgramName (0) == juce::String (juce::String (std::getenv ("SQN_LANG")) == "de" ? "Aktueller Klang" : "Current sound"));
    juce::StringArray lines;
    juce::File (root + "/core/tests/program_list.txt").readLines (lines);
    lines.removeEmptyStrings();
    for (int i = lines.size(); --i >= 0;)
        if (lines[i].startsWithChar ('#'))
            lines.remove (i);
    CHECK (lines.size() == 4);
    for (int i = 0; i < lines.size(); ++i)
        CHECK (p.getProgramName (i + 1).equalsIgnoreCase (lines[i]));
    CHECK (p.getProgramName (5) == "-" && p.getProgramName (127) == "-");

    // Program 0, a free place and nonsense do nothing.
    setMaster (p, -20.0);
    const auto before = stateOf (p);
    const auto depth = p.session().undoDepth();
    for (int i : { 0, 5, 127, 128, -1 })
        p.setCurrentProgram (i);
    CHECK (stateOf (p) == before && p.session().undoDepth() == depth && counter.changes == 0);

    // A factory preset: one undo step, the master stays, the host hears of the number.
    p.setCurrentProgram (1);
    CHECK (nameOf (p) == "Kick" && juce::exactlyEqual (master (p), -20.0) && p.getCurrentProgram() == 1 && counter.changes == 1);
    CHECK (p.session().undoDepth() == depth + 1 && p.presets().key() == "factory:kick");
    p.undo();
    CHECK (stateOf (p) == before && p.getCurrentProgram() == 0 && counter.changes == 2);
    p.redo();
    CHECK (p.getCurrentProgram() == 1);
    p.presets().load (*sqn::programPreset (4));  // picked in SQN: the same number
    CHECK (p.getCurrentProgram() == 4 && nameOf (p) == "Pad");

    // From another thread it goes over to the message thread.
    std::atomic<bool> done { false };
    juce::Thread::launch ([&] { p.setCurrentProgram (2); done = true; });
    pumpUntil ([&] { return done.load(); });
    CHECK (done && nameOf (p) == "Bass" && p.getCurrentProgram() == 2);

    // Automation moves values: no "changed" mark, the program stays.
    for (auto* q : p.hostParams())
        if (q->spec.id == "m1")
            q->setValueNotifyingHost (0.77f);
    p.pollHostParams();
    CHECK (! p.presets().modified() && p.getCurrentProgram() == 2);

    // A loaded project is "current sound", and a host that then picks program 0 changes nothing.
    const auto project = stateOf (p);
    p.setStateInformation (project.data(), static_cast<int> (project.size()));
    CHECK (p.getCurrentProgram() == 0 && stateOf (p) == project);
    p.setCurrentProgram (0);
    CHECK (stateOf (p) == project);
    p.removeListener (&counter);
}

void editorPathTests()
{
    std::printf ("editor paths keep the master volume (V16)\n");
    SqnProcessor p;
    p.startChoiceDone();
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    setMaster (p, -23.0);
    const auto& list = sqn::builtinPresets();
    for (int i = 0; i < static_cast<int> (list.size()); ++i)
    {
        ed.applyPresetChoice (i + 1);
        CHECK (nameOf (p) == list[static_cast<size_t> (i)].doc.name && juce::exactlyEqual (master (p), -23.0) && ! p.presets().modified());
    }
    p.presets().loadSound (sqn::builtinTemplates().front().doc);  // what the start picker calls
    CHECK (juce::exactlyEqual (master (p), -23.0) && p.presets().key().empty());

    // "Load patch file" brings its own master.
    auto d = sqn::initDocument();
    d.settings[static_cast<size_t> (sqn::Setting::MasterGainDb)] = -3.0;
    const juce::File f = ui::UserSettings::folder().getChildFile ("elsewhere.sqnpatch");
    f.replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (d).c_str()), false, false, "\n");
    ed.loadPatchFile (f);
    CHECK (juce::exactlyEqual (master (p), -3.0) && ! p.presets().modified());
}

void libraryTests()
{
    std::printf ("block library next to the presets\n");
    SqnProcessor p;
    p.startChoiceDone();
    p.prepareToPlay (48000.0, 256);
    std::unique_ptr<juce::AudioProcessorEditor> base (p.createEditor());
    auto& ed = static_cast<SqnEditor&> (*base);
    ed.setSize (960, 600);
    ed.setView (SqnEditor::View::Expert);  // the library belongs to the expert view
    p.presets().load (*sqn::programPreset (1));
    setMaster (p, -17.0);
    ed.openLibrary();
    auto* lib = ed.libraryPanel();
    CHECK (lib != nullptr);
    if (lib == nullptr)
        return;
    int row = -1;
    for (int i = 0; i < lib->rowCount() && row < 0; ++i)
        if (lib->rowInfo (i).kind == ui::LibraryPanel::RowInfo::Kind::Sound)
            row = i;
    CHECK (row >= 0 && lib->listenButton (row) != nullptr && lib->useButton (row) != nullptr);
    if (row < 0)
        return;

    // "Listen" leaves the sound, its origin and the history alone.
    const auto before = stateOf (p);
    const auto depth = p.session().undoDepth();
    lib->listenButton (row)->onClick();
    CHECK (p.previewPlaying() && stateOf (p) == before && p.session().undoDepth() == depth && p.presets().key() == "factory:kick" && ! p.presets().modified());

    // Loading a whole sound: like the start picker, no origin, the master stays, one undo step. (It closes the library.)
    lib->useButton (row)->onClick();
    CHECK (stateOf (p) != before && p.presets().key().empty() && p.getCurrentProgram() == 0 && ! p.presets().modified());
    CHECK (juce::exactlyEqual (master (p), -17.0) && p.session().undoDepth() == depth + 1);
    p.undo();
    CHECK (stateOf (p) == before && p.presets().key() == "factory:kick" && p.getCurrentProgram() == 1);
}

void serviceTests()
{
    std::printf ("background service\n");
    const juce::File user = ui::UserSettings::folder();
    FolderTrash trash;
    trash.dir = user.getChildFile ("test-trash");
    sqn::PresetWrite written;
    std::string project;
    {
        SqnProcessor p;
        auto& service = p.presetService();
        service.setTrash (trash);
        CHECK (! service.scanned() && service.list()->entries.size() == 4);  // the factory presets at once
        CHECK (! user.getChildFile ("Presets").exists());

        auto d = sqn::initDocument();
        d.name = "Mine";
        auto result = std::make_shared<sqn::PresetWrite>();
        bool done = false;
        service.run ([result, d] (sqn::PresetFolder& f) { *result = f.saveAs (d); },
                     [&] { done = juce::MessageManager::getInstance()->isThisTheMessageThread(); });
        pumpUntil ([&] { return done; });
        written = *result;
        CHECK (done && written.ok && service.scanned() && service.list()->find (written.key) != nullptr);

        // A project with that name: the next list gives it its origin.
        project = sqn::serializePatch (d);
        p.setStateInformation (project.data(), static_cast<int> (project.size()));
        CHECK (p.presets().key().empty());
        bool refreshed = false;
        service.refresh ([&] { refreshed = true; });
        pumpUntil ([&] { return refreshed; });
        CHECK (p.presets().key() == written.key && ! p.presets().modified (service.list().get()));
        CHECK (p.getCurrentProgram() == 0 && stateOf (p) == project);

        // A change from outside is seen by the poll.
        const juce::File file = user.getChildFile ("Presets").getChildFile ("Mine.sqnpatch");
        d.slots[1].formula = "0";
        file.replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (d).c_str()), false, false, "\n");
        service.refreshIfChanged();
        pumpUntil ([&] { return p.presets().modified (service.list().get()); });
        CHECK (p.presets().modified (service.list().get()));

        // Closing the instance does not drop a save that was asked for.
        d.name = "Last";
        service.run ([d] (sqn::PresetFolder& f) { f.saveAs (d); });
    }
    CHECK (user.getChildFile ("Presets").getChildFile ("Last.sqnpatch").existsAsFile());
}
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2 || std::getenv ("SQN_USER_DIR") == nullptr)
    {
        std::printf ("usage: SQN_USER_DIR=<empty folder> sqn_preset_plugin_tests <repo root>\n");
        return 2;
    }
    const juce::File user = ui::UserSettings::folder();
    user.deleteRecursively();
    {
        SqnProcessor p;
        juce::String name = p.getProgramName (0);
        CHECK (! user.exists());  // constructing the plug-in reads and writes nothing
    }
    programTests (juce::String (argv[1]));
    editorPathTests();
    libraryTests();
    serviceTests();
    std::printf ("\npreset plug-in tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
