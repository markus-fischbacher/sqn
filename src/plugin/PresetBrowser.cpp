#include "PresetBrowser.h"

#include <algorithm>

#include "UserSettings.h"

namespace ui
{
namespace
{
constexpr int kRowHeight = 22, kHeartWidth = 26, kMaxNameChars = 64;

juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
const char* word (const sqn::TagInfo& t) { return lang() == sqn::Lang::De ? t.de : t.en; }
juce::String tagWord (const std::string& id)
{
    const int i = sqn::tagIndex (id);
    return i >= 0 ? juce::String::fromUTF8 (word (sqn::kTags[static_cast<size_t> (i)])) : utf8 (id);
}
juce::String categoryWord (int category)
{
    return category >= 0 ? juce::String::fromUTF8 (word (sqn::kTags[static_cast<size_t> (category)])) : tr (Text::preset_uncategorised);
}
juce::String withCode (const sqn::Diagnostic& d) { return msg (d) + " (" + juce::String (d.code) + ")"; }

// The words of the search in a text, as character ranges.
juce::Array<juce::Range<int>> marksIn (const juce::String& text, const std::string& search)
{
    juce::Array<juce::Range<int>> out;
    const auto bytes = text.toStdString();
    const auto chars = [&bytes] (size_t n) { return juce::String::fromUTF8 (bytes.data(), static_cast<int> (n)).length(); };
    for (const auto& [from, to] : sqn::findSearchWords (bytes, search))
        out.add ({ chars (from), chars (to) });
    return out;
}

float widthOf (const juce::Font& f, const juce::String& t) { return juce::GlyphArrangement::getStringWidth (f, t); }

// One line of text with a box behind what the search found. The box has an outline: it must not be told by its colour alone.
void drawMarked (juce::Graphics& g, const juce::String& text, juce::Rectangle<int> r, const juce::Font& font, juce::Colour colour, const std::string& search)
{
    for (const auto& m : marksIn (text, search))
    {
        const auto x = static_cast<float> (r.getX()) + widthOf (font, text.substring (0, m.getStart()));
        const auto box = juce::Rectangle<float> (x, static_cast<float> (r.getY()) + 3.0f, widthOf (font, text.substring (m.getStart(), m.getEnd())), static_cast<float> (r.getHeight()) - 6.0f)
                             .expanded (1.0f, 0.0f).getIntersection (r.toFloat().expanded (1.0f, 0.0f));
        if (box.getWidth() < 3.0f)
            continue;
        g.setColour (col::accent().withAlpha (0.22f));
        g.fillRoundedRectangle (box, 2.0f);
        g.setColour (col::accent().withAlpha (0.7f));
        g.drawRoundedRectangle (box, 2.0f, 1.0f);
    }
    g.setFont (font);
    g.setColour (colour);
    g.drawText (text, r, juce::Justification::centredLeft, true);
}

void heart (juce::Graphics& g, juce::Rectangle<float> r, bool filled)
{
    juce::Path p;
    p.startNewSubPath (0.5f, 0.95f);
    p.cubicTo (-0.2f, 0.45f, 0.05f, -0.05f, 0.5f, 0.25f);
    p.cubicTo (0.95f, -0.05f, 1.2f, 0.45f, 0.5f, 0.95f);
    p.closeSubPath();
    p.applyTransform (juce::AffineTransform::scale (r.getWidth(), r.getHeight()).translated (r.getX(), r.getY()));
    g.setColour (filled ? col::accent() : col::dim());
    if (filled)
        g.fillPath (p);
    else
        g.strokePath (p, juce::PathStrokeType (1.2f));
}

int widthOf (juce::TextButton& b, int height)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (b.getLookAndFeel().getTextButtonFont (b, height), b.getButtonText(), 0.0f, 0.0f);
    return juce::jmax (28, static_cast<int> (std::ceil (ga.getBoundingBox (0, -1, true).getWidth())) + 16);
}
}

void ArrowButton::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    getLookAndFeel().drawButtonBackground (g, *this, findColour (juce::TextButton::buttonColourId), highlighted, down);
    const auto r = getLocalBounds().toFloat().withSizeKeepingCentre (8.0f, 10.0f);
    juce::Path p;
    if (step < 0)
        p.addTriangle (r.getRight(), r.getY(), r.getRight(), r.getBottom(), r.getX(), r.getCentreY());
    else
        p.addTriangle (r.getX(), r.getY(), r.getX(), r.getBottom(), r.getRight(), r.getCentreY());
    g.setColour (findColour (juce::TextButton::textColourOffId));
    g.fillPath (p);
}

// ------------------------------------------------------------------------------------------------ the dialog

PresetBrowser::Sheet::Sheet()
{
    setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus (true);
    for (auto* l : { &title, &question, &note, &nameLabel, &categoryLabel, &tagsLabel, &authorLabel, &descriptionLabel })
        addChildComponent (l);
    question.setJustificationType (juce::Justification::centred);
    question.setMinimumHorizontalScale (1.0f);
    note.setMinimumHorizontalScale (1.0f);
    for (auto* e : { &name, &author, &description })
    {
        addChildComponent (e);
        e->setSelectAllWhenFocused (e != &description);
        e->onEscapeKey = [this] { dismiss(); };
    }
    name.setInputRestrictions (kMaxNameChars);
    author.setInputRestrictions (sqn::kMaxAuthorChars);
    description.setInputRestrictions (sqn::kMaxDescriptionChars);
    description.setMultiLine (true, true);
    description.setReturnKeyStartsNewLine (true);
    name.onReturnKey = [this] { if (! answers.empty() && answers.front().run) answers.front().run(); };
    addChildComponent (category);
    for (const auto& t : sqn::kTags)
        if (t.group != sqn::TagGroup::Category)
        {
            auto* b = tagBoxes.add (new juce::TextButton);
            b->setName (t.id);
            b->setClickingTogglesState (true);
            addChildComponent (b);
        }
}

