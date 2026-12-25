#include "sqn/preset_session.h"

#include <utility>

#include "sqn/ui_logic.h"

namespace sqn {

namespace {
constexpr size_t kMaster = static_cast<size_t>(Setting::MasterGainDb);

int abOf(const Document& d) { return d.source ? d.source->ab : 0; }
}  // namespace

Command switchPatchCommand(const Document& current, Document next) {
    next.settings[kMaster] = current.settings[kMaster];
    return makeSetPatch(std::move(next));
}

bool isModified(const Document& d) {
    if (!d.source || !d.source->original) return false;
    const Document& original = *d.source->original;
    const Document& automated = d.source->automated ? *d.source->automated : original;
    Document a = d;
    a.settings[kMaster] = original.settings[kMaster];
    // A value that stands where the host put it counts as unchanged.
    auto value = [](auto& mine, const auto& moved, const auto& was) {
        if (mine == moved) mine = was;
    };
    for (size_t i = 0; i < a.knobs.size(); ++i) value(a.knobs[i].value, automated.knobs[i].value, original.knobs[i].value);
    for (size_t i = 0; i < a.macros.size(); ++i) value(a.macros[i].value, automated.macros[i].value, original.macros[i].value);
    for (size_t i = 0; i < a.morphs.size(); ++i) value(a.morphs[i].pos.value, automated.morphs[i].pos.value, original.morphs[i].pos.value);
    value(a.xy.x.value, automated.xy.x.value, original.xy.x.value);
    value(a.xy.y.value, automated.xy.y.value, original.xy.y.value);
    for (size_t i = 0; i < a.settings.size(); ++i) value(a.settings[i], automated.settings[i], original.settings[i]);
    for (size_t i = 0; i < a.slots.size() && i < automated.slots.size() && i < original.slots.size(); ++i)
        value(a.slots[i].bypass, automated.slots[i].bypass, original.slots[i].bypass);
    return serializePatch(a) != serializePatch(original);  // as the file would say it: unused block copies do not count
}

PresetSession::PresetSession(Session& session) : session_(session) {
    places_[0] = places_[1] = session_.document();
    session_.addListener(this);
}
PresetSession::~PresetSession() { session_.removeListener(this); }

CommandResult PresetSession::run(const Command& cmd) {
    if (onBeforeChange) onBeforeChange();
    return session_.execute(cmd);
}

// A project or file state replaces everything: both places start with it.
void PresetSession::documentChanged(const ChangeInfo& info) {
    if (info.cause == Cause::Load) places_[0] = places_[1] = session_.document();
}

CommandResult PresetSession::switchTo(Document next, std::string key, uint64_t fileHash, int program) {
    const Document& now = session_.document();
    next.settings[kMaster] = now.settings[kMaster];
    next.source = nullptr;
    auto source = std::make_shared<PatchSource>();
    source->key = std::move(key);
    source->fileHash = fileHash;
    source->program = program;
    source->ab = abOf(now);
    source->original = std::make_shared<const Document>(next);
    next.source = std::move(source);
    return run(switchPatchCommand(now, std::move(next)));
}

CommandResult PresetSession::load(const PresetEntry& preset) {
    CommandResult r = switchTo(preset.doc, preset.key, preset.fileHash, programOfPreset(preset.key));
    if (r.ok && onPresetLoaded) onPresetLoaded(preset.doc);
    return r;
}
CommandResult PresetSession::initialise() { return switchTo(initDocument(), {}, 0, 0); }
CommandResult PresetSession::loadSound(Document d) { return switchTo(std::move(d), {}, 0, 0); }

CommandResult PresetSession::loadFile(Document d) {
    d.source = nullptr;
    auto source = std::make_shared<PatchSource>();
    source->ab = abOf(session_.document());
    source->original = std::make_shared<const Document>(d);
    d.source = std::move(source);
    return run(makeSetPatch(std::move(d)));
}

CommandResult PresetSession::backToOriginal() {
    const Document& now = session_.document();
    if (!isModified(now)) return {};
    Document next = *now.source->original;
    auto source = std::make_shared<PatchSource>(*now.source);
    source->automated = nullptr;
    next.source = std::move(source);
    return run(switchPatchCommand(now, std::move(next)));
}

std::string PresetSession::key() const { return session_.document().source ? session_.document().source->key : std::string(); }
int PresetSession::program() const { return session_.document().source ? session_.document().source->program : 0; }
bool PresetSession::isProgramOfSound(int program) const {
    const PresetEntry* e = programPreset(program);
    return e != nullptr && session_.document().source != nullptr && session_.document().name == e->name;
}

void PresetSession::adoptProgram(int program) {
    if (!isProgramOfSound(program)) return;
    auto next = std::make_shared<PatchSource>(*session_.document().source);
    next->program = program;
    session_.setSource(std::move(next));
}

bool PresetSession::canSave() const { return key().rfind(kUserKeyPrefix, 0) == 0; }

bool PresetSession::modified(const PresetList* list) const {
    const Document& d = session_.document();
    if (isModified(d)) return true;
    if (!list || !canSave() || list->folderProblem) return false;
    const PresetEntry* e = list->find(d.source->key);
    return e == nullptr || e->fileHash != d.source->fileHash;
}

int PresetSession::ab() const { return abOf(session_.document()); }

CommandResult PresetSession::selectAb(int place) {
    const int from = ab();
    if (place == from || place < 0 || place > 1) return {};
    places_[from] = session_.document();
    Document next = places_[place];
    auto source = next.source ? std::make_shared<PatchSource>(*next.source) : std::make_shared<PatchSource>();
    source->ab = place;
    next.source = source;
    // Both places hold the same sound: only the letter changes, nothing to undo and no note restarts.
    Document same = places_[from];
    same.settings[kMaster] = next.settings[kMaster];
    if (next == same) {
        session_.setSource(source);
        return {};
    }
    return run(switchPatchCommand(session_.document(), std::move(next)));
}

void PresetSession::copyAbToOther() {
    const int here = ab();
    Document other = session_.document();
    if (other.source) {
        auto source = std::make_shared<PatchSource>(*other.source);
        source->ab = 1 - here;
        other.source = std::move(source);
    }
    places_[1 - here] = std::move(other);
}

std::shared_ptr<const Document> PresetSession::ticket() const {
    return session_.document().source ? session_.document().source->original : nullptr;
}

void PresetSession::saved(const PresetWrite& written, const std::shared_ptr<const Document>& ticketThen) {
    if (onBeforeChange) onBeforeChange();
    if (!written.ok || ticket() != ticketThen) return;
    auto next = session_.document().source ? std::make_shared<PatchSource>(*session_.document().source) : std::make_shared<PatchSource>();
    next->key = written.key;
    next->fileHash = written.fileHash;
    next->original = std::make_shared<const Document>(written.document);
    next->automated = nullptr;
    next->program = 0;
    next->byName = false;
    session_.setSource(std::move(next), &written.document);
}

void PresetSession::renamed(const std::string& oldKey, const PresetWrite& written) {
    if (!written.ok) return;
    auto follow = [&](const PatchSource& was) {
        auto next = std::make_shared<PatchSource>(was);
        next->key = written.key;
        next->fileHash = written.fileHash;
        if (was.original) {
            Document original = *was.original;
            original.name = written.document.name;
            next->original = std::make_shared<const Document>(std::move(original));
        }
        if (next->automated) {
            Document automated = *next->automated;
            automated.name = written.document.name;
            next->automated = std::make_shared<const Document>(std::move(automated));
        }
        return next;
    };
    for (Document& p : places_)
        if (p.source && p.source->key == oldKey) {
            p.source = follow(*p.source);
            p.name = written.document.name;
        }
    if (key() != oldKey) return;
    Document current = session_.document();
    current.name = written.document.name;
    session_.setSource(follow(*session_.document().source), &current);
}

void PresetSession::resolve(const PresetList& list) {
    const auto source = session_.document().source;
    if (!source || !source->byName || !source->original) return;
    const std::string name = foldName(source->original->name);
    const PresetEntry* found = nullptr;
    int matches = 0;
    for (const PresetEntry& e : list.entries)
        if (foldName(e.name) == name) {
            found = &e;
            ++matches;
        }
    auto next = std::make_shared<PatchSource>(*source);
    next->byName = false;
    if (matches == 1) {
        next->key = found->key;
        next->fileHash = found->fileHash;
        next->original = std::make_shared<const Document>(found->doc);
        next->automated = nullptr;  // host moves since the load count as changes against the file
    }
    for (Document& p : places_)
        if (p.source == source) p.source = next;
    session_.setSource(std::move(next));
}

}  // namespace sqn
