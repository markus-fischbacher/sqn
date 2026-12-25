// Every macro and knob name that ships with the plug-in has an English word (sqn/param_names.h): factory presets, start
// templates, whole sounds of the library, the dice recipes and the built-in blocks. A new name without a line fails here.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>

#include "dice_recipes.h"
#include "sqn/blocks.h"
#include "sqn/dice.h"
#include "sqn/param_names.h"
#include "sqn/session.h"
#include "sqn/sounds.h"
#include "sqn/ui_logic.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK_AT(cond, what)                                                               \
    do {                                                                                   \
        ++gChecks;                                                                         \
        if (!(cond)) {                                                                     \
            ++gFailures;                                                                   \
            std::printf("FAIL %s:%d  %s  [%s]\n", __FILE__, __LINE__, #cond, std::string(what).c_str()); \
        }                                                                                  \
    } while (0)

size_t codePoints(const std::string& s) {
    size_t n = 0;
    for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

std::string english(const std::string& de, bool macro) { return shownParamName(de, Lang::En, macro); }

void listed(const std::string& name, const std::string& where) { CHECK_AT(findParamName(name), where + ": no English word for " + name); }

// Every named knob and macro of a shipped sound; in English two different names of it never read the same.
void checkSound(const Document& d, const std::string& where) {
    const auto check = [&](const auto& params, bool macro) {
        std::map<std::string, std::string> shown;  // English -> stored
        for (const ParamDoc& p : params) {
            if (p.name.empty()) continue;
            listed(p.name, where);
            const auto [at, fresh] = shown.emplace(english(p.name, macro), p.name);
            CHECK_AT(fresh || at->second == p.name, where + ": " + at->second + " and " + p.name + " both read " + at->first);
        }
    };
    check(d.knobs, false);
    check(d.macros, true);
    for (const SlotDoc& s : d.slots) CHECK_AT(s.name.empty(), where + ": a slot name has no translation");
    for (const MorphDoc& m : d.morphs) CHECK_AT(m.pos.name.empty(), where + ": a morph name has no translation");
    CHECK_AT(d.xy.x.name.empty() && d.xy.y.name.empty(), where + ": a pad axis name has no translation");
}

}  // namespace

int main() {
    // The list itself.
    std::set<std::string> german;
    for (const ParamName& n : kParamNames) {
        CHECK_AT(german.insert(n.de).second, std::string("twice: ") + n.de);
        for (const char* e : {n.en, n.enMacro ? n.enMacro : n.en}) CHECK_AT(*e && codePoints(e) <= 14, std::string("too long: ") + e);
    }

    CHECK_AT(!builtinPresets().empty() && !builtinTemplates().empty() && !builtinSounds().empty(), "shipped sounds");
    for (const BuiltinPreset& p : builtinPresets()) checkSound(p.doc, std::string("preset ") + p.id);
    for (const BuiltinTemplate& t : builtinTemplates()) checkSound(t.doc, std::string("template ") + t.id);
    for (const Sound& s : builtinSounds()) checkSound(s.doc, "sound " + s.id);

    // Dice: the knobs of every recipe variant, and the macros a throw names. A sound thrown with the German interface reads
    // in English like one thrown in English, except where one German word stands for two meanings in the list.
    const std::set<std::string> otherWord = {"Anschlag", "Pulsbreite", "Tempo"};  // Velocity / Width / Speed in the recipes
    for (const DiceType type : {DiceType::Kick, DiceType::Bass, DiceType::Arp, DiceType::Pad, DiceType::Stab, DiceType::Fx}) {
        for (const int tones : {5, 7, 12, 4}) {
            for (const dice::RolePool& role : dice::recipe(type, tones).roles)
                for (const dice::Variant& v : role.variants)
                    for (const dice::KnobSpec& k : v.knobs) {
                        listed(k.de, "dice");
                        if (!otherWord.count(k.de)) CHECK_AT(english(k.de, false) == k.en, std::string(k.de) + " is " + k.en + " in the recipe");
                    }
        }
        for (const Lang lang : {Lang::De, Lang::En}) {
            DiceRequest q;
            q.type = type;
            q.lang = lang;
            const DiceCandidate c = diceCandidate(initDocument(), q, 0);
            CHECK_AT(c.ok, "throw");
            if (lang == Lang::De) {
                checkSound(c.doc, "dice throw");
                Document e = c.doc;
                q.lang = Lang::En;
                const DiceCandidate other = diceCandidate(initDocument(), q, 0);
                for (size_t m = 0; m < e.macros.size(); ++m)
                    if (!e.macros[m].name.empty())
                        CHECK_AT(english(e.macros[m].name, true) == other.doc.macros[m].name, "dice macro " + e.macros[m].name);
            }
        }
    }

    // Built-in blocks give their knobs a name in the language of the insert: the German one must read in English too.
    for (const BlockDef& b : BlockLibrary::builtin().blocks())
        for (const BlockParam& p : b.params)
            if (p.knob) listed(p.name.de, "block " + b.id);

    // The English help page of a whole sound names its knobs as the interface shows them.
    int pages = 0;
    for (const Sound& s : builtinSounds()) {
        std::ifstream in(std::string(SQN_REPO_ROOT) + "/docs/help/en/sounds/" + s.id + ".md", std::ios::binary);
        if (!in) continue;
        ++pages;
        const std::string page((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        for (const ParamDoc& k : s.doc.knobs) {
            if (k.name.empty()) continue;
            const std::string word = "**" + english(k.name, false);
            CHECK_AT(page.find(word + "**") != std::string::npos || page.find(word + ":") != std::string::npos, s.id + ": help page without " + word);
        }
    }
    CHECK_AT(pages > 0, "help pages of the whole sounds");

    // Reading a name.
    CHECK_AT(shownParamName("Helligkeit", Lang::De, true) == "Helligkeit", "German shows what is stored");
    CHECK_AT(english("Helligkeit", true) == "Brightness", "a macro");
    CHECK_AT(english("Anstieg", true) == "Rise" && english("Anstieg", false) == "Attack", "one word, two meanings");
    CHECK_AT(english("Glanz 2", false) == "Shine 2" && english("Formant 2", false) == "Formant 2", "numbered");
    CHECK_AT(english("Mein Knopf", false) == "Mein Knopf" && english("helligkeit", true) == "helligkeit" && english("Glanz2", false) == "Glanz2" &&
                 english("", false).empty() && english("12", false) == "12" && english(" 2", false) == " 2",
             "a name that is not in the list stays as typed");
    CHECK_AT(shownParamName("Brightness", Lang::De, true) == "Brightness", "no way back");
    // Words that English has too are never changed: typed in the English interface, they stay.
    for (const char* same : {"Tempo", "Drive", "Filter", "Vibrato", "Tremolo", "Wind", "Formant 1"})
        CHECK_AT(english(same, false) == same && english(same, true) == same, same);

    // A block inserted in English next to a German knob does not get a name that reads like it.
    Document d = initDocument();
    d.knobs[10].name = "Schl\xC3\xA4ge/s";
    for (const SlotDoc& s : d.slots) {
        if (s.role != Role::Amp) continue;
        const BlockInsert in = BlockLibrary::builtin().makeInsertCommand(d, s.id, "heartbeat", Lang::En);
        CHECK_AT(in.ok, "heartbeat fits the Amp");
        Session session;
        CHECK_AT(session.load(d).ok && session.execute(in.command).ok, "inserted");
        int taken = 0;
        for (const ParamDoc& k : session.document().knobs) taken += english(k.name, false) == "Beats/s";
        CHECK_AT(taken == 1, "two knobs read Beats/s");
    }

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
