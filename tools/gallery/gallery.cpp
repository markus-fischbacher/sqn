// Picture gallery with reference images (docs/PLAN-testautomatik.md, section "(d) Bildergalerie", package 4).
// Part of the sqn_ui_tests executable (it links the same editor sources); run as
//     sqn_ui_tests <repo root> <out dir> --gallery            language: SQN_LANG=de|en (ctest runs both)
// Every view of the editor is rendered headless, in-process, with the software renderer, at a fixed time, without animation timing
// and without live audio (the audio path is driven block by block), and compared with the accepted reference image in
// tests/golden/macos-arm64/<lang>/. Output (<out dir> = <build>/gallery):
//     <lang>/new/<id>.png    this run
//     <lang>/ref/<id>.png    the accepted reference (a copy, so the page works from the build folder alone)
//     <lang>/diff/<id>.png   the deviation, highlighted (only where the picture differs)
//     <lang>/result.json     what happened to each picture
//     index.html             the offline page for Maxx (tools/gallery/page.html.in), made from the result files of all languages
// A picture is "same" (matches the reference within the tolerance), "changed" (does not) or "new" (no accepted reference yet: the first
// judgement is Maxx's). The exit code is 0 unless a picture could not be rendered twice with the same pixels (the render is not
// deterministic) or a crash: the gallery is a view for the person, not a gate. The protocol rows it covers are written like every other
// test does (SQN_COVERS): a row is "auto ok" only if all its pictures match their accepted reference; a picture without an accepted
// reference leaves its group "not run" (first judgement pending), never ok.
// Test code: it never ships. Colours below are for the diff pictures only.
#include <algorithm>
#include <cstdio>
#include <functional>
#include <map>
#include <set>

#include "PluginEditor.h"
#include "UserSettings.h"
#include "McpFakeHost.h"
#include "sqn/ui_logic.h"
#include "SlotPanel.h"
#include "CurveView.h"
#define SQN_ROWCOVER_NAME "sqn_gallery"
#define SQN_ROWCOVER_COUNTERS gChecks, gFailures
#include "row_cover.h"

int galleryMain (const juce::File& root, const juce::File& out);

