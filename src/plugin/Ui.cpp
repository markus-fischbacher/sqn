#include "Ui.h"

#include <map>

#include "BinaryData.h"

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
std::map<const FontFile*, juce::Typeface::Ptr>& typefaceCache()
{
    static std::map<const FontFile*, juce::Typeface::Ptr> cache;
    return cache;
}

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
void releaseFontCache() { typefaceCache().clear(); }

juce::Font uiFont (float size, bool bold) { return makeFont (theme().fontUi, size * theme().sizeBody / 12.0f, bold); }
juce::Font mono (float size, bool bold) { return makeFont (theme().fontMono, size * theme().sizeBody / 12.0f, bold); }
juce::Font labelFont (bool bold) { return makeFont (theme().fontUi, theme().sizeLabel + 1.0f, bold); }

juce::Label* Look::createSliderTextBox (juce::Slider& s)
{
    auto* l = juce::LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (uiFont (13.0f));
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
}  // namespace ui
