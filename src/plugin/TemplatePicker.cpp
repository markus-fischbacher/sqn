#include "TemplatePicker.h"

namespace ui
{
const std::vector<TemplatePicker::Choice>& TemplatePicker::choices()
{
    static const std::vector<Choice> list = {
        { "heartbeat", false, Text::template_name_heartbeat, Text::template_desc_heartbeat },
        { "waterdrop", false, Text::template_name_waterdrop, Text::template_desc_waterdrop },
        { "siren", false, Text::template_name_siren, Text::template_desc_siren },
        { "arpeggio", false, Text::template_name_arpeggio, Text::template_desc_arpeggio },
        { "rollercoaster", false, Text::template_name_rollercoaster, Text::template_desc_rollercoaster },
        { "piano", false, Text::template_name_piano, Text::template_desc_piano },
        { "distortion", false, Text::template_name_distortion, Text::template_desc_distortion },
        { "inverse", false, Text::template_name_inverse, Text::template_desc_inverse },
        { "gravity", false, Text::template_name_gravity, Text::template_desc_gravity },
        { "finalboss", false, Text::template_name_finalboss, Text::template_desc_finalboss },
        { "kick", true, Text::template_name_kick, Text::template_desc_kick },
        { "bass", true, Text::template_name_bass, Text::template_desc_bass },
        { "pad", true, Text::template_name_pad, Text::template_desc_pad },
        { "arp", true, Text::template_name_arp, Text::template_desc_arp },
        { "empty", false, Text::template_name_empty, Text::template_desc_empty },
    };
    return list;
}

namespace
{
// The document behind a choice: a start template, or a factory preset for the instruments.
const sqn::Document* documentFor (const TemplatePicker::Choice& c)
{
    if (! c.instrument)
        return sqn::findTemplate (c.id) != nullptr ? &sqn::findTemplate (c.id)->doc : nullptr;
    for (const auto& p : sqn::builtinPresets())
        if (c.id == p.id)
            return &p.doc;
    return nullptr;
}
}

TemplatePicker::TemplatePicker (std::function<void (const sqn::Document&)> choose_, std::function<void()> keep_) : chooseFn (std::move (choose_)), keepFn (std::move (keep_))
{
    setWantsKeyboardFocus (true);
    const auto& list = choices();
    for (int i = 0; i < static_cast<int> (list.size()); ++i)
    {
        if (list[static_cast<size_t> (i)].instrument && firstInstrument == 0)
            firstInstrument = i;
        if (list[static_cast<size_t> (i)].id == "empty")
            emptyIndex = i;
        auto* b = buttons.add (new juce::TextButton);
        b->onClick = [this, i] { choose (i); };
        addAndMakeVisible (b);
    }
    keepBtn.onClick = [this] { if (keepFn) keepFn(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &subtitle, &sectionFormulas, &sectionInstruments, &keepBtn })
        addAndMakeVisible (c);
    retext();
    applyTheme();
}

void TemplatePicker::retext()
{
    const auto& list = choices();
    for (int i = 0; i < buttons.size(); ++i)
    {
        buttons[i]->setButtonText (tr (list[static_cast<size_t> (i)].name));
        buttons[i]->setTooltip (tr (list[static_cast<size_t> (i)].desc));
    }
    title.setText (tr (Text::template_title), juce::dontSendNotification);
    subtitle.setText (tr (Text::template_subtitle), juce::dontSendNotification);
    sectionFormulas.setText (tr (Text::template_section_formulas), juce::dontSendNotification);
    sectionInstruments.setText (tr (Text::template_section_instruments), juce::dontSendNotification);
    keepBtn.setButtonText (tr (Text::template_keep));
    keepBtn.setTooltip (tr (Text::template_keep_tooltip));
}

void TemplatePicker::applyTheme()
{
    title.setFont (uiFont (18.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    subtitle.setFont (uiFont (13.0f));
    subtitle.setColour (juce::Label::textColourId, col::dim());
    for (auto* l : { &sectionFormulas, &sectionInstruments })
    {
        l->setFont (uiFont (14.0f, true));
        l->setColour (juce::Label::textColourId, col::text());
    }
}

bool TemplatePicker::choose (int index)
{
    const auto& list = choices();
    if (index < 0 || index >= static_cast<int> (list.size()))
        return false;
    const sqn::Document* d = documentFor (list[static_cast<size_t> (index)]);
    if (d == nullptr || ! chooseFn)
        return false;
    chooseFn (*d);
    return true;
}

bool TemplatePicker::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey)
    {
        if (keepFn)
            keepFn();
        return true;
    }
    return false;
}

void TemplatePicker::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.88f));
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void TemplatePicker::resized()
{
    const auto all = getLocalBounds();
    const int margin = all.getWidth() < 900 ? 14 : 28;
    const int cardW = juce::jmin (760, all.getWidth() - 2 * margin);
    constexpr int kBtnH = 34, kGap = 8, kCols = 4;
    const int cardH = 16 + 28 + 22 + 10 + 22 + 3 * (kBtnH + kGap) + 22 + 1 * (kBtnH + kGap) + 6 + kBtnH + 16;
    card = juce::Rectangle<int> (cardW, juce::jmin (cardH, all.getHeight() - 2 * margin)).withCentre (all.getCentre());
    auto r = card.reduced (16, 16);
    title.setBounds (r.removeFromTop (28));
    subtitle.setBounds (r.removeFromTop (22));
    r.removeFromTop (10);
    const int cellW = (r.getWidth() - (kCols - 1) * kGap) / kCols;
    auto place = [&] (juce::Rectangle<int>& area, int firstIdx, int count)
    {
        for (int n = 0; n < count; ++n)
        {
            const int row = n / kCols, colIdx = n % kCols;
            buttons[firstIdx + n]->setBounds (area.getX() + colIdx * (cellW + kGap), area.getY() + row * (kBtnH + kGap), cellW, kBtnH);
        }
        area.removeFromTop (((count + kCols - 1) / kCols) * (kBtnH + kGap));
    };
    sectionFormulas.setBounds (r.removeFromTop (22));
    place (r, 0, firstInstrument);
    sectionInstruments.setBounds (r.removeFromTop (22));
    place (r, firstInstrument, emptyIndex - firstInstrument);
    r.removeFromTop (6);
    auto last = r.removeFromTop (kBtnH);
    buttons[emptyIndex]->setBounds (last.removeFromLeft (cellW));
    keepBtn.setBounds (last.removeFromRight (juce::jmin (last.getWidth(), 280)));
}
}
