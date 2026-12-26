// Formula help while typing (package 6): syntax spans, completion by role, insertion, argument hint, help target, panel rows.
// The role rules are checked against the real formula checker, so the help can never offer a name the checker would reject.
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

#include "sqn/formula.h"
#include "sqn/formula_assist.h"
#include "sqn/relations.h"
#define SQN_ROWCOVER_NAME "sqn_formula_assist_tests"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

namespace {
using namespace sqn;

int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

const Role kAllRoles[] = {Role::Osc, Role::Pitch, Role::Amp, Role::Filter, Role::Shaper, Role::Gate, Role::NoteIndex};

CompileOptions optionsFor(Role role, int slotIndex) {
    CompileOptions o;
    o.slotIndex = slotIndex;
    o.allowPhase = role == Role::Osc;
    o.allowX = role == Role::Shaper;
    o.noteIndex = role == Role::NoteIndex;
    o.audioRate = isAudioRate(role);
    o.xSource = role == Role::Shaper ? 0 : -1;
    o.morphLage.fill(0);
    o.xyLage = 0;
    return o;
}

std::vector<std::string> names(const CompletionList& l) {
    std::vector<std::string> n;
    for (const auto& c : l.items) n.push_back(c.name);
    return n;
}
bool has(const CompletionList& l, const std::string& n) {
    for (const auto& c : l.items) if (c.name == n) return true;
    return false;
}
CompletionList at(const std::string& t, Role r = Role::Osc, int slot = 3) { return completions(t, t.size(), r, slot, Lang::De); }

std::string spanKinds(const std::string& t) {
    std::string out;
    for (const auto& s : syntaxSpans(t)) {
        const char* k = "?";
        switch (s.kind) {
            case SyntaxKind::Plain: k = "p"; break;
            case SyntaxKind::Function: k = "F"; break;
            case SyntaxKind::Stateful: k = "S"; break;
            case SyntaxKind::Input: k = "I"; break;
            case SyntaxKind::Knob: k = "K"; break;
            case SyntaxKind::Constant: k = "C"; break;
            case SyntaxKind::Number: k = "N"; break;
            case SyntaxKind::Operator: k = "O"; break;
            case SyntaxKind::Comment: k = "#"; break;
        }
        out += k;
    }
    return out;
}
}  // namespace

