// Help while typing a formula (SPEC-oberflaeche section 4), JUCE-free so that the core tests cover it on every platform:
// syntax colours, completion by role, argument hint, the word behind hover/F1/Cmd-click and the rows of the "Funktionen" panel.
// Every name and text comes from core/reference/functions.json (generated reference_catalog.h). The role tables are the
// `roles` field of that file; reference_test checks them against the formula checker, so this code never keeps a second copy.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "blocks.h"
#include "param_alias.h"
#include "reference_catalog.h"
#include "ui_logic.h"

namespace sqn {

// ---- syntax colours (theme tokens syntax*)
enum class SyntaxKind { Plain, Function, Stateful, Input, Knob, Constant, Number, Operator, Comment };

struct SyntaxSpan {
    int begin = 0, end = 0;  // bytes of the text, [begin, end)
    SyntaxKind kind = SyntaxKind::Plain;
};
// Spans in text order for everything that is not white space. Never throws, works on unfinished text. `Comment` is never
// produced: the language has no comments in version 1 (SPEC-formelsprache), the theme token exists for later.
std::vector<SyntaxSpan> syntaxSpans(std::string_view text);

// ---- roles
// True when the reference entry may be used in a slot of this role (the `roles` field of functions.json).
bool referenceAllowedInRole(const ReferenceInfo& r, Role role);
// Name of a role as the catalogue writes it ("Osc" ... "NoteIndex").
const char* catalogRoleName(Role role);
std::vector<Role> referenceRoles(const ReferenceInfo& r);  // all roles in which the entry is allowed

// ---- completion
struct Completion {
    std::string name;       // as inserted, e.g. "clamp", "k12", "morph3"
    std::string sig;        // from the reference, e.g. "clamp(x, lo, hi)"; inputs show their display form
    std::string shortText;  // the one-liner in the language
    SyntaxKind kind = SyntaxKind::Plain;
    bool isCall = false;    // function or stateful operator: brackets are added
    const ReferenceInfo* ref = nullptr;  // null for a block
    std::string insert;  // what replaces the word; empty = `name` (a function gets its brackets). A block: its call with defaults
};
struct CompletionList {
    int wordBegin = 0, wordEnd = 0;  // the word the caret is in (bytes): what a choice replaces
    std::vector<Completion> items;   // empty = no popup
};
// Candidates for the word left of `caret`: at least two letters, the word starts with a letter (not in the middle of a number),
// only entries that are allowed in `role`. `slotIndex` is the 0-based index of the slot: only s1..s<slotIndex> are offered
// (a slot reads only slots below it). Prefix match, shorter names first, then the order of the reference.
// Blocks of `blocks` that fit the role are offered like functions (SPEC-bausteine F8): choosing one inserts its call.
// With `doc`, a knob or macro the person renamed is also found by its alias (from the start of the alias or of a word in it,
// ignoring case) and shows it as its text; the choice inserts the id. Only knobs that are in use, all macros. Matches on the
// real names come first.
CompletionList completions(std::string_view text, size_t caret, Role role, int slotIndex, Lang lang, const BlockLibrary* blocks = nullptr,
                           const Document* doc = nullptr);

struct TextEdit {
    std::string text;
    size_t caret = 0;
};
// The text after choosing `c`: the word is replaced; a function gets its brackets with the caret between them
// (no new brackets when a "(" follows already).
TextEdit applyCompletion(std::string_view text, const CompletionList& list, const Completion& c);

// ---- argument hint
struct ArgumentHint {
    std::string sig;      // "clamp(x, lo, hi)"
    int argBegin = -1;    // byte range of the due argument inside sig, -1 when the caret is behind the last argument
    int argEnd = -1;
    int argIndex = 0;     // 0-based
    const ReferenceInfo* ref = nullptr;  // null for a block
    const BlockDef* block = nullptr;
};
// The call the caret is inside of: the innermost open bracket that belongs to a function or stateful operator
// (plain grouping brackets are skipped, so `clamp(x * (1 + |` still shows clamp).
// `lang` chooses the argument names of the signature.
std::optional<ArgumentHint> argumentHint(std::string_view text, size_t caret, const BlockLibrary* blocks = nullptr, Lang lang = Lang::De);

// ---- the word under hover, caret or click
struct WordRange {
    int begin = 0, end = 0;
    bool empty() const { return end <= begin; }
};
WordRange wordRangeAt(std::string_view text, size_t pos);  // a position just behind a word counts for that word
// What hover shows for the word at `pos`: signature, one-liner, unit (may be empty) and the help page. Same data as
// referenceTooltip, plus the unit. Empty when the word is not part of the language.
struct HoverHelp {
    std::string sig, shortText, unit, page;
    // Only with a document, when the word is a knob or a macro (k1, m1):
    std::optional<ParamRef> param;
    std::string alias;   // empty = not renamed
    float value = 0.0f;  // as the control shows it
};
// A block of `blocks` shows its call, its tooltip and the page "block/<id>.md" (made from the block file by the UI).
std::optional<HoverHelp> hoverHelp(std::string_view text, size_t pos, Lang lang, const BlockLibrary* blocks = nullptr,
                                   const Document* doc = nullptr);
// Help page of a word: "reference/<name>.md", "block/<id>.md", or empty.
std::string helpPageOfWord(std::string_view word, const BlockLibrary* blocks = nullptr);
// Help target for F1: the reference entry of the word at the caret, else of the call the caret is inside of. Empty when none.
std::string helpPageAtCaret(std::string_view text, size_t caret, const BlockLibrary* blocks = nullptr);

// ---- the "Funktionen" panel
struct PanelGroup {
    std::string key;    // group key of functions.json; empty = the entries that do not apply to the role
    std::string title;  // group name in the language; empty for the "does not apply" section (the UI names it)
    bool allowed = true;
    std::vector<const ReferenceInfo*> rows;
};
// Applicable entries by group (order of functions.json), then one section of entries that do not apply to `role` (greyed out
// in the UI). `query` (case-insensitive, may be empty) filters by name, signature, one-liner and group name.
std::vector<PanelGroup> panelGroups(Role role, Lang lang, std::string_view query);
// What a click in the panel inserts: functions "name()" with the caret one before the end, k/m/s/morph the first name (k1).
struct Insertion {
    std::string text;
    int caretFromEnd = 0;
};
Insertion panelInsertion(const ReferenceInfo& r);

}  // namespace sqn
