// Host test: loads the BUILT plug-in bundles (VST3 and AU) through JUCE's plug-in hosting, like a DAW does, and checks
// what a human would otherwise check by ear and eye in Live (docs/TESTPROTOKOLL-phase1.md, steps 1.x, 2.x, 5.x, 6.x, 7.x, 8.x, 9.5).
//   sqn_host_tests <repo root> [bundle ...]     (bundles: "Sine Qua Non.vst3", "Sine Qua Non.component")
// The AU needs to be registered with the system. If it cannot be instantiated, the AU part is SKIPPED (and says so);
// the VST3 part never skips.
#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>

#include "sqn/session.h"
#include "sqn/document.h"
#include "sqn/host_params.h"
#include "sqn/patch_file.h"
#include "sqn/ui_logic.h"

#if JUCE_MAC
 #include <CoreFoundation/CoreFoundation.h>
 #include <dlfcn.h>
 #include <mach-o/dyld.h>
 #include <AudioToolbox/AudioToolbox.h>
#endif

namespace
{
int failures = 0, checks = 0;
}
#define SQN_ROWCOVER_NAME "sqn_host_tests"
#define SQN_ROWCOVER_COUNTERS checks, failures
#include "row_cover.h"
namespace
{
#define CHECK(c) do { ++checks; if (! (c)) { ++failures; std::printf ("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECKM(c, ...) do { ++checks; if (! (c)) { ++failures; std::printf ("  FAIL %s:%d  %s   ", __FILE__, __LINE__, #c); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

void pump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// ---------------------------------------------------------------- state wrapping (what a host stores around the plug-in's own bytes)
// The plug-in's state is the patch file. JUCE's hosting layer wraps it per format (VST3: XML + base64 + JUCE trailer; AU: a
// property list), so to hand arbitrary bytes to the plug-in, as a loaded Live set would, we swap the payload in a real wrapper.
const char* const kJucePrivate = "JUCEPrivateData";

size_t vst3TrailerSize (const juce::MemoryBlock& b)
{
    const size_t magic = std::strlen (kJucePrivate);
    if (b.getSize() < magic + 16 || std::memcmp (static_cast<const char*> (b.getData()) + b.getSize() - magic, kJucePrivate, magic) != 0)
        return 0;
    juce::uint64 n = 0;
    std::memcpy (&n, static_cast<const char*> (b.getData()) + b.getSize() - magic - 8, 8);
    return static_cast<size_t> (n) + magic + 16;
}

juce::MemoryBlock vst3Component (const juce::MemoryBlock& w)
{
    juce::MemoryBlock b;
    if (auto xml = juce::AudioProcessor::getXmlFromBinary (w.getData(), (int) w.getSize()))
        if (auto* c = xml->getChildByName ("IComponent"))
            b.fromBase64Encoding (c->getAllSubText());
    return b;
}

std::string unwrapState (bool isAu, const juce::MemoryBlock& w)
{
    if (! isAu)
    {
        auto b = vst3Component (w);
        const size_t t = vst3TrailerSize (b);
        return std::string (static_cast<const char*> (b.getData()), b.getSize() - t);
    }
#if JUCE_MAC
    CFDataRef d = CFDataCreateWithBytesNoCopy (nullptr, static_cast<const UInt8*> (w.getData()), (CFIndex) w.getSize(), kCFAllocatorNull);
    CFPropertyListRef pl = CFPropertyListCreateWithData (nullptr, d, kCFPropertyListImmutable, nullptr, nullptr);
    std::string out;
    if (pl != nullptr && CFGetTypeID (pl) == CFDictionaryGetTypeID())
        if (auto* v = (CFDataRef) CFDictionaryGetValue ((CFDictionaryRef) pl, CFSTR ("jucePluginState")))
            out.assign (reinterpret_cast<const char*> (CFDataGetBytePtr (v)), (size_t) CFDataGetLength (v));
    if (pl != nullptr) CFRelease (pl);
    CFRelease (d);
    return out;
#else
    return {};
#endif
}

juce::MemoryBlock wrapState (bool isAu, const juce::MemoryBlock& templ, const std::string& raw)
{
    juce::MemoryBlock out;
    if (! isAu)
    {
        auto b = vst3Component (templ);
        const size_t t = vst3TrailerSize (b);
        juce::MemoryBlock nb (raw.data(), raw.size());
        nb.append (static_cast<const char*> (b.getData()) + b.getSize() - t, t);
        juce::XmlElement xml (*juce::AudioProcessor::getXmlFromBinary (templ.getData(), (int) templ.getSize()));
        xml.getChildByName ("IComponent")->deleteAllTextElements();
        xml.getChildByName ("IComponent")->addTextElement (nb.toBase64Encoding());
        juce::AudioProcessor::copyXmlToBinary (xml, out);
        return out;
    }
#if JUCE_MAC
    CFDataRef d = CFDataCreateWithBytesNoCopy (nullptr, static_cast<const UInt8*> (templ.getData()), (CFIndex) templ.getSize(), kCFAllocatorNull);
    CFPropertyListRef pl = CFPropertyListCreateWithData (nullptr, d, kCFPropertyListMutableContainers, nullptr, nullptr);
    CFDataRef v = CFDataCreate (nullptr, reinterpret_cast<const UInt8*> (raw.data()), (CFIndex) raw.size());
    CFDictionarySetValue ((CFMutableDictionaryRef) pl, CFSTR ("jucePluginState"), v);
    CFDataRef nd = CFPropertyListCreateData (nullptr, pl, kCFPropertyListBinaryFormat_v1_0, 0, nullptr);
    out.append (CFDataGetBytePtr (nd), (size_t) CFDataGetLength (nd));
    CFRelease (nd); CFRelease (v); CFRelease (pl); CFRelease (d);
#endif
    return out;
}

// ---------------------------------------------------------------- hosting a plug-in instance
struct Ev { int pos; juce::MidiMessage m; };
const int kVariable[] = { 1, 7, 32, 100, 333, 512, 17, 64 };

struct Rig
{
    std::unique_ptr<juce::AudioPluginInstance> p;
    double sr = 48000.0;
    int pos = 0;
    std::vector<Ev> evs;  // absolute sample positions
    std::vector<float> l, r;

    void note (int atSample, int len, int n, float vel = 100.0f / 127.0f)
    {
        evs.push_back ({ atSample, juce::MidiMessage::noteOn (1, n, vel) });
        evs.push_back ({ atSample + len, juce::MidiMessage::noteOff (1, n) });
    }
    void on (int at, int n, float vel = 100.0f / 127.0f) { evs.push_back ({ at, juce::MidiMessage::noteOn (1, n, vel) }); }
    void off (int at, int n) { evs.push_back ({ at, juce::MidiMessage::noteOff (1, n) }); }
    void bend (int at, int v14) { evs.push_back ({ at, juce::MidiMessage::pitchWheel (1, v14) }); }
    void cc (int at, int number, int value) { evs.push_back ({ at, juce::MidiMessage::controllerEvent (1, number, value) }); }

    // Host parameter by position in the frozen list (the hosted instance may list extra parameters after ours).
    void setParam (size_t index, float norm)
    {
        int k = 0;
        for (auto* q : p->getParameters())
            if (! q->getName (64).equalsIgnoreCase ("Bypass") && (size_t) k++ == index)
            {
                q->setValue (norm);
                return;
            }
    }