void PresetBrowser::Sheet::openForm (const juce::String& heading, const juce::String& nameText, const sqn::Document* all)
{
    form = true;
    full = all != nullptr;
    title.setText (heading, juce::dontSendNotification);
    nameLabel.setText (tr (Text::preset_field_name), juce::dontSendNotification);
    name.setText (nameText, false);
    name.setTitle (tr (Text::preset_field_name));
    if (all != nullptr)
    {
        categoryLabel.setText (tr (Text::preset_field_category), juce::dontSendNotification);
        tagsLabel.setText (tr (Text::preset_field_tags), juce::dontSendNotification);
        authorLabel.setText (tr (Text::preset_field_author), juce::dontSendNotification);
        descriptionLabel.setText (tr (Text::preset_field_description), juce::dontSendNotification);
        author.setText (utf8 (all->meta.author), false);
        author.setTitle (tr (Text::preset_field_author));
        description.setText (utf8 (all->meta.description), false);
        description.setTitle (tr (Text::preset_field_description));
        category.clear (juce::dontSendNotification);
        category.addItem (tr (Text::preset_uncategorised), 1);
        for (int i = 0; i < sqn::kCategoryCount; ++i)
            category.addItem (categoryWord (i), i + 2);
        category.setSelectedId (sqn::categoryOf (all->meta.tags) + 2, juce::dontSendNotification);
        category.setTooltip (tr (Text::preset_field_category));
        for (auto* b : tagBoxes)
        {
            const auto id = b->getName().toStdString();
            b->setButtonText (tagWord (id));
            b->setTooltip (tr (Text::preset_tag_tooltip, { { "tag", tagWord (id) } }));
            b->setToggleState (std::find (all->meta.tags.begin(), all->meta.tags.end(), id) != all->meta.tags.end(), juce::dontSendNotification);
        }
    }
    say ({});
}

void PresetBrowser::Sheet::openQuestion (const juce::String& heading, const juce::String& text)
{
    form = full = false;
    title.setText (heading, juce::dontSendNotification);
    question.setText (text, juce::dontSendNotification);
    say ({});
}

void PresetBrowser::Sheet::setAnswers (std::vector<Answer> a)
{
    answers = std::move (a);
    buttons.clear();
    for (const auto& answer : answers)
    {
        auto* b = buttons.add (new juce::TextButton (answer.text));
        b->setTooltip (answer.text);
        b->onClick = [this, i = buttons.size() - 1]
        {
            auto run = answers[static_cast<size_t> (i)].run;  // a copy: it may set other answers
            if (run)
                run();
            else
                dismiss();
        };
        addAndMakeVisible (b);
    }
    for (juce::Component* c : { static_cast<juce::Component*> (&title), static_cast<juce::Component*> (&note) })
        c->setVisible (true);
    question.setVisible (! form);
    nameLabel.setVisible (form);
    name.setVisible (form);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &categoryLabel, &tagsLabel, &authorLabel, &descriptionLabel, &author, &description, &category })
        c->setVisible (full);
    for (auto* b : tagBoxes)  // the AI mark is offered only to take it off a sound that has it
        b->setVisible (full && (b->getName() != sqn::kAiTag || b->getToggleState()));
    applyTheme();
    setVisible (true);
    toFront (false);
    resized();
    repaint();
    // Before something is lost, the focus is on the way out; a form starts in its name.
    if (form)
        name.grabKeyboardFocus();
    else if (! buttons.isEmpty())
        buttons.getLast()->grabKeyboardFocus();
}

void PresetBrowser::Sheet::dismiss()
{
    setVisible (false);
    if (auto* p = getParentComponent())
        p->grabKeyboardFocus();
}

sqn::Document PresetBrowser::Sheet::formDocument (sqn::Document d) const
{
    d.name = name.getText().trim().toStdString();
    if (! full)
        return d;
    d.meta.author = author.getText().toStdString();
    d.meta.description = description.getText().toStdString();
    const int chosen = category.getSelectedId() - 2;
    std::vector<std::string> next;
    if (chosen >= 0)
        next.push_back (sqn::kTags[static_cast<size_t> (chosen)].id);
    for (auto* b : tagBoxes)
        if (b->getToggleState())
            next.push_back (b->getName().toStdString());
    for (const auto& t : d.meta.tags)  // unknown tags stay (section 3); other category words go with the old category
        if (sqn::tagIndex (t) < 0)
            next.push_back (t);
    if (next.size() > static_cast<size_t> (sqn::kMaxTags))
        next.resize (static_cast<size_t> (sqn::kMaxTags));
    d.meta.tags = std::move (next);
    return d;
}

void PresetBrowser::Sheet::applyTheme()
{
    title.setFont (uiFont (16.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    question.setFont (uiFont (14.0f));
    question.setColour (juce::Label::textColourId, col::text());
    note.setFont (uiFont (12.0f));
    note.setColour (juce::Label::textColourId, col::warn());
    for (auto* l : { &nameLabel, &categoryLabel, &tagsLabel, &authorLabel, &descriptionLabel })
    {
        l->setFont (uiFont (12.0f));
        l->setColour (juce::Label::textColourId, col::dim());
    }
    for (auto* e : { &name, &author, &description })
    {
        e->setFont (uiFont (14.0f));
        e->applyFontToAllText (uiFont (14.0f));
        e->applyColourToAllText (col::text());
    }
}

void PresetBrowser::Sheet::paint (juce::Graphics& g)
{
    g.fillAll (col::bg().withAlpha (0.88f));
    g.setColour (col::panel());
    g.fillRoundedRectangle (card.toFloat(), theme().radiusNode);
    g.setColour (col::accent());
    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), theme().radiusNode, theme().borderWidth);
}