namespace
{
long long gChecks = 0, gFailures = 0;

// ---- tolerance. Rendering is deterministic on one machine; between two Macs (same OS family) the glyph edges can differ by a few
// levels. A pixel counts as different if one channel differs by more than kPixelTolerance (of 255); a picture deviates if more than
// kMaxFraction of its pixels (but at least kMinPixels) differ. A changed word is a few hundred pixels, so it is found.
constexpr int kPixelTolerance = 6;
constexpr double kMaxFraction = 0.0002;
constexpr long long kMinPixels = 12;

// Also delivers everything posted up to then: on a busy machine the loop can use up its time without handling a message, and the
// two renders of a picture would differ (ui_tests.cpp).
void pump (int ms)
{
    auto* mm = juce::MessageManager::getInstance();
    mm->runDispatchLoopUntil (ms);
    const auto delivered = std::make_shared<bool> (false);
    juce::MessageManager::callAsync ([delivered] { *delivered = true; });
    while (! *delivered && mm->runDispatchLoopUntil (1)) {}
}
template <typename Cond> void pumpUntil (Cond cond, int maxMs)
{
    for (int waited = 0; ! cond() && waited < maxMs; waited += 20)
        pump (20);
}

// ---- the pictures
enum class Scene
{
    Tab0, Tab1, Tab2, Tab3, Tab4, Tab5,  // the six tabs on the Pad preset (Klang, Regler, Morph, Funktionen, Effekte, Canvas)
    Curves,                               // eight slots, one of every role: the curve in every row
    CurvesList,                           // the slot list alone, full height
    Legend,                               // the slot list with the legends of all slots, full height
    LegendView,                           // the window with the legends shown
    Idle,                                 // an Amp curve with the live line ready, no note
    Held,                                 // a note is held: the live line runs, the calculated preview is dimmed
    Picker,                               // the start choice of a new instance
    Help,                                 // a reference page in the help panel
    Error,                                // a formula with a typo: the message with its ID
    Ended,                                // the note was released and the voice has ended: the finished line with the End mark
    Completion,                           // two letters typed into a formula: the completion list
    App,                                  // the standalone app's editor: app bar and on-screen keyboard
    CanvasSelected, CanvasMacro, CanvasEffect, CanvasSlot, CanvasPad, CanvasOutput,                       // the Pad preset's canvas with one slot node selected
    Library,                              // the library over the slot column (a patch with an Amp slot chosen)
    LibraryUpdate,                        // a slot whose block has a newer version in the person's folder
    LibraryQuestion,                      // "switch every call to the new version?"
    Dice,                                 // the dice tab after a throw, with a locked slot
    DiceKnobs,                            // the knob tab: a locked knob and one locked along
    Presets,                              // the preset browser with an own preset, a favourite and a file that cannot be read
    PresetSaveAs,                         // its "save as" form
    PresetQuestion,                       // the question before another preset is overwritten
    PresetAiEntry,                        // presets saved by an AI: one loaded (mark in the details), the filter button off
    PresetAiFilter,                       // the same with the filter "by AI" on
    PresetSearch,                         // a search: the marks in names, categories, other places and the details
    PresetAiSaveAs,                       // "save as" of such a preset: the mark can be taken off
    McpProposals,                         // AI access: two waiting proposals and an expired one
    McpSetup,                             // its page to set up the connection (token hidden), with a warning
    McpLog,                               // its activity log
    McpGuard,                             // unreleased changes of the AI: the guard in the panel and the status line
    AliasKnobs,                           // the knob tab with renamed knobs: "Cutoff (k1)"
    AliasHover,                           // the mouse on k1 in a formula: name and value, the knob lit
    AliasCompletion,                      // the start of a name typed into a formula
    JumpMenu,                             // "Go to" of a macro, open
    JumpArrived,                          // a knob just arrived at: the mark
    TourExpert,                           // the short tour over the expert view (step "macro")
    // The simple view (all scenes above show the expert view).
    Simple,                               // the Pad preset with its three macros
    SimpleRich,                           // a made-up patch with named, bound macros, the XY pad and an effect on a macro
    SimplePlaying,                        // a note is held
    SimpleError,                          // a formula with a typo: the status line and the way to the expert view
    SimpleApp,                            // the standalone app with keyboard
    SimplePicker,                         // the start choice over the simple view
    SimpleDice,                           // the dice line after a throw, with the volume locked
    TourStep                              // the short tour over the simple view, one picture per step
};

bool isSimple (Scene s) { return s >= Scene::Simple; }

struct Spec
{
    Scene scene = Scene::Tab0;
    std::string theme = "neon-cyber";
    int glow = 2;            // 0 off, 1 weak, 2 full
    int w = 960, h = 600;    // window size in points
    int zoom = 100;          // the zoom button: 100, 150, 200 (the picture is rendered at that scale)
    int density = 1;         // 2 = a Retina display (two pixels per point on top of the zoom)
    bool deOnly = false;     // not rendered in the other language (the matrix stays small)
    int step = 0;            // TourStep: 1..4
};

const char* sceneName (Scene s)
{
    switch (s)
    {
        case Scene::Tab0: return "klang";
        case Scene::Tab1: return "regler";
        case Scene::Tab2: return "morph";
        case Scene::Tab3: return "funktionen";
        case Scene::Tab4: return "effekte";
        case Scene::Tab5: return "canvas";
        case Scene::Curves: return "kurven";
        case Scene::CurvesList: return "kurven-liste";
        case Scene::Simple: return "einfach";
        case Scene::SimpleRich: return "einfach-macros";
        case Scene::SimplePlaying: return "einfach-note";
        case Scene::SimpleError: return "einfach-fehler";
        case Scene::SimpleApp: return "einfach-app";
        case Scene::SimplePicker: return "einfach-startauswahl";
        case Scene::Legend: return "legende-liste";
        case Scene::LegendView: return "legende";
        case Scene::Idle: return "huellkurve-ruhe";
        case Scene::Held: return "huellkurve-note";
        case Scene::Picker: return "startauswahl";
        case Scene::Help: return "hilfe";
        case Scene::Error: return "fehler";
        case Scene::Ended: return "huellkurve-ende";
        case Scene::Completion: return "vervollstaendigung";
        case Scene::App: return "app";
        case Scene::CanvasSelected: return "canvas-auswahl";
        case Scene::CanvasMacro: return "canvas-macro";
        case Scene::CanvasEffect: return "canvas-effekt";
        case Scene::CanvasSlot: return "canvas-slot";
        case Scene::CanvasPad: return "canvas-xy";
        case Scene::CanvasOutput: return "canvas-ausgang";
        case Scene::Library: return "bibliothek";
        case Scene::LibraryUpdate: return "bibliothek-neue-version";
        case Scene::LibraryQuestion: return "bibliothek-frage";
        case Scene::Dice: return "wuerfel";
        case Scene::DiceKnobs: return "wuerfel-regler";
        case Scene::SimpleDice: return "einfach-wuerfel";
        case Scene::Presets: return "presets";
        case Scene::PresetSaveAs: return "presets-speichern-unter";
        case Scene::PresetQuestion: return "presets-frage";
        case Scene::PresetAiEntry: return "presets-ki-eintrag";
        case Scene::PresetAiFilter: return "presets-ki-filter";
        case Scene::PresetSearch: return "presets-suche";
        case Scene::PresetAiSaveAs: return "presets-ki-speichern";
        case Scene::McpProposals: return "ki-vorschlaege";
        case Scene::McpSetup: return "ki-verbindung";
        case Scene::McpLog: return "ki-protokoll";
        case Scene::McpGuard: return "ki-schutz";
        case Scene::AliasKnobs: return "namen-regler";
        case Scene::AliasHover: return "namen-hover";
        case Scene::AliasCompletion: return "namen-vervollstaendigung";
        case Scene::JumpMenu: return "springen-menue";
        case Scene::JumpArrived: return "springen-ziel";
        case Scene::TourExpert: return "fuehrung-experte";
        case Scene::TourStep: return "fuehrung";
    }
    return "?";
}
std::string themeShort (const std::string& t) { return t == "neon-cyber" ? "neon" : t == "industrial" ? "industrial" : "oszi"; }

// Industrial has no glow (strength 0): the glow setting cannot change its picture, so it has one picture only.
std::string idOf (const Spec& s)
{
    std::string id = std::string (sceneName (s.scene)) + (s.step > 0 ? "-schritt" + std::to_string (s.step) : "") + "-" + themeShort (s.theme);
    if (s.theme != "industrial")
        id += s.glow == 0 ? "-glowaus" : s.glow == 1 ? "-glowschwach" : "-glowvoll";
    id += "-" + std::to_string (s.w) + "x" + std::to_string (s.h);
    if (s.zoom != 100)
        id += "-z" + std::to_string (s.zoom);
    if (s.density != 1)
        id += "-" + std::to_string (s.density) + "x";
    return id;
}

Spec mk (Scene sc, const std::string& theme, int glow, int w, int h, int zoom = 100, int density = 1, bool deOnly = false)
{
    Spec s;
    s.scene = sc;
    s.theme = theme;
    s.glow = theme == "industrial" ? 0 : glow;
    s.w = w;
    s.h = h;
    s.zoom = zoom;
    s.density = density;
    s.deOnly = deOnly;
    return s;
}

const char* const kThemes[3] = { "neon-cyber", "industrial", "oszilloskop" };

// ---- documents
sqn::Document presetDoc (const char* id)
{
    for (const auto& p : sqn::builtinPresets())
        if (std::string (p.id) == id)
            return p.doc;
    return {};
}
sqn::Document docOf (const std::vector<std::pair<sqn::Role, const char*>>& slots)
{
    sqn::Document d;
    for (const auto& s : slots)
    {
        sqn::SlotDoc sd;
        sd.id = d.nextSlotId++;
        sd.role = s.first;
        sd.formula = s.second;
        d.slots.push_back (sd);
    }
    return d;
}
sqn::Document curvesDoc()
{
    auto d = docOf ({ { sqn::Role::Osc, "k1 * sin(tau * ph)" }, { sqn::Role::Pitch, "k2 * beat" }, { sqn::Role::Pitch, "k8 * 0.5 * beat" },
                      { sqn::Role::Shaper, "tanh(x * k3)" }, { sqn::Role::Filter, "k4 * 12" }, { sqn::Role::Amp, "gate * k5" },
                      { sqn::Role::Gate, "beat_frac < k6" }, { sqn::Role::NoteIndex, "floor(beat * k7)" } });
    const float value[8] = { 0.6f, 2.0f, 3.0f, 0.0f, 0.8f, 0.5f, 1.0f, 0.5f }, hi[8] = { 1.0f, 12.0f, 20.0f, 3.0f, 1.0f, 1.0f, 4.0f, 1.0f },
                lo[8] = { 0.0f, 0.0f, 0.1f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    for (size_t k = 0; k < 8; ++k)
    {
        d.knobs[k].value = d.knobs[k].def = value[k];
        d.knobs[k].min = lo[k];
        d.knobs[k].max = hi[k];
    }
    return d;
}
sqn::Document legendDoc()
{
    auto d = docOf ({ { sqn::Role::Osc, "k1 * sin(tau * ph)" }, { sqn::Role::Pitch, "k2 * beat" }, { sqn::Role::Shaper, "tanh(x * k3)" },
                      { sqn::Role::Filter, "k4 * 12" }, { sqn::Role::Amp, "gate * k5" }, { sqn::Role::Gate, "beat_frac < k6" },
                      { sqn::Role::NoteIndex, "floor(beat * k7)" } });
    d.slots[1].name = "Vibrato";
    return d;
}
// The envelope of the dimming tests: a slow pendulum while held, a release that reaches 0 after 0.2 s.
sqn::Document envelopeDoc()
{
    auto d = docOf ({ { sqn::Role::Amp, "k1 * (0.6 + 0.4 * sin(t * 2.0)) * (gate + (1 - gate) * clamp(1.0 - t_off * 5.0, 0.0, 1.0))" }, { sqn::Role::Pitch, "2.0 * sin(t * 3.0)" },
                    { sqn::Role::Osc, "0.3 * sin(tau * ph)" }, { sqn::Role::Gate, "gate" } });
    d.knobs[0].value = d.knobs[0].def = 0.8f;
    d.knobs[0].min = 0.0f;
    d.knobs[0].max = 1.0f;
    return d;
}

// Renamed knobs and a renamed macro: short names, a long one, one knob a macro drives.
sqn::Document aliasDoc()
{
    auto d = docOf ({ { sqn::Role::Osc, "sin(tau * ph) + k1 * sin(3.0 * tau * ph) + k4 * m1" }, { sqn::Role::Shaper, "tanh(x * k2)" }, { sqn::Role::Amp, "gate * k3" } });
    const char* names[3] = { "Cutoff", "Drive", "Akzent-Muster" };
    for (size_t k = 0; k < 3; ++k)
    {
        d.knobs[k].name = names[k];
        d.knobs[k].value = d.knobs[k].def = 0.25f * static_cast<float> (k + 1);
    }
    d.macros[0].name = "Helligkeit";
    d.macros[0].value = 0.6f;
    d.macroBindings.push_back ({ 1, 0, 0.0f, 1.0f });
    return d;
}

// ---- pixels
using Rgba = juce::Image;
juce::Image toArgb (const juce::Image& in)
{
    return in.getFormat() == juce::Image::ARGB ? in : in.convertedToFormat (juce::Image::ARGB);
}
uint64_t hashOf (const juce::Image& in)
{
    juce::Image img = toArgb (in);
    juce::Image::BitmapData bd (img, juce::Image::BitmapData::readOnly);
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < bd.height; ++y)
    {
        const auto* line = bd.getLinePointer (y);
        for (int x = 0; x < bd.width * 4; ++x)
        {
            h ^= line[x];
            h *= 1099511628211ull;
        }
    }
    return h ^ (static_cast<uint64_t> (bd.width) << 32) ^ static_cast<uint64_t> (bd.height);
}
std::string hex (uint64_t v)
{
    char buf[24];
    std::snprintf (buf, sizeof buf, "%016llx", static_cast<unsigned long long> (v));
    return buf;
}
bool sameBits (const juce::Image& a, const juce::Image& b)
{
    return a.getWidth() == b.getWidth() && a.getHeight() == b.getHeight() && hashOf (a) == hashOf (b);
}
bool writePng (const juce::Image& img, const juce::File& f)
{
    f.getParentDirectory().createDirectory();
    f.deleteFile();
    juce::FileOutputStream out (f);
    if (out.failedToOpen())
        return false;
    juce::PNGImageFormat png;
    return png.writeImageToStream (img, out);
}

struct Diff
{
    bool sizeDiffers = false;
    long long differing = 0, total = 0;
    int maxDelta = 0;
    bool deviates = false;
    juce::Image picture;  // the new image, dimmed, the differing pixels highlighted
};
Diff compareImages (const juce::Image& newer, const juce::Image& ref)
{
    Diff d;
    d.total = static_cast<long long> (newer.getWidth()) * newer.getHeight();
    if (newer.getWidth() != ref.getWidth() || newer.getHeight() != ref.getHeight())
    {
        d.sizeDiffers = d.deviates = true;
        return d;
    }
    juce::Image a = toArgb (newer), b = toArgb (ref);
    juce::Image out (juce::Image::ARGB, a.getWidth(), a.getHeight(), true, juce::SoftwareImageType());
    {
        juce::Image::BitmapData da (a, juce::Image::BitmapData::readOnly), db (b, juce::Image::BitmapData::readOnly), dout (out, juce::Image::BitmapData::writeOnly);
        std::vector<char> mark (static_cast<size_t> (d.total), 0);
        for (int y = 0; y < da.height; ++y)
            for (int x = 0; x < da.width; ++x)
            {
                const auto pa = da.getPixelColour (x, y), pb = db.getPixelColour (x, y);
                const int delta = juce::jmax (std::abs (pa.getRed() - pb.getRed()), std::abs (pa.getGreen() - pb.getGreen()), std::abs (pa.getBlue() - pb.getBlue()));
                d.maxDelta = juce::jmax (d.maxDelta, delta);
                if (delta > kPixelTolerance)
                {
                    ++d.differing;
                    mark[static_cast<size_t> (y) * static_cast<size_t> (da.width) + static_cast<size_t> (x)] = 1;
                }
            }
        // the new picture at a third of its brightness; every differing pixel, and a pixel around it so a single dot can be seen, in magenta
        const juce::Colour highlight = juce::Colour (0xffff2bd6);
        for (int y = 0; y < da.height; ++y)
            for (int x = 0; x < da.width; ++x)
            {
                bool hit = false;
                for (int dy = -1; dy <= 1 && ! hit; ++dy)
                    for (int dx = -1; dx <= 1 && ! hit; ++dx)
                    {
                        const int xx = x + dx, yy = y + dy;
                        if (xx >= 0 && yy >= 0 && xx < da.width && yy < da.height)
                            hit = mark[static_cast<size_t> (yy) * static_cast<size_t> (da.width) + static_cast<size_t> (xx)] != 0;
                    }
                const auto p = da.getPixelColour (x, y);
                dout.setPixelColour (x, y, hit ? highlight : p.withMultipliedBrightness (0.35f));
            }
    }
    d.picture = out;
    d.deviates = d.differing > juce::jmax (kMinPixels, static_cast<long long> (kMaxFraction * static_cast<double> (d.total)));
    return d;
}

#define GCHECK(c) do { ++gChecks; if (! (c)) { ++gFailures; std::printf ("FAIL gallery %s\n", #c); } } while (0)

// A patch for the pictures only (no factory preset has a bound macro): the Pad with named macros on its knobs, one macro on the
// reverb and the XY position in a formula. Made through the session like a person would.
void makeRich (sqn::Session& s)
{
    bool ok = true;
    const char* names[3] = { "Helligkeit", "Raum", "Bewegung" };
    for (int i = 0; i < 3; ++i)
        ok = s.execute (sqn::RenameParam { sqn::ParamKind::Macro, i, names[i] }).ok && ok;
    ok = s.execute (sqn::BindMacro { 0, 0, 0.0f, 1.0f }).ok && ok;
    ok = s.execute (sqn::SetSetting { sqn::Setting::ReverbOn, 1.0 }).ok && ok;
    ok = s.execute (sqn::BindEffectMacro { static_cast<int> (sqn::effectOf (sqn::Setting::ReverbMix)), 1, 0.0f, 1.0f }).ok && ok;
    ok = s.execute (sqn::BindMacro { 1, 2, 0.0f, 1.0f }).ok && ok;
    ok = s.execute (sqn::SetParam { sqn::ParamKind::Macro, 0, 0.6f }).ok && ok;
    ok = s.execute (sqn::SetParam { sqn::ParamKind::Macro, 1, 0.35f }).ok && ok;
    const auto& slots = s.document().slots;
    for (const auto& slot : slots)
        if (slot.role == sqn::Role::Pitch)
        {
            const auto formula = slot.formula + " + 0.01 * xy_x";
            ok = s.execute (sqn::makeFormulaEdit (s.document(), slot.id, formula)).ok && ok;
            break;
        }
    GCHECK (ok && s.status().ok());
}

// The library pictures: an Amp, a Gate and an Osc slot; for the newer version a block of the person's folder that fits Amp and
// Gate, used in the Gate slot as version 1 while the folder now holds version 2.
sqn::Document libraryDoc()
{
    sqn::Document d;
    d.name = "Test";
    for (const auto& [role, formula] : { std::pair<sqn::Role, const char*> { sqn::Role::Amp, "gate" }, { sqn::Role::Gate, "1" }, { sqn::Role::Osc, "sin(tau * ph)" } })
    {
        sqn::SlotDoc slot;
        slot.id = d.nextSlotId++;
        slot.role = role;
        slot.formula = formula;
        d.slots.push_back (slot);
    }
    return d;
}

juce::File galleryBlockFile() { return ui::blocksFolder().getChildFile ("puls.sqnblock"); }

void writeGalleryBlock (int version)
{
    auto t = juce::String::fromUTF8 (sqn::builtinBlockFile ("heartbeat"));
    t = t.replace ("\"id\": \"heartbeat\"", "\"id\": \"puls\"").replace ("\"version\": 1", "\"version\": " + juce::String (version));
    t = t.replace ("\"roles\": [\"amp\"]", "\"roles\": [\"amp\", \"gate\"]").replace ("\"insert\": {", "\"insert\": {\"gate\": \"heartbeat({rate}, {width})\", ");
    t = t.replace ("Herzschlag", "Mein Puls").replace ("\"Heartbeat\"", "\"My pulse\"").replace ("heartbeat(", "puls(");
    galleryBlockFile().getParentDirectory().createDirectory();
    galleryBlockFile().replaceWithText (t);
}

// ---- rendering one picture
struct Rendered
{
    juce::Image image;
    bool ok = false;
    bool late = false;  // the moment the picture shows was over before it could be drawn: render again
};

Rendered renderSpec (const Spec& s)
{
    Rendered r;
    ui::UserSettings::set ("theme", s.theme);
    ui::UserSettings::set ("slot_legends", "0");
    ui::UserSettings::set ("app_show_keyboard", "1");
    ui::UserSettings::set ("app_computer_keys", "1");
    ui::animateCurvesSetting() = true;
    ui::UserSettings::set ("view", isSimple (s.scene) ? "simple" : "expert");
    ui::CurveView::setHold (3.0f, false);
    SqnProcessor proc;
    proc.prepareToPlay (48000.0, 256);
    if (s.scene != Scene::Picker && s.scene != Scene::SimplePicker)
        proc.startChoiceDone();
    if (s.scene == Scene::App || s.scene == Scene::SimpleApp)
        proc.setAppMode (true);  // without a device manager: no device names in the picture, so it is the same on every Mac
    ui::McpFakeHost mcp;  // made up: the pictures open no socket and show no real token
    std::unique_ptr<juce::AudioProcessorEditor> base (proc.createEditor());
    auto* edp = dynamic_cast<SqnEditor*> (base.get());
    if (edp == nullptr)
        return r;
    auto& ed = *edp;
    ed.themeManager().select (s.theme);
    ed.themeManager().setGlow (s.glow);
    ed.setDisplayForTest ({ 0, 0, 3840, 2160 });
    ed.setZoomPercent (s.zoom);
    ed.setSize (s.w, s.h);
    auto& session = proc.session();
    auto loadDoc = [&] (const sqn::Document& d) { session.load (d); ed.refreshNow(); };
    // the live line of a curve view runs on the audio blocks and a clock the test sets: no real time in the picture
    juce::AudioBuffer<float> buf (2, 256);
    juce::MidiBuffer midi;
    const auto tickAll = [&] { for (int i = 0; i < ed.slotList().rowCount(); ++i) ed.slotList().row (i)->curveView().tickLive(); };
    const auto clockAll = [&] (double ms) { for (int i = 0; i < ed.slotList().rowCount(); ++i) ed.slotList().row (i)->curveView().setClockForTests (ms); };
    const auto blocks = [&] (int n)
    {
        for (int i = 0; i < n; ++i)
        {
            buf.clear();
            proc.processBlock (buf, midi);
            midi.clear();
            if (i % 3 == 0)
                tickAll();
        }
    };

    juce::Component* target = &ed;
    switch (s.scene)
    {
        case Scene::McpProposals:
        case Scene::McpSetup:
        case Scene::McpLog:
        case Scene::McpGuard:
        {
            loadDoc (presetDoc ("pad"));
            mcp.running (s.scene == Scene::McpSetup ? sqn::mcp::kDefaultPort + 1 : sqn::mcp::kDefaultPort);
            mcp.logSome();
            if (s.scene == Scene::McpSetup)
                mcp.state.server.warning = "wished port taken";
            if (s.scene == Scene::McpProposals)
            {
                const auto before = presetDoc ("pad");
                auto after = before;
                after.slots[0].formula = "saw(ph) * 0.6 + sin1(ph * 2.0) * k1";
                after.knobs[0].value = after.knobs[0].value > 0.5 ? 0.25 : 0.75;
                after.settings[static_cast<size_t> (sqn::Setting::ReverbOn)] = 1.0 - after.setting (sqn::Setting::ReverbOn);
                mcp.propose ("set_formula", before, &after);
                auto saved = before;
                saved.name = "Warm Pad";
                saved.meta.tags = { "pad", "warm" };
                saved.meta.description = "Soft and wide.";
                mcp.propose ("save_preset", before, &saved);
                mcp.propose ("set_knob", before, &after);
                mcp.set ("p3", sqn::mcp::ProposalState::Expired);
            }
            if (s.scene == Scene::McpGuard)
            {
                mcp.state.guarded = true;
                mcp.state.releaseMeasure = sqn::mcp::Measure::Done;
                mcp.state.releaseRiseDb = 9.4;
            }
            ed.setMcpHostForTest (mcp);
            ed.openMcpPanel (s.scene == Scene::McpProposals || s.scene == Scene::McpGuard ? ui::McpPanel::Page::Proposals
                             : s.scene == Scene::McpSetup   ? ui::McpPanel::Page::Setup
                                                            : ui::McpPanel::Page::Log);
            break;
        }
        case Scene::Tab0: case Scene::Tab1: case Scene::Tab2: case Scene::Tab3: case Scene::Tab4: case Scene::Tab5:
            loadDoc (presetDoc ("pad"));
            ed.showTab (static_cast<int> (s.scene) - static_cast<int> (Scene::Tab0));
            ed.refreshNow();
            if (s.scene == Scene::Tab5)
                ed.canvasView().fitAll();
            break;
        case Scene::CanvasSelected:
            loadDoc (presetDoc ("pad"));
            ed.showTab (static_cast<int> (Scene::Tab5) - static_cast<int> (Scene::Tab0));
            ed.refreshNow();
            ed.canvasView().fitAll();
            ed.canvasView().selectNode (sqn::CanvasKind::Slot, session.document().slots[1].id);
            break;
        case Scene::CanvasMacro:
            loadDoc (presetDoc ("pad"));
            ed.showTab (static_cast<int> (Scene::Tab5) - static_cast<int> (Scene::Tab0));
            ed.refreshNow();
            ed.canvasView().fitAll();
            ed.canvasView().selectNode (sqn::CanvasKind::Macro, 1);
            ed.canvasView().openControls (sqn::CanvasKind::Macro, 1);
            break;
        case Scene::CanvasSlot:
        case Scene::CanvasPad:
        case Scene::CanvasOutput:
        {
            using K = sqn::CanvasKind;
            loadDoc (presetDoc ("pad"));
            const auto kind = s.scene == Scene::CanvasSlot ? K::Slot : s.scene == Scene::CanvasPad ? K::Xy : K::Output;
            const uint32_t id = kind == K::Slot ? session.document().slots[3].id : 1;
            ed.showTab (static_cast<int> (Scene::Tab5) - static_cast<int> (Scene::Tab0));
            ed.refreshNow();
            ed.canvasView().fitAll();
            ed.canvasView().selectNode (kind, id);
            ed.canvasView().openControls (kind, id);
            break;
        }
        case Scene::CanvasEffect:
        {
            loadDoc (presetDoc ("pad"));
            const auto mix = static_cast<int> (sqn::effectOf (sqn::Setting::ReverbMix));
            session.execute (sqn::BindEffectMacro { mix, 0, 0.0f, 0.6f });
            ed.showTab (static_cast<int> (Scene::Tab5) - static_cast<int> (Scene::Tab0));
            ed.refreshNow();
            ed.canvasView().fitAll();
            ed.canvasView().openControls (sqn::CanvasKind::Effect, sqn::effectNodeOf (sqn::Setting::ReverbMix));
            break;
        }
        case Scene::Curves:
            loadDoc (curvesDoc());
            break;
        case Scene::CurvesList:
            loadDoc (curvesDoc());
            ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
            target = &ed.slotList();
            break;
        case Scene::Legend:
            loadDoc (legendDoc());
            ed.slotList().setLegendDefault (true);
            ed.refreshNow();
            ed.slotList().setSize (ed.slotList().getWidth(), ed.slotList().preferredHeight());
            target = &ed.slotList();
            break;
        case Scene::LegendView:
            loadDoc (legendDoc());
            ed.slotList().setLegendDefault (true);
            break;
        case Scene::Idle:
            loadDoc (envelopeDoc());
            break;
        case Scene::Held:
        case Scene::Ended:
        {
            loadDoc (envelopeDoc());
            ed.addToDesktop (0);
            ed.setVisible (true);
            pump (50);  // the compiled patch reaches the audio side
            const double t0 = 1000.0;
            clockAll (t0);
            tickAll();
            midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
            blocks (160);  // 0.85 s: the line has run 1.7 beats
            clockAll (t0 + 200.0);  // the preview has faded (150 ms) to its dimmed level
            tickAll();
            if (s.scene == Scene::Ended)
            {
                midi.addEvent (juce::MidiMessage::noteOff (1, 57), 0);
                blocks (60);  // 0.32 s: the envelope reaches 0 after 0.2 s, the voice ends
                tickAll();
                // the picture is only worth something with the finished line and its End mark in it
                if (ed.slotList().rowCount() == 0 || ! ed.slotList().row (0)->curveView().traceEnded())
                    return r;
            }
            if (std::getenv ("SQN_GALLERY_DEBUG") != nullptr)
                for (int i = 0; i < ed.slotList().rowCount(); ++i)
                    std::printf ("  row %d: trace %d dim %.2f showing %d\n", i, ed.slotList().row (i)->curveView().traceSize(), ed.slotList().row (i)->curveView().previewDim(), (int) ed.slotList().row (i)->curveView().isShowing());
            break;
        }
        case Scene::Picker:
        case Scene::SimplePicker:
            break;
        case Scene::Simple:
            loadDoc (presetDoc ("pad"));
            break;
        case Scene::SimpleApp:
        case Scene::SimpleRich:
            loadDoc (presetDoc ("pad"));
            if (s.scene == Scene::SimpleRich)
                makeRich (session);
            if (s.scene == Scene::SimpleApp && (ed.appBar() == nullptr || ed.appKeyboard() == nullptr))
                return r;
            break;
        case Scene::SimpleError:
        {
            auto d = presetDoc ("pad");
            if (d.slots.size() > 1)
                d.slots[1].formula = "0.5 * sin(tau * ph";
            loadDoc (d);
            break;
        }
        case Scene::SimplePlaying:
        {
            loadDoc (presetDoc ("pad"));
            auto* view = ed.simpleView();
            if (view == nullptr || view->envelopeCurve() == nullptr)
                return r;
            auto& curve = *view->envelopeCurve();
            ed.addToDesktop (0);
            ed.setVisible (true);
            pump (50);
            curve.setClockForTests (1000.0);
            curve.tickLive();
            midi.addEvent (juce::MidiMessage::noteOn (1, 57, 0.8f), 0);
            for (int i = 0; i < 260; ++i)
            {
                buf.clear();
                proc.processBlock (buf, midi);
                midi.clear();
                if (i % 3 == 0)
                    curve.tickLive();
            }
            curve.setClockForTests (1200.0);
            curve.tickLive();
            if (curve.traceSize() == 0)
                return r;
            break;
        }
        case Scene::Completion:
        {
            loadDoc (presetDoc ("pad"));
            ed.showTab (0);
            if (ed.slotList().rowCount() == 0)
                return r;
            auto& field = ed.slotList().row (0)->formulaField();
            field.setText ("", false);
            for (const char c : { 's', 'i' })
                field.keyPressed (juce::KeyPress (c, juce::ModifierKeys(), static_cast<juce::juce_wchar> (c)));
            pump (60);  // the text change arrives one message later; the formula itself is not taken over yet (400 ms)
            if (! ed.formulaAssist().popupVisible())
                return r;
            break;
        }
        case Scene::App:
            loadDoc (presetDoc ("pad"));
            ed.showTab (0);
            if (ed.appBar() == nullptr || ed.appKeyboard() == nullptr)
                return r;
            break;
        case Scene::Dice:
        case Scene::DiceKnobs:
        case Scene::SimpleDice:
        {
            // One kick with a fixed seed, through the real safety net; then a lock as the person would set it.
            auto& dice = proc.dice();
            dice.setType (sqn::DiceType::Kick);
            dice.enterSeed ("7K3M-9QXD");
            dice.roll (sqn::DiceMode::New);
            for (int i = 0; i < 2000 && dice.rolling(); ++i)
            {
                pump (10);
                dice.poll();
            }
            const auto& d = session.document();
            if (dice.rolling() || ! d.dice.present || d.slots.empty())
                return r;
            const auto amp = std::find_if (d.slots.begin(), d.slots.end(), [] (const sqn::SlotDoc& x) { return x.role == sqn::Role::Amp; });
            if (amp == d.slots.end())
                return r;
            // a throw that took long leaves its progress line up for a moment: not in the picture
            pumpUntil ([&ed] { return ed.diceProgressText().isEmpty(); }, 10000);
            dice.setSlotsLocked ({ amp->id }, true);
            if (s.scene == Scene::DiceKnobs)
            {
                const auto set = sqn::effectiveDiceLocks (session.document());
                for (int k = 0; k < sqn::kNumKnobs; ++k)  // the first knob the locked slot does not hold already
                    if (! set.knobs[static_cast<size_t> (k)] && ! (session.document().knobs[static_cast<size_t> (k)] == sqn::ParamDoc {}))
                    {
                        dice.setKnobLocked (k, true);
                        break;
                    }
            }
            ed.refreshNow();
            if (s.scene == Scene::Dice)
                ed.showTab (kTabDice);
            else if (s.scene == Scene::DiceKnobs)
                ed.showTab (1);
            ed.refreshNow();
            break;
        }
        case Scene::Library:
        case Scene::LibraryUpdate:
        case Scene::LibraryQuestion:
        {
            galleryBlockFile().deleteFile();
            if (s.scene != Scene::Library)
                writeGalleryBlock (1);
            loadDoc (libraryDoc());
            ed.showTab (0);
            ed.openLibrary();
            auto* lib = ed.libraryPanel();
            if (lib == nullptr)
                return r;
            if (s.scene == Scene::Library)
                break;
            lib->setTarget (session.document().slots[1].id);
            auto* insert = lib->useButton (lib->findRow ("puls"));
            if (insert == nullptr || ! insert->onClick)
                return r;
            insert->onClick();
            pump (30);  // the library closes itself
            ed.closeLibrary();
            writeGalleryBlock (2);
            ed.openLibrary();
            lib = ed.libraryPanel();
            if (lib == nullptr)
                return r;
            if (s.scene == Scene::LibraryQuestion)
            {
                lib->setTarget (session.document().slots[0].id);
                insert = lib->useButton (lib->findRow ("puls"));
                if (insert == nullptr || ! insert->onClick)
                    return r;
                insert->onClick();
                if (! lib->confirmShown())
                    return r;
                break;
            }
            ed.closeLibrary();
            ed.slotViewport().setViewPosition (0, ed.slotList().row (1)->getY());
            break;
        }
        case Scene::Presets:
        case Scene::PresetSaveAs:
        case Scene::PresetQuestion:
        case Scene::PresetAiEntry:
        case Scene::PresetAiFilter:
        case Scene::PresetAiSaveAs:
        case Scene::PresetSearch:
        {
            const auto folder = ui::UserSettings::folder().getChildFile (sqn::kPresetsFolderName);
            folder.createDirectory();
            auto own = presetDoc ("bass");
            own.name = "Mein Bass";
            folder.getChildFile ("Mein Bass.sqnpatch").replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (own).c_str()), false, false, "\n");
            folder.getChildFile ("kaputt.sqnpatch").replaceWithText ("{");
            const bool ai = s.scene == Scene::PresetAiEntry || s.scene == Scene::PresetAiFilter || s.scene == Scene::PresetAiSaveAs;
            for (const auto& [name, id, mood] : { std::tuple { "Nachtfahrt", "bass", "dark" }, std::tuple { "Glasfeld", "pad", "soft" } })
            {
                const auto file = folder.getChildFile (juce::String (name) + ".sqnpatch");
                file.deleteFile();  // the other pictures have no such preset
                if (! ai)
                    continue;
                auto made = presetDoc (id);
                made.name = name;
                made.meta.tags = { id, mood, sqn::kAiTag };
                made.meta.description = std::string ("A ") + mood + " " + id + " made for these pictures.";
                file.replaceWithText (juce::String::fromUTF8 (sqn::serializePatch (made).c_str()), false, false, "\n");
            }
            ui::UserSettings::folder().getChildFile (sqn::kFavouritesFileName).replaceWithText ("{\"version\": 1, \"favourites\": [\"user:Mein Bass.sqnpatch\"]}");
            loadDoc (presetDoc ("pad"));
            ed.showTab (0);
            ed.openPresets();
            auto* browser = ed.presetBrowser();
            if (browser == nullptr)
                return r;
            // Wait for the preset of this picture: "Mein Bass" may still be in the list from the picture before.
            const char* const loaded = ai ? "Nachtfahrt" : "Mein Bass";
            pumpUntil ([&] { return browser->findRow ("Mein Bass") >= 0 && browser->findRow (loaded) >= 0; }, 5000);
            if (browser->findRow ("Mein Bass") < 0 || browser->findRow (loaded) < 0)
                return r;
            browser->activate (browser->findRow (loaded));
            if (s.scene == Scene::PresetSearch)
                browser->searchField().setText ("bas", true);
            else if (s.scene == Scene::PresetAiFilter)
                browser->aiButton().onClick();
            else if (s.scene == Scene::PresetAiSaveAs)
                browser->saveAs();
            else if (s.scene == Scene::PresetSaveAs)
                browser->saveAs();
            else if (s.scene == Scene::PresetQuestion)
            {
                browser->saveAs();
                browser->sheet().nameField().setText ("Mein Bass", false);
                browser->sheet().answerButton (0).onClick();
                pumpUntil ([&] { return ! browser->sheet().isForm(); }, 5000);
                if (browser->sheet().isForm())
                    return r;
            }
            break;
        }
        case Scene::AliasKnobs:
            loadDoc (aliasDoc());
            ed.showTab (1);
            break;
        case Scene::AliasHover:
        {
            loadDoc (aliasDoc());
            ed.showTab (1);
            ed.addToDesktop (0);
            ed.setVisible (true);
            pump (60);
            ed.refreshNow();
            if (ed.slotList().rowCount() == 0)
                return r;
            auto& field = ed.slotList().row (0)->formulaField();
            const int at = field.getText().indexOf ("k1") + 1;
            const auto box = field.getTextBounds ({ at - 1, at + 1 });
            if (box.isEmpty())
                return r;
            field.hoverAt (at);
            ed.tooltipWindow().displayTip (field.localPointToGlobal (box.getRectangle (0).getBottomRight()), field.hoverTextAt (at));
            break;
        }
        case Scene::AliasCompletion:
        {
            loadDoc (aliasDoc());
            ed.showTab (1);
            if (ed.slotList().rowCount() == 0)
                return r;
            auto& field = ed.slotList().row (0)->formulaField();
            field.setText ("", false);
            for (const char c : { 'c', 'u', 't' })
                field.keyPressed (juce::KeyPress (c, juce::ModifierKeys(), static_cast<juce::juce_wchar> (c)));
            pump (60);
            if (! ed.formulaAssist().popupVisible())
                return r;
            break;
        }
        case Scene::JumpArrived:
            loadDoc (aliasDoc());
            ed.showTab (3);
            ed.refreshNow();
            if (! ed.goTo ({ sqn::TargetKind::Knob, 0 }))
                return r;
            break;
        case Scene::JumpMenu:
        {
            auto d = aliasDoc();
            d.fxMacroBindings.push_back ({ static_cast<int> (sqn::effectOf (sqn::Setting::ReverbMix)), 0, 0.0f, 1.0f });
            loadDoc (d);
            ed.showTab (0);
            ed.addToDesktop (0);
            ed.setVisible (true);
            pump (60);
            ed.refreshNow();
            auto* macro = ed.soundPanel().macro (0);
            const int before = ed.getNumChildComponents();
            auto menu = macro->buildContextMenu();
            menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (&ed).withTargetScreenArea (macro->getScreenBounds()).withStandardItemHeight (24), [] (int) {});
            if (ed.getNumChildComponents() <= before)
                return r;
            auto* window = ed.getChildComponent (ed.getNumChildComponents() - 1);
            window->keyPressed (juce::KeyPress (juce::KeyPress::downKey));   // the "Go to" entry
            window->keyPressed (juce::KeyPress (juce::KeyPress::rightKey));  // opens its lines
            break;
        }
        case Scene::TourExpert:
        case Scene::TourStep:
        {
            loadDoc (presetDoc ("bass"));
            ed.startTour (false);
            const int step = s.scene == Scene::TourExpert ? 2 : s.step;
            for (int i = 1; i < step; ++i)
                ed.tourCard()->nextButton().onClick();
            break;
        }
        case Scene::Help:
            ed.showTab (0);
            ed.showHelpPage ("reference/clamp.md");
            break;
        case Scene::Error:
        {
            auto d = presetDoc ("pad");
            if (d.slots.size() > 1)
                d.slots[1].formula = "0.5 * sin(tau * ph";
            loadDoc (d);
            break;
        }
    }
    if (s.scene != Scene::AliasHover && s.scene != Scene::JumpMenu)  // a tooltip goes away when the editor moves on
        ed.refreshNow();
    // For a still picture the editor must be idle: no pumping after the audio (the level meter decays with real time).
    const bool live = s.scene == Scene::Held || s.scene == Scene::Ended || s.scene == Scene::SimplePlaying;
    if (! live && s.scene != Scene::AliasHover && s.scene != Scene::JumpMenu)
        pump (60);
    if (s.scene != Scene::AliasHover && s.scene != Scene::JumpMenu)
        ed.refreshNow();
    // On a slow machine the typing pause (400 ms) can be over by now: the formula is taken over and shows its error.
    if ((s.scene == Scene::Completion && session.document().slots[0].formula == "si")
        || (s.scene == Scene::AliasCompletion && session.document().slots[0].formula == "cut"))
    {
        r.late = true;
        return r;
    }
    const float scale = static_cast<float> (s.zoom) / 100.0f * static_cast<float> (s.density);
    const auto bounds = target->getLocalBounds();
    juce::Image img (juce::Image::ARGB, juce::roundToInt (static_cast<float> (bounds.getWidth()) * scale), juce::roundToInt (static_cast<float> (bounds.getHeight()) * scale), true, juce::SoftwareImageType());
    {
        juce::Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (scale));
        g.setOrigin (-bounds.getPosition());
        target->paintEntireComponent (g, true);
    }
    r.image = img;
    r.ok = true;
    if (s.scene == Scene::JumpMenu)
        juce::PopupMenu::dismissAllActiveMenus();
    if (live || s.scene == Scene::AliasHover || s.scene == Scene::JumpMenu)
        ed.setVisible (false);
    return r;
}

