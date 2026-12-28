// Right side: macros and patch settings ("Klang"), and the used knobs k1..k64 ("Regler").
// Changes from the UI are host gestures: begin on drag start, end on drag end (SqnProcessor::beginEdit/endEdit).
#pragma once
#include "DicePanel.h"
#include "PluginProcessor.h"
#include "NoWheelComboBox.h"
#include "Ui.h"

namespace ui
{
// The MIDI-learn items of a control's context menu (the app only, SPEC-oberflaeche section 10): "MIDI-Learn" and "remove the assignment".
// `id` is the host parameter ID; ids 30 and 31 are the items.
void addMidiLearnItems (juce::PopupMenu&, SqnProcessor&, const std::string& hostParamId);
bool applyMidiLearnChoice (SqnProcessor&, const std::string& hostParamId, int menuId);  // true when the id was one of the two
// The "Go to" submenu of a control: every place that belongs to `source`; off when there is none. Returns the targets behind the
// ids kGoToId + i (empty outside an editor).
std::vector<sqn::Target> addGoToMenu (juce::PopupMenu&, juce::Component& from, const sqn::Document&, sqn::Target source);
// True when the id was one of them (then it jumped; `from` may be gone).
bool applyGoToChoice (juce::Component& from, const std::vector<sqn::Target>& offered, int menuId);

// The range a macro sweeps on a knob: a bar under the knob's row with two handles (drag them, or the bar to shift both) and a mark at the
// macro's current position. The macro runs lo..hi in the knob's own units, drawn over the knob's min..max.
class RangeBand : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onBegin, onEnd;
    std::function<void (float lo, float hi)> onChange;  // while dragging
    void setState (float min, float max, float lo, float hi, float macroValue);
    float lo() const { return lo_; }
    float hi() const { return hi_; }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    static constexpr int kHeight = 12;
    static constexpr int kHandlePad = 6;

private:
    float xOf (float v) const;
    float valueAt (float x) const;
    float min_ = 0.0f, max_ = 1.0f, lo_ = 0.0f, hi_ = 1.0f, macro_ = 0.0f;
    enum class Grab { None, Lo, Hi, Both } grab = Grab::None;
    float grabOffsetLo = 0.0f, grabOffsetHi = 0.0f;
    FinePointer pointer;
};

