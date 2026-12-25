#pragma once
// GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand.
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
    PatchTooExpensive = 33,  // SQN-P033
    VoicesLimited = 34,  // SQN-P034
    NoteIndexInput = 35,  // SQN-P035
    NodeUnitMismatch = 36,  // SQN-P036
    NodeNotReadable = 37,  // SQN-P037
    MorphFormMismatch = 38,  // SQN-P038
    MorphControlInvalid = 39,  // SQN-P039
    AmpNoRelease = 40,  // SQN-P040
    FastRateOnly = 41,  // SQN-P041
    BlockWrongRole = 42,  // SQN-P042
    BlockCopyInvalid = 43,  // SQN-P043
    BlockRaisesRate = 44,  // SQN-P044
    CmdSlotNotFound = 1001,  // SQN-C001
    CmdIndexOutOfRange = 1002,  // SQN-C002
    CmdSlotLimit = 1003,  // SQN-C003
    CmdBadOversamplingValue = 1004,  // SQN-C004
    CmdOptionNotForRole = 1005,  // SQN-C005
    CmdBadPitchSource = 1006,  // SQN-C006
    CmdChainForwardRead = 1007,  // SQN-C007
    CmdNameTooLong = 1008,  // SQN-C008
    CmdNameBadChars = 1009,  // SQN-C009
    CmdValueNotFinite = 1010,  // SQN-C010
    CmdValueOutOfRange = 1011,  // SQN-C011
    CmdParamIndex = 1012,  // SQN-C012
    CmdFormulaTooLong = 1013,  // SQN-C013
    CmdConstantNotFound = 1014,  // SQN-C014
    CmdBadConstantOrdinal = 1015,  // SQN-C015
    CmdKnobAlreadyBound = 1016,  // SQN-C016
    CmdConstantAlreadyBound = 1017,  // SQN-C017
    CmdBusy = 1018,  // SQN-C018
    CmdBadDocument = 1019,  // SQN-C019
    CmdBatchTooLarge = 1020,  // SQN-C020
    CmdSlotReferenced = 1021,  // SQN-C021
    CmdBadRange = 1022,  // SQN-C022
    CmdMacroRangeFixed = 1023,  // SQN-C023
    CmdConstantWouldBeLost = 1024,  // SQN-C024
    CmdNodeSourceMissing = 1025,  // SQN-C025
    CmdNodeSourceOrder = 1026,  // SQN-C026
    CmdSlotReadByNode = 1027,  // SQN-C027
    CmdBlockKnobs = 1028,  // SQN-C028
    CmdBlockVersion = 1029,  // SQN-C029
    CmdTooManyBlocks = 1030,  // SQN-C030
    FFileTooLarge = 2001,  // SQN-F001
    FNotJson = 2002,  // SQN-F002
    FBadUtf8 = 2003,  // SQN-F003
    FTooDeep = 2004,  // SQN-F004
    FTooManyValues = 2005,  // SQN-F005
    FDuplicateKey = 2006,  // SQN-F006
    FNumberRange = 2007,  // SQN-F007
    FNotAPatch = 2008,  // SQN-F008
    FVersionBad = 2009,  // SQN-F009
    FVersionNewer = 2010,  // SQN-F010
    FLanguageNewer = 2011,  // SQN-F011
    FMissingField = 2012,  // SQN-F012
    FWrongType = 2013,  // SQN-F013
    FBadValue = 2014,  // SQN-F014
    FUnknownField = 2015,  // SQN-F015
    FMigrationFailed = 2016,  // SQN-F016
    TFileUnreadable = 3001,  // SQN-T001
    TFormatUnknown = 3002,  // SQN-T002
    TRequiredMissing = 3003,  // SQN-T003
    TTokenInvalid = 3004,  // SQN-T004
    TFontUnknown = 3005,  // SQN-T005
    TUnknownEntry = 3006,  // SQN-T006
    TContrastLow = 3007,  // SQN-T007
    TBuiltinInvalid = 3008,  // SQN-T008
    BFileUnreadable = 4001,  // SQN-B001
    BFormatUnknown = 4002,  // SQN-B002
    BFieldInvalid = 4003,  // SQN-B003
    BIdInvalid = 4004,  // SQN-B004
    BParamInvalid = 4005,  // SQN-B005
    BFormulaInvalid = 4006,  // SQN-B006
    BUnknownField = 4007,  // SQN-B007
    BTooltipInvalid = 4008,  // SQN-B008
    RFolderUnavailable = 6001,  // SQN-R001
    RWriteFailed = 6002,  // SQN-R002
    RNameInvalid = 6003,  // SQN-R003
    RNameTaken = 6004,  // SQN-R004
    RTrashFailed = 6005,  // SQN-R005
    RChangedOutside = 6006,  // SQN-R006
    RImportRejected = 6007,  // SQN-R007
    RTooManyFiles = 6008,  // SQN-R008
    RFavouritesUnreadable = 6009,  // SQN-R009
    DiceAllRejected = 5001,  // SQN-D001
    DiceNoRoom = 5002,  // SQN-D002
    DiceNothingToMutate = 5003,  // SQN-D003
    DiceBadSeed = 5004,  // SQN-D004
    DiceOtherVersion = 5005,  // SQN-D005
    McpToken = 7001,  // SQN-M001
    McpOriginOrHost = 7002,  // SQN-M002
    McpTooLarge = 7003,  // SQN-M003
    McpTooMany = 7004,  // SQN-M004
    McpUnknownInstance = 7005,  // SQN-M005
    McpStaleRevision = 7006,  // SQN-M006
    McpPluginBusy = 7007,  // SQN-M007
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
     "Ein einzelnes '{char}' ist nicht erlaubt. Zum Vergleichen nimmst Du '==' oder '!='",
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
     "Überabtastung ist 0 (automatisch), 1, 2, 4 oder 8 und gilt nur in Shaper-Slots",
     "Oversampling is 0 (automatic), 1, 2, 4 or 8 and only works in Shaper slots",
     nullptr, "patch_osc_oversampling", 0, nullptr, "", false},
    {ErrorId::DelayMemoryTooLarge, "SQN-P032", "delay_memory_too_large", "",
     "Delay-Speicher zu groß", "Delay memory too large",
     "Die Delays dieses Patches brauchen zu viel Speicher. Nimm weniger Delays oder setze sie in Slots mit langsamer Rechenrate",
     "The delays of this patch need too much memory. Use fewer delay operators or put them in control-rate slots",
     nullptr, "patch_14_delays", 0, nullptr, "", false},
    {ErrorId::PatchTooExpensive, "SQN-P033", "patch_too_expensive", "",
     "Patch zu rechenintensiv", "Patch too demanding",
     "Dieser Patch ist zu rechenintensiv: Schon eine einzelne Stimme braucht mehr als das ganze Rechenbudget",
     "This patch is too demanding: a single voice alone needs more than the whole compute budget",
     nullptr, "patch_too_expensive", 0, nullptr, "", false},
    {ErrorId::VoicesLimited, "SQN-P034", "voices_limited", "max",
     "Stimmenzahl gesenkt (Rechenlast)", "Voice count lowered (compute load)",
     "Dein Patch ist rechenintensiv: SQN spielt höchstens {max} Stimmen gleichzeitig",
     "Your patch is demanding: SQN plays at most {max} voices at the same time",
     nullptr, "patch_limited", 0, nullptr, "1", false},
    {ErrorId::NoteIndexInput, "SQN-P035", "note_index_input", "name",
     "Note-Index kann das nicht lesen", "Note-Index cannot read this",
     "Ein Note-Index-Slot kann '{name}' nicht lesen",
     "A Note-Index slot cannot read '{name}'",
     "freq", nullptr, 0, "Note-Index", "freq", false},
    {ErrorId::NodeUnitMismatch, "SQN-P036", "node_unit_mismatch", "node|roles",
     "Knoten-Eingänge passen nicht zusammen", "Node inputs do not match",
     "Die Eingänge von {node} passen nicht zusammen: {roles}",
     "The inputs of {node} do not match: {roles}",
     nullptr, "node_unit_mismatch", 0, nullptr, "morph1|Osc, Amp", false},
    {ErrorId::NodeNotReadable, "SQN-P037", "node_not_readable", "name",
     "Knoten hier nicht lesbar", "Node cannot be read here",
     "'{name}' kann hier nicht gelesen werden: Der Knoten fehlt, oder seine Eingänge liegen nicht weit genug links",
     "'{name}' cannot be read here: the node does not exist, or its inputs are not far enough to the left",
     "morph1", nullptr, 0, "Osc", "morph1", false},
    {ErrorId::MorphFormMismatch, "SQN-P038", "morph_form_mismatch", "node",
     "Parameter-Morph: nicht die gleiche Form", "Parameter morph: not the same form",
     "Der Parameter-Morph {node} braucht zwei Slots mit der gleichen Form",
     "The parameter morph {node} needs two slots with the same form",
     nullptr, "morph_form_mismatch", 0, nullptr, "morph1", false},
    {ErrorId::MorphControlInvalid, "SQN-P039", "morph_control_invalid", "node|code",
     "Steuerformel des Knotens ungültig", "Node control formula invalid",
     "Die Steuerformel von {node} ist ungültig ({code})",
     "The control formula of {node} is invalid ({code})",
     nullptr, "morph_control_invalid", 0, nullptr, "morph1|SQN-P025", false},
    {ErrorId::AmpNoRelease, "SQN-P040", "amp_no_release", "",
     "Amp fällt nach dem Loslassen nicht ab", "Amp does not fall after release",
     "Amp fällt nach dem Loslassen nicht ab: Noten klingen bis zu 30 s weiter. Tipp: mit gate oder t_off multiplizieren.",
     "Amp does not fall after release: notes keep sounding for up to 30 s. Tip: multiply by gate or t_off.",
     nullptr, "amp_no_release", 0, nullptr, "", false},
    {ErrorId::FastRateOnly, "SQN-P041", "fast_rate_only", "name|replacement",
     "Nur bei schneller Rechenrate", "Fast compute rate only",
     "'{name}' geht nur in Osc- und Shaper-Slots. Nimm hier '{replacement}'",
     "'{name}' only works in Osc and Shaper slots. Use '{replacement}' here",
     "noise()", nullptr, 0, "Amp", "noise|randstep", false},
    {ErrorId::BlockWrongRole, "SQN-P042", "block_wrong_role", "block|role",
     "Baustein passt nicht zu dieser Rolle", "Block does not fit this role",
     "Der Baustein {block} ist in einem {role}-Slot nicht gültig",
     "The block {block} is not valid in a {role} slot",
     nullptr, "block_wrong_role", 0, nullptr, "heartbeat|Osc", false},
    {ErrorId::BlockCopyInvalid, "SQN-P043", "block_copy_invalid", "block|code",
     "Baustein im Patch ungültig", "Block inside the patch invalid",
     "Die Kopie des Bausteins {block} im Patch ist ungültig ({code})",
     "The copy of the block {block} inside the patch is invalid ({code})",
     nullptr, "block_copy_invalid", 0, nullptr, "heartbeat|SQN-P014", false},
    {ErrorId::BlockRaisesRate, "SQN-P044", "block_raises_rate", "block",
     "Slot rechnet mit Rechenrate „schnell“", "Slot computes at the fast rate",
     "Der Baustein {block} ändert sich zu schnell für die langsame Rechenrate: Der Slot rechnet schnell",
     "The block {block} changes too fast for the slow compute rate: the slot runs fast",
     nullptr, "block_raises_rate", 0, nullptr, "buzz", false},
    {ErrorId::CmdSlotNotFound, "SQN-C001", "cmd_slot_not_found", "slot",
     "Slot nicht gefunden", "Slot not found",
     "Es gibt keinen Slot mit der Kennung {slot}",
     "There is no slot with the ID {slot}",
     nullptr, "slot_missing", 0, nullptr, "99", false},
    {ErrorId::CmdIndexOutOfRange, "SQN-C002", "cmd_index_out_of_range", "index|max",
     "Position außerhalb", "Position out of range",
     "Die Position {index} gibt es nicht, erlaubt sind 0 bis {max}",
     "Position {index} does not exist, allowed are 0 to {max}",
     nullptr, "index_out_of_range", 0, nullptr, "5|1", false},
    {ErrorId::CmdSlotLimit, "SQN-C003", "cmd_slot_limit", "max",
     "Zu viele Slots", "Too many slots",
     "Ein Patch hat höchstens {max} Slots",
     "A patch has at most {max} slots",
     nullptr, "slot_limit", 0, nullptr, "8", false},
    {ErrorId::CmdBadOversamplingValue, "SQN-C004", "cmd_bad_oversampling_value", "value",
     "Ungültige Überabtastung", "Invalid oversampling",
     "Überabtastung {value} gibt es nicht, erlaubt sind 0 (automatisch), 1, 2, 4 und 8",
     "Oversampling {value} does not exist, allowed are 0 (automatic), 1, 2, 4 and 8",
     nullptr, "oversampling_3", 0, nullptr, "3", false},
    {ErrorId::CmdOptionNotForRole, "SQN-C005", "cmd_option_not_for_role", "option|role",
     "Einstellung passt nicht zur Rolle", "Option does not fit the role",
     "Die Einstellung '{option}' gibt es für die Rolle {role} nicht",
     "The option '{option}' does not exist for the role {role}",
     nullptr, "option_wrong_role", 0, nullptr, "oversampling|Osc", false},
    {ErrorId::CmdBadPitchSource, "SQN-C006", "cmd_bad_pitch_source", "slot",
     "Ungültige Tonhöhen-Quelle", "Invalid pitch source",
     "Die Tonhöhen-Quelle von Slot {slot} wäre kein Pitch-Slot links davon",
     "The pitch source of slot {slot} would not be a Pitch slot to its left",
     nullptr, "bad_pitch_source", 0, nullptr, "2", false},
    {ErrorId::CmdChainForwardRead, "SQN-C007", "cmd_chain_forward_read", "slot",
     "Slot liest nach rechts", "Slot reads to the right",
     "Slot {slot} würde einen Slot rechts von sich lesen. Slots lesen nur nach links",
     "Slot {slot} would read a slot to its right. Slots only read to the left",
     nullptr, "chain_forward_read", 0, nullptr, "2", false},
    {ErrorId::CmdNameTooLong, "SQN-C008", "cmd_name_too_long", "max",
     "Name zu lang", "Name too long",
     "Der Name darf höchstens {max} Zeichen haben",
     "The name can have at most {max} characters",
     nullptr, "name_too_long", 0, nullptr, "14", false},
    {ErrorId::CmdNameBadChars, "SQN-C009", "cmd_name_bad_chars", "",
     "Ungültiges Zeichen im Namen", "Invalid character in name",
     "Der Name enthält ein Steuerzeichen",
     "The name contains a control character",
     nullptr, "name_bad_chars", 0, nullptr, "", false},
    {ErrorId::CmdValueNotFinite, "SQN-C010", "cmd_value_not_finite", "",
     "Wert keine Zahl", "Value is not a number",
     "Der Wert ist keine endliche Zahl",
     "The value is not a finite number",
     nullptr, "value_nan", 0, nullptr, "", false},
    {ErrorId::CmdValueOutOfRange, "SQN-C011", "cmd_value_out_of_range", "min|max",
     "Wert außerhalb des Bereichs", "Value out of range",
     "Der Wert muss zwischen {min} und {max} liegen",
     "The value must be between {min} and {max}",
     nullptr, "value_range", 0, nullptr, "0|1", false},
    {ErrorId::CmdParamIndex, "SQN-C012", "cmd_param_index", "index",
     "Regler oder Macro gibt es nicht", "No such knob or macro",
     "Regler oder Macro Nummer {index} gibt es nicht",
     "Knob or macro number {index} does not exist",
     nullptr, "param_index", 0, nullptr, "9", false},
    {ErrorId::CmdFormulaTooLong, "SQN-C013", "cmd_formula_too_long", "max",
     "Formeltext zu lang", "Formula text too long",
     "Der Formeltext darf höchstens {max} Bytes haben",
     "The formula text can have at most {max} bytes",
     nullptr, "formula_too_long", 0, nullptr, "16384", false},
    {ErrorId::CmdConstantNotFound, "SQN-C014", "cmd_constant_not_found", "id",
     "Konstante nicht gefunden", "Constant not found",
     "Es gibt keine Konstante mit der Kennung {id}",
     "There is no constant with the ID {id}",
     nullptr, "constant_missing", 0, nullptr, "42", false},
    {ErrorId::CmdBadConstantOrdinal, "SQN-C015", "cmd_bad_constant_ordinal", "ordinal|count",
     "Konstante nicht in der Formel", "Constant not in the formula",
     "Die Formel hat keine Konstante Nummer {ordinal}, sie enthält {count}",
     "The formula has no constant number {ordinal}, it contains {count}",
     nullptr, "constant_ordinal", 0, nullptr, "3|2", false},
    {ErrorId::CmdKnobAlreadyBound, "SQN-C016", "cmd_knob_already_bound", "knob",
     "Regler schon belegt", "Knob already bound",
     "Regler k{knob} ist schon einer anderen Konstante zugeordnet",
     "Knob k{knob} is already bound to another constant",
     nullptr, "knob_bound", 0, nullptr, "1", false},
    {ErrorId::CmdConstantAlreadyBound, "SQN-C017", "cmd_constant_already_bound", "ordinal",
     "Konstante schon zugeordnet", "Constant already bound",
     "Konstante Nummer {ordinal} dieses Slots hat schon einen Regler",
     "Constant number {ordinal} of this slot already has a knob",
     nullptr, "constant_bound", 0, nullptr, "0", false},
    {ErrorId::CmdBusy, "SQN-C018", "cmd_busy", "",
     "Befehl während einer Änderungsmeldung", "Command during a change notification",
     "Während eine Änderung gemeldet wird, sind keine neuen Befehle möglich",
     "No new commands are possible while a change is being reported",
     nullptr, "busy", 0, nullptr, "", false},
    {ErrorId::CmdBadDocument, "SQN-C019", "cmd_bad_document", "",
     "Patch ungültig", "Patch not valid",
     "Der Patch ist in sich nicht stimmig: Slot-Kennungen doppelt, Zuordnungen ohne Slot oder zu viele Slots",
     "The patch is not consistent: duplicate slot IDs, bindings without a slot, or too many slots",
     nullptr, "bad_document", 0, nullptr, "", false},
    {ErrorId::CmdBatchTooLarge, "SQN-C020", "cmd_batch_too_large", "max",
     "Befehlsgruppe zu groß", "Command group too large",
     "Eine Befehlsgruppe hat höchstens {max} Befehle und ist höchstens 4 Ebenen tief",
     "A command group has at most {max} commands and is at most 4 levels deep",
     nullptr, "batch_too_large", 0, nullptr, "1024", false},
    {ErrorId::CmdSlotReferenced, "SQN-C021", "cmd_slot_referenced", "slot|readers",
     "Slot wird gelesen", "Slot is read by others",
     "Slot {slot} wird von Slot {readers} gelesen und kann nicht gelöscht werden",
     "Slot {slot} is read by slot {readers} and cannot be deleted",
     nullptr, "slot_referenced", 0, nullptr, "1|2", false},
    {ErrorId::CmdBadRange, "SQN-C022", "cmd_bad_range", "min|max",
     "Ungültiger Bereich", "Invalid range",
     "Der Bereich {min} bis {max} ist ungültig: der kleinste Wert muss unter dem größten liegen",
     "The range {min} to {max} is invalid: the smallest value must be below the largest",
     nullptr, "range_bad", 0, nullptr, "5|5", false},
    {ErrorId::CmdMacroRangeFixed, "SQN-C023", "cmd_macro_range_fixed", "",
     "Bereich fest", "Range is fixed",
     "Macros, Morph-Positionen und das XY-Pad haben immer den Bereich 0 bis 1",
     "Macros, morph positions and the XY pad always have the range 0 to 1",
     nullptr, "range_macro", 0, nullptr, "", false},
    {ErrorId::CmdConstantWouldBeLost, "SQN-C024", "cmd_constant_would_be_lost", "knob|slot",
     "Automatisierte Konstante geht verloren", "Bound constant would be lost",
     "Die Konstante, die an Regler k{knob} (Slot {slot}) hängt, verschwindet aus der Formel",
     "The constant bound to knob k{knob} (slot {slot}) disappears from the formula",
     nullptr, "constant_lost", 0, nullptr, "1|1", false},
    {ErrorId::CmdNodeSourceMissing, "SQN-C025", "cmd_node_source_missing", "node",
     "Eingang des Knotens zeigt ins Leere", "Node input points to nothing",
     "Ein Eingang von {node} zeigt auf einen Slot oder Knoten, den es nicht gibt",
     "An input of {node} points to a slot or node that does not exist",
     nullptr, "node_source_missing", 0, nullptr, "morph1", false},
    {ErrorId::CmdNodeSourceOrder, "SQN-C026", "cmd_node_source_order", "node",
     "Knoten liest sich selbst oder einen späteren", "Node reads itself or a later one",
     "{node} darf nur Morph-Knoten mit kleinerer Nummer lesen",
     "{node} may only read morph nodes with a lower number",
     nullptr, "node_source_order", 0, nullptr, "morph1", false},
    {ErrorId::CmdSlotReadByNode, "SQN-C027", "cmd_slot_read_by_node", "slot|nodes",
     "Slot wird von einem Knoten gelesen", "Slot is read by a node",
     "Slot {slot} wird von {nodes} gelesen und kann nicht gelöscht werden",
     "Slot {slot} is read by {nodes} and cannot be deleted",
     nullptr, "slot_read_by_node", 0, nullptr, "1|morph1", false},
    {ErrorId::CmdBlockKnobs, "SQN-C028", "cmd_block_knobs", "block|missing",
     "Zu wenige freie Regler", "Not enough free knobs",
     "Für den Baustein {block} fehlen {missing} freie Regler",
     "The block {block} is {missing} free knobs short",
     nullptr, "block_no_knobs", 0, nullptr, "heartbeat|2", false},
    {ErrorId::CmdBlockVersion, "SQN-C029", "cmd_block_version", "block|have|new",
     "Andere Version des Bausteins im Patch", "Another version of the block in the patch",
     "Im Patch steckt {block} in Version {have}, die Bibliothek hat Version {new}",
     "The patch holds {block} in version {have}, the library has version {new}",
     nullptr, "block_version", 0, nullptr, "heartbeat|2|1", false},
    {ErrorId::CmdTooManyBlocks, "SQN-C030", "cmd_too_many_blocks", "max",
     "Zu viele Bausteine im Patch", "Too many blocks in the patch",
     "Ein Patch kann höchstens {max} verschiedene Bausteine benutzen",
     "A patch can use at most {max} different blocks",
     nullptr, "too_many_blocks", 0, nullptr, "32", false},
    {ErrorId::FFileTooLarge, "SQN-F001", "f_file_too_large", "max",
     "Datei zu groß", "File too large",
     "Die Datei ist größer als {max} Bytes",
     "The file is larger than {max} bytes",
     nullptr, "file_too_large", 0, nullptr, "1048576", false},
    {ErrorId::FNotJson, "SQN-F002", "f_not_json", "pos",
     "Kein gültiges JSON", "Not valid JSON",
     "Die Datei ist kein gültiges JSON (Fehler bei Byte {pos})",
     "The file is not valid JSON (error at byte {pos})",
     nullptr, "json_trailing_comma", 0, nullptr, "7", false},
    {ErrorId::FBadUtf8, "SQN-F003", "f_bad_utf8", "pos",
     "Ungültige Zeichen", "Invalid characters",
     "Die Datei enthält ungültigen Text (UTF-8) bei Byte {pos}",
     "The file contains invalid text (UTF-8) at byte {pos}",
     nullptr, "bad_utf8", 0, nullptr, "9", false},
    {ErrorId::FTooDeep, "SQN-F004", "f_too_deep", "max",
     "Zu tief verschachtelt", "Nested too deeply",
     "Die Datei ist tiefer als {max} Ebenen verschachtelt",
     "The file is nested deeper than {max} levels",
     nullptr, "too_deep", 0, nullptr, "16", false},
    {ErrorId::FTooManyValues, "SQN-F005", "f_too_many_values", "max",
     "Zu viele Werte", "Too many values",
     "Die Datei enthält mehr als {max} Werte",
     "The file contains more than {max} values",
     nullptr, "too_many_values", 0, nullptr, "20000", false},
    {ErrorId::FDuplicateKey, "SQN-F006", "f_duplicate_key", "key",
     "Doppelter Schlüssel", "Duplicate key",
     "Der Schlüssel \"{key}\" kommt zweimal im selben Objekt vor",
     "The key \"{key}\" appears twice in the same object",
     nullptr, "duplicate_key", 0, nullptr, "format", false},
    {ErrorId::FNumberRange, "SQN-F007", "f_number_range", "pos",
     "Zahl außerhalb des Bereichs", "Number out of range",
     "Die Zahl bei Byte {pos} ist zu groß oder zu lang",
     "The number at byte {pos} is too large or too long",
     nullptr, "number_range", 0, nullptr, "5", false},
    {ErrorId::FNotAPatch, "SQN-F008", "f_not_a_patch", "",
     "Keine SQN-Patch-Datei", "Not an SQN patch file",
     "Die Datei ist keine SQN-Patch-Datei",
     "The file is not an SQN patch file",
     nullptr, "not_a_patch", 0, nullptr, "", false},
    {ErrorId::FVersionBad, "SQN-F009", "f_version_bad", "version",
     "Dateiversion nicht lesbar", "File version unreadable",
     "Die Format-Version {version} ist keine gültige Version",
     "The format version {version} is not a valid version",
     nullptr, "version_zero", 0, nullptr, "0", false},
    {ErrorId::FVersionNewer, "SQN-F010", "f_version_newer", "found|supported",
     "Datei ist neuer als SQN", "File is newer than SQN",
     "Die Datei hat die Format-Version {found}, diese SQN-Version versteht bis {supported}",
     "The file has format version {found}, this SQN version understands up to {supported}",
     nullptr, "version_newer", 0, nullptr, "6|5", false},
    {ErrorId::FLanguageNewer, "SQN-F011", "f_language_newer", "found|supported",
     "Formelsprache ist neuer als SQN", "Formula language is newer than SQN",
     "Die Datei braucht die Formelsprache {found}, diese SQN-Version kennt bis {supported}",
     "The file needs formula language {found}, this SQN version knows up to {supported}",
     nullptr, "language_newer", 0, nullptr, "3|2", false},
    {ErrorId::FMissingField, "SQN-F012", "f_missing_field", "field",
     "Eintrag fehlt", "Entry missing",
     "Der Eintrag \"{field}\" fehlt",
     "The entry \"{field}\" is missing",
     nullptr, "missing_field", 0, nullptr, "languageVersion", false},
    {ErrorId::FWrongType, "SQN-F013", "f_wrong_type", "field",
     "Falscher Typ", "Wrong type",
     "Der Eintrag \"{field}\" hat den falschen Typ",
     "The entry \"{field}\" has the wrong type",
     nullptr, "wrong_type", 0, nullptr, "name", false},
    {ErrorId::FBadValue, "SQN-F014", "f_bad_value", "field",
     "Ungültiger Wert", "Invalid value",
     "Der Eintrag \"{field}\" hat einen ungültigen Wert",
     "The entry \"{field}\" has an invalid value",
     nullptr, "bad_value", 0, nullptr, "slots[0].role", false},
    {ErrorId::FUnknownField, "SQN-F015", "f_unknown_field", "field",
     "Unbekannter Eintrag (Warnung)", "Unknown entry (warning)",
     "Der Eintrag \"{field}\" ist in dieser Version unbekannt und wird ignoriert",
     "The entry \"{field}\" is unknown in this version and is ignored",
     nullptr, "unknown_field", 0, nullptr, "colour", false},
    {ErrorId::FMigrationFailed, "SQN-F016", "f_migration_failed", "from",
     "Umstellung fehlgeschlagen", "Upgrade failed",
     "Die Datei der Format-Version {from} lässt sich nicht auf die aktuelle Version umstellen",
     "The file of format version {from} cannot be upgraded to the current version",
     nullptr, "migration_failed", 0, nullptr, "0", false},
    {ErrorId::TFileUnreadable, "SQN-T001", "t_file_unreadable", "file|line",
     "Theme-Datei nicht lesbar", "Theme file unreadable",
     "Die Theme-Datei {file} lässt sich nicht lesen (Zeile {line})",
     "The theme file {file} cannot be read (line {line})",
     nullptr, "theme_not_json", 0, nullptr, "example.json|1", false},
    {ErrorId::TFormatUnknown, "SQN-T002", "t_format_unknown", "file|found",
     "Theme-Format unbekannt", "Theme format unknown",
     "Das Theme {file} hat die Formatversion {found}. Es ist für eine neuere Version von SQN oder die Angabe fehlt",
     "The theme {file} has format version {found}. It is for a newer version of SQN, or the entry is missing",
     nullptr, "theme_format_newer", 0, nullptr, "example.json|2", false},
    {ErrorId::TRequiredMissing, "SQN-T003", "t_required_missing", "file|field",
     "Pflichtangabe im Theme fehlt", "Theme entry missing",
     "Im Theme {file} fehlt die Angabe {field}, sie ist ungültig oder doppelt vergeben",
     "In the theme {file} the entry {field} is missing, invalid or used twice",
     nullptr, "theme_no_id", 0, nullptr, "example.json|id", false},
    {ErrorId::TTokenInvalid, "SQN-T004", "t_token_invalid", "file|token",
     "Theme-Wert fehlerhaft", "Theme value invalid",
     "Im Theme {file} ist der Wert {token} fehlerhaft. Es gilt der Wert von Neon Cyber oder die Grenze",
     "In the theme {file} the value {token} is invalid. The value of Neon Cyber or the limit is used",
     nullptr, "theme_bad_color", 0, nullptr, "example.json|colors.bg", false},
    {ErrorId::TFontUnknown, "SQN-T005", "t_font_unknown", "file|token|allowed",
     "Schrift nicht verfügbar", "Font not available",
     "Im Theme {file} ist die Schrift bei {token} nicht gebündelt. Erlaubt: {allowed}",
     "In the theme {file} the font at {token} is not bundled. Allowed: {allowed}",
     nullptr, "theme_bad_font", 0, nullptr, "example.json|fonts.ui|Space Grotesk, JetBrains Mono, Barlow Condensed, IBM Plex Mono, Share Tech Mono", false},
    {ErrorId::TUnknownEntry, "SQN-T006", "t_unknown_entry", "file|name",
     "Unbekannter Eintrag im Theme", "Unknown entry in theme",
     "Im Theme {file} ist der Eintrag {name} unbekannt oder hat einen unbekannten Wert",
     "In the theme {file} the entry {name} is unknown or has an unknown value",
     nullptr, "theme_unknown_field", 0, nullptr, "example.json|colour", false},
    {ErrorId::TContrastLow, "SQN-T007", "t_contrast_low", "file|pairs",
     "Kontrast zu niedrig", "Contrast too low",
     "Im Theme {file} ist der Kontrast zu niedrig: {pairs}",
     "In the theme {file} the contrast is too low: {pairs}",
     nullptr, "theme_low_contrast", 0, nullptr, "example.json|syntax.comment/field 1.8", false},
    {ErrorId::TBuiltinInvalid, "SQN-T008", "t_builtin_invalid", "id",
     "Mitgeliefertes Theme ungültig", "Built-in theme invalid",
     "Das mitgelieferte Theme {id} ist ungültig. SQN benutzt feste Notwerte",
     "The built-in theme {id} is invalid. SQN uses fixed fallback values",
     nullptr, nullptr, 0, nullptr, "industrial", true},
    {ErrorId::BFileUnreadable, "SQN-B001", "b_file_unreadable", "file",
     "Baustein-Datei nicht lesbar", "Block file unreadable",
     "Die Baustein-Datei {file} lässt sich nicht lesen",
     "The block file {file} cannot be read",
     nullptr, "block_not_json", 0, nullptr, "example.sqnblock", false},
    {ErrorId::BFormatUnknown, "SQN-B002", "b_format_unknown", "file|found",
     "Baustein-Format unbekannt", "Block format unknown",
     "Die Datei {file} ist kein Baustein dieser Version ({found})",
     "The file {file} is not a block of this version ({found})",
     nullptr, "block_format", 0, nullptr, "example.sqnblock|formatVersion 2", false},
    {ErrorId::BFieldInvalid, "SQN-B003", "b_field_invalid", "file|field",
     "Feld fehlt oder hat den falschen Typ", "Field missing or of the wrong type",
     "In {file} fehlt das Feld {field} oder es ist ungültig",
     "In {file} the field {field} is missing or invalid",
     nullptr, "block_no_formula", 0, nullptr, "example.sqnblock|formula", false},
    {ErrorId::BIdInvalid, "SQN-B004", "b_id_invalid", "file|id",
     "Name des Bausteins ungültig", "Block id invalid",
     "Der Name {id} in {file} ist ungültig, schon vergeben oder ein Wort der Sprache",
     "The id {id} in {file} is invalid, already taken or a word of the language",
     nullptr, "block_id_reserved", 0, nullptr, "example.sqnblock|sin", false},
    {ErrorId::BParamInvalid, "SQN-B005", "b_param_invalid", "file|field",
     "Angaben zu einem Argument ungültig", "Argument description invalid",
     "In {file} ist {field} ungültig",
     "In {file} {field} is invalid",
     nullptr, "block_bad_range", 0, nullptr, "example.sqnblock|params[0]", false},
    {ErrorId::BFormulaInvalid, "SQN-B006", "b_formula_invalid", "file|field|code",
     "Formel im Baustein fehlerhaft", "Formula inside the block has an error",
     "In {file} hat {field} einen Fehler ({code})",
     "In {file} {field} has an error ({code})",
     nullptr, "block_bad_formula", 0, nullptr, "example.sqnblock|formula|SQN-P014", false},
    {ErrorId::BUnknownField, "SQN-B007", "b_unknown_field", "file|field",
     "Unbekanntes Feld im Baustein", "Unknown field in the block",
     "In {file} wird das unbekannte Feld {field} ignoriert",
     "In {file} the unknown field {field} is ignored",
     nullptr, "block_unknown_field", 0, nullptr, "example.sqnblock|colour", false},
    {ErrorId::BTooltipInvalid, "SQN-B008", "b_tooltip_invalid", "file|field",
     "Tooltip fehlt oder ist zu lang", "Tooltip missing or too long",
     "In {file} fehlt {field} in einer Sprache oder ist zu lang",
     "In {file} {field} is missing in a language or too long",
     nullptr, "block_no_tooltip", 0, nullptr, "example.sqnblock|tooltip", false},
    {ErrorId::RFolderUnavailable, "SQN-R001", "r_folder_unavailable", "path",
     "Preset-Ordner nicht erreichbar", "Preset folder not available",
     "Auf {path} kann nicht zugegriffen werden",
     "{path} cannot be accessed",
     nullptr, "preset_folder", 0, nullptr, "Presets", false},
    {ErrorId::RWriteFailed, "SQN-R002", "r_write_failed", "file",
     "Speichern fehlgeschlagen", "Saving failed",
     "{file} konnte nicht geschrieben werden",
     "{file} could not be written",
     nullptr, "preset_write", 0, nullptr, "Bass.sqnpatch", false},
    {ErrorId::RNameInvalid, "SQN-R003", "r_name_invalid", "name",
     "Name nicht möglich", "Name not possible",
     "\"{name}\" geht nicht als Preset-Name",
     "\"{name}\" does not work as a preset name",
     nullptr, "preset_name", 0, nullptr, "a/b", false},
    {ErrorId::RNameTaken, "SQN-R004", "r_name_taken", "name|suggestion",
     "Name schon vergeben", "Name already taken",
     "Ein Preset heißt schon \"{name}\". Frei ist \"{suggestion}\"",
     "A preset is already called \"{name}\". Free is \"{suggestion}\"",
     nullptr, "preset_taken", 0, nullptr, "Bass|Bass 2", false},
    {ErrorId::RTrashFailed, "SQN-R005", "r_trash_failed", "file",
     "Papierkorb nicht möglich", "Trash not possible",
     "{file} konnte nicht in den Papierkorb gelegt werden",
     "{file} could not be moved to the trash",
     nullptr, "preset_trash", 0, nullptr, "Mine.sqnpatch", false},
    {ErrorId::RChangedOutside, "SQN-R006", "r_changed_outside", "file",
     "Datei außerhalb geändert", "File changed outside",
     "{file} wurde außerhalb von SQN geändert oder entfernt",
     "{file} was changed or removed outside SQN",
     nullptr, "preset_changed", 0, nullptr, "Mine.sqnpatch", false},
    {ErrorId::RImportRejected, "SQN-R007", "r_import_rejected", "file|code",
     "Import abgelehnt", "Import rejected",
     "{file} wurde nicht importiert ({code})",
     "{file} was not imported ({code})",
     nullptr, "preset_import", 0, nullptr, "empty.sqnpatch|SQN-F002", false},
    {ErrorId::RTooManyFiles, "SQN-R008", "r_too_many_files", "total",
     "Zu viele Presets im Ordner", "Too many presets in the folder",
     "2000 von {total} Dateien gelesen",
     "2000 of {total} files read",
     nullptr, "preset_many", 0, nullptr, "2001", false},
    {ErrorId::RFavouritesUnreadable, "SQN-R009", "r_favourites_unreadable", "file",
     "Favoriten nicht lesbar", "Favourites unreadable",
     "{file} ist nicht lesbar",
     "{file} cannot be read",
     nullptr, "preset_favourites", 0, nullptr, "favourites.json", false},
    {ErrorId::DiceAllRejected, "SQN-D001", "dice_all_rejected", "reason",
     "Kein brauchbarer Wurf", "No usable throw",
     "Kein Versuch hat bestanden. Häufigster Grund: {reason}",
     "No attempt passed. Most frequent reason: {reason}",
     nullptr, "dice_all_rejected", 0, nullptr, "patch does not compile", false},
    {ErrorId::DiceNoRoom, "SQN-D002", "dice_no_room", "",
     "Kein Platz neben den Sperren", "No room beside the locks",
     "Neben den gesperrten Teilen ist kein Platz für den Wurf",
     "There is no room for the throw beside the locked parts",
     nullptr, "dice_no_room", 0, nullptr, "", false},
    {ErrorId::DiceNothingToMutate, "SQN-D003", "dice_nothing_to_mutate", "",
     "Nichts zu mutieren", "Nothing to mutate",
     "Es gibt nichts zu mutieren",
     "There is nothing to mutate",
     nullptr, "dice_nothing_to_mutate", 0, nullptr, "", false},
    {ErrorId::DiceBadSeed, "SQN-D004", "dice_bad_seed", "",
     "Seed ungültig", "Invalid seed",
     "Das ist kein Seed",
     "That is not a seed",
     nullptr, "dice_bad_seed", 0, nullptr, "", false},
    {ErrorId::DiceOtherVersion, "SQN-D005", "dice_other_version", "version",
     "Seed aus anderer Würfel-Version", "Seed from another dice version",
     "Der Seed stammt von Würfel-Version {version}",
     "The seed comes from dice version {version}",
     nullptr, "dice_other_version", 0, nullptr, "9", false},
    {ErrorId::McpToken, "SQN-M001", "mcp_token", "",
     "Zugangs-Token fehlt oder ist falsch", "Access token missing or wrong",
     "Das Zugangs-Token fehlt oder ist falsch.",
     "The access token is missing or wrong.",
     nullptr, "mcp_token", 0, nullptr, "", false},
    {ErrorId::McpOriginOrHost, "SQN-M002", "mcp_origin_or_host", "",
     "Anfrage von unerwarteter Herkunft abgelehnt", "Request with unexpected origin refused",
     "Die Anfrage nennt eine Herkunft (Origin) oder eine Adresse (Host), die der MCP-Server nicht annimmt.",
     "The request names an Origin or Host that the MCP server does not accept.",
     nullptr, "mcp_origin", 0, nullptr, "", false},
    {ErrorId::McpTooLarge, "SQN-M003", "mcp_too_large", "",
     "Anfrage zu groß", "Request too large",
     "Die Anfrage ist größer, als der MCP-Server annimmt.",
     "The request is larger than the MCP server accepts.",
     nullptr, "mcp_too_large", 0, nullptr, "", false},
    {ErrorId::McpTooMany, "SQN-M004", "mcp_too_many", "",
     "Zu viele Anfragen", "Too many requests",
     "Es kommen mehr Anfragen, als der MCP-Server annimmt.",
     "More requests arrive than the MCP server accepts.",
     nullptr, "mcp_too_many", 0, nullptr, "", false},
    {ErrorId::McpUnknownInstance, "SQN-M005", "mcp_unknown_instance", "",
     "Instanz unbekannt oder geschlossen", "Instance unknown or closed",
     "Diese Instanz gibt es nicht (mehr).",
     "This instance does not exist (any more).",
     nullptr, "mcp_unknown_instance", 0, nullptr, "", false},
    {ErrorId::McpStaleRevision, "SQN-M006", "mcp_stale_revision", "",
     "Revision veraltet", "Revision out of date",
     "Der Patch wurde inzwischen geändert.",
     "The patch has been changed in the meantime.",
     nullptr, nullptr, 0, nullptr, "", true},
    {ErrorId::McpPluginBusy, "SQN-M007", "mcp_plugin_busy", "",
     "Plugin antwortet nicht", "Plug-in does not answer",
     "Das Plugin hat die Anfrage nicht rechtzeitig angenommen.",
     "The plug-in did not take the request in time.",
     nullptr, "mcp_plugin_busy", 0, nullptr, "", false},
};

inline constexpr int kErrorCatalogSize = static_cast<int>(sizeof(kErrorCatalog) / sizeof(kErrorCatalog[0]));

}  // namespace sqn
