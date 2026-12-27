// Session: the one object per plugin instance that owns the Document. Message thread only (except the exchange,
// which is the lock-free hand-over to the audio thread). UI, dice and MCP all go through execute().
// Contract: core/docs/commands.md.
#pragma once

#include <array>
#include <cstddef>
#include <deque>
#include <optional>
#include <span>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "blocks.h"
#include "commands.h"
#include "patch_file.h"

namespace sqn {

// Default history depth. Why 200: a long editing session of one patch, small enough to be cheap (an entry is two
// formula texts, at most a few KiB; 200 entries are well below 2 MiB, a SetPatch entry holds a whole document of
// about 40 KiB at most), and old enough steps are not worth keeping.
inline constexpr size_t kDefaultHistoryDepth = 200;

// How the compiled patch relates to the document. A formula with errors is stored in the document, but the
// audio keeps using the last version of that slot that compiled ("fallback"; "0" if there never was one).
struct SlotProblem {
    SlotId slot = 0;
    std::vector<Diagnostic> errors;  // positions refer to the text as typed (bound constants make no difference)
    bool usingFallback = false;
};
// Cost rule (cost.h, SPEC "Rechenkosten und Stimmenzahl"): what the published patch costs and how many voices fit.
struct CostStatus {
    double costPerVoice = 0.0;  // model ns per voice and output sample (reference machine), 0 = nothing published
    int maxVoices = kProductPolyphony;  // the patch allows at most this many voices (1..32), unison voices count
    bool limited = false;       // maxVoices is below the Polyphony setting: the yellow message SQN-P034 applies
};
// A morph node (0..3) or the pad (4) with errors: SQN-P036..P038 (the node outputs 0) or SQN-P039 (control formula; the position
// keeps its last good control formula, else the host parameter: `usingFallback`). Positions refer to the control formula text.
struct NodeProblem {
    int node = 0;
    std::vector<Diagnostic> errors;
    bool usingFallback = false;
};
struct CompileStatus {
    CostStatus cost;
    Diagnostic limitNote;  // SQN-P034 (yellow), only meaningful if cost.limited
    Diagnostic ampNote;     // SQN-P040 (warning, not an error): Amp cannot fall after note-off. Only meaningful if ampNoRelease
    bool ampNoRelease = false;
    bool published = false;  // a snapshot of the current document went to the audio thread
    std::vector<SlotProblem> slots;     // only slots with errors
    std::vector<NodeProblem> nodes;     // only nodes with errors
    std::vector<Diagnostic> patch;      // patch-level errors (no Osc slot, two Amp slots, ...): nothing is published
    std::vector<SlotProblem> warnings;      // SQN-P044 (yellow): a block makes the slot compute at the fast rate
    std::vector<ConstId> danglingBindings;  // bindings whose literal no longer exists
    bool ok() const { return published && slots.empty() && patch.empty() && nodes.empty(); }
};

enum class Cause : uint8_t { Command, Undo, Redo, Load, Host };  // Host: a value the host automation moved (executeFromHost)
struct ChangeInfo {
    uint64_t revision = 0;
    Cause cause = Cause::Command;
    uint32_t mask = 0;  // ChangeMask bits
};

// Listeners run on the message thread, after the document, the snapshot and the status are up to date. They must
// not call execute/undo/redo/load from inside (they get SQN-C018); queue the work instead.
class Listener {
public:
    virtual ~Listener() = default;
    virtual void documentChanged(const ChangeInfo& info) = 0;
};

// True if an Amp formula can never fall after a release (warning "Amp klingt nie aus"); the dice refuses such a throw.
bool ampCannotFall(std::string_view formula);

class Session {
public:
    // `exchange` may be null (dry runs, tests); it must outlive the session.
    explicit Session(PatchExchange* exchange = nullptr, size_t maxHistory = kDefaultHistoryDepth);
    explicit Session(Document initial, PatchExchange* exchange = nullptr, size_t maxHistory = kDefaultHistoryDepth);

    const Document& document() const { return doc_; }
    // True while listeners are being told about a change: every change is refused then (SQN-C018).
    bool notifying() const { return notifying_; }
    // Counts every change of the content (command, undo, redo, load). MCP clients name it to detect conflicts.
    uint64_t revision() const { return revision_; }
    // The same without the values the host moved (executeFromHost) and without steps that only move the master: what MCP
    // clients name, so that running automation or the person's volume does not make every change of theirs a conflict
    // (SPEC-mcp, O11). A client can never change the master.
    uint64_t contentRevision() const { return contentRevision_; }
    // The revision at which the patch was last replaced as a whole (load, SetPatch, undo or redo of one). Text that was
    // typed before that belongs to another sound.
    uint64_t patchRevision() const { return patchRevision_; }
    const CompileStatus& status() const { return status_; }