// A slider or a combo that edits one patch setting (sqn::Setting).
class SettingControl : public juce::Component
{
public:
    SettingControl (SqnProcessor&, sqn::Setting, const juce::String& label, const juce::String& suffix, std::vector<juce::String> choices = {},
                    std::function<void (const sqn::CommandResult&)> reportError = {});
    void refresh();
    void applyTexts();  // for a control that outlives a language change (the master)
    void setLabel (const juce::String& text) { label.setText (text, juce::dontSendNotification); }
    // The simple view's look: no number box (the value pops up while dragging, `popupParent` holds the bubble), no range band
    // and no automation note under a control a macro drives (the control is only dimmed, its tooltip says why).
    void setSimple (juce::Component& popupParent);
    // The header's look (the master): one row has no room for name, track and value there, so name and value are above and the
    // track below over the whole width. Numeric controls only.
    void setStacked();  // once, for good
    juce::Label& nameLabel() { return label; }  // tests
    // The simple view gives the name half of the width; a longer name asks for more (its column then moves together).
    int neededLabelWidth() const;
    void setSimpleLabelWidth (int w) { if (w != simpleLabelWidth) { simpleLabelWidth = w; resized(); } }
    void setTooltipText (const juce::String& text) { label.setTooltip (text); combo.setTooltip (text); slider_.setTooltip (text); }
    juce::String labelText() const { return label.getText(); }
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    // Context menu: an effect control offers "connect to macro" (ids 1..8 M1..M8, 20 disconnect, SPEC-effekte section 9); in the app, the settings that are
    // host parameters also offer MIDI learn (ids 30, 31).
    juce::PopupMenu buildContextMenu();
    void applyContextChoice (int id);
    void mouseDown (const juce::MouseEvent&) override;
    const std::vector<sqn::Target>& goToTargets() const { return offered; }  // of the last menu, tests
    // Effect controls and the filter resonance driven by a macro: the slider shows what the macro makes of the control and is read-only, a band under
    // the row edits the range. In the simple view the resonance keeps its band too: it stands where the slider was.
    bool isBound() const { return boundMacro >= 0; }
    int boundMacroIndex() const { return boundMacro; }
    RangeBand& rangeBand() { return band; }
    juce::String rangeLabelText() const { return range.getText(); }  // tests: "← name (m1)" when bound
    juce::String automationHint() { return range.getTooltip(); }  // tests: the note on a bound row, empty otherwise
    void moveBand (float lo, float hi);  // what dragging the band does, as one command
    int preferredHeight() const { return kHeight + (boundMacro >= 0 && ! simple ? RangeBand::kHeight + kHintHeight : 0); }
    juce::String automationHintText() const { return hint.isVisible() ? hint.getText() : juce::String(); }  // tests: the visible note
    juce::Slider* slider() { return choices_ ? nullptr : &slider_; }
    juce::ComboBox* comboBox() { return choices_ ? &combo : nullptr; }  // tests
    sqn::Setting settingId() const { return setting; }
    static constexpr int kHeight = 28;
    static constexpr int kHintHeight = 14;

private:
    void applyTheme();
    bool compact() const { return simple && setting == sqn::Setting::FilterResonance; }
    void bindTo (int macro);
    static constexpr int kCompactMacroWidth = 34;
    juce::String macroTitle (int macro) const;
    SqnProcessor& proc;
    sqn::Setting setting;
    bool choices_;
    bool refreshing = false;
    bool simple = false;
    bool stacked = false;
    int simpleLabelWidth = 0;
    int boundMacro = -1;
    std::vector<sqn::Target> offered;
    std::function<void (const sqn::CommandResult&)> reportErrorFn;
    juce::String baseText, unit;
    void fitMacroTexts();  // the range label and hint of a bound row, fitted to their widths
    juce::Label label, range, hint;
    ui::Slider slider_;
    NoWheelComboBox combo;
    RangeBand band;
};

// Macro learn mode (SPEC-oberflaeche section 3): "Connect a knob" in a macro's menu, then move a knob: both are connected. One object per editor,
// shared by the macro cells and the knob rows. `macro` is 0-based, -1 = not learning. onChange tells the editor (message, refresh).
struct MacroLearn
{
    int macro = -1;
    int lastKnob = -1, lastMacro = -1;  // the connection a learn made just now (for the message), -1 = none
    std::function<void()> onChange;
    bool active() const { return macro >= 0; }
    void set (int m)
    {
        if (macro == m)
            return;
        macro = m;
        if (onChange)
            onChange();
    }
};