// ---- groups, results
struct Group
{
    std::string id, title, what;
    std::vector<std::string> rows;
    std::vector<Spec> specs;
};
struct Item
{
    Spec spec;
    std::string id, status;  // status: same | changed | new
    std::string hash;
    long long differing = 0, total = 0;
    int maxDelta = 0;
    bool sizeDiffers = false, deterministic = true;
    int width = 0, height = 0;
};

juce::File gOut, gRoot, gRefDir;
juce::String gLang;
std::vector<Group> gGroups;
std::map<std::string, Item> gItems;  // by id, rendered once even when several groups use it
bool gFast = false, gInformational = false;
juce::String gOnly;
int gRenderErrors = 0;

Rendered renderInTime (const Spec& s)
{
    auto r = renderSpec (s);
    for (int tries = 1; r.late && tries < 5; ++tries)
        r = renderSpec (s);
    return r;
}

const Item* ensure (const Spec& s)
{
    const auto id = idOf (s);
    if (auto it = gItems.find (id); it != gItems.end())
        return &it->second;
    Item item;
    item.spec = s;
    item.id = id;
    auto first = renderInTime (s);
    if (! first.ok)
    {
        ++gRenderErrors;
        std::printf ("gallery: %s: the editor could not be created\n", id.c_str());
        item.status = "error";
        return &(gItems[id] = item);
    }
    if (! gFast)
    {
        auto second = renderInTime (s);
        item.deterministic = second.ok && sameBits (first.image, second.image);
        if (! item.deterministic)
        {
            std::printf ("gallery: %s: NOT deterministic (two renders differ)\n", id.c_str());
            writePng (second.image, gOut.getChildFile (gLang + "/new/" + juce::String (id) + ".second.png"));
        }
    }
    item.width = first.image.getWidth();
    item.height = first.image.getHeight();
    item.hash = hex (hashOf (first.image));
    writePng (first.image, gOut.getChildFile (gLang + "/new/" + juce::String (id) + ".png"));
    const auto refFile = gRefDir.getChildFile (gLang + "/" + juce::String (id) + ".png");
    gOut.getChildFile (gLang + "/ref/" + juce::String (id) + ".png").deleteFile();
    gOut.getChildFile (gLang + "/diff/" + juce::String (id) + ".png").deleteFile();
    if (! refFile.existsAsFile())
        item.status = "new";
    else
    {
        const auto ref = juce::ImageFileFormat::loadFrom (refFile);
        if (! ref.isValid())
            item.status = "changed";
        else
        {
            auto diff = compareImages (first.image, ref);
            item.differing = diff.differing;
            item.total = diff.total;
            item.maxDelta = diff.maxDelta;
            item.sizeDiffers = diff.sizeDiffers;
            item.status = diff.deviates ? "changed" : "same";
            if (diff.deviates)
            {
                const auto refCopy = gOut.getChildFile (gLang + "/ref/" + juce::String (id) + ".png");
                refCopy.getParentDirectory().createDirectory();
                refFile.copyFileTo (refCopy);
                if (diff.picture.isValid())
                    writePng (diff.picture, gOut.getChildFile (gLang + "/diff/" + juce::String (id) + ".png"));
            }
        }
    }
    return &(gItems[id] = item);
}


