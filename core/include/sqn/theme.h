// Theme format v1 (design tokens as JSON): strict loader, contrast check, the list of themes. JUCE-free.
// Spec (authoritative, German): docs/SPEC-themes-v1.0.md. Errors SQN-T001..T008 (core/errors/errors_themes.json).
//
// A theme is data, never code. The loader treats files as untrusted: hard size limit, every value validated here (not
// while drawing), a broken token falls back to the Neon Cyber value, a broken file never reaches the UI.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "formula.h"
#include "ui_logic.h"

namespace sqn {

inline constexpr int kThemeFormatVersion = 1;
inline constexpr size_t kMaxThemeFileBytes = 256 * 1024;  // a stray huge file must not delay opening the window
inline constexpr int kMaxThemeFiles = 64;                 // per folder, the rest is skipped
inline constexpr const char* kThemeFontNames = "Space Grotesk, JetBrains Mono, Barlow Condensed, IBM Plex Mono, Share Tech Mono";

struct Rgba {
    uint8_t r = 0, g = 0, b = 0, a = 255;
    bool operator==(const Rgba&) const = default;
};

enum class ThemeBackground : uint8_t { Dots, Grid, None };
enum class ThemeNodeHead : uint8_t { Filled, Outline };
enum class ThemeWireEnds : uint8_t { Round, Square, Plug };
enum class ThemeDecoration : uint8_t { None, HazardStripes };

// All tokens of the spec, flat. The member initialisers are the fixed emergency values of Neon Cyber (SQN-T008): the
// window stays readable even if the built-in file were broken. A test checks they equal themes/neon-cyber.json.
struct Theme {
    std::string id = "neon-cyber";
    std::string nameDe = "Neon Cyber", nameEn = "Neon Cyber";
    std::string author = "Klirrwerk";

    // colors
    Rgba bg{0x0A, 0x0A, 0x14}, panel{0x10, 0x10, 0x2A}, field{0x0F, 0x0F, 0x28}, curveBg{0x0B, 0x0B, 0x1E}, raised{0x1A, 0x1A, 0x42},
        line{0x2C, 0x2C, 0x5E}, text{0xEC, 0xEC, 0xFF}, dim{0x9C, 0x9C, 0xCB}, accent{0x22, 0xE6, 0xFF}, onAccent{0x04, 0x14, 0x1A},
        signalAudio{0x22, 0xE6, 0xFF}, signalPitch{0xFF, 0x2B, 0xD6}, signalControl{0xB6, 0xFF, 0x3C}, handle{0xFF, 0x2B, 0xD6},
        good{0xB6, 0xFF, 0x3C}, warn{0xFF, 0xD2, 0x3F}, error{0xFF, 0x6B, 0x8A};
    // syntax
    Rgba synFunction{0x22, 0xE6, 0xFF}, synStateful{0xFF, 0x2B, 0xD6}, synInput{0xB6, 0xFF, 0x3C}, synKnob{0xFF, 0xD2, 0x3F},
        synConstant{0xFF, 0x2B, 0xD6}, synNumber{0xB6, 0xFF, 0x3C}, synOperator{0x9C, 0x9C, 0xCB}, synComment{0x9C, 0x9C, 0xCB};
    // geometry (logical points)
    float radiusControl = 5, radiusNode = 10, borderWidth = 1, curveWidth = 2.5f, wireWidth = 2.5f, gridSize = 24;
    Rgba gridColor{0x2C, 0x2C, 0x5E};
    // fonts
    std::string fontUi = "Space Grotesk", fontMono = "JetBrains Mono";
    float sizeBody = 12, sizeLabel = 10;
    // style
    ThemeBackground background = ThemeBackground::Dots;
    ThemeNodeHead nodeHead = ThemeNodeHead::Filled;
    ThemeWireEnds wireEnds = ThemeWireEnds::Round;
    bool signalDots = true;
    ThemeDecoration decoration = ThemeDecoration::None;
    // glow
    float glowStrength = 1.0f, glowRadius = 3, glowHalo = 0.16f, glowSelection = 0.35f;

    // Exact comparison on purpose: "did the theme change at all" (the floats come from the same parser, never from calculations).
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wfloat-equal"
#endif
    bool operator==(const Theme&) const = default;
#if defined(__clang__)
#pragma clang diagnostic pop
#endif
};

// One token of the format, for tests and tools: path "colors.bg", kind c = colour, n = number, f = font name, s = switch, b = bool.
struct ThemeTokenInfo {
    std::string path;
    char kind;
    double min, max;  // numbers only
};
const std::vector<ThemeTokenInfo>& themeTokens();

// WCAG contrast ratio (1..21) of `fg` over `bg`; alpha of `fg` is composited over `bg`.
double contrastRatio(Rgba fg, Rgba bg);
// Pairs below the rules of the spec (text and syntax 4.5, signals, handles and accent 3). "line" is exempt (decoration only).
struct ContrastIssue {
    std::string pair;  // "text/bg", "syntax.comment/field"
    double ratio;
    double minimum;
};
std::vector<ContrastIssue> checkContrast(const Theme&);

struct ThemeParse {
    bool offered = false;            // false after SQN-T001..T003: the file gives no theme
    Theme theme;                     // valid values only, tokens that failed hold the Neon Cyber value
    std::vector<Diagnostic> diagnostics;  // SQN-T001..T007, in the order found
};
// `file` is the file name for the messages. Never throws, never reads anything but `bytes`.
ThemeParse parseTheme(std::string_view bytes, const std::string& file);
// Deterministic text of a theme (all tokens, one per line, 2-space indent), reads back to an equal theme.
std::string serializeTheme(const Theme&);

// Neon Cyber from the embedded file (the fallback for every broken token); the fixed emergency values if that file is broken.
const Theme& neonCyberTheme();
// Text of a built-in theme file ("neon-cyber", "industrial", "oszilloskop"), nullptr if unknown.
const char* builtinThemeFile(const std::string& id);

struct ThemeSource {
    std::string file;   // file name inside the Themes folder
    std::string bytes;  // empty if unreadable or too large
    bool readable = true;
    bool tooLarge = false;
};

struct ThemeEntry {
    std::string key;   // built-in: the id; user theme: "user:" + id (a user file never replaces a built-in)
    bool builtin = false;
    bool sameIdAsBuiltin = false;  // user theme with the id of a built-in one: shown with "(eigene)"
    std::string file;
    Theme theme;
    std::vector<Diagnostic> diagnostics;  // warnings of an offered theme (T004..T007)
    std::string displayName(Lang) const;
};
struct ThemeRejected {
    std::string file;
    std::vector<Diagnostic> diagnostics;  // T001..T003
};
struct ThemeCatalog {
    std::vector<ThemeEntry> entries;  // built-in first, then user themes by file name
    std::vector<ThemeRejected> rejected;
    std::vector<Diagnostic> builtinProblems;  // SQN-T008, empty unless there is a programming error
    const ThemeEntry* find(const std::string& key) const;
};
// Files in any order; they are sorted by name (the first of two equal ids wins).
ThemeCatalog buildThemeCatalog(std::vector<ThemeSource> userFiles);

}  // namespace sqn
