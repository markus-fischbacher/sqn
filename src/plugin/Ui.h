// Shared bits of the UI: language, the current theme (colours, fonts, shapes), the look-and-feel.
// No component has a colour, font or shape of its own: everything comes from the current theme (docs/SPEC-themes-v1.0.md).
// ThemeManager (ThemeManager.h) loads and switches themes and tells the editors; until one exists the theme is Neon Cyber.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <initializer_list>
#include <utility>

#include "Texts.h"
#include "sqn/formula_assist.h"
#include "sqn/param_alias.h"
#include "sqn/relations.h"
#include "sqn/param_names.h"
#include "sqn/theme.h"
#include "sqn/ui_logic.h"

namespace ui
{
// UI language. The person's choice (Deutsch / English / System) is a user setting, global for all instances and not part of
// a patch (SPEC-oberflaeche section 9). "System" = the first system language (the host gives plugins no language of its own).
// SQN_LANG=de|en overrides everything (tests, screenshots). Message thread only.
enum class LangChoice { System, De, En };

LangChoice langChoice();                 // what is stored; System when nothing is
void setLangChoice (LangChoice);         // stores it, switches lang() and tells every open editor
sqn::Lang resolveLanguage (LangChoice, const juce::String& envValue, const juce::String& systemLanguage);  // the rules, without side effects
void reloadLangFromSettings();           // a new editor picks up a choice another process may have stored
void setLangEnvIgnoredForTests (bool);   // the language setting itself is tested with SQN_LANG set by ctest

struct LangListener
{
    virtual ~LangListener() = default;
    virtual void languageChanged() = 0;
};
void addLangListener (LangListener*);
void removeLangListener (LangListener*);

sqn::Lang& langStorage();  // resolved on first use
inline sqn::Lang lang() { return langStorage(); }

// A stored macro or knob name in the language of the interface (sqn/param_names.h); a name of the person stays as typed.
inline juce::String paramName (const std::string& stored, bool macro)
{
    return juce::String::fromUTF8 (sqn::shownParamName (stored, lang(), macro).c_str());
}

// Width of one line of text.
inline float nameWidthOf (const juce::Font& f, const juce::String& t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (f, t, 0.0f, 0.0f);
    return ga.getBoundingBox (0, -1, true).getWidth();
}

// "Cutoff (k1)": a knob or macro the person renamed, both names together; else its id ("k1", "m1") alone.
inline juce::String controlTitle (const sqn::Document& d, sqn::ParamRef p)
{
    const auto alias = juce::String::fromUTF8 (sqn::paramAlias (d, p, lang()).c_str());
    const juce::String id (sqn::paramId (p));
    return alias.isEmpty() ? id : alias + " (" + id + ")";
}

// How every place of the interface names a macro: "Helligkeit (m1)", or "M1" without a name of its own; `macro` is 0-based.
inline juce::String macroTitle (const sqn::Document& d, int macro)
{
    const sqn::ParamRef p { sqn::ParamKind::Macro, macro };
    return sqn::paramAlias (d, p, lang()).empty() ? "M" + juce::String (macro + 1) : controlTitle (d, p);
}

// `sentence` with the macro's title in it, for a place `width` wide: where the full title does not fit, not even squeezed to
// kNameSqueeze, the name in it is shortened. The id is never cut.
constexpr float kNameSqueeze = 0.7f;
inline juce::String fitMacroSentence (const sqn::Document& d, int macro, const juce::Font& f, int width,
                                      const std::function<juce::String (const juce::String&)>& sentence)
{
    const sqn::ParamRef p { sqn::ParamKind::Macro, macro };
    auto text = sentence (macroTitle (d, macro));
    auto name = juce::String::fromUTF8 (sqn::paramAlias (d, p, lang()).c_str());
    while (width > 0 && name.length() > 1 && kNameSqueeze * nameWidthOf (f, text) > static_cast<float> (width))
    {
        name = name.dropLastCharacters (1);
        text = sentence (name.trimEnd() + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6 (")) + juce::String (sqn::paramId (p)) + ")");
    }
    return text;
}

// ---- jumping between things that belong together (SPEC-oberflaeche "Springen"). The editor is the Navigator; a control or a
// formula field finds it among its parents.
struct Navigator
{
    virtual ~Navigator() = default;
    virtual bool canGoTo (const sqn::Target&) const = 0;
    virtual juce::String targetTitle (const sqn::Target&) const = 0;  // its line in a "Go to" menu
    // Opens the view and tab, scrolls, gives the keyboard focus and marks the place for a moment. Changes no value. May destroy
    // the caller (the simple view goes when the expert view comes). False: the target has no control.
    virtual bool goTo (const sqn::Target&) = 0;
};
constexpr int kGoToId = 910000;  // menu ids of "Go to": kGoToId + the place in the list

// The mark where a jump arrived: a steady frame in the theme's accent for about a second. It follows its target while that
// scrolls and takes no clicks.
class JumpMark : public juce::Component, private juce::Timer
{
public:
    static constexpr int kMs = 1000;
    JumpMark();
    void show (juce::Component& target);
    juce::Component* target() const { return isVisible() ? aim.getComponent() : nullptr; }
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    bool follow();  // false: nothing of the target is on screen
    juce::Component::SafePointer<juce::Component> aim;
    double until = 0.0;
};

// All UI texts live in texts.json (generated Texts.h), keyed by Text ids, one whole sentence per entry. A placeholder {name} is
// filled from the arguments. Texts that exist in the error catalogue are never in the table: they come from sqn::diagnosticMessage.
struct TextArg
{
    const char* name;
    juce::String value;
};
inline juce::String tr (Text t) { const auto& e = kTexts[static_cast<int> (t)]; return juce::String::fromUTF8 (lang() == sqn::Lang::De ? e.de : e.en); }
juce::String tr (Text, std::initializer_list<TextArg>);
inline juce::String msg (const sqn::Diagnostic& d) { return juce::String::fromUTF8 (sqn::diagnosticMessage (d, lang()).c_str()); }

// ---- the current theme. Written by ThemeManager on the message thread only; everything that draws reads it.
inline sqn::Theme& themeStorage()
{
    static sqn::Theme t = sqn::neonCyberTheme();
    return t;
}
inline const sqn::Theme& theme() { return themeStorage(); }

// User setting "Glow": 0 off, 1 weak, 2 full. Global, not part of a theme; the user's choice always wins over the theme.
inline int& glowSetting()
{
    static int s = 2;
    return s;
}
// Theme strength times the user's choice (0, 0.5, 1). 0 = nothing is drawn and nothing is cached.
inline float glowStrength() { return theme().glowStrength * (glowSetting() == 0 ? 0.0f : glowSetting() == 1 ? 0.5f : 1.0f); }

// User setting "Kurven animieren": live markers on the curves (CurveView). Global, default on, kept in settings.xml ("animateCurves").
inline bool& animateCurvesSetting()
{
    static bool s = true;
    return s;
}

// User setting "Note-Off der Kurven": where the example key is released on the time curves, in beats. One value for all curve views
// (proposal, to be confirmed by Maxx 21.12.2026: global, not per slot), kept in settings.xml ("curveHoldBeats"). Default 3.
inline float& curveHoldSetting()
{
    static float s = 3.0f;
    return s;
}

inline juce::Colour toColour (sqn::Rgba c) { return juce::Colour::fromRGBA (c.r, c.g, c.b, c.a); }  // theme-exempt: converts the theme's own value

// How much of a switched-off (bypassed) slot is still drawn, in the slot list and on the canvas.
inline constexpr float kBypassAlpha = 0.45f;

namespace col
{
inline juce::Colour bg() { return toColour (theme().bg); }
inline juce::Colour panel() { return toColour (theme().panel); }
inline juce::Colour field() { return toColour (theme().field); }
inline juce::Colour curveBg() { return toColour (theme().curveBg); }
inline juce::Colour raised() { return toColour (theme().raised); }
inline juce::Colour line() { return toColour (theme().line); }
inline juce::Colour text() { return toColour (theme().text); }
inline juce::Colour dim() { return toColour (theme().dim); }
inline juce::Colour accent() { return toColour (theme().accent); }
inline juce::Colour onAccent() { return toColour (theme().onAccent); }
inline juce::Colour signalAudio() { return toColour (theme().signalAudio); }
inline juce::Colour signalPitch() { return toColour (theme().signalPitch); }
inline juce::Colour signalControl() { return toColour (theme().signalControl); }
inline juce::Colour handle() { return toColour (theme().handle); }
inline juce::Colour good() { return toColour (theme().good); }
inline juce::Colour warn() { return toColour (theme().warn); }
inline juce::Colour error() { return toColour (theme().error); }
inline juce::Colour gridColour() { return toColour (theme().gridColor); }
// Syntax colour of a formula token (theme tokens syntax*); names the language does not know use the text colour.
inline juce::Colour syntax (sqn::SyntaxKind k)
{
    switch (k)
    {
        case sqn::SyntaxKind::Function: return toColour (theme().synFunction);
        case sqn::SyntaxKind::Stateful: return toColour (theme().synStateful);
        case sqn::SyntaxKind::Input: return toColour (theme().synInput);
        case sqn::SyntaxKind::Knob: return toColour (theme().synKnob);
        case sqn::SyntaxKind::Constant: return toColour (theme().synConstant);
        case sqn::SyntaxKind::Number: return toColour (theme().synNumber);
        case sqn::SyntaxKind::Operator: return toColour (theme().synOperator);
        case sqn::SyntaxKind::Comment: return toColour (theme().synComment);
        case sqn::SyntaxKind::Plain: break;
    }
    return toColour (theme().text);
}
}

// Fonts of the theme (bundled files, see Fonts.cpp). `size` is in logical points at the default body size (12): the theme's
// sizeBody scales all of them. bold picks the heaviest style the family has up to 700.
juce::Font uiFont (float size, bool bold = false);
juce::Font mono (float size, bool bold = false);
void releaseFontCache();
juce::Font labelFont (bool bold = false);  // small labels and units: the theme's sizeLabel

// ---- Fine mode (SPEC-oberflaeche section 7): while Shift is down, a drag, a wheel step or an arrow key moves a value a tenth as far.
inline constexpr float kFine = 0.1f;

// The pointer of a fine drag. It adds up the movements of the real pointer (a tenth of each while Shift is down), so pressing or
// releasing Shift in the middle of a drag moves nothing. `area` holds the positions that still change the value: a fine movement
// starts from inside it, or a pointer that had left the control would have to come all the way back first.
struct FinePointer
{
    void start (juce::Point<float> pointer, juce::Point<float> from) { last = pointer; at = from; }
    juce::Point<float> move (juce::Point<float> pointer, bool fine, juce::Rectangle<float> area)
    {
        if (fine)
            at = area.getConstrainedPoint (at);
        at += (pointer - last) * (fine ? kFine : 1.0f);
        last = pointer;
        return at;
    }
    juce::Point<float> last, at;
};

// juce::Slider with the fine mode, for every slider and knob that sets a value.
class FineSlider : public juce::Slider
{
public:
    // Wheel steps and repeated arrow keys on one control are one undo step: every change goes through stepEdit, which keeps that
    // step open (SqnProcessor::stepEdit), stepEnd closes it. Unset (a control that is not part of the sound): nothing to group.
    std::function<void (int heldKey, const std::function<void()>& change)> stepEdit;
    std::function<void()> stepEnd;
    ~FineSlider() override { endStep(); }
    void focusLost (FocusChangeType) override { endStep(); }
    void mouseExit (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseExit (e);
        if (! isMouseOver (true))  // the pointer on the slider's own number box has not left
            endStep();
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        drag.start (e.position, e.position);
        downAt = e.position;
        downPos = valueToProportionOfLength (getValue());
        // A linear slider jumps to the click. With Shift held it must not: this drag moves from where the value is.
        relative = e.mods.isShiftDown() && ! e.mods.isPopupMenu() && isLinear() && getSliderSnapsToMousePosition();
        if (relative)
        {
            sensitivity = getMouseDragSensitivity();
            setMouseDragSensitivity (juce::jmax (1, juce::roundToInt (trackLength())));
            setSliderSnapsToMousePosition (false);
        }
        juce::Slider::mouseDown (e);
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseDrag (e.withNewPosition (drag.move (e.position, e.mods.isShiftDown(), valueArea())));
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::Slider::mouseUp (e);
        if (std::exchange (relative, false))
        {
            setSliderSnapsToMousePosition (true);
            setMouseDragSensitivity (sensitivity);
        }
    }
    // Where the plain wheel is switched off so that it scrolls the panel, it moves the value with Cmd/Ctrl, and finely with Shift.
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        const bool fine = e.mods.isShiftDown(), forced = fine || e.mods.isCommandDown();
        if (! isEnabled() || ! (forced || isScrollWheelEnabled()))
        {
            juce::Slider::mouseWheelMove (e, wheel);  // the panel scrolls, also with the momentum of a trackpad
            return;
        }
        if (wheel.isInertial)
            return;  // the fingers have left the trackpad: momentum moves no value
        auto w = wheel;
        if (fine)
        {
            if (juce::exactlyEqual (w.deltaY, 0.0f))  // macOS turns the wheel sideways while Shift is down
                w.deltaY = w.deltaX;
            w.deltaX = 0.0f;
            w.deltaY *= kFine;
        }
        const bool enabled = isScrollWheelEnabled();
        setScrollWheelEnabled (true);
        if (e.mods.isAnyMouseButtonDown())
            juce::Slider::mouseWheelMove (e, w);  // ignored by JUCE: the drag owns the value
        else
            step (0, [&] { juce::Slider::mouseWheelMove (e, w); });
        setScrollWheelEnabled (enabled);
    }
    // The plain arrows are JUCE's own (it ignores keys with a modifier). Shift: a tenth of that step, or one step of a stepped control.
    bool keyPressed (const juce::KeyPress& k) override
    {
        const int code = k.getKeyCode();
        const int dir = code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey ? 1
                      : code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey ? -1 : 0;
        const bool fine = k.getModifiers() == juce::ModifierKeys (juce::ModifierKeys::shiftModifier);
        if (dir == 0 || (k.getModifiers().isAnyModifierKeyDown() && ! fine))
            return juce::Slider::keyPressed (k);
        bool used = true;
        step (code, [&]
        {
            if (! fine)
            {
                used = juce::Slider::keyPressed (k);
                return;
            }
            const double by = getInterval() > 0.0 ? getInterval() : (getMaximum() - getMinimum()) * 0.01 * static_cast<double> (kFine);
            setValue (getValue() + dir * by, juce::sendNotificationSync);
        });
        return used;
    }

private:
    void step (int heldKey, const std::function<void()>& change)
    {
        if (stepEdit)
            stepEdit (heldKey, change);
        else
            change();
    }
    void endStep()
    {
        if (stepEnd)
            stepEnd();
    }
    bool isLinear() const { return isHorizontal() || isVertical(); }
    float trackLength() { return std::abs (getPositionOfValue (getMaximum()) - getPositionOfValue (getMinimum())); }
    juce::Rectangle<float> valueArea()
    {
        constexpr float far = 1.0e6f;  // the direction that does not count
        if (isLinear() && ! relative && getSliderSnapsToMousePosition())  // the pointer's place on the track is the value
        {
            const float a = getPositionOfValue (getMinimum()), b = getPositionOfValue (getMaximum());
            return isHorizontal() ? juce::Rectangle<float>::leftTopRightBottom (juce::jmin (a, b), -far, juce::jmax (a, b), far)
                                  : juce::Rectangle<float>::leftTopRightBottom (-far, juce::jmin (a, b), far, juce::jmax (a, b));
        }
        // Relative drag: getMouseDragSensitivity() points from the value at the click are the whole range.
        const float length = static_cast<float> (getMouseDragSensitivity());
        const float before = static_cast<float> (downPos) * length, after = length - before;
        if (isHorizontal())
            return juce::Rectangle<float>::leftTopRightBottom (downAt.x - before, -far, downAt.x + after, far);
        return juce::Rectangle<float>::leftTopRightBottom (-far, downAt.y - after, far, downAt.y + before);
    }
    FinePointer drag;
    juce::Point<float> downAt;
    double downPos = 0.0;
    int sensitivity = 250;
    bool relative = false;
};

// A tab of the main tab bar. The six tabs must fit side by side in the right column (340-440 points), so the font is 13 points, 12 in the
// compact layout, and a tab is as wide as its text plus a little: JUCE's default (text plus the bar's depth) would make the bar squeeze
// the texts into two lines (found by the package 9 screenshots).
// A control the keyboard reaches (SPEC-oberflaeche: all of them by Tab, with a visible frame, arrow keys change them; the
// arrows are JUCE's own, Shift plus arrow is FineSlider's). The frame is drawn only while it has the focus.
class Slider : public FineSlider
{
public:
    Slider() { setWantsKeyboardFocus (true); }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (! hasKeyboardFocus (false))
            return;
        g.setColour (col::accent());
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 3.0f, 1.0f);
    }
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType cause) override
    {
        FineSlider::focusLost (cause);
        repaint();
    }
};