void PresetBrowser::Sheet::resized()
{
    const int w = juce::jmin (getWidth() - 24, full || buttons.size() > 2 ? 560 : 460);
    const int h = juce::jmin (getHeight() - 16, full ? 440 : form ? 160 : 190);
    card = getLocalBounds().withSizeKeepingCentre (w, h);
    auto r = card.reduced (16, 12);
    title.setBounds (r.removeFromTop (24));
    r.removeFromTop (6);
    auto foot = r.removeFromBottom (30);
    if (! buttons.isEmpty())
    {
        int wanted = 8 * (buttons.size() - 1);
        for (auto* b : buttons)
            wanted += widthOf (*b, 30);
        const int spare = (foot.getWidth() - wanted) / buttons.size();  // a long name takes its room
        for (auto* b : buttons)
        {
            b->setBounds (foot.removeFromLeft (juce::jmax (28, widthOf (*b, 30) + spare)));
            foot.removeFromLeft (8);
        }
    }
    note.setBounds (r.removeFromBottom (34));
    if (! form)
    {
        question.setBounds (r);
        return;
    }
    auto line = [&r] (juce::Label& l, juce::Component& c, int height)
    {
        auto row = r.removeFromTop (height);
        l.setBounds (row.removeFromLeft (110).withHeight (juce::jmin (height, 26)));
        c.setBounds (row);
        r.removeFromTop (6);
    };
    line (nameLabel, name, 26);
    if (! full)
        return;
    line (categoryLabel, category, 26);
    auto tagArea = r.removeFromTop (3 * 22);
    tagsLabel.setBounds (tagArea.removeFromLeft (110).withHeight (22));
    const int cols = 5, cell = tagArea.getWidth() / cols;
    for (int i = 0; i < tagBoxes.size(); ++i)
        tagBoxes[i]->setBounds (tagArea.getX() + (i % cols) * cell, tagArea.getY() + (i / cols) * 22, cell - 4, 20);
    r.removeFromTop (6);
    line (authorLabel, author, 26);
    line (descriptionLabel, description, r.getHeight());
}

bool PresetBrowser::Sheet::keyPressed (const juce::KeyPress& k)
{
    if (k != juce::KeyPress::escapeKey)
        return false;
    dismiss();
    return true;
}

// ------------------------------------------------------------------------------------------------ the browser

PresetBrowser::PresetBrowser (SqnProcessor& p, sqn::PresetFilter& f, Actions a) : proc (p), filter (f), actions (std::move (a)), dialog (std::make_unique<Sheet>())
{
    setWantsKeyboardFocus (true);
    setFocusContainerType (juce::Component::FocusContainerType::keyboardFocusContainer);  // Tab stays in the browser
    revealFolder = [] (const juce::File& folder) { folder.revealToUser(); };

    search.onTextChange = [this] { filter.search = search.getText().toStdString(); rebuild(); };
    search.onEscapeKey = [this] { actions.close(); };
    search.onReturnKey = [this] { list.grabKeyboardFocus(); };
    list.onKeyMove = [this] { loadSoon(); };
    search.setText (utf8 (filter.search), false);
    details.setMultiLine (true, true);
    details.setReadOnly (true);
    details.setCaretVisible (false);
    details.onEscapeKey = [this] { actions.close(); };
    favouritesOnly.onClick = [this] { filter.favouritesOnly = ! filter.favouritesOnly; rebuild(); };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = origins.add (new juce::TextButton);
        b->onClick = [this, i] { filter.origin = static_cast<sqn::PresetOrigin> (i); rebuild(); };
        addAndMakeVisible (b);
    }
    for (int i = 0; i <= sqn::kCategoryCount; ++i)
    {
        auto* b = categories.add (new juce::TextButton);
        b->onClick = [this, i] { filter.category = i - 1; rebuild(); };
        addAndMakeVisible (b);
    }
    tags.onClick = [this]
    {
        juce::PopupMenu m;
        int id = 1;
        for (const auto& t : sqn::kTags)
        {
            if (t.group != sqn::TagGroup::Category && t.group != sqn::TagGroup::Mark)  // the mark has its own button
                m.addItem (id, juce::String::fromUTF8 (word (t)), true, std::find (filter.tags.begin(), filter.tags.end(), t.id) != filter.tags.end());
            ++id;
        }
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&tags), [safe = juce::Component::SafePointer<PresetBrowser> (this)] (int r)
        {
            if (safe != nullptr && r > 0)
                safe->toggleTag (sqn::kTags[static_cast<size_t> (r - 1)].id);
        });
    };
    aiOnly.onClick = [this] { filter.aiOnly = ! filter.aiOnly; rebuild(); };
    addChildComponent (aiOnly);  // only if there is such a preset
    help.onClick = [this] { actions.help(); };
    close.onClick = [this] { actions.close(); };
    favourite.onClick = [this]
    {
        if (const auto* e = target())
            setFavourite (e->key, shown->favourites.count (e->key) == 0);
    };
    init.onClick = [this] { actions.initialise(); };
    saveButton.onClick = [this] { save(); };
    saveAsButton.onClick = [this] { saveAs(); };
    back.onClick = [this] { actions.flush(); proc.presets().backToOriginal(); refresh(); };
    aButton.onClick = [this] { actions.flush(); proc.presets().selectAb (0); refresh(); };
    bButton.onClick = [this] { actions.flush(); proc.presets().selectAb (1); refresh(); };
    copyButton.onClick = [this]
    {
        actions.flush();
        proc.presets().copyAbToOther();
        const bool onA = proc.presets().ab() == 0;
        say (tr (Text::preset_copied, { { "from", onA ? "A" : "B" }, { "to", onA ? "B" : "A" } }));
    };
    more.onClick = [this] { actions.more(); };

    list.setModel (this);
    list.setRowHeight (kRowHeight);
    list.setOutlineThickness (1);
    list.getViewport()->setScrollBarThickness (14);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &title, &search, &favouritesOnly, &help, &close, &categoryLabel, &tags, &list, &details, &favourite,
                                                                        &message, &init, &saveButton, &saveAsButton, &back, &aButton, &bButton, &copyButton, &more })
        addAndMakeVisible (c);
    addChildComponent (*dialog);
    message.setMinimumHorizontalScale (1.0f);

    selectedKey = loadedKey = proc.presets().key();
    shown = proc.presetService().list();
    applyTheme();
    retext();
    proc.presetService().refresh();  // always look when the browser opens (section 4)
    startTimerHz (10);
}

