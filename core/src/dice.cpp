// The dice core: random numbers, seed text, locks, checks 1 and 2 and the attempt loop. Spec (authoritative, German):
// docs/SPEC-wuerfel-v0.1.md. "Neu wuerfeln" is dice_new.cpp, "Mutieren" dice_mutate.cpp, the recipes dice_recipes.cpp.
#include "sqn/dice.h"

#include <algorithm>
#include <random>

#include "dice_internal.h"
#include "sqn/cost.h"
#include "sqn/session.h"  // ampCannotFall

namespace sqn {

// ---------------------------------------------------------------- random numbers

uint64_t DiceRandom::mix64(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

DiceRandom::DiceRandom(uint64_t seed, int diceVersion, DiceType type, DiceMode mode, int attempt) {
    const uint64_t tag = (static_cast<uint64_t>(static_cast<uint32_t>(diceVersion)) << 32) | (static_cast<uint64_t>(type) << 24) |
                         (static_cast<uint64_t>(mode) << 16) | static_cast<uint64_t>(static_cast<uint32_t>(attempt));
    key_ = mix64(mix64(seed) ^ mix64(tag + kGamma));
}

int DiceRandom::value(uint32_t id, int lo, int hi, int strength) const {
    const int mid = (lo + hi) / 2, half = (hi - lo) / 2;
    const int w = half * (40 + 60 * strength / 100) / 100;
    return mid - w + static_cast<int>(pick(id, static_cast<uint32_t>(2 * w + 1)));
}

// ---------------------------------------------------------------- seed text

namespace {

constexpr char kBase32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // Crockford
constexpr int kSeedChars = 8;
char upper(char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; }

// The word of a type in a full code ("BASS1-..."): the file key in capitals.
std::string typeCode(DiceType t) {
    std::string s = diceTypeKey(t);
    for (char& c : s) c = upper(c);
    return s;
}

// Blanks and hyphens removed, upper case.
std::string squeeze(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c == '-' || c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (out.size() > 64) break;
        out += upper(c);
    }
    return out;
}

}  // namespace

uint64_t diceNewSeed() {
    std::random_device rd;
    const uint64_t a = rd(), b = rd();
    return ((a << 32) ^ b) & kDiceSeedMask;
}

std::string formatDiceSeed(uint64_t seed) {
    std::string out;
    for (int i = kSeedChars - 1; i >= 0; --i) {
        out += kBase32[(seed >> (5 * i)) & 31u];
        if (i == kSeedChars / 2) out += '-';
    }
    return out;
}

std::optional<uint64_t> parseDiceSeed(std::string_view text) {
    const std::string s = squeeze(text);
    if (s.size() != kSeedChars) return std::nullopt;
    uint64_t seed = 0;
    for (char c : s) {
        if (c == 'I' || c == 'L') c = '1';
        else if (c == 'O') c = '0';
        int v = -1;
        for (int i = 0; i < 32; ++i)
            if (kBase32[i] == c) v = i;
        if (v < 0) return std::nullopt;
        seed = (seed << 5) | static_cast<uint64_t>(v);
    }
    return seed;
}

std::string formatDiceCode(DiceType type, int strength, uint64_t seed) {
    std::string s = std::to_string(std::clamp(strength, 0, 100));
    s.insert(0, 3 - s.size(), '0');
    return typeCode(type) + std::to_string(diceVersionOf(type)) + "-" + s + "-" + formatDiceSeed(seed);
}

DiceSeedInput parseDiceInput(std::string_view text) {
    DiceSeedInput out;
    auto bad = [&] {
        out = {};
        out.error = dice::diceError(ErrorId::DiceBadSeed);
        return out;
    };
    const std::string s = squeeze(text);
    for (const DiceType type : kDiceTypes) {
        const std::string word = typeCode(type);
        if (s.compare(0, word.size(), word) != 0 || s.size() == kSeedChars) continue;
        // <type><version><3 digits strength><8 seed characters>; the version has one to four digits.
        const size_t tail = 3 + kSeedChars;
        if (s.size() < word.size() + 1 + tail || s.size() > word.size() + 4 + tail) return bad();
        const std::string version = s.substr(word.size(), s.size() - word.size() - tail);
        const std::string strength = s.substr(s.size() - tail, 3);
        auto digits = [](const std::string& d) { return std::all_of(d.begin(), d.end(), [](char c) { return c >= '0' && c <= '9'; }); };
        const std::optional<uint64_t> seed = parseDiceSeed(std::string_view(s).substr(s.size() - kSeedChars));
        if (!digits(version) || !digits(strength) || !seed || std::stoi(strength) > 100) return bad();
        out.ok = true;
        out.seed = *seed;
        out.type = type;
        out.strength = std::stoi(strength);
        if (std::stoi(version) != diceVersionOf(type)) out.note = dice::diceError(ErrorId::DiceOtherVersion, {version});
        return out;
    }
    const std::optional<uint64_t> seed = parseDiceSeed(s);
    if (!seed) return bad();
    out.ok = true;
    out.seed = *seed;
    return out;
}

// ---------------------------------------------------------------- locks

namespace dice {

void addReads(std::string_view f, Reads& out) {
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    auto start = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
    for (size_t i = 0; i < f.size();) {
        if (digit(f[i]) || f[i] == '.') {  // a number with its exponent is no name
            while (i < f.size() && (digit(f[i]) || f[i] == '.')) ++i;
            if (i + 1 < f.size() && (f[i] == 'e' || f[i] == 'E') && (digit(f[i + 1]) || f[i + 1] == '+' || f[i + 1] == '-'))
                for (i += 2; i < f.size() && digit(f[i]);) ++i;
            continue;
        }
        if (!start(f[i])) {
            ++i;
            continue;
        }
        const size_t b = i;
        while (i < f.size() && (start(f[i]) || digit(f[i]))) ++i;
        const std::string_view name = f.substr(b, i - b);
        // "<prefix><number 1..max>" -> the index, else -1.
        auto numbered = [&](std::string_view prefix, int max) {
            if (name.size() <= prefix.size() || name.size() > prefix.size() + 2 || name.substr(0, prefix.size()) != prefix || name[prefix.size()] == '0') return -1;
            int v = 0;
            for (size_t k = prefix.size(); k < name.size(); ++k) {
                if (!digit(name[k])) return -1;
                v = v * 10 + (name[k] - '0');
            }
            return v >= 1 && v <= max ? v - 1 : -1;
        };
        if (name == "xy") out.xy = true;
        else if (const int s = numbered("s", kNumSlots); s >= 0) out.slots[static_cast<size_t>(s)] = true;
        else if (const int n = numbered("morph", kNumMorphs); n >= 0) out.morphs[static_cast<size_t>(n)] = true;
        else if (const int k = numbered("k", kNumKnobs); k >= 0) out.knobs[static_cast<size_t>(k)] = true;
        else if (const int m = numbered("m", kNumMacros); m >= 0) out.macros[static_cast<size_t>(m)] = true;
    }
}

double unisonForPolyphony(int unison, double polyphony) {
    while (unison > 1 && unison * 4 > static_cast<int>(polyphony)) --unison;
    return unison;
}

void stampDiceInfo(Document& d, const DiceInfo& before, DiceType type, const DiceRequest& q) {
    DiceInfo info = before.present ? before : DiceInfo{};
    info.present = true;
    info.version = diceVersionOf(type);
    info.type = type;
    info.seed = q.seed & kDiceSeedMask;
    info.mode = q.mode;
    (q.mode == DiceMode::New ? info.strengthNew : info.strengthMutate) = std::clamp(q.strength, 0, 100);
    d.dice = info;
}

}  // namespace dice

bool DiceLockSet::slot(uint32_t id) const { return std::find(slots.begin(), slots.end(), id) != slots.end(); }

DiceLockSet effectiveDiceLocks(const Document& d) {
    DiceLockSet out;
    std::vector<uint32_t> by(d.slots.size(), 0);  // per slot: the explicit lock that causes it, 0 = free
    auto explicitLock = [&](uint32_t id) { return std::binary_search(d.locks.slots.begin(), d.locks.slots.end(), id); };
    for (const SlotDoc& s : d.slots)
        if (explicitLock(s.id)) by[static_cast<size_t>(d.slotIndex(s.id))] = s.id;
    for (size_t root = 0; root < d.slots.size(); ++root) {
        if (!explicitLock(d.slots[root].id)) continue;
        const uint32_t cause = d.slots[root].id;
        std::vector<size_t> slots{root};
        std::vector<int> nodes;  // morph node index, -1 = the pad
        std::array<bool, kNumMorphs> seen{};
        bool seenPad = false;
        auto addSlot = [&](int i) {
            if (i < 0 || i >= static_cast<int>(d.slots.size()) || by[static_cast<size_t>(i)] != 0) return;
            by[static_cast<size_t>(i)] = cause;
            slots.push_back(static_cast<size_t>(i));
        };
        auto addMorph = [&](int i) {
            if (i < 0 || i >= kNumMorphs || seen[static_cast<size_t>(i)] || !d.morphs[static_cast<size_t>(i)].present) return;
            seen[static_cast<size_t>(i)] = true;
            out.morphs[static_cast<size_t>(i)] = true;
            nodes.push_back(i);
        };
        auto addPad = [&] {
            if (seenPad || !d.xy.corners) return;
            seenPad = out.xy = true;
            nodes.push_back(-1);
        };
        auto addInput = [&](const NodeInputDoc& in) {
            if (in.morph) addMorph(static_cast<int>(in.ref) - 1);
            else addSlot(d.slotIndex(in.ref));
        };
        auto addFormula = [&](std::string_view f) {
            dice::Reads r;
            dice::addReads(f, r);
            for (int i = 0; i < kNumSlots; ++i)
                if (r.slots[static_cast<size_t>(i)]) addSlot(i);
            for (int i = 0; i < kNumMorphs; ++i)
                if (r.morphs[static_cast<size_t>(i)]) addMorph(i);
            if (r.xy) addPad();
            for (size_t k = 0; k < r.knobs.size(); ++k) out.knobs[k] = out.knobs[k] || r.knobs[k];
            for (size_t m = 0; m < r.macros.size(); ++m) out.macrosRead[m] = out.macrosRead[m] || r.macros[m];
        };
        while (!slots.empty() || !nodes.empty()) {
            if (!slots.empty()) {
                const SlotDoc& s = d.slots[slots.back()];
                slots.pop_back();
                if (s.pitchSource != 0) addSlot(d.slotIndex(s.pitchSource));
                addFormula(effectiveFormula(d, s));
            } else {
                const int n = nodes.back();
                nodes.pop_back();
                if (n < 0) {
                    for (const NodeInputDoc& in : d.xy.corner) addInput(in);
                } else {
                    const MorphDoc& m = d.morphs[static_cast<size_t>(n)];
                    addInput(m.a);
                    addInput(m.b);
                    addFormula(m.control);
                }
            }
        }
    }
    for (size_t i = 0; i < d.slots.size(); ++i)
        if (by[i] != 0) {
            out.slots.push_back(d.slots[i].id);
            out.lockedBy.push_back(by[i]);
        }
    for (int k : d.locks.knobs)
        if (k >= 0 && k < kNumKnobs) out.knobs[static_cast<size_t>(k)] = true;
    return out;
}

// ---------------------------------------------------------------- a throw

DiceCandidate diceCandidate(const Document& start, const DiceRequest& request, int attempt) {
    DiceRequest q = request;
    q.seed &= kDiceSeedMask;
    q.strength = std::clamp(q.strength, 0, 100);
    // The version of the type counts for new throws only: the rules of "Mutieren" are still the ones of version 1.
    const DiceRandom rng(q.seed, q.mode == DiceMode::New ? diceVersionOf(q.type) : kDiceVersion, q.type, q.mode, attempt);
    DiceCandidate out;
    if (q.mode == DiceMode::New) dice::buildNew(start, q, rng, out);
    else dice::mutate(start, q, rng, out);
    // Block copies that no formula calls any more go, as in a file (undo brings them back with the old patch).
    std::vector<BlockCopy> used;
    for (const BlockCopy* b : usedBlocks(out.doc)) used.push_back(*b);
    out.doc.blocks = std::move(used);
    return out;
}

const char* diceRejectText(DiceReject r, Lang lang) {
    const bool de = lang == Lang::De;
    switch (r) {
        case DiceReject::None: return "";
        case DiceReject::Document: return de ? "Patch l\xC3\xA4sst sich nicht \xC3\xBC" "bersetzen" : "patch does not compile";
        case DiceReject::Cost: return de ? "zu viel Rechenzeit" : "too expensive to compute";
        case DiceReject::Outlier: return de ? "Ausrei\xC3\x9F" "er im Signal" : "outlier in the signal";
        case DiceReject::Silent: return de ? "still" : "silent";
        case DiceReject::Gap: return de ? "beginnt stumm" : "silent at the start";
        case DiceReject::TooLoud: return de ? "zu laut" : "too loud";
        case DiceReject::Noise: return de ? "nur Rauschen" : "noise only";
        case DiceReject::BassHigh: return de ? "Bass zu hoch" : "bass too high";
        case DiceReject::Tail: return de ? "klingt nicht aus" : "does not die away";
        case DiceReject::Level: return de ? "Pegel nicht erreichbar" : "level out of reach";
        case DiceReject::Cancelled: return de ? "abgebrochen" : "cancelled";
    }
    return "";
}

DiceReject diceCheckDocument(const Document& d) {
    if (!validateDocument(d).empty()) return DiceReject::Document;
    const PatchDef def = toPatchDef(d);
    const PatchCompileResult res = compilePatch(def);
    // A patch over the budget with one voice alone is not built: that is the cost rule, not a broken document.
    if (!res.patch) {
        for (const SlotError& e : res.errors)
            if (e.diag.id == ErrorId::PatchTooExpensive) return DiceReject::Cost;
        return DiceReject::Document;
    }
    if (!res.errors.empty() || !res.nodeErrors.empty()) return DiceReject::Document;
    for (const SlotDef& s : def.slots)
        if (s.role == Role::Amp && !s.bypass && ampCannotFall(s.formula)) return DiceReject::Document;
    FxValues fx{};
    for (int i = 0; i < kFxCount; ++i) fx[static_cast<size_t>(i)] = static_cast<float>(effectiveSetting(d, settingOf(static_cast<Fx>(i))));
    const int voices = cost::voicesAtRate(res.patch->costPerVoice, cost::kReferenceRate, cost::effectsNs(fx));
    const int needed = std::min(static_cast<int>(d.setting(Setting::Polyphony)), 4 * static_cast<int>(d.setting(Setting::Unison)));
    return voices < needed ? DiceReject::Cost : DiceReject::None;
}

DiceResult roll(const Document& start, const DiceRequest& request, const std::atomic<uint64_t>& newestJob, const DiceJudge& judge) {
    DiceResult res;
    const std::function<bool()> cancelled = [&] { return newestJob.load(std::memory_order_relaxed) != request.job; };
    auto abandon = [&] {
        res.cancelled = true;
        return res;
    };
    for (int attempt = 0; attempt < kDiceAttempts; ++attempt) {
        if (cancelled()) return abandon();
        DiceCandidate c = diceCandidate(start, request, attempt);
        ++res.attempts;
        if (!c.ok) {  // no room or nothing to change: the same for every attempt
            res.error = std::move(c.error);
            return res;
        }
        DiceReject why = diceCheckDocument(c.doc);
        if (why == DiceReject::None && judge) why = judge(c.doc, request, cancelled);
        if (cancelled() || why == DiceReject::Cancelled) return abandon();
        if (why == DiceReject::None) {
            res.ok = true;
            res.doc = std::move(c.doc);
            return res;
        }
        res.rejected.push_back(why);
    }
    // The most frequent reason, the earlier check on a tie.
    DiceReject worst = DiceReject::Document;
    long best = 0;
    for (int r = 1; r < static_cast<int>(DiceReject::Cancelled); ++r)
        if (const long n = std::count(res.rejected.begin(), res.rejected.end(), static_cast<DiceReject>(r)); n > best)
            best = n, worst = static_cast<DiceReject>(r);
    std::string reason = diceRejectText(worst, request.lang);
    if (worst == DiceReject::Tail) {  // a kept Amp of another type (a held pad in an effect): name the lock, another seed does not help
        const DiceLockSet locks = effectiveDiceLocks(start);
        for (size_t i = 0; i < start.slots.size(); ++i)
            if (start.slots[i].role == Role::Amp && !start.slots[i].bypass && locks.slot(start.slots[i].id)) {
                const std::string n = std::to_string(i + 1);
                reason += request.lang == Lang::De ? ", wohl wegen des gesperrten Amp in Slot " + n : ", probably because of the locked Amp in slot " + n;
                break;
            }
    }
    res.error = dice::diceError(ErrorId::DiceAllRejected, {reason});
    return res;
}

}  // namespace sqn