int main() {
    // ---- syntax spans
    CHECK(spanKinds("sin(tau * ph)") == "FOCOIO");
    {
        const auto s = syntaxSpans("clamp(k3 * 1.5e-2, m1, integ(x))");
        CHECK(s.size() == 13);
        CHECK(s[0].kind == SyntaxKind::Function && s[0].begin == 0 && s[0].end == 5);
        CHECK(s[1].kind == SyntaxKind::Operator);
        CHECK(s[2].kind == SyntaxKind::Knob);
        CHECK(s[3].kind == SyntaxKind::Operator);
        CHECK(s[4].kind == SyntaxKind::Number && s[4].end - s[4].begin == 6);  // 1.5e-2 is one number
        CHECK(s[6].kind == SyntaxKind::Knob);  // m1
        CHECK(s[8].kind == SyntaxKind::Stateful);
        CHECK(s[10].kind == SyntaxKind::Input);
    }
    CHECK(spanKinds("pi + tau * nope") == "COCOp");
    CHECK(spanKinds("a <= b") == "pOp");
    CHECK(spanKinds("2e").size() == 2);  // "2" and "e" (the constant), as the checker reads it
    CHECK(spanKinds("") == "");
    CHECK(spanKinds("  \n ").empty());
    CHECK(syntaxSpans("s1 + morph2 + xy_x")[0].kind == SyntaxKind::Input);

    // ---- roles: the catalogue's tables agree with the checker (names expanded to k1, m1, s1, morph1)
    for (int i = 0; i < kReferenceCatalogSize; ++i) {
        const ReferenceInfo& r = kReferenceCatalog[i];
        if (std::string(r.kind) == "function" || std::string(r.kind) == "stateful") {
            // noise(), pink() and the band-limited waves need the fast rate, everything else works in every role.
            const std::string name = r.name;
            for (Role role : kAllRoles) CHECK(referenceAllowedInRole(r, role) == (isAudioRate(role) || (name != "noise" && name != "pink" && name != "blsaw" && name != "blsqr" && name != "bltri")));
            continue;
        }
        const std::string n = r.name;
        const std::string word = n == "k" ? "k1" : n == "m" ? "m1" : n == "s" ? "s1" : n == "morph" ? "morph1" : n;
        for (Role role : kAllRoles) {
            const bool ok = compileFormula(word, optionsFor(role, 2)).ok;
            if (ok != referenceAllowedInRole(r, role)) std::printf("role mismatch: %s in %s\n", word.c_str(), catalogRoleName(role));
            CHECK(ok == referenceAllowedInRole(r, role));
        }
    }
    CHECK(referenceRoles(*findReference("ph")).size() == 1);
    CHECK(referenceRoles(*findReference("freq")).size() == 6);
    CHECK(referenceRoles(*findReference("sin")).size() == 7);

    // ---- completion: two letters, role filter
    CHECK(at("s").items.empty());                       // one letter
    CHECK(at("si").items.size() >= 3 && has(at("si"), "sin") && has(at("si"), "sin1") && has(at("si"), "sign") && has(at("si"), "smoothstep") == false);
    CHECK(names(at("si"))[0] == "sin");                 // shorter first
    CHECK(has(at("fr"), "freq") && has(at("fr"), "frac"));
    CHECK(! has(at("fr", Role::NoteIndex), "freq") && has(at("fr", Role::NoteIndex), "frac"));   // note-index: no freq
    CHECK(at("s1", Role::NoteIndex).items.empty() && ! has(at("xy", Role::NoteIndex), "xy") && ! has(at("mo", Role::NoteIndex), "morph1"));
    CHECK(at("morph", Role::NoteIndex).items.empty());
    CHECK(has(at("mo", Role::Osc), "morph1") && has(at("mo", Role::Osc), "mod") && has(at("mo", Role::Osc), "morph4"));
    CHECK(has(at("ph", Role::Osc), "ph") && ! has(at("ph", Role::Amp), "ph"));
    CHECK(has(at("ph", Role::Osc), "phi") && has(at("ph", Role::Amp), "phi"));
    CHECK(has(at("xy", Role::Shaper), "xy") && has(at("xy", Role::Shaper), "xy_x"));
    {   // xy_x / xy_y are readable everywhere, also in the note-index (the checker allows them there)
        CHECK(has(at("xy_", Role::NoteIndex), "xy_x") && has(at("xy_", Role::NoteIndex), "xy_y"));
        CHECK(! has(at("xy_", Role::NoteIndex), "xy"));
    }
    CHECK(has(at("x*", Role::Osc), "x") == false);
    CHECK(has(at("sh", Role::Shaper), "sh") == false);  // nothing starts with it
    // s1: exactly one name, nothing to add; and the first slot reads no slot
    CHECK(at("s1", Role::Osc, 3).items.empty());
    CHECK(completions("sq", 2, Role::Osc, 0, Lang::De).items.size() == 2);  // sqrt, sqr
    CHECK(! has(at("s1", Role::Osc, 0), "s1"));  // the first slot reads no slot
    CHECK(has(at("k1"), "k1") && has(at("k1"), "k12") && has(at("k1"), "k19") && ! has(at("k1"), "k2"));
    CHECK(has(at("k6"), "k64") && ! has(at("k6"), "k65"));
    CHECK(has(at("m"), "m1") == false);  // one letter
    CHECK(at("m1").items.empty());  // exactly one name: nothing to add
    // one-liner and kind
    {
        const auto l = at("cl");
        CHECK(l.items.size() == 1 && l.items[0].name == "clamp" && l.items[0].isCall && l.items[0].kind == SyntaxKind::Function);
        CHECK(l.items[0].sig == "clamp(x, lo, hi)" && l.items[0].shortText.rfind("Klemmt", 0) == 0);
        CHECK(completions("cl", 2, Role::Osc, 1, Lang::En).items[0].shortText.rfind("Clamps", 0) == 0);
        const auto k = at("k1");
        CHECK(k.items.size() > 1 && k.items[0].name == "k1" && ! k.items[0].isCall && k.items[0].kind == SyntaxKind::Knob);
        CHECK(at("tau").items.empty());  // exactly the one constant: nothing to add
        CHECK(has(at("pi"), "pi") && has(at("pi"), "pink"));
        const CompletionList noi = at("noi");  // a function without arguments: the cursor lands behind the brackets
        CHECK(noi.items.size() == 1);
        if (noi.items.size() == 1) {
            const TextEdit e = applyCompletion("noi", noi, noi.items[0]);
            CHECK(e.text == "noise()" && e.caret == 7);
        }
        CHECK(has(at("ta"), "tau") && has(at("ta"), "tan") && has(at("ta"), "tanh"));
    }
    // not in numbers, not for a lone exact name
    CHECK(at("2e").items.empty() && at("0.5e").items.empty() && at("1.25ph").items.empty());
    CHECK(at("1 + 2e").items.empty());
    CHECK(! at("1 + si").items.empty());
    CHECK(at("sin(x) + ").items.empty());
    CHECK(at("tanh").items.size() == 1);             // a function still gets its brackets
    CHECK(completions("tanh(x)", 4, Role::Osc, 1, Lang::De).items.empty());  // brackets follow already
    CHECK(completions("", 0, Role::Osc, 1, Lang::De).items.empty());
    CHECK(completions("sin", 99, Role::Osc, 1, Lang::De).wordEnd == 3);  // caret behind the end is clamped
    // the caret inside a word: left part decides, the whole word is replaced
    {
        const std::string t = "2 * sinx";
        const auto l = completions(t, 6, Role::Osc, 1, Lang::De);  // after "si"
        CHECK(l.wordBegin == 4 && l.wordEnd == 8 && has(l, "sin"));
    }

    // ---- insertion
    {
        const std::string t = "2 * cl";
        const auto l = at(t);
        const auto e = applyCompletion(t, l, l.items[0]);
        CHECK(e.text == "2 * clamp()" && e.caret == 10);
    }
    {
        const std::string t = "sin(k1) + ph";
        const auto l = completions(t, t.size(), Role::Osc, 1, Lang::De);
        CHECK(has(l, "ph") && has(l, "phi"));
        const auto e = applyCompletion(t, l, l.items[0]);
        CHECK(e.text == "sin(k1) + ph" && e.caret == t.size());  // an input: no brackets
    }
    {
        const std::string t = "ta(x) + 1";
        const auto l = completions(t, 2, Role::Osc, 1, Lang::De);  // "ta" with "(" behind: the brackets stay
        const Completion* tanh = nullptr;
        for (const auto& c : l.items) if (c.name == "tanh") tanh = &c;
        CHECK(tanh != nullptr);
        const auto e = applyCompletion(t, l, *tanh);
        CHECK(e.text == "tanh(x) + 1" && e.caret == 4);
    }
    {
        const std::string t = "integ(x) + sm";
        const auto l = completions(t, t.size(), Role::Amp, 1, Lang::De);
        const auto e = applyCompletion(t, l, l.items[0]);
        CHECK(l.items[0].name == "smooth" || l.items[0].name == "smoothstep");
        CHECK(e.text.back() == ')' && e.caret == e.text.size() - 1);
    }
    // Everything the list offers is accepted by the checker (a few shapes of use)
    for (Role role : kAllRoles) {
        for (const char* prefix : {"si", "mo", "fr", "xy", "ph", "k1", "m", "s1", "ta", "ge", "t_"}) {
            const auto l = completions(prefix, std::string(prefix).size(), role, 3, Lang::De);
            for (const auto& c : l.items) {
                if (c.isCall) continue;
                const bool ok = compileFormula(c.name, optionsFor(role, 3)).ok;
                if (!ok) std::printf("offered but rejected: %s in %s\n", c.name.c_str(), catalogRoleName(role));
                CHECK(ok);
            }
        }
    }

    SQN_COVERS ("P2-4.4");
    // ---- argument hint
    {
        const std::string t = "clamp(x * 3.0, -0.5, 0.5)";
        auto h = argumentHint(t, 8);
        CHECK(h && h->sig == "clamp(x, lo, hi)" && h->argIndex == 0);
        CHECK(h && h->sig.substr(static_cast<size_t>(h->argBegin), static_cast<size_t>(h->argEnd - h->argBegin)) == "x");
        h = argumentHint(t, t.find("-0.5"));
        CHECK(h && h->argIndex == 1 && h->sig.substr(static_cast<size_t>(h->argBegin), static_cast<size_t>(h->argEnd - h->argBegin)) == "lo");
        h = argumentHint(t, t.size() - 1);
        CHECK(h && h->argIndex == 2 && h->sig.substr(static_cast<size_t>(h->argBegin), static_cast<size_t>(h->argEnd - h->argBegin)) == "hi");
        CHECK(! argumentHint(t, t.size()));      // behind the closing bracket
        CHECK(! argumentHint(t, 5));             // before the opening bracket... caret is between "p" and "(": not inside yet
        CHECK(argumentHint(t, 6).has_value());   // right behind the "("
    }
    {   // nested: the innermost open call counts
        const std::string t = "clamp(sin(tau * ph), 0.0, ";
        auto h = argumentHint(t, 17);
        CHECK(h && h->ref == findReference("sin") && h->argIndex == 0);
        h = argumentHint(t, t.size());
        CHECK(h && h->ref == findReference("clamp") && h->argIndex == 2);
        h = argumentHint("blsqr(ph, ", 10);  // German argument names, or English ones on request
        CHECK(h && h->sig == "blsqr(ph, breite)");
        h = argumentHint("blsqr(ph, ", 10, nullptr, Lang::En);
        CHECK(h && h->sig == "blsqr(ph, width)" && h->sig.substr(static_cast<size_t>(h->argBegin), static_cast<size_t>(h->argEnd - h->argBegin)) == "width");
        h = argumentHint("clamp(x * (1 + ", 15);  // a plain bracket is skipped
        CHECK(h && h->ref == findReference("clamp") && h->argIndex == 0);
    }
    {
        const auto h = argumentHint("mod(a, b, c, d", 14);  // too many arguments: nothing is highlighted
        CHECK(h && h->argIndex == 3 && h->argBegin == -1);
        CHECK(! argumentHint("(1 + 2", 6));                      // no call
        CHECK(! argumentHint("foo(1", 5));                       // unknown name
        CHECK(! argumentHint("", 0));
        CHECK(argumentHint("integ (x", 8).has_value());           // a space before the bracket is fine
        CHECK(argumentHint("delay(x, 0.1)", 12)->argIndex == 1);
    }

    SQN_COVERS_END ();
    // ---- words and help target
    {
        const std::string t = "0.5 * clamp(k12, 0.0, 1.0)";
        const auto w = wordRangeAt(t, t.find("clamp") + 2);
        CHECK(w.begin == 6 && w.end == 11);
        CHECK(wordRangeAt(t, 11).begin == 6);        // just behind the word
        CHECK(wordRangeAt(t, 4).empty());            // between a number's parts, on the "." ... digits are words in this sense
        CHECK(helpPageAtCaret(t, 8) == "reference/clamp.md");
        CHECK(helpPageAtCaret(t, t.find("k12") + 1) == "reference/k.md");
        CHECK(helpPageAtCaret(t, t.find("0.0") + 1) == "reference/clamp.md");  // on a number inside the call: the call's page
        CHECK(helpPageAtCaret(t, 0).empty());                                  // a number outside any call
        CHECK(helpPageAtCaret("nope + 1", 2).empty());
    }

    {
        const std::string t = "0.5 * clamp(k12, 0.0, 1.0)";
        const auto h = hoverHelp(t, t.find("clamp") + 1, Lang::De);
        CHECK(h && h->sig == "clamp(x, lo, hi)" && h->shortText.rfind("Klemmt", 0) == 0 && h->page == "reference/clamp.md" && ! h->unit.empty());
        CHECK(hoverHelp(t, t.find("clamp") + 1, Lang::En)->shortText.rfind("Clamps", 0) == 0);
        CHECK(hoverHelp(t, t.find("k12"), Lang::En)->page == "reference/k.md");
        CHECK(! hoverHelp(t, 0, Lang::De) && ! hoverHelp("", 0, Lang::De));
    }

    // ---- panel
    {
        const auto all = panelGroups(Role::Osc, Lang::De, "");
        CHECK(!all.empty() && all.front().key == "basic" && all.front().title == "Grundrechnung" && all.front().allowed);
        CHECK(all.back().key.empty() && ! all.back().allowed);  // what does not apply to Osc: x
        std::set<std::string> seen;
        size_t total = 0;
        for (const auto& g : all) for (const auto* r : g.rows) { seen.insert(r->name); ++total; }
        CHECK(total == static_cast<size_t>(kReferenceCatalogSize) && seen.size() == total);  // every entry exactly once
        bool xGreyed = false, phAllowed = false;
        for (const auto* r : all.back().rows) xGreyed |= std::string(r->name) == "x";
        for (const auto& g : all) if (g.allowed) for (const auto* r : g.rows) phAllowed |= std::string(r->name) == "ph";
        CHECK(xGreyed && phAllowed);
        const auto note = panelGroups(Role::NoteIndex, Lang::En, "");
        bool freqGreyed = false;
        for (const auto* r : note.back().rows) freqGreyed |= std::string(r->name) == "freq";
        CHECK(freqGreyed && note.front().title == "Basic arithmetic");
        // search
        const auto q = panelGroups(Role::Osc, Lang::De, "KLEMM");
        bool clampFound = false;
        for (const auto& g : q) for (const auto* r : g.rows) clampFound |= std::string(r->name) == "clamp";
        CHECK(clampFound && ! q.empty() && q.size() <= 2);
        CHECK(! panelGroups(Role::Osc, Lang::De, "morph").empty());
        CHECK(panelGroups(Role::Osc, Lang::De, "zzzzzz").empty());
        const auto byGroup = panelGroups(Role::Osc, Lang::En, "trigonometry");   // the group name is searched too
        CHECK(! byGroup.empty());
        const auto sig = panelGroups(Role::Osc, Lang::En, "clamp(x, lo");
        CHECK(sig.size() == 1);
    }
    CHECK(panelInsertion(*findReference("clamp")).text == "clamp()" && panelInsertion(*findReference("clamp")).caretFromEnd == 1);
    CHECK(panelInsertion(*findReference("k3")).text == "k1" && panelInsertion(*findReference("morph2")).text == "morph1");
    CHECK(panelInsertion(*findReference("ph")).text == "ph" && panelInsertion(*findReference("pi")).caretFromEnd == 0);
    CHECK(panelInsertion(*findReference("integ")).text == "integ()");

    // ---- aliases: knobs and macros the person renamed (the id stays in the formula)
    {
        Document d;
        SlotDoc slot;
        slot.id = d.nextSlotId++;
        slot.formula = "k1 + k2 + k3 + k4";
        d.slots.push_back(slot);
        d.knobs[0].name = "Cutoff";
        d.knobs[1].name = "Sine depth";
        d.knobs[2].name = "L\xC3\xA4nge";      // Länge
        d.knobs[3].name = "K4";               // only repeats the id
        d.knobs[9].name = "Curve";            // no formula reads it
        d.macros[0].name = "Helligkeit";
        d.macros[1].name = "Cut amount";
        d.macros[0].value = 0.5f;
        d.macroBindings.push_back({1, 0, 0.2f, 0.6f});
        const auto find = [&](const std::string& t, Lang lang = Lang::De) {
            return completions(t, t.size(), Role::Osc, 0, lang, nullptr, &d);
        };
        using V = std::vector<std::string>;
        CHECK(names(find("cut")) == V({"k1", "m2"}));  // knobs before macros, any case
        CHECK(names(find("CUT")) == V({"k1", "m2"}));
        CHECK(find("cut").items[0].shortText == "Cutoff" && find("cut").items[0].kind == SyntaxKind::Knob);
        CHECK(names(find("dep")) == V({"k2"}));        // the start of a word in the name
        CHECK(find("utof").items.empty());             // not the middle of a word
        CHECK(find("cur").items.empty());              // an unused knob
        CHECK(names(find("am")) == V({"m2"}));         // a macro nothing reads is offered: all macros are on screen
        // real names first
        const auto si = find("si");
        CHECK(si.items.size() == completions("si", 2, Role::Osc, 0, Lang::De).items.size() + 1);
        CHECK(si.items.front().name == "sin" && si.items.back().name == "k2");
        // letters beyond ASCII: the whole word is replaced
        const std::string lae = "2 * l\xC3\xA4";
        const auto l = find(lae);
        CHECK(names(l) == V({"k3"}) && l.wordBegin == 4);
        CHECK(applyCompletion(lae, l, l.items[0]).text == "2 * k3");
        CHECK(names(find("L\xC3\x84N")) == V({"k3"}));
        CHECK(find("\xC3\xA4").items.empty());          // one character
        // the choice inserts the id
        CHECK(applyCompletion("cut", find("cut"), find("cut").items[0]).text == "k1");
        // a shipped name is found by the word the person sees
        CHECK(names(find("bri", Lang::En)) == V({"m1"}));
        CHECK(find("bri").items.empty());
        // by the id: the alias is the text of a renamed control, the reference's line otherwise
        CHECK(completions("k1", 2, Role::Osc, 0, Lang::De, nullptr, &d).items[0].shortText == "Cutoff");
        CHECK(completions("k64", 3, Role::Osc, 0, Lang::De, nullptr, &d).items.empty());  // as before: nothing to add
        CHECK(completions("cut", 3, Role::Osc, 0, Lang::De).items.empty());                // no document, no aliases

        // ---- hover: alias and the value the control shows
        d.knobs[0].value = 0.25f;
        const auto hk = hoverHelp("k1", 1, Lang::De, nullptr, &d);
        CHECK(hk && hk->param && hk->param->index == 0 && hk->alias == "Cutoff" && hk->value == 0.25f);
        const auto bound = hoverHelp("k2", 1, Lang::De, nullptr, &d);
        CHECK(bound && std::abs(bound->value - 0.4f) < 1.0e-6f);  // what the macro makes of it
        const auto hm = hoverHelp("m1", 1, Lang::En, nullptr, &d);
        CHECK(hm && hm->param && hm->param->kind == ParamKind::Macro && hm->alias == "Brightness" && hm->value == 0.5f);
        CHECK(hoverHelp("k4", 1, Lang::De, nullptr, &d)->alias.empty());  // never the id twice
        CHECK(hoverHelp("k64", 1, Lang::De, nullptr, &d)->param->index == 63);
        CHECK(! hoverHelp("sin", 1, Lang::De, nullptr, &d)->param);
        CHECK(! paramRefOfWord("k65") && ! paramRefOfWord("m9") && ! paramRefOfWord("k0") && ! paramRefOfWord("k01") && ! paramRefOfWord("morph1"));
    }

    // ---- what belongs together (the jumps)
    {
        Document d;
        const auto add = [&](const char* formula) {
            SlotDoc x;
            x.id = d.nextSlotId++;
            x.formula = formula;
            d.slots.push_back(x);
            return static_cast<int>(x.id);
        };
        const int a = add("k10 * 0.5"), b = add("sin(k1) + m1"), c = add("0.5");
        d.morphs[1].present = true;
        d.morphs[1].control = "k1";
        d.macroBindings.push_back({0, 0, 0.0f, 1.0f});
        d.macroBindings.push_back({4, 0, 0.0f, 1.0f});
        d.bindings.push_back({1, static_cast<SlotId>(c), 0, 6});  // the number of s3 is the knob k7
        d.resonanceMacro.macro = 0;
        using V = std::vector<Target>;
        const Target k1{TargetKind::Knob, 0}, m1{TargetKind::Macro, 0};
        CHECK(relationsOf(d, k1) == V({{TargetKind::Slot, b}, {TargetKind::Morph, 1}, m1}));  // not the slot that reads k10
        CHECK(relationsOf(d, {TargetKind::Knob, 9}) == V({{TargetKind::Slot, a}}));
        CHECK(relationsOf(d, {TargetKind::Knob, 6}) == V({{TargetKind::Slot, c}}));  // bound to a number
        CHECK(relationsOf(d, {TargetKind::Knob, 20}).empty());                       // unused
        CHECK(relationsOf(d, m1) == V({{TargetKind::Slot, b}, k1, {TargetKind::Knob, 4}, {TargetKind::Setting, static_cast<int>(Setting::FilterResonance)}}));
        CHECK(relationsOf(d, {TargetKind::Setting, static_cast<int>(Setting::FilterResonance)}) == V({m1}));
        CHECK(relationsOf(d, {TargetKind::Setting, static_cast<int>(Setting::ReverbMix)}).empty());
        CHECK(targetOfWord(d, "k1") == k1 && targetOfWord(d, "m1") == m1);
        CHECK(targetOfWord(d, "s2") == (Target{TargetKind::Slot, b}));
        CHECK(!targetOfWord(d, "s4") && !targetOfWord(d, "s0") && !targetOfWord(d, "s") && !targetOfWord(d, "sin") && !targetOfWord(d, "ph"));
        CHECK(targetOfWord(d, "morph2") == (Target{TargetKind::Morph, 1}) && !targetOfWord(d, "morph1"));
        CHECK(targetOfWord(d, "xy_x") == (Target{TargetKind::Xy, 0}) && targetOfWord(d, "xy_y") == (Target{TargetKind::Xy, 1}) && !targetOfWord(d, "xy"));
    }

    std::printf("%d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
