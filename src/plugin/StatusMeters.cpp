#include "StatusMeters.h"

namespace ui
{
// ------------------------------------------------------------------------------------------------ MIDI

MidiLampDisplay::MidiLampDisplay (const SqnProcessor& p) : juce::Button ({}), proc (p), seen (p.midiActivity().last().count)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setMouseClickGrabsKeyboardFocus (false);  // the app's computer keyboard stays where it is
    retext();
}

void MidiLampDisplay::tick (double nowMs)
{
    const auto count = proc.midiActivity().last().count;
    const bool news = count != seen;
    if (news)
    {
        seen = count;
        litUntil = nowMs + kLitMs;
        setDescription (getTooltip());
    }
    const bool on = news || (lit && nowMs < litUntil);
    if (on != lit)
    {
        lit = on;
        repaint();
    }
}

juce::String MidiLampDisplay::describe (const sqn::MidiActivity::Message& m)
{
    using Kind = sqn::MidiActivity::Kind;
    const auto channel = juce::String (m.channel);
    switch (m.kind)
    {
        case Kind::None: break;
        case Kind::Note:
            // C4 is note 60, as in SQN's keyboard; Live and Logic call it C3, so the number stands beside it.
            return tr (Text::midi_last_note, { { "name", juce::MidiMessage::getMidiNoteName (m.data1, true, true, 4) },
                                               { "number", juce::String (m.data1) }, { "channel", channel } });
        case Kind::Controller:
            if (m.data1 == 1)
                return tr (Text::midi_last_mod_wheel, { { "value", juce::String (m.data2) }, { "channel", channel } });
            if (m.data1 == 64)
                return tr (m.data2 >= 64 ? Text::midi_last_pedal_down : Text::midi_last_pedal_up, { { "channel", channel } });
            return tr (Text::midi_last_controller, { { "number", juce::String (m.data1) }, { "value", juce::String (m.data2) }, { "channel", channel } });
        case Kind::PitchBend: return tr (Text::midi_last_pitch_bend, { { "channel", channel } });
        case Kind::Program: return tr (Text::midi_last_program, { { "number", juce::String (m.data1 + 1) }, { "channel", channel } });
    }
    return {};
}

juce::String MidiLampDisplay::getTooltip()
{
    const auto last = describe (proc.midiActivity().last());
    return (last.isEmpty() ? tr (Text::midi_lamp_nothing) : tr (Text::midi_lamp_last, { { "what", last } })) + "\n" + tr (Text::midi_lamp_click);
}

void MidiLampDisplay::retext()
{
    setTitle (tr (Text::midi_lamp_name));
    setDescription (getTooltip());
}

void MidiLampDisplay::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    ++paintCount;
    auto r = getLocalBounds().toFloat();
    const auto dot = r.removeFromLeft (16.0f).withSizeKeepingCentre (10.0f, 10.0f);
    if (lit)
    {
        glow.paint (g, dot, 5.0f, col::good(), 1.0f);
        g.setColour (col::good());
        g.fillEllipse (dot);
    }
    else
    {
        g.setColour (col::dim());
        g.drawEllipse (dot.reduced (0.75f), 1.5f);
    }
    g.setColour (highlighted ? col::text() : col::dim());
    g.setFont (uiFont (12.0f, true));
    g.drawText ("MIDI", r.withTrimmedLeft (3.0f), juce::Justification::centredLeft, false);
    if (hasKeyboardFocus (false))
    {
        g.setColour (col::accent());
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), theme().radiusControl, 1.0f);
    }
}

// ------------------------------------------------------------------------------------------------ CPU

CpuDisplay::CpuDisplay (const SqnProcessor& p) : proc (p), seenBlocks (p.loadMeter().blocks()) { retext(); }

