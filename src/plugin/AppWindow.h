// SPDX-License-Identifier: AGPL-3.0-only
// The standalone app's window (StandaloneApp.cpp): the plug-in's editor in a window that keeps its position and size. A header of its own
// so that the UI tests can open it without the application around it.
#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "UserSettings.h"
#include "WindowLayout.h"

namespace ui
{
// The editor inside the window: the editor keeps its own logical size and scale (the zoom), so it is laid out at the window's size
// divided by the zoom. The window is what the person resizes; the zoom only changes how much of the interface fits in it.
class AppContent : public juce::Component
{
public:
    explicit AppContent (std::unique_ptr<SqnEditor> e) : editor (std::move (e)) { addAndMakeVisible (*editor); }
    void resized() override { fit(); }
    void fit()
    {
        const float z = editor->zoomScale();
        editor->setBounds (0, 0, juce::roundToInt (static_cast<float> (getWidth()) / z), juce::roundToInt (static_cast<float> (getHeight()) / z));
    }
    SqnEditor& ed() { return *editor; }

private:
    std::unique_ptr<SqnEditor> editor;
};

class AppWindow : public juce::DocumentWindow
{
public:
    AppWindow (const juce::String& name, SqnProcessor& proc)
        : juce::DocumentWindow (name, juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId), juce::DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        auto* content = new AppContent (std::unique_ptr<SqnEditor> (static_cast<SqnEditor*> (proc.createEditorIfNeeded())));
        setContentOwned (content, false);  // the window's size is the person's (or the stored one), not the editor's
        setResizable (true, false);
        const float z = content->ed().zoomScale();
        setLimits (z);
        const auto border = getContentComponentBorder();
        // Stored position and size (SPEC-oberflaeche 8 and 10); first start: the default size, centred. Either way it ends up on a display.
        const auto saved = ui::UserSettings::get (kWindowKey);
        if (saved.isEmpty() || ! restoreWindowStateFromString (saved))
        {
            setSize (juce::roundToInt (ui::win::kDefaultW * z) + border.getLeftAndRight(), juce::roundToInt (ui::win::kDefaultH * z) + border.getTopAndBottom());
            centreWithSize (getWidth(), getHeight());
        }
        keepOnDisplay (z);
        lastState = getWindowStateAsString();
        content->ed().onZoomApplied = [this] (float zoom) { zoomApplied (zoom); };
    }
    void closeButtonPressed() override { juce::JUCEApplicationBase::getInstance()->systemRequestedQuit(); }

    // Stored when it changed (called once a second and at quit): position and size, also maximised.
    void saveState()
    {
        const auto state = getWindowStateAsString();
        if (state != lastState)
        {
            lastState = state;
            ui::UserSettings::set (kWindowKey, state);
        }
    }

private:
    static constexpr const char* kWindowKey = "app_window";

    SqnEditor& editor() { return static_cast<AppContent*> (getContentComponent())->ed(); }

    // The smallest window shows 800x500 points at this zoom.
    void setLimits (float z)
    {
        const auto border = getContentComponentBorder();
        setResizeLimits (juce::roundToInt (ui::win::kMinW * z) + border.getLeftAndRight(), juce::roundToInt (ui::win::kMinH * z) + border.getTopAndBottom(),
                         juce::roundToInt (ui::win::kMaxW * z), juce::roundToInt (ui::win::kMaxH * z));
    }
    // Never larger than the display, never below the limits, never off screen (the rule is ui::win::keepOnDisplays, tested alone).
    void keepOnDisplay (float z)
    {
        if (isFullScreen())
            return;
        std::vector<ui::win::Box> areas;
        for (const auto& d : juce::Desktop::getInstance().getDisplays().displays)
            areas.push_back ({ d.userArea.getX(), d.userArea.getY(), d.userArea.getWidth(), d.userArea.getHeight() });
        const auto border = getContentComponentBorder();
        const int minW = juce::roundToInt (ui::win::kMinW * z) + border.getLeftAndRight(), minH = juce::roundToInt (ui::win::kMinH * z) + border.getTopAndBottom();
        const auto cur = getBounds();
        const auto r = ui::win::keepOnDisplays ({ cur.getX(), cur.getY(), cur.getWidth(), cur.getHeight() }, areas, minW, minH);
        const juce::Rectangle<int> b (r.x, r.y, r.w, r.h);
        if (b != cur)
            setBounds (b);
    }
    void zoomApplied (float z)
    {
        setLimits (z);
        keepOnDisplay (z);
        static_cast<AppContent*> (getContentComponent())->fit();
    }

    juce::String lastState;
};
}
