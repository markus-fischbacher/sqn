#include "CanvasPopup.h"

namespace ui
{
namespace
{
// Panels one under the other, each as high as it needs.
struct Stack : CanvasPopup::Page
{
    struct Part
    {
        std::unique_ptr<juce::Component> c;
        std::function<int (int)> height;
        std::function<void()> refresh;
    };
    explicit Stack (int w) : wanted (w) {}
    template <typename C> C* add (std::unique_ptr<C> c, std::type_identity_t<int (*) (C&, int)> height)
    {
        auto* raw = c.get();
        addAndMakeVisible (*raw);
        parts.push_back ({ std::move (c), [raw, height] (int w) { return height (*raw, w); }, [raw] { raw->refresh(); } });
        return raw;
    }
    int width() const override { return wanted; }
    int heightFor (int w) override
    {
        int h = 0;
        for (auto& p : parts)
            h += p.height (w);
        return h;
    }
    void refresh() override
    {
        for (auto& p : parts)
            p.refresh();
    }
    void resized() override
    {
        int y = 0;
        for (auto& p : parts)
        {
            const int h = p.height (getWidth());
            p.c->setBounds (0, y, getWidth(), h);
            y += h;
        }
    }
    int wanted;
    std::vector<Part> parts;
};
}

CanvasPopup::CanvasPopup (SqnProcessor& p, sqn::CanvasKind k, uint32_t i, ReportError re, MacroLearn& ml, std::unique_ptr<SlotRow> row)
    : kind (k), id (i), proc (p)
{
    using S = sqn::Setting;
    const int n = static_cast<int> (id);
    const auto stack = [this] (int w) { auto s = std::make_unique<Stack> (w); auto* raw = s.get(); page = std::move (s); return raw; };
    const auto addSettings = [&] (Stack& s, std::vector<S> which)
    {
        auto panel = std::make_unique<SoundPanel> (p, re, ml);
        panel->setOnly (std::move (which));
        settings = s.add (std::move (panel), [] (SoundPanel& x, int) { return x.isVisible() ? x.preferredHeight() : 0; });
    };
    switch (kind)
    {
        case sqn::CanvasKind::Macro:
            macro = stack (92)->add (std::make_unique<ParamControl> (p, sqn::ParamKind::Macro, n - 1, true, re, ml), [] (ParamControl&, int) { return ParamControl::kMacroCellHeight; });
            break;
        case sqn::CanvasKind::Effect:
        {
            auto panel = std::make_unique<EffectsPanel> (p, re);
            panel->setOnly (n);
            effect = stack (388)->add (std::move (panel), [] (EffectsPanel& x, int) { return x.preferredHeight(); });
            break;
        }
        case sqn::CanvasKind::Slot:
        {
            auto* s = stack (600);
            if (row != nullptr)
                slot = s->add (std::move (row), [] (SlotRow& x, int w) { return x.preferredHeight (w); });
            auto knobs = std::make_unique<KnobPanel> (p, re, ml);
            knobs->setOnlySlot (static_cast<sqn::SlotId> (id));
            slotKnobs = s->add (std::move (knobs), [] (KnobPanel& x, int) { return x.preferredHeight(); });
            addSettings (*s, { S::FilterType, S::FilterResonance });
            showFilterSettings();
            break;
        }
        case sqn::CanvasKind::Morph:
        case sqn::CanvasKind::Xy:
        {
            auto panel = std::make_unique<MorphPanel> (p, re, ml);
            panel->setOnly (kind == sqn::CanvasKind::Morph ? n : MorphPanel::kPadOnly);
            morph = stack (420)->add (std::move (panel), [] (MorphPanel& x, int) { return x.preferredHeight(); });
            break;
        }
        case sqn::CanvasKind::Output:
            addSettings (*stack (388), { S::VoiceMode, S::Polyphony, S::GlideTime, S::PitchBendRange, S::TuningA4, S::Limiter, S::Unison, S::UnisonDetuneCents,
                                         S::UnisonWidth, S::StartPhase, S::Scale, S::ScaleRoot });
            break;
    }
    view.setViewedComponent (page.get(), false);
    view.setScrollBarsShown (true, false);
    addAndMakeVisible (view);
}

CanvasPopup::~CanvasPopup() = default;

// The role of a slot can change while its popup is open.
void CanvasPopup::showFilterSettings()
{
    const auto& d = proc.session().document();
    const int at = d.slotIndex (static_cast<sqn::SlotId> (id));
    settings->setVisible (at >= 0 && d.slots[static_cast<size_t> (at)].role == sqn::Role::Filter);
}

void CanvasPopup::refresh()
{
    if (kind == sqn::CanvasKind::Slot)
        showFilterSettings();
    page->refresh();
}

void CanvasPopup::place (juce::Rectangle<int> node, juce::Rectangle<int> area)
{
    const int w = juce::jmin (page->width() + 2 * kPadX, area.getWidth());
    const int content = page->heightFor (w - 2 * kPadX);
    int h = juce::jmin (content + 2 * kPadY, area.getHeight());
    const int below = area.getBottom() - node.getBottom() - kGap, above = node.getY() - kGap - area.getY();
    auto at = juce::Rectangle<int> (node.getCentreX() - w / 2, node.getBottom() + kGap, w, h);
    if (h > below)
    {
        if (h <= above)
            at.setY (node.getY() - kGap - h);
        else if (node.getX() - kGap - w >= area.getX())
            at.setPosition (node.getX() - kGap - w, node.getCentreY() - h / 2);
        else if (node.getRight() + kGap + w <= area.getRight())
            at.setPosition (node.getRight() + kGap, node.getCentreY() - h / 2);
        else
        {
            h = juce::jmin (h, juce::jmax (kLeastHeight, below, above));
            at.setHeight (h);
            if (below < above)
                at.setY (node.getY() - kGap - h);
        }
    }
    setBounds (at.constrainedWithin (area));
    const bool scrolls = content > view.getHeight();
    const int pageW = view.getWidth() - (scrolls ? view.getScrollBarThickness() : 0);
    page->setSize (pageW, page->heightFor (pageW));
    page->resized();  // a part may have grown while the whole kept its size
}

void CanvasPopup::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (col::raised());
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (col::accent());
    g.drawRoundedRectangle (r, 6.0f, 1.5f);
}
}