PresetBrowser::~PresetBrowser()
{
    stopTimer();
    list.setModel (nullptr);
}

void PresetBrowser::retext()
{
    title.setText (tr (Text::preset_title), juce::dontSendNotification);
    search.setTextToShowWhenEmpty (tr (Text::preset_search), col::dim());
    search.setTitle (tr (Text::preset_search));
    search.setTooltip (tr (Text::preset_search_tooltip));
    favouritesOnly.setButtonText (tr (Text::preset_favourites_only));
    favouritesOnly.setTooltip (tr (Text::preset_favourites_only_tooltip));
    const Text originText[] = { Text::preset_origin_all, Text::preset_origin_factory, Text::preset_origin_user };
    for (int i = 0; i < 3; ++i)
    {
        origins[i]->setButtonText (tr (originText[i]));
        origins[i]->setTooltip (tr (Text::preset_origin_tooltip));
    }
    categoryLabel.setText (tr (Text::preset_field_category), juce::dontSendNotification);
    for (int i = 0; i <= sqn::kCategoryCount; ++i)
    {
        categories[i]->setButtonText (i == 0 ? tr (Text::preset_origin_all) : categoryWord (i - 1));
        categories[i]->setTooltip (tr (Text::preset_category_tooltip));
    }
    aiOnly.setButtonText (tr (Text::preset_ai_only));
    aiOnly.setTooltip (tr (Text::preset_ai_only_tooltip));
    help.setButtonText ("?");
    help.setTooltip (tr (Text::preset_help_tooltip));
    help.setTitle (tr (Text::common_help));
    close.setButtonText (juce::String::fromUTF8 ("\xc3\x97"));
    close.setTooltip (tr (Text::preset_close));
    close.setTitle (tr (Text::preset_close));
    init.setButtonText (tr (Text::preset_init));
    init.setTooltip (tr (Text::preset_init_tooltip));
    saveButton.setButtonText (tr (Text::preset_save));
    saveButton.setTooltip (tr (Text::preset_save_tooltip));
    saveAsButton.setButtonText (tr (Text::preset_save_as));
    saveAsButton.setTooltip (tr (Text::preset_save_as_tooltip));
    back.setButtonText (tr (Text::preset_back));
    back.setTooltip (tr (Text::preset_back_tooltip));
    aButton.setButtonText ("A");
    bButton.setButtonText ("B");
    for (auto* b : { &aButton, &bButton })
        b->setTooltip (tr (Text::preset_ab_tooltip));
    copyButton.setTooltip (tr (Text::preset_copy_tooltip));
    more.setButtonText (tr (Text::preset_more));
    more.setTooltip (tr (Text::preset_more_tooltip));
    details.setTitle (tr (Text::preset_details));
    list.setTitle (tr (Text::preset_list));
    dialog->setVisible (false);
    say ({});
    rebuild();
    resized();
}

void PresetBrowser::applyTheme()
{
    title.setFont (uiFont (16.0f, true));
    title.setColour (juce::Label::textColourId, col::accent());
    categoryLabel.setFont (uiFont (12.0f));
    categoryLabel.setColour (juce::Label::textColourId, col::dim());
    message.setFont (uiFont (12.0f));
    message.setColour (juce::Label::textColourId, col::warn());
    search.setFont (uiFont (14.0f));
    search.applyFontToAllText (uiFont (14.0f));
    search.applyColourToAllText (col::text());
    details.setFont (uiFont (13.0f));
    details.applyFontToAllText (uiFont (13.0f));
    details.applyColourToAllText (col::text());
    list.setColour (juce::ListBox::backgroundColourId, col::field());
    list.setColour (juce::ListBox::outlineColourId, col::line());
}

void PresetBrowser::lookAndFeelChanged()
{
    applyTheme();
    showDetails();
    resized();
    repaint();
}

void PresetBrowser::say (const juce::String& t)
{
    message.setText (t, juce::dontSendNotification);
    message.setTooltip (t);
}

void PresetBrowser::toggleTag (const std::string& id)
{
    const auto at = std::find (filter.tags.begin(), filter.tags.end(), id);
    if (at == filter.tags.end())
        filter.tags.push_back (id);
    else
        filter.tags.erase (at);
    rebuild();
}