// Renders the group's pictures and counts them as checks: matching = pass, changed = fail. A group with a picture that has no accepted
// reference yet counts none (the rows it covers stay "not run" until the first judgement is accepted).
void runGroup (const std::string& id, const std::string& title, const std::string& what, const std::vector<std::string>& rows, std::vector<Spec> specs)
{
    Group g;
    g.id = id;
    g.title = title;
    g.what = what;
    g.rows = rows;
    const long long startChecks = gChecks, startFailures = gFailures;
    bool pending = false;
    std::set<std::string> seen;
    for (const auto& s : specs)
    {
        if (gLang == "en" && s.deOnly)
            continue;
        const auto sid = idOf (s);
        if (gOnly.isNotEmpty() && ! juce::String (sid).contains (gOnly))
            continue;
        if (! seen.insert (sid).second)
            continue;
        const auto* item = ensure (s);
        g.specs.push_back (s);
        GCHECK (item->status != "error" && item->deterministic);
        if (item->status == "new")
            pending = true;
        else if (item->status == "same")
            GCHECK (true);
        else
        {
            std::printf ("gallery: %s differs from its reference\n", sid.c_str());
            GCHECK (false);
        }
    }
    if (pending && gFailures == startFailures)
        gChecks = startChecks;
    if (! g.specs.empty())
        gGroups.push_back (g);
}

