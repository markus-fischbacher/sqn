#include "PluginEditor.h"

#include "HelpPages.h"
#include "TestWindow.h"
#include "UserSettings.h"
#include "WindowLayout.h"
#include "sqn/reference_catalog.h"

namespace ui
{
void MeterBar::update (float peakLinear, float dt)
{
    const float db = juce::Decibels::gainToDecibels (peakLinear, -90.0f);
    levelDb = db > levelDb ? db : juce::jmax (db, levelDb - 40.0f * dt);  // fast attack, 40 dB/s fall
    if (db >= holdDb)
    {
        holdDb = db;
        holdAge = 0.0f;
    }
    else if ((holdAge += dt) > 1.5f)
        holdDb = juce::jmax (db, holdDb - 20.0f * dt);
    repaint();
}

void MeterBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0, 5);
    const float corner = juce::jmin (theme().radiusControl, r.getHeight() * 0.5f);
    const auto level = levelDb > -3.0f ? col::error() : levelDb > -12.0f ? col::warn() : col::good();
    glow.paint (g, r, corner, level, juce::jlimit (0.0f, 1.0f, (levelDb + 60.0f) / 60.0f));  // a halo that grows with the level
    g.setColour (col::field());
    g.fillRoundedRectangle (r, corner);
    auto x = [&] (float db) { return r.getX() + r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); };
    g.setColour (level);
    g.fillRoundedRectangle (r.withRight (x (levelDb)), corner);
    g.setColour (col::text());
    if (holdDb > -59.0f)
        g.fillRect (x (holdDb) - 1.0f, r.getY(), 2.0f, r.getHeight());
    g.setColour (col::line());
    g.drawRoundedRectangle (r, corner, theme().borderWidth);
}

void GearButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (4.0f);
    const float outer = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;
    juce::Path gear;
    gear.addStar (r.getCentre(), 8, outer * 0.72f, outer, 0.0f);
    gear.addEllipse (juce::Rectangle<float> (outer * 0.7f, outer * 0.7f).withCentre (r.getCentre()));
    gear.setUsingNonZeroWinding (false);  // the second shape is the hole
    g.setColour (down || highlighted ? col::accent() : col::dim());
    g.fillPath (gear);
}

// Symbols are drawn from paths and ASCII text: no font has to contain a special glyph.
void HeaderButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    if (! iconMode)
    {
        juce::TextButton::paintButton (g, highlighted, down);
        return;
    }
    auto& look = getLookAndFeel();
    look.drawButtonBackground (g, *this, findColour (getToggleState() ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId), highlighted, down);
    const auto r = getLocalBounds().toFloat().reduced (juce::jmax (6.0f, (static_cast<float> (getWidth()) - 16.0f) * 0.5f), 0.0f).withSizeKeepingCentre (16.0f, 16.0f);
    const auto colour = ! isEnabled() ? col::dim().withAlpha (0.45f) : highlighted || down ? col::accent() : col::text();
    g.setColour (colour);
    const float line = juce::jmax (1.5f, theme().borderWidth);
    switch (icon)
    {
        case Icon::Undo:
        case Icon::Redo:
        {
            // A three-quarter arc with an arrow head at its open end; redo is the mirror image.
            juce::Path arc, head;
            const auto c = r.getCentre().translated (0.0f, 1.0f);
            arc.addCentredArc (c.x, c.y, 5.5f, 5.5f, 0.0f, -1.2f, 2.2f, true);
            const float ax = c.x + 5.5f * std::sin (-1.2f), ay = c.y - 5.5f * std::cos (-1.2f);
            head.addTriangle (ax - 3.0f, ay - 0.5f, ax + 3.5f, ay - 3.5f, ax + 3.0f, ay + 3.5f);
            if (icon == Icon::Redo)
            {
                const auto flip = juce::AffineTransform::scale (-1.0f, 1.0f, r.getCentreX(), r.getCentreY());
                arc.applyTransform (flip);
                head.applyTransform (flip);
            }
            g.strokePath (arc, juce::PathStrokeType (line));
            g.fillPath (head);
            break;
        }
        case Icon::View:  // two arrows, one each way: "the other view"
        {
            juce::Path p;
            const auto c = r.getCentre();
            p.addArrow ({ c.x - 7.0f, c.y - 3.5f, c.x + 7.0f, c.y - 3.5f }, line, 6.0f, 5.0f);
            p.addArrow ({ c.x + 7.0f, c.y + 3.5f, c.x - 7.0f, c.y + 3.5f }, line, 6.0f, 5.0f);
            g.fillPath (p);
            break;
        }
        case Icon::Reference:
            g.setFont (uiFont (12.0f, true));
            g.drawText ("f(x)", getLocalBounds(), juce::Justification::centred);
            break;
        case Icon::Panic:  // a filled square: "stop"
            g.fillRoundedRectangle (r.reduced (2.5f), 2.0f);
            break;
        case Icon::Theme:
        {
            const float d = 6.0f;
            g.setColour (col::accent());
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ r.getCentreX() - 4.0f, r.getCentreY() - 3.0f }));
            g.setColour (col::good());
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ r.getCentreX() + 4.0f, r.getCentreY() - 3.0f }));
            g.setColour (col::warn());
            g.fillEllipse (juce::Rectangle<float> (d, d).withCentre ({ r.getCentreX(), r.getCentreY() + 4.0f }));
            break;
        }
    }
}

void ClipLamp::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    if (lit)
        glow.paint (g, r, r.getHeight() * 0.5f, col::error(), 1.0f);
    g.setColour (lit ? col::error() : col::line());
    g.fillEllipse (r);
}
}

// ------------------------------------------------------------------------------------------------ editor

SqnEditor::SqnEditor (SqnProcessor& p)
    : AudioProcessorEditor (p),
      proc (p),
      master (p, sqn::Setting::MasterGainDb, "Master", " dB", {}, [this] (const sqn::CommandResult& r) { showMessage (r); }),
      slots (p, [this] (const sqn::CommandResult& r) { showMessage (r); }, [this] (const sqn::Diagnostic& d) { showHelp (d); },
             [this] (const juce::KeyPress& k) { return handleShortcut (k); },
             [this] (const juce::String& text, const sqn::Diagnostic* d) { showStatusMessage (text, d); }),
      sound (p, [this] (const sqn::CommandResult& r) { showMessage (r); }, learn),
      knobs (p, [this] (const sqn::CommandResult& r) { showMessage (r); }, learn),
      morph (p, [this] (const sqn::CommandResult& r) { showMessage (r); }, learn),
      effects (p, [this] (const sqn::CommandResult& r) { showMessage (r); }),
      canvas (p, slots.curves(), [this] (const sqn::CommandResult& r) { showMessage (r); }, learn),
      dicePanel_ (p, ui::DicePanel::Layout::Column, [this] { openDiceHelp(); })
{
    learn.onChange = [this] { learnChanged(); };
    proc.reloadBlocks (false);  // the user's blocks: update hints and typed calls know them before the library is opened
    slots.onLibrary = [this] { openLibrary(); };
    assist.blocks = [this] { return &proc.blockLibrary(); };
    assist.document = [this] { return &proc.session().document(); };
    assist.onHoverParam = [this] { showHoveredParam(); };
    setLookAndFeel (look);
    setWantsKeyboardFocus (true);
    ui::reloadLangFromSettings();

    title.setText ("Sine Qua Non", juce::dontSendNotification);

    if (proc.appMode())
    {
        keyboardVisible = ui::UserSettings::get ("app_show_keyboard", "1") != "0";
        appBarPtr = std::make_unique<ui::AppBar> (proc, [this] (const juce::String& t) { showMessage (t); }, [this] { openAudioSettings(); });
        appBarPtr->onFolderChanged = [this] { if (audioPanel != nullptr) audioPanel->refreshFolder(); };
        appKeys = std::make_unique<ui::AppKeyboard> (proc);
        appKeys->setVisible (keyboardVisible);
        addAndMakeVisible (*appBarPtr);
        addChildComponent (*appKeys);
        appKeys->setVisible (keyboardVisible);
    }

    presetButton.onClick = [this] { openPresets(); };
    previousPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (1); };
    undoButton.onClick = [this] { undo(); };
    redoButton.onClick = [this] { redo(); };
    referenceButton.onClick = [this] { referenceMenu(); };
    helpButton.onClick = [this]
    {
        if (! statusPage.empty())
            openHelpPage (statusPage);
        else if (statusHasHelp)
            showHelp (statusHelp);
    };
    meter.onClick = [this] { askNoSound(); };
    meter.setMouseCursor (juce::MouseCursor::PointingHandCursor);
    midiLamp.onClick = [this] { askNoSound(); };
    helpButton.setVisible (false);
    themeButton.onClick = [this] { themeMenu(); };
    panicButton.onClick = [this] { panic(); };
    panicButton.setWantsKeyboardFocus (false);  // Space must stay the sustain key of the app, not click Panic
    panicButton.setMouseClickGrabsKeyboardFocus (false);
    zoomButton.onClick = [this] { zoomMenu(); };
    settingsButton.onClick = [this] { settingsMenu(); };
    viewButton.onClick = [this] { setView (currentView == View::Simple ? View::Expert : View::Simple); };
    viewButton.setMouseClickGrabsKeyboardFocus (false);  // reachable with Tab; a click leaves the keys where they are (the app's keyboard)
    mcpHost = &proc.mcp();
    proc.mcp().setConfirmUi (true);  // from now on a change can wait as a proposal, also while this window is closed
    mcpButton.onClick = [this] { openMcpPanel (mcpButton.getToggleState() ? ui::McpPanel::Page::Proposals : ui::McpPanel::Page::Setup); };
    mcpButton.setMouseClickGrabsKeyboardFocus (false);
    addChildComponent (mcpButton);
    keepButton.onClick = [this]
    {
        if (keepClockMs() < keepQuietUntil)
            return;  // it has only just said what a release would do
        mcpHost->keepSound (keepMeasured);
        updateMcpBadge();
    };
    keepButton.setMouseClickGrabsKeyboardFocus (false);
    keepButton.setWantsKeyboardFocus (false);  // no Return or Space releases by accident
    addChildComponent (keepButton);
    showExpertButton.onClick = [this] { showProblemInExpert(); };
    showExpertButton.setMouseClickGrabsKeyboardFocus (false);
    simplePort.setScrollBarsShown (true, false);
    simplePort.setScrollBarThickness (14);
    addChildComponent (simplePort);
    addChildComponent (showExpertButton);
    addChildComponent (mark);  // where a jump arrived
    addChildComponent (tourMark);

    cost.setJustificationType (juce::Justification::centredRight);

    tabs.setTabBarDepth (28);
    tabs.getTabbedButtonBar().setFocusContainerType (juce::Component::FocusContainerType::none);  // Tab goes on into the tab names (JUCE keeps them to the bar)
    tabs.addTab (ui::tr (ui::Text::tab_sound), ui::col::bg(), &soundView, false);  // applyTexts() renames them; the tab colour comes from applyTheme()
    tabs.addTab (ui::tr (ui::Text::tab_knobs), ui::col::bg(), &knobs, false);  // (JUCE refuses a tab without a name)
    tabs.addTab (ui::tr (ui::Text::tab_morph), ui::col::bg(), &morphView, false);
    tabs.addTab (ui::tr (ui::Text::tab_functions), ui::col::bg(), &functions, false);
    tabs.addTab (ui::tr (ui::Text::tab_effects), ui::col::bg(), &effectsView, false);  // appended: the indices of the other tabs stay
    tabs.addTab (ui::tr (ui::Text::tab_canvas), ui::col::bg(), &canvas, false);
    tabs.addTab (ui::tr (ui::Text::tab_dice), ui::col::bg(), &diceView, false);
    proc.dice().addChangeListener (this);
    tabs.onChange = [this]
    {
        if (tabs.getCurrentTabIndex() != 5)
            sideTab = tabs.getCurrentTabIndex();
        resized();  // the canvas takes the whole width, the other tabs share the right side
    };
    canvas.flushEdits = [this] { slots.flush(); };
    canvas.makeSlotRow = [this] (sqn::SlotId id) { return slots.makeGuest (id); };
    canvas.onOpenSlot = [this] (sqn::SlotId id)
    {
        showTab (0);
        const int i = proc.session().document().slotIndex (id);
        if (auto* row = slots.row (i))
        {
            slotView.setViewPosition (0, row->getY());
            row->formulaField().grabKeyboardFocus();
        }
    };
    slots.setAssist (&assist);
    slots.onHeightChanged = [this] { layoutSlots(); };
    slots.onSlotAdded = [this]  // the button stays put, so the list scrolls to the new row
    {
        refreshNow();
        if (auto* row = slots.row (slots.rowCount() - 1))
            slotView.setViewPosition (0, juce::jmin (row->getY(), juce::jmax (0, slots.getHeight() - slotView.getViewHeight())));
    };
    assist.fallbackField = [this] () -> ui::FormulaEditor* { auto* r = slots.row (0); return r != nullptr ? &r->formulaField() : nullptr; };
    assist.openHelpPage = [this] (const std::string& file) { return openHelpPage (file); };
    assist.onActiveChanged = [this] { functions.refresh(); };
    applyTexts();

    soundView.setViewedComponent (&sound, false);
    soundView.setScrollBarsShown (true, false);
    soundView.setScrollBarThickness (14);  // content below the fold must be easy to see at the minimum size
    morphView.setViewedComponent (&morph, false);
    morphView.setScrollBarsShown (true, false);
    morphView.setScrollBarThickness (14);
    effectsView.setViewedComponent (&effects, false);
    effectsView.setScrollBarsShown (true, false);
    effectsView.setScrollBarThickness (14);
    diceView.setViewedComponent (&dicePanel_, false);
    diceView.setScrollBarsShown (true, false);
    diceView.setScrollBarThickness (14);
    slotView.setScrollBarThickness (14);
    slotView.setViewedComponent (&slots, false);
    slotView.setScrollBarsShown (true, false);

    slotColumn.setInterceptsMouseClicks (false, true);
    slotColumn.addAndMakeVisible (slotView);
    slotColumn.addAndMakeVisible (slots.bar());

    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &subtitle, &previousPreset, &presetButton, &nextPreset, &undoButton, &redoButton, &referenceButton, &themeButton, &settingsButton, &zoomButton, &panicButton, &viewButton, &master, &meter, &lamp,
                                                                        &slotColumn, &tabs, &status, &cost, &helpButton, &midiLamp, &cpu })
        addAndMakeVisible (c);

    proc.session().addListener (this);
    // The user's presets, on their own thread: a loaded project finds its origin, and the arrows know them.
    proc.presetService().refresh ([safe = juce::Component::SafePointer<SqnEditor> (this)] { if (safe != nullptr) safe->updatePresetHeader(); });
    currentView = storedView();
    applyTheme();
    master.setStacked();  // after the theme: it makes the number box anew, with the theme's colours
    applyView();
    refreshNow();
    updateMcpBadge();
    if (proc.startChoicePending())
        openTemplatePicker();
    if (appBarPtr != nullptr && appBarPtr->showsNoAudio())
        showMessage (ui::tr (ui::Text::app_no_audio));  // the first start without a device: the way to the settings is the button

    // Window: the zoom is global, the size (in points) is the last one a person gave a window of a plug-in; the app's window is stored by the
    // app itself. Both are limited to the display they open on.
    {
        const auto stored = ui::UserSettings::get ("zoom");
        zoomPct = stored.isNotEmpty() && stored.containsOnly ("0123456789") ? ui::win::clampZoom (stored.getIntValue()) : ui::win::kZoomDefault;  // a damaged value: 100 %
    }
    int w = ui::win::kDefaultW, h = ui::win::kDefaultH;
    if (! proc.appMode())
        ui::win::sizeFromString (ui::UserSettings::get ("window_size").toStdString(), w, h);
    if (! proc.appMode())
    {
        setResizable (true, true);
        setResizeLimits (ui::win::kMinW, ui::win::kMinH, ui::win::kMaxW, ui::win::kMaxH);
    }
    lastDisplayArea = displayArea();
    lastDisplayScale = displayPixelScale();
    zoomEff = ui::win::effectiveZoom (zoomPct, lastDisplayArea.getWidth(), lastDisplayArea.getHeight());
    setScaleFactor (zoomEff);
    ui::win::fitToDisplay (w, h, zoomEff, lastDisplayArea.getWidth(), lastDisplayArea.getHeight());
    setSize (w, h);
    zoomButton.setButtonText (juce::String (zoomPct) + " %");
    zoomButton.setTooltip (ui::tr (ui::Text::header_zoom_tooltip));
    windowReady = true;
    proc.onAutomationIgnored = [this] (bool effect, int index, int macro)
    {
        const sqn::ParamRef ref { sqn::ParamKind::Knob, index };
        const auto name = effect ? effects.controlLabel (static_cast<sqn::Setting> (sqn::kFirstEffectSetting + index))
                          : sqn::paramAlias (proc.session().document(), ref, ui::lang()).empty() ? "K" + juce::String (index + 1)
                          : ui::controlTitle (proc.session().document(), ref);
        showMessage (ui::tr (ui::Text::param_automation_ignored, { { "knob", name }, { "macro", ui::macroTitle (proc.session().document(), macro) } }));
    };
    startTimerHz (30);
    ui::addLangListener (this);
    // The panels' sliders were built before this window had the look, so their number boxes still have JUCE's default colours: one
    // restyle of everything now, so the window starts exactly as it looks after any later theme or glow change.
    sendLookAndFeelChange();
    themes->addListener (this);  // last: it may deliver a message right away (a chosen theme that is gone)
}