    // Validates, applies, publishes, records for undo, notifies. A command that does not change anything returns
    // ok with changed == false and does none of that.
    CommandResult execute(const Command& cmd);

    // A value that the host moved (automation, the host's own parameter UI). Only SetParam and SetSetting (anything
    // else: ok == false, SQN-C019). Applies like execute() but is NOT recorded: automation must not fill the undo history,
    // and an undo must not fight it. Revision and listeners (Cause::Host) as usual. Message thread.
    CommandResult executeFromHost(const Command& cmd);

    // Gestures (knob drags): everything between begin and end is one undo step. Each command still applies at once.
    // Nesting is counted. Undo, redo and load close an open gesture first.
    void beginGesture();
    void endGesture();
    bool inGesture() const { return gestureDepth_ > 0; }

    bool canUndo() const { return !undo_.empty() || open_; }
    bool canRedo() const { return !redo_.empty() && !open_; }
    // `keep`: settings that stay as they are now, whatever the step had (MCP's undo leaves the person's volume and limiter).
    CommandResult undo(std::span<const Setting> keep = {});  // ok == false with empty `errors` if there is nothing to undo
    // What undo() would give; nothing if there is nothing to undo or a gesture is open.
    std::optional<Document> undoResult(std::span<const Setting> keep = {}) const;
    // True if undo() would overwrite a value the host moved after the top step was made. Only steps marked as MCP's are
    // watched (the person's own undo is theirs to decide).
    bool undoOverwritesHostValue(std::span<const Setting> keep = {}) const;
    CommandResult redo();
    size_t undoDepth() const { return undo_.size() + (open_ ? 1 : 0); }
    size_t maxHistory() const { return maxHistory_; }

    // The patch level (patch_gain_db) the person last set themselves: what MCP may raise from (spec 3.4). It follows every
    // change of that value that is not MCP's, and a load; accepting a proposal does not move it. It belongs to the state of
    // the sound, so undo and redo bring back the level of then (Document::ai). Not saved.
    double personPatchGain() const { return doc_.ai ? doc_.ai->personGain : doc_.setting(Setting::PatchGainDb); }
    // The last sound the person made themselves: the patch now, or as it was before the steps of MCP that are on top.
    const Document& personSound() const { return personSound_ ? *personSound_ : doc_; }
    bool holdsMcpChanges() const { return personSound_ != nullptr; }

    // The guard (SPEC-mcp 3.4): true while the sound holds a change of an AI that the person has not released, which is
    // exactly while the document carries a mark (Document::ai). The Synth is told at once (Synth::setGuard). The mark is
    // part of the state: undo, redo, A/B and copies of the document carry it; a sound the person loads does not have it.
    // Only the person takes it off: release(), or bringing back a sound released before. Nothing of the MCP server does.
    bool guarded() const { return doc_.ai != nullptr; }
    // "Klang behalten": the sound that is heard now is the person's, as if they had set it themselves, and so is what they
    // make of it from here. Wherever exactly this sound comes back by the person's hand (undo, redo, A/B, "back to
    // original"), it carries no mark; any other sound keeps its own.
    void release();
    size_t releases() const { return releases_; }  // grows with every release
    // For the dice's new throw, which replaces this sound but takes parts of it along (locked slots, knobs and morphs; the
    // effects, voice settings, macros and positions): what `next` has to carry. Null: nothing the AI wrote is left in it, or
    // there is no guard.
    std::shared_ptr<const AiChange> aiAfterThrow(const Document& next) const;

    // Who made a step (SPEC-mcp, O16): steps recorded while the mark is set are "from MCP", and only such a step may be
    // taken back by MCP. A step keeps its mark through undo and redo.
    void setMcpMark(bool on) {
        if (on && !personSound_) personSound_ = std::make_shared<const Document>(doc_);
        mcpMark_ = on;
    }
    bool topStepIsMcp() const { return !open_ && !undo_.empty() && undo_.back().mcp; }

    // Replaces the document (file load, preset). Not a command: the history is cleared. Compiles and publishes
    // synchronously, so the first audio block already uses the loaded patch.
    CommandResult load(Document d);

    // File and plug-in state (patch_file.h): the same bytes for .sqnpatch files, VST3, AU and the standalone app.
    // save() is the document as it is now. loadFromBytes() parses strictly (untrusted input) and then load()s, so
    // the formulas are compiled and published synchronously before it returns. On a format error nothing changes
    // (`errors` has SQN-F or SQN-C, the same shape as a failed command). `warnings` (optional) gets SQN-F015
    // for ignored unknown fields.
    //
    // Data safety: if loadFromBytes() fails (damaged file, or saved by a newer SQN: SQN-F010/F011), the bytes are
    // kept, and save() returns them unchanged until a real change happens (any command, undo, redo, or a successful
    // load; host automation does not count). So re-saving a project in an older SQN never overwrites the user's patch.
    std::string save() const { return held_.empty() ? serializePatch(doc_) : held_; }
    bool holdsRejectedState() const { return !held_.empty(); }
    CommandResult loadFromBytes(std::string_view bytes, std::vector<Diagnostic>* warnings = nullptr);

