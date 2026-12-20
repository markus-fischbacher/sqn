// Shared bits of the simple UI: language, colours (one palette, "Neon Cyber" from the mockups, no per-component colours),
// the look-and-feel. Themes as data files come with Phase 2; until then colours live only here.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>

#include "sqn/ui_logic.h"

namespace ui
{
// UI language: the system language (the host gives plugins no language of its own). SQN_LANG=de|en overrides it (tests, screenshots).
inline sqn::Lang lang()
{
    static const sqn::Lang l = []
    {
        juce::String s = juce::SystemStats::getUserLanguage();
        if (const char* e = std::getenv ("SQN_LANG"))
            s = e;
        return s.startsWithIgnoreCase ("de") ? sqn::Lang::De : sqn::Lang::En;
    }();
    return l;
}

// The string table: German first, English second, at the place where the text is used (grep-able, no key indirection).
// Texts that exist in the error catalogue are never written here: they come from sqn::diagnosticMessage.
inline juce::String tr (const char* de, const char* en) { return juce::String::fromUTF8 (lang() == sqn::Lang::De ? de : en); }
inline juce::String msg (const sqn::Diagnostic& d) { return juce::String::fromUTF8 (sqn::diagnosticMessage (d, lang()).c_str()); }

namespace col
{
inline const juce::Colour bg { 0xff0a0a14 }, panel { 0xff10102a }, field { 0xff0f0f28 }, raised { 0xff1a1a42 }, line { 0xff2c2c5e },
    text { 0xffececff }, dim { 0xff9c9ccb }, accent { 0xff22e6ff }, good { 0xffb6ff3c }, error { 0xffff6b8a }, warn { 0xffffd23f };
}

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        using namespace juce;
        setColour (ResizableWindow::backgroundColourId, col::bg);
        setColour (DocumentWindow::textColourId, col::text);
        setColour (Label::textColourId, col::text);
        setColour (Label::textWhenEditingColourId, col::text);
        setColour (Label::backgroundWhenEditingColourId, col::field);
        setColour (TextEditor::backgroundColourId, col::field);
        setColour (TextEditor::textColourId, col::text);
        setColour (TextEditor::outlineColourId, col::line);
        setColour (TextEditor::focusedOutlineColourId, col::accent);
        setColour (TextEditor::highlightColourId, col::line);
        setColour (TextEditor::highlightedTextColourId, col::text);
        setColour (CaretComponent::caretColourId, col::accent);
        setColour (TextButton::buttonColourId, col::raised);
        setColour (TextButton::buttonOnColourId, col::line);
        setColour (TextButton::textColourOffId, col::text);
        setColour (TextButton::textColourOnId, col::text);
        setColour (ToggleButton::textColourId, col::text);
        setColour (ToggleButton::tickColourId, col::accent);
        setColour (ToggleButton::tickDisabledColourId, col::dim);
        setColour (ComboBox::backgroundColourId, col::raised);
        setColour (ComboBox::textColourId, col::text);
        setColour (ComboBox::outlineColourId, col::line);
        setColour (ComboBox::arrowColourId, col::accent);
        setColour (PopupMenu::backgroundColourId, col::panel);
        setColour (PopupMenu::textColourId, col::text);
        setColour (PopupMenu::highlightedBackgroundColourId, col::line);
        setColour (PopupMenu::highlightedTextColourId, col::text);
        setColour (Slider::thumbColourId, col::accent);
        setColour (Slider::trackColourId, col::accent);
        setColour (Slider::rotarySliderFillColourId, col::accent);
        setColour (Slider::rotarySliderOutlineColourId, col::line);
        setColour (Slider::backgroundColourId, col::line);
        setColour (Slider::textBoxTextColourId, col::text);
        setColour (Slider::textBoxBackgroundColourId, col::field);
        setColour (Slider::textBoxOutlineColourId, col::line);
        setColour (ScrollBar::thumbColourId, col::line);
        setColour (TabbedButtonBar::tabOutlineColourId, col::line);
        setColour (TabbedButtonBar::frontOutlineColourId, col::accent);
        setColour (TabbedComponent::backgroundColourId, col::bg);
        setColour (TabbedComponent::outlineColourId, col::line);
    }
};

inline juce::Font mono (float h) { return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::plain)); }
}  // namespace ui
