#include "PluginEditor.h"

namespace
{
// Contains ^ ( ) . space, digits and letters that Live may treat as piano keys.
const juce::String expectedFormula =
    "sin(2.0*pi*f*t) * (1.0 - 0.5*pow(x, 2.0)) + 0.25*(a^2.0 + b^3.0) / (1.0 + c^2.0) "
    "- 0.125*((k1 + k2)^0.5 * (m1 - 0.75)) + (0.001*t)^2.0";

const char* yn (bool b) { return b ? "yes" : "NO "; }
}

HostTestEditor::HostTestEditor (HostTestProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setSize (1200, 760);
    const juce::Font mono (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 12.0f, juce::Font::plain));

    addAndMakeVisible (renameButton);
    renameButton.onClick = [this]
    {
        proc.setKnobGroupRenamed (! proc.isKnobGroupRenamed());
    };

    for (auto* e : { &status, &keyLog })
    {
        e->setMultiLine (true, false);
        e->setReadOnly (true);
        e->setFont (mono);
        e->setScrollbarsShown (true);
        addAndMakeVisible (e);
    }

    formula.setMultiLine (true, true);
    formula.setReturnKeyStartsNewLine (true);
    formula.setFont (mono);
    formula.setTextToShowWhenEmpty ("Type the reference formula here", juce::Colours::grey);
    formula.onKey = [this] (const juce::KeyPress& k)
    {
        keyLines.insert (0, k.getTextDescription() + "   char='" + juce::String::charToString (k.getTextCharacter())
                            + "'  U+" + juce::String::toHexString ((int) k.getTextCharacter()).paddedLeft ('0', 4)
                            + "  code=" + juce::String (k.getKeyCode()));
        keyLines.removeRange (40, keyLines.size());
        keyLogDirty = true;
    };
    formula.onTextChange = [this] { keyLogDirty = true; };
    addAndMakeVisible (formula);

    formulaInfo.setFont (mono);
    addAndMakeVisible (formulaInfo);
    keyTitle.setText ("Keys that reached the formula field (newest first). Keys missing here were taken by the host.",
                      juce::dontSendNotification);
    addAndMakeVisible (keyTitle);

    for (auto* p : proc.params)
    {
        sliderList.addAndMakeVisible (rows.add (new ParamRow (*p)));
        rows.getLast()->setBounds (0, (rows.size() - 1) * 24, 360, 24);
    }
    sliderList.setSize (360, rows.size() * 24);
    sliderView.setViewedComponent (&sliderList, false);
    sliderView.setScrollBarsShown (true, false);
    addAndMakeVisible (sliderView);

    startTimerHz (10);
    timerCallback();
}

void HostTestEditor::resized()
{
    auto r = getLocalBounds().reduced (8);
    sliderView.setBounds (r.removeFromRight (400));  // scrollable, one slider per parameter
    r.removeFromRight (8);
    renameButton.setBounds (r.removeFromTop (28).removeFromLeft (360));
    r.removeFromTop (6);
    status.setBounds (r.removeFromTop (380));
    r.removeFromTop (6);
    formulaInfo.setBounds (r.removeFromTop (34));
    formula.setBounds (r.removeFromTop (110));
    r.removeFromTop (4);
    keyTitle.setBounds (r.removeFromTop (20));
    keyLog.setBounds (r);
}