SqnEditor::~SqnEditor()
{
    proc.endOpenEdits();  // closed by a key while the mouse button is down
    proc.onAutomationIgnored = nullptr;
    proc.dice().removeChangeListener (this);
    themes->removeListener (this);
    ui::removeLangListener (this);
    stopTimer();
    if (sizeDirty && isShowing())
        saveWindowSize();
    cancelPendingUpdate();
    slots.flush();  // a formula typed a moment ago must not get lost when the window closes
    proc.stopPreview();
    browser.reset();
    library.reset();
    mcpOverlay.reset();
    learn.onChange = nullptr;
    proc.session().removeListener (this);
    picker.reset();
    diceView.setViewedComponent (nullptr, false);
    simplePort.setViewedComponent (nullptr, false);
    simple.reset();
    helpOverlay.reset();
    audioPanel.reset();
    diagnostics.reset();
    about.reset();
    appKeys.reset();  // releases every note and the pedal
    appBarPtr.reset();
    setLookAndFeel (nullptr);
}

void SqnEditor::paint (juce::Graphics& g)
{
    g.fillAll (ui::col::bg());
    ui::paintBackground (g, getLocalBounds().withTrimmedTop (48).withTrimmedBottom (30));
    g.setColour (ui::col::panel());  // header and status line are panels (SPEC-themes 3.1)
    g.fillRect (0, 0, getWidth(), 48);
    g.fillRect (0, getHeight() - 30, getWidth(), 30);
    g.setColour (ui::col::line());
    g.drawHorizontalLine (48, 0.0f, static_cast<float> (getWidth()));
    g.drawHorizontalLine (getHeight() - 30, 0.0f, static_cast<float> (getWidth()));
    ui::paintDecoration (g, { 0, 49, getWidth(), 3 });
}

juce::String SqnEditor::sizeOverlayText() const
{
    return juce::String (getWidth()) + juce::String (juce::CharPointer_UTF8 (" \xc3\x97 ")) + juce::String (getHeight());
}

void SqnEditor::paintOverChildren (juce::Graphics& g)
{
    if (juce::Time::getMillisecondCounterHiRes() >= sizeShownUntil)
        return;
    const auto text = sizeOverlayText();
    auto r = juce::Rectangle<int> (86, 22).withCentre ({ getWidth() / 2, getHeight() / 2 });
    g.setColour (ui::col::panel().withAlpha (0.92f));
    g.fillRoundedRectangle (r.toFloat(), ui::theme().radiusControl);
    g.setColour (ui::col::accent());
    g.drawRoundedRectangle (r.toFloat(), ui::theme().radiusControl, ui::theme().borderWidth);
    g.setColour (ui::col::text());
    g.setFont (ui::uiFont (13.0f));
    g.drawText (text, r, juce::Justification::centred);
}

void SqnEditor::resized()
{
    // The size overlay is for a real size change only (not for the re-layouts a document change causes).
    if (isShowing() && (getWidth() != lastWidth || getHeight() != lastHeight))
        sizeShownUntil = juce::Time::getMillisecondCounterHiRes() + 1200.0;
    lastWidth = getWidth();
    lastHeight = getHeight();
    if (windowReady && ! proc.appMode())
    {
        sizeDirty = true;  // the person's size: stored a moment after the last change
        sizeDirtyAt = juce::Time::getMillisecondCounterHiRes();
    }
    const bool wasCompact = compact;
    compact = ui::win::compactLayout (getWidth(), getHeight(), windowReady && compact);
    if (compact != wasCompact || ! windowReady)
        applyHeaderMode();
    updateThemeButton();
    auto r = getLocalBounds();
    auto head = r.removeFromTop (48).reduced (10, 6);
    auto name = head.removeFromLeft (146);  // the view switch took its room from the buttons; the master keeps its width
    title.setBounds (name.removeFromTop (26));
    subtitle.setBounds (name);
    head.removeFromLeft (4);
    // Three tiers: compact (below 960x600) has symbols without labels, the normal header has the labels, the wide one (from 1200) also the
    // theme's name. The meter and the preset button follow.
    const bool wide = ! compact && getWidth() >= ui::win::kWideHeaderW;
    auto preset = head.removeFromLeft (compact ? 120 : wide ? 190 : 128).reduced (0, 5);  // the arrows are inside it: nothing else moves
    previousPreset.setBounds (preset.removeFromLeft (18));
    nextPreset.setBounds (preset.removeFromRight (18));
    presetButton.setBounds (preset.reduced (1, 0));
    head.removeFromLeft (6);
    undoButton.setBounds (head.removeFromLeft (compact ? 34 : 54).reduced (0, 5));
    head.removeFromLeft (4);
    redoButton.setBounds (head.removeFromLeft (compact ? 34 : 54).reduced (0, 5));
    head.removeFromLeft (4);
    // The view switch sits before everything that only one view has, so it stays in place when it is clicked.
    viewButton.setBounds (head.removeFromLeft (compact ? 34 : 64).reduced (0, 5));
    head.removeFromLeft (4);
    referenceButton.setVisible (currentView == View::Expert);  // the formula reference: there are no formulas in the simple view
    if (referenceButton.isVisible())
    {
        referenceButton.setBounds (head.removeFromLeft (compact ? 40 : 72).reduced (0, 5));
        head.removeFromLeft (4);
    }
    themeButton.setBounds (head.removeFromLeft (compact ? 34 : wide ? 120 : 54).reduced (0, 5));
    head.removeFromLeft (4);
    settingsButton.setBounds (head.removeFromLeft (28).reduced (0, 5));
    head.removeFromLeft (4);
    zoomButton.setBounds (head.removeFromLeft (compact || ! wide ? 48 : 56).reduced (0, 5));
    head.removeFromLeft (4);
    panicButton.setBounds (head.removeFromLeft (wide ? 76 : compact ? 34 : 28).reduced (0, 5));
    // The symbol (with its tooltip) is enough where room is short; the wide header has the word.
    panicButton.setIconMode (! wide);
    panicButton.setButtonText (wide ? ui::tr (ui::Text::header_panic) : juce::String());
    lamp.setBounds (head.removeFromRight (20).reduced (0, 8));
    meter.setBounds (head.removeFromRight (compact ? 44 : wide ? 130 : 66));
    head.removeFromRight (compact ? 4 : 10);
    // Name and value above, the track below over the whole width: one row left no track at the default size.
    master.setBounds (head.removeFromRight (juce::jmin (220, head.getWidth())).withTrimmedLeft (compact ? 6 : 4));  // apart from Panic

    r.removeFromBottom (30);
    layoutFooter();
    mcpArea = r.withTrimmedLeft (getWidth() - ui::McpPanel::widthFor (getWidth())).reduced (4);
    layoutApp (r);
    // The library takes the place of the slot list; over the wide canvas it takes the same column.
    libraryArea = r.withTrimmedRight (juce::jlimit (360, 440, getWidth() * 38 / 100)).reduced (4);

    const bool simpleShown = simple != nullptr;
    simplePort.setVisible (simpleShown);
    tabs.setVisible (! simpleShown);
    if (simpleShown)
    {
        slotView.setVisible (false);
        slotColumn.setVisible (false);
        // Under the header the theme's decoration line stays visible; in the app layoutApp has kept it free already.
        const auto area = appBarPtr == nullptr ? r.withTrimmedTop (3) : r;
        simplePort.setBounds (area);
        const int needed = simple->minimumHeight (area.getHeight());
        const bool scrolls = needed > area.getHeight();
        simple->setSize (area.getWidth() - (scrolls ? simplePort.getScrollBarThickness() : 0), juce::jmax (needed, area.getHeight()));
    }
    else if (canvasWide())  // the canvas needs room: it replaces the slot list while its tab is open (the tab bar stays, to get back)
    {
        slotView.setVisible (false);
        slotColumn.setVisible (false);
        tabs.setBounds (r.reduced (4));
    }
    else
    {
        slotView.setVisible (true);
        slotColumn.setVisible (true);
        auto right = r.removeFromRight (juce::jlimit (360, 440, getWidth() * 38 / 100));
        tabs.setBounds (right.reduced (4));
        slotColumn.setBounds (r.reduced (4));
        auto column = slotColumn.getLocalBounds();
        slots.bar().setBounds (column.removeFromBottom (ui::SlotBar::kHeight));
        slotView.setBounds (column);
    }
    {
        const int h = juce::jmax (diceView.getHeight(), ui::DicePanel::kColumnHeight);
        dicePanel_.setSize (diceView.getWidth() - (h > diceView.getHeight() ? diceView.getScrollBarThickness() : 0), h);
    }
    if (library != nullptr)
        library->setBounds (libraryArea);
    if (browser != nullptr)
        browser->setBounds (getLocalBounds());
    ui::CurveView::parentVisibilityChanged();  // the slot list or the tabs may just have been shown or hidden
    canvas.visibilityChanged();
    layoutSlots();
    if (helpOverlay != nullptr)
        helpOverlay->setBounds (getLocalBounds());
    if (picker != nullptr)
        picker->setBounds (getLocalBounds());
    if (audioPanel != nullptr)
        audioPanel->setBounds (getLocalBounds());
    if (mcpOverlay != nullptr)
        mcpOverlay->setBounds (mcpArea);
    if (diagnostics != nullptr)
        diagnostics->setBounds (getLocalBounds());
    if (about != nullptr)
        about->setBounds (getLocalBounds());
    layoutTour();
}