// A value with a name: macro (rotary), used knob (linear row) or a morph position (linear row). Double-click on the name renames it.
// A knob row has a context menu (right-click): connect to a macro M1..M8, disconnect, default value. A connected knob shows the macro's
// range as a band under the row and its slider is read-only (the macro drives it).
class ParamControl : public juce::Component
{
public:
    ParamControl (SqnProcessor&, sqn::ParamKind, int index, bool rotary, std::function<void (const sqn::CommandResult&)> reportError, MacroLearn&);
    void refresh();
    // The simple view's look of a macro: no learn mode in the menu (there are no knobs to touch there) and no number box.
    void setSimple (juce::Component& popupParent);
    juce::Label& captionLabel() { return caption; }  // tests: the name that a double-click edits
    juce::Label& idLabel() { return idTag; }  // "(k1)" behind the name of a renamed knob or macro
    int paramIndex() const { return index; }
    juce::Rectangle<int> nameAreaBounds() const { return nameArea; }  // tests: what name and id share
    // Knob rows: the name column is as wide as the longest renamed control needs (the owner gives all rows the same width).
    int neededNameWidth() const;
    void setNameWidth (int w) { if (w != nameWidth) { nameWidth = w; resized(); } }
    static constexpr int kNameWidth = 110;
    // The slider's tooltip; a renamed control's names stand in front.
    void setSliderTooltip (const juce::String&);
    // The mouse is over this control's id in a formula.
    void setHighlighted (bool);
    bool isHighlighted() const { return highlighted; }
    void paint (juce::Graphics&) override;
    juce::Slider& sliderRef() { return slider; }
    LockButton& lockButton() { return lock; }  // knob rows only
    RangeBand& rangeBand() { return band; }
    int preferredHeight() const;
    juce::String rangeLabelText() const { return range.getText(); }  // tests: "min … max", or the macro when connected
    // Context menu of a knob row (ids: 1..8 connect to M1..M8, 20 disconnect, 21 default value, kGoToId + i "Go to") or a macro
    // (21, 22 learn mode, "Go to") and its action. Tests call these.
    const std::vector<sqn::Target>& goToTargets() const { return offered; }  // of the last menu, tests
    juce::PopupMenu buildContextMenu();
    void applyContextChoice (int id);
    juce::String automationHint() { return range.getTooltip(); }  // tests: the note on a bound row, empty otherwise
    bool isBound() const { return boundMacro >= 0; }
    int boundMacroIndex() const { return boundMacro; }
    void moveBand (float lo, float hi);  // what dragging the band does, as one command
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kRowHeight = 28;
    static constexpr int kMacroCellHeight = 92;
    static constexpr int kHintHeight = 14;
    juce::String automationHintText() const { return hint.isVisible() ? hint.getText() : juce::String(); }  // tests: the visible note

private:
    void applyTheme();
    void showContextMenu();
    void layoutName();  // name and "(k1)" within nameArea
    bool renamed() const { return title.isNotEmpty(); }
    void bindTo (int macro);
    void learnToThis();  // learn mode: this knob was touched
    juce::String macroTitle (int macro) const;
    SqnProcessor& proc;
    sqn::ParamKind kind;
    int index;
    bool rotary;
    bool simple = false;
    bool refreshing = false;
    LockButton lock;  // the dice leave this knob alone (knob rows of the expert view)
    bool dragIgnored = false;  // a drag that only served to pick the knob in learn mode
    int boundMacro = -1;
    MacroLearn& learn;
    std::vector<sqn::Target> offered;
    std::function<void (const sqn::CommandResult&)> reportError;
    void fitMacroTexts();  // the range label and hint of a bound row, fitted to their widths
    juce::Label caption, range, hint;  // hint: "Automation ruht, solange M1 steuert." under a bound row
    juce::Label idTag;
    juce::String title;  // "Cutoff (k1)" of a renamed knob or macro, else empty
    juce::Rectangle<int> nameArea;
    int nameWidth = kNameWidth;
    bool highlighted = false;
    uint64_t captionPatch = 0;  // Session::patchRevision() the name shown (or being typed) belongs to
    ui::Slider slider;
    RangeBand band;
};

class SoundPanel : public juce::Component  // macros m1..m8 + settings
{
public:
    SoundPanel (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError, MacroLearn&);
    void refresh();
    void retext();  // the language changed
    void setOnly (std::vector<sqn::Setting>);  // the canvas: these settings and nothing else. Once, for good.
    int preferredHeight() const;  // kPreferredHeight plus a band under the control a macro drives
    juce::String voicesLabelText() const { return voices->labelText(); }
    ParamControl* macro (int i) { return macros[i]; }  // tests
    void highlightMacro (int m) { for (int i = 0; i < macros.size(); ++i) macros[i]->setHighlighted (i == m); }  // -1 = none
    SettingControl* setting (sqn::Setting s) { for (auto* c : settings) if (c->settingId() == s) return c; return nullptr; }
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }
    static constexpr int kPreferredHeight = 22 + 2 * ParamControl::kMacroCellHeight + 6 + 22 + 14 * SettingControl::kHeight + 8;

