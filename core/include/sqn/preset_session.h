// What one instance knows about the preset it plays (docs/SPEC-presetverwaltung-v0.1.md sections 6 and 9): origin, the
// "changed" mark, back to original, A/B and initialise. No UI, no files. Message thread, like the Session.
#pragma once

#include <functional>
#include <optional>
#include <string>

#include <memory>

#include "preset_files.h"
#include "session.h"

namespace sqn {

// The one way a whole patch comes in while the person keeps listening (preset, template, A/B, back to original, initialise,
// DAW program): the master volume stays (V16). Only "load patch file" and loading a project bring their own.
Command switchPatchCommand(const Document& current, Document next);

// The "changed" mark: the document differs from its original. The master volume (it stays on a switch) and values that only
// the host moved do not count.
bool isModified(const Document& d);

class PresetSession : private Listener {
public:
    explicit PresetSession(Session& session);
    ~PresetSession() override;
    PresetSession(const PresetSession&) = delete;
    PresetSession& operator=(const PresetSession&) = delete;

    CommandResult load(const PresetEntry& preset);  // one undo step, like all of the following
    // Called after load() brought a preset in (browser, arrows, DAW program list, drag and drop): not for the other ways.
    std::function<void(const Document&)> onPresetLoaded;
    // Called before an action here changes the session, or saving takes its origin: whoever holds a gesture open ends it.
    std::function<void()> onBeforeChange;
    CommandResult initialise();                     // the Init sound, no origin
    CommandResult loadSound(Document d);            // a template, a whole sound or a dice throw: no origin, master stays
    CommandResult loadFile(Document d);             // "load patch file": no origin, brings its own master
    CommandResult backToOriginal();                 // only does something while the patch is modified

    std::string key() const;  // the origin, "" = none
    int program() const;      // the DAW program that stands for the sound, 0 = current sound
    // A restored state has no program number. A host that kept one says it again: if the sound is called like that factory
    // program, adoptProgram takes the number over without loading anything (no undo step).
    bool isProgramOfSound(int program) const;
    void adoptProgram(int program);
    bool canSave() const;     // a user preset is the origin: "Save" may write over it, else it is "Save as"
    // The mark of the header. With `list`: also true if the origin's file was changed or removed from outside.
    bool modified(const PresetList* list = nullptr) const;

    int ab() const;                    // 0 = A, 1 = B
    CommandResult selectAb(int place);  // keeps the current state in the place that is left
    void copyAbToOther();

    // After a file job (PresetFolder) came back. Take ticket() together with document() when the job is started: if
    // another sound has come in meanwhile, saved() leaves it alone.
    std::shared_ptr<const Document> ticket() const;
    void saved(const PresetWrite& written, const std::shared_ptr<const Document>& ticket);  // the written preset is the origin now
    void renamed(const std::string& oldKey, const PresetWrite& written);  // the current sound follows its preset's new name

    // After a project was loaded: the preset with exactly this name becomes the origin and its file the original (V10).
    // Call it with every new list; it does nothing unless a loaded state is waiting.
    void resolve(const PresetList& list);

private:
    void documentChanged(const ChangeInfo& info) override;
    CommandResult switchTo(Document next, std::string key, uint64_t fileHash, int program);

    CommandResult run(const Command& cmd);

    Session& session_;
    Document places_[2];
};

}  // namespace sqn