// ---- the matrix (documented in docs/PLAN-testautomatik.md, section 10). German is the full matrix, English only what carries text
// (deOnly marks the rest); every group that covers a protocol row has at least one picture in English.
Spec tab (int t, const std::string& theme, int glow, int w, int h, int zoom = 100, bool deOnly = false)
{
    return mk (static_cast<Scene> (static_cast<int> (Scene::Tab0) + t), theme, glow, w, h, zoom, 1, deOnly);
}

void runMatrix()
{
    // 1. the tabs in the three themes (glow full): all six in Neon Cyber, the three with most own styling in the other two
    SQN_COVERS_END ();
    {
        std::vector<Spec> v;
        for (int t = 0; t <= 5; ++t)
            v.push_back (tab (t, "neon-cyber", 2, 960, 600, 100, t != 0 && t != 4 && t != 5));
        for (auto* th : { "industrial", "oszilloskop" })
            for (int t : { 0, 4, 5 })
                v.push_back (tab (t, th, 2, 960, 600, 100, true));
        runGroup ("tabs", "Die Reiter in den drei Themes", "Klang, Regler, Morph, Funktionen, Effekte und Canvas in Neon Cyber, dazu Klang, Effekte und Canvas in Industrial und Oszilloskop. 960×600, 100 %, Leuchten Voll. Die Hauptansichten: Layout und Farben.", {}, v);
    }

    // 2. canvas in the three themes (8.13)
    SQN_COVERS ("P2-8.13");
    runGroup ("canvas-themes", "Patch-Canvas in den drei Themes", "Zeile 8.13: Knoten, Kabel, Raster und Beschriftung im Theme; Industrial gelb mit Streifen. 960×600, 100 %.",
              { "P2-8.13" }, { tab (5, "neon-cyber", 2, 960, 600), tab (5, "industrial", 2, 960, 600), tab (5, "oszilloskop", 2, 960, 600, 100, true) });
    runGroup ("canvas-selected", "Patch-Canvas mit gewähltem Knoten", "Zeile 8.13: derselbe Canvas, der zweite Slot-Knoten ist gewählt: in Industrial Streifen unter dem Knoten. 960×600, 100 %.",
              { "P2-8.13" }, { mk (Scene::CanvasSelected, "industrial", 2, 960, 600), mk (Scene::CanvasSelected, "neon-cyber", 2, 960, 600, 100, 1, true),
                mk (Scene::CanvasMacro, "neon-cyber", 2, 960, 600, 100, 1, true), mk (Scene::CanvasMacro, "industrial", 2, 960, 600),
                mk (Scene::CanvasEffect, "neon-cyber", 2, 960, 600, 100, 1, true), mk (Scene::CanvasEffect, "industrial", 2, 800, 500),
                mk (Scene::CanvasSlot, "neon-cyber", 2, 960, 600, 100, 1, true), mk (Scene::CanvasSlot, "industrial", 2, 800, 500), mk (Scene::CanvasPad, "neon-cyber", 2, 960, 600, 100, 1, true),
                mk (Scene::CanvasOutput, "neon-cyber", 2, 960, 600, 100, 1, true) });

    // 3. window sizes
    SQN_COVERS_END ();
    runGroup ("sizes", "Fenstergrößen 800×500 und 1400×900", "Klang, Effekte und Canvas bei 800×500 (Kopfzeile kompakt), Klang und Canvas bei 1400×900. Neon Cyber, Leuchten Voll, 100 %. 960×600 steht im Abschnitt „Die Reiter“.", {},
              { tab (0, "neon-cyber", 2, 800, 500), tab (4, "neon-cyber", 2, 800, 500, 100, true), tab (5, "neon-cyber", 2, 800, 500, 100, true),
                tab (0, "neon-cyber", 2, 1400, 900, 100, true), tab (5, "neon-cyber", 2, 1400, 900, 100, true) });

    // 4. all views at 800×500 and 200 % (9.14)
    SQN_COVERS ("P2-9.14");
    {
        std::vector<Spec> v;
        for (int t = 0; t <= 5; ++t)
            v.push_back (tab (t, "neon-cyber", 2, 800, 500, 200, t != 0 && t != 4));
        for (auto sc : { Scene::Help, Scene::Completion, Scene::Picker, Scene::App })
            v.push_back (mk (sc, "neon-cyber", 2, 800, 500, 200, 1, sc == Scene::Help || sc == Scene::Completion));
        runGroup ("small-200", "Alle Ansichten bei 800×500 und 200 %", "Zeile 9.14: das kleinste Fenster bei dem größten Zoom: die sechs Reiter, Hilfe, Vervollständigung, Vorlagenwahl (neue Instanz) und die App mit Leiste und Klaviatur. Scharf und lesbar? Nichts abgeschnitten? Jedes Bild ist 1600×1000 Pixel.", { "P2-9.14" }, v);
    }
    SQN_COVERS_END ();
    runGroup ("zoom-steps", "Zoom 150 %", "Klang und Canvas bei 800×500 und 150 % (100 % steht im Abschnitt „Fenstergrößen“, 200 % im Abschnitt davor).", {},
              { tab (0, "neon-cyber", 2, 800, 500, 150, true), tab (5, "neon-cyber", 2, 800, 500, 150, true) });

    // 5. three themes at 150 % with the glow settings (9.15)
    SQN_COVERS ("P2-9.15");
    runGroup ("zoom150-glow", "Drei Themes bei 150 %, Leuchten Schwach und Voll", "Zeile 9.15: Leuchten ohne Randartefakte (Kanten, Abschnitte, Streifen am Rand der Leuchtbilder). Industrial hat kein Leuchten (ein Bild). Leuchten Aus hat keine Leuchtbilder und steht bei 100 % im Abschnitt „Gehaltene Note“.",
              { "P2-9.15" }, { tab (0, "neon-cyber", 2, 960, 600, 150), tab (0, "neon-cyber", 1, 960, 600, 150, true), tab (0, "industrial", 2, 960, 600, 150, true),
                               tab (0, "oszilloskop", 2, 960, 600, 150, true), tab (0, "oszilloskop", 1, 960, 600, 150, true) });

    // 6. a held note, three themes, glow off and full (10.7, 10.19)
    SQN_COVERS ("P2-10.7", "P2-10.19");
    {
        std::vector<Spec> v;
        for (auto* t : kThemes)
            for (int glow : { 2, 0 })
                v.push_back (mk (Scene::Held, t, glow, 960, 600, 100, 1, std::string (t) != "neon-cyber" || glow == 0));
        runGroup ("held-note", "Gehaltene Note: Live-Linie, Marke, Ende-Text", "Zeilen 10.7 und 10.19: eine Note ist gehalten, die Live-Linie läuft (1,7 Beats), die berechnete Kurve ist abgedunkelt. Lesbar, aus Theme-Farben; ohne Leuchten keine Halos.",
                 { "P2-10.7", "P2-10.19" }, v);
    }
    // 6b. the same curve after the release: the finished line and the End mark (10.19, "Ende-Text")
    SQN_COVERS ("P2-10.19");
    {
        std::vector<Spec> v;
        for (auto* t : kThemes)
            for (int glow : { 2, 0 })
                v.push_back (mk (Scene::Ended, t, glow, 960, 600, 100, 1, std::string (t) != "neon-cyber" || glow == 0));
        runGroup ("ended-note", "Nach dem Loslassen: fertige Linie und Ende-Marke", "Zeile 10.19: die Note ist losgelassen, die Stimme ist zu Ende. Die fertige Linie ist abgedunkelt zu sehen, an ihrem Ende steht die Marke mit dem Wort „Ende“. Lesbar, aus Theme-Farben; ohne Leuchten keine Halos.",
                 { "P2-10.19" }, v);
    }
    SQN_COVERS_END ();
    runGroup ("envelope", "Hüllkurve ohne Note", "Zum Vergleich mit „Gehaltene Note“: dieselbe Kurve in Ruhe, voll sichtbar.", {},
              { mk (Scene::Idle, "neon-cyber", 2, 960, 600, 100, 1, true), mk (Scene::Idle, "industrial", 2, 960, 600, 100, 1, true), mk (Scene::Idle, "oszilloskop", 2, 960, 600, 100, 1, true) });

    // 7. curves: the bigger curve in every role, the legend
    runGroup ("curves", "Kurven in allen acht Rollen (die größere Kurve)", "Eine Zeile je Rolle, Formelfeld kürzer, Kurve halbe Zeilenbreite und 120 Punkte hoch. Die ganze Liste in voller Höhe (Neon Cyber, Industrial) und das Fenster bei 800×500 und 960×600.", {},
              { mk (Scene::CurvesList, "neon-cyber", 2, 960, 600), mk (Scene::CurvesList, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::Curves, "neon-cyber", 2, 800, 500, 100, 1, true), mk (Scene::Curves, "neon-cyber", 2, 960, 600, 100, 1, true) });
    runGroup ("legend", "Legenden aller Rollen", "Die Legende unter jeder Formel (Text je Rolle): die Liste in voller Höhe (Neon Cyber) und das Fenster mit Legenden in den anderen Themes.", {},
              { mk (Scene::Legend, "neon-cyber", 2, 960, 600, 100, 1, true), mk (Scene::LegendView, "neon-cyber", 2, 960, 600), mk (Scene::LegendView, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::LegendView, "oszilloskop", 2, 960, 600, 100, 1, true) });

    // 8. overlays and states
    runGroup ("overlays", "Startauswahl, Hilfe und Fehlermeldung", "Die Auswahl beim ersten Öffnen, eine Hilfeseite im Fenster, ein Tippfehler in einer Formel (Meldung mit ID und Hilfeknopf).", {},
              { mk (Scene::Picker, "neon-cyber", 2, 960, 600), mk (Scene::Picker, "industrial", 2, 960, 600, 100, 1, true), mk (Scene::Picker, "neon-cyber", 2, 800, 500, 100, 1, true),
                mk (Scene::Help, "neon-cyber", 2, 960, 600), mk (Scene::Error, "neon-cyber", 2, 960, 600) });

    // 8a. the short tour (Phase 5, package 10)
    SQN_COVERS_END ();
    {
        std::vector<Spec> v;
        for (const auto size : { std::pair<int, int> { 960, 600 }, std::pair<int, int> { 800, 500 } })
            for (int step = 1; step <= 4; ++step)
            {
                v.push_back (mk (Scene::TourStep, "neon-cyber", 2, size.first, size.second));
                v.back().step = step;
            }
        v.push_back (mk (Scene::TourStep, "industrial", 2, 960, 600, 100, 1, true));
        v.back().step = 2;
        v.push_back (mk (Scene::TourExpert, "neon-cyber", 2, 960, 600));
        runGroup ("tour", "Kurze Führung", "Die vier Schritte beim ersten Start über der Einfach-Ansicht, in zwei Größen, dazu Industrial und die Experten-Ansicht. Aussehen und Wortlaut zur Abnahme.", {}, v);
    }

    // 8b. the library (Phase 3, package 4)
    SQN_COVERS_END ();
    runGroup ("library", "Bibliothek: Bausteine und ganze Klänge", "Die Liste über der Slot-Spalte: Kategorien, „Anhören“, „Einsetzen“ und „Laden“, ausgegraut mit Grund. Dazu der Hinweis auf eine neue Version im Slot und die Frage beim Einsetzen. Aussehen zur Abnahme.", {},
              { mk (Scene::Library, "neon-cyber", 2, 960, 600), mk (Scene::Library, "neon-cyber", 2, 800, 500), mk (Scene::Library, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::Library, "oszilloskop", 2, 960, 600, 100, 1, true), mk (Scene::LibraryUpdate, "neon-cyber", 2, 960, 600), mk (Scene::LibraryQuestion, "neon-cyber", 2, 960, 600, 100, 1, true) });
    galleryBlockFile().deleteFile();

    // 8c. the dice (Phase 3, package 8)
    SQN_COVERS_END ();
    runGroup ("dice", "Würfel", "Tab „Würfel“ nach einem Wurf (Amp-Slot gesperrt), die Schlösser am Regler und die zwei Zeilen der Einfach-Ansicht. Mit dem Herz „Merken“. Aussehen zur Abnahme.", {},
              { mk (Scene::Dice, "neon-cyber", 2, 960, 600), mk (Scene::Dice, "neon-cyber", 2, 800, 500), mk (Scene::Dice, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::Dice, "oszilloskop", 2, 960, 600, 100, 1, true), mk (Scene::DiceKnobs, "neon-cyber", 2, 960, 600, 100, 1, true),
                mk (Scene::SimpleDice, "neon-cyber", 2, 960, 600), mk (Scene::SimpleDice, "neon-cyber", 2, 800, 500), mk (Scene::SimpleDice, "industrial", 2, 800, 500, 100, 1, true) });

    // AI access (SPEC-mcp section 7)
    SQN_COVERS_END ();
    runGroup ("mcp", "KI-Zugriff", "Vorschläge (zwei wartende, ein verfallener), die Seite „Verbindung“ mit verborgenem Token und Warnung zum Anschluss, das Protokoll. Alles erfunden, kein Server läuft. Aussehen zur Abnahme.", {},
              { mk (Scene::McpProposals, "neon-cyber", 2, 960, 600), mk (Scene::McpProposals, "neon-cyber", 2, 800, 500), mk (Scene::McpProposals, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::McpProposals, "oszilloskop", 2, 960, 600, 100, 1, true), mk (Scene::McpSetup, "neon-cyber", 2, 960, 600), mk (Scene::McpSetup, "neon-cyber", 2, 800, 500),
                mk (Scene::McpSetup, "industrial", 2, 960, 600, 100, 1, true), mk (Scene::McpLog, "neon-cyber", 2, 960, 600), mk (Scene::McpLog, "neon-cyber", 2, 800, 500, 100, 1, true), mk (Scene::McpGuard, "neon-cyber", 2, 960, 600), mk (Scene::McpGuard, "neon-cyber", 2, 800, 500),
                mk (Scene::McpGuard, "industrial", 2, 960, 600, 100, 1, true) });
    SQN_COVERS_END ();
    runGroup ("jumps", "Zwischen Zusammengehörigem springen", "„Gehe zu“ am Macro nennt Slot, Regler und Effekt; am Ziel steht für etwa eine Sekunde ein Rahmen. Vorschlag, Aussehen zur Abnahme.", {},
              { mk (Scene::JumpMenu, "neon-cyber", 2, 960, 600), mk (Scene::JumpMenu, "industrial", 2, 800, 500, 100, 1, true),
                mk (Scene::JumpArrived, "neon-cyber", 2, 960, 600), mk (Scene::JumpArrived, "oszilloskop", 2, 800, 500, 100, 1, true) });

    SQN_COVERS_END ();
    runGroup ("aliases", "Umbenannte Regler und Macros", "Am Regler steht hinter dem Namen die ID, „Cutoff (k1)“. Die Maus auf k1 in der Formel zeigt Name und Wert und hebt den Regler hervor. Die Vervollständigung findet den Namen. Vorschlag, Aussehen zur Abnahme.", {},
              { mk (Scene::AliasKnobs, "neon-cyber", 2, 960, 600), mk (Scene::AliasKnobs, "neon-cyber", 2, 800, 500), mk (Scene::AliasKnobs, "industrial", 2, 800, 500, 100, 1, true),
                mk (Scene::AliasKnobs, "oszilloskop", 2, 800, 500, 100, 1, true), mk (Scene::AliasHover, "neon-cyber", 2, 960, 600), mk (Scene::AliasHover, "industrial", 2, 800, 500, 100, 1, true),
                mk (Scene::AliasCompletion, "neon-cyber", 2, 960, 600), mk (Scene::AliasCompletion, "neon-cyber", 2, 800, 500, 100, 1, true) });

    // 8c. the preset browser (Phase 3, package 9)
    SQN_COVERS_END ();
    runGroup ("presets", "Preset-Liste und ihre Dialoge", "Der Name oben öffnet die Liste: Suche, Filter, eigene Presets mit Raute, Favoriten mit Herz, unten „Nicht lesbar“. Dazu „Speichern unter“ und die Frage vor dem Überschreiben. Aussehen zur Abnahme.", {},
              { mk (Scene::Presets, "neon-cyber", 2, 960, 600), mk (Scene::Presets, "neon-cyber", 2, 800, 500), mk (Scene::Presets, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::Presets, "oszilloskop", 2, 800, 500, 100, 1, true), mk (Scene::PresetSaveAs, "neon-cyber", 2, 800, 500), mk (Scene::PresetQuestion, "neon-cyber", 2, 960, 600, 100, 1, true),
                mk (Scene::PresetSearch, "neon-cyber", 2, 960, 600), mk (Scene::PresetSearch, "neon-cyber", 2, 800, 500), mk (Scene::PresetSearch, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::PresetSearch, "oszilloskop", 2, 960, 600, 100, 1, true) });
    runGroup ("presets-ki", "Presets von der KI", "Zwei Presets mit der Marke „von KI“: ein Eintrag geladen (Marke in den Details, Knopf aus), derselbe mit dem Filter an, und „Speichern unter“, wo sich die Marke abnehmen lässt. Aussehen zur Abnahme.", {},
              { mk (Scene::PresetAiEntry, "neon-cyber", 2, 960, 600), mk (Scene::PresetAiEntry, "neon-cyber", 2, 800, 500), mk (Scene::PresetAiEntry, "industrial", 2, 960, 600, 100, 1, true),
                mk (Scene::PresetAiEntry, "oszilloskop", 2, 800, 500, 100, 1, true), mk (Scene::PresetAiFilter, "neon-cyber", 2, 960, 600), mk (Scene::PresetAiFilter, "neon-cyber", 2, 800, 500),
                mk (Scene::PresetAiFilter, "industrial", 2, 960, 600, 100, 1, true), mk (Scene::PresetAiFilter, "oszilloskop", 2, 800, 500, 100, 1, true),
                mk (Scene::PresetAiSaveAs, "neon-cyber", 2, 960, 600), mk (Scene::PresetAiSaveAs, "neon-cyber", 2, 800, 500) });
    ui::UserSettings::folder().getChildFile (sqn::kPresetsFolderName).deleteRecursively();
    ui::UserSettings::folder().getChildFile (sqn::kFavouritesFileName).deleteFile();

    // 10. the simple view
    SQN_COVERS_END ();
    {
        std::vector<Spec> v;
        for (auto* t : kThemes)
        {
            v.push_back (mk (Scene::Simple, t, 2, 960, 600, 100, 1, std::string (t) != "neon-cyber"));
            v.push_back (mk (Scene::Simple, t, 2, 800, 500, 100, 1, true));
            v.push_back (mk (Scene::Simple, t, 2, 1400, 900, 100, 1, true));
        }
        runGroup ("simple", "Einfach-Ansicht: die drei Themes in drei Größen", "Pad-Preset. Kein Macro ist verbunden: alle acht sind abgeblendet, die Zeile sagt warum.", {}, v);
        runGroup ("simple-states", "Einfach-Ansicht: Macros, Note, Fehler, App, Startauswahl", "Ein erfundener Patch mit verbundenen Macros und XY-Pad, eine gehaltene Note, ein Fehler, die App mit Klaviatur und die Vorlagen-Auswahl.", {},
                  { mk (Scene::SimpleRich, "neon-cyber", 2, 960, 600), mk (Scene::SimpleRich, "neon-cyber", 2, 800, 500, 100, 1, true),
                    mk (Scene::SimplePlaying, "neon-cyber", 2, 960, 600, 100, 1, true), mk (Scene::SimpleError, "neon-cyber", 2, 960, 600),
                    mk (Scene::SimpleApp, "neon-cyber", 2, 960, 600), mk (Scene::SimpleApp, "neon-cyber", 2, 800, 500, 100, 1, true),
                    mk (Scene::SimplePicker, "neon-cyber", 2, 960, 600, 100, 1, true) });
    }
    SQN_COVERS_END ();

    // 9. a Retina display (two pixels per point)
    runGroup ("retina", "Retina-Anzeige (2 Pixel je Punkt)", "Klang, 960×600 in 1920×1200 Pixeln: scharfe Linien und Schrift, Leuchtbilder in der richtigen Dichte.", {},
              { mk (Scene::Tab0, "neon-cyber", 2, 960, 600, 100, 2, true) });
    SQN_COVERS_END ();
}

