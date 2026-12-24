// SPDX-License-Identifier: AGPL-3.0-only
// The simple view (docs/SPEC-oberflaeche-v1.0.md section 2): macros, the XY pad when the patch uses it, the sound settings, the
// effects and a picture of the sound. No formulas, no slots. It has no state of its own: every control is the same component the
// expert view uses, on the same document, so switching views changes neither the patch nor the undo history. The preset menu,
// undo/redo, the master and the meter are in the header, which both views share.
#pragma once
#include "DicePanel.h"
#include "CurveView.h"
#include "MorphPanel.h"
#include "PluginProcessor.h"
#include "SidePanels.h"
#include "Ui.h"
#include "sqn/curves.h"

namespace ui
{
class SimpleView : public juce::Component
{
public:
    SimpleView (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError, MacroLearn&, std::function<void()> diceHelp);
    void refresh();
    void retext();  // the language changed
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    // The height this view needs at least; in a lower window the editor scrolls it.
    int minimumHeight (int availableHeight) const { return isTight (availableHeight) ? kTightHeight : kNormalHeight; }

    // For the tests and the gallery.
    ParamControl& macro (int i) { return *macros[i]; }
    bool macroUsed (int i) const { return used[static_cast<size_t> (i)]; }
    juce::String macroHintText() const { return macroHint.isVisible() ? macroHint.getText() : juce::String(); }
    SettingControl* setting (sqn::Setting s);  // a sound control or an effect control
    EffectsPanel& effectsPanel() { return effects; }
    XyPad& xy() { return xyPad; }
    DicePanel& dice() { return dicePanel; }
    CurveView* envelopeCurve() { return envelope.get(); }  // nullptr without an Amp slot
    CurveView* waveCurve() { return wave.get(); }          // nullptr without an Osc slot

private:
    static constexpr int kPad = 8;
    // Heights of the fixed parts, roomy and tight (the tight one fits the standalone app at 800 x 500 with its keyboard).
    static constexpr int kRowH = 28, kTightRowH = 22, kMacroH = 100, kTightMacroH = 72, kTitleH = 22, kTightTitleH = 18;
    static constexpr int kSoundRows = 7;
    static constexpr int kMinCurveH = 72, kMaxCurveH = 400, kMaxMacroH = 150;
    static constexpr int kDiceH = DicePanel::kRowsHeight + 6;
    static constexpr int kNormalHeight = kDiceH + 4 + kTitleH + kMacroH + 6 + EffectsPanel::kSimpleTitle + kSoundRows * kRowH + 4;
    static constexpr int kTightHeight = kDiceH + 4 + kTightTitleH + kTightMacroH + 4 + EffectsPanel::kSimpleTitle + kSoundRows * kTightRowH + 4;
    bool isTight (int height) const { return height < kNormalHeight + kMinCurveH; }  // the small windows give the curves room first
    void build();
    void applyTheme();
    void updateCurves();

    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    MacroLearn& learn;
    sqn::curves::CurveSource curveSource;
    std::unique_ptr<CurveView> envelope, wave;
    sqn::SlotId envelopeSlot = 0, waveSlot = 0;
    juce::OwnedArray<ParamControl> macros;
    std::array<bool, sqn::kNumMacros> used {};
    XyPad xyPad;
    DicePanel dicePanel;
    bool xyShown = false;
    juce::OwnedArray<SettingControl> sound;
    EffectsPanel effects;
    juce::Label macroTitle, macroHint, soundTitle, xyTitle;
};
}
