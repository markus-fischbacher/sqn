// The two small displays at the right end of the status line, in plug-in and app (docs/SPEC-oberflaeche-v1.0.md section 15):
// the MIDI lamp and the CPU meter. Both read what the audio thread published (sqn/status_meters.h), and both repaint only when
// what they show changes.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

#include "PluginProcessor.h"
#include "ThemeDraw.h"
#include "Ui.h"

namespace ui
{
// Lit for a moment for every note, controller, pitch bend and program change from outside. Off: a ring; on: a full dot with a
// glow (the shape changes, not only the colour). A click asks "Kein Ton?".
class MidiLampDisplay : public juce::Button
{
public:
    explicit MidiLampDisplay (const SqnProcessor&);
    void tick (double nowMs);  // the editor's timer
    void retext();
    bool isLit() const { return lit; }
    int paints() const { return paintCount; }  // tests
    juce::String getTooltip() override;        // says what came last, read when it is asked for
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;
    static constexpr int kWidth = 48;
    static constexpr double kLitMs = 150.0;

    // "Note C4 (60), Kanal 1"; empty before the first message.
    static juce::String describe (const sqn::MidiActivity::Message&);

private:
    const SqnProcessor& proc;
    uint32_t seen;
    double litUntil = 0.0;
    bool lit = false;
    int paintCount = 0;
    GlowCache glow;
};

// "CPU", the smoothed load in percent and a bar under them (fill: smoothed load, mark: the highest block of the last seconds). From
// kWarnPercent of that peak on it turns to the warning colour and shows a triangle.
class CpuDisplay : public juce::Component, public juce::TooltipClient
{
public:
    explicit CpuDisplay (const SqnProcessor&);
    void tick (double nowMs);  // the editor's timer; the shown values change at most every kRefreshMs
    void retext();
    int percent() const { return shownPercent; }
    int peakPercent() const { return shownPeak; }
    bool warning() const { return warn; }
    int paints() const { return paintCount; }  // tests
    juce::String getTooltip() override;
    void paint (juce::Graphics&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    static constexpr int kWidth = 84;
    static constexpr double kRefreshMs = 250.0;
    static constexpr double kStalledMs = 500.0;  // no block for this long: the host does not call us, SQN needs nothing
    // Why 70: this is SQN alone. The same block time also has to hold the host, the other plug-ins and the system, and one block
    // that takes longer than its own length is a click. The budget of the plan is 25 % for the heaviest reference patch.
    static constexpr int kWarnPercent = 70;

private:
    void updateTitle();
    const SqnProcessor& proc;
    uint32_t seenBlocks = 0;
    double lastBlockAt = 0.0, nextRefresh = 0.0;
    int shownPercent = 0, shownPeak = 0;
    bool warn = false;
    int paintCount = 0;
};
}