    // block == 0: variable sizes
    void run (int n, int block)
    {
        int done = 0, k = 0;
        while (done < n)
        {
            const int b = juce::jmin (n - done, block > 0 ? block : kVariable[k++ % 8]);
            juce::AudioBuffer<float> buf (2, b);
            buf.clear();
            juce::MidiBuffer mb;
            for (auto& e : evs)
                if (e.pos >= pos && e.pos < pos + b)
                    mb.addEvent (e.m, e.pos - pos);
            p->processBlock (buf, mb);
            l.insert (l.end(), buf.getReadPointer (0), buf.getReadPointer (0) + b);
            r.insert (r.end(), buf.getReadPointer (1), buf.getReadPointer (1) + b);
            pos += b;
            done += b;
        }
    }
};

struct Stats { float peak = 0, rms = 0; bool finite = true; };
Stats stats (const std::vector<float>& l, const std::vector<float>& r, size_t from = 0, size_t to = ~size_t (0))
{
    Stats s;
    to = std::min (to, l.size());
    double sum = 0;
    for (size_t i = from; i < to; ++i)
        for (float v : { l[i], r[i] })
        {
            if (! std::isfinite (v)) s.finite = false;
            s.peak = std::max (s.peak, std::abs (v));
            sum += (double) v * v;
        }
    s.rms = to > from ? (float) std::sqrt (sum / (2.0 * double (to - from))) : 0.0f;
    return s;
}
float db (float x) { return 20.0f * std::log10 (std::max (x, 1.0e-9f)); }

// Frequency from rising zero crossings of the left channel (clean for a sine with a little harmonic).
double freqOf (const std::vector<float>& l, size_t from, size_t to, double sr)
{
    int n = 0;
    size_t first = 0, last = 0;
    for (size_t i = std::max<size_t> (from, 1); i < std::min (to, l.size()); ++i)
        if (l[i - 1] < 0.0f && l[i] >= 0.0f)
        {
            if (n++ == 0) first = i;
            last = i;
        }
    return n > 2 ? (n - 1) * sr / double (last - first) : 0.0;
}
double midiHz (double n) { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }
double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size()) return 1.0e9;
    double m = 0;
    for (size_t i = 0; i < a.size(); ++i) m = std::max (m, (double) std::abs (a[i] - b[i]));
    return m;
}

// ---------------------------------------------------------------- one format
struct Target
{
    juce::String name;
    bool isAu;
    juce::File bundle;
    juce::AudioPluginFormatManager* fm;
    juce::PluginDescription desc;
};

std::unique_ptr<juce::AudioPluginInstance> create (Target& t, double sr, int maxBlock, juce::String* err = nullptr)
{
    juce::String e;
    auto p = t.fm->createPluginInstance (t.desc, sr, maxBlock, e);
    if (err) *err = e;
    if (p == nullptr)
        return nullptr;
    p->enableAllBuses();
    p->setPlayConfigDetails (0, 2, sr, maxBlock);
    p->prepareToPlay (sr, maxBlock);
    return p;
}

constexpr int kMaxBlock = 131072;

Rig makeRig (Target& t, double sr)
{
    Rig g;
    g.sr = sr;
    g.p = create (t, sr, kMaxBlock);
    return g;
}

// Hands a document to a hosted instance as a saved state would.
void loadDoc (Target& t, Rig& g, const sqn::Document& d, const juce::MemoryBlock& templ)
{
    const auto w = wrapState (t.isAu, templ, sqn::serializePatch (d));
    g.p->setStateInformation (w.getData(), (int) w.getSize());
}
void loadRaw (Target& t, Rig& g, const std::string& raw, const juce::MemoryBlock& templ)
{
    const auto w = wrapState (t.isAu, templ, raw);
    g.p->setStateInformation (w.getData(), (int) w.getSize());
}