void SqnEditor::layoutApp (juce::Rectangle<int>& area)
{
    if (appBarPtr == nullptr)
        return;
    area.removeFromTop (3);  // the theme's decoration line stays visible above the bar
    appBarPtr->setBounds (area.removeFromTop (ui::AppBar::kHeight));
    if (keyboardVisible)
        appKeys->setBounds (area.removeFromBottom (ui::AppKeyboard::kHeight));
}

// Status line, help button, cost message and the two displays. The only part refreshStatus() has to re-lay out.
void SqnEditor::layoutFooter()
{
    auto foot = getLocalBounds().removeFromBottom (30).reduced (10, 3);
    foot.removeFromRight (18);  // the window's resize grip sits in the corner: keep the message clear of it
    int keepWidth = 0;
    if (keepButton.isVisible())
    {
        const auto font = keepButton.getLookAndFeel().getTextButtonFont (keepButton, foot.getHeight());
        keepWidth = juce::jmax (116, juce::roundToInt (juce::GlyphArrangement::getStringWidth (font, keepButton.getButtonText())) + 20);
    }
    const auto widthOf = [] (const juce::Label& l)
    { return juce::roundToInt (std::ceil (juce::GlyphArrangement::getStringWidth (l.getFont(), l.getText()))) + l.getBorderSize().getLeftAndRight() + 4; };
    // The displays stay at the right end whatever the message does: a tester looks for them in one place. One exception: the
    // signs of the AI access are in the same line, and a narrow window then has no room for the status sentence ("Kein Ton?"
    // must be read whole). The CPU meter gives way first, then the MIDI lamp, and only if that makes the sentence fit.
    const int aiWidth = (mcpButton.isVisible() ? 124 : 0) + (keepButton.isVisible() ? keepWidth + 4 : 0);
    const int lampRoom = ui::MidiLampDisplay::kWidth + 8, cpuRoom = ui::CpuDisplay::kWidth + 2;
    const int sentenceRoom = foot.getWidth() - aiWidth - (helpButton.isVisible() ? 60 : 0) - (showExpertButton.isVisible() ? 88 : 0);
    constexpr int kSoundSentence = 320;  // the longest "Kein Ton?" sentence: any of them must fit where one stands
    const int needed = statusPage.empty() ? widthOf (status) : juce::jmax (kSoundSentence, widthOf (status));
    const bool keepBoth = aiWidth == 0 || needed > sentenceRoom;
    const bool showLamp = keepBoth || needed <= sentenceRoom - lampRoom;
    const bool showCpu = keepBoth || needed <= sentenceRoom - lampRoom - cpuRoom;
    cpu.setVisible (showCpu);
    midiLamp.setVisible (showLamp);
    if (showCpu)
    {
        cpu.setBounds (foot.removeFromRight (ui::CpuDisplay::kWidth));
        foot.removeFromRight (2);
    }
    if (showLamp)
    {
        midiLamp.setBounds (foot.removeFromRight (ui::MidiLampDisplay::kWidth));
        foot.removeFromRight (8);
    }
    // The cost message only takes room while there is one. It gets what it needs up to 360, and leaves the status its sentence
    // as long as both fit; if they do not, each gets half. The "Kein Ton?" sentence gets the whole line: it must not be cut off.
    int costWidth = 0;
    if (statusPage.empty() && cost.getText().isNotEmpty())
    {
        const int most = juce::jmin (360, widthOf (cost));
        const int buttons = (helpButton.isVisible() ? 60 : 0) + (showExpertButton.isVisible() ? 88 : 0) + aiWidth;  // beside the status
        costWidth = juce::jlimit (juce::jmin (most, foot.getWidth() / 2), most, foot.getWidth() - widthOf (status) - buttons);
    }
    cost.setBounds (foot.removeFromRight (costWidth));
    if (helpButton.isVisible())
        helpButton.setBounds (foot.removeFromRight (60));
    if (mcpButton.isVisible())
    {
        foot.removeFromRight (4);
        mcpButton.setBounds (foot.removeFromRight (116));
        foot.removeFromRight (4);
    }
    if (keepButton.isVisible())
    {
        keepButton.setBounds (foot.removeFromRight (keepWidth));
        foot.removeFromRight (4);
    }
    if (showExpertButton.isVisible())
    {
        foot.removeFromRight (4);
        showExpertButton.setBounds (foot.removeFromRight (84));
    }
    status.setBounds (foot);
}

// Only the size: setBounds (0, 0, ...) would put the viewed component back to the top and undo the user's scrolling.
// The Viewport keeps the position inside the content when the content gets shorter.
// The width a viewed component gets: the viewport's width, minus the scrollbar when the content will need one. Not
// getMaximumVisibleWidth(): that is the width of the moment, and a list that grows past the fold would keep its full width
// with the new scrollbar drawn over its right edge (the remove buttons).
static int contentWidth (const juce::Viewport& v, const std::function<int (int)>& heightFor)
{
    const int w = v.getWidth();
    return heightFor (w) > v.getHeight() ? w - v.getScrollBarThickness() : w;
}

void SqnEditor::layoutSlots()
{
    const int sw = contentWidth (slotView, [this] (int w) { return slots.preferredHeight (w); });
    slots.setSize (sw, slots.preferredHeight (sw));
    slots.resized();  // a legend can change the height of a row while the size of the list stays the same
    const auto fixed = [] (int h) { return [h] (int) { return h; }; };
    sound.setSize (contentWidth (soundView, fixed (sound.preferredHeight())), sound.preferredHeight());
    morph.setSize (contentWidth (morphView, fixed (ui::MorphPanel::kPreferredHeight)), ui::MorphPanel::kPreferredHeight);
    effects.setSize (contentWidth (effectsView, fixed (effects.preferredHeight())), effects.preferredHeight());
}

void SqnEditor::handleAsyncUpdate()
{
    updatePresetHeader();
    if (browser != nullptr)
        browser->refresh();
    undoButton.setEnabled (proc.session().canUndo());
    redoButton.setEnabled (proc.session().canRedo());
    if (simple != nullptr)
        simple->refresh();
    master.refresh();
    slots.refresh();
    layoutSlots();
    sound.refresh();
    knobs.refresh();
    showHoveredParam();  // the rows may be new ones
    morph.refresh();
    effects.refresh();
    functions.refresh();
    canvas.refresh();
    dicePanel_.refresh();
    showDiceMessage();
    if (library != nullptr)
        library->refresh();
    refreshStatus();
}

// The yellow message of the cost rule (SQN-P034, text from the catalogue) while the voice count is lowered, else empty.
juce::String SqnEditor::costMessage() const
{
    const auto& st = proc.session().status();
    if (! st.cost.limited)
        return {};
    return ui::msg (st.limitNote) + " (" + st.limitNote.code + ")";
}

namespace
{
const sqn::Diagnostic* findDiagnostic (const sqn::CompileStatus& st, sqn::ErrorId id)
{
    for (const auto& s : st.slots)
        for (const auto& d : s.errors)
            if (d.id == id)
                return &d;
    return nullptr;
}
}

void SqnEditor::refreshStatus()
{
    const auto& st = proc.session().status();
    statusHasHelp = false;
    statusPage.clear();
    hintSlot = -1;
    juce::String text;
    juce::Colour colour = ui::col::good();

    if (const auto progress = diceProgressText(); progress.isNotEmpty())
    {
        status.setText (progress, juce::dontSendNotification);
        status.setColour (juce::Label::textColourId, ui::col::text());
        helpButton.setVisible (false);
        layoutFooter();
        return;
    }

    // Errors win: "changes discarded" never hides an error or a warning.
    const bool problem = ! st.patch.empty() || ! st.nodes.empty() || (! st.slots.empty() && ! slots.anyErrorHeldBack()) || st.ampNoRelease
                         || findDiagnostic (st, sqn::ErrorId::PatchTooExpensive) != nullptr || proc.session().holdsRejectedState();
    // the errors among them: an answer to "Kein Ton?" does not hide one
    const bool failing = ! st.patch.empty() || ! st.nodes.empty() || (! st.slots.empty() && ! slots.anyErrorHeldBack())
                         || findDiagnostic (st, sqn::ErrorId::PatchTooExpensive) != nullptr;

    if (transient.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() < transientUntil && ! (problem && transient == ui::tr (ui::Text::preset_discarded)) && ! (failing && ! transientPage.empty()))
    {
        text = transient;
        colour = transientInfo ? ui::col::text() : (transientHasDiag || ! transientPage.empty()) && ! transientIsError ? ui::col::warn() : ui::col::error();
        statusPage = transientPage;
        if (transientHasDiag)  // a message with a help page (theme problem, slot status)
        {
            statusHelp = transientDiag;
            statusHasHelp = true;
        }
    }
    else if (! st.patch.empty())
    {
        statusHelp = st.patch[0];
        statusHasHelp = true;
        text = ui::msg (st.patch[0]) + " (" + st.patch[0].code + ")";
        colour = ui::col::error();
    }
    else if (const sqn::Diagnostic* tooExpensive = findDiagnostic (st, sqn::ErrorId::PatchTooExpensive))
    {
        // SQN-P033: the whole patch is over the budget. The message says so in plain words; the slot with the largest share is marked.
        statusHelp = *tooExpensive;
        statusHasHelp = true;
        text = ui::msg (*tooExpensive) + " (" + tooExpensive->code + ")";
        colour = ui::col::error();
    }
    else if (! st.nodes.empty() && ! st.nodes[0].errors.empty())
    {
        // a morph node or the pad with a problem (SQN-P036..P039): the node plays silence or its last good control formula
        statusHelp = st.nodes[0].errors[0];
        statusHasHelp = true;
        text = ui::msg (statusHelp) + " (" + statusHelp.code + ")";
        colour = ui::col::error();
    }
    else if (! st.slots.empty() && slots.anyErrorHeldBack())
    {
        // typed a moment ago: the slot errors are not shown yet (SPEC-oberflaeche 3), the timer asks again when they are
        colour = ui::col::dim();
    }
    else if (! st.slots.empty())
    {
        text = currentView == View::Simple ? ui::tr (ui::Text::simple_error)
                                           : ui::tr (ui::Text::status_errors_in_slots, { { "count", juce::String (static_cast<int> (st.slots.size())) } });
        colour = ui::col::error();
    }
    else if (proc.session().holdsRejectedState())
    {
        text = ui::tr (ui::Text::status_state_rejected);
        colour = ui::col::warn();
    }
    else if (shownHint = noSoundHint (hintSlot); shownHint.isNotEmpty())
    {
        // "Kein Ton?": errors above win; the warning below does not (a silent patch matters more than a note that would not fade)
        text = shownHint;
        statusPage = ui::lang() == sqn::Lang::De ? "guide/kein-ton.md" : "guide/no-sound.md";
        colour = ui::col::warn();
    }
    else if (st.ampNoRelease)
    {
        // SQN-P040, a warning: the patch runs, but a released note never fades (the voice ends 30 s after the release at the latest)
        statusHelp = st.ampNote;
        statusHasHelp = true;
        text = ui::msg (st.ampNote) + " (" + st.ampNote.code + ")";
        colour = ui::col::warn();
    }
    else
    {
        text = currentView == View::Simple  ? ui::tr (ui::Text::simple_all_ok)
               : st.danglingBindings.empty() ? ui::tr (ui::Text::status_all_ok)
                                           : ui::tr (ui::Text::status_all_ok_dangling, { { "count", juce::String (static_cast<int> (st.danglingBindings.size())) } });
    }
    status.setText (text, juce::dontSendNotification);
    status.setColour (juce::Label::textColourId, colour);
    helpButton.setVisible (statusHasHelp || ! statusPage.empty());
    cost.setText (costMessage(), juce::dontSendNotification);
    // An error or a warning about the patch stays visible in the simple view, with the way to where it can be fixed.
    hasProblem = ! st.patch.empty() || ! st.nodes.empty() || (! st.slots.empty() && ! slots.anyErrorHeldBack()) || st.ampNoRelease || st.cost.limited
                 || findDiagnostic (st, sqn::ErrorId::PatchTooExpensive) != nullptr || hintSlot >= 0;
    showExpertButton.setVisible (currentView == View::Simple && hasProblem);
    layoutFooter();
}

void SqnEditor::showMessage (const sqn::CommandResult& r)
{
    if (! r.errors.empty())
        showMessage (ui::msg (r.errors[0]) + " (" + r.errors[0].code + ")");
}

// A message behind a status mark, or from a mode: with a diagnostic it is an error with its help page, without one it is plain information.
void SqnEditor::showStatusMessage (const juce::String& text, const sqn::Diagnostic* d)
{
    transientInfo = d == nullptr;
    transientIsError = d != nullptr && d->id != sqn::ErrorId::BlockRaisesRate;  // a warning (SQN-P044) stays yellow
    transientHasDiag = d != nullptr;
    transientPage.clear();
    if (d != nullptr)
        transientDiag = *d;
    transient = text;
    transientUntil = juce::Time::getMillisecondCounterHiRes() + 8000.0;
    refreshStatus();
}

void SqnEditor::showMessage (const juce::String& text)
{
    transientInfo = transientIsError = false;
    transientHasDiag = false;
    transientPage.clear();
    transient = text;
    transientUntil = juce::Time::getMillisecondCounterHiRes() + 6000.0;
    refreshStatus();
}

