#include "sqn/formula_assist.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace sqn {
namespace {
bool isIdentStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isIdentChar(char c) { return isIdentStart(c) || isDigit(c); }
bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

bool isCallKind(const ReferenceInfo& r) { return std::strcmp(r.kind, "function") == 0 || std::strcmp(r.kind, "stateful") == 0; }

SyntaxKind kindOf(const ReferenceInfo& r) {
    if (std::strcmp(r.kind, "function") == 0) return SyntaxKind::Function;
    if (std::strcmp(r.kind, "stateful") == 0) return SyntaxKind::Stateful;
    if (std::strcmp(r.kind, "constant") == 0) return SyntaxKind::Constant;
    if (std::strcmp(r.name, "k") == 0 || std::strcmp(r.name, "m") == 0) return SyntaxKind::Knob;
    return SyntaxKind::Input;
}

const char* shortOf(const ReferenceInfo& r, Lang lang) { return lang == Lang::De ? r.shortDe : r.shortEn; }
const char* sigOf(const ReferenceInfo& r, Lang lang) { return lang == Lang::De ? r.sig : r.sigEn; }

std::string lower(std::string_view s) {
    std::string o(s);
    for (char& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

// End of the number that starts at i (same shape as the checker's lexer: digits, optional fraction, optional exponent).
size_t numberEnd(std::string_view s, size_t i) {
    size_t j = i;
    while (j < s.size() && isDigit(s[j])) ++j;
    if (j + 1 < s.size() && s[j] == '.' && isDigit(s[j + 1])) {
        ++j;
        while (j < s.size() && isDigit(s[j])) ++j;
    }
    if (j < s.size() && (s[j] == 'e' || s[j] == 'E')) {
        size_t k = j + 1;
        if (k < s.size() && (s[k] == '+' || s[k] == '-')) ++k;
        if (k < s.size() && isDigit(s[k])) {
            while (k < s.size() && isDigit(s[k])) ++k;
            j = k;
        }
    }
    return j;
}
}  // namespace

std::vector<SyntaxSpan> syntaxSpans(std::string_view t) {
    std::vector<SyntaxSpan> out;
    size_t i = 0;
    while (i < t.size()) {
        const char c = t[i];
        if (isSpace(c)) { ++i; continue; }
        size_t j = i + 1;
        SyntaxKind k = SyntaxKind::Operator;
        if (isDigit(c)) {
            j = numberEnd(t, i);
            k = SyntaxKind::Number;
        } else if (isIdentStart(c)) {
            j = i;
            while (j < t.size() && isIdentChar(t[j])) ++j;
            const std::string w(t.substr(i, j - i));
            const ReferenceInfo* r = findReference(w.c_str());
            k = r ? kindOf(*r) : SyntaxKind::Plain;
        } else if ((c == '<' || c == '>' || c == '=' || c == '!') && i + 1 < t.size() && t[i + 1] == '=') {
            j = i + 2;
        } else if (static_cast<unsigned char>(c) >= 0x80) {
            while (j < t.size() && (static_cast<unsigned char>(t[j]) & 0xC0) == 0x80) ++j;  // one UTF-8 character
            k = SyntaxKind::Plain;
        }
        out.push_back({static_cast<int>(i), static_cast<int>(j), k});
        i = j;
    }
    return out;
}

// ---------------------------------------------------------------- roles

const char* catalogRoleName(Role role) {
    switch (role) {
        case Role::Osc: return "Osc";
        case Role::Pitch: return "Pitch";
        case Role::Amp: return "Amp";
        case Role::Filter: return "Filter";
        case Role::Shaper: return "Shaper";
        case Role::Gate: return "Gate";
        case Role::NoteIndex: return "NoteIndex";
    }
    return "";
}

bool referenceAllowedInRole(const ReferenceInfo& r, Role role) {
    if (std::strcmp(r.roles, "all") == 0) return true;
    // `roles` is "Osc|Pitch|...": compare whole names ("Pitch" must not match a longer name)
    const std::string list = std::string("|") + r.roles + "|";
    return list.find(std::string("|") + catalogRoleName(role) + "|") != std::string::npos;
}

std::vector<Role> referenceRoles(const ReferenceInfo& r) {
    std::vector<Role> out;
    for (Role role : {Role::Osc, Role::Pitch, Role::Amp, Role::Filter, Role::Shaper, Role::Gate, Role::NoteIndex})
        if (referenceAllowedInRole(r, role)) out.push_back(role);
    return out;
}

// ---------------------------------------------------------------- completion

namespace {
struct Candidate {
    std::string name;
    const ReferenceInfo* ref;  // null for a block
    int order;
    const BlockDef* block = nullptr;
};

// All names of an entry as typed: k -> k1..k64, m -> m1..m8, s -> s1..s<slotIndex>, morph -> morph1..morph4.
void expandNames(const ReferenceInfo& r, int slotIndex, int order, std::vector<Candidate>& out) {
    const std::string n = r.name;
    auto numbered = [&](const std::string& prefix, int count) {
        for (int i = 1; i <= count; ++i) out.push_back({prefix + std::to_string(i), &r, order});
    };
    if (n == "k") numbered("k", kNumKnobs);
    else if (n == "m") numbered("m", kNumMacros);
    else if (n == "s") numbered("s", std::min(slotIndex, static_cast<int>(kNumSlots)));
    else if (n == "morph") numbered("morph", kNumMorphs);
    else out.push_back({n, &r, order});
}

// ---- aliases. A name may hold letters beyond ASCII ("Länge"), so their UTF-8 bytes count as letters here.
bool isAliasChar(char c) { return isIdentChar(c) || static_cast<unsigned char>(c) >= 0x80; }
bool isLetterByte(char c) { return (isAliasChar(c) && !isDigit(c) && c != '_'); }

// Lower case for ASCII and for the Latin-1 capitals (Ä, Ö, Ü, ...: UTF-8 C3 80..9E).
std::string foldCase(std::string_view s) {
    std::string o = lower(s);
    for (size_t i = 0; i + 1 < o.size(); ++i)
        if (static_cast<unsigned char>(o[i]) == 0xC3) {
            const auto next = static_cast<unsigned char>(o[i + 1]);
            if (next >= 0x80 && next <= 0x9E && next != 0x97) o[i + 1] = static_cast<char>(next + 0x20);
        }
    return o;
}

// True when `typed` (folded) starts the alias or a word in it.
bool aliasMatches(const std::string& alias, const std::string& typed) {
    const std::string a = foldCase(alias);
    for (size_t i = 0; i < a.size(); ++i)
        if ((i == 0 || (!isLetterByte(a[i - 1]) && !isDigit(a[i - 1]))) && a.compare(i, typed.size(), typed) == 0) return true;
    return false;
}

// Characters, not bytes.
size_t utf8Length(std::string_view s) {
    size_t n = 0;
    for (char c : s)
        if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) ++n;
    return n;
}
}  // namespace

CompletionList completions(std::string_view text, size_t caret, Role role, int slotIndex, Lang lang, const BlockLibrary* blocks,
                           const Document* doc) {
    CompletionList res;
    caret = std::min(caret, text.size());
    size_t b = caret;
    while (b > 0 && isIdentChar(text[b - 1])) --b;
    size_t e = caret;
    while (e < text.size() && isIdentChar(text[e])) ++e;
    res.wordBegin = static_cast<int>(b);
    res.wordEnd = static_cast<int>(e);
    // The word an alias is compared with: the same, unless it holds letters beyond ASCII ("lä").
    size_t ab = b, ae = e;
    while (ab > 0 && isAliasChar(text[ab - 1])) --ab;
    while (ae < text.size() && isAliasChar(text[ae])) ++ae;
    const std::string_view word = text.substr(ab, caret - ab);
    const bool beyondAscii = ab != b || ae != e;  // no real name holds such a letter: only aliases then
    const std::string_view typed = text.substr(b, caret - b);
    // two letters at least, and not the tail of a number like 2e5
    const bool byName = !beyondAscii && typed.size() >= 2 && isIdentStart(typed[0]);
    const bool byAlias = doc != nullptr && utf8Length(word) >= 2 && isLetterByte(word[0]);
    if (!byName && !byAlias) return res;

    std::vector<Candidate> cands;
    for (int i = 0; byName && i < kReferenceCatalogSize; ++i) {
        const ReferenceInfo& r = kReferenceCatalog[i];
        if (!referenceAllowedInRole(r, role)) continue;
        std::vector<Candidate> names;
        expandNames(r, slotIndex, i, names);
        for (auto& c : names)
            if (c.name.size() >= typed.size() && c.name.compare(0, typed.size(), typed) == 0) cands.push_back(std::move(c));
    }
    if (byName && blocks) {
        int order = kReferenceCatalogSize;
        for (const BlockDef& d : blocks->blocks())
            if (((d.roles >> static_cast<int>(role)) & 1) != 0 && d.id.size() >= typed.size() && d.id.compare(0, typed.size(), typed) == 0)
                cands.push_back({d.id, nullptr, order++, &d});
    }
    std::stable_sort(cands.begin(), cands.end(), [](const Candidate& a, const Candidate& c) {
        if (a.name.size() != c.name.size()) return a.name.size() < c.name.size();
        return a.order < c.order;
    });
    // Aliases behind the real names, knobs before macros.
    std::vector<std::pair<std::string, const ReferenceInfo*>> aliased;
    if (byAlias) {
        const std::string folded = foldCase(word);
        std::vector<ParamRef> refs;
        for (int k : usedKnobs(*doc)) refs.push_back({ParamKind::Knob, k});
        for (int m = 0; m < kNumMacros; ++m) refs.push_back({ParamKind::Macro, m});
        for (const ParamRef& p : refs) {
            const ReferenceInfo* r = findReference(paramId(p).c_str());
            const std::string alias = paramAlias(*doc, p, lang);
            if (!r || alias.empty() || !referenceAllowedInRole(*r, role) || !aliasMatches(alias, folded)) continue;
            const std::string id = paramId(p);
            if (std::none_of(cands.begin(), cands.end(), [&](const Candidate& x) { return x.name == id; })) aliased.push_back({id, r});
        }
    }
    const bool bracketFollows = e < text.size() && text[e] == '(';
    if (aliased.empty() && cands.size() == 1 && cands[0].name == typed && ((cands[0].ref && !isCallKind(*cands[0].ref)) || bracketFollows))
        return res;  // nothing to add
    for (const auto& a : aliased) cands.push_back({a.first, a.second, 0});
    if (beyondAscii) {
        res.wordBegin = static_cast<int>(ab);
        res.wordEnd = static_cast<int>(ae);
    }
    for (const auto& c : cands) {
        Completion x;
        x.name = c.name;
        x.ref = c.ref;
        if (c.block) {
            x.kind = SyntaxKind::Function;
            x.isCall = true;
            x.sig = blockSignature(*c.block);
            x.shortText = c.block->tooltip.in(lang);
            x.insert = blockDefaultCall(*c.block);
            res.items.push_back(std::move(x));
            continue;
        }
        x.kind = kindOf(*c.ref);
        x.isCall = isCallKind(*c.ref);
        x.sig = isCallKind(*c.ref) ? sigOf(*c.ref, lang) : c.name;
        x.shortText = shortOf(*c.ref, lang);
        if (const auto p = paramRefOfWord(c.name); p && doc)
            if (const std::string alias = paramAlias(*doc, *p, lang); !alias.empty()) x.shortText = alias;
        res.items.push_back(std::move(x));
    }
    return res;
}

TextEdit applyCompletion(std::string_view text, const CompletionList& list, const Completion& c) {
    const size_t b = static_cast<size_t>(list.wordBegin), e = std::min(static_cast<size_t>(list.wordEnd), text.size());
    TextEdit out;
    const bool bracketFollows = e < text.size() && text[e] == '(';
    // A block's whole call replaces the word; with brackets already there only the name is completed.
    const bool whole = !c.insert.empty() && !bracketFollows;
    out.text = std::string(text.substr(0, b)) + (whole ? c.insert : c.name);
    out.caret = out.text.size();
    if (c.isCall && !whole && !bracketFollows) {
        out.text += "()";
        const ReferenceInfo* ref = findReference(c.name.c_str());
        out.caret = out.text.size() - (ref && ref->arity == 0 ? 0 : 1);  // noise(): nothing to type inside
    }
    out.text += std::string(text.substr(e));
    return out;
}

// ---------------------------------------------------------------- argument hint, words

namespace {
struct Frame {
    const ReferenceInfo* call;  // both null for a plain grouping bracket
    const BlockDef* block;
    int commas = 0;
};

// The identifier that ends right before position `end` (spaces skipped), as a reference entry; null if none.
Frame callBefore(std::string_view t, size_t end, const BlockLibrary* blocks) {
    while (end > 0 && isSpace(t[end - 1])) --end;
    size_t b = end;
    while (b > 0 && isIdentChar(t[b - 1])) --b;
    if (b == end || !isIdentStart(t[b])) return {nullptr, nullptr};
    const std::string w(t.substr(b, end - b));
    const ReferenceInfo* r = findReference(w.c_str());
    if (r) return {isCallKind(*r) ? r : nullptr, nullptr};
    return {nullptr, blocks ? blocks->get(w) : nullptr};
}

const BlockDef* blockNamed(std::string_view word, const BlockLibrary* blocks) {
    return blocks && !findReference(std::string(word).c_str()) ? blocks->get(word) : nullptr;
}
}  // namespace

std::optional<ArgumentHint> argumentHint(std::string_view text, size_t caret, const BlockLibrary* blocks, Lang lang) {
    caret = std::min(caret, text.size());
    std::vector<Frame> stack;
    for (size_t i = 0; i < caret; ++i) {
        const char c = text[i];
        if (c == '(') stack.push_back(callBefore(text, i, blocks));
        else if (c == ')') { if (!stack.empty()) stack.pop_back(); }
        else if (c == ',') { if (!stack.empty()) ++stack.back().commas; }
    }
    for (auto it = stack.rbegin(); it != stack.rend(); ++it) {
        if (!it->call && !it->block) continue;
        ArgumentHint h;
        h.ref = it->call;
        h.block = it->block;
        h.sig = it->call ? std::string(sigOf(*it->call, lang)) : blockSignature(*it->block);
        h.argIndex = it->commas;
        // Arguments inside the signature: "name(a, b, c)", split at the commas of the outer bracket.
        const size_t open = h.sig.find('(');
        if (open != std::string::npos) {
            size_t start = open + 1;
            int idx = 0;
            for (size_t p = open + 1; p <= h.sig.size(); ++p) {
                if (p == h.sig.size() || h.sig[p] == ',' || h.sig[p] == ')') {
                    size_t a = start, z = p;
                    while (a < z && h.sig[a] == ' ') ++a;
                    if (idx == h.argIndex && z > a) { h.argBegin = static_cast<int>(a); h.argEnd = static_cast<int>(z); }
                    ++idx;
                    start = p + 1;
                    if (p < h.sig.size() && h.sig[p] == ')') break;
                }
            }
        }
        return h;
    }
    return std::nullopt;
}

WordRange wordRangeAt(std::string_view t, size_t pos) {
    pos = std::min(pos, t.size());
    size_t b = pos, e = pos;
    while (b > 0 && isIdentChar(t[b - 1])) --b;
    while (e < t.size() && isIdentChar(t[e])) ++e;
    return {static_cast<int>(b), static_cast<int>(e)};
}

std::optional<HoverHelp> hoverHelp(std::string_view text, size_t pos, Lang lang, const BlockLibrary* blocks, const Document* doc) {
    const WordRange w = wordRangeAt(text, pos);
    if (w.empty()) return std::nullopt;
    const std::string word(text.substr(static_cast<size_t>(w.begin), static_cast<size_t>(w.end - w.begin)));
    const ReferenceInfo* r = findReference(word.c_str());
    if (const BlockDef* d = blockNamed(word, blocks))
        return HoverHelp{blockSignature(*d), d->tooltip.in(lang), "", "block/" + d->id + ".md"};
    if (!r) return std::nullopt;
    HoverHelp h{sigOf(*r, lang), shortOf(*r, lang), lang == Lang::De ? r->unitDe : r->unitEn, referencePageFile(word)};
    if (const auto p = paramRefOfWord(word); p && doc) {
        h.param = p;
        h.alias = paramAlias(*doc, *p, lang);
        h.value = paramShownValue(*doc, *p);
    }
    return h;
}

std::string helpPageOfWord(std::string_view word, const BlockLibrary* blocks) {
    if (const BlockDef* d = blockNamed(word, blocks)) return "block/" + d->id + ".md";
    return referencePageFile(word);
}

std::string helpPageAtCaret(std::string_view text, size_t caret, const BlockLibrary* blocks) {
    const WordRange w = wordRangeAt(text, caret);
    if (!w.empty()) {
        const std::string page = helpPageOfWord(text.substr(static_cast<size_t>(w.begin), static_cast<size_t>(w.end - w.begin)), blocks);
        if (!page.empty()) return page;
    }
    if (const auto h = argumentHint(text, caret, blocks)) return h->block ? "block/" + h->block->id + ".md" : referencePageFile(h->ref->name);
    return {};
}

// ---------------------------------------------------------------- panel

std::vector<PanelGroup> panelGroups(Role role, Lang lang, std::string_view query) {
    const std::string q = lower(query);
    std::vector<PanelGroup> out;
    PanelGroup rest;
    rest.allowed = false;
    auto matches = [&](const ReferenceInfo& r, const ReferenceGroup& g) {
        if (q.empty()) return true;
        const std::string hay = lower(std::string(r.name) + " " + r.display + " " + sigOf(r, lang) + " " + shortOf(r, lang) + " " + (lang == Lang::De ? g.nameDe : g.nameEn));
        return hay.find(q) != std::string::npos;
    };
    for (int gi = 0; gi < kReferenceGroupCount; ++gi) {
        const ReferenceGroup& g = kReferenceGroups[gi];
        PanelGroup pg;
        pg.key = g.key;
        pg.title = lang == Lang::De ? g.nameDe : g.nameEn;
        for (int i = 0; i < kReferenceCatalogSize; ++i) {
            const ReferenceInfo& r = kReferenceCatalog[i];
            if (std::strcmp(r.group, g.key) != 0 || !matches(r, g)) continue;
            (referenceAllowedInRole(r, role) ? pg.rows : rest.rows).push_back(&r);
        }
        if (!pg.rows.empty()) out.push_back(std::move(pg));
    }
    if (!rest.rows.empty()) out.push_back(std::move(rest));
    return out;
}

Insertion panelInsertion(const ReferenceInfo& r) {
    if (isCallKind(r)) return {std::string(r.name) + "()", r.arity == 0 ? 0 : 1};  // noise(): nothing to type inside
    const std::string n = r.name;
    if (n == "k" || n == "m" || n == "s" || n == "morph") return {n + "1", 0};
    return {n, 0};
}

}  // namespace sqn
