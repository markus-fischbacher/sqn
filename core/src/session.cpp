#include "sqn/session.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <string_view>

#include "sqn/cost.h"
#include "sqn/dice.h"

namespace sqn {

namespace {

// Diagnostics come from the compiled text, where bound constants read `k<n>`. Maps a position back to the text as
// typed, so the UI marks the right characters.
Diagnostic toTyped(const Document& d, const SlotDoc& s, Diagnostic e) {
    std::vector<const ConstBinding*> mine;
    for (const ConstBinding& b : d.bindings)
        if (b.slot == s.id) mine.push_back(&b);
    if (mine.empty()) return e;
    std::sort(mine.begin(), mine.end(), [](auto* a, auto* b) { return a->ordinal < b->ordinal; });
    const FormulaScan scan = scanFormula(s.formula);
    int delta = 0;  // compiled position - typed position, before the current literal
    for (const ConstBinding* b : mine) {
        if (b->ordinal >= static_cast<int>(scan.literals.size())) continue;
        const auto sp = scan.literals[static_cast<size_t>(b->ordinal)];
        const int effPos = sp.pos + delta;
        const int effLen = static_cast<int>(std::to_string(b->knob + 1).size()) + 1;
        if (e.pos < effPos) break;
        if (e.pos < effPos + effLen) {
            e.pos = sp.pos;
            e.length = sp.len;
            return e;
        }
        delta += effLen - sp.len;
    }
    e.pos -= delta;
    return e;
}

}  // namespace

// Conservative: true only if every name in the formula is a constant, a pure function or an input that is fixed for the life of a
// note (note, vel, freq, sr, knobs, macros, mod wheel). Anything that can change over time or after a release (t, t_off, gate,
// beat, bar, slots, morph nodes, the pad, and the functions with state) counts as "may fall": no warning. Unknown names too.
bool ampCannotFall(std::string_view f) {
    static const char* const kFixed[] = {"pi",   "tau",  "phi",  "e",    "note",  "vel",   "freq", "sr",    "modwheel", "sin",  "cos",  "tan",   "tanh", "exp",
                                         "exp2", "log",  "log2", "sqrt", "abs",   "sign",  "floor", "ceil", "round",    "frac", "sin1", "cos1",  "arcsin",
                                         "arccos", "arctan", "tri", "saw", "mtof", "ftom", "db",   "pow",  "min",   "max",  "mod",  "sqr", "wrapdist",
                                         "gauss", "clamp", "select", "smoothstep"};
    size_t i = 0;
    while (i < f.size()) {
        const unsigned char c = static_cast<unsigned char>(f[i]);
        if (std::isdigit(c) || (c == '.' && i + 1 < f.size() && std::isdigit(static_cast<unsigned char>(f[i + 1])))) {  // a number, with its exponent
            while (i < f.size() && (std::isdigit(static_cast<unsigned char>(f[i])) || f[i] == '.')) ++i;
            if (i < f.size() && (f[i] == 'e' || f[i] == 'E')) {
                size_t j = i + 1;
                if (j < f.size() && (f[j] == '+' || f[j] == '-')) ++j;
                if (j < f.size() && std::isdigit(static_cast<unsigned char>(f[j]))) {
                    while (j < f.size() && std::isdigit(static_cast<unsigned char>(f[j]))) ++j;
                    i = j;
                }
            }
        } else if (std::isalpha(c) || c == '_') {
            size_t j = i;
            while (j < f.size() && (std::isalnum(static_cast<unsigned char>(f[j])) || f[j] == '_')) ++j;
            const std::string name(f.substr(i, j - i));
            i = j;
            bool ok = std::any_of(std::begin(kFixed), std::end(kFixed), [&](const char* k) { return name == k; });
            if (!ok && name.size() >= 2 && (name[0] == 'k' || name[0] == 'm') && std::all_of(name.begin() + 1, name.end(), [](char ch) { return std::isdigit(static_cast<unsigned char>(ch)) != 0; })) ok = true;
            if (!ok) return false;
        } else {
            ++i;
        }
    }
    return true;
}

namespace {

constexpr size_t kJoinedCommands = 16;

// What a change of these kinds alone cannot make louder.
constexpr uint32_t kSilentChanges = ChangeLayout | ChangeName | ChangeDice;

// The end of a state whose guard is on, inserted before the closing brace of the patch.
constexpr std::string_view kGuardField = ",\n  \"ai_unreleased\": true\n}\n";

std::string signature(const CompileStatus& s) {
    std::string out = s.published ? "P" : "-";
    if (s.ampNoRelease) out += "A";
    if (s.cost.limited) out += "L" + std::to_string(s.cost.maxVoices);  // a changed limit is a status change (yellow message)
    for (const SlotProblem& p : s.slots) {
        out += "|s" + std::to_string(p.slot) + (p.usingFallback ? "f" : "");
        for (const Diagnostic& e : p.errors) out += "," + e.code + "@" + std::to_string(e.pos);
    }
    for (const Diagnostic& e : s.patch) out += "|" + e.code;
    for (const SlotProblem& p : s.warnings) out += "|w" + std::to_string(p.slot);
    for (const NodeProblem& n : s.nodes) {
        out += "|n" + std::to_string(n.node) + (n.usingFallback ? "f" : "");
        for (const Diagnostic& e : n.errors) out += "," + e.code + "@" + std::to_string(e.pos);
    }
    for (ConstId id : s.danglingBindings) out += "|d" + std::to_string(id);
    return out;
}

CommandResult busy() {
    CommandResult r;
    r.ok = false;
    r.errors.push_back(makeDiagnostic(ErrorId::CmdBusy, 0, 1));
    return r;
}

}  // namespace

Session::Session(PatchExchange* exchange, size_t maxHistory) : exchange_(exchange), maxHistory_(std::max<size_t>(1, maxHistory)) {
    compileAndPublish();
}
Session::Session(Document initial, PatchExchange* exchange, size_t maxHistory)
    : doc_(std::move(initial)), exchange_(exchange), maxHistory_(std::max<size_t>(1, maxHistory)) {
    compileAndPublish();
}

void Session::setSynth(Synth* synth) {
    synth_ = synth;
    if (synth_) {
        synthGuarded_ = guarded();
        synth_->setGuard(synthGuarded_);
        setSampleRate(synth_->sampleRate());
        applyEngineSettings(doc_, *synth_);
        applyParams(doc_, *synth_);
        uint32_t mask = 0;
        for (size_t i = 0; i < doc_.slots.size() && i < static_cast<size_t>(kNumSlots); ++i)
            if (doc_.slots[i].bypass) mask |= 1u << i;
        synth_->setSlotBypass(mask);
    }
}

// The cap at the current sample rate (rejection is defined at 48 kHz in compilePatch, the cap scales with the rate).
void Session::updateCost(CompileStatus& st, double costPerVoice) {
    st.cost.costPerVoice = costPerVoice;
    FxValues fx{};
    for (int i = 0; i < kFxCount; ++i) fx[static_cast<size_t>(i)] = static_cast<float>(effectiveSetting(doc_, settingOf(static_cast<Fx>(i))));
    st.cost.maxVoices = cost::voicesAtRate(costPerVoice, sampleRate_, cost::effectsNs(fx));
    st.cost.limited = st.cost.maxVoices < static_cast<int>(doc_.setting(Setting::Polyphony));
    st.limitNote = st.cost.limited ? makeDiagnostic(ErrorId::VoicesLimited, 0, 1, {std::to_string(st.cost.maxVoices)}) : Diagnostic{};
}

void Session::setSampleRate(double sampleRate) {
    if (!(sampleRate > 0.0) || sampleRate == sampleRate_) return;
    sampleRate_ = sampleRate;
    if (!status_.published) return;
    const std::string before = signature(status_);
    updateCost(status_, status_.cost.costPerVoice);
    if (signature(status_) != before) {
        const ChangeInfo info{revision_, Cause::Host, ChangeStatus};
        const std::vector<Listener*> copy = listeners_;
        notifying_ = true;
        for (Listener* l : copy) l->documentChanged(info);
        notifying_ = false;
    }
}

void Session::addListener(Listener* l) {
    if (l && std::find(listeners_.begin(), listeners_.end(), l) == listeners_.end()) listeners_.push_back(l);
}
void Session::removeListener(Listener* l) { listeners_.erase(std::remove(listeners_.begin(), listeners_.end(), l), listeners_.end()); }

// Compiles the document and hands it to the audio thread. A slot whose formula has errors keeps its last good
// formula ("0" if it never had one), so one typo does not freeze the other slots or silence the patch.
// If the document cannot be compiled even then (no Osc slot, two Amp slots, ...), nothing is published.
bool Session::compileAndPublish() {
    bool handedOver = false;
    CompileStatus st;
    bool retrying = false;
    PatchDef def = toPatchDef(doc_);
    PatchCompileResult res = compilePatch(def);
    // Errors of morph nodes do not stop the patch. Those of the first pass are the ones typed (later passes use fallback texts).
    auto collectNodes = [&](const std::vector<NodeError>& errs, bool retry) {
        for (const NodeError& e : errs) {
            auto it = std::find_if(st.nodes.begin(), st.nodes.end(), [&](auto& p) { return p.node == e.node; });
            if (it == st.nodes.end()) {
                st.nodes.push_back({e.node, {}, false});
                it = st.nodes.end() - 1;
            } else if (retry) {
                continue;
            }
            it->errors.push_back(e.diag);
        }
    };
    collectNodes(res.nodeErrors, false);
    // A control formula with errors keeps the last good one (or none: then the host parameter drives the position).
    for (const NodeProblem& np : std::vector<NodeProblem>(st.nodes)) {
        if (np.node >= kNumMorphs || std::none_of(np.errors.begin(), np.errors.end(), [](auto& e) { return e.id == ErrorId::MorphControlInvalid; })) continue;
        def.morphs[static_cast<size_t>(np.node)].control = lastGoodControl_[static_cast<size_t>(np.node)];
        for (NodeProblem& q : st.nodes)
            if (q.node == np.node) q.usingFallback = true;
    }
    if (!st.nodes.empty()) {
        res = compilePatch(def);
        collectNodes(res.nodeErrors, true);
    }
    // Collects the errors into `st` and returns the indices of the slots that have some. In a retry, slots that
    // are already reported keep their first (typed-text) errors.
    auto collect = [&](const std::vector<SlotError>& errs) {
        std::vector<size_t> bad;
        for (const SlotError& e : errs) {
            if (e.slot < 0 || e.slot >= static_cast<int>(doc_.slots.size())) {
                if (std::none_of(st.patch.begin(), st.patch.end(), [&](auto& d) { return d.code == e.diag.code; })) st.patch.push_back(e.diag);
                continue;
            }
            const size_t i = static_cast<size_t>(e.slot);
            if (std::find(bad.begin(), bad.end(), i) == bad.end()) bad.push_back(i);
            const SlotDoc& sd = doc_.slots[i];
            auto it = std::find_if(st.slots.begin(), st.slots.end(), [&](auto& p) { return p.slot == sd.id; });
            if (it == st.slots.end()) {
                st.slots.push_back({sd.id, {}, false});
                it = st.slots.end() - 1;
            } else if (retrying) {
                continue;
            }
            it->errors.push_back(toTyped(doc_, sd, e.diag));
        }
        return bad;
    };
    std::vector<size_t> bad = res.patch ? std::vector<size_t>{} : collect(res.errors);
    // Slots without errors compile as typed: remember them, the next typo falls back to this.
    for (size_t i = 0; i < doc_.slots.size(); ++i)
        if (std::find(bad.begin(), bad.end(), i) == bad.end()) lastGood_[doc_.slots[i].id] = def.slots[i].formula;
    for (size_t i = 0; i < doc_.morphs.size(); ++i)
        if (std::none_of(st.nodes.begin(), st.nodes.end(), [&](auto& q) { return q.node == static_cast<int>(i) && q.usingFallback; })) lastGoodControl_[i] = doc_.morphs[i].control;
    // Replace the broken formulas (last good one, else "0") and try again. A second round covers a last-good
    // formula that no longer fits (e.g. after a slot move).
    for (int round = 0; round < 2 && !res.patch && !bad.empty(); ++round) {
        retrying = true;
        for (size_t i : bad) {
            const auto g = lastGood_.find(doc_.slots[i].id);
            def.slots[i].formula = round == 0 && g != lastGood_.end() ? g->second : "0";
        }
        res = compilePatch(def);
        bad = res.patch ? std::vector<size_t>{} : collect(res.errors);
    }
    if (res.patch) {
        for (SlotProblem& p : st.slots) p.usingFallback = true;
        st.published = true;
        for (const SlotError& w : res.warnings)
            st.warnings.push_back({doc_.slots[static_cast<size_t>(w.slot)].id, {toTyped(doc_, doc_.slots[static_cast<size_t>(w.slot)], w.diag)}, false});
        for (size_t i = 0; i < def.slots.size(); ++i)
            if (def.slots[i].role == Role::Amp && ampCannotFall(def.slots[i].formula)) {
                st.ampNoRelease = true;
                st.ampNote = makeDiagnostic(ErrorId::AmpNoRelease, 0, 1);
            }
        updateCost(st, res.patch->costPerVoice);
        const uint32_t bypassMask = res.patch->bypassMask;
        if (wholePending_) {
            // Settings and values first: the Synth reads them after it took the patch, so held keys restart with all of it.
            if (synth_) {
                applyEngineSettings(doc_, *synth_);
                synth_->markEffectsPatchSwap();  // effects the new patch turns off ring out
                applyParams(doc_, *synth_);
                synth_->setSlotBypass(bypassMask);
                handedOver = true;
            }
            if (exchange_) exchange_->publish(std::move(res.patch), true);
            wholePending_ = false;
        } else {
            if (exchange_) exchange_->publish(std::move(res.patch));
            if (synth_) synth_->setSlotBypass(bypassMask);  // directly too: a held note keeps its old patch, but hears the switch
        }
    }
    for (const ConstBinding& b : doc_.bindings) {
        const int si = doc_.slotIndex(b.slot);
        if (si >= 0 && b.ordinal >= static_cast<int>(scanFormula(doc_.slots[static_cast<size_t>(si)].formula).literals.size()))
            st.danglingBindings.push_back(b.id);
    }
    status_ = std::move(st);
    return handedOver;
}

void Session::commit(Cause cause, uint32_t mask, bool onlyMaster) {
    ++revision_;
    // Undo, redo, A/B or the dice's history between the steps of an AI make nothing the person's: while the sound holds
    // unreleased changes only their own edits (execute) and a load do.
    const bool own = !mcpMark_ && (cause == Cause::Load || !guarded());
    if (own && cause != Cause::Host) personSound_.reset();
    // The guard goes on before anything is published: the audio thread takes a new patch first and then reads the settings.
    // It ends after everything is published (below).
    const bool guardEnds = synthGuarded_ && !guarded();
    if (synth_ && guarded()) {
        synth_->setGuard(true);
        synthGuarded_ = true;
    }
    if (guardEnds) {  // a last good formula may be the AI's: it must not stand in
        lastGood_.clear();
        for (std::string& c : lastGoodControl_) c.clear();
    }
    if (cause != Cause::Host) {
        if (!onlyMaster) ++contentRevision_;
        held_.clear();  // a real change: the rejected state no longer stands in for the patch
    }
    // Fast path: with a Synth attached, knob and macro values (and names, ranges) go straight to its live block. The
    // patch is not recompiled; its own copy of the knobs is only a fallback for knobs nobody has set.
    const bool valuesOnly = mask == ChangeDice || (synth_ && (mask & ~(ChangeKnobs | ChangeMacros | ChangeMorphs | ChangeEffects)) == 0);  // (ChangeDice alone: locks and dice info, no sound)
    const bool layoutOnly = (mask & ~uint32_t{ChangeLayout}) == 0;  // a canvas position: nothing to compile, the sound cannot change
    // Only SetPatch and load() touch everything (also inside a batch, and as undo or redo): the patch as a whole was replaced.
    const bool whole = mask == ChangeAll;
    if (whole) {
        patchRevision_ = revision_;
        wholePending_ = true;
        // The formulas of the patch before must not stand in for a broken one of the new patch.
        lastGood_.clear();
        for (std::string& c : lastGoodControl_) c.clear();
    }
    bool handedOver = false;
    if (!valuesOnly && !layoutOnly) {
        const std::string before = signature(status_);
        handedOver = compileAndPublish();
        if (signature(status_) != before) mask |= ChangeStatus;
    }
    // An effect setting changes the voice cap (the effects take compute budget): update the status without recompiling.
    if (valuesOnly && (mask & (ChangeEffects | (doc_.fxMacroBindings.empty() ? 0u : static_cast<uint32_t>(ChangeMacros)))) && status_.published) {  // (a macro moves a bound effect control)
        const std::string before = signature(status_);
        updateCost(status_, status_.cost.costPerVoice);
        if (signature(status_) != before) mask |= ChangeStatus;
    }
    if (synth_ && !handedOver && (mask & (ChangeSettings | ChangeEffects))) {
        applyEngineSettings(doc_, *synth_);
        if (whole) synth_->markEffectsPatchSwap();  // nothing could be published, the effect settings are new all the same
    }
    if (synth_ && !handedOver && (mask & (ChangeKnobs | ChangeMacros | ChangeMorphs | ChangeNodes))) applyParams(doc_, *synth_);
    if (synth_ && guardEnds) {
        synth_->endGuard();
        synthGuarded_ = false;
    }
    const ChangeInfo info{revision_, cause, mask};
    notifying_ = true;
    const std::vector<Listener*> copy = listeners_;
    for (Listener* l : copy)
        if (std::find(listeners_.begin(), listeners_.end(), l) != listeners_.end()) l->documentChanged(info);
    notifying_ = false;
}

// One call of execute() is one undo step, also when it needed two commands (the second one brings block copies).
namespace {
// Flags what differs between the two. The level settings do not count: the guard holds them itself.
void addAiParts(AiParts& parts, const Document& before, const Document& after) {
    for (const SlotDoc& s : after.slots) {
        const int i = before.slotIndex(s.id);
        if (i < 0 || !(before.slots[static_cast<size_t>(i)] == s)) parts.slots.insert(s.id);
    }
    for (size_t k = 0; k < after.knobs.size(); ++k)
        if (!(after.knobs[k] == before.knobs[k])) parts.knobs.set(k);
    for (size_t i = 0; i < after.macros.size(); ++i)
        if (!(after.macros[i] == before.macros[i])) parts.macros.set(i);
    for (size_t i = 0; i < after.settings.size(); ++i) {
        const auto which = static_cast<Setting>(i);
        if (which == Setting::MasterGainDb || which == Setting::Limiter || which == Setting::LimiterCeilingDb || which == Setting::PatchGainDb) continue;
        if (after.settings[i] != before.settings[i]) parts.settings.set(i);
    }
    for (size_t i = 0; i < after.morphs.size(); ++i) {
        if (!(after.morphs[i] == before.morphs[i])) parts.morphs.set(i);
        if (!(after.morphs[i].pos == before.morphs[i].pos)) parts.morphPos.set(i);
    }
    parts.xy = parts.xy || !(after.xy == before.xy);
    parts.xyPos = parts.xyPos || !(after.xy.x == before.xy.x && after.xy.y == before.xy.y);
    parts.fx = parts.fx || !(after.fxMacroBindings == before.fxMacroBindings);
    parts.resonance = parts.resonance || !(after.resonanceMacro == before.resonanceMacro);
    const auto written = [](auto& out, const auto& was, const auto& is) {
        for (const auto& b : is)
            if (std::find(was.begin(), was.end(), b) == was.end() && std::find(out.begin(), out.end(), b) == out.end()) out.push_back(b);
    };
    written(parts.macroBindings, before.macroBindings, after.macroBindings);
    written(parts.bindings, before.bindings, after.bindings);
}
}  // namespace

void Session::record(const std::vector<const CommandResult*>& results, const std::shared_ptr<const AiChange>& aiBefore) {
    if (gestureDepth_ == 0) {
        redo_.clear();
        Entry e;
        e.mcp = mcpMark_;
        e.aiBefore = aiBefore;
        e.aiAfter = doc_.ai;
        for (const CommandResult* r : results) {
            e.forward.push_back(r->resolved);
            e.keys.push_back(coalesceKey(r->resolved));
            e.inverse.insert(e.inverse.begin(), r->inverse);
        }
        undo_.push_back(std::move(e));
        trim();
        return;
    }
    if (!open_) {
        open_ = Entry{};  // not emplace(): clang rejects it for a nested type with member initializers
        open_->aiBefore = aiBefore;
        redo_.clear();
    }
    Entry& e = *open_;
    e.aiAfter = doc_.ai;
    for (const CommandResult* r : results) {
        const uint64_t key = coalesceKey(r->resolved);
        // Same knob/setting/formula again: one edit. Only looks back to the last command that is not mergeable,
        // because only mergeable ones are known to commute.
        bool merged = false;
        for (size_t i = e.keys.size(); key != 0 && i-- > 0 && e.keys[i] != 0;)
            if (e.keys[i] == key) {
                e.forward[i] = r->resolved;  // keep the older inverse
                merged = true;
                break;
            }
        if (merged) continue;
        e.forward.push_back(r->resolved);
        e.keys.push_back(key);
        e.inverse.insert(e.inverse.begin(), r->inverse);
    }
}

void Session::trim() {
    const auto mine = [](const Entry& e) { return !e.mcp; };
    size_t own = static_cast<size_t>(std::count_if(undo_.begin(), undo_.end(), mine));
    while (own > maxHistory_) {  // the oldest steps go, the person's and whatever of MCP is older than them
        own -= mine(undo_.front()) ? 1 : 0;
        undo_.pop_front();
    }
    const size_t room = std::max<size_t>(1, maxHistory_ / 4);
    while (undo_.size() - own > room) {
        if (undo_.front().mcp) {
            undo_.pop_front();  // nothing of the person is older: dropping it loses nothing of theirs
            continue;
        }
        size_t i = 1;
        while (i + 1 < undo_.size() && !(undo_[i].mcp && undo_[i + 1].mcp)) ++i;
        // No two neighbours: MCP's steps then alternate with the person's, so there are at most one more of them than of
        // the person's. They are never merged into one of the person's: undoing that one would take theirs with it.
        if (i + 1 >= undo_.size()) break;
        Entry newer = std::move(undo_[i + 1]);
        undo_.erase(undo_.begin() + static_cast<std::ptrdiff_t>(i + 1));
        join(undo_[i], std::move(newer), i);
    }
}

// One step that does what `older` and then `newer` did. A long one is replaced by the two whole patches around it, so
// that any number of changes stays small.
void Session::join(Entry& older, Entry&& newer, size_t olderIndex) {
    older.forward.insert(older.forward.end(), std::make_move_iterator(newer.forward.begin()), std::make_move_iterator(newer.forward.end()));
    older.keys.insert(older.keys.end(), newer.keys.begin(), newer.keys.end());
    older.inverse.insert(older.inverse.begin(), std::make_move_iterator(newer.inverse.begin()), std::make_move_iterator(newer.inverse.end()));
    for (auto& m : newer.moved) older.moved.push_back(std::move(m));
    older.aiAfter = newer.aiAfter;
    if (older.forward.size() <= kJoinedCommands) return;
    Document d = doc_;  // back to the patch after this step, then before it
    for (size_t i = undo_.size(); i-- > olderIndex + 1;)
        for (const Command& cmd : undo_[i].inverse)
            if (!applyCommand(d, cmd, false).ok) return;
    Document after = d;
    after.ai = older.aiAfter;
    for (const Command& cmd : older.inverse)
        if (!applyCommand(d, cmd, false).ok) return;
    d.ai = older.aiBefore;
    older.forward = {makeSetPatch(after)};
    older.inverse = {makeSetPatch(std::move(d))};
    older.keys = {0};
}

void Session::beginGesture() {
    if (!notifying_) ++gestureDepth_;
}
void Session::endGesture() {
    if (notifying_ || gestureDepth_ == 0) return;
    if (--gestureDepth_ == 0) closeGesture();
}
void Session::closeGesture() {
    gestureDepth_ = 0;
    if (open_) {
        undo_.push_back(std::move(*open_));
        open_.reset();
        trim();
    }
}

namespace {
// What of a document can be heard: without names, the canvas, what the dice note down, and the person's master and limiter.
Document soundOf(Document d) {
    d.name.clear();
    d.meta = {};
    d.canvas.clear();
    d.dice = {};
    d.locks = {};
    d.source.reset();
    d.ai.reset();
    for (SlotDoc& s : d.slots) s.name.clear();
    for (ParamDoc& p : d.knobs) p.name.clear();
    for (ParamDoc& p : d.macros) p.name.clear();
    for (const Setting s : {Setting::MasterGainDb, Setting::Limiter, Setting::LimiterCeilingDb}) d.settings[static_cast<size_t>(s)] = 0.0;
    return d;
}
constexpr size_t kKeptSounds = 64;
}  // namespace

void Session::dropMarkIfKept(Document& d) const {
    if (d.ai && std::find(kept_.begin(), kept_.end(), soundOf(d)) != kept_.end()) d.ai = nullptr;
}

void Session::keepOwnSound(const Document& next) {
    if (mcpMark_ || personSound_ || guarded() || next.ai == nullptr) return;
    personSound_ = std::make_shared<const Document>(doc_);
}

namespace {
bool movesMaster(const Command& c) {
    const SetSetting* s = std::get_if<SetSetting>(&c.v);
    return s != nullptr && s->setting == Setting::MasterGainDb;
}
}  // namespace

CommandResult Session::execute(const Command& cmd) {
    if (notifying_) return busy();
    Document next = doc_;
    CommandResult r = applyCommand(next, cmd);
    if (!r.ok || !r.changed) return r;
    std::vector<const CommandResult*> done = {&r};
    uint32_t mask = changeMask(r.resolved);
    CommandResult copies;
    // A typed block call brings its copy. Not for SetPatch: a whole patch brings its own, like a file.
    if (blocks_ && !std::holds_alternative<SetPatch>(cmd.v)) {
        const BlockCompletion c = completeBlockCopies(doc_, next, *blocks_);
        if (!c.errors.empty()) {
            CommandResult no;
            no.ok = false;
            no.errors = c.errors;
            return no;
        }
        if (c.command) {
            copies = applyCommand(next, *c.command);
            if (!copies.ok) return copies;
            done.push_back(&copies);
            mask |= changeMask(copies.resolved);
        }
    }
    const std::shared_ptr<const AiChange> aiBefore = doc_.ai;
    if (mcpMark_ && (mask & ~kSilentChanges)) markAi(next);
    // A level the person sets in a sound that carries a mark goes into the mark (a whole patch brings its own).
    if (!mcpMark_ && next.ai && mask != ChangeAll && next.setting(Setting::PatchGainDb) != doc_.setting(Setting::PatchGainDb))
        next.ai = std::make_shared<const AiChange>(AiChange{next.setting(Setting::PatchGainDb), next.ai->parts});
    keepOwnSound(next);
    doc_ = std::move(next);
    if (!mcpMark_) {  // the person's own hand: what they edit is theirs (a whole patch only if nothing of an AI comes with it)
        if (mask != ChangeAll && (mask & ~kSilentChanges)) personSound_.reset();
    }
    record(done, aiBefore);
    // Only now: the history keeps the mark, so that a redo on other values does not lose it. Not in the middle of a drag.
    if (!mcpMark_ && gestureDepth_ == 0) dropMarkIfKept(doc_);
    commit(Cause::Command, mask, done.size() == 1 && movesMaster(r.resolved));
    return r;
}

CommandResult Session::executeFromHost(const Command& cmd) {
    if (notifying_) return busy();
    const SetSlotOption* so = std::get_if<SetSlotOption>(&cmd.v);  // the "Slot n on" parameters
    if (!std::holds_alternative<SetParam>(cmd.v) && !std::holds_alternative<SetSetting>(cmd.v) && !(so && so->option == SlotOption::Bypass)) {
        CommandResult r;
        r.ok = false;
        r.errors.push_back(makeDiagnostic(ErrorId::CmdBadDocument, 0, 1));
        return r;
    }
    CommandResult r = applyCommand(doc_, cmd);
    if (r.ok && r.changed && doc_.source && doc_.source->original) {
        // Automation does not mark the preset as changed: the same move goes into the copy that the mark compares with.
        const PatchSource& s = *doc_.source;
        Document moved = s.automated ? *s.automated : *s.original;
        Command same = cmd;
        if (auto* option = std::get_if<SetSlotOption>(&same.v)) {  // by position: ids differ between patches
            const int i = doc_.slotIndex(option->slot);
            option->slot = i >= 0 && i < static_cast<int>(moved.slots.size()) ? moved.slots[static_cast<size_t>(i)].id : 0;
        }
        if (applyCommand(moved, same).ok) {
            auto next = std::make_shared<PatchSource>(s);
            next->automated = std::make_shared<const Document>(std::move(moved));
            doc_.source = std::move(next);
        }
    }
    if (r.ok && r.changed) {
        const uint64_t key = coalesceKey(r.resolved);
        for (Entry& e : undo_) {
            if (!e.mcp) continue;
            const auto it = std::find_if(e.moved.begin(), e.moved.end(), [key](const auto& m) { return key != 0 && m.first == key; });
            if (it != e.moved.end())
                it->second = r.resolved;
            else
                e.moved.emplace_back(key, r.resolved);
        }
        commit(Cause::Host, changeMask(r.resolved));
    }
    return r;
}

// Applies a whole history entry atomically. These restore states that were valid, so a failure here means a bug;
// then the history is dropped rather than left inconsistent.
CommandResult Session::step(std::deque<Entry>& from, std::deque<Entry>& to, bool undoing, std::span<const Setting> keep) {
    CommandResult r;
    if (notifying_) return busy();
    closeGesture();
    if (from.empty()) {
        r.ok = false;
        return r;
    }
    Entry e = std::move(from.back());
    from.pop_back();
    Document tmp = doc_;
    uint32_t mask = 0;
    const std::vector<Command>& steps = undoing ? e.inverse : e.forward;
    const bool onlyMaster = std::all_of(steps.begin(), steps.end(), movesMaster);
    for (const Command& c : steps) {
        CommandResult x = applyCommand(tmp, c, false);
        if (!x.ok) {
            undo_.clear();
            redo_.clear();
            r.ok = false;
            r.errors = std::move(x.errors);
            return r;
        }
        mask |= changeMask(c);
    }
    for (const Setting s : keep) tmp.settings[static_cast<size_t>(s)] = doc_.setting(s);
    // A step of MCP never moved the person's volume or limiter; where it holds whole patches (a load, joined steps) they
    // are those of then, maybe louder.
    if (e.mcp)
        for (const Setting s : {Setting::MasterGainDb, Setting::Limiter, Setting::LimiterCeilingDb})
            tmp.settings[static_cast<size_t>(s)] = doc_.setting(s);
    // The entry says what the mark was around this step. Where the state is marked otherwise than the entry expects (values
    // the host moved, or a release in between, so the step runs on another sound than it was recorded on), the mark stays.
    const std::shared_ptr<const AiChange>& expected = undoing ? e.aiAfter : e.aiBefore;
    tmp.ai = !doc_.ai || doc_.ai == expected ? (undoing ? e.aiBefore : e.aiAfter) : doc_.ai;
    if (!mcpMark_) dropMarkIfKept(tmp);
    r.changed = !(tmp == doc_) || !sameSource(tmp.source, doc_.source) || tmp.ai != doc_.ai;
    keepOwnSound(tmp);
    doc_ = std::move(tmp);
    to.push_back(std::move(e));
    if (r.changed) commit(undoing ? Cause::Undo : Cause::Redo, mask, onlyMaster);
    return r;
}

CommandResult Session::undo(std::span<const Setting> keep) { return step(undo_, redo_, true, keep); }
CommandResult Session::redo() { return step(redo_, undo_, false); }

std::optional<Document> Session::undoResult(std::span<const Setting> keep) const {
    if (open_ || undo_.empty()) return std::nullopt;
    Document tmp = doc_;
    for (const Command& cmd : undo_.back().inverse)
        if (!applyCommand(tmp, cmd, false).ok) return std::nullopt;
    for (const Setting s : keep) tmp.settings[static_cast<size_t>(s)] = doc_.setting(s);
    return tmp;
}

bool Session::undoOverwritesHostValue(std::span<const Setting> keep) const {
    const std::optional<Document> back = undoResult(keep);
    if (!back) return false;
    // A host value survives the undo if moving it there again changes nothing.
    for (const auto& [key, cmd] : undo_.back().moved) {
        Document again = *back;
        const CommandResult r = applyCommand(again, cmd, false);
        if (r.ok && r.changed) return true;
    }
    return false;
}

CommandResult Session::load(Document d) {
    if (notifying_) return busy();
    CommandResult r;
    if (auto errs = validateDocument(d); !errs.empty()) {
        r.ok = false;
        r.errors = std::move(errs);
        return r;
    }
    closeGesture();
    for (const SlotDoc& s : d.slots) d.nextSlotId = std::max(d.nextSlotId, s.id + 1);
    for (const ConstBinding& b : d.bindings) d.nextConstId = std::max(d.nextConstId, b.id + 1);
    d.nextSlotId = std::max(d.nextSlotId, doc_.nextSlotId);
    d.nextConstId = std::max(d.nextConstId, doc_.nextConstId);
    if (!d.source) {
        auto source = std::make_shared<PatchSource>();
        source->original = std::make_shared<const Document>(d);
        d.source = std::move(source);
    }
    if (mcpMark_) markAi(d);
    doc_ = std::move(d);
    undo_.clear();
    redo_.clear();
    r.changed = true;
    commit(Cause::Load, ChangeAll);
    return r;
}

void Session::markAi(Document& d) const {
    auto change = std::make_shared<AiChange>();
    change->personGain = personPatchGain();
    if (guarded()) change->parts = doc_.ai->parts;
    addAiParts(change->parts, doc_, d);
    d.ai = std::move(change);
    if (d.source && d.source != doc_.source && d.source->original) {
        Document original = *d.source->original;
        original.ai = d.ai;
        auto source = std::make_shared<PatchSource>(*d.source);
        source->original = std::make_shared<const Document>(std::move(original));
        d.source = std::move(source);
    }
}

void Session::release() {
    if (notifying_ || !guarded()) return;
    closeGesture();
    kept_.push_back(soundOf(doc_));
    if (kept_.size() > kKeptSounds) kept_.pop_front();
    doc_.ai = nullptr;
    ++releases_;
    personSound_.reset();
    synthGuarded_ = false;
    if (synth_) synth_->setGuard(false);
    const ChangeInfo info{revision_, Cause::Host, ChangeStatus};  // no new revision: nothing of the patch changed
    notifying_ = true;
    const std::vector<Listener*> copy = listeners_;
    for (Listener* l : copy) l->documentChanged(info);
    notifying_ = false;
}

std::shared_ptr<const AiChange> Session::aiAfterThrow(const Document& next) const {
    if (!guarded()) return nullptr;
    const Document& now = doc_;
    const AiParts& ai = doc_.ai->parts;
    const DiceLockSet locks = effectiveDiceLocks(now);
    AiParts left;
    for (const SlotId id : locks.slots)
        if (ai.slots.count(id) != 0) left.slots.insert(id);
    for (size_t k = 0; k < locks.knobs.size(); ++k) left.knobs[k] = locks.knobs[k] && ai.knobs[k];
    for (size_t i = 0; i < locks.morphs.size(); ++i) left.morphs[i] = locks.morphs[i] && ai.morphs[i];
    left.xy = locks.xy && ai.xy;
    // What any throw takes over: the AI wrote it, and it is still the same.
    for (size_t i = 0; i < now.settings.size(); ++i) left.settings[i] = ai.settings[i] && next.settings[i] == now.settings[i];
    for (size_t i = 0; i < now.macros.size(); ++i) left.macros[i] = ai.macros[i] && next.macros[i] == now.macros[i];
    for (size_t i = 0; i < now.morphs.size(); ++i) left.morphPos[i] = ai.morphPos[i] && next.morphs[i].pos == now.morphs[i].pos;
    left.xyPos = ai.xyPos && next.xy.x == now.xy.x && next.xy.y == now.xy.y;
    left.fx = ai.fx && !now.fxMacroBindings.empty() && next.fxMacroBindings == now.fxMacroBindings;
    left.resonance = ai.resonance && now.resonanceMacro.macro >= 0 && next.resonanceMacro == now.resonanceMacro;
    const auto stays = [](const auto& wrote, const auto& is, const auto& thrown, auto& out) {
        for (const auto& b : wrote)
            if (std::find(is.begin(), is.end(), b) != is.end() && std::find(thrown.begin(), thrown.end(), b) != thrown.end()) out.push_back(b);
    };
    stays(ai.macroBindings, now.macroBindings, next.macroBindings, left.macroBindings);
    stays(ai.bindings, now.bindings, next.bindings, left.bindings);
    if (left.macroBindings.empty() && left.bindings.empty() && left.slots.empty() && left.knobs.none() && left.macros.none() && left.settings.none() && left.morphs.none() &&
        left.morphPos.none() && !left.xy && !left.xyPos && !left.fx && !left.resonance)
        return nullptr;
    return std::make_shared<const AiChange>(
        AiChange{left.settings[static_cast<size_t>(Setting::PatchGainDb)] ? personPatchGain() : next.setting(Setting::PatchGainDb), std::move(left)});
}

std::string Session::saveState() const {
    return held_.empty() ? stateBytes(doc_, guarded()) : held_;
}

std::string Session::stateBytes(const Document& d, bool guarded) {
    std::string out = serializePatch(d);
    const size_t brace = out.rfind('}');
    if (!guarded || brace == std::string::npos) return out;
    out.erase(brace);
    while (!out.empty() && (out.back() == '\n' || out.back() == ' ')) out.pop_back();
    return out + std::string(kGuardField);
}

CommandResult Session::loadFromBytes(std::string_view bytes, std::vector<Diagnostic>* warnings) { return loadBytes(bytes, warnings, false); }
CommandResult Session::loadState(std::string_view bytes, std::vector<Diagnostic>* warnings) { return loadBytes(bytes, warnings, true); }

CommandResult Session::loadBytes(std::string_view bytes, std::vector<Diagnostic>* warnings, bool state) {
    if (notifying_) return busy();
    std::string plain;
    bool guard = false;
    if (state && bytes.size() > kGuardField.size() && bytes.substr(bytes.size() - kGuardField.size()) == kGuardField) {
        guard = true;
        plain.assign(bytes.substr(0, bytes.size() - kGuardField.size()));
        plain += "\n}\n";
    }
    ParseResult p = parsePatch(guard ? std::string_view(plain) : bytes);
    if (warnings) *warnings = std::move(p.warnings);
    if (!p.ok) {
        CommandResult r;
        r.ok = false;
        r.errors = std::move(p.errors);
        if (!bytes.empty()) held_.assign(bytes);
        return r;
    }
    if (guard) {
        auto change = std::make_shared<AiChange>();  // which parts were the AI's is not part of a state: all but init's
        change->personGain = p.doc.setting(Setting::PatchGainDb);
        addAiParts(change->parts, initDocument(), p.doc);
        p.doc.ai = std::move(change);
    }
    auto source = std::make_shared<PatchSource>();
    source->original = std::make_shared<const Document>(p.doc);
    source->byName = true;  // a project or file state: which preset it is, is found by its name (V10)
    p.doc.source = std::move(source);
    return load(std::move(p.doc));
}

void Session::setSource(std::shared_ptr<const PatchSource> source, const Document* saved) {
    if (notifying_) return;
    doc_.source = std::move(source);
    if (saved && !(doc_.name == saved->name && doc_.meta == saved->meta)) {
        doc_.name = saved->name;
        doc_.meta = saved->meta;
        ++revision_;
        ++contentRevision_;
    }
    const ChangeInfo info{revision_, Cause::Host, ChangeName};
    const std::vector<Listener*> copy = listeners_;
    notifying_ = true;
    for (Listener* l : copy) l->documentChanged(info);
    notifying_ = false;
}

}  // namespace sqn