void SqnEditor::timerCallback()
{
    const bool held = slots.anyErrorHeldBack();
    if (errorsWereHeld && ! held)
        refreshStatus();  // the delay is over: the errors show now
    errorsWereHeld = held;
    // The progress of a long throw (from 0.3 s on) stands in the status line.
    const bool wasShown = diceProgressSince > 0.0;
    if (diceProgressText().isNotEmpty() || wasShown)
        refreshStatus();
    appTick();
    soundTick();
    tourTick (isShowing());
    displayMaybeChanged();
    if (++mcpTicks % 10 == 0)  // three times a second
    {
        updateMcpBadge();
        if (mcpOverlay != nullptr)
            mcpOverlay->refresh();
    }
    if (sizeDirty && juce::Time::getMillisecondCounterHiRes() - sizeDirtyAt > 600.0 && isShowing())
        saveWindowSize();
    meter.update (proc.takePeak(), 1.0f / 30.0f);
    const auto now = juce::Time::getMillisecondCounterHiRes();
    midiLamp.tick (now);
    cpu.tick (now);
    if (sizeShownUntil > 0.0)
    {
        repaint();  // draws the size, and once more to remove it
        if (juce::Time::getMillisecondCounterHiRes() >= sizeShownUntil)
            sizeShownUntil = 0.0;
    }
    if (proc.takeClip() && ! lamp.lit)
    {
        lamp.lit = true;
        lamp.repaint();
    }
    if (transient.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() >= transientUntil)
    {
        transient = {};
        refreshStatus();
    }
}

// ------------------------------------------------------------------------------------------------ "Kein Ton?"

bool SqnEditor::audioOutputMissing() const
{
    auto* dm = proc.appMode() ? proc.app().deviceManager : nullptr;
    if (dm == nullptr)
        return false;
    auto* device = dm->getCurrentAudioDevice();
    return device == nullptr || device->getActiveOutputChannels().isZero();
}

sqn::SoundChain SqnEditor::soundChain() const
{
    const auto& d = proc.session().document();
    sqn::SoundChain c;
    for (int i = 0; i < static_cast<int> (d.slots.size()) && i < sqn::kNumSlots; ++i)
    {
        const auto& s = d.slots[static_cast<size_t> (i)];
        const uint32_t bit = 1u << i;
        if (s.bypass)
            c.bypassMask |= bit;
        switch (s.role)
        {
            case sqn::Role::Osc:
                c.oscMask |= bit;
                if (c.firstOscSlot < 0)
                    c.firstOscSlot = i;
                c.signalSlot = i;
                c.signalIsOsc = true;
                break;
            case sqn::Role::Shaper:
                c.signalSlot = i;
                c.signalIsOsc = false;
                break;
            case sqn::Role::Filter: c.filterSlot = i; break;
            case sqn::Role::Gate: c.gateSlot = i; break;
            case sqn::Role::Amp: c.ampSlot = i; break;
            case sqn::Role::Pitch:
            case sqn::Role::NoteIndex: break;
        }
    }
    const double master = d.setting (sqn::Setting::MasterGainDb);
    c.masterOff = master <= -60.0;
    c.masterVeryLow = master < -30.0;
    return c;
}

juce::String SqnEditor::noSoundSentence (const sqn::NoSound& n) const
{
    using N = sqn::NoSoundCause;
    const auto withNumber = [&n] (ui::Text t) { return ui::tr (t, { { "slot", juce::String (n.slot + 1) } }); };
    switch (n.cause)
    {
        case N::Master: return ui::tr (ui::Text::nosound_master);
        case N::OscOff: return withNumber (ui::Text::nosound_osc_off);
        case N::OscSilent: return withNumber (ui::Text::nosound_osc_silent);
        case N::ShaperSilent: return withNumber (ui::Text::nosound_shaper);
        case N::Filter: return withNumber (ui::Text::nosound_filter);
        case N::Gate: return withNumber (ui::Text::nosound_gate);
        case N::Amp: return withNumber (ui::Text::nosound_amp);
        case N::BadNumber: return withNumber (ui::Text::nosound_bad_number);
        case N::Unknown: break;
    }
    return ui::tr (ui::Text::nosound_unknown);
}

juce::String SqnEditor::noSoundHint (int& slot) const
{
    slot = -1;
    if (audioOutputMissing())
        return ui::tr (ui::Text::nosound_no_device);
    if (! silence.hint (proc.session().revision()))
        return {};
    const auto n = silence.diagnose (soundChain());
    slot = n.slot;
    return noSoundSentence (n);
}

void SqnEditor::soundTick()
{
    const auto revision = proc.session().revision();
    silence.update (proc.takeSoundReport(), proc.app().sampleRate.load (std::memory_order_relaxed), revision);
    bool changed = false;
    if (! transientPage.empty() && revision != askedRevision)  // something was changed: the answer may not be true any more
    {
        transient = {};
        transientPage.clear();
        changed = true;
    }
    int slot = -1;
    if (changed || noSoundHint (slot) != shownHint)
        refreshStatus();
}

void SqnEditor::askNoSound()
{
    soundTick();
    askedRevision = proc.session().revision();
    bool warning = true;
    juce::String text;
    if (audioOutputMissing())
        text = ui::tr (ui::Text::nosound_no_device);
    else if (silence.silentSinceNote() || soundChain().masterOff)
        text = noSoundSentence (silence.diagnose (soundChain()));
    else if (! silence.noteSeen())
        text = ui::tr (ui::Text::nosound_no_notes);
    else
    {
        warning = false;
        text = ui::tr (silence.heardSomething() ? ui::Text::nosound_sounding : ui::Text::nosound_play_again);
    }
    transient = text;
    transientInfo = ! warning;
    transientIsError = transientHasDiag = false;
    transientPage = ui::lang() == sqn::Lang::De ? "guide/kein-ton.md" : "guide/no-sound.md";
    transientUntil = juce::Time::getMillisecondCounterHiRes() + 12000.0;
    refreshStatus();
}

// ------------------------------------------------------------------------------------------------ window

// ------------------------------------------------------------------------------------------------ view

SqnEditor::View SqnEditor::storedView()
{
    const auto v = ui::UserSettings::get ("view");
    return v == "expert" ? View::Expert : v == "simple" ? View::Simple : defaultView();
}

void SqnEditor::setView (View v)
{
    if (v == currentView)
        return;
    currentView = v;
    ui::UserSettings::set ("view", v == View::Expert ? "expert" : "simple");
    applyView();
    refreshNow();
    if (currentView == View::Expert)
        resized();
}

// Builds or drops the simple view and shows the parts of the current one. Nothing here touches the document.
void SqnEditor::applyView()
{
    if (currentView == View::Simple && simple == nullptr)
    {
        learn.set (-1);  // the learn mode needs the knobs of the expert view
        assist.hide();
        closeLibrary();  // formulas and blocks belong to the expert view
        simple = std::make_unique<ui::SimpleView> (proc, [this] (const sqn::CommandResult& r) { showMessage (r); }, learn, [this] { openDiceHelp(); });
        simplePort.setViewedComponent (simple.get(), false);
        // The overlays stay above it.
        simplePort.toFront (false);
        for (juce::Component* c : { static_cast<juce::Component*> (browser.get()), static_cast<juce::Component*> (picker.get()), static_cast<juce::Component*> (mcpOverlay.get()), static_cast<juce::Component*> (helpOverlay.get()), static_cast<juce::Component*> (audioPanel.get()), static_cast<juce::Component*> (diagnostics.get()), static_cast<juce::Component*> (about.get()) })
            if (c != nullptr)
                c->toFront (false);
    }
    else if (currentView == View::Expert && simple != nullptr)
    {
        simplePort.setViewedComponent (nullptr, false);
        simple.reset();
    }
    updateViewButton();
    if (windowReady)
    {
        resized();
        showTourStep();  // the step points at the same part of the other view
    }
}

// The button names where it leads.
void SqnEditor::updateViewButton()
{
    const bool toExpert = currentView == View::Simple;
    viewButton.setIconMode (compact);
    viewButton.setButtonText (compact ? juce::String() : ui::tr (toExpert ? ui::Text::header_view_expert : ui::Text::header_view_simple));
    viewButton.setTooltip (ui::tr (toExpert ? ui::Text::header_view_to_expert_tooltip : ui::Text::header_view_to_simple_tooltip));
    showExpertButton.setButtonText (ui::tr (ui::Text::simple_show_expert));
    showExpertButton.setTooltip (ui::tr (ui::Text::simple_show_expert_tooltip));
}

// From a problem in the status line to its place in the expert view.
void SqnEditor::showProblemInExpert()
{
    setView (View::Expert);
    const auto& st = proc.session().status();
    if (! st.nodes.empty())
    {
        showTab (2);  // Morph
        return;
    }
    showTab (0);
    int index = st.slots.empty() ? -1 : proc.session().document().slotIndex (st.slots.front().slot);
    if (index < 0)
        index = hintSlot;  // "Kein Ton?" names a slot
    if (index < 0 && st.ampNoRelease)
        for (size_t i = 0; i < proc.session().document().slots.size(); ++i)
            if (proc.session().document().slots[i].role == sqn::Role::Amp)
                index = static_cast<int> (i);
    if (auto* row = slots.row (index))
    {
        slotView.setViewPosition (0, row->getY());
        row->formulaField().grabKeyboardFocus();
    }
}

// Labels in the normal header, symbols with a tooltip in the compact one.
void SqnEditor::applyHeaderMode()
{
    for (auto* b : { &undoButton, &redoButton, &referenceButton, &themeButton })
        b->setIconMode (compact);
    tabs.setCompact (compact);
    undoButton.setButtonText (compact ? juce::String() : ui::tr (ui::Text::header_undo));
    redoButton.setButtonText (compact ? juce::String() : ui::tr (ui::Text::header_redo));
    referenceButton.setButtonText (compact ? juce::String() : ui::tr (ui::Text::header_reference));
    updateViewButton();
    updateThemeButton();
}

// The display the window is on: its usable area (menu bar, Dock and task bar left out) in points, and its pixel density.
juce::Rectangle<int> SqnEditor::displayArea() const
{
    if (! displayOverride().isEmpty())
        return displayOverride();
    const auto& ds = juce::Desktop::getInstance().getDisplays();
    const auto* d = isShowing() ? ds.getDisplayForRect (getScreenBounds()) : nullptr;
    if (d == nullptr)
        d = ds.getPrimaryDisplay();
    return d != nullptr ? d->userArea : juce::Rectangle<int> (0, 0, 1920, 1080);
}

float SqnEditor::displayPixelScale() const
{
    if (! displayOverride().isEmpty())
        return 1.0f;
    const auto& ds = juce::Desktop::getInstance().getDisplays();
    const auto* d = isShowing() ? ds.getDisplayForRect (getScreenBounds()) : nullptr;
    if (d == nullptr)
        d = ds.getPrimaryDisplay();
    return d != nullptr ? static_cast<float> (d->scale) : 1.0f;
}

// Zoom and size follow the display: a window moved to another monitor (or a monitor whose scale or size changed) may no longer fit at
// the chosen zoom. The caches that depend on the pixel density (glow) rebuild themselves at the next paint; here only a repaint is asked.
void SqnEditor::displayMaybeChanged()
{
    const auto area = displayArea();
    const float scale = displayPixelScale();
    if (area == lastDisplayArea && juce::approximatelyEqual (scale, lastDisplayScale))
        return;
    lastDisplayArea = area;
    lastDisplayScale = scale;
    applyZoom();
    repaint();
}

// The chosen zoom, limited by the display; the editor's size is made to fit (plug-in) or the window follows through onZoomApplied (app).
void SqnEditor::applyZoom()
{
    const auto area = displayArea();
    const float eff = ui::win::effectiveZoom (zoomPct, area.getWidth(), area.getHeight());
    const bool scaleChanged = ! juce::approximatelyEqual (eff, zoomEff);
    zoomEff = eff;
    if (scaleChanged)
        setScaleFactor (zoomEff);
    if (! proc.appMode())
    {
        int w = getWidth(), h = getHeight();
        ui::win::fitToDisplay (w, h, zoomEff, area.getWidth(), area.getHeight());
        if (w != getWidth() || h != getHeight())
        {
            const bool keep = windowReady;
            windowReady = false;  // a fit is not the person's choice: the stored size stays
            setSize (w, h);
            windowReady = keep;
        }
    }
    zoomButton.setButtonText (juce::String (zoomPct) + " %");
    if (onZoomApplied)
        onZoomApplied (zoomEff);
    repaint();
}

void SqnEditor::setZoomPercent (int percent)
{
    zoomPct = ui::win::clampZoom (percent);
    ui::UserSettings::set ("zoom", juce::String (zoomPct));
    applyZoom();
    if (zoomEff * 100.0f < static_cast<float> (zoomPct) - 0.5f)
        showMessage (ui::tr (ui::Text::header_zoom_limited, { { "percent", juce::String (juce::roundToInt (zoomEff * 100.0f)) } }));
}

juce::PopupMenu SqnEditor::buildZoomMenu() const
{
    juce::PopupMenu m;
    for (int z = ui::win::kZoomMin; z <= ui::win::kZoomMax; z += ui::win::kZoomStep)
        m.addItem (z, juce::String (z) + " %", true, z == zoomPct);
    return m;
}

void SqnEditor::zoomMenu()
{
    buildZoomMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&zoomButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int r) {
        if (safe != nullptr && r != 0)
            safe->setZoomPercent (r);
    });
}

bool SqnEditor::storeWindowSize = true;
bool SqnEditor::autoTour = true;

void SqnEditor::saveWindowSize()
{
    sizeDirty = false;
    if (! proc.appMode() && storeWindowSize)
        ui::UserSettings::set ("window_size", ui::win::sizeToString (getWidth(), getHeight()));
}

// ------------------------------------------------------------------------------------------------ language