void testFormat (Target& t, const std::string& root, const std::vector<std::string>& frozen)
{
    std::printf ("\n=== %s ===\n", t.name.toRawUTF8());
    const auto& d = t.desc;
    CHECK (d.name == "Sine Qua Non");
    CHECK (d.isInstrument);
    CHECK (d.numInputChannels == 0);
    if (t.isAu)
        CHECK (d.numOutputChannels == 2);  // VST3 scanning leaves the channel counts at 0; the instance is checked below
    std::printf ("  description: name='%s' maker='%s' id='%s' instrument=%d in=%d out=%d\n", d.name.toRawUTF8(), d.manufacturerName.toRawUTF8(),
                 d.createIdentifierString().toRawUTF8(), (int) d.isInstrument, d.numInputChannels, d.numOutputChannels);
    if (t.isAu)
        CHECK (d.createIdentifierString().isNotEmpty());  // AU type/subtype/manufacturer are checked through the registered description below

    // The bundle that is really loaded (not an older copy in ~/Library).
#if JUCE_MAC
    if (! t.isAu || true)
    {
        // checked after instantiation below
    }
#endif

    // ---- 1.x: loads, parameters, latency, buses
    juce::AudioPluginInstance* first = nullptr;
    Rig base = makeRig (t, 48000.0);
    first = base.p.get();
    CHECK (first != nullptr);
    if (first == nullptr) return;

#if JUCE_MAC
    {
        bool found = false;
        for (uint32_t i = 0; i < _dyld_image_count(); ++i)
        {
            const juce::String path (_dyld_get_image_name (i));
            if (path.contains ("Sine Qua Non.") && path.contains (t.isAu ? ".component" : ".vst3"))
            {
                found = true;
                std::printf ("  loaded image: %s\n", path.toRawUTF8());
                CHECKM (path.startsWith (t.bundle.getFullPathName()), "loaded %s, not the built bundle %s", path.toRawUTF8(), t.bundle.getFullPathName().toRawUTF8());
            }
        }
        CHECK (found);
    }
#endif
    CHECK (first->getLatencySamples() == 0);
    CHECK (first->getTotalNumInputChannels() == 0 && first->getTotalNumOutputChannels() == 2);
    CHECK (first->acceptsMidi());

    std::vector<juce::AudioProcessorParameter*> ps;
    for (auto* q : first->getParameters())
        if (! q->getName (64).equalsIgnoreCase ("Bypass"))
            ps.push_back (q);
    std::printf ("  parameters: %d (of %d reported)\n", (int) ps.size(), first->getParameters().size());
    // VST3 (JUCE) appends 2080 emulated MIDI controller parameters (pitch bend reaches the plug-in through them in Live and others);
    // they come after ours, so the DAW order of our 107 is unchanged.
    SQN_COVERS ("P3-1.5");
    CHECK (ps.size() >= frozen.size());
    if (ps.size() > frozen.size())
        std::printf ("  (+%d extra parameters after ours, first: '%s')\n", (int) (ps.size() - frozen.size()), ps[frozen.size()]->getName (64).toRawUTF8());
    {
        int idMismatch = 0;
        for (size_t i = 0; i < std::min (ps.size(), frozen.size()); ++i)
        {
            // JUCE clears the top bit of the hash (Studio One compatibility, on by default); the same for VST3 and AU.
            const auto want = juce::String ((juce::uint32) juce::String (frozen[i]).hashCode() & 0x7fffffffu);
            auto* h = dynamic_cast<juce::AudioPluginInstance::HostedParameter*> (ps[i]);
            const auto got = h != nullptr ? h->getParameterID() : juce::String();
            if (got != want)
            {
                if (idMismatch++ < 3)
                    std::printf ("  position %d (%s): host id '%s', expected '%s'\n", (int) i, frozen[i].c_str(), got.toRawUTF8(), want.toRawUTF8());
            }
        }
        CHECKM (idMismatch == 0, "%d parameter ids differ from core/tests/host_param_ids.txt", idMismatch);
    }

    // ---- the DAW's preset list (SPEC-presetverwaltung section 10): 128 places, the frozen factory names, "current sound" first
    {
        juce::StringArray lines;
        juce::File (juce::String (root) + "/core/tests/program_list.txt").readLines (lines);
        lines.removeEmptyStrings();
        for (int i = lines.size(); --i >= 0;)
            if (lines[i].startsWithChar ('#'))
                lines.remove (i);
        CHECK (first->getNumPrograms() == 128);
        // An AU has no number until a factory preset is chosen (present preset -1); a VST3 says 0, "current sound".
        CHECKM (first->getCurrentProgram() == (t.isAu ? -1 : 0), "current program %d", first->getCurrentProgram());
        std::printf ("  programs: %d, 0 '%s', 1 '%s', 5 '%s'\n", first->getNumPrograms(), first->getProgramName (0).toRawUTF8(),
                     first->getProgramName (1).toRawUTF8(), first->getProgramName (5).toRawUTF8());
        for (int i = 0; i < lines.size(); ++i)
            CHECKM (first->getProgramName (i + 1).equalsIgnoreCase (lines[i].replaceCharacter ('-', ' ')), "program %d is '%s'", i + 1, first->getProgramName (i + 1).toRawUTF8());

        auto g = makeRig (t, 48000.0);
        juce::MemoryBlock fresh;
        g.p->getStateInformation (fresh);
        g.p->setCurrentProgram (1);
        g.run (4800, 512);
        pump (200);
        juce::MemoryBlock kick;
        g.p->getStateInformation (kick);
        CHECKM (juce::String (unwrapState (t.isAu, kick)).contains ("\"name\": \"Kick\""), "setCurrentProgram (1) did not load the Kick");
        CHECK (g.p->getCurrentProgram() == 1);
        // A project is loaded, then the host picks program 0: the sound stays.
        g.p->setStateInformation (kick.getData(), static_cast<int> (kick.getSize()));
        pump (200);
        g.p->setCurrentProgram (0);
        g.run (4800, 512);
        pump (200);
        juce::MemoryBlock after;
        g.p->getStateInformation (after);
        CHECK (unwrapState (t.isAu, after) == unwrapState (t.isAu, kick));
    }

    SQN_COVERS_END ();

    // The VST3 wrapper adds one parameter "Program" for a program list (JUCE's fixed ID 'prst'). The AU has none.
    juce::AudioProcessorParameter* programParam = nullptr;
    int programParams = 0;
    for (auto* q : first->getParameters())
        if (auto* h = dynamic_cast<juce::AudioPluginInstance::HostedParameter*> (q))
            if (h->getParameterID() == juce::String (0x70727374))
            {
                programParam = q;
                ++programParams;
            }
    if (! t.isAu)
    {
        SQN_COVERS ("P3-1.5");
        CHECKM (programParams == 1 && programParam->getName (64) == "Program", "%d parameters with the program ID", programParams);
        SQN_COVERS_END ();
    }

    // ---- H2 as far as a test host goes: a chosen program, a changed sound, the state into a new instance. The new instance must
    // keep the changed sound, also when the host then chooses the program that instance reports.
    {
        SQN_COVERS ("P3-1.6");
        juce::MemoryBlock templ2;
        base.p->getStateInformation (templ2);
        auto a = makeRig (t, 48000.0);
        a.p->setCurrentProgram (2);
        a.run (4800, 512);
        pump (300);
        juce::MemoryBlock bass;
        a.p->getStateInformation (bass);
        a.setParam (0, 0.9f);  // macro M1
        a.run (4800, 512);
        pump (300);
        juce::MemoryBlock changed;
        a.p->getStateInformation (changed);
        CHECK (unwrapState (t.isAu, changed) != unwrapState (t.isAu, bass));
        CHECK (juce::String (unwrapState (t.isAu, changed)).contains ("\"name\": \"Bass\""));
        auto b = makeRig (t, 48000.0);
        b.p->setStateInformation (changed.getData(), static_cast<int> (changed.getSize()));
        b.run (4800, 512);
        pump (300);
        const int reported = b.p->getCurrentProgram();
        CHECKM (reported == 0 || (t.isAu && reported == -1), "program after loading a state: %d", reported);
        b.p->setCurrentProgram (juce::jmax (0, reported));
        b.run (4800, 512);
        pump (300);
        juce::MemoryBlock after;
        b.p->getStateInformation (after);
        CHECK (unwrapState (t.isAu, after) == unwrapState (t.isAu, changed));
        SQN_COVERS_END ();
    }

    // ---- H2 in the order Ableton Live 12 calls the VST3 (seen after a track copy): a new instance,
    // the state, and a moment later the value of "Program" that Live stored itself. That repeat must not load the factory preset.
    if (! t.isAu && programParam != nullptr)
    {
        SQN_COVERS ("P3-1.6");
        const auto programOf = [] (juce::AudioPluginInstance& p) -> juce::AudioProcessorParameter*
        {
            for (auto* c : p.getParameters())
                if (auto* h = dynamic_cast<juce::AudioPluginInstance::HostedParameter*> (c))
                    if (h->getParameterID() == juce::String (0x70727374))
                        return c;
            return nullptr;
        };
        const auto stateOf = [] (Rig& r)
        {
            juce::MemoryBlock m;
            r.p->getStateInformation (m);
            return unwrapState (false, m);
        };
        const auto host = [&programOf] (Rig& r, int program)  // the host sets "Program"
        {
            programOf (*r.p)->setValue (static_cast<float> (program) / 127.0f);
            r.run (4800, 512);
            pump (300);
        };
        const auto restore = [] (Rig& r, const juce::MemoryBlock& m)
        {
            r.p->setStateInformation (m.getData(), static_cast<int> (m.getSize()));
            r.run (4800, 512);
            pump (200);  // Live: about 0.2 s between the state and its "Program"
        };
        auto a = makeRig (t, 48000.0);
        // A program the host sets is not reported back as an edit of "Program": Live would stop its automation.
        struct Gestures : juce::AudioProcessorParameter::Listener
        {
            int count = 0;
            void parameterValueChanged (int, float) override {}
            void parameterGestureChanged (int, bool starting) override { count += starting ? 1 : 0; }
        } gestures;
        programOf (*a.p)->addListener (&gestures);
        host (a, 1);
        host (a, 2);
        CHECKM (gestures.count == 0, "%d edits of \"Program\" sent back to the host", gestures.count);
        programOf (*a.p)->removeListener (&gestures);
        a.setParam (0, 0.9f);  // macro M1
        a.run (4800, 512);
        pump (300);
        juce::MemoryBlock changed;
        a.p->getStateInformation (changed);
        auto b = makeRig (t, 48000.0);
        restore (b, changed);
        host (b, 2);
        CHECKM (stateOf (b) == unwrapState (false, changed), "the host's repeat of \"Program\" 2 replaced the restored sound");
        CHECKM (b.p->getCurrentProgram() == 2, "program after the repeat: %d", b.p->getCurrentProgram());
        // From here on it is a choice again: another program loads, and going back loads the factory sound.
        host (b, 1);
        CHECK (juce::String (stateOf (b)).contains ("\"name\": \"Kick\""));
        host (b, 2);
        CHECK (juce::String (stateOf (b)).contains ("\"name\": \"Bass\"") && stateOf (b) != unwrapState (false, changed));
        // Right after a restore, a different program is a choice (automation of "Program").
        auto c = makeRig (t, 48000.0);
        restore (c, changed);
        host (c, 1);
        CHECK (juce::String (stateOf (c)).contains ("\"name\": \"Kick\""));
        // A state this version cannot read is held unchanged; the repeat must not put a preset over it.
        const auto newer = juce::String (unwrapState (false, changed)).replace ("\"formatVersion\": 5", "\"formatVersion\": 99");
        auto d = makeRig (t, 48000.0);
        juce::MemoryBlock empty;
        d.p->getStateInformation (empty);
        CHECK (newer != juce::String (unwrapState (false, changed)));
        loadRaw (t, d, newer.toStdString(), empty);
        pump (200);
        host (d, 2);
        CHECKM (stateOf (d) == newer.toStdString(), "a preset went over a state from a newer version");
        SQN_COVERS_END ();
    }

    // ---- H3 as far as a test host goes (VST3): setting "Program" loads that preset.
    if (! t.isAu && programParam != nullptr)
    {
        SQN_COVERS ("P3-1.7");
        auto g = makeRig (t, 48000.0);
        juce::AudioProcessorParameter* q = nullptr;
        for (auto* c : g.p->getParameters())
            if (auto* h = dynamic_cast<juce::AudioPluginInstance::HostedParameter*> (c))
                if (h->getParameterID() == juce::String (0x70727374))
                    q = c;
        CHECK (q != nullptr);
        for (const auto& [program, name] : { std::pair<int, const char*> { 1, "Kick" }, { 2, "Bass" }, { 4, "Pad" } })
        {
            if (q != nullptr)
                q->setValue (static_cast<float> (program) / 127.0f);
            g.run (4800, 512);
            pump (300);
            juce::MemoryBlock state;
            g.p->getStateInformation (state);
            CHECKM (juce::String (unwrapState (false, state)).contains ("\"name\": \"" + juce::String (name) + "\""), "\"Program\" %d did not load %s", program, name);
        }
        SQN_COVERS_END ();
    }

    // ---- "Sofort Ton" + factory presets (2.x levels), at three sample rates
    const double ceilingLin = std::pow (10.0, -1.0 / 20.0) + 1.0e-4;  // limiter ceiling -1 dBFS
    juce::MemoryBlock templ;
    base.p->getStateInformation (templ);
    const std::string initRaw = unwrapState (t.isAu, templ);
    CHECKM (initRaw == sqn::serializePatch (sqn::initDocument()), "default state is not the Init patch (%d bytes)", (int) initRaw.size());

    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        auto g = makeRig (t, sr);
        g.note (0, (int) (sr * 0.4), 48);  // C3
        g.run ((int) (sr * 0.6), 512);
        auto s = stats (g.l, g.r);
        std::printf ("  Init @%.0f: peak %.1f dBFS rms %.1f dBFS\n", sr, db (s.peak), db (s.rms));
        CHECK (s.finite && s.peak > 0.05f && s.peak <= ceilingLin);
        // first sound within the first 10 ms (no silent start-up)
        CHECK (stats (g.l, g.r, 0, (size_t) (sr * 0.01)).peak > 0.001f);
    }

    // ---- limiter switch (patch setting, SPEC 1.0.8): loud chord, on stays <= -1 dBFS, off may exceed it but stays finite
    {
        auto loud = sqn::initDocument();
        loud.slots[1].formula = "30 * sin(tau * ph)";  // far above full scale
        loud.settings[(size_t) sqn::Setting::MasterGainDb] = 0.0;
        loud.settings[(size_t) sqn::Setting::PatchGainDb] = 0.0;
        auto render = [&] (bool limiterOn)
        {
            auto dd = loud;
            dd.settings[(size_t) sqn::Setting::Limiter] = limiterOn ? 1.0 : 0.0;
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, dd, templ);
            for (int n : { 48, 52, 55, 60 }) g.note (0, 24000, n);
            g.run (36000, 512);
            return stats (g.l, g.r);
        };
        const auto on = render (true), off = render (false);
        std::printf ("  limiter: on peak %.1f dBFS, off peak %.1f dBFS\n", db (on.peak), db (off.peak));
        CHECK (on.finite && on.peak > 0.5f && on.peak <= ceilingLin);
        CHECK (off.finite && off.peak > 1.0f);  // not limited: well above the -1 dBFS ceiling and above 0 dBFS
    }

    const auto& presets = sqn::builtinPresets();
    for (const auto& pr : presets)
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            auto g = makeRig (t, sr);
            loadDoc (t, g, pr.doc, templ);
            const bool low = pr.nameEn == "Kick" || pr.nameEn == "Bass";
            const int n = low ? 36 : 48;  // C2 for Kick/Bass, C3 else
            g.note (0, (int) (sr * 0.5), n);
            g.run ((int) (sr * 0.9), 512);
            auto s = stats (g.l, g.r);
            if (sr == 48000.0 || ! (pr.nameEn == "Init"))
                std::printf ("  preset %-5s @%5.0f: peak %6.1f dBFS  rms %6.1f dBFS\n", pr.nameEn.c_str(), sr, db (s.peak), db (s.rms));
            CHECK (s.finite);
            CHECKM (s.peak > 0.01f, "preset %s is silent", pr.nameEn.c_str());
            CHECKM (s.peak <= ceilingLin, "preset %s peak %.3f over ceiling", pr.nameEn.c_str(), s.peak);
        }

    // Worst case: 6-note chord at velocity 127, every preset (2.8). Never above 0 dBFS.
    for (const auto& pr : presets)
    {
        auto g = makeRig (t, 48000.0);
        loadDoc (t, g, pr.doc, templ);
        for (int n : { 36, 43, 48, 52, 55, 60 }) g.note (0, 24000, n, 1.0f);
        g.run (48000, 512);
        auto s = stats (g.l, g.r);
        std::printf ("  chord x6 vel127 %-5s: peak %6.1f dBFS\n", pr.nameEn.c_str(), db (s.peak));
        CHECK (s.finite && s.peak <= 1.0f && s.peak <= ceilingLin);
    }

    // ---- 1.4 editor through the format wrapper: what size does the plug-in's own view end up with when the host asks for less than the minimum?
    {
        auto g = makeRig (t, 48000.0);
        if (auto* ed = g.p->createEditorAndMakeActive())
        {
            std::printf ("  hosted editor: initial %dx%d, resizable %d\n", ed->getWidth(), ed->getHeight(), (int) ed->isResizable());
            CHECK (ed->getWidth() == 960 && ed->getHeight() == 600);
            for (auto [w, h] : { std::pair { 800, 500 }, std::pair { 600, 400 }, std::pair { 300, 200 } })
            {
                ed->setSize (w, h);
                pump (50);
                std::printf ("  hosted editor: host asks %dx%d -> editor is %dx%d\n", w, h, ed->getWidth(), ed->getHeight());
            }
            // Informational only: the wrapper's setSize does not go through the plug-in's constrainer (a host's drag does, via checkSizeConstraint).
            std::printf ("  (the hosted wrapper has no way to show what Live does when the user drags the window)\n");
            g.p->editorBeingDeleted (ed);
            delete ed;
        }
        else
            std::printf ("  (no hosted editor available in this environment)\n");
    }

    // ---- block sizes: the same output for 32 / 512 / variable / one call
    {
        std::vector<float> ref;
        for (int bs : { 1 << 16, 32, 512, 0 })
        {
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, presets[1].doc, templ);  // Kick has the most moving parts besides Arp
            g.note (1000, 12000, 36);
            g.note (7000, 9000, 43);
            g.run (24000, bs);
            if (ref.empty()) ref = g.l;
            const double dd = maxDiff (ref, g.l);
            std::printf ("  block %6d vs one call: max diff %.3g\n", bs, dd);
            CHECKM (dd <= 1.0e-6, "block size %d differs by %g", bs, dd);
        }
    }

    // ---- 7.x: pitch bend, mono / legato / glide
    {
        auto g = makeRig (t, 48000.0);
        g.on (0, 57);
        g.bend (24000, 16383);
        g.run (48000, 256);
        const double f0 = freqOf (g.l, 6000, 22000, 48000.0), f1 = freqOf (g.l, 30000, 47000, 48000.0);
        std::printf ("  pitch bend (range 2): %.2f Hz -> %.2f Hz, ratio %.4f (expected %.4f)\n", f0, f1, f1 / f0, std::pow (2.0, 2.0 / 12.0));
        CHECK (std::abs (f0 / midiHz (57) - 1.0) < 0.01);
        CHECK (std::abs (f1 / f0 / std::pow (2.0, 2.0 / 12.0) - 1.0) < 0.01);
    }
    // ---- 7.y: mod wheel (CC 1), sustain pedal (CC 64) and CC 123 arrive as MIDI (SPEC 1.1.1; no host parameter exists for them)
    {
        auto ampDoc = [&] (const char* formula)
        {
            auto dd = sqn::initDocument();
            dd.slots[0].formula = formula;  // the Amp slot
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, dd, templ);
            return g;
        };
        auto rms = [] (const Rig& g, int from, int to) { return stats (g.l, g.r, (size_t) from, (size_t) to).rms; };
        for (int block : { 256, 0 })
        {
            // Pedal: the key is up at 12000, the sound holds until the pedal goes up at 30000 (the Amp formula is just `gate`).
            auto held = ampDoc ("gate"), plain = ampDoc ("gate");
            for (auto* g : { &held, &plain })
            {
                if (g == &held) g->cc (0, 64, 127);
                g->on (100, 57);
                g->off (12000, 57);
                if (g == &held) g->cc (30000, 64, 0);
                g->run (48000, block);
            }
            std::printf ("  sustain pedal (block %d): held %.1f dBFS while down, %.1f dBFS after up; without pedal %.1f dBFS\n", block, db (rms (held, 14000, 28000)),
                         db (rms (held, 32000, 40000)), db (rms (plain, 14000, 28000)));
            CHECK (rms (held, 14000, 28000) > 0.01f);
            CHECK (rms (held, 32000, 40000) < 1.0e-4f);
            CHECK (rms (plain, 14000, 28000) < 1.0e-4f);

            // CC 123 releases a pedal-held voice and puts the pedal up.
            auto panic = ampDoc ("gate");
            panic.cc (0, 64, 127);
            panic.on (100, 57);
            panic.off (4000, 57);
            panic.cc (20000, 123, 0);
            panic.run (48000, block);
            CHECK (rms (panic, 10000, 19000) > 0.01f);
            CHECK (rms (panic, 24000, 40000) < 1.0e-4f);

            // Mod wheel: Amp = modwheel, silent at 0, loud after CC 1 = 127 (smoothed, so not before the event).
            auto wheel = ampDoc ("modwheel");
            wheel.on (0, 57);
            wheel.cc (24000, 1, 127);
            wheel.run (48000, block);
            std::printf ("  mod wheel (block %d): %.1f dBFS before CC 1, %.1f dBFS after\n", block, db (rms (wheel, 10000, 23900)), db (rms (wheel, 40000, 47000)));
            CHECK (rms (wheel, 10000, 23900) < 1.0e-4f);
            CHECK (rms (wheel, 40000, 47000) > 0.01f);
        }
    }

    {
        // Slow attack so a restarted envelope is audible as a dip: amp = clamp(t, 0, 1) * release.
        auto doc = sqn::initDocument();
        doc.slots[0].formula = "clamp(t, 0, 1) * (gate + (1 - gate) * exp(-t_off * k3))";
        auto run = [&] (int mode, double glide)
        {
            auto dd = doc;
            dd.settings[(size_t) sqn::Setting::VoiceMode] = mode;
            dd.settings[(size_t) sqn::Setting::GlideTime] = glide;
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, dd, templ);
            g.on (0, 48);            // C3
            g.on (72000, 55);        // G3 while C3 still held (1.5 s: envelope is at full level)
            g.run (120000, 512);
            return g;
        };
        auto level = [] (const Rig& g, int from, int ms) { return stats (g.l, g.r, (size_t) from, (size_t) (from + 48 * ms)).rms; };

        auto poly = run (0, 0.0), mono = run (1, 0.0), leg = run (2, 0.2), leg0 = run (2, 0.0);
        // Mono: envelope restarts (first 10 ms of the new note are far below the full level). Legato: it does not.
        const float full = level (mono, 70000, 10);
        std::printf ("  restart dip: mono %.1f dB, legato %.1f dB, legato glide 0 %.1f dB (level before %.1f dBFS)\n", db (level (mono, 72100, 10) / full),
                     db (level (leg, 72100, 10) / full), db (level (leg0, 72100, 10) / full), db (full));
        CHECK (level (mono, 72100, 10) < 0.3f * full);
        CHECK (level (leg, 72100, 10) > 0.7f * full);
        CHECK (level (leg0, 72100, 10) > 0.7f * full);
        // Mono: only one note (clean single pitch). Poly: two notes, no single clean pitch near either.
        const double fm = freqOf (mono.l, 100000, 118000, 48000.0);
        CHECK (std::abs (fm / midiHz (55) - 1.0) < 0.02);
        CHECK (stats (poly.l, poly.r, 100000, 118000).rms > 1.3f * stats (mono.l, mono.r, 100000, 118000).rms * 0.9f);
        // Glide: 50 ms after the new note the pitch is between C3 and G3; with glide 0 it is already G3; after 0.6 s G3 in both.
        const double a = freqOf (leg.l, 72000 + 2400, 72000 + 4800, 48000.0), b = freqOf (leg0.l, 72000 + 2400, 72000 + 4800, 48000.0);
        const double c = freqOf (leg.l, 72000 + 28800, 72000 + 46000, 48000.0);
        std::printf ("  glide 0.2 s: +50..100 ms %.1f Hz (C3 %.1f, G3 %.1f), glide 0: %.1f Hz, +0.6 s: %.1f Hz\n", a, midiHz (48), midiHz (55), b, c);
        CHECK (a > midiHz (48) * 1.01 && a < midiHz (55) * 0.99);
        CHECK (std::abs (b / midiHz (55) - 1.0) < 0.02);
        CHECK (std::abs (c / midiHz (55) - 1.0) < 0.02);
    }

    // ---- 8.x: Arp with a scale change through the state
    SQN_COVERS ("P1-8.1–8.4, 8.7");
    {
        auto arp = presets[0].doc;
        for (const auto& pr : presets) if (pr.nameEn == "Arp") arp = pr.doc;
        std::vector<float> out[3];
        int i = 0;
        for (auto sc : { std::pair { 2, 0 }, std::pair { 1, 0 }, std::pair { 1, 2 } })  // minor C, scale 1 C, scale 1 D
        {
            auto dd = arp;
            dd.settings[(size_t) sqn::Setting::Scale] = sc.first;
            dd.settings[(size_t) sqn::Setting::ScaleRoot] = sc.second;
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, dd, templ);
            g.on (0, 48);
            g.run (96000, 512);  // 2 s = 4 beats at 120 bpm (internal beat counter, no transport)
            auto s = stats (g.l, g.r);
            CHECK (s.finite && s.peak > 0.01f && s.peak <= ceilingLin);
            out[i++] = g.l;
        }
        const double d01 = maxDiff (out[0], out[1]), d12 = maxDiff (out[1], out[2]);
        std::printf ("  arp scale change: max diff minor->scale1 %.3f, root C->D %.3f\n", d01, d12);
        CHECK (d01 > 0.01);
        CHECK (d12 > 0.01);
    }

    SQN_COVERS_END ();
    // ---- 5.x: host automation mid-render (knob, macro, master), no NaN
    {
        auto doc = sqn::initDocument();
        doc.slots[1].formula = "0.5 * k1 * m1 * sin(tau * ph)";
        doc.knobs[0].value = doc.knobs[0].def = 1.0f;
        doc.macros[0].value = doc.macros[0].def = 1.0f;
        size_t iM1 = 0, iK1 = 0, iMaster = 0;
        for (size_t i = 0; i < frozen.size(); ++i)
        {
            if (frozen[i] == "m1") iM1 = i;
            if (frozen[i] == "k1") iK1 = i;
            if (frozen[i] == "master") iMaster = i;
        }
        CHECK (iMaster != 0);
        auto trial = [&] (size_t idx, float norm)
        {
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, doc, templ);
            g.on (0, 48);
            g.run (24000, 512);
            g.setParam (idx, norm);
            g.run (24000, 512);
            // The change reaches the sound at the next block at the latest; judge the second half's end against the first half's end.
            return std::pair { stats (g.l, g.r, 12000, 24000).rms, stats (g.l, g.r, 36000, 48000) };
        };
        for (auto [name, idx, norm] : { std::tuple { "macro m1", iM1, 0.25f }, std::tuple { "knob k1", iK1, 0.25f }, std::tuple { "master", iMaster, 0.2f } })
        {
            auto [before, after] = trial (idx, norm);
            std::printf ("  automation %-8s -> %.2f: rms %.1f dBFS -> %.1f dBFS\n", name, norm, db (before), db (after.rms));
            CHECK (after.finite);
            CHECKM (after.rms < before * 0.8f, "%s automation did not change the sound", name);
        }
    }

    // ---- 9.5: state round trip, as when a Live set is saved and reopened
    {
        auto g = makeRig (t, 48000.0);
        loadDoc (t, g, presets[2].doc, templ);  // Bass
        // a host-moved knob must be part of the saved state (the timer carries it into the document)
        size_t iK2 = 0;
        for (size_t i = 0; i < frozen.size(); ++i) if (frozen[i] == "k2") iK2 = i;
        g.note (0, 12000, 36);
        g.run (1024, 512);
        g.setParam (iK2, 0.37f);
        g.run (1024, 512);
        pump (250);
        juce::MemoryBlock w;
        g.p->getStateInformation (w);
        const std::string raw = unwrapState (t.isAu, w);
        auto parsed = sqn::parsePatch (raw);
        CHECK (parsed.ok);
        const float k2 = parsed.doc.knobs[1].value;
        std::printf ("  state after host-moved k2: document k2 = %.3f (host norm 0.37, range %.1f..%.1f)\n", k2, parsed.doc.knobs[1].min, parsed.doc.knobs[1].max);
        CHECK (std::abs (sqn::paramToNorm (parsed.doc.knobs[1], k2) - 0.37f) < 0.01f);

        auto reopened = makeRig (t, 48000.0);
        reopened.p->setStateInformation (w.getData(), (int) w.getSize());
        auto a = makeRig (t, 48000.0);
        a.p->setStateInformation (w.getData(), (int) w.getSize());
        for (auto* q : { &reopened, &a })
        {
            q->note (0, 12000, 36);
            q->note (3000, 12000, 43);
            q->run (24000, 512);
        }
        const double dd = maxDiff (reopened.l, a.l);
        CHECKM (dd == 0.0, "two instances from the same state differ by %g", dd);
        CHECK (stats (reopened.l, reopened.r).peak > 0.01f);
        // And the saved state equals what we gave: second round trip yields identical bytes.
        juce::MemoryBlock w2;
        reopened.p->getStateInformation (w2);
        CHECK (unwrapState (t.isAu, w2) == raw);
    }

    // ---- 11.8: a switched-off slot is saved with the DAW project, and the host's "Slot n On" shows the patch after a reload and after
    // loading another patch. The parameters change nothing in the document (the saved bytes stay the patch's).
    SQN_COVERS ("P2-11.8");
    {
        // one character per position, "1" = on, as the host reads the eight parameters
        auto switches = [&] (Rig& g)
        {
            std::string s;
            std::vector<juce::AudioProcessorParameter*> qs;
            for (auto* q : g.p->getParameters())
                if (! q->getName (64).equalsIgnoreCase ("Bypass"))
                    qs.push_back (q);
            for (int i = 0; i < sqn::kNumSlots; ++i)
                for (size_t k = 0; k < frozen.size() && k < qs.size(); ++k)
                    if (frozen[k] == "slot" + std::to_string (i + 1) + "_on")
                        s += qs[k]->getText (qs[k]->getValue(), 16) == "On" ? "1" : "0";
            return s;
        };
        auto state = [&] (Rig& g)
        {
            juce::MemoryBlock w;
            g.p->getStateInformation (w);
            return unwrapState (t.isAu, w);
        };
        auto first = presets[2].doc, second = presets[2].doc;  // Bass
        CHECK (first.slots.size() >= 3);
        first.slots[1].bypass = true;
        second.slots[0].bypass = second.slots[2].bypass = true;

        auto saving = makeRig (t, 48000.0);
        loadDoc (t, saving, first, templ);
        pump (100);
        juce::MemoryBlock project;
        saving.p->getStateInformation (project);
        CHECK (unwrapState (t.isAu, project) == sqn::serializePatch (first));

        auto g = makeRig (t, 48000.0);
        CHECK (switches (g) == "11111111");
        g.p->setStateInformation (project.getData(), (int) project.getSize());
        g.run (512, 512);
        pump (250);  // the plug-in reads the host parameters on its timer: nothing may come back into the document
        CHECKM (switches (g) == "10111111", "after the reload: %s", switches (g).c_str());
        CHECK (state (g) == sqn::serializePatch (first));
        loadDoc (t, g, second, templ);
        g.run (512, 512);
        pump (250);
        CHECKM (switches (g) == "01011111", "after another patch: %s", switches (g).c_str());
        CHECK (state (g) == sqn::serializePatch (second));
        loadDoc (t, g, presets[2].doc, templ);
        g.run (512, 512);
        pump (250);
        CHECKM (switches (g) == "11111111", "after a patch with every slot on: %s", switches (g).c_str());
        CHECK (state (g) == sqn::serializePatch (presets[2].doc));
    }
    SQN_COVERS_END ();

    // ---- data-loss rule: a corrupt state keeps the raw bytes, the sound stays
    {
        auto g = makeRig (t, 48000.0);
        const std::string junk = "{\"format\": \"sqn-patch\", \"formatVersion\": 99, \"slots\": [broken";
        loadRaw (t, g, junk, templ);
        pump (50);
        juce::MemoryBlock w;
        g.p->getStateInformation (w);
        CHECK (unwrapState (t.isAu, w) == junk);
        g.note (0, 12000, 48);
        g.run (24000, 512);
        auto s = stats (g.l, g.r);
        CHECKM (s.finite && s.peak > 0.05f, "no sound after a rejected state (peak %.3f)", s.peak);
        // a good state afterwards replaces the held bytes
        loadDoc (t, g, presets[2].doc, templ);
        juce::MemoryBlock w3;
        g.p->getStateInformation (w3);
        CHECK (unwrapState (t.isAu, w3) == sqn::serializePatch (presets[2].doc));
    }

    // ---- the guard for unreleased changes of an AI (SPEC-mcp 3.4) travels with the project state, through this format
    {
        sqn::Session ai (sqn::initDocument());
        ai.setMcpMark (true);
        for (const auto& slot : ai.document().slots)
            if (slot.role == sqn::Role::Osc)
                CHECK (ai.execute (sqn::SetFormula { slot.id, "sin1(ph) * 1000.0" }).ok);
        ai.setMcpMark (false);
        const std::string held = ai.saveState(), released = ai.save();
        size_t iMaster = 0;
        for (size_t i = 0; i < frozen.size(); ++i)
            if (frozen[i] == "master")
                iMaster = i;
        const auto amp = [] (double v) { return std::pow (10.0, v / 20.0); };
        const auto sounding = [&] (Rig& g, int note)
        {
            const int from = g.pos;
            g.on (from, note);
            g.run (24000, 512);
            g.off (g.pos, note);
            const float peak = stats (g.l, g.r, (size_t) from + 4800, (size_t) from + 24000).peak;
            g.run (48000, 512);
            return (double) peak;
        };
        auto g = makeRig (t, 48000.0);
        loadRaw (t, g, held, templ);
        pump (100);
        juce::MemoryBlock project;
        g.p->getStateInformation (project);
        CHECK (unwrapState (t.isAu, project) == held);
        const double usual = sounding (g, 48);
        CHECKM (usual > 0.7 && usual <= amp (-1.0) * 1.001, "guard at the default master: %f", usual);
        // the host's automation of the master: the ceiling follows it, far below the person's -24 dB
        const float norm = g.p->getParameters()[(int) iMaster]->getValueForText ("-30");
        g.setParam (iMaster, norm);
        // The document takes a host move over on a timer. Wait for it, not a fixed time: on a busy machine the state saved
        // below would still hold the old master.
        const auto savedMaster = [&]
        {
            juce::MemoryBlock now;
            g.p->getStateInformation (now);
            const auto d = sqn::parsePatch (unwrapState (t.isAu, now));
            return d.ok ? d.doc.settings[(size_t) sqn::Setting::MasterGainDb] : 0.0;
        };
        const auto until = juce::Time::getMillisecondCounter() + 60000;
        do
            pump (20);
        while (savedMaster() > -29.9 && juce::Time::getMillisecondCounter() < until);
        CHECK (savedMaster() <= -29.9);
        g.run (24000, 512);
        const double low = sounding (g, 50);
        std::printf ("  guard: peak %.1f dBFS at the default master, %.1f dBFS at %s\n", db ((float) usual), db ((float) low),
                     g.p->getParameters()[(int) iMaster]->getCurrentValueAsText().toRawUTF8());
        CHECKM (low <= amp (-25.0) * 1.001 && low > amp (-27.0), "guard after automation: %f", low);
        // reopened as the host saved it: still on; the same patch without the mark: the person's limiter alone
        auto again = makeRig (t, 48000.0);
        juce::MemoryBlock saved;
        g.p->getStateInformation (saved);
        again.p->setStateInformation (saved.getData(), (int) saved.getSize());
        pump (100);
        again.run (4800, 512);
        CHECK (sounding (again, 48) <= amp (-25.0) * 1.001);
        auto open = makeRig (t, 48000.0);
        loadRaw (t, open, released, templ);
        pump (100);
        open.run (4800, 512);
        CHECK (sounding (open, 48) > 0.7);
    }

    // ---- 6.x: heavy test patch: voice cap < 32 (the oldest voices yield)
    SQN_COVERS ("P1-6.1–6.2");
    {
        std::ifstream in (root + "/presets/test/heavy.sqnpatch", std::ios::binary);
        std::string bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        auto parsed = sqn::parsePatch (bytes);
        CHECK (parsed.ok);
        // 10 notes held: with a cap of 8 the two oldest yield, so after the fade the output equals playing only the last 8.
        std::vector<int> notes;
        for (int i = 0; i < 10; ++i) notes.push_back (48 + 2 * i);
        auto chord = [&] (const sqn::Document& cd, size_t skip)
        {
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, cd, templ);
            for (size_t i = skip; i < notes.size(); ++i) g.on (int (i) * 48, notes[i]);
            g.run (24000, 512);
            return g;
        };
        auto all = chord (parsed.doc, 0);
        auto eight = chord (parsed.doc, 2);
        // A control with a cheap patch: no cap, so 10 notes differ from the last 8.
        auto initAll = chord (sqn::initDocument(), 0), initEight = chord (sqn::initDocument(), 2);
        auto tailDiff = [] (const Rig& a, const Rig& b) { return maxDiff (std::vector<float> (a.l.end() - 4000, a.l.end()), std::vector<float> (b.l.end() - 4000, b.l.end())); };
        std::printf ("  heavy patch, 10 notes vs last 8 notes: tail diff %.3g   (control Init: %.3g)\n", tailDiff (all, eight), tailDiff (initAll, initEight));
        CHECK (stats (all.l, all.r).finite && stats (all.l, all.r).peak > 0.01f);
        CHECK (tailDiff (all, eight) < 1.0e-4);
        CHECK (tailDiff (initAll, initEight) > 1.0e-3);
        // ... and the oldest voice leaves softly: a ninth key while eight sound makes no jump bigger than the signal's own steps.
        auto ninth = makeRig (t, 48000.0);
        loadDoc (t, ninth, parsed.doc, templ);
        for (int i = 0; i < 8; ++i) ninth.on (i * 48, notes[(size_t) i]);
        ninth.on (24000, notes[8]);
        ninth.run (36000, 512);
        auto largest = [&] (int from, int to)
        {
            float m = 0.0f;
            for (int i = from; i < to; ++i)
                m = std::max ({ m, std::abs (ninth.l[(size_t) i] - ninth.l[(size_t) i - 1]), std::abs (ninth.r[(size_t) i] - ninth.r[(size_t) i - 1]) });
            return m;
        };
        const float steady = largest (12000, 24000), atSteal = largest (24000, 24000 + 480);
        std::printf ("  heavy patch, ninth key: largest step %.4f, before it %.4f\n", atSteal, steady);
        CHECK (steady > 0.001f && atSteal < 1.25f * steady);
    }

    SQN_COVERS_END ();
    // ---- 9.6: two instances with different presets in one set: each sounds as chosen, not swapped, and neither disturbs the other
    SQN_COVERS ("P1-9.6");
    {
        sqn::Document docA = presets[0].doc, docB = presets[0].doc;
        for (const auto& pr : presets)
        {
            if (pr.nameEn == "Kick") docA = pr.doc;
            if (pr.nameEn == "Pad") docB = pr.doc;
        }
        auto solo = [&] (const sqn::Document& dd, int note)
        {
            auto g = makeRig (t, 48000.0);
            loadDoc (t, g, dd, templ);
            g.on (0, note);
            g.run (48000, 256);
            return g;
        };
        const auto refA = solo (docA, 36), refB = solo (docB, 60);
        // both alive at the same time, loaded in turn, rendered block by block in alternation (like a host with two tracks)
        auto a = makeRig (t, 48000.0);
        auto b = makeRig (t, 48000.0);
        loadDoc (t, a, docA, templ);
        loadDoc (t, b, docB, templ);
        a.on (0, 36);
        b.on (0, 60);
        for (int i = 0; i < 48000 / 256; ++i)
        {
            a.run (256, 256);
            b.run (256, 256);
        }
        const size_t n = std::min (a.l.size(), refA.l.size());
        auto head = [n] (const std::vector<float>& v) { return std::vector<float> (v.begin(), v.begin() + (long) n); };
        std::printf ("  two instances: A vs solo %.3g, B vs solo %.3g, A vs B %.3g\n", maxDiff (head (a.l), head (refA.l)), maxDiff (head (b.l), head (refB.l)), maxDiff (head (a.l), head (b.l)));
        CHECK (stats (a.l, a.r).finite && stats (b.l, b.r).finite && stats (a.l, a.r).peak > 0.01f && stats (b.l, b.r).peak > 0.01f);
        CHECK (maxDiff (head (a.l), head (refA.l)) == 0.0);  // not swapped, not disturbed
        CHECK (maxDiff (head (b.l), head (refB.l)) == 0.0);
        CHECK (maxDiff (head (a.l), head (b.l)) > 0.05);     // and the two sound different
        // the saved states differ too, so a set that is saved and reopened keeps each instance's own preset
        juce::MemoryBlock sa, sb;
        a.p->getStateInformation (sa);
        b.p->getStateInformation (sb);
        CHECK (unwrapState (t.isAu, sa) != unwrapState (t.isAu, sb));
    }
    SQN_COVERS_END ();

    // ---- 11: effects (package 11): the 19 controls come last in the list, are switches/choices/values for the host, the plug-in reports
    // the tail of the reverb, and the effects give the same samples for every block size
    {
        auto idx = [&] (const char* id) { for (size_t i = 0; i < frozen.size(); ++i) if (frozen[i] == id) return i; return frozen.size(); };
        std::vector<juce::AudioProcessorParameter*> ps2;
        for (auto* q : base.p->getParameters())
            if (! q->getName (64).equalsIgnoreCase ("Bypass"))
                ps2.push_back (q);
        const size_t firstFx = idx ("fx_chorus_on");
        CHECK (firstFx == 80 && ps2.size() >= 107);
        for (int i = 0; i < sqn::kFxCount && firstFx + (size_t) i < ps2.size(); ++i)
        {
            const auto& fi = sqn::fxInfo (static_cast<sqn::Fx> (i));
            auto* q = ps2[firstFx + (size_t) i];
            CHECKM (q->getName (64) == fi.hostName, "effect parameter %d is '%s', expected '%s'", i, q->getName (64).toRawUTF8(), fi.hostName);
            // defaults and discrete steps: effects are off, the switches are switches
            const float defNorm = (float) sqn::fxToNorm (fi, fi.def);  // linear, log for the two cut-off frequencies
            CHECKM (std::abs (q->getDefaultValue() - defNorm) < 1.0e-5f, "default of %s", fi.hostName);
            if (fi.integer && fi.max == 1.0)
                CHECKM (q->getNumSteps() == 2, "%s should be a two-step switch (steps %d)", fi.hostName, q->getNumSteps());
        }
        CHECK (ps2[idx ("fx_delay_note")]->getText (5.0f / 12.0f, 16) == "1/8");
        CHECK (ps2[idx ("fx_reverb_qual")]->getText (1.0f, 16) == "High");
        // the cut-off frequencies map logarithmically (21.12.2026): the middle of 1000 .. 20000 Hz is the geometric mean, the display stays Hz
        CHECK (ps2[idx ("fx_delay_highcut")]->getText (0.5f, 16).startsWith ("4472."));
        CHECK (ps2[idx ("fx_delay_lowcut")]->getText (0.0f, 16) == "20.00" && ps2[idx ("fx_delay_lowcut")]->getText (1.0f, 16) == "1000.00");
        CHECK (std::abs (ps2[idx ("fx_delay_highcut")]->getValueForText ("4472.14") - 0.5f) < 1.0e-3f);
        CHECK (ps2[idx ("fx_reverb_on")]->getText (1.0f, 16) == "On");

        // The tail: 0 with everything off, about decay * 4/3 + predelay with the reverb on (decay 2 s: 0.010 + 2.667 s).
        auto g = makeRig (t, 48000.0);
        pump (50);
        g.run (512, 512);
        CHECK (g.p->getTailLengthSeconds() == 0.0);
        g.setParam (idx ("fx_reverb_on"), 1.0f);
        g.run (512, 512);
        std::printf ("  tail with the reverb on: %.3f s\n", g.p->getTailLengthSeconds());
        CHECKM (std::abs (g.p->getTailLengthSeconds() - 2.677) < 0.05, "tail length %.3f s", g.p->getTailLengthSeconds());
        g.setParam (idx ("fx_reverb_decay"), 1.0f);  // 10 s decay: capped at 10 s
        g.run (512, 512);
        CHECK (g.p->getTailLengthSeconds() <= 10.0 + 1.0e-9 && g.p->getTailLengthSeconds() > 9.9);
        g.setParam (idx ("fx_reverb_on"), 0.0f);
        g.run (512, 512);
        CHECK (g.p->getTailLengthSeconds() == 0.0);

        // Slot switches ("Slot n On", by position): boolean, default on; automation bypasses within one block (crossfade 8 ms).
        for (int i = 0; i < sqn::kNumSlots; ++i)
        {
            auto* q = ps2[idx (("slot" + std::to_string (i + 1) + "_on").c_str())];
            CHECKM (q->getName (64) == juce::String ("Slot ") + juce::String (i + 1) + " On", "slot switch %d is named '%s'", i, q->getName (64).toRawUTF8());
            CHECK (q->getNumSteps() == 2 && q->getDefaultValue() == 1.0f && q->getValue() == 1.0f);
            CHECK (q->getText (0.0f, 16) == "Off" && q->getText (1.0f, 16) == "On");
        }
        {
            auto g = makeRig (t, 48000.0);
            g.note (0, 48000 * 3, 57);
            g.run (4096, 512);
            CHECK (stats (g.l, g.r, 2048, 4096).peak > 0.01f);
            for (int i = 0; i < sqn::kNumSlots; ++i)
                g.setParam (idx (("slot" + std::to_string (i + 1) + "_on").c_str()), 0.0f);
            g.run (512, 512);
            const auto off = stats (g.l, g.r, 4096 + 384, 4096 + 512);  // the fade takes 8 ms = 384 samples, the first block already runs it
            CHECK (off.finite && off.peak < 1.0e-3f);
            for (int i = 0; i < sqn::kNumSlots; ++i)
                g.setParam (idx (("slot" + std::to_string (i + 1) + "_on").c_str()), 1.0f);
            g.run (2048, 512);
            CHECK (stats (g.l, g.r, 4608 + 1024, 4608 + 2048).peak > 0.01f);
        }

        // The reverb rings on after the note ends; without it the output is silent then.
        auto render = [&] (bool fx, int block, double sr)
        {
            auto r = makeRig (t, sr);
            loadDoc (t, r, presets[2].doc, templ);  // Bass
            if (fx)
            {
                r.setParam (idx ("fx_chorus_on"), 1.0f);
                r.setParam (idx ("fx_delay_on"), 1.0f);
                r.setParam (idx ("fx_reverb_on"), 1.0f);
                r.setParam (idx ("fx_reverb_mix"), 0.5f);
                r.setParam (idx ("fx_delay_pp"), 1.0f);
            }
            r.note (0, 6000, 40);
            r.run (int (sr * 1.5), block);
            return r;
        };
        const auto plain = render (false, 512, 48000.0);
        const auto wet = render (true, 512, 48000.0);
        const size_t from = 36000, to = 60000;  // 0.75 s .. 1.25 s: the note ended after 0.125 s plus the bass release
        std::printf ("  after the note: plain %.1f dBFS, with effects %.1f dBFS\n", db (stats (plain.l, plain.r, from, to).rms), db (stats (wet.l, wet.r, from, to).rms));
        CHECK (stats (wet.l, wet.r).finite && stats (wet.l, wet.r).peak <= 1.0f);
        CHECK (stats (wet.l, wet.r, from, to).rms > 4.0f * stats (plain.l, plain.r, from, to).rms + 1.0e-5f);
        for (double sr : { 44100.0, 96000.0 })
            CHECK (stats (render (true, 512, sr).l, render (true, 512, sr).r).finite);
        // Realtime = offline: other block sizes give the very same samples (the settings are taken over at the start of the first call)
        const auto var = render (true, 0, 48000.0), big = render (true, 4096, 48000.0), small = render (true, 64, 48000.0);
        CHECKM (maxDiff (wet.l, var.l) == 0.0 && maxDiff (wet.r, var.r) == 0.0, "variable blocks differ by %g", maxDiff (wet.l, var.l));
        CHECKM (maxDiff (wet.l, big.l) == 0.0 && maxDiff (wet.l, small.l) == 0.0, "block sizes 4096/64 differ by %g / %g", maxDiff (wet.l, big.l), maxDiff (wet.l, small.l));
    }
}

