#include "sqn/sounds.h"

#include <algorithm>

#include "sqn/json.h"
#include "sqn/ui_logic.h"

namespace sqn {

namespace {

using json::Value;
using Type = Value::Type;

const char* const kSoundsJson =
#include "sounds_json.inc"
    ;

constexpr const char* kCategoryKeys[] = {"template", "chaos", "physics", "sequence", "rhythm", "fractal"};

int chars(const std::string& s) {
    return static_cast<int>(std::count_if(s.begin(), s.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

bool text(const Value* v, int maxChars, BlockText& t) {
    const Value* de = v ? v->find("de") : nullptr;
    const Value* en = v ? v->find("en") : nullptr;
    if (!de || !en || de->type != Type::String || en->type != Type::String) return false;
    t.de = de->text, t.en = en->text;
    return !t.de.empty() && !t.en.empty() && chars(t.de) <= maxChars && chars(t.en) <= maxChars;
}

}  // namespace

std::vector<Sound> parseSounds(std::string_view bytes, std::vector<std::string>* skipped) {
    std::vector<Sound> out;
    Value root;
    Diagnostic err;
    if (!json::parse(bytes, root, err)) return out;
    const Value* list = root.find("sounds");
    if (!list || list->type != Type::Array) return out;
    for (size_t i = 0; i < list->items.size(); ++i) {
        const Value& v = list->items[i];
        Sound s;
        const Value* id = v.find("id");
        const Value* category = v.find("category");
        int c = -1;
        if (category && category->type == Type::String)
            for (int k = 0; k < 6; ++k)
                if (category->text == kCategoryKeys[k]) c = k;
        const BuiltinTemplate* t = id && id->type == Type::String ? findTemplate(id->text) : nullptr;
        if (!t || c < 0 || !text(v.find("name"), kMaxBlockNameChars, s.name) || !text(v.find("tooltip"), kMaxSoundTooltipChars, s.tooltip)) {
            if (skipped) skipped->push_back(id && id->type == Type::String ? id->text : "#" + std::to_string(i));
            continue;
        }
        s.id = t->id;
        s.category = static_cast<BlockCategory>(c);
        s.doc = t->doc;
        for (const SlotDoc& slot : s.doc.slots) s.roles = static_cast<uint8_t>(s.roles | (1u << static_cast<int>(slot.role)));
        out.push_back(std::move(s));
    }
    return out;
}

const std::vector<Sound>& builtinSounds() {
    static const std::vector<Sound> sounds = parseSounds(kSoundsJson);
    return sounds;
}

const Sound* findSound(std::string_view id) {
    for (const Sound& s : builtinSounds())
        if (s.id == id) return &s;
    return nullptr;
}

}  // namespace sqn
