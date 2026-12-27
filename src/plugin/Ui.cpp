#include "Ui.h"

#include <map>

#include "BinaryData.h"
#include "UserSettings.h"

namespace ui
{
namespace
{
// The five bundled families and the styles the mockups use (docs/SPEC-themes-v1.0.md section 7). Unmodified files: the licences
// (SIL OFL 1.1, reserved font names) allow bundling only without renaming.
struct FontFile
{
    const char* family;
    int weight;
    const char* data;
    int size;
};
#define SQN_FONT(family, weight, name) { family, weight, SqnFontData::name##_ttf, SqnFontData::name##_ttfSize }
const FontFile kFontFiles[] = {
    SQN_FONT ("Space Grotesk", 400, SpaceGroteskRegular),
    SQN_FONT ("Space Grotesk", 500, SpaceGroteskMedium),
    SQN_FONT ("Space Grotesk", 700, SpaceGroteskBold),
    SQN_FONT ("JetBrains Mono", 400, JetBrainsMonoRegular),
    SQN_FONT ("JetBrains Mono", 500, JetBrainsMonoMedium),
    SQN_FONT ("JetBrains Mono", 600, JetBrainsMonoSemiBold),
    SQN_FONT ("Barlow Condensed", 500, BarlowCondensedMedium),
    SQN_FONT ("Barlow Condensed", 600, BarlowCondensedSemiBold),
    SQN_FONT ("Barlow Condensed", 700, BarlowCondensedBold),
    SQN_FONT ("IBM Plex Mono", 400, IBMPlexMonoRegular),
    SQN_FONT ("IBM Plex Mono", 500, IBMPlexMonoMedium),
    SQN_FONT ("IBM Plex Mono", 600, IBMPlexMonoSemiBold),
    SQN_FONT ("Share Tech Mono", 400, ShareTechMonoRegular),
};
#undef SQN_FONT

// The file of `family` whose weight is closest to `want` (a lighter one wins a tie). Barlow has no 400: its lightest is 500.
// The cache is a DeletedAtShutdown singleton, not a plain static: JUCE keeps its own static typeface table (with a mutex) that is built
// after ours, so a static map would release its typefaces after that table is gone ("mutex lock failed" at process exit). Anything that
// draws without an editor (the developer test window, tests) fills the cache again after ThemeManager cleared it; JUCE's shutdown
// (ScopedJuceInitialiser / the plug-in's last unload) now empties it in time whatever the order.
class FontCache : public juce::DeletedAtShutdown
{
public:
    FontCache() = default;
    ~FontCache() override { clearSingletonInstance(); }
    std::map<const FontFile*, juce::Typeface::Ptr> map;
    JUCE_DECLARE_SINGLETON (FontCache, false)
};
JUCE_IMPLEMENT_SINGLETON (FontCache)

std::map<const FontFile*, juce::Typeface::Ptr>& typefaceCache() { return FontCache::getInstance()->map; }

juce::Typeface::Ptr typefaceFor (const std::string& family, int want)
{
    auto& cache = typefaceCache();
    const FontFile* best = nullptr;
    for (const auto& f : kFontFiles)
        if (family == f.family && (best == nullptr || std::abs (f.weight - want) < std::abs (best->weight - want)))
            best = &f;
    if (best == nullptr)
        return {};
    auto& slot = cache[best];
    if (slot == nullptr)
        slot = juce::Typeface::createSystemTypefaceFor (best->data, static_cast<size_t> (best->size));
    return slot;
}

juce::Font makeFont (const std::string& family, float size, bool bold)
{
    if (auto tf = typefaceFor (family, bold ? 700 : 400))
        return juce::Font (juce::FontOptions (tf).withHeight (size));
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));  // only if a file is damaged
}
}

// Called when the last window is gone: typefaces must not outlive JUCE (a static cache would release them after its shutdown).
void releaseFontCache()
{
    if (auto* c = FontCache::getInstanceWithoutCreating())
        c->map.clear();
}

juce::Font uiFont (float size, bool bold) { return makeFont (theme().fontUi, size * theme().sizeBody / 12.0f, bold); }
juce::Font mono (float size, bool bold) { return makeFont (theme().fontMono, size * theme().sizeBody / 12.0f, bold); }
juce::Font labelFont (bool bold) { return makeFont (theme().fontUi, theme().sizeLabel + 1.0f, bold); }