private:
    void applyTheme();
    void build();
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    MacroLearn& learn;
    bool some = false;  // setOnly
    SettingControl* voices = nullptr;  // its label shows the voice cap of the cost rule
    juce::OwnedArray<ParamControl> macros;
    juce::OwnedArray<SettingControl> settings;
    juce::Label macroTitle, settingTitle;
};

// The effects (package 11): chorus, delay, reverb. One section each, built from the fixed effect settings (sqn::Fx). Every control is
// a SettingControl, so it is a patch setting, undoable, and a host parameter (automation, MIDI learn) at the same time.
class EffectsPanel : public juce::Component
{
public:
    EffectsPanel (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError);
    void refresh();
    void retext();  // the language changed
    // The simple view's arrangement: the three effects side by side, only the controls a player reaches for (the others keep
    // their values and stay in the expert view), no explanation text.
    void setSimple (juce::Component& popupParent);
    void setOnly (int effect);  // 1 chorus, 2 delay, 3 reverb (the canvas's node ids): nothing else is shown. Once, for good.
    void setRowHeight (int h) { if (h != rowHeight) { rowHeight = h; resized(); } }
    static constexpr int kSimpleRows = 6, kSimpleTitle = 20;
    static int simpleHeight (int rowH) { return kSimpleTitle + kSimpleRows * rowH; }
    SettingControl* setting (sqn::Setting s) { for (auto* c : controls) if (c->settingId() == s) return c; return nullptr; }  // tests
    juce::String controlLabel (sqn::Setting s) { auto* c = setting (s); return c != nullptr ? c->labelText() : juce::String(); }  // the name in the status line
    int numControls() const { return controls.size(); }
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); if (simpleParent != nullptr) resized(); }  // the fonts differ in width
    static constexpr int kHintHeight = 56;
    static constexpr int kPreferredHeight = 8 + kHintHeight + 3 * (22 + 6) + (4 + 9 + 6) * SettingControl::kHeight + 8;
    int preferredHeight() const;  // kPreferredHeight plus a band under every control a macro drives; the panel resizes itself in refresh()

private:
    void applyTheme();
    void build();
    SqnProcessor& proc;
    void resizedSimple();
    std::function<void (const sqn::CommandResult&)> reportError;
    juce::OwnedArray<SettingControl> controls;
    juce::Label hint, chorusTitle, delayTitle, reverbTitle;
    juce::Component* simpleParent = nullptr;  // set = simple arrangement
    int only = 0;                             // 0 = all three effects
    int rowHeight = SettingControl::kHeight;
};

class KnobPanel : public juce::Component  // only the knobs a formula reads or a constant is bound to
{
public:
    KnobPanel (SqnProcessor&, std::function<void (const sqn::CommandResult&)> reportError, MacroLearn&);
    void refresh();
    void retext();  // the language changed
    int shownKnobs() const { return rows.size(); }
    void setOnlySlot (sqn::SlotId id) { only = id; refresh(); }  // the canvas: the knobs of one slot, no text when there are none
    int preferredHeight() const;  // of all rows
    ParamControl* row (int i) { return rows[i]; }  // tests
    void highlightKnob (int k) { for (auto* r : rows) r->setHighlighted (r->paramIndex() == k); }  // -1 = none
    void resized() override;
    void lookAndFeelChanged() override { applyTheme(); }

private:
    void applyTheme();
    SqnProcessor& proc;
    std::function<void (const sqn::CommandResult&)> reportError;
    MacroLearn& learn;
    std::vector<int> shown;
    sqn::SlotId only = 0;
    juce::OwnedArray<ParamControl> rows;
    juce::Label empty;
    juce::Viewport view;
    juce::Component content;
};
}
