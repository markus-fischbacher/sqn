// The editor's side of the preset management (docs/SPEC-presetverwaltung-v0.1.md sections 5 to 8): the browser layer, the
// arrows and the name in the header, loading, and import by button or drag and drop.
#include "PluginEditor.h"

namespace
{
constexpr int kRenameId = 1004, kTrashId = 1005, kFolderId = 1006, kImportId = 1007;

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
std::vector<std::filesystem::path> paths (const juce::StringArray& files)
{
    std::vector<std::filesystem::path> out;
    for (const auto& f : files)
        out.push_back (sqn::pathFromUtf8 (f.toStdString()));
    return out;
}
}

void SqnEditor::openPresets()
{
    if (browser != nullptr)
        return;
    slots.flush();
    assist.hide();
    learn.set (-1);
    ui::PresetBrowser::Actions a;
    const auto safe = juce::Component::SafePointer<SqnEditor> (this);
    auto later = [safe] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closePresets(); }); };  // not from inside its own button
    a.close = later;
    a.flush = [this] { slots.flush(); };
    a.load = [this] (const sqn::PresetEntry& e) { loadPreset (e); };
    a.initialise = [this] { initialisePreset(); };
    a.more = [this] { presetMenu(); };
    a.help = [this] { openHelpPage ("guide/presets.md"); };
    a.showHelp = [this] (const sqn::Diagnostic& d) { showHelp (d); };
    a.changed = [this] { updatePresetHeader(); };
    browser = std::make_unique<ui::PresetBrowser> (proc, presetFilter, std::move (a));
    addAndMakeVisible (*browser);
    browser->setBounds (getLocalBounds());
    if (helpOverlay != nullptr)
        helpOverlay->toFront (false);
    browser->listBox().grabKeyboardFocus();
}

void SqnEditor::closePresets()
{
    if (browser == nullptr)
        return;
    browser.reset();
    grabKeyboardFocus();
}

void SqnEditor::updatePresetHeader()
{
    const auto& d = proc.session().document();
    const auto name = d.name.empty() ? juce::String::fromUTF8 ("\xe2\x80\x93") : utf8 (d.name);
    const bool changed = proc.presets().modified (proc.presetService().list().get());
    presetButton.setButtonText (changed ? name + " *" : name);
    presetButton.setTooltip (ui::tr (changed ? ui::Text::header_preset_changed_tooltip : ui::Text::header_preset_tooltip, { { "name", name } }));
}

// A switch of the preset asks nothing (V8): it is one undo step, and the line says so if changes went with it.
void SqnEditor::switchPreset (const std::function<sqn::CommandResult()>& load)
{
    slots.flush();
    const bool lost = sqn::isModified (proc.session().document());
    const auto result = load();
    const auto text = result.ok && result.changed && lost ? ui::tr (ui::Text::preset_discarded) : juce::String();
    if (text.isNotEmpty())
        showMessage (text);
    else
        showMessage (result);
    if (browser != nullptr)
        browser->say (text);
    updatePresetHeader();
}

void SqnEditor::loadPreset (const sqn::PresetEntry& e) { switchPreset ([this, &e] { return proc.presets().load (e); }); }
void SqnEditor::initialisePreset() { switchPreset ([this] { return proc.presets().initialise(); }); }

// Previous and next go through the list as the browser shows it now (search and filters), around the ends.
void SqnEditor::stepPreset (int step)
{
    auto& service = proc.presetService();
    if (! service.scanned())
    {
        service.refresh ([safe = juce::Component::SafePointer<SqnEditor> (this), step] { if (safe != nullptr) safe->stepPreset (step); });
        return;
    }
    const auto list = service.list();
    if (const auto* e = sqn::presetNeighbour (sqn::filterPresets (*list, presetFilter), proc.presets().key(), step))
        loadPreset (*e);
}

// The "More" menu of the browser: everything that is not a button there.
juce::PopupMenu SqnEditor::buildPresetMenu()
{
    const bool own = browser != nullptr && browser->targetIsOwn();
    juce::PopupMenu m;
    m.addItem (kRenameId, ui::tr (ui::Text::preset_menu_rename), own);
    m.addItem (kTrashId, ui::tr (ui::Text::preset_menu_trash), own);
    m.addItem (kFolderId, ui::tr (ui::Text::preset_menu_folder));
    m.addSeparator();
    m.addItem (kImportId, ui::tr (ui::Text::preset_menu_import));
    m.addItem (kSaveFileMenuId, ui::tr (ui::Text::preset_save_file));
    m.addItem (kLoadFileMenuId, ui::tr (ui::Text::preset_load_file));
    m.addSeparator();
    m.addItem (kTemplatesMenuId, ui::tr (ui::Text::preset_templates));
    if (currentView == View::Expert)
        m.addItem (kLibraryMenuId, ui::tr (ui::Text::lib_menu));
    return m;
}