void SqnEditor::applyTexts()
{
    subtitle.setText (ui::tr (ui::Text::header_subtitle), juce::dontSendNotification);
    previousPreset.setTooltip (ui::tr (ui::Text::header_previous_tooltip));
    previousPreset.setTitle (ui::tr (ui::Text::header_previous_tooltip));
    nextPreset.setTooltip (ui::tr (ui::Text::header_next_tooltip));
    nextPreset.setTitle (ui::tr (ui::Text::header_next_tooltip));
    updatePresetHeader();
    zoomButton.setTooltip (ui::tr (ui::Text::header_zoom_tooltip));
    applyHeaderMode();
    undoButton.setTooltip (ui::tr (ui::Text::header_undo_tooltip));
    redoButton.setTooltip (ui::tr (ui::Text::header_redo_tooltip));
    referenceButton.setTooltip (ui::tr (ui::Text::header_reference_tooltip));
    helpButton.setButtonText (ui::tr (ui::Text::common_help));
    themeButton.setTooltip (ui::tr (ui::Text::header_theme_tooltip));
    panicButton.setTooltip (ui::tr (ui::Text::header_panic_tooltip));
    settingsButton.setTooltip (ui::tr (ui::Text::header_settings_tooltip));
    lamp.setTooltip (ui::tr (ui::Text::header_clip_tooltip));
    meter.setTooltip (ui::tr (ui::Text::header_meter_tooltip));
    midiLamp.retext();
    cpu.retext();
    tabs.setTabName (0, ui::tr (ui::Text::tab_sound));
    tabs.setTabName (1, ui::tr (ui::Text::tab_knobs));
    tabs.setTabName (2, ui::tr (ui::Text::tab_morph));
    tabs.setTabName (3, ui::tr (ui::Text::tab_functions));
    tabs.setTabName (4, ui::tr (ui::Text::tab_effects));
    tabs.setTabName (5, ui::tr (ui::Text::tab_canvas));
    tabs.setTabName (kTabDice, ui::tr (ui::Text::tab_dice));
}

// The language was changed (here or in another editor of this process): everything that shows a text is made new, open windows stay open.
void SqnEditor::languageChanged()
{
    applyTexts();
    master.applyTexts();
    slots.retext();
    sound.retext();
    knobs.retext();
    morph.retext();
    effects.retext();
    functions.retext();
    dicePanel_.retext();
    canvas.retext();
    if (browser != nullptr)
        browser->retext();
    if (library != nullptr)
        library->retext();
    if (simple != nullptr)
        simple->retext();
    if (picker != nullptr)
        picker->retext();
    if (helpOverlay != nullptr)
        helpOverlay->retext();
    if (appBarPtr != nullptr)
        appBarPtr->retext();
    if (appKeys != nullptr)
        appKeys->retext();
    if (audioPanel != nullptr)
        audioPanel->retext();
    if (mcpOverlay != nullptr)
        mcpOverlay->retext();
    if (diagnostics != nullptr)
        diagnostics->retext();
    if (about != nullptr)
        about->retext();
    if (tour != nullptr)
        tour->retext();
    transient = {};  // a message in the old language would stay for seconds
    transientHasDiag = false;
    transientPage.clear();
    updateThemeButton();
    if (learn.active())
        learnChanged();  // the hint again, in the new language
    refreshNow();
    layoutSlots();
    resized();
    repaint();
}

void SqnEditor::settingsMenu()
{
    buildSettingsMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&settingsButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int r) {
        if (safe != nullptr && r != 0)
            safe->applySettingsChoice (r);
    });
}

juce::PopupMenu SqnEditor::buildSettingsMenu()
{
    const auto current = ui::langChoice();
    juce::PopupMenu m;
    m.addSectionHeader (ui::tr (ui::Text::settings_language));
    m.addItem (1, ui::tr (ui::Text::settings_language_de), true, current == ui::LangChoice::De);
    m.addItem (2, ui::tr (ui::Text::settings_language_en), true, current == ui::LangChoice::En);
    m.addItem (3, ui::tr (ui::Text::settings_language_system), true, current == ui::LangChoice::System);
    m.addSeparator();
    if (currentView == View::Expert)  // legends belong to the slots
        m.addItem (4, ui::tr (ui::Text::settings_legends_always), true, slots.legendDefault());
    m.addItem (20, ui::tr (ui::Text::settings_animate_curves), true, ui::animateCurvesSetting());
    m.addSeparator();
    m.addItem (kMcpMenuId, ui::tr (ui::Text::mcp_menu));
    m.addItem (kFirstStepsMenuId, ui::tr (ui::Text::settings_first_steps));
    m.addItem (kTourMenuId, ui::tr (ui::Text::tour_menu));
    m.addItem (kNoSoundMenuId, ui::tr (ui::Text::nosound_menu));
    if (proc.appMode())
    {
        m.addSeparator();
        m.addItem (10, ui::tr (ui::Text::app_menu_audio));
        m.addItem (11, ui::tr (ui::Text::app_menu_record_folder));
        m.addItem (12, ui::tr (ui::Text::app_menu_computer_keys), true, appKeys != nullptr && appKeys->computerKeys());
        m.addItem (13, ui::tr (ui::Text::app_menu_show_keyboard), true, keyboardVisible);
        m.addItem (14, ui::tr (ui::Text::app_menu_clear_midi), proc.app().learn.map().size() > 0);
    }
    m.addSeparator();
    m.addItem (kDiagnosticsMenuId, ui::tr (ui::Text::diag_menu));
    m.addItem (15, ui::tr (ui::Text::app_menu_about));  // plug-in and app: version, source and licences
#if defined(SQN_DEV_TOOLS)
    m.addSeparator();
    m.addItem (100, ui::tr (ui::Text::testwin_menu_open));
#endif
    return m;
}

void SqnEditor::applySettingsChoice (int id)
{
    if (id == 1)
        ui::setLangChoice (ui::LangChoice::De);
    else if (id == 2)
        ui::setLangChoice (ui::LangChoice::En);
    else if (id == 3)
        ui::setLangChoice (ui::LangChoice::System);
    else if (id == 4)
    {
        const bool on = ! slots.legendDefault();
        ui::UserSettings::set ("slot_legends", on ? "1" : "0");
        slots.setLegendDefault (on);
    }
    else if (id == kFirstStepsMenuId)
        openHelpPage (ui::lang() == sqn::Lang::De ? "guide/erste-schritte.md" : "guide/first-steps.md");
    else if (id == kTourMenuId)
        startTour (true);
    else if (id == kNoSoundMenuId)
        askNoSound();
    else if (id == 20)
        themes->setAnimateCurves (! ui::animateCurvesSetting());
    else if (id == kMcpMenuId)
        openMcpPanel (ui::McpPanel::Page::Setup);
    else if (id == 10)
        openAudioSettings();
    else if (id == 11 && appBarPtr != nullptr)
        appBarPtr->chooseRecordFolder();
    else if (id == 12 && appKeys != nullptr)
        appKeys->setComputerKeys (! appKeys->computerKeys());
    else if (id == 13)
        setKeyboardShown (! keyboardVisible);
    else if (id == 14)
    {
        proc.app().learn.map().clearAll();
        proc.storeMidiLearnMap();
        showMessage (ui::tr (ui::Text::app_learn_all_cleared));
    }
    else if (id == 15)
        showAbout();
    else if (id == kDiagnosticsMenuId)
        openDiagnostics();
#if defined(SQN_DEV_TOOLS)
    else if (id == 100)
        ui::dev::TestWindow::show();
#endif
}

// ------------------------------------------------------------------------------------------------ theme

// Fonts and colours of the editor's own parts. Runs at the start and on every theme change (lookAndFeelChanged); the children
// restyle themselves the same way.
void SqnEditor::applyTheme()
{
    title.setFont (ui::uiFont (20.0f, true));
    title.setColour (juce::Label::textColourId, ui::col::accent());
    subtitle.setFont (ui::uiFont (12.0f));
    subtitle.setColour (juce::Label::textColourId, ui::col::dim());
    status.setFont (ui::uiFont (13.0f));
    cost.setFont (ui::uiFont (13.0f));
    cost.setColour (juce::Label::textColourId, ui::col::warn());
    for (int i = 0; i < tabs.getNumTabs(); ++i)
        tabs.setTabBackgroundColour (i, ui::col::bg());
    updateThemeButton();
    if (mcpHost != nullptr)
        updateMcpBadge();
}

void SqnEditor::lookAndFeelChanged()
{
    juce::AudioProcessorEditor::lookAndFeelChanged();
    applyTheme();
}

void SqnEditor::themeChanged()
{
    look->applyTheme();    // the colours of all JUCE widgets, then every component restyles itself in lookAndFeelChanged()
    sendLookAndFeelChange();
    refreshStatus();       // the status colour comes from the theme
    repaint();
}

void SqnEditor::updateThemeButton()
{
    const auto* e = themes->catalog().find (themes->activeKey());
    const juce::String name = e != nullptr ? juce::String::fromUTF8 (e->displayName (ui::lang()).c_str()) : juce::String ("Theme");
    // Only the wide header has room for the name.
    themeButton.setButtonText (compact ? juce::String() : getWidth() < ui::win::kWideHeaderW ? juce::String ("Theme") : name + juce::String (juce::CharPointer_UTF8 ("  \xe2\x96\xbe")));
}

void SqnEditor::showNotice (const sqn::Diagnostic& d)
{
    transientDiag = d;
    transientHasDiag = true;
    transientInfo = transientIsError = false;
    transientPage.clear();
    transient = ui::msg (d) + " (" + d.code + ")";
    transientUntil = juce::Time::getMillisecondCounterHiRes() + 12000.0;
    refreshStatus();
}

juce::PopupMenu SqnEditor::buildThemeMenu()
{
    const juce::String warnSign = juce::String (juce::CharPointer_UTF8 ("\xe2\x9a\xa0 "));
    auto shorten = [] (juce::String t) { return t.length() > 100 ? t.substring (0, 99) + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : t; };
    const auto& cat = themes->catalog();
    juce::PopupMenu m;
    themeNotices.clear();
    int i = 0;
    for (const auto& e : cat.entries)
    {
        const bool warn = ! e.diagnostics.empty();
        m.addItem (1000 + i++, (warn ? warnSign : juce::String()) + juce::String::fromUTF8 (e.displayName (ui::lang()).c_str()), true, e.key == themes->activeKey());
        themeNotices.insert (themeNotices.end(), e.diagnostics.begin(), e.diagnostics.end());
    }
    for (const auto& r : cat.rejected)
        themeNotices.insert (themeNotices.end(), r.diagnostics.begin(), r.diagnostics.end());
    for (const auto& d : cat.builtinProblems)
        themeNotices.push_back (d);

    m.addSeparator();
    juce::PopupMenu glow;
    glow.addItem (2000, ui::tr (ui::Text::common_off), true, themes->glow() == 0);
    glow.addItem (2001, ui::tr (ui::Text::theme_glow_weak), true, themes->glow() == 1);
    glow.addItem (2002, ui::tr (ui::Text::theme_glow_full), true, themes->glow() == 2);
    m.addSubMenu (ui::tr (ui::Text::theme_glow), glow);
    m.addItem (3000, ui::tr (ui::Text::theme_open_folder));
    if (! themeNotices.empty())
    {
        m.addSeparator();
        m.addSectionHeader (ui::tr (ui::Text::theme_notes));
        for (size_t n = 0; n < themeNotices.size(); ++n)
            m.addItem (4000 + static_cast<int> (n), shorten (warnSign + ui::msg (themeNotices[n]) + " (" + themeNotices[n].code + ")"));
    }
    return m;
}

void SqnEditor::applyThemeChoice (int id)
{
    if (id >= 1000 && id < 2000)
    {
        const auto& entries = themes->catalog().entries;
        if (id - 1000 < static_cast<int> (entries.size()))
            themes->select (entries[static_cast<size_t> (id - 1000)].key);
    }
    else if (id >= 2000 && id <= 2002)
        themes->setGlow (id - 2000);
    else if (id == 3000)
        themes->themesFolder().revealToUser();
    else if (id >= 4000 && id - 4000 < static_cast<int> (themeNotices.size()))
        showNotice (themeNotices[static_cast<size_t> (id - 4000)]);
}

void SqnEditor::themeMenu()
{
    themes->rescanNow();  // the list is current when the menu opens, not up to a second old
    buildThemeMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&themeButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int result)
    {
        if (safe != nullptr && result != 0)
            safe->applyThemeChoice (result);
    });
}

// ------------------------------------------------------------------------------------------------ keyboard

bool SqnEditor::handleShortcut (const juce::KeyPress& k)
{
    const int c = k.getKeyCode();
    if (! k.getModifiers().isCommandDown())
        return false;
    if (c == 'Z' || c == 'z')
    {
        if (k.getModifiers().isShiftDown()) redo(); else undo();
        return true;
    }
    if ((c == 'B' || c == 'b') && currentView == View::Expert && browser == nullptr)
    {
        if (library != nullptr)
            closeLibrary();
        else
            openLibrary();
        return true;
    }
    if (c == 'Y' || c == 'y')
    {
        redo();
        return true;
    }
    if (c == '+' || c == '=' || c == '-' || c == '0')  // zoom: Cmd/Ctrl plus, minus, zero
    {
        setZoomPercent (c == '0' ? ui::win::kZoomDefault : zoomPct + (c == '-' ? -ui::win::kZoomStep : ui::win::kZoomStep));
        return true;
    }
    return false;
}

