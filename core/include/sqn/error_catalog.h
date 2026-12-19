#pragma once
// GENERATED from core/errors/errors.json by core/tools/gen_errors.py. Do not edit by hand.
#include <cstdint>

namespace sqn {

enum class ErrorId : uint16_t {
    UnknownCharacter = 1,  // SQN-P001
    SingleEqualsOrBang = 2,  // SQN-P002
    WrongBracketKind = 3,  // SQN-P003
    NumberMissingDigits = 4,  // SQN-P004
    NumberNoLeadingDigit = 5,  // SQN-P005
    NumberTooLarge = 6,  // SQN-P006
    FormulaEmpty = 7,  // SQN-P007
    UnexpectedComma = 8,  // SQN-P008
    MissingClosingBracket = 9,  // SQN-P009
    UnexpectedClosingBracket = 10,  // SQN-P010
    FormulaEndsTooEarly = 11,  // SQN-P011
    ExpectedOperator = 12,  // SQN-P012
    ExpectedValue = 13,  // SQN-P013
    UnknownName = 14,  // SQN-P014
    UnknownFunction = 15,  // SQN-P015
    WrongArgumentCount = 16,  // SQN-P016
    FunctionNeedsBrackets = 17,  // SQN-P017
    SourceTooLong = 18,  // SQN-P018
    FormulaTooManyParts = 19,  // SQN-P019
    NestedTooDeep = 20,  // SQN-P020
    SlotReadsForward = 21,  // SQN-P021
    TooManyValues = 22,  // SQN-P022
    TooManyIntermediateValues = 23,  // SQN-P023
    ChainedComparison = 24,  // SQN-P024
    InputNotAllowed = 25,  // SQN-P025
    TooManyStateful = 26,  // SQN-P026
    PatchSlotCount = 27,  // SQN-P027
    DuplicateRole = 28,  // SQN-P028
    NoOscSlot = 29,  // SQN-P029
    BadPitchSource = 30,  // SQN-P030
    BadOversampling = 31,  // SQN-P031
    DelayMemoryTooLarge = 32,  // SQN-P032
};

struct ErrorInfo {
    ErrorId id;
    const char* code;       // stable ID, e.g. "SQN-P014"
    const char* name;
    const char* params;     // placeholder names in the order of Diagnostic::args, separated by '|'
    const char* titleDe;
    const char* titleEn;
    const char* messageDe;  // template with {param} placeholders
    const char* messageEn;
    const char* exampleFormula;  // nullptr when the example is built by the test (exampleGen) or defensive
    const char* exampleGen;      // key of a test-built example, or nullptr
    int exampleSlot;             // 1-based slot the example formula is compiled in (0 = any)
    const char* exampleRole;     // role of that slot, or nullptr
    const char* exampleArgs;     // expected Diagnostic::args, separated by '|'
    bool defensive;              // safety net that cannot trigger with the current limits
};

inline constexpr ErrorInfo kErrorCatalog[] = {
    {ErrorId::UnknownCharacter, "SQN-P001", "unknown_character", "char",
     "Unbekanntes Zeichen", "Unknown character",
     "Unbekanntes Zeichen '{char}'",
     "Unknown character '{char}'",
     "t $ 2", nullptr, 0, nullptr, "$", false},
    {ErrorId::SingleEqualsOrBang, "SQN-P002", "single_equals_or_bang", "char",
     "Einzelnes = oder !", "Single = or !",
     "Ein einzelnes '{char}' ist nicht erlaubt. Zum Vergleichen nimmst du '==' oder '!='",
     "A single '{char}' is not allowed. Use '==' or '!=' to compare",
     "1 = 2", nullptr, 0, nullptr, "=", false},
    {ErrorId::WrongBracketKind, "SQN-P003", "wrong_bracket_kind", "char",
     "Falsche Klammerart", "Wrong kind of bracket",
     "Nur runde Klammern ( ) sind erlaubt, nicht '{char}'",
     "Only round brackets ( ) are allowed, not '{char}'",
     "[t]", nullptr, 0, nullptr, "[", false},
    {ErrorId::NumberMissingDigits, "SQN-P004", "number_missing_digits", "",
     "Ziffern nach dem Dezimalpunkt fehlen", "Digits missing after the decimal point",
     "Nach dem Dezimalpunkt fehlen Ziffern, zum Beispiel 1.0",
     "A number needs digits after the decimal point, for example 1.0",
     "1. * t", nullptr, 0, nullptr, "", false},
    {ErrorId::NumberNoLeadingDigit, "SQN-P005", "number_no_leading_digit", "",
     "Zahl beginnt mit einem Punkt", "Number starts with a point",
     "Eine Zahl muss mit einer Ziffer beginnen, zum Beispiel 0.5",
     "A number must start with a digit, for example 0.5",
     ".5 * t", nullptr, 0, nullptr, "", false},
    {ErrorId::NumberTooLarge, "SQN-P006", "number_too_large", "",
     "Zahl zu groß", "Number too large",
     "Die Zahl ist zu groß",
     "Number is too large",
     "1e999", nullptr, 0, nullptr, "", false},
    {ErrorId::FormulaEmpty, "SQN-P007", "formula_empty", "",
     "Formel ist leer", "Formula is empty",
     "Die Formel ist leer",
     "Formula is empty",
     "", nullptr, 0, nullptr, "", false},
    {ErrorId::UnexpectedComma, "SQN-P008", "unexpected_comma", "",
     "Unerwartetes Komma", "Unexpected comma",
     "Unerwartetes Komma. Der Dezimalpunkt ist '.', das Komma trennt nur Argumente einer Funktion",
     "Unexpected ','. The decimal separator is '.', the comma only separates function arguments",
     "1,5 * t", nullptr, 0, nullptr, "", false},
    {ErrorId::MissingClosingBracket, "SQN-P009", "missing_closing_bracket", "",
     "Schließende Klammer fehlt", "Closing bracket missing",
     "Die schließende Klammer ')' fehlt",
     "Missing closing bracket ')'",
     "(1 + 2", nullptr, 0, nullptr, "", false},
    {ErrorId::UnexpectedClosingBracket, "SQN-P010", "unexpected_closing_bracket", "",
     "Überzählige schließende Klammer", "Unexpected closing bracket",
     "Eine schließende Klammer ')' steht an der falschen Stelle",
     "A closing bracket ')' is in the wrong place",
     "1 + 2)", nullptr, 0, nullptr, "", false},
    {ErrorId::FormulaEndsTooEarly, "SQN-P011", "formula_ends_too_early", "",
     "Formel endet zu früh", "Formula ends too early",
     "Die Formel endet zu früh. Es fehlt ein Wert",
     "Formula ends too early. A value is missing",
     "1 +", nullptr, 0, nullptr, "", false},
    {ErrorId::ExpectedOperator, "SQN-P012", "expected_operator", "",
     "Rechenzeichen fehlt", "Operator missing",
     "Vor dieser Stelle fehlt ein Rechenzeichen",
     "Expected an operator before this",
     "1 2", nullptr, 0, nullptr, "", false},
    {ErrorId::ExpectedValue, "SQN-P013", "expected_value", "",
     "Wert fehlt", "Value missing",
     "Hier fehlt eine Zahl, ein Eingang oder eine Funktion",
     "Expected a number, an input or a function",
     "1 + * 2", nullptr, 0, nullptr, "", false},
    {ErrorId::UnknownName, "SQN-P014", "unknown_name", "name",
     "Unbekannter Name", "Unknown name",
     "Der Name '{name}' ist unbekannt",
     "Unknown name '{name}'",
     "foo", nullptr, 0, nullptr, "foo", false},
    {ErrorId::UnknownFunction, "SQN-P015", "unknown_function", "name",
     "Unbekannte Funktion", "Unknown function",
     "Die Funktion '{name}' ist unbekannt",
     "Unknown function '{name}'",
     "foo(t)", nullptr, 0, nullptr, "foo", false},
    {ErrorId::WrongArgumentCount, "SQN-P016", "wrong_argument_count", "name|count",
     "Falsche Anzahl Argumente", "Wrong number of arguments",
     "Falsche Anzahl Argumente bei {name}: erwartet werden {count}",
     "Wrong number of arguments for {name}: expected {count}",
     "sin(t, t)", nullptr, 0, nullptr, "sin|1", false},
    {ErrorId::FunctionNeedsBrackets, "SQN-P017", "function_needs_brackets", "name",
     "Funktion ohne Klammern", "Function without brackets",
     "{name} braucht Klammern: {name}(...)",
     "{name} needs brackets: {name}(...)",
     "sin", nullptr, 0, nullptr, "sin", false},
    {ErrorId::SourceTooLong, "SQN-P018", "source_too_long", "limit",
     "Formeltext zu lang", "Formula text too long",
     "Der Formeltext ist zu lang (Grenze: {limit} Zeichen)",
     "Formula text is too long (limit {limit} characters)",
     nullptr, "source_4097_chars", 0, nullptr, "4096", false},
    {ErrorId::FormulaTooManyParts, "SQN-P019", "formula_too_many_parts", "limit",
     "Formel hat zu viele Teile", "Formula has too many parts",
     "Die Formel ist zu lang (Grenze: {limit} Teile)",
     "Formula is too long (limit {limit} parts)",
     nullptr, "sum_of_200_terms", 0, nullptr, "256", false},
    {ErrorId::NestedTooDeep, "SQN-P020", "nested_too_deep", "limit",
     "Formel zu tief verschachtelt", "Formula nested too deeply",
     "Die Formel ist zu tief verschachtelt (Grenze: {limit} Ebenen)",
     "Formula is nested too deeply (limit {limit} levels)",
     nullptr, "nested_40_brackets", 0, nullptr, "32", false},
    {ErrorId::SlotReadsForward, "SQN-P021", "slot_reads_forward", "slot|target",
     "Slot liest nach vorn", "Slot reads forward",
     "Slot {slot} kann Slot {target} nicht lesen. Ein Slot liest nur Slots unter seiner Nummer",
     "Slot {slot} cannot read slot {target}. A slot can only read slots below its number",
     "s3", nullptr, 3, nullptr, "3|3", false},
    {ErrorId::TooManyValues, "SQN-P022", "too_many_values", "",
     "Zu viele verschiedene Werte", "Too many different values",
     "Die Formel braucht zu viele verschiedene Werte (Zahlen und Eingänge)",
     "Formula uses too many different values",
     nullptr, nullptr, 0, nullptr, "", true},
    {ErrorId::TooManyIntermediateValues, "SQN-P023", "too_many_intermediate_values", "",
     "Zu viele Zwischenwerte", "Too many intermediate values",
     "Die Formel braucht zu viele Zwischenwerte",
     "Formula needs too many intermediate values",
     nullptr, nullptr, 0, nullptr, "", true},
    {ErrorId::ChainedComparison, "SQN-P024", "chained_comparison", "",
     "Verkettete Vergleiche", "Chained comparisons",
     "Vergleiche lassen sich nicht verketten. Nimm Klammern oder select()",
     "Comparisons cannot be chained. Use brackets or select()",
     "1 < 2 < 3", nullptr, 0, nullptr, "", false},
    {ErrorId::InputNotAllowed, "SQN-P025", "input_not_allowed", "name|role",
     "Eingang in dieser Rolle nicht lesbar", "Input not readable in this role",
     "'{name}' kann nur in {role}-Slots gelesen werden",
     "'{name}' can only be read in {role} slots",
     "ph", nullptr, 0, "Shaper", "ph|Osc", false},
    {ErrorId::TooManyStateful, "SQN-P026", "too_many_stateful", "limit",
     "Zu viele Operatoren mit Gedächtnis", "Too many operators with memory",
     "Ein Slot darf höchstens {limit} Operatoren mit Gedächtnis haben (integ, delay, smooth, hold)",
     "A slot can use at most {limit} operators with memory (integ, delay, smooth, hold)",
     nullptr, "17_integ", 0, nullptr, "16", false},
    {ErrorId::PatchSlotCount, "SQN-P027", "patch_slot_count", "max",
     "Ungültige Slot-Anzahl", "Invalid number of slots",
     "Ein Patch braucht 1 bis {max} Slots",
     "A patch needs 1 to {max} slots",
     nullptr, "patch_9_slots", 0, nullptr, "8", false},
    {ErrorId::DuplicateRole, "SQN-P028", "duplicate_role", "role",
     "Rolle doppelt", "Role used twice",
     "Pro Patch gibt es nur einen {role}-Slot",
     "Only one {role} slot per patch",
     nullptr, "patch_two_amp", 0, nullptr, "Amp", false},
    {ErrorId::NoOscSlot, "SQN-P029", "no_osc_slot", "",
     "Kein Osc-Slot", "No Osc slot",
     "Ein Patch braucht mindestens einen Osc-Slot",
     "A patch needs at least one Osc slot",
     nullptr, "patch_no_osc", 0, nullptr, "", false},
    {ErrorId::BadPitchSource, "SQN-P030", "bad_pitch_source", "",
     "Ungültige Tonhöhen-Quelle", "Invalid pitch source",
     "Die Tonhöhen-Quelle eines Osc-Slots muss ein Pitch-Slot mit niedrigerer Nummer sein",
     "The pitch source of an Osc slot must be a Pitch slot with a lower slot number",
     nullptr, "patch_pitch_source_forward", 0, nullptr, "", false},
    {ErrorId::BadOversampling, "SQN-P031", "bad_oversampling", "",
     "Ungültige Überabtastung", "Invalid oversampling",
     "Überabtastung ist 1, 2, 4 oder 8 und gilt nur in Shaper-Slots",
     "Oversampling is 1, 2, 4 or 8 and only works in Shaper slots",
     nullptr, "patch_osc_oversampling", 0, nullptr, "", false},
    {ErrorId::DelayMemoryTooLarge, "SQN-P032", "delay_memory_too_large", "",
     "Delay-Speicher zu groß", "Delay memory too large",
     "Die Delays dieses Patches brauchen zu viel Speicher. Nimm weniger Delays oder setze sie in Slots mit langsamer Rechenrate",
     "The delays of this patch need too much memory. Use fewer delay operators or put them in control-rate slots",
     nullptr, "patch_14_delays", 0, nullptr, "", false},
};

inline constexpr int kErrorCatalogSize = static_cast<int>(sizeof(kErrorCatalog) / sizeof(kErrorCatalog[0]));

}  // namespace sqn