// ---- JSON and page
juce::var resultJson()
{
    juce::Array<juce::var> groups;
    for (auto& g : gGroups)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", juce::String (g.id));
        o->setProperty ("title", juce::String::fromUTF8 (g.title.c_str()));
        o->setProperty ("what", juce::String::fromUTF8 (g.what.c_str()));
        juce::Array<juce::var> rows, items;
        for (auto& r : g.rows)
            rows.add (juce::String (r));
        for (auto& s : g.specs)
        {
            const auto& it = gItems[idOf (s)];
            auto* i = new juce::DynamicObject();
            i->setProperty ("id", juce::String (it.id));
            i->setProperty ("status", juce::String (it.status));
            i->setProperty ("hash", juce::String (it.hash));
            i->setProperty ("w", it.width);
            i->setProperty ("h", it.height);
            i->setProperty ("differing", static_cast<juce::int64> (it.differing));
            i->setProperty ("total", static_cast<juce::int64> (it.total));
            i->setProperty ("maxDelta", it.maxDelta);
            i->setProperty ("sizeDiffers", it.sizeDiffers);
            i->setProperty ("deterministic", it.deterministic);
            i->setProperty ("theme", juce::String (themeShort (s.theme)));
            i->setProperty ("glow", s.theme == "industrial" ? -1 : s.glow);
            i->setProperty ("size", juce::String (s.w) + juce::String::fromUTF8 ("\xc3\x97") + juce::String (s.h));
            i->setProperty ("zoom", s.zoom);
            items.add (juce::var (i));
        }
        o->setProperty ("rows", rows);
        o->setProperty ("items", items);
        groups.add (juce::var (o));
    }
    auto* top = new juce::DynamicObject();
    top->setProperty ("lang", gLang);
    top->setProperty ("groups", groups);
    return juce::var (top);
}