bool SqnEditor::keyPressed (const juce::KeyPress& k)
{
    if (about != nullptr && k == juce::KeyPress::escapeKey)  // on top of everything
    {
        closeAbout();
        return true;
    }
    if (browser != nullptr && helpOverlay == nullptr && k == juce::KeyPress::escapeKey)
        return browser->keyPressed (k);
    if (picker != nullptr && k == juce::KeyPress::escapeKey)
    {
        proc.startChoiceDone();
        closeTemplatePicker();
        return true;
    }
    if (library != nullptr && helpOverlay == nullptr && k == juce::KeyPress::escapeKey)
        return library->keyPressed (k);
    if (diagnostics != nullptr && helpOverlay == nullptr && k == juce::KeyPress::escapeKey)
    {
        closeDiagnostics();
        return true;
    }
    if (learn.active() && k == juce::KeyPress::escapeKey)
    {
        learn.set (-1);
        return true;
    }
    if (mcpOverlay != nullptr && helpOverlay == nullptr && k == juce::KeyPress::escapeKey)
    {
        closeMcpPanel();
        return true;
    }
    if (audioPanel != nullptr && k == juce::KeyPress::escapeKey)
    {
        closeAudioSettings();
        return true;
    }
    if (proc.appMode() && k == juce::KeyPress::escapeKey && proc.app().learn.isLearning())
    {
        proc.app().learn.cancelLearn();
        appTick();
        return true;
    }
    if (appKeys != nullptr && audioPanel == nullptr && diagnostics == nullptr && about == nullptr && appKeys->handleKeyPress (k))
        return true;  // the computer keyboard plays (a text field with focus never gets here: it keeps its keys)
    if (helpOverlay != nullptr && k == juce::KeyPress::escapeKey)
    {
        closeHelp();
        return true;
    }
    if (tour != nullptr && tour->isVisible() && k == juce::KeyPress::escapeKey)
    {
        endTour();
        if (! proc.appMode())
            return true;  // in the app Esc stays Panic as well
    }
    // Standalone app only (hosts own the keys of a plug-in): Esc is Panic, but never while a text field has the focus (Esc is its key then).
    if (proc.appMode() && k == juce::KeyPress::escapeKey && dynamic_cast<juce::TextInputTarget*> (juce::Component::getCurrentlyFocusedComponent()) == nullptr)
    {
        panic();
        return true;
    }
    return handleShortcut (k);
}

bool SqnEditor::keyStateChanged (bool)
{
    return appKeys != nullptr && appKeys->pollKeys();
}

// Panic: keys held on the computer keyboard or the on-screen keyboard are released first (so they do not start a note again), then the
// audio thread is asked to silence everything: voices in 2 ms, effect tails in about 30 ms (SPEC-oberflaeche section 12).
void SqnEditor::panic()
{
    if (appKeys != nullptr)
        appKeys->panicRelease();
    proc.panic();
    showMessage (ui::tr (ui::Text::header_panic_done));
}

void SqnEditor::undo()
{
    slots.flush();
    proc.undo();
}

// The control of the knob or macro whose id the mouse is on in a formula, lit where it is on screen. Nothing scrolls.
void SqnEditor::showHoveredParam()
{
    const auto p = assist.hoveredParam();
    knobs.highlightKnob (p && p->kind == sqn::ParamKind::Knob ? p->index : -1);
    sound.highlightMacro (p && p->kind == sqn::ParamKind::Macro ? p->index : -1);
}

// ------------------------------------------------------------------------------------------------ jumps

bool SqnEditor::canGoTo (const sqn::Target& t) const
{
    const auto& d = proc.session().document();
    switch (t.kind)
    {
        case sqn::TargetKind::Slot: return d.slotIndex (static_cast<sqn::SlotId> (t.index)) >= 0;
        case sqn::TargetKind::Knob:  // only knobs that are in use have a row
        {
            const auto used = sqn::usedKnobs (d);
            return std::find (used.begin(), used.end(), t.index) != used.end();
        }
        case sqn::TargetKind::Morph: return d.morphs[static_cast<size_t> (t.index)].present;
        case sqn::TargetKind::Macro:
        case sqn::TargetKind::Setting:
        case sqn::TargetKind::Xy: return true;
    }
    return false;
}

juce::String SqnEditor::targetTitle (const sqn::Target& t) const
{
    const auto& d = proc.session().document();
    switch (t.kind)
    {
        case sqn::TargetKind::Slot:
        {
            const int i = d.slotIndex (static_cast<sqn::SlotId> (t.index));
            if (i < 0)
                return {};
            const auto& s = d.slots[static_cast<size_t> (i)];
            const auto name = juce::String::fromUTF8 (s.name.c_str());
            return "s" + juce::String (i + 1) + juce::String::fromUTF8 (" \xc2\xb7 ") + ui::roleDisplayName (s.role)
                   + (name.isEmpty() ? juce::String() : juce::String::fromUTF8 (" \xc2\xb7 ") + name);
        }
        case sqn::TargetKind::Knob: return ui::controlTitle (d, { sqn::ParamKind::Knob, t.index });
        case sqn::TargetKind::Macro: return ui::macroTitle (d, t.index);
        case sqn::TargetKind::Setting:
        {
            const auto s = static_cast<sqn::Setting> (t.index);
            if (s == sqn::Setting::FilterResonance)
                return ui::tr (ui::Text::setting_resonance);
            const auto effect = s <= sqn::Setting::ChorusDepth ? ui::Text::fx_chorus : s <= sqn::Setting::DelayHighCut ? ui::Text::fx_delay : ui::Text::fx_reverb;
            const auto* c = const_cast<ui::EffectsPanel&> (effects).setting (s);
            return ui::tr (effect) + ": " + (c != nullptr ? c->labelText() : juce::String());
        }
        case sqn::TargetKind::Morph: return "morph" + juce::String (t.index + 1);
        case sqn::TargetKind::Xy: return t.index == 0 ? "xy_x" : "xy_y";
    }
    return {};
}

namespace
{
// Every list the target is in scrolls just far enough to show it (its top where it is taller than the list).
void scrollIntoView (juce::Component& target)
{
    for (auto* v = target.findParentComponentOfClass<juce::Viewport>(); v != nullptr; v = v->findParentComponentOfClass<juce::Viewport>())
        if (auto* content = v->getViewedComponent())
        {
            const auto r = content->getLocalArea (&target, target.getLocalBounds());
            const auto view = v->getViewArea();
            const int y = juce::jmin (r.getY(), juce::jmax (view.getY(), r.getBottom() - view.getHeight()));
            v->setViewPosition (view.getX(), y);
        }
}

// The keyboard goes to the part that changes the value; a part that is read-only (a macro drives it) hands it to the whole row.
void focusTarget (juce::Component& target)
{
    juce::Component* c = &target;
    if (auto* p = dynamic_cast<ui::ParamControl*> (&target))
        c = p->sliderRef().isEnabled() ? static_cast<juce::Component*> (&p->sliderRef()) : &target;
    else if (auto* s = dynamic_cast<ui::SettingControl*> (&target))
    {
        juce::Component* part = s->slider() != nullptr ? static_cast<juce::Component*> (s->slider()) : s->comboBox();
        if (part != nullptr && part->isEnabled() && part->isVisible())
            c = part;
    }
    if (c == &target)
        c->setWantsKeyboardFocus (true);
    c->grabKeyboardFocus();
}
}

bool SqnEditor::goTo (const sqn::Target& t)
{
    slots.flush();  // typing that waits for its pause counts: a knob just written gets its row
    refreshNow();
    if (! canGoTo (t))
        return false;
    closeHelp();
    const auto expert = [this] (int tab)
    {
        setView (View::Expert);
        if (tab >= 0)
            showTab (tab);
    };
    const auto i = static_cast<size_t> (t.index);
    const auto setting = static_cast<sqn::Setting> (t.index);
    juce::Component* c = nullptr;
    switch (t.kind)
    {
        case sqn::TargetKind::Slot:
        {
            expert (-1);
            if (tabs.getCurrentTabIndex() == 5)  // the canvas lies over the slot list
                showTab (sideTab);
            closeLibrary();
            refreshNow();
            if (auto* row = slots.row (proc.session().document().slotIndex (static_cast<sqn::SlotId> (t.index))))
            {
                scrollIntoView (*row);
                c = &row->formulaField();
            }
            break;
        }
        case sqn::TargetKind::Knob:
            expert (1);
            refreshNow();
            for (int k = 0; knobs.row (k) != nullptr; ++k)
                if (knobs.row (k)->paramIndex() == t.index)
                    c = knobs.row (k);
            break;
        case sqn::TargetKind::Macro:
            if (simple != nullptr)
                c = &simple->macro (static_cast<int> (i));
            else
            {
                expert (0);
                c = sound.macro (static_cast<int> (i));
            }
            break;
        case sqn::TargetKind::Setting:
            if (simple != nullptr)
                if (auto* shown = simple->setting (setting); shown != nullptr && shown->isVisible())
                    c = shown;
            if (c == nullptr)
            {
                expert (sqn::isEffectSetting (setting) ? 4 : 0);
                refreshNow();
                c = sqn::isEffectSetting (setting) ? effects.setting (setting) : sound.setting (setting);
            }
            break;
        case sqn::TargetKind::Morph:
            expert (2);
            refreshNow();
            c = morph.positionControl (static_cast<int> (i));
            break;
        case sqn::TargetKind::Xy:
            if (simple != nullptr && simple->xy().isVisible())
                c = &simple->xy();
            else
            {
                expert (2);
                c = &morph.pad();
            }
            break;
    }
    if (c == nullptr)
        return false;
    if (t.kind != sqn::TargetKind::Slot)
        scrollIntoView (*c);
    focusTarget (*c);
    mark.show (*c);
    return true;
}

void SqnEditor::redo()
{
    slots.flush();
    proc.redo();
}

// ------------------------------------------------------------------------------------------------ learn mode, start choice

// The macro learn mode started, ended, or just connected a knob.
void SqnEditor::learnChanged()
{
    sound.refresh();
    knobs.refresh();
    if (learn.active())
    {
        const auto macro = ui::macroTitle (proc.session().document(), learn.macro);
        showStatusMessage (ui::tr (ui::Text::macro_learn_hint, { { "macro", macro } }), nullptr);
        transientUntil = juce::Time::getMillisecondCounterHiRes() + 600000.0;  // until it ends
        learnMessageShown = true;
        showTab (1);  // the knobs are on the other tab
        grabKeyboardFocus();               // Esc ends it
    }
    else if (learnMessageShown)
    {
        learnMessageShown = false;
        transient = {};
        if (learn.lastKnob >= 0)
        {
            const auto knob = ui::controlTitle (proc.session().document(), { sqn::ParamKind::Knob, learn.lastKnob });
            showStatusMessage (ui::tr (ui::Text::macro_learned, { { "knob", knob }, { "macro", ui::macroTitle (proc.session().document(), learn.lastMacro) } }), nullptr);
        }
        learn.lastKnob = -1;
        refreshStatus();
    }
}

void SqnEditor::openTemplatePicker()
{
    if (picker != nullptr)
        return;
    picker = std::make_unique<ui::TemplatePicker> ([this] (const sqn::Document& d) { applyStartChoice (d); },
                                                    [this] { proc.startChoiceDone(); juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SqnEditor> (this)] { if (safe != nullptr) safe->closeTemplatePicker(); }); });
    addAndMakeVisible (*picker);
    picker->setBounds (getLocalBounds());
    picker->toFront (true);
    picker->grabKeyboardFocus();
}

void SqnEditor::closeTemplatePicker()
{
    picker.reset();
    grabKeyboardFocus();
}

// A choice from the start picker: loaded as one undoable step (Undo returns to the default sound), then the picker closes.
void SqnEditor::applyStartChoice (const sqn::Document& d)
{
    slots.flush();
    proc.startChoiceDone();
    showMessage (proc.presets().loadSound (d));
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SqnEditor> (this)] { if (safe != nullptr) safe->closeTemplatePicker(); });  // not from inside its own button
}

// ------------------------------------------------------------------------------------------------ tour

void SqnEditor::startTour (bool fromMenu)
{
    tourAsk = false;
    ui::UserSettings::set ("tour_seen", "1");  // shown is enough: closing the window must not bring it back
    closeMcpPanel();
    closeLibrary();
    const bool hadKeys = hasKeyboardFocus (true);
    if (tour == nullptr)
    {
        const auto safe = juce::Component::SafePointer<SqnEditor> (this);
        tour = std::make_unique<ui::TourCard> (
            [this] { nextTourStep(); },
            [safe] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->endTour(); }); });  // not from inside its own button
        addChildComponent (*tour);
    }
    tour->setStep (0);
    showTourStep();
    // Only when the person asked for it and the keys are in this window anyway: never taken from a DAW.
    if (fromMenu && hadKeys && tour->isVisible())
        tour->nextButton().grabKeyboardFocus();
}

void SqnEditor::endTour()
{
    if (tour == nullptr)
        return;
    const bool hadKeys = tour->hasKeyboardFocus (true);
    tour.reset();
    tourMark.setVisible (false);
    if (hadKeys)
        grabKeyboardFocus();
}

void SqnEditor::nextTourStep()
{
    if (tour == nullptr)
        return;
    if (tour->step() + 1 < ui::TourCard::kSteps)
    {
        tour->setStep (tour->step() + 1);
        showTourStep();
        return;
    }
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<SqnEditor> (this)] { if (safe != nullptr) safe->endTour(); });
}

// Brings the part of the step into sight (tab, scroll position), places the card and says the step to a screen reader.
void SqnEditor::showTourStep()
{
    if (tour == nullptr)
        return;
    if (simple == nullptr && tour->step() == 1)
        showTab (0);
    if (simple == nullptr && tour->step() == 2)
        showTab (kTabDice);
    if (auto* part = tourPart())
        scrollIntoView (*part);
    layoutTour();
    raiseTour();
    juce::AccessibilityHandler::postAnnouncement (tour->announcement(), juce::AccessibilityHandler::AnnouncementPriority::medium);
}