void CpuDisplay::tick (double nowMs)
{
    const auto blocks = proc.loadMeter().blocks();
    if (blocks != seenBlocks)
    {
        seenBlocks = blocks;
        lastBlockAt = nowMs;
    }
    if (nowMs < nextRefresh)
        return;
    nextRefresh = nowMs + kRefreshMs;
    const bool running = lastBlockAt > 0.0 && nowMs - lastBlockAt < kStalledMs;
    const auto reading = running ? proc.loadMeter().read() : sqn::LoadMeter::Reading {};
    const int percentNow = juce::roundToInt (reading.average * 100.0f);
    const int peakNow = juce::jmax (percentNow, juce::roundToInt (reading.peak * 100.0f));
    if (percentNow == shownPercent && peakNow == shownPeak)
        return;
    shownPercent = percentNow;
    shownPeak = peakNow;
    warn = peakNow >= kWarnPercent;
    updateTitle();
    repaint();
}

void CpuDisplay::updateTitle()
{
    const auto title = tr (warn ? Text::cpu_name_high : Text::cpu_name, { { "percent", juce::String (shownPercent) } });
    if (title != getTitle())
    {
        setTitle (title);
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::titleChanged);
    }
    setDescription (getTooltip());
}

void CpuDisplay::retext()
{
    updateTitle();
    repaint();
}

juce::String CpuDisplay::getTooltip()
{
    return tr (Text::cpu_tooltip, { { "percent", juce::String (shownPercent) }, { "peak", juce::String (shownPeak) } })
           + (warn ? "\n" + tr (Text::cpu_tooltip_high) : juce::String());
}

std::unique_ptr<juce::AccessibilityHandler> CpuDisplay::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::staticText);
}

void CpuDisplay::paint (juce::Graphics& g)
{
    ++paintCount;
    auto r = getLocalBounds().toFloat();
    // The warning has a shape of its own, not only a colour: a triangle with an exclamation mark.
    const auto mark = r.removeFromLeft (14.0f).withSizeKeepingCentre (12.0f, 11.0f).translated (0.0f, -1.0f);
    if (warn)
    {
        juce::Path triangle;
        triangle.addTriangle (mark.getCentreX(), mark.getY(), mark.getRight(), mark.getBottom(), mark.getX(), mark.getBottom());
        g.setColour (col::warn());
        g.fillPath (triangle);
        g.setColour (col::panel());
        g.fillRect (mark.getCentreX() - 0.75f, mark.getY() + 3.5f, 1.5f, 4.0f);
        g.fillRect (mark.getCentreX() - 0.75f, mark.getBottom() - 2.5f, 1.5f, 1.5f);
    }
    // "CPU 12 %" with the bar under it: narrow enough for the status line, and the bar is long enough to read.
    auto text = r.withTrimmedBottom (2.0f);  // on the line of the status message
    g.setColour (warn ? col::warn() : col::dim());
    g.setFont (uiFont (12.0f, true));
    g.drawText ("CPU", text.removeFromLeft (28.0f).withTrimmedLeft (2.0f), juce::Justification::centredLeft, false);
    g.setFont (mono (12.0f));
    g.setColour (warn ? col::warn() : col::text());
    g.drawText (juce::String (juce::jmin (shownPercent, 999)) + " %", text, juce::Justification::centredRight, false);

    const auto bar = juce::Rectangle<float> (r.getX() + 2.0f, r.getBottom() - 4.0f, r.getWidth() - 2.0f, 3.0f);
    g.setColour (col::field());
    g.fillRect (bar);
    const auto share = [&bar] (int percent) { return bar.getWidth() * static_cast<float> (juce::jmin (percent, 100)) / 100.0f; };
    g.setColour (warn ? col::warn() : col::accent());
    g.fillRect (bar.withWidth (share (shownPercent)));
    if (shownPeak > 0)
    {
        g.setColour (warn ? col::warn() : col::text());
        g.fillRect (juce::jmin (bar.getX() + share (shownPeak), bar.getRight() - 2.0f), bar.getY() - 1.0f, 2.0f, bar.getHeight() + 2.0f);
    }
    g.setColour (col::line());
    g.drawRect (bar, 1.0f);
}
}