// The page: the template with the result files of all languages found in the output folder.
void writePage()
{
    juce::Array<juce::var> langs;
    for (const auto& dir : gOut.findChildFiles (juce::File::findDirectories, false))
    {
        const auto f = dir.getChildFile ("result.json");
        if (f.existsAsFile())
            langs.add (juce::JSON::parse (f));
    }
    juce::Array<juce::var> orphans;
    for (const auto& dir : gRefDir.findChildFiles (juce::File::findDirectories, false))
        for (const auto& png : dir.findChildFiles (juce::File::findFiles, false, "*.png"))
        {
            bool used = false;
            for (auto& l : langs)
                if (l["lang"].toString() == dir.getFileName())
                    for (auto& g : *l["groups"].getArray())
                        for (auto& i : *g["items"].getArray())
                            used = used || i["id"].toString() == png.getFileNameWithoutExtension();
            if (! used && gOnly.isEmpty())
                orphans.add (dir.getFileName() + "/" + png.getFileNameWithoutExtension());
        }
    auto* top = new juce::DynamicObject();
    top->setProperty ("languages", langs);
    top->setProperty ("orphans", orphans);
    top->setProperty ("platform", juce::String (gInformational ? "informational" : "macos-arm64"));
    top->setProperty ("tolerance", juce::String::fromUTF8 ("Pixel: gr\xc3\xb6\xc3\x9f""te Kanalabweichung > ") + juce::String (kPixelTolerance) + " von 255. Ein Bild weicht ab, wenn mehr als " + juce::String (kMaxFraction * 100.0, 2) + " % der Pixel abweichen (mindestens " + juce::String (kMinPixels) + " Pixel)");
    auto tmpl = gRoot.getChildFile ("tools/gallery/page.html.in").loadFileAsString();
    if (tmpl.isEmpty())
    {
        std::printf ("gallery: tools/gallery/page.html.in not found\n");
        return;
    }
    auto json = juce::JSON::toString (juce::var (top), true).replace ("</", "<\\/");
    gOut.getChildFile ("index.html").replaceWithText (tmpl.replace ("/*DATA*/null", json), false, false, "\n");
}
}  // namespace