juce::Component* SqnEditor::tourPart() const
{
    if (tour == nullptr)
        return nullptr;
    auto& self = const_cast<SqnEditor&> (*this);
    if (tour->step() == 1)
        return simple != nullptr ? static_cast<juce::Component*> (&self.simple->macro (0)) : self.sound.macro (0);
    if (tour->step() == 2)
        return simple != nullptr ? static_cast<juce::Component*> (&self.simple->dice()) : &self.dicePanel_;
    return nullptr;
}

// The area the current step talks about, in editor coordinates, cut to what is on screen. Empty: it is not shown.
juce::Rectangle<int> SqnEditor::tourTarget() const
{
    auto& self = const_cast<SqnEditor&> (*this);
    std::vector<juce::Component*> parts;
    switch (tour->step())
    {
        case 0: parts = { &self.previousPreset, &self.presetButton, &self.nextPreset }; break;
        case 1:
            for (int i = 0; i < sqn::kNumMacros; ++i)
                parts.push_back (simple != nullptr ? static_cast<juce::Component*> (&self.simple->macro (i)) : self.sound.macro (i));
            break;
        case 2: parts = { tourPart() }; break;
        default: parts = { &self.presetButton }; break;
    }
    juce::Rectangle<int> all;
    for (auto* part : parts)
    {
        bool shown = true;
        for (auto* c = part; c != this && shown; c = c->getParentComponent())
            shown = c != nullptr && c->isVisible();
        if (! shown)
            continue;
        auto r = getLocalArea (part, part->getLocalBounds());
        for (auto* v = part->findParentComponentOfClass<juce::Viewport>(); v != nullptr; v = v->findParentComponentOfClass<juce::Viewport>())
            r = r.getIntersection (getLocalArea (v, v->getLocalBounds()));
        if (! r.isEmpty())
            all = all.isEmpty() ? r : all.getUnion (r);
    }
    return all;
}

// Under a dialog or a full-window layer the tour waits: it would cover it, or point at something that cannot be seen.
bool SqnEditor::tourCovered() const
{
    return picker != nullptr || browser != nullptr || helpOverlay != nullptr || about != nullptr || diagnostics != nullptr
           || audioPanel != nullptr || library != nullptr || mcpOverlay != nullptr;
}

void SqnEditor::layoutTour()
{
    if (tour == nullptr)
        return;
    const bool covered = tourCovered();
    const bool appears = ! covered && ! tour->isVisible();
    const auto target = covered ? juce::Rectangle<int>() : tourTarget();
    tourMark.setVisible (! target.isEmpty());
    tour->setVisible (! covered);
    if (covered)
        return;
    // Never over the keyboard of the app or the status line: playing and reading the messages stay possible.
    auto area = getLocalBounds().withBottom (appKeys != nullptr && appKeys->isVisible() ? appKeys->getY() : status.getY()).reduced (8);
    const int w = juce::jmin (ui::TourCard::kWidth, area.getWidth());
    const int h = juce::jmin (tour->heightFor (w), area.getHeight());
    juce::Rectangle<int> place (area.getRight() - w, area.getBottom() - h, w, h);
    if (! target.isEmpty())
    {
        constexpr int kAway = 10;
        for (const auto& at : { juce::Point<int> (target.getX(), target.getBottom() + kAway), juce::Point<int> (target.getX(), target.getY() - kAway - h),
                                juce::Point<int> (target.getRight() + kAway, target.getY()), juce::Point<int> (target.getX() - kAway - w, target.getY()) })
        {
            const auto r = juce::Rectangle<int> (at.x, at.y, w, h).constrainedWithin (area);
            if (! r.intersects (target.expanded (4)))
            {
                place = r;
                break;
            }
        }
        tourMark.setBounds (target.expanded (4).getIntersection (getLocalBounds()));
    }
    tour->setBounds (place);
    if (appears)
        raiseTour();
}

// Above the views. Only when it appears or a step changes: a formula's completion list opened later stays on top of it.
void SqnEditor::raiseTour()
{
    tourMark.toFront (false);
    tour->toFront (false);
}

void SqnEditor::tourTick (bool onScreen)
{
    if (autoTour && tourAsk && onScreen && ! proc.startChoicePending() && ! tourCovered())
    {
        tourAsk = false;
        if (ui::UserSettings::get ("tour_seen") != "1")
            startTour (false);
    }
    layoutTour();  // follows scrolling, tabs and layers that open and close
}

// ------------------------------------------------------------------------------------------------ help, presets, files

void SqnEditor::showHelp (const sqn::Diagnostic& d)
{
    if (! openHelpPage (sqn::helpPageFile (d)))
        showMessage (ui::tr (ui::Text::status_no_help_page, { { "code", juce::String (d.code) } }));
}

// Opens an embedded help page (in the UI language) in the overlay panel inside the editor; `file` is "SQN-P014.md" or "reference/clamp.md".
namespace
{
const sqn::BlockDef* blockOfPage (const sqn::BlockLibrary& lib, const std::string& file)
{
    if (file.rfind ("block/", 0) != 0 || file.size() <= 9 || file.compare (file.size() - 3, 3, ".md") != 0)
        return nullptr;
    return lib.get (file.substr (6, file.size() - 9));
}
}

namespace
{
// The embedded page `file` in the UI language, or null.
const char* helpText (const std::string& file)
{
    const char* langCode = ui::lang() == sqn::Lang::De ? "de" : "en";
    for (int i = 0; i < sqn_help::kPageCount; ++i)
        if (file == sqn_help::kPages[i].file && std::string (langCode) == sqn_help::kPages[i].lang)
            return sqn_help::kPages[i].text;
    return nullptr;
}
}

bool SqnEditor::openHelpPage (const std::string& file)
{
    if (! hasHelpPage (file) && blockOfPage (proc.blockLibrary(), file) == nullptr)
        return false;
    if (helpOverlay == nullptr)
    {
        helpOverlay = std::make_unique<ui::HelpPanel> (
            [this] (const std::string& f, std::string& md)
            {
                // A block is "block/<id>.md" (F1, reference menu, library) or, from the block index, "blocks/<id>.md". A built-in
                // one shows its written page with the formula below, the person's own a page made from the file.
                const auto slash = f.find ('/');
                const auto folder = f.substr (0, slash);
                if ((folder == "block" || folder == "blocks") && f != "blocks/index.md" && slash != std::string::npos)
                    if (const auto* b = blockOfPage (proc.blockLibrary(), "block/" + f.substr (slash + 1)))
                    {
                        const auto* shipped = sqn::BlockLibrary::builtin().get (b->id);
                        const auto* page = shipped != nullptr && shipped->version == b->version && shipped->formula == b->formula
                                               ? helpText ("blocks/" + b->id + ".md")
                                               : nullptr;
                        md = page != nullptr ? std::string (page) + "\n" + ui::blockFormulaMarkdown (*b).toStdString()
                                             : ui::blockHelpMarkdown (*b, ui::lang()).toStdString();
                        return true;
                    }
                if (const auto* page = helpText (f))
                {
                    md = page;
                    return true;
                }
                return false;
            },
            [safe = juce::Component::SafePointer<SqnEditor> (this)]
            {
                juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeHelp(); });  // not from inside its own button
            });
        helpOverlay->setBrowserAction ([this] (const std::string& page, const std::string& md) { openHelpInBrowser (page, md); });
        addAndMakeVisible (*helpOverlay);
        helpOverlay->setBounds (getLocalBounds());
    }
    helpOverlay->toFront (true);
    return helpOverlay->open (file);
}

// All embedded pages of the UI language as one HTML file next to the settings, opened at the page that is shown. The file is
// written and read locally; it loads nothing (its content security policy says so too).
void SqnEditor::openHelpInBrowser (const std::string& page, const std::string& markdown)
{
    const std::string lang = ui::lang() == sqn::Lang::De ? "de" : "en";
    // A block is "block/<id>.md" when opened from the reference and "blocks/<id>.md" when linked: one section.
    const auto anchor = [] (std::string file)
    {
        if (file.rfind ("block/", 0) == 0)
            file = "blocks/" + file.substr (6);
        if (file.size() > 3 && file.compare (file.size() - 3, 3, ".md") == 0)
            file.resize (file.size() - 3);
        std::replace (file.begin(), file.end(), '/', '-');
        return file;
    };
    std::map<std::string, std::pair<std::string, std::string>> pages;  // anchor -> (file, markdown)
    for (int i = 0; i < sqn_help::kPageCount; ++i)
        if (lang == sqn_help::kPages[i].lang)
            pages[anchor (sqn_help::kPages[i].file)] = { sqn_help::kPages[i].file, sqn_help::kPages[i].text };
    pages[anchor (page)] = { page, markdown };  // the person's own blocks have no embedded page
    const auto title = ui::tr (ui::Text::help_browser_title).toStdString();
    const auto start = anchor (ui::lang() == sqn::Lang::De ? "guide/erste-schritte.md" : "guide/first-steps.md");
    std::string html = "<!DOCTYPE html>\n<html lang=\"" + lang + "\"><head><meta charset=\"utf-8\">"
                       "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
                       "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'\">"
                       "<title>" + title + "</title><style>:root{color-scheme:light dark}body{font:16px/1.5 system-ui,sans-serif;max-width:46em;margin:2em auto;padding:0 1em}"
                       "section{display:none}section:target{display:block}pre{white-space:pre-wrap}table{border-collapse:collapse}td,th{border:1px solid;padding:2px 8px;text-align:left}</style>"
                       "<noscript><style>section{display:block}</style></noscript></head><body>\n<nav><a href=\"#" + start + "\">" + title + "</a></nav>\n";
    for (const auto& [id, p] : pages)
        html += "<section id=\"" + id + "\">\n"
                + sqn::md::toHtml (sqn::md::parse (p.second),
                                   [&] (const std::string& target) -> std::string
                                   {
                                       if (sqn::md::isExternal (target))
                                           return {};  // as inside the plug-in: shown as text
                                       const auto to = anchor (sqn::md::resolveLink (p.first, target));
                                       return pages.count (to) != 0 ? "#" + to : std::string();
                                   })
                + "</section>\n";
    html += "<script>if(!location.hash)location.replace('#" + anchor (page) + "')</script>\n</body></html>\n";

    const auto folder = ui::UserSettings::folder().getChildFile ("Help");
    const auto file = folder.getChildFile ("help-" + juce::String (lang) + ".html");
    if (! folder.createDirectory().wasOk() || ! ui::writeWholeFile (file, html) || ! openExternally (file))
    {
        closeHelp();  // the layer would hide the message
        showMessage (ui::tr (ui::Text::help_browser_failed));
    }
}

void SqnEditor::openLibrary()
{
    if (currentView != View::Expert || picker != nullptr)
        return;
    slots.flush();
    // The slot a block goes into: the one whose formula was used last, else the first.
    sqn::SlotId target = 0;
    for (int i = 0; i < slots.rowCount(); ++i)
        if (&slots.row (i)->formulaField() == assist.lastField())
            target = slots.row (i)->id();
    if (auto* guest = slots.guestRow(); guest != nullptr && &guest->formulaField() == assist.lastField())
        target = guest->id();
    assist.hide();
    proc.reloadBlocks (true);  // read again each time (SPEC-bausteine section 5); the first time makes the folder
    if (library == nullptr)
    {
        ui::LibraryPanel::Actions a;
        const auto safe = juce::Component::SafePointer<SqnEditor> (this);
        a.close = [safe]
        {
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeLibrary(); });  // not from inside its own button
        };
        a.flush = [this] { slots.flush(); };
        a.message = [this] (const juce::String& t) { showMessage (t); };
        a.statusMessage = [this] (const juce::String& t, const sqn::Diagnostic* d) { showStatusMessage (t, d); };
        a.showHelp = [this] (const sqn::Diagnostic& d) { showHelp (d); };
        a.openPage = [this] (const std::string& file) { return openHelpPage (file); };
        a.done = [this, safe] (sqn::SlotId slot, const juce::String& text)
        {
            refreshNow();
            const int i = proc.session().document().slotIndex (slot);
            if (auto* row = slots.row (i))
                slotView.setViewPosition (0, row->getY());
            showStatusMessage (text, nullptr);
            juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeLibrary(); });  // the panel is calling
        };
        library = std::make_unique<ui::LibraryPanel> (proc, std::move (a));
        addAndMakeVisible (*library);
        library->setBounds (libraryArea);
        if (helpOverlay != nullptr)
            helpOverlay->toFront (false);
    }
    else
        library->retext();
    if (target != 0)
        library->setTarget (target);
    else
        library->refresh();
    refreshNow();  // a newer version of a used block shows in its slot
    library->grabKeyboardFocus();
}

void SqnEditor::closeLibrary()
{
    if (library == nullptr)
        return;
    library.reset();  // stops the preview
    grabKeyboardFocus();
}

juce::String SqnEditor::diceProgressText()
{
    auto& dice = proc.dice();
    const double now = juce::Time::getMillisecondCounterHiRes();
    if (dice.rolling() && dice.rollingForMs() >= kDiceShowAfterMs)
    {
        diceProgress = ui::tr (ui::Text::dice_rolling, { { "n", juce::String (dice.attempt()) } });
        if (diceProgressSince <= 0.0)
            diceProgressSince = now;
    }
    else if (diceProgressSince > 0.0 && now - diceProgressSince >= kDiceShownAtLeastMs)
    {
        diceProgressSince = 0.0;
        diceProgress.clear();
    }
    return diceProgress;
}