// A tab of a bar at the top: filled (a slight gradient behind the tabs that are not open), outlined above and at the sides.
void Look::drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool highlighted, bool down)
{
    using Bar = juce::TabbedButtonBar;
    auto area = b.getActiveArea();
    const auto fill = b.getTabBackgroundColour();
    if (b.getToggleState())
        g.setColour (fill);
    else
        g.setGradientFill (juce::ColourGradient (fill.brighter (0.2f), area.getTopLeft().toFloat(), fill.darker (0.1f), area.getBottomLeft().toFloat(), false));
    g.fillRect (area);
    g.setColour (b.findColour (Bar::tabOutlineColourId));
    g.fillRect (area.removeFromTop (1));
    g.fillRect (area.removeFromLeft (1));
    g.fillRect (area.removeFromRight (1));
    const int textColour = b.isFrontTab() ? Bar::frontTextColourId : Bar::tabTextColourId;
    const auto& bar = b.getTabbedButtonBar();
    const auto text = bar.isColourSpecified (textColour) ? bar.findColour (textColour) : isColourSpecified (textColour) ? findColour (textColour) : fill.contrasting();
    g.setColour (text.withMultipliedAlpha (! b.isEnabled() ? 0.3f : highlighted || down ? 1.0f : 0.8f));
    auto font = getTabButtonFont (b, static_cast<float> (b.getHeight()));
    font.setUnderline (b.hasKeyboardFocus (false));
    g.setFont (font);
    g.drawText (b.getButtonText().trim(), b.getTextArea(), juce::Justification::centred, true);  // one line: never wrapped
}

juce::Label* Look::createSliderTextBox (juce::Slider& s)
{
    auto* l = juce::LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (uiFont (13.0f));
    return l;
}

juce::Slider::SliderLayout Look::getSliderLayout (juce::Slider& s)
{
    if (! s.getProperties()[kStackedSlider])
        return juce::LookAndFeel_V4::getSliderLayout (s);
    auto r = s.getLocalBounds();
    juce::Slider::SliderLayout l;
    l.textBoxBounds = r.removeFromTop (kStackedTopRow).removeFromRight (juce::jmin (s.getTextBoxWidth(), r.getWidth()));
    l.sliderBounds = r.reduced (getSliderThumbRadius (s), 0);
    return l;
}

void Look::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& background, bool highlighted, bool down)
{
    const float bw = theme().borderWidth, radius = theme().radiusControl;
    const auto r = b.getLocalBounds().toFloat().reduced (bw * 0.5f);
    auto c = background.withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f);
    if (down || highlighted)
        c = c.contrasting (down ? 0.2f : 0.05f);
    g.setColour (c);
    g.fillRoundedRectangle (r, radius);
    g.setColour ((b.hasKeyboardFocus (true) ? col::accent() : col::line()).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
    g.drawRoundedRectangle (r, radius, bw);
}

void Look::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const float bw = theme().borderWidth, radius = theme().radiusControl;
    const auto r = juce::Rectangle<int> (0, 0, width, height).toFloat();
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, radius);
    g.setColour (box.hasKeyboardFocus (true) ? col::accent() : box.findColour (juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle (r.reduced (bw * 0.5f), radius, bw);
    const juce::Rectangle<int> zone (width - 30, 0, 20, height);
    juce::Path arrow;
    arrow.startNewSubPath (static_cast<float> (zone.getX()) + 3.0f, static_cast<float> (zone.getCentreY()) - 2.0f);
    arrow.lineTo (static_cast<float> (zone.getCentreX()), static_cast<float> (zone.getCentreY()) + 3.0f);
    arrow.lineTo (static_cast<float> (zone.getRight()) - 3.0f, static_cast<float> (zone.getCentreY()) - 2.0f);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.9f : 0.2f));
    g.strokePath (arrow, juce::PathStrokeType (2.0f));
}

void Look::fillTextEditorBackground (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    g.setColour (e.findColour (juce::TextEditor::backgroundColourId));
    g.fillRoundedRectangle (juce::Rectangle<int> (width, height).toFloat(), theme().radiusControl);
}