juce::String HostTestEditor::buildStatus() const
{
    using juce::String;
    String s;
    const auto& srv = proc.server;
    const int port = srv.getPort();
    s << "SOCKET   instance #" << proc.instanceId << "  port: "
      << (port > 0 ? String (port) : port < 0 ? String ("NO FREE PORT") : String ("(not started)"))
      << "  connections: " << srv.getConnections() << "  lines echoed: " << srv.getLinesEchoed() << "\n";
    if (port > 0) s << "         test: nc 127.0.0.1 " << port << "\n";

    const auto& t = proc.transport;
    s << "\nTRANSPORT  (blocks seen: " << (juce::int64) t.blocks.load() << ", block size " << t.blockSize.load()
      << ", rate " << t.sampleRate.load() << ")\n";
    s << "  playhead object: " << yn (t.playHeadPresent) << "  position info: " << yn (t.positionPresent) << "\n";
    s << "  playing: " << yn (t.playing) << "  recording: " << yn (t.recording) << "  looping: " << yn (t.looping) << "\n";
    s << "  BPM         " << yn (t.hasBpm) << "  " << String (t.bpm.load(), 4) << "\n";
    s << "  beats (ppq) " << yn (t.hasPpq) << "  " << String (t.ppq.load(), 4) << "\n";
    s << "  bar start   " << yn (t.hasBarStart) << "  " << String (t.barStart.load(), 4) << "\n";
    s << "  bar count   " << yn (t.hasBarCount) << "  " << (juce::int64) t.barCount.load() << "\n";
    s << "  time sig    " << yn (t.hasTimeSig) << "  " << t.sigNum.load() << "/" << t.sigDen.load() << "\n";
    s << "  samples     " << yn (t.hasTimeSamples) << "  " << (juce::int64) t.timeSamples.load() << "\n";
    if (t.hasTimeSig && t.hasPpq && t.sigNum.load() > 0 && t.sigDen.load() > 0)
    {
        const double beatsPerBar = t.sigNum.load() * 4.0 / t.sigDen.load();
        s << "  bar (own, from ppq and sig, 1-based): " << (int) std::floor (t.ppq.load() / beatsPerBar) + 1 << "\n";
    }

    s << "\nPARAMETERS (raw 0..1, 6 decimals; automation must reproduce these exactly)\n";
    for (size_t i = 0; i < 8; ++i)
        s << "  " << proc.params[i]->paramID.paddedRight (7, ' ') << String (proc.params[i]->get(), 6) << (i % 2 ? "\n" : "   ");
    s << "  xy      " << String (proc.params[8]->get(), 6) << " / " << String (proc.params[9]->get(), 6)
      << "   master " << String (proc.params[10]->get(), 6) << "\n";
    for (int i = 0; i < 4; ++i)
    {
        auto* p = proc.params[(size_t) 15 + (size_t) i];
        s << "  " << p->paramID.paddedRight (4, ' ') << String (p->get(), 6) << "  name now: " << p->getName (64) << "\n";
    }
    auto* k17 = proc.params[(size_t) 15 + 16];
    s << "  " << k17->paramID.paddedRight (4, ' ') << String (k17->get(), 6) << "  name now: " << k17->getName (64) << "  (never renamed)\n";
    s << "  knob names k1-k16 are currently: " << (proc.isKnobGroupRenamed() ? "RENAMED (Ratio n)" : "original (kn)");
    return s;
}

void HostTestEditor::timerCallback()
{
    renameButton.setButtonText (proc.isKnobGroupRenamed() ? "Rename k1-k16 back to k1..k16"
                                                          : "Rename k1-k16 to 'Ratio 1..16'");
    for (auto* row : rows) row->refreshName();
    const auto st = buildStatus();
    if (st != status.getText())
        status.setText (st, false);

    if (keyLogDirty)
    {
        keyLogDirty = false;
        keyLog.setText (keyLines.joinIntoString ("\n"), false);
        const auto txt = formula.getText();
        int diff = 0;
        while (diff < txt.length() && diff < expectedFormula.length() && txt[diff] == expectedFormula[diff]) ++diff;
        const juce::String match = txt == expectedFormula ? "YES"
                                 : txt.isEmpty()          ? "-"
                                                          : "NO (first difference at char " + juce::String (diff + 1) + ")";
        formulaInfo.setText ("Typed " + juce::String (txt.length()) + " chars. Reference: "
                             + juce::String (expectedFormula.length()) + " chars.  Match: " + match
                             + "\nReference: " + expectedFormula, juce::dontSendNotification);
    }
}