void SqnEditor::openDiceHelp()
{
    openHelpPage (ui::lang() == sqn::Lang::De ? "guide/wuerfel.md" : "guide/dice.md");
}

// What the dice have to say about the last action: an error with its help page, a note, or the heart's answer.
// Only what the dice own: a change of theirs must not refresh the rest, or a formula typed a moment ago (not committed yet)
// would be overwritten. What a throw, a lock or the heart changes in the patch arrives through the session.
void SqnEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    dicePanel_.refresh();
    if (simple != nullptr)
        simple->dice().refresh();
    showDiceMessage();
    refreshStatus();
}

void SqnEditor::showDiceMessage()
{
    if (const auto d = proc.dice().takeMessage())
        showStatusMessage (ui::msg (*d) + " (" + juce::String (d->code) + ")", &*d);
}

void SqnEditor::closeHelp()
{
    helpOverlay.reset();
    grabKeyboardFocus();
}

// Reference: the index first, then every entry (short text as the menu line), grouped like the index.
juce::PopupMenu SqnEditor::buildReferenceMenu()
{
    juce::PopupMenu m;
    m.addItem (1, ui::tr (ui::Text::reference_overview));
    m.addItem (kSignalFlowId, ui::tr (ui::Text::reference_signal_flow));
    m.addSeparator();
    for (const char* kind : { "function", "stateful", "input", "constant" })
    {
        juce::PopupMenu sub;
        for (int i = 0; i < sqn::kReferenceCatalogSize; ++i)
            if (std::string (sqn::kReferenceCatalog[i].kind) == kind)
                sub.addItem (kReferenceFirstId + i, juce::String::fromUTF8 (sqn::kReferenceCatalog[i].display));
        const juce::String name = std::string (kind) == "function" ? ui::tr (ui::Text::reference_functions)
                                : std::string (kind) == "stateful" ? ui::tr (ui::Text::reference_stateful)
                                : std::string (kind) == "input"    ? ui::tr (ui::Text::reference_inputs)
                                                                   : ui::tr (ui::Text::reference_constants);
        m.addSubMenu (name, sub);
    }
    juce::PopupMenu blocks;
    int id = kBlockFirstId;
    for (const auto& b : proc.blockLibrary().blocks())
        blocks.addItem (id++, juce::String::fromUTF8 (b.name.in (ui::lang()).c_str()));
    m.addSubMenu (ui::tr (ui::Text::reference_blocks), blocks);
    return m;
}

std::string SqnEditor::referenceChoiceFile (int r) const
{
    if (r == 1)
        return "reference/index.md";
    if (r == kSignalFlowId)  // the guide has one file per language (the English name is the English title)
        return ui::lang() == sqn::Lang::De ? "guide/signalfluss.md" : "guide/signal-flow.md";
    if (r >= kBlockFirstId)
    {
        const auto i = static_cast<size_t> (r - kBlockFirstId);
        const auto& blocks = proc.blockLibrary().blocks();
        return i < blocks.size() ? "block/" + blocks[i].id + ".md" : std::string();
    }
    return std::string ("reference/") + sqn::kReferenceCatalog[r - kReferenceFirstId].name + ".md";
}

bool SqnEditor::hasHelpPage (const std::string& file)
{
    if (file.rfind ("block/", 0) == 0)  // the built-in ones; openHelpPage also knows the person's
        return blockOfPage (sqn::BlockLibrary::builtin(), file) != nullptr;
    return helpText (file) != nullptr;
}

void SqnEditor::referenceMenu()
{
    buildReferenceMenu().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&referenceButton), [safe = juce::Component::SafePointer<SqnEditor> (this)] (int r) {
        if (safe == nullptr || r == 0)
            return;
        safe->openHelpPage (safe->referenceChoiceFile (r));
    });
}

void SqnEditor::loadFile()
{
    chooser = std::make_unique<juce::FileChooser> (ui::tr (ui::Text::file_load_title), juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.sqnpatch");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<SqnEditor> (this)] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (safe != nullptr && f != juce::File())
            safe->loadPatchFile (f);
    });
}

void SqnEditor::loadPatchFile (const juce::File& f)
{
    if (f.getSize() > static_cast<juce::int64> (sqn::kMaxPatchFileBytes))
    {
        showMessage (ui::tr (ui::Text::file_too_large));
        return;
    }
    juce::MemoryBlock bytes;
    if (! f.loadFileAsData (bytes))
    {
        showMessage (ui::tr (ui::Text::file_unreadable));
        return;
    }
    auto parsed = sqn::parsePatch (std::string_view (static_cast<const char*> (bytes.getData()), bytes.getSize()));
    if (! parsed.ok)
    {
        if (! parsed.errors.empty())
            showMessage (ui::msg (parsed.errors[0]) + " (" + parsed.errors[0].code + ")");
        return;
    }
    slots.flush();
    showMessage (proc.presets().loadFile (std::move (parsed.doc)));  // undoable, like a preset
}

void SqnEditor::saveFile()
{
    slots.flush();
    const auto& d = proc.session().document();
    const auto start = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile (juce::String::fromUTF8 (d.name.empty() ? "patch" : d.name.c_str()) + sqn::kPatchFileExtension);
    chooser = std::make_unique<juce::FileChooser> (ui::tr (ui::Text::file_save_title), start, "*.sqnpatch");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [safe = juce::Component::SafePointer<SqnEditor> (this)] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (safe != nullptr && f != juce::File())
            safe->savePatchFile (f);
    });
}

void SqnEditor::savePatchFile (juce::File f)
{
    if (f.getFileExtension().isEmpty())
        f = f.withFileExtension (sqn::kPatchFileExtension);
    // The patch that is shown and heard, not Session::save(): after a rejected project state that returns the rejected bytes, which belong
    // to the DAW project (getStateInformation), not to a patch file.
    proc.interruptStepEdit();
    const std::string bytes = sqn::serializePatch (proc.session().document());
    if (! ui::writeWholeFile (f, bytes))
        showMessage (ui::tr (ui::Text::file_unwritable));
}

// Not File::replaceWithData: it puts its temporary file over the target even when the write stopped in the middle (disk full).
bool ui::writeWholeFile (const juce::File& f, const std::string& bytes)
{
    juce::TemporaryFile temp (f, juce::TemporaryFile::useHiddenFile);
    {
        juce::FileOutputStream out (temp.getFile());
        if (out.openedOk())
            out.write (bytes.data(), bytes.size());
    }
    return temp.getFile().getSize() == static_cast<juce::int64> (bytes.size()) && temp.overwriteTargetFileWithTemporary();
}

// ------------------------------------------------------------------------------------------------ AI access

void SqnEditor::openMcpPanel (ui::McpPanel::Page page)
{
    if (mcpOverlay == nullptr)
    {
        mcpOverlay = std::make_unique<ui::McpPanel> (
            *mcpHost,
            [safe = juce::Component::SafePointer<SqnEditor> (this)]
            { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeMcpPanel(); }); },  // not from inside its own button
            [this] { openHelpPage (ui::lang() == sqn::Lang::De ? "guide/ki-zugriff.md" : "guide/ai-access.md"); });
        addAndMakeVisible (*mcpOverlay);
        mcpOverlay->setBounds (mcpArea);
    }
    mcpOverlay->toFront (false);  // the keyboard stays where it is
    if (helpOverlay != nullptr)
        helpOverlay->toFront (false);
    mcpOverlay->showPage (page);
}

void SqnEditor::closeMcpPanel()
{
    mcpOverlay.reset();
}

void SqnEditor::updateMcpBadge()
{
    const auto state = mcpHost->mcpState();
    const auto badge = ui::mcpBadge (state);
    const bool waiting = std::any_of (state.proposals.begin(), state.proposals.end(), [] (const auto& p) { return p.state == sqn::mcp::ProposalState::Waiting; });
    const bool shown = badge.text.isNotEmpty();
    const bool changed = shown != mcpButton.isVisible() || badge.text != mcpButton.getButtonText();
    mcpButton.setButtonText (badge.text);
    mcpButton.setTooltip (ui::tr (ui::Text::mcp_badge_tooltip));
    mcpButton.setToggleState (waiting, juce::dontSendNotification);
    mcpButton.setColour (juce::TextButton::textColourOffId, badge.warn ? ui::col::warn() : badge.lit ? ui::col::accent() : ui::col::dim());
    mcpButton.setColour (juce::TextButton::textColourOnId, ui::col::warn());
    mcpButton.setColour (juce::TextButton::buttonOnColourId, ui::col::raised());
    mcpButton.setVisible (shown);
    if (changed)
        layoutFooter();
    updateKeepButton (state);
}

// The label says before the click what releasing does to the level.
void SqnEditor::updateKeepButton (const ui::McpState& s)
{
    const bool pending = s.releaseMeasure == sqn::mcp::Measure::Pending;
    const auto text = ! s.guarded ? juce::String()
                    : pending ? ui::tr (ui::Text::mcp_keep_measuring)
                    : s.releaseMeasure == sqn::mcp::Measure::Failed ? ui::tr (ui::Text::mcp_keep_unknown)
                    : s.releaseRiseDb >= 3.0 ? ui::tr (ui::Text::mcp_keep_louder, { { "db", juce::String (s.releaseRiseDb, 1) } })
                                             : ui::tr (ui::Text::mcp_keep);
    const bool changed = s.guarded != keepButton.isVisible() || text != keepButton.getButtonText() || s.releaseMeasured != keepMeasured;
    keepMeasured = s.releaseMeasured;
    keepButton.setEnabled (! pending);
    keepButton.setTooltip (ui::tr (ui::Text::mcp_guard));
    keepButton.setColour (juce::TextButton::textColourOffId, ui::col::warn());
    if (! changed)
        return;
    keepQuietUntil = keepClockMs() + ui::McpPanel::kQuietMs;
    keepButton.setButtonText (text);
    keepButton.setVisible (s.guarded);
    layoutFooter();
}

juce::AudioProcessorEditor* createSqnEditor (SqnProcessor& p) { return new SqnEditor (p); }

// ------------------------------------------------------------------------------------------------ standalone app

void SqnEditor::openAudioSettings()
{
    if (appBarPtr == nullptr || audioPanel != nullptr)
        return;
    audioPanel = std::make_unique<ui::AudioSettingsPanel> (proc, [this] { return appBarPtr->recordFolder().getFullPathName(); },
                                                           [this] { appBarPtr->chooseRecordFolder(); }, [safe = juce::Component::SafePointer<SqnEditor> (this)] { if (safe != nullptr) safe->closeAudioSettings(); });
    addAndMakeVisible (*audioPanel);
    audioPanel->setBounds (getLocalBounds());
    audioPanel->grabKeyboardFocus();
}

void SqnEditor::closeAudioSettings()
{
    audioPanel.reset();
    grabKeyboardFocus();
}

void SqnEditor::setKeyboardShown (bool shown)
{
    keyboardVisible = shown;
    ui::UserSettings::set ("app_show_keyboard", shown ? "1" : "0");
    if (appKeys != nullptr)
        appKeys->setVisible (shown);
    resized();
}

// What the timer does in the app: keys that went up without the editor hearing it (the window lost the focus), and the MIDI learn messages.
void SqnEditor::appTick()
{
    if (! proc.appMode())
        return;
    if (appKeys != nullptr)
        appKeys->pollKeys();
    auto& lr = proc.app().learn;
    const bool learning = lr.isLearning();
    if (learning && ! wasLearning)
    {
        learnTarget = lr.learningTarget();
        learnChangesAtStart = lr.changeCount();
        showMessage (ui::tr (ui::Text::app_learn_waiting, { { "control", proc.hostParamName (learnTarget) } }));
        transientUntil = juce::Time::getMillisecondCounterHiRes() + 120000.0;  // stays until a controller moves or Esc
    }
    else if (! learning && wasLearning)
    {
        if (lr.changeCount() != learnChangesAtStart && lr.lastLearnedParam() == learnTarget)
            showMessage (ui::tr (ui::Text::app_learn_done, { { "control", proc.hostParamName (learnTarget) }, { "cc", juce::String (lr.lastLearnedCc()) } }));
        else
            showMessage (ui::tr (ui::Text::app_learn_cancelled));
    }
    wasLearning = learning;
}

juce::String SqnEditor::aboutVersion()
{
    const juce::String version = JucePlugin_VersionString;
#if defined(SQN_GIT_COMMIT)
    const juce::String commit = SQN_GIT_COMMIT;
#else
    const juce::String commit = "unknown";
#endif
    return ui::tr (ui::Text::app_about_version, { { "version", version }, { "commit", commit } });
}

juce::String SqnEditor::aboutText()
{
    return juce::String::fromUTF8 ("Sine Qua Non \xe2\x80\x93 ") + ui::tr (ui::Text::header_subtitle) + "\n" + aboutVersion() + "\n\n"
           + ui::tr (ui::Text::app_about_text);
}

// Inside the editor (a window of its own could end up behind a DAW's floating plug-in window) and closed with it. Plain text:
// nothing here opens a browser or the network.
void SqnEditor::showAbout()
{
    if (about != nullptr)
        return;
    assist.hide();
    const auto safe = juce::Component::SafePointer<SqnEditor> (this);
    about = std::make_unique<ui::AboutPanel> ([] { return aboutVersion(); },
                                              [safe] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->closeAbout(); }); });  // not from inside its own button
    addAndMakeVisible (*about);
    about->setBounds (getLocalBounds());
    about->toFront (false);
    about->closeButton().grabKeyboardFocus();
}

void SqnEditor::closeAbout()
{
    if (about == nullptr)
        return;
    about.reset();
    grabKeyboardFocus();
}