int galleryMain (const juce::File& root, const juce::File& out)
{
    gRoot = root;
    gOut = out;
    gLang = ui::lang() == sqn::Lang::De ? "de" : "en";
#if JUCE_MAC && defined(__aarch64__)
    gRefDir = root.getChildFile ("tests/golden/macos-arm64");
#else
    gRefDir = root.getChildFile ("tests/golden/macos-arm64");  // other platforms: pictures are rendered and shown, never compared as a gate
    gInformational = true;
#endif
    gFast = std::getenv ("SQN_GALLERY_FAST") != nullptr;
    if (const char* only = std::getenv ("SQN_GALLERY_ONLY"))
        gOnly = only;
    std::printf ("gallery: language %s, references in %s%s\n", gLang.toRawUTF8(), gRefDir.getFullPathName().toRawUTF8(), gInformational ? " (informational: not the reference platform)" : "");
    gOut.getChildFile (gLang).deleteRecursively();
    gOut.getChildFile (gLang).createDirectory();
    runMatrix();
    sqn::rowcover::end();
    gOut.getChildFile (gLang + "/result.json").replaceWithText (juce::JSON::toString (resultJson(), false), false, false, "\n");
    writePage();
    int same = 0, changed = 0, fresh = 0, bad = 0;
    for (auto& [id, it] : gItems)
    {
        same += it.status == "same";
        changed += it.status == "changed";
        fresh += it.status == "new";
        bad += ! it.deterministic || it.status == "error";
    }
    long long bytes = 0;
    for (const auto& f : gOut.getChildFile (gLang + "/new").findChildFiles (juce::File::findFiles, false, "*.png"))
        bytes += f.getSize();
    std::printf ("gallery: %d pictures (%.1f MB as PNG): %d same, %d changed, %d new (first judgement pending), %d not reproducible\n",
                 static_cast<int> (gItems.size()), static_cast<double> (bytes) / 1.0e6, same, changed, fresh, bad);
    std::printf ("gallery: page %s\n", gOut.getChildFile ("index.html").getFullPathName().toRawUTF8());
    return bad == 0 ? 0 : 1;
}
