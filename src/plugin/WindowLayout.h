// Window rules of package 9 (SPEC-oberflaeche section 8) as plain functions without any JUCE type, so they can be tested alone:
// default and minimum size, when the compact layout applies (with hysteresis), the zoom steps and how a small display limits the zoom
// and the size. Sizes are logical points: the editor's own coordinates, before the zoom and before the operating system's HiDPI scale.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace ui::win
{
inline constexpr int kDefaultW = 960, kDefaultH = 600;
inline constexpr int kMinW = 800, kMinH = 500;
inline constexpr int kMaxW = 4000, kMaxH = 3000;
inline constexpr int kHysteresis = 20;
inline constexpr int kZoomMin = 75, kZoomMax = 200, kZoomStep = 25, kZoomDefault = 100;
// What a window needs besides its content on a display: title bar, host toolbar, the Dock or the task bar. Proposal, to be confirmed by Maxx.
inline constexpr int kChromeH = 40;

// Compact below 960x600 (width OR height). Once compact, the window must grow 20 points past the limit in both directions to leave it,
// so a drag along the border does not flicker between the two layouts.
inline bool compactLayout (int w, int h, bool wasCompact)
{
    if (wasCompact)
        return ! (w >= kDefaultW + kHysteresis && h >= kDefaultH + kHysteresis);
    return w < kDefaultW || h < kDefaultH;
}

// A stored or typed zoom: 75..200 percent in steps of 25.
inline int clampZoom (int percent)
{
    const int snapped = static_cast<int> (std::lround (static_cast<double> (percent) / kZoomStep)) * kZoomStep;
    return std::clamp (snapped, kZoomMin, kZoomMax);
}

// The zoom that is really applied: the chosen one, but never so large that the minimum window (800x500 points) no longer fits on the
// display (userArea in points: the display minus menu bar, Dock or task bar). A small laptop thus shows 114 percent instead of 125.
inline float effectiveZoom (int chosenPercent, int areaW, int areaH)
{
    const float chosen = static_cast<float> (chosenPercent) / 100.0f;
    const float fitW = static_cast<float> (areaW) / static_cast<float> (kMinW);
    const float fitH = static_cast<float> (areaH - kChromeH) / static_cast<float> (kMinH);
    const float limit = std::floor (std::min (fitW, fitH) * 100.0f) / 100.0f;  // down to the full percent: it must still fit
    return std::max (0.5f, std::min (chosen, limit));
}

// The editor's logical size limited to what the display holds at this zoom (and never below the minimum).
inline void fitToDisplay (int& w, int& h, float zoom, int areaW, int areaH)
{
    const int maxW = std::max (kMinW, static_cast<int> (std::floor (static_cast<float> (areaW) / zoom)));
    const int maxH = std::max (kMinH, static_cast<int> (std::floor (static_cast<float> (areaH - kChromeH) / zoom)));
    w = std::clamp (w, kMinW, std::min (kMaxW, maxW));
    h = std::clamp (h, kMinH, std::min (kMaxH, maxH));
}

inline std::string sizeToString (int w, int h) { return std::to_string (w) + "x" + std::to_string (h); }
inline bool sizeFromString (const std::string& s, int& w, int& h)
{
    int a = 0, b = 0;
    if (std::sscanf (s.c_str(), "%dx%d", &a, &b) != 2 || a < kMinW || b < kMinH || a > kMaxW || b > kMaxH)
        return false;
    w = a;
    h = b;
    return true;
}
}
