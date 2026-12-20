// Right side: macros and patch settings ("Klang"), and the used knobs k1..k64 ("Regler").
// Changes from the UI are host gestures: begin on drag start, end on drag end (SqnProcessor::beginEdit/endEdit).
#pragma once
#include "PluginProcessor.h"
#include "NoWheelComboBox.h"
#include "Ui.h"

namespace ui
{
// A slider or a combo that edits one patch setting (sqn::Setting).
class SettingControl : public juce::Component
{
public:
    SettingControl (SqnProcessor&, sqn::Setting, const juce::String& label, const juce::String& suffix, std::vector<juce::String> choices = {},
                    std::function<void (const sqn::CommandResult&)> reportError = {});
    void refresh();
    void applyTexts();  // for a control that outlives a language change (the master)
    void setLabel (const juce::String& text) { label.setText (text, juce::dontSendNotification); }
    void setTooltipText (const juce::String& text) { label.setTooltip (text); combo.setTooltip (text); slider_.setTooltip (text); }
    juce::String labelText() const { return label.getText(); }
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    juce::Slider* slider() { return choices_ ? nullptr : &slider_; }
    juce::ComboBox* comboBox() { return choices_ ? &combo : nullptr; }  // tests
    sqn::Setting settingId() const { return setting; }
    static constexpr int kHeight = 28;

private:
    void applyTheme();
    SqnProcessor& proc;
    sqn::Setting setting;
    bool choices_;
    bool refreshing = false;
    juce::String baseText, unit;
    juce::Label label;
    juce::Slider slider_;
    NoWheelComboBox combo;
};

// A value with a name: macro (rotary) or used knob (linear row). Double-click on the name renames it.
class ParamControl : public juce::Component
{
public:
    ParamControl (SqnProcessor&, sqn::ParamKind, int index, bool rotary, std::function<void (const sqn::CommandResult&)> reportError);
    void refresh();
    juce::Label& captionLabel() { return caption; }  // tests: the name that a double-click edits
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kRowHeight = 28;

private:
    void applyTheme();
    SqnProcessor& proc;
    sqn::ParamKind kind;
    int index;
    bool rotary;
    bool refreshing = false;
    juce::Label caption, range;
    juce::Slider slider;
};

class SoundPanel : public juce::Component  // macros m1..m8 + settings
{
public:
    SoundPanel (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError);
    void refresh();
    void retext();  // the language changed
    juce::String voicesLabelText() const { return voices->labelText(); }
    ParamControl* macro (int i) { return macros[i]; }  // tests
    SettingControl* setting (sqn::Setting s) { for (auto* c : settings) if (c->settingId() == s) return c; return nullptr; }
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kPreferredHeight = 22 + 2 * 88 + 6 + 22 + 13 * SettingControl::kHeight + 8;

private:
    void applyTheme();
    void build();
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    SettingControl* voices = nullptr;  // its label shows the voice cap of the cost rule
    juce::OwnedArray<ParamControl> macros;
    juce::OwnedArray<SettingControl> settings;
    juce::Label macroTitle, settingTitle;
};

class KnobPanel : public juce::Component  // only the knobs a formula reads or a constant is bound to
{
public:
    KnobPanel (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError);
    void refresh();
    void retext();  // the language changed
    int shownKnobs() const { return rows.size(); }
    ParamControl* row (int i) { return rows[i]; }  // tests
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }

private:
    void applyTheme();
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    std::vector<int> shown;
    juce::OwnedArray<ParamControl> rows;
    juce::Label empty;
    juce::Viewport view;
    juce::Component content;
};
}