void Look::drawTextEditorOutline (juce::Graphics& g, int width, int height, juce::TextEditor& e)
{
    if (! e.isEnabled())
        return;
    const float bw = theme().borderWidth;
    const bool focus = e.hasKeyboardFocus (true) && ! e.isReadOnly();
    g.setColour (e.findColour (focus ? juce::TextEditor::focusedOutlineColourId : juce::TextEditor::outlineColourId));
    g.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (bw * 0.5f), theme().radiusControl, focus ? bw + 1.0f : bw);
}

void Look::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float startAngle, float endAngle, juce::Slider& s)
{
    const auto r = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (10.0f);
    const float radius = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    if (radius <= 0.0f)
        return;
    const float line = juce::jmin (8.0f, radius / 3.0f), ring = radius - line * 0.5f;
    const float angle = startAngle + pos * (endAngle - startAngle);
    const auto arc = [&] (float to, int colour)
    {
        juce::Path p;
        p.addCentredArc (r.getCentreX(), r.getCentreY(), ring, ring, 0.0f, startAngle, to, true);
        g.setColour (s.findColour (colour));
        g.strokePath (p, juce::PathStrokeType (line, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc (endAngle, juce::Slider::rotarySliderOutlineColourId);
    if (s.isEnabled())
        arc (angle, juce::Slider::rotarySliderFillColourId);
    g.setColour (s.findColour (juce::Slider::thumbColourId));
    g.fillEllipse (juce::Rectangle<float> (line * 2.0f, line * 2.0f).withCentre (r.getCentre().getPointOnCircumference (ring, angle)));
}

void Look::applyTheme()
{
    using namespace juce;
    // The V4 scheme first (it sets the colour of every JUCE widget), then the ones we want to differ.
    setColourScheme (LookAndFeel_V4::ColourScheme (col::bg(), col::field(), col::panel(), col::line(), col::text(), col::accent(), col::onAccent(), col::accent(), col::text()));
    setColour (ResizableWindow::backgroundColourId, col::bg());
    setColour (DocumentWindow::textColourId, col::text());
    setColour (Label::textColourId, col::text());
    setColour (Label::textWhenEditingColourId, col::text());
    setColour (Label::backgroundWhenEditingColourId, col::field());
    setColour (TextEditor::backgroundColourId, col::field());
    setColour (TextEditor::textColourId, col::text());
    setColour (TextEditor::outlineColourId, col::line());
    setColour (TextEditor::focusedOutlineColourId, col::accent());
    setColour (TextEditor::highlightColourId, col::line());
    setColour (TextEditor::highlightedTextColourId, col::text());
    setColour (CaretComponent::caretColourId, col::accent());
    setColour (TextButton::buttonColourId, col::raised());
    setColour (TextButton::buttonOnColourId, col::line());
    setColour (TextButton::textColourOffId, col::text());
    setColour (TextButton::textColourOnId, col::text());
    setColour (ToggleButton::textColourId, col::text());
    setColour (ToggleButton::tickColourId, col::accent());
    setColour (ToggleButton::tickDisabledColourId, col::dim());
    setColour (ComboBox::backgroundColourId, col::raised());
    setColour (ComboBox::textColourId, col::text());
    setColour (ComboBox::outlineColourId, col::line());
    setColour (ComboBox::arrowColourId, col::accent());
    setColour (PopupMenu::backgroundColourId, col::panel());
    setColour (PopupMenu::textColourId, col::text());
    setColour (PopupMenu::highlightedBackgroundColourId, col::line());
    setColour (PopupMenu::highlightedTextColourId, col::text());
    setColour (Slider::thumbColourId, col::accent());
    setColour (Slider::trackColourId, col::accent());
    setColour (Slider::rotarySliderFillColourId, col::accent());
    setColour (Slider::rotarySliderOutlineColourId, col::line());
    setColour (Slider::backgroundColourId, col::line());
    setColour (Slider::textBoxTextColourId, col::text());
    setColour (Slider::textBoxBackgroundColourId, col::field());
    setColour (Slider::textBoxOutlineColourId, col::line());
    setColour (ScrollBar::thumbColourId, col::line());
    setColour (TabbedButtonBar::tabOutlineColourId, col::line());
    setColour (TabbedButtonBar::frontOutlineColourId, col::accent());
    setColour (TabbedComponent::backgroundColourId, col::bg());
    setColour (TabbedComponent::outlineColourId, col::line());
    setColour (TooltipWindow::backgroundColourId, col::panel());
    setColour (TooltipWindow::textColourId, col::text());
    setColour (TooltipWindow::outlineColourId, col::line());
}

// ------------------------------------------------------------------------------------------------ language

namespace
{
constexpr const char* kLangKey = "language";
bool envIgnored = false;

juce::ListenerList<LangListener>& langListeners()
{
    static juce::ListenerList<LangListener> l;
    return l;
}

const char* choiceName (LangChoice c) { return c == LangChoice::De ? "de" : c == LangChoice::En ? "en" : "system"; }

sqn::Lang resolveNow()
{
    const char* e = envIgnored ? nullptr : std::getenv ("SQN_LANG");
    return resolveLanguage (langChoice(), e != nullptr ? juce::String (e) : juce::String(), juce::SystemStats::getUserLanguage());
}
}

sqn::Lang resolveLanguage (LangChoice c, const juce::String& envValue, const juce::String& systemLanguage)
{
    juce::String s = c == LangChoice::De ? "de" : c == LangChoice::En ? "en" : systemLanguage;
    if (envValue.isNotEmpty())
        s = envValue;
    return s.startsWithIgnoreCase ("de") ? sqn::Lang::De : sqn::Lang::En;  // every language but German falls back to English
}

LangChoice langChoice()
{
    const auto v = UserSettings::get (kLangKey, "system");
    return v == "de" ? LangChoice::De : v == "en" ? LangChoice::En : LangChoice::System;
}

sqn::Lang& langStorage()
{
    static sqn::Lang l = resolveNow();
    return l;
}

void setLangChoice (LangChoice c)
{
    UserSettings::set (kLangKey, choiceName (c));
    langStorage() = resolveNow();
    langListeners().call ([] (LangListener& l) { l.languageChanged(); });
}

void reloadLangFromSettings() { langStorage() = resolveNow(); }

void setLangEnvIgnoredForTests (bool b)
{
    envIgnored = b;
    langStorage() = resolveNow();
}

void addLangListener (LangListener* l) { langListeners().add (l); }
void removeLangListener (LangListener* l) { langListeners().remove (l); }

juce::String tr (Text t, std::initializer_list<TextArg> args)
{
    // One pass over the text of the table: what is filled in (a client's name, say) is never searched for places itself.
    const auto pattern = tr (t);
    juce::String s;
    int from = 0;
    for (int open = pattern.indexOfChar (from, '{'); open >= 0; open = pattern.indexOfChar (from, '{'))
    {
        const int close = pattern.indexOfChar (open, '}');
        if (close < 0)
            break;
        const auto name = pattern.substring (open + 1, close);
        const auto* found = std::find_if (args.begin(), args.end(), [&name] (const TextArg& a) { return name == a.name; });
        s += pattern.substring (from, open);
        s += found != args.end() ? juce::String (found->value) : pattern.substring (open, close + 1);
        from = close + 1;
    }
    return s + pattern.substring (from);
}

// ------------------------------------------------------------------------------------------------ JumpMark

JumpMark::JumpMark()
{
    setInterceptsMouseClicks (false, false);
    setVisible (false);
}

void JumpMark::show (juce::Component& t)
{
    aim = &t;
    until = juce::Time::getMillisecondCounterHiRes() + kMs;
    setVisible (follow());
    toFront (false);
    repaint();
    startTimer (30);
}

bool JumpMark::follow()
{
    auto* t = aim.getComponent();
    auto* host = getParentComponent();
    if (t == nullptr || host == nullptr)
        return false;
    for (auto* c = t; c != host; c = c->getParentComponent())
        if (c == nullptr || ! c->isVisible())
            return false;
    auto area = host->getLocalArea (t, t->getLocalBounds()).expanded (2);
    for (auto* v = t->findParentComponentOfClass<juce::Viewport>(); v != nullptr; v = v->findParentComponentOfClass<juce::Viewport>())
        area = area.getIntersection (host->getLocalArea (v, v->getLocalBounds()));
    setBounds (area);
    return ! area.isEmpty();
}

void JumpMark::timerCallback()
{
    const bool on = juce::Time::getMillisecondCounterHiRes() < until && follow();
    setVisible (on);
    if (! on)
        stopTimer();
}

void JumpMark::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (col::accent().withAlpha (0.14f));
    g.fillRoundedRectangle (r, theme().radiusControl);
    g.setColour (col::accent());
    g.drawRoundedRectangle (r, theme().radiusControl, 2.0f);
}
}  // namespace ui
