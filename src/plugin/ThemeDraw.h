// Drawing helpers that only exist because of theme tokens: the glow (a blurred halo, cached), the background pattern
// (style.background, geometry.gridSize/gridColor) and the decoration (style.decoration). Message thread, inside paint().
#pragma once
#include "Ui.h"

namespace ui
{
// A soft halo around a rounded rectangle. Blurring is expensive (worse on HiDPI), so the halo is rendered once into an image and
// redrawn from it; it is rebuilt only when the size, the colour, the radius or the pixel density of the screen changes (a window
// moved to another monitor reports the new density on its next paint). Glow off (strength 0) draws nothing and frees the image.
class GlowCache
{
public:
    // `shape` is the rectangle that glows (component coordinates), `colour` the glow colour, `alpha` how strong (0..1, multiplied
    // with the theme's and the user's glow strength; changing it never rebuilds the image).
    void paint (juce::Graphics& g, juce::Rectangle<float> shape, float corner, juce::Colour colour, float alpha)
    {
        const float strength = glowStrength() * alpha;
        const float radius = theme().glowRadius;
        if (strength <= 0.001f || radius <= 0.0f || shape.isEmpty())
        {
            image = {};
            return;
        }
        const float scale = static_cast<float> (g.getInternalContext().getPhysicalPixelScaleFactor());
        const float pad = radius * 2.0f;
        const juce::Point<int> size (static_cast<int> (std::ceil ((shape.getWidth() + 2 * pad) * scale)), static_cast<int> (std::ceil ((shape.getHeight() + 2 * pad) * scale)));
        if (! image.isValid() || key.w != size.x || key.h != size.y || ! juce::exactlyEqual (key.corner, corner) || key.colour != colour || ! juce::exactlyEqual (key.radius, radius) || ! juce::exactlyEqual (key.scale, scale))
        {
            key = { size.x, size.y, corner, colour, radius, scale };
            image = juce::Image (juce::Image::ARGB, size.x, size.y, true);
            {
                juce::Graphics ig (image);
                ig.setColour (colour);
                ig.fillRoundedRectangle (pad * scale, pad * scale, shape.getWidth() * scale, shape.getHeight() * scale, corner * scale);
            }
            juce::ImageConvolutionKernel kernel (1 + 2 * static_cast<int> (std::ceil (radius * scale)));
            kernel.createGaussianBlur (radius * scale);
            juce::Image blurred (juce::Image::ARGB, size.x, size.y, true);
            kernel.applyToImage (blurred, image, blurred.getBounds());
            image = blurred;
        }
        g.setOpacity (juce::jlimit (0.0f, 1.0f, strength));
        g.drawImage (image, juce::Rectangle<float> (shape.getX() - pad, shape.getY() - pad, static_cast<float> (size.x) / scale, static_cast<float> (size.y) / scale),
                     juce::RectanglePlacement::stretchToFit);
    }

    // For tests: the pixel density and size of the cached image (0 when there is none).
    float cachedScale() const { return image.isValid() ? key.scale : 0.0f; }
    juce::Point<int> cachedSize() const { return image.isValid() ? juce::Point<int> (key.w, key.h) : juce::Point<int>(); }

private:
    struct Key
    {
        int w = 0, h = 0;
        float corner = 0;
        juce::Colour colour;
        float radius = 0, scale = 0;
    } key;
    juce::Image image;
};

// Dots or lines in the theme's grid colour (nothing for "none").
inline void paintBackground (juce::Graphics& g, juce::Rectangle<int> area)
{
    const auto& t = theme();
    if (t.background == sqn::ThemeBackground::None)
        return;
    const int step = juce::jmax (4, static_cast<int> (std::round (t.gridSize)));
    g.setColour (col::gridColour());
    if (t.background == sqn::ThemeBackground::Grid)
    {
        for (int x = area.getX() + step; x < area.getRight(); x += step)
            g.fillRect (x, area.getY(), 1, area.getHeight());
        for (int y = area.getY() + step; y < area.getBottom(); y += step)
            g.fillRect (area.getX(), y, area.getWidth(), 1);
        return;
    }
    for (int y = area.getY() + step / 2; y < area.getBottom(); y += step)
        for (int x = area.getX() + step / 2; x < area.getRight(); x += step)
            g.fillRect (x - 1, y - 1, 2, 2);
}

// Warning stripes (accent and onAccent) in a strip, for the theme with style.decoration = hazardStripes.
inline void paintDecoration (juce::Graphics& g, juce::Rectangle<int> strip)
{
    if (theme().decoration != sqn::ThemeDecoration::HazardStripes)
        return;
    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (strip);
    g.fillAll (col::onAccent());
    g.setColour (col::accent());
    const int h = strip.getHeight(), step = h * 2;
    for (int x = strip.getX() - h; x < strip.getRight() + h; x += step)
    {
        juce::Path p;
        p.addQuadrilateral (static_cast<float> (x), static_cast<float> (strip.getBottom()), static_cast<float> (x + h), static_cast<float> (strip.getBottom()),
                            static_cast<float> (x + 2 * h), static_cast<float> (strip.getY()), static_cast<float> (x + h), static_cast<float> (strip.getY()));
        g.fillPath (p);
    }
}
}