class TabButton : public juce::TabBarButton
{
public:
    TabButton (const juce::String& name, juce::TabbedButtonBar& bar) : juce::TabBarButton (name, bar) { setWantsKeyboardFocus (true); }  // Return opens it
    bool compact = false;
    float fontSize() const { return compact ? 12.0f : 13.0f; }
    // Each tab is as wide as its text plus room on both sides. Where the column cannot take all of them with the usual room
    // (seven tabs), the room shrinks for all, so that the last one stays in the bar.
    int getBestTabLength (int) override
    {
        auto& bar = getTabbedButtonBar();
        int texts = 0;
        const auto width = [this] (const juce::String& text)
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (uiFont (fontSize()), text, 0.0f, 0.0f);
            return juce::roundToInt (std::ceil (ga.getBoundingBox (0, -1, true).getWidth()));
        };
        for (const auto& name : bar.getTabNames())
            texts += width (name);
        const int room = juce::jlimit (8, 18, (bar.getWidth() - texts) / juce::jmax (1, bar.getNumTabs()));
        return width (getButtonText()) + room;
    }
};

class Look : public juce::LookAndFeel_V4
{
public:
    Look() { applyTheme(); }
    void applyTheme();  // sets all colours from the current theme; the editor calls it, then sendLookAndFeelChange()

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return uiFont (13.0f); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return uiFont (13.0f); }
    juce::Font getPopupMenuFont() override { return uiFont (14.0f); }
    juce::Font getSliderPopupFont (juce::Slider&) override { return uiFont (13.0f, true); }
    juce::Font getTabButtonFont (juce::TabBarButton& b, float) override { return uiFont (dynamic_cast<TabButton*> (&b) != nullptr ? static_cast<TabButton&> (b).fontSize() : 14.0f); }
    // Draws the label in getTabButtonFont, the font its width was measured with. JUCE's own drawing ignores that function and takes the
    // system font at half the bar's height: in a narrow theme font the measured tab was too narrow for it ("Funktione").
    void drawTabButton (juce::TabBarButton&, juce::Graphics&, bool highlighted, bool down) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
    // A slider with the property kStackedSlider has two rows: the number box at the top right, the track below it over the whole width.
    static constexpr const char* kStackedSlider = "sqnStacked";
    static constexpr int kStackedTopRow = 16;
    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    // Corner radius and border width of buttons, fields and boxes come from the theme (radiusControl, borderWidth).
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void fillTextEditorBackground (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int width, int height, juce::TextEditor&) override;
    // JUCE's ring is 8 points thick at almost any size, too heavy on a small knob. This one keeps the proportion of a large one.
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float pos, float startAngle, float endAngle, juce::Slider&) override;
};
}  // namespace ui