#if JUCE_MAC
// The AU is normally found through the system registry (needs an install into ~/Library, which a test must not do). Instead
// the built bundle is registered inside this process only: load its binary, call its factory, hand it to AudioComponentRegister.
// Registered in-process components win over installed ones, so the test always runs the binary that was just built.
void registerBuiltAu (const juce::File& bundle)
{
    void* h = dlopen (bundle.getChildFile ("Contents/MacOS/Sine Qua Non").getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
    auto* factory = h != nullptr ? reinterpret_cast<AudioComponentFactoryFunction> (dlsym (h, "Sine_Qua_NonAUFactory")) : nullptr;
    if (factory == nullptr)
    {
        std::printf ("  (could not register the built AU in-process: %s)\n", h != nullptr ? "factory not found" : dlerror());
        return;
    }
    AudioComponentDescription desc {};
    desc.componentType = 'aumu';
    desc.componentSubType = 'Sqn1';
    desc.componentManufacturer = 'Klrw';
    // The highest version there is: with an installed Sine Qua Non of a higher version the system would load that one instead of the built one.
    AudioComponentRegister (&desc, CFSTR ("Klirrwerk: Sine Qua Non"), 0xFFFFFFFF, factory);
}
#endif
}  // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3)
    {
        std::printf ("usage: sqn_host_tests <repo root> <bundle>...\n");
        return 2;
    }
    const std::string root = argv[1];
    std::vector<std::string> frozen;
    {
        std::ifstream in (root + "/core/tests/host_param_ids.txt");
        for (std::string line; std::getline (in, line);)
            if (! line.empty() && line[0] != '#') frozen.push_back (line);
    }
    CHECK (frozen.size() == 107);  // 8 macros, 2 XY, 2 fixed, 64 knobs, 4 morph positions (appended in 1.1.0), 19 effect controls (appended in 1.2.0), 8 slot switches (appended with the slot bypass)

    juce::AudioPluginFormatManager fm;
    fm.addFormat (std::make_unique<juce::VST3PluginFormat>());