    // The plug-in's and the app's state: save(), and in addition that the guard is on. Preset files never carry that.
    // A state without it loads as released.
    std::string saveState() const;
    // The same from a copy of the document, for a thread that may not touch the Session.
    static std::string stateBytes(const Document& d, bool guarded);
    CommandResult loadState(std::string_view bytes, std::vector<Diagnostic>* warnings = nullptr);

    // The Synth that gets the document's engine settings (voices, mode, glide, pitch bend, A4): once now and after
    // every change of the settings (also undo, redo, load). Message thread; the Synth must outlive the session or be
    // detached with nullptr.
    void setSynth(Synth* synth);
    // Sample rate for the cost cap in status().cost (the Synth applies the same rule itself); setSynth takes it from the Synth.
    // Call when the host rate changes. Message thread.
    void setSampleRate(double sampleRate);
    double sampleRate() const { return sampleRate_; }  // what the host runs at, 48000 while there is none

    // The library that typed block calls take their copy from (default: the built-in blocks; nullptr: none). The patch
    // computes with its copies only, so changing the library changes no sound. Must outlive the session.
    void setBlockLibrary(const BlockLibrary* library) { blocks_ = library; }

    // Sets where the current document came from (after saving or renaming a preset, or when it was found by name). No
    // history entry. `saved` (optional) also gives the document the name and meta text that were written to the file.
    void setSource(std::shared_ptr<const PatchSource> source, const Document* saved = nullptr);

    void addListener(Listener* l);
    void removeListener(Listener* l);

private:
    struct Entry {
        std::vector<Command> forward;  // in application order
        std::vector<Command> inverse;  // in undo order (newest first)
        std::vector<uint64_t> keys;    // coalesce key per forward command
        bool mcp = false;              // see setMcpMark
        std::shared_ptr<const AiChange> aiBefore, aiAfter;  // Document::ai around the step
        std::vector<std::pair<uint64_t, Command>> moved;  // MCP steps only: what the host moved since (latest per value)
    };
    void record(const std::vector<const CommandResult*>& results, const std::shared_ptr<const AiChange>& aiBefore);
    // Gives the document, and what "back to original" returns to if it is new, the mark of a new change of an AI.
    void markAi(Document& d) const;
    CommandResult loadBytes(std::string_view bytes, std::vector<Diagnostic>* warnings, bool state);
    // Keeps the history within its limits. Steps of MCP never push out one of the person's: the limit counts the person's
    // steps, and MCP's have their own, smaller one; beyond it neighbouring steps are joined into one.
    void trim();
    void join(Entry& older, Entry&& newer, size_t olderIndex);
    void closeGesture();
    void commit(Cause cause, uint32_t mask, bool onlyMaster = false);
    // True if the settings and values went to the Synth before the publish (a whole patch).
    bool compileAndPublish();
    CommandResult step(std::deque<Entry>& from, std::deque<Entry>& to, bool undoing, std::span<const Setting> keep = {});

    Document doc_;
    std::string held_;  // raw state that failed to load, see save()
    // A whole patch came in (SetPatch, load, undo or redo of one) and has not been published yet: the next publish says so.
    // Stays set if the patch cannot be compiled, until a later edit makes it publishable.
    bool wholePending_ = false;
    PatchExchange* exchange_;
    Synth* synth_ = nullptr;
    const BlockLibrary* blocks_ = &BlockLibrary::builtin();
    double sampleRate_ = 48000.0;
    void updateCost(CompileStatus& st, double costPerVoice);
    size_t maxHistory_;
    uint64_t revision_ = 0, patchRevision_ = 0;
    uint64_t contentRevision_ = 0;
    CompileStatus status_;
    std::unordered_map<SlotId, std::string> lastGood_;  // last formula text per slot that compiled
    std::array<std::string, kNumMorphs> lastGoodControl_;  // last control formula per morph node that compiled ("" = none)
    std::deque<Entry> undo_, redo_;
    std::optional<Entry> open_;  // the entry of the open gesture
    int gestureDepth_ = 0;
    bool mcpMark_ = false;
    bool synthGuarded_ = false;  // the Synth was told of the guard and not yet of its end
    // Before doc_ becomes `next` without the MCP mark: the last own sound stays what it was.
    void keepOwnSound(const Document& next);
    size_t releases_ = 0;
    std::deque<Document> kept_;  // the sounds released, newest last (soundOf)
    void dropMarkIfKept(Document& d) const;
    std::shared_ptr<const Document> personSound_;  // see personSound()
    bool notifying_ = false;
    std::vector<Listener*> listeners_;
};

}  // namespace sqn