void PresetBrowser::rebuild()
{
    shown = proc.presetService().list();
    rows.clear();
    auto note = [this] (const juce::String& text, const std::optional<sqn::Diagnostic>& d)
    { rows.add ({ Row::Kind::Note, nullptr, text, d }); };
    for (const auto* problem : { &shown->folderProblem, &shown->limitNote, &shown->favouritesProblem })
        if (problem->has_value())
            note (withCode (**problem), *problem);
    if (! proc.presetService().scanned())
        note (tr (Text::preset_reading), {});
    const auto found = sqn::filterPresets (*shown, filter);
    for (const auto* e : found)
        rows.add ({ Row::Kind::Preset, e, utf8 (e->name), {} });
    if (found.empty())
        note (tr (Text::preset_nothing_found), {});
    if (! shown->unreadable.empty())
    {
        rows.add ({ Row::Kind::Header, nullptr, tr (Text::preset_unreadable, { { "n", juce::String (static_cast<int> (shown->unreadable.size())) } }), {} });
        for (const auto& u : shown->unreadable)
            note (utf8 (u.fileName) + ": " + juce::String (u.error.code), u.error);
    }
    for (int i = 0; i < 3; ++i)
        origins[i]->setToggleState (static_cast<int> (filter.origin) == i, juce::dontSendNotification);
    for (int i = 0; i <= sqn::kCategoryCount; ++i)
        categories[i]->setToggleState (filter.category == i - 1, juce::dontSendNotification);
    favouritesOnly.setToggleState (filter.favouritesOnly, juce::dontSendNotification);
    aiOnly.setVisible (sqn::hasAiPreset (*shown));
    aiOnly.setToggleState (filter.aiOnly, juce::dontSendNotification);
    tags.setButtonText (filter.tags.empty() ? tr (Text::preset_tags_none) : tr (Text::preset_tags_chosen, { { "n", juce::String (static_cast<int> (filter.tags.size())) } }));
    tags.setTooltip (tr (Text::preset_tags_tooltip));
    const auto keep = selectedKey;  // the old row numbers mean other presets now
    list.updateContent();
    selectedKey = keep;
    int select = -1;
    for (int i = 0; i < rows.size() && select < 0; ++i)
        if (rows.getReference (i).preset != nullptr && rows.getReference (i).preset->key == selectedKey)
            select = i;
    if (select >= 0)
        list.selectRow (select);
    else
        list.deselectAllRows();
    list.repaint();
    showDetails();
    updateButtons();
}

void PresetBrowser::refresh()
{
    const auto key = proc.presets().key();
    if (key != loadedKey)  // another preset was loaded (arrows, DAW, undo): the selection follows
    {
        loadedKey = selectedKey = key;
        rebuild();
        return;
    }
    list.repaint();
    showDetails();
    updateButtons();
}

const sqn::PresetEntry* PresetBrowser::target() const
{
    if (! selectedKey.empty())
        if (const auto* e = shown->find (selectedKey))
            return e;
    return shown->find (proc.presets().key());
}

bool PresetBrowser::targetIsOwn() const
{
    const auto* e = target();
    return e != nullptr && ! e->factory;
}

void PresetBrowser::showDetails()
{
    const auto* e = target();
    juce::String t;
    if (e != nullptr)
    {
        t << utf8 (e->name) << "\n" << categoryWord (e->category) << juce::String::fromUTF8 (" \xc2\xb7 ") << tr (e->factory ? Text::preset_origin_factory : Text::preset_origin_user);
        if (sqn::hasAiTag (e->doc.meta.tags))
            t << juce::String::fromUTF8 (" \xc2\xb7 ") << tr (Text::preset_ai_only);
        t << "\n";
        if (! e->doc.meta.author.empty())
            t << tr (Text::preset_field_author) << ": " << utf8 (e->doc.meta.author) << "\n";
        juce::StringArray words;
        for (const auto& tag : e->doc.meta.tags)
            if (tag != sqn::kAiTag)  // said in the line above
                words.add (tagWord (tag));
        if (! words.isEmpty())
            t << tr (Text::preset_field_tags) << ": " << words.joinIntoString (", ") << "\n";
        if (! e->factory)
            t << tr (Text::preset_file) << ": " << utf8 (e->fileName) << "\n";
        if (! e->doc.meta.description.empty())
            t << "\n" << utf8 (e->doc.meta.description);
    }
    if (details.getText() != t)
        details.setText (t, false);
    details.setTemporaryUnderlining (marksIn (t, filter.search));
}

void PresetBrowser::updateButtons()
{
    const auto* e = target();
    const bool on = e != nullptr && shown->favourites.count (e->key) > 0;
    favourite.setEnabled (e != nullptr);
    favourite.setButtonText (tr (on ? Text::preset_unfavourite : Text::preset_favourite));
    favourite.setTooltip (tr (Text::preset_favourite_tooltip));
    const auto& d = proc.session().document();
    back.setEnabled (sqn::isModified (d));
    const int ab = proc.presets().ab();
    aButton.setToggleState (ab == 0, juce::dontSendNotification);
    bButton.setToggleState (ab == 1, juce::dontSendNotification);
    copyButton.setButtonText (juce::String (ab == 0 ? "A" : "B") + juce::String::fromUTF8 (" \xe2\x86\x92 ") + (ab == 0 ? "B" : "A"));
}

// ------------------------------------------------------------------------------------------------ list

juce::String PresetBrowser::rowText (int i) const { return i >= 0 && i < rows.size() ? rows.getReference (i).text : juce::String(); }
const sqn::PresetEntry* PresetBrowser::rowPreset (int i) const { return i >= 0 && i < rows.size() ? rows.getReference (i).preset : nullptr; }
int PresetBrowser::findRow (const juce::String& name) const
{
    for (int i = 0; i < rows.size(); ++i)
        if (rows.getReference (i).preset != nullptr && rows.getReference (i).text == name)
            return i;
    return -1;
}

