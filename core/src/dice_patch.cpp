#include "dice_patch.h"

#include <algorithm>
#include <cstdint>

#include "sqn/dice.h"

namespace sqn {

namespace {

using json::Value;
using Type = Value::Type;

const char* const kTypeKeys[] = {"kick", "bass", "arp", "pad", "stab", "lead", "fx"};  // DiceType order

struct Reader {
    Diagnostic& error;
    std::vector<Diagnostic>& warnings;

    bool fail(ErrorId id, const std::string& path) {
        error = makeDiagnostic(id, 0, 1, {path.substr(0, 64)});
        return false;
    }
    bool need(const Value* v, Type t, const std::string& path) {
        if (!v) return fail(ErrorId::FMissingField, path);
        return v->type == t || fail(ErrorId::FWrongType, path);
    }
    bool integer(const Value* v, const std::string& path, int64_t lo, int64_t hi, int64_t& out) {
        if (!need(v, Type::Number, path)) return false;
        const double x = v->asDouble();
        if (!v->isInteger() || x < static_cast<double>(lo) || x > static_cast<double>(hi)) return fail(ErrorId::FBadValue, path);
        out = static_cast<int64_t>(x);
        return true;
    }
    void unknown(const Value& obj, const std::string& path, std::initializer_list<const char*> known) {
        for (const auto& m : obj.members)
            if (std::none_of(known.begin(), known.end(), [&](const char* k) { return m.first == k; }) && warnings.size() < 100)
                warnings.push_back(makeDiagnostic(ErrorId::FUnknownField, 0, 1, {(path + "." + m.first).substr(0, 64)}));
    }

    bool dice(const Value& v, DiceInfo& out) {
        if (!need(&v, Type::Object, "dice")) return false;
        int64_t n = 0;
        if (!integer(v.find("version"), "dice.version", 1, 1000000, n)) return false;  // a higher one is no error
        out.version = static_cast<int>(n);
        const Value* type = v.find("type");
        if (!need(type, Type::String, "dice.type")) return false;
        int t = -1;
        for (int i = 0; i < kDiceTypeCount; ++i)
            if (type->text == kTypeKeys[i]) t = i;
        if (t < 0) return fail(ErrorId::FBadValue, "dice.type");
        out.type = static_cast<DiceType>(t + 1);
        const Value* seed = v.find("seed");
        if (!need(seed, Type::String, "dice.seed")) return false;
        const std::optional<uint64_t> s = parseDiceSeed(seed->text);
        if (!s) return fail(ErrorId::FBadValue, "dice.seed");
        out.seed = *s;
        const Value* mode = v.find("mode");
        if (!need(mode, Type::String, "dice.mode")) return false;
        if (mode->text != "new" && mode->text != "mutate") return fail(ErrorId::FBadValue, "dice.mode");
        out.mode = mode->text == "new" ? DiceMode::New : DiceMode::Mutate;
        if (const Value* x = v.find("strengthNew")) {
            if (!integer(x, "dice.strengthNew", 0, 100, n)) return false;
            out.strengthNew = static_cast<int>(n);
        }
        if (const Value* x = v.find("strengthMutate")) {
            if (!integer(x, "dice.strengthMutate", 0, 100, n)) return false;
            out.strengthMutate = static_cast<int>(n);
        }
        unknown(v, "dice", {"version", "type", "seed", "mode", "strengthNew", "strengthMutate"});
        out.present = true;
        return true;
    }

    bool locks(const Value& v, DiceLocks& out) {
        if (!need(&v, Type::Object, "locks")) return false;
        if (const Value* a = v.find("slots")) {
            if (!need(a, Type::Array, "locks.slots")) return false;
            if (a->items.size() > static_cast<size_t>(kNumSlots)) return fail(ErrorId::FBadValue, "locks.slots");
            for (const Value& x : a->items) {
                int64_t n = 0;
                if (!integer(&x, "locks.slots", 1, 1000000000, n)) return false;
                out.slots.push_back(static_cast<uint32_t>(n));
            }
            std::sort(out.slots.begin(), out.slots.end());
            if (std::adjacent_find(out.slots.begin(), out.slots.end()) != out.slots.end()) return fail(ErrorId::FBadValue, "locks.slots");
        }
        if (const Value* a = v.find("knobs")) {
            if (!need(a, Type::Array, "locks.knobs")) return false;
            if (a->items.size() > static_cast<size_t>(kNumKnobs)) return fail(ErrorId::FBadValue, "locks.knobs");
            for (const Value& x : a->items) {
                if (!need(&x, Type::String, "locks.knobs")) return false;
                int k = -1;
                for (int i = 0; i < kNumKnobs; ++i)
                    if (x.text == "k" + std::to_string(i + 1)) k = i;
                if (k < 0) return fail(ErrorId::FBadValue, "locks.knobs");
                out.knobs.push_back(k);
            }
            std::sort(out.knobs.begin(), out.knobs.end());
            if (std::adjacent_find(out.knobs.begin(), out.knobs.end()) != out.knobs.end()) return fail(ErrorId::FBadValue, "locks.knobs");
        }
        unknown(v, "locks", {"slots", "knobs"});
        return true;
    }
};

}  // namespace

void writeDiceFields(std::string& o, const Document& d) {
    if (d.dice.present) {
        o += "  \"dice\": {\"version\": " + std::to_string(d.dice.version) + ", \"type\": \"" + kTypeKeys[static_cast<int>(d.dice.type) - 1] + "\", \"seed\": \"";
        std::string seed = formatDiceSeed(d.dice.seed);
        std::erase(seed, '-');
        o += seed + "\", \"mode\": \"" + (d.dice.mode == DiceMode::New ? "new" : "mutate") + "\", \"strengthNew\": " + std::to_string(d.dice.strengthNew) +
             ", \"strengthMutate\": " + std::to_string(d.dice.strengthMutate) + "},\n";
    }
    std::string slots, knobs;
    for (uint32_t id : d.locks.slots)
        if (d.slotIndex(id) >= 0) slots += (slots.empty() ? "" : ", ") + std::to_string(id);
    for (int k : d.locks.knobs) knobs += std::string(knobs.empty() ? "" : ", ") + "\"k" + std::to_string(k + 1) + "\"";
    if (slots.empty() && knobs.empty()) return;
    o += "  \"locks\": {";
    if (!slots.empty()) o += "\"slots\": [" + slots + "]";
    if (!knobs.empty()) o += std::string(slots.empty() ? "" : ", ") + "\"knobs\": [" + knobs + "]";
    o += "},\n";
}

bool readDiceFields(json::Value& root, Document& d, Diagnostic& error, std::vector<Diagnostic>& warnings) {
    Reader r{error, warnings};
    if (const Value* v = root.find("dice"); v && !r.dice(*v, d.dice)) return false;
    if (const Value* v = root.find("locks"); v && !r.locks(*v, d.locks)) return false;
    std::erase_if(root.members, [](const auto& m) { return m.first == "dice" || m.first == "locks"; });
    return true;
}

bool checkDiceLockSlots(const Document& d, Diagnostic& error) {
    for (uint32_t id : d.locks.slots)
        if (d.slotIndex(id) < 0) {
            error = makeDiagnostic(ErrorId::FBadValue, 0, 1, {"locks.slots"});
            return false;
        }
    return true;
}

}  // namespace sqn