#if JUCE_MAC
    fm.addFormat (std::make_unique<juce::AudioUnitPluginFormat>());
#endif

    int ran = 0;
    for (int i = 2; i < argc; ++i)
    {
        juce::File bundle (argv[i]);
        Target t;
        t.bundle = bundle;
        t.isAu = bundle.hasFileExtension ("component");
        t.name = t.isAu ? "AU" : "VST3";
        t.fm = &fm;
#if JUCE_MAC
        if (t.isAu)
            registerBuiltAu (bundle);
#endif
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : fm.getFormats())
            if (f->getName() == (t.isAu ? "AudioUnit" : "VST3"))
                f->findAllTypesForFile (found, bundle.getFullPathName());
        if (found.isEmpty())
        {
            if (t.isAu)
            {
                std::printf ("\n=== AU === SKIPPED: the system does not know the component (not registered): %s\n", argv[i]);
                std::printf ("AU: skipped\n");
                CHECKM (std::getenv ("SQN_REQUIRE_AU") == nullptr, "SQN_REQUIRE_AU is set but the AU is not registered");
                continue;
            }
            CHECKM (false, "no plug-in found in %s", argv[i]);
            continue;
        }
        t.desc = *found[0];
        juce::String err;
        auto probe = create (t, 48000.0, 512, &err);
        if (probe == nullptr)
        {
            if (t.isAu)
            {
                std::printf ("\n=== AU === SKIPPED: could not be instantiated (%s)\n", err.toRawUTF8());
                std::printf ("AU: skipped\n");
                CHECKM (std::getenv ("SQN_REQUIRE_AU") == nullptr, "SQN_REQUIRE_AU is set but the AU cannot be instantiated");
                continue;
            }
            CHECKM (false, "cannot load %s: %s", argv[i], err.toRawUTF8());
            continue;
        }
        probe.reset();
        ++ran;
        if (t.isAu)
            std::printf ("AU: ran\n");
        testFormat (t, root, frozen);
    }
    CHECK (ran >= 1);
    std::printf ("\nhost tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