void PresetBrowser::paintListBoxItem (int i, juce::Graphics& g, int width, int height, bool selected)
{
    if (i < 0 || i >= rows.size())
        return;
    const auto& row = rows.getReference (i);
    juce::Rectangle<int> r (0, 0, width, height);
    if (selected)
    {
        g.setColour (col::raised());
        g.fillRect (r);
        g.setColour (col::accent());
        g.drawRect (r, list.hasKeyboardFocus (true) ? 2 : 1);
    }
    r.reduce (6, 0);
    if (row.kind != Row::Kind::Preset)
    {
        g.setFont (uiFont (12.0f, row.kind == Row::Kind::Header));
        g.setColour (row.kind == Row::Kind::Header ? col::accent() : row.diag.has_value() ? col::warn() : col::dim());
        g.drawText (row.text, r, juce::Justification::centredLeft, true);
        return;
    }
    const auto& e = *row.preset;
    heart (g, r.removeFromLeft (kHeartWidth - 6).withSizeKeepingCentre (13, 12).toFloat(), shown->favourites.count (e.key) > 0);
    auto category = r.removeFromRight (juce::jmin (100, width / 3));
    if (! e.factory)  // the mark of the own presets: a shape, not only a colour
    {
        const auto mark = r.removeFromRight (16).withSizeKeepingCentre (8, 8).toFloat();
        juce::Path diamond;
        diamond.addQuadrilateral (mark.getCentreX(), mark.getY(), mark.getRight(), mark.getCentreY(), mark.getCentreX(), mark.getBottom(), mark.getX(), mark.getCentreY());
        g.setColour (col::accent());
        g.fillPath (diamond);
    }
    const auto font = uiFont (13.0f, e.key == proc.presets().key());
    drawMarked (g, row.text, r, font, col::text(), filter.search);
    drawMarked (g, categoryWord (e.category), category, uiFont (11.0f), col::dim(), filter.search);
    r.removeFromLeft (static_cast<int> (std::ceil (widthOf (font, row.text))) + 12);
    if (r.getWidth() >= 60)
        drawMarked (g, placesText (e), r.withTrimmedRight (8), uiFont (11.0f), col::dim(), filter.search);
}

// Where the search found a word that is neither in the name nor in the category: "Tags: dunkel", "Beschreibung: …".
juce::String PresetBrowser::placesText (const sqn::PresetEntry& e) const
{
    juce::StringArray out;
    for (const auto& p : sqn::searchPlaces (e, filter.search))
    {
        const auto text = utf8 (p.text), shownTag = tagWord (p.text), found = utf8 (p.word);
        if (p.field == sqn::SearchPlace::Field::Author)
            out.add (tr (Text::preset_field_author) + ": " + text);
        else if (p.field == sqn::SearchPlace::Field::Description)
            out.add (tr (Text::preset_field_description) + ": " + text);
        else if (const bool seen = ! marksIn (shownTag, filter.search).isEmpty(); ! seen || sqn::tagIndex (p.text) != e.category || e.category < 0)
            out.add (tr (Text::preset_field_tags) + ": " + shownTag + (seen ? juce::String() : " (" + found + ")"));
    }
    return out.joinIntoString (juce::String::fromUTF8 (" \xc2\xb7 "));
}

juce::String PresetBrowser::getNameForRow (int i)
{
    const auto* e = rowPreset (i);
    const auto places = e != nullptr ? placesText (*e) : juce::String();
    return places.isEmpty() ? rowText (i) : rowText (i) + ", " + places;
}

juce::String PresetBrowser::getTooltipForRow (int i)
{
    const auto* e = rowPreset (i);
    if (e == nullptr)
        return rowText (i);
    const auto places = placesText (*e);
    return (e->factory ? utf8 (e->name) : utf8 (e->name) + " (" + utf8 (e->fileName) + ")") + (places.isEmpty() ? places : "\n" + places);
}

void PresetBrowser::listBoxItemClicked (int i, const juce::MouseEvent& e)
{
    if (const auto* p = rowPreset (i); p != nullptr && e.x < kHeartWidth)
        setFavourite (p->key, shown->favourites.count (p->key) == 0);
    else if (p == nullptr || e.getNumberOfClicks() < 2 || p->key != loadedKey)  // the first click of a double click has loaded it
        returnKeyPressed (i);
}

void PresetBrowser::listBoxItemDoubleClicked (int i, const juce::MouseEvent& e)
{
    if (rowPreset (i) != nullptr && e.x >= kHeartWidth)
        actions.close();
}

// The arrow keys load what they choose, for listening through the list. A held key runs over many rows: each load is an undo
// step, so only the row where it stops is loaded.
void PresetBrowser::loadSoon()
{
    juce::Timer::callAfterDelay (120, [safe = juce::Component::SafePointer<PresetBrowser> (this), n = ++moves]
    {
        if (safe == nullptr || safe->moves != n || safe->dialog->isVisible())
            return;
        const int i = safe->list.getSelectedRow();
        if (const auto* e = safe->rowPreset (i); e != nullptr && e->key != safe->loadedKey)
            safe->returnKeyPressed (i);
    });
}

void PresetBrowser::returnKeyPressed (int i)
{
    ++moves;  // nothing older loads after this
    if (i < 0 || i >= rows.size())
        return;
    const auto row = rows[i];
    if (row.preset != nullptr)
    {
        const auto keep = shown;  // loading may bring a new list
        selectedKey = loadedKey = row.preset->key;
        list.selectRow (i);
        actions.load (*row.preset);
        refresh();
    }
    else if (row.diag.has_value())
        actions.showHelp (*row.diag);
}

void PresetBrowser::selectedRowsChanged (int i)
{
    if (const auto* e = rowPreset (i))
    {
        selectedKey = e->key;
        showDetails();
        updateButtons();
    }
}

void PresetBrowser::timerCallback()
{
    auto& service = proc.presetService();
    if (service.list() != shown)
    {
        rebuild();
        actions.changed();
    }
    if (++ticks >= 10)  // the folder, about once a second, only while the browser is open
    {
        ticks = 0;
        service.refreshIfChanged();
    }
}

// ------------------------------------------------------------------------------------------------ actions on files