void SqnEditor::applyPresetChoice (int result)
{
    if (result == kLoadFileMenuId)
        loadFile();
    else if (result == kSaveFileMenuId)
        saveFile();
    else if (result == kTemplatesMenuId)
    {
        closePresets();
        openTemplatePicker();  // the start picker, on request; a choice is one undoable step as at the start
    }
    else if (result == kLibraryMenuId)
    {
        closePresets();
        openLibrary();
    }
    else if (result == kRenameId && browser != nullptr)
        browser->rename();
    else if (result == kTrashId && browser != nullptr)
        browser->remove();
    else if (result == kFolderId && browser != nullptr)
        browser->openFolder();
    else if (result == kImportId)
        chooseImport();
    else
    {
        // A factory preset (or Init) by its place in the built-in list: tests and the gallery.
        const auto& list = sqn::builtinPresets();
        if (result >= 1 && result <= static_cast<int> (list.size()))
        {
            if (const auto* preset = sqn::programPreset (sqn::programOfPreset (sqn::kFactoryKeyPrefix + std::string (list[static_cast<size_t> (result - 1)].id))))
                loadPreset (*preset);
            else
                initialisePreset();
        }
    }
}

void SqnEditor::presetMenu()
{
    if (browser == nullptr)
        return;
    buildPresetMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&browser->footerButton ("more")),
                                     [safe = juce::Component::SafePointer<SqnEditor> (this)] (int result)
    {
        if (safe != nullptr && result != 0)
            safe->applyPresetChoice (result);
    });
}

void SqnEditor::chooseImport()
{
    chooser = std::make_unique<juce::FileChooser> (ui::tr (ui::Text::preset_import_title), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.sqnpatch");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                          [safe = juce::Component::SafePointer<SqnEditor> (this)] (const juce::FileChooser& fc)
    {
        juce::StringArray files;
        for (const auto& f : fc.getResults())
            files.add (f.getFullPathName());
        if (safe != nullptr && ! files.isEmpty())
            safe->importPresets (files);
    });
}

// Section 8: the files are checked and copied into the own folder; exactly one file is loaded afterwards.
void SqnEditor::importPresets (const juce::StringArray& files)
{
    auto out = std::make_shared<sqn::PresetImport>();
    proc.presetService().run ([out, from = paths (files)] (sqn::PresetFolder& f) { *out = f.importFiles (from); },
                              [safe = juce::Component::SafePointer<SqnEditor> (this), out, one = files.size() == 1]
    {
        if (safe == nullptr)
            return;
        auto& ed = *safe;
        juce::String text;
        if (out->error.has_value())
            text = ui::msg (*out->error) + " (" + juce::String (out->error->code) + ")";
        else
        {
            text = ui::tr (ui::Text::preset_imported, { { "n", juce::String (out->imported) }, { "m", juce::String (static_cast<int> (out->rejected.size())) } });
            juce::StringArray reasons;
            for (const auto& r : out->rejected)
                if (reasons.size() < 3)  // the line is short; the message of each is on its help page
                    reasons.add (ui::msg (r.reason) + " (" + juce::String (r.reason.code) + ")");
            if (! reasons.isEmpty())
                text << " " << reasons.joinIntoString (" ") << (out->rejected.size() > 3 ? " ..." : "");
        }
        if (one && out->keys.size() == 1)
        {
            const auto list = ed.proc.presetService().list();
            if (const auto* e = list->find (out->keys.front()))
                ed.loadPreset (*e);
        }
        ed.showMessage (text);
        if (ed.browser != nullptr)
        {
            ed.browser->refresh();
            ed.browser->say (text);
        }
    });
}

bool SqnEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase (sqn::kPatchFileExtension))
            return true;
    return false;
}

void SqnEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (picker != nullptr)
    {
        proc.startChoiceDone();
        closeTemplatePicker();
    }
    importPresets (files);
}