void PresetBrowser::setFavourite (const std::string& key, bool on)
{
    auto problem = std::make_shared<std::optional<sqn::Diagnostic>>();
    proc.presetService().run ([problem, key, on] (sqn::PresetFolder& f) { *problem = f.setFavourite (key, on).problem; },
                              [safe = juce::Component::SafePointer<PresetBrowser> (this), problem]
    {
        if (safe == nullptr)
            return;
        safe->rebuild();
        if (problem->has_value())
            safe->say (withCode (**problem));
    });
}

void PresetBrowser::save()
{
    actions.flush();
    if (proc.presets().canSave())
        runSave (false, proc.session().document(), proc.presets().ticket());
    else
        saveAs();
}

// `d` and `ticket` are those of the click on "Save": another sound may come in while the file is checked or while the
// question is open (the DAW's program list, a project state), and the answer is not about that one.
void PresetBrowser::runSave (bool confirmed, sqn::Document d, std::shared_ptr<const sqn::Document> ticket)
{
    dialog->setVisible (false);
    if (d.source == nullptr)
        return;
    auto written = std::make_shared<sqn::PresetWrite>();
    proc.presetService().run (
        [written, d, key = d.source->key, hash = d.source->fileHash, confirmed] (sqn::PresetFolder& f) { *written = f.save (d, key, hash, confirmed); },
        // The service belongs to the processor: it is there when this runs. The browser may be gone.
        [safe = juce::Component::SafePointer<PresetBrowser> (this), p = &proc, written, d, ticket]
    {
        p->presets().saved (*written, ticket);
        if (safe == nullptr)
            return;
        safe->rebuild();
        safe->actions.changed();
        if (written->ok)
            safe->say (tr (Text::preset_saved, { { "name", utf8 (written->document.name) } }));
        else if (written->error->id == sqn::ErrorId::RChangedOutside)
        {
            safe->dialog->openQuestion (tr (Text::preset_save), withCode (*written->error));
            safe->dialog->setAnswers ({ { tr (Text::preset_save_anyway), [safe, d, ticket] { if (safe != nullptr) safe->runSave (true, d, ticket); } }, { tr (Text::preset_cancel), {} } });
        }
        else
            safe->say (withCode (*written->error));
    });
}

void PresetBrowser::saveAs()
{
    actions.flush();
    // The form is about the sound it was opened for, also if another one comes in while it is open (program change, throw).
    const auto d = proc.session().document();
    const auto ticket = proc.presets().ticket();
    dialog->openForm (tr (Text::preset_save_as_title), utf8 (d.name), &d);
    dialog->setAnswers ({ { tr (Text::preset_save), [this, d, ticket] { submitSaveAs (dialog->formDocument (d), {}, ticket); } },
                          { tr (Text::preset_cancel), {} } });
}

void PresetBrowser::submitSaveAs (sqn::Document d, const std::string& replaceKey, std::shared_ptr<const sqn::Document> ticket)
{
    auto written = std::make_shared<sqn::PresetWrite>();
    proc.presetService().run (
        [written, d, replaceKey] (sqn::PresetFolder& f) { *written = f.saveAs (d, replaceKey); },
        [safe = juce::Component::SafePointer<PresetBrowser> (this), p = &proc, written, d, ticket]
    {
        p->presets().saved (*written, ticket);
        if (safe == nullptr)
            return;
        safe->selectedKey = safe->loadedKey = p->presets().key();
        safe->rebuild();
        safe->actions.changed();
        auto& sheet = *safe->dialog;
        if (written->ok)
        {
            sheet.dismiss();
            safe->say (tr (Text::preset_saved, { { "name", utf8 (written->document.name) } }));
            return;
        }
        if (written->error->id != sqn::ErrorId::RNameTaken)
        {
            sheet.say (withCode (*written->error));  // the dialog stays open
            return;
        }
        // Section 7: a free name is offered; another preset of one's own may be overwritten after a question with both names.
        const auto suggestion = utf8 (written->suggestion);
        auto useSuggestion = [safe, d, suggestion, ticket] () mutable
        {
            if (safe == nullptr)
                return;
            d.name = suggestion.toStdString();
            safe->submitSaveAs (d, {}, ticket);
        };
        const auto* taken = safe->shown->find (written->takenKey);
        if (taken == nullptr)  // a factory preset: nothing to overwrite
        {
            sheet.say (withCode (*written->error));
            sheet.nameField().setText (suggestion, false);
            sheet.nameField().grabKeyboardFocus();
            return;
        }
        sheet.openQuestion (tr (Text::preset_overwrite_title),
                            tr (Text::preset_overwrite, { { "name", utf8 (d.name) }, { "old", utf8 (taken->name) }, { "file", utf8 (taken->fileName) } }));
        sheet.setAnswers ({ { tr (Text::preset_overwrite_yes), [safe, d, ticket, key = written->takenKey] { if (safe != nullptr) safe->submitSaveAs (d, key, ticket); } },
                            { tr (Text::preset_save_under, { { "name", suggestion } }), useSuggestion },
                            { tr (Text::preset_cancel), {} } });
    });
}

void PresetBrowser::rename()
{
    if (! targetIsOwn())
        return;
    const auto key = target()->key;
    dialog->openForm (tr (Text::preset_rename_title), utf8 (target()->name), nullptr);
    dialog->setAnswers ({ { tr (Text::preset_rename), [this, key]
                            {
                                auto written = std::make_shared<sqn::PresetWrite>();
                                const auto name = dialog->nameField().getText().trim().toStdString();
                                proc.presetService().run ([written, key, name] (sqn::PresetFolder& f) { *written = f.rename (key, name); },
                                                          [safe = juce::Component::SafePointer<PresetBrowser> (this), p = &proc, written, key]
                                {
                                    p->presets().renamed (key, *written);
                                    if (safe == nullptr)
                                        return;
                                    if (written->ok)
                                    {
                                        safe->selectedKey = written->key;
                                        safe->loadedKey = p->presets().key();
                                        safe->dialog->dismiss();
                                    }
                                    else
                                        safe->dialog->say (withCode (*written->error));
                                    safe->rebuild();
                                    safe->actions.changed();
                                });
                            } },
                          { tr (Text::preset_cancel), {} } });
}

void PresetBrowser::remove()
{
    if (! targetIsOwn())
        return;
    const auto key = target()->key;
    dialog->openQuestion (tr (Text::preset_delete_title), tr (Text::preset_delete, { { "name", utf8 (target()->name) } }));
    dialog->setAnswers ({ { tr (Text::preset_delete_yes), [this, key]
                            {
                                dialog->dismiss();
                                auto error = std::make_shared<std::optional<sqn::Diagnostic>>();
                                proc.presetService().run ([error, key] (sqn::PresetFolder& f) { *error = f.remove (key); },
                                                          [safe = juce::Component::SafePointer<PresetBrowser> (this), error]
                                {
                                    if (safe == nullptr)
                                        return;
                                    safe->rebuild();
                                    safe->actions.changed();
                                    safe->say (error->has_value() ? withCode (**error) : tr (Text::preset_deleted));
                                });
                            } },
                          { tr (Text::preset_cancel), {} } });
}

void PresetBrowser::openFolder()
{
    auto error = std::make_shared<std::optional<sqn::Diagnostic>>();
    proc.presetService().run ([error] (sqn::PresetFolder& f) { *error = f.createFolder(); },
                              [safe = juce::Component::SafePointer<PresetBrowser> (this), error]
    {
        if (safe == nullptr)
            return;
        if (error->has_value())
            safe->say (withCode (**error));
        else
            safe->revealFolder (UserSettings::folder().getChildFile (sqn::kPresetsFolderName));
    });
}

juce::Button& PresetBrowser::footerButton (const juce::String& id)
{
    return id == "init" ? init : id == "save" ? saveButton : id == "saveAs" ? saveAsButton : id == "back" ? back
         : id == "a" ? aButton : id == "b" ? bButton : id == "copy" ? copyButton : more;
}

// ------------------------------------------------------------------------------------------------ window

bool PresetBrowser::keyPressed (const juce::KeyPress& k)
{
    if (dialog->isVisible())
        return k == juce::KeyPress::escapeKey && dialog->keyPressed (k);
    if (k == juce::KeyPress::escapeKey)
    {
        actions.close();
        return true;
    }
    if (k.getModifiers().isCommandDown() && (k.getKeyCode() == 'F' || k.getKeyCode() == 'f'))
    {
        search.grabKeyboardFocus();
        return true;
    }
    if ((k == juce::KeyPress::upKey || k == juce::KeyPress::downKey) && list.getNumSelectedRows() == 0)
    {
        list.selectRow (0);
        list.grabKeyboardFocus();
        return true;
    }
    return false;
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (col::bg());
    const auto card = getLocalBounds().toFloat().reduced (4.0f);
    g.setColour (col::panel());
    g.fillRoundedRectangle (card, theme().radiusNode);
    g.setColour (col::accent().withAlpha (0.7f));
    g.drawRoundedRectangle (card, theme().radiusNode, theme().borderWidth);
}

void PresetBrowser::resized()
{
    auto r = getLocalBounds().reduced (12, 10);
    dialog->setBounds (getLocalBounds());

    auto top = r.removeFromTop (28);
    close.setBounds (top.removeFromRight (28));
    top.removeFromRight (4);
    help.setBounds (top.removeFromRight (28));
    top.removeFromRight (10);
    for (int i = 3; --i >= 0;)
        origins[i]->setBounds (top.removeFromRight (widthOf (*origins[i], 28)));
    top.removeFromRight (8);
    favouritesOnly.setBounds (top.removeFromRight (widthOf (favouritesOnly, 28)));
    top.removeFromRight (8);
    title.setBounds (top.removeFromLeft (80));
    search.setBounds (top);
    r.removeFromTop (4);

    auto row = r.removeFromTop (26);
    categoryLabel.setBounds (row.removeFromLeft (80));
    int wanted = 0;
    for (auto* b : categories)
        wanted += widthOf (*b, 26);
    // The words take their room; what is left (or missing) is shared.
    const int spare = (row.getWidth() - wanted) / categories.size();
    for (auto* b : categories)
        b->setBounds (row.removeFromLeft (widthOf (*b, 26) + juce::jmin (spare, 16)));
    r.removeFromTop (4);
    auto tagRow = r.removeFromTop (26).withTrimmedLeft (80);
    tags.setBounds (tagRow.removeFromLeft (180));
    tagRow.removeFromLeft (8);
    aiOnly.setBounds (tagRow.removeFromLeft (widthOf (aiOnly, 26)));
    r.removeFromTop (6);

    auto foot = r.removeFromBottom (28);
    message.setBounds (r.removeFromBottom (20));
    r.removeFromBottom (2);
    auto right = r.removeFromRight (juce::jlimit (240, 360, r.getWidth() * 2 / 5));
    list.setBounds (r);
    right.removeFromLeft (8);
    favourite.setBounds (right.removeFromBottom (26));
    right.removeFromBottom (4);
    details.setBounds (right);

    auto place = [&foot] (juce::TextButton& b, int gap)
    {
        b.setBounds (foot.removeFromLeft (widthOf (b, 28)));
        foot.removeFromLeft (gap);
    };
    place (init, 6);
    place (saveButton, 6);
    place (saveAsButton, 14);
    more.setBounds (foot.removeFromRight (widthOf (more, 28)));
    place (back, 14);
    place (aButton, 2);
    place (bButton, 6);
    place (copyButton, 0);
}
}
