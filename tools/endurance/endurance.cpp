// SPDX-License-Identifier: AGPL-3.0-only
// Endurance and load run of the real processor (developer tool, SQN_DEV_TOOLS=ON only; not part of the product and not in CI).
// No window, no audio device: the tool plays the host itself and runs a seeded random script faster than real time.
//
//   SQN_USER_DIR=<own empty folder> sqn_endurance [options]
//     --seed N          base seed (default 1). Episode i has the seed mix(N, i).
//     --episodes N      stop after N episodes; --seconds S: stop after S seconds of wall time (default 60)
//     --mode M          mixed (default: single, threads and sweep in turns), single, threads, sweep
//     --episode E       replay the episode with this seed (with the same --mode)
//     --keep a,b,c      replay only these steps of the episode (what the minimiser prints)
//     --german          run with a German C locale (decimal comma); without it, every other comparison run has one
//     --no-twin         do not run single episodes a second time to compare the output bits
//     --minimise        after a failure, shorten the step list (same kind of failure)
//     --smoke           short fixed run for ctest (about 10 s)
//     --verbose         print every step
//
// Every step draws its random numbers from (episode seed, step number) only, so a step can be left out without changing
// the others: that is what makes --keep and --minimise work. Episodes with threads depend on the scheduler and are only
// repeatable statistically.
#include "PluginProcessor.h"
#include "UserSettings.h"
#include "sqn/number_knob.h"
#include "sqn/patch_file.h"
#include "sqn/preset_library.h"
#include "sqn/sounds.h"
#include "sqn/ui_logic.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

#if JUCE_MAC
 #include <mach/mach.h>
 #include <malloc/malloc.h>
 #include <time.h>
#elif JUCE_LINUX
 #include <time.h>
 #include <unistd.h>
#elif JUCE_WINDOWS
 #include <psapi.h>
#endif

namespace
{
#if defined(__has_feature)
 #if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
  #define SQN_ENDURANCE_SANITIZER 1
 #endif
#endif
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__) || defined(SQN_ENDURANCE_SANITIZER)
constexpr bool kSanitizer = true;
#else
constexpr bool kSanitizer = false;
#endif

// ---------------------------------------------------------------- random numbers, time, memory

uint64_t mix64 (uint64_t z)
{
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

struct Rng
{
    uint64_t s;
    explicit Rng (uint64_t seed) : s (seed) {}
    uint64_t next() { s += 0x9E3779B97F4A7C15ull; return mix64 (s); }
    int below (int n) { return n <= 0 ? 0 : static_cast<int> (next() % static_cast<uint64_t> (n)); }
    int range (int lo, int hi) { return lo + below (hi - lo + 1); }
    double unit() { return static_cast<double> (next() >> 11) * (1.0 / 9007199254740992.0); }
    float uniform (float lo, float hi) { return lo + static_cast<float> (unit()) * (hi - lo); }
    bool chance (double p) { return unit() < p; }
    // mostly a plain value, sometimes exactly an end of the range
    float edge (float lo, float hi) { return chance (0.1) ? lo : chance (0.1) ? hi : uniform (lo, hi); }
};

double threadSeconds()
{
#if JUCE_MAC || JUCE_LINUX
    timespec t {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t);  // time this thread really ran: other load on the machine does not count
    return static_cast<double> (t.tv_sec) + 1.0e-9 * static_cast<double> (t.tv_nsec);
#else
    return juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks());
#endif
}

struct Memory { double heapMb = 0.0, rssMb = 0.0; };

Memory memoryNow()
{
    Memory m;
#if JUCE_MAC
    malloc_statistics_t st {};
    malloc_zone_statistics (nullptr, &st);  // all zones: bytes allocated and not freed
    m.heapMb = static_cast<double> (st.size_in_use) / 1048576.0;
    mach_task_basic_info info {};
    mach_msg_type_number_t n = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info (mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t> (&info), &n) == KERN_SUCCESS)
        m.rssMb = static_cast<double> (info.resident_size) / 1048576.0;
#elif JUCE_LINUX
    if (FILE* f = std::fopen ("/proc/self/statm", "r"))
    {
        long size = 0, resident = 0;
        if (std::fscanf (f, "%ld %ld", &size, &resident) == 2)
            m.heapMb = m.rssMb = static_cast<double> (resident) * static_cast<double> (sysconf (_SC_PAGESIZE)) / 1048576.0;
        std::fclose (f);
    }
#elif JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX c {};
    if (K32GetProcessMemoryInfo (GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&c), sizeof (c)))
    {
        m.heapMb = static_cast<double> (c.PrivateUsage) / 1048576.0;
        m.rssMb = static_cast<double> (c.WorkingSetSize) / 1048576.0;
    }
#endif
    return m;
}

// ---------------------------------------------------------------- options, failures, statistics

struct Options
{
    uint64_t seed = 1, episode = 0;
    bool haveEpisode = false, german = false, twin = true, minimise = false, verbose = false, smoke = false;
    int episodes = 1000000;
    double seconds = 60.0;
    std::string mode = "mixed";
    std::set<int> keep;
    int dump = -1;  // --dump N: print the state after step N (with --verbose)
} opt;

enum class Mode { Single, Threads, Sweep };
const char* modeName (Mode m) { return m == Mode::Single ? "single" : m == Mode::Threads ? "threads" : "sweep"; }

struct Failure
{
    std::string kind, detail;
    int step = -1;
};

struct SlowBlock
{
    double load = 0.0, micros = 0.0, ratio = 0.0, sampleRate = 0.0;
    uint64_t seed = 0;
    int step = 0, samples = 0;
    std::string what;
};

struct Totals
{
    std::mutex lock;
    uint64_t blocks = 0, samples = 0, steps = 0, episodes = 0, twins = 0, settles = 0, soundChecks = 0, stateChecks = 0, ringing = 0;
    uint64_t dice = 0, diceRefused = 0, sweeps = 0, knobs = 0, germanTwins = 0;
    uint64_t edges = 0;  // same-sound comparisons that differ in a few samples only
    double worstEdgeDb = -999.0;
    double audioSeconds = 0.0, maxAbsUnlimited = 0.0, maxDc = 0.0;
    std::vector<SlowBlock> byLoad, byRatio, calm;  // calm: without the first block of a note flood
    std::map<std::string, int> failures, notes;
    std::map<std::string, uint64_t> ops;
    uint64_t overloads = 0;  // blocks of 64 samples or more that took longer than they last
} totals;

void note (const std::string& s)
{
    const std::lock_guard<std::mutex> l (totals.lock);
    if (++totals.notes[s] == 1)
        std::printf ("NOTE %s\n", s.c_str());
}

void keepWorst (std::vector<SlowBlock>& v, const SlowBlock& b, bool ratio)
{
    const auto value = [ratio] (const SlowBlock& x) { return ratio ? x.ratio : x.load; };
    if (v.size() >= 12 && value (b) <= value (v.back()))
        return;
    v.insert (std::upper_bound (v.begin(), v.end(), b, [&] (const SlowBlock& x, const SlowBlock& y) { return value (x) > value (y); }), b);
    if (v.size() > 12)
        v.pop_back();
}

std::atomic<uint64_t> progress { 0 };  // for the watchdog
std::atomic<uint64_t> currentSeed { 0 };
std::atomic<int> currentStep { 0 };

// ---------------------------------------------------------------- the sounds and formulas the script draws from

struct Pool
{
    std::vector<std::pair<std::string, sqn::Document>> sounds;  // factory presets, templates, library sounds
    std::vector<std::pair<sqn::Role, std::string>> formulas;

    Pool()
    {
        for (const auto& p : sqn::builtinPresets())
            sounds.emplace_back (std::string ("preset ") + p.id, p.doc);
        for (const auto& t : sqn::builtinTemplates())
            sounds.emplace_back (std::string ("template ") + t.id, t.doc);
        for (const auto& s : sqn::builtinSounds())
            sounds.emplace_back ("sound " + s.id, s.doc);
        for (const auto& [name, d] : sounds)
            for (const auto& s : d.slots)
                formulas.emplace_back (s.role, s.formula);
    }
};
const Pool& pool() { static const Pool p; return p; }

// ---------------------------------------------------------------- one instance with its host

struct PlayHead : juce::AudioPlayHead
{
    bool have = true, playing = true, looping = false;
    double bpm = 120.0, ppq = 0.0, loopStart = 0.0, loopEnd = 8.0;
    int num = 4, den = 4;

    juce::Optional<PositionInfo> getPosition() const override
    {
        if (! have)
            return {};
        PositionInfo p;
        p.setBpm (bpm);
        p.setPpqPosition (ppq);
        p.setIsPlaying (playing);
        p.setIsLooping (looping);
        p.setTimeSignature (juce::AudioPlayHead::TimeSignature { num, den });
        return p;
    }
    void advance (int samples, double sr)
    {
        if (playing)
            ppq += samples * bpm / (60.0 * sr);
        if (looping && ppq >= loopEnd)
            ppq = loopStart;
    }
};

// A text that the message thread writes while the audio threads of a threaded episode read it.
class Label
{
public:
    Label (const char* t) : text (t) {}
    Label& operator= (const std::string& t) { const std::lock_guard<std::mutex> g (lock); text = t; return *this; }
    Label& operator= (const Label& o) { return *this = o.str(); }
    Label& operator+= (const std::string& t) { const std::lock_guard<std::mutex> g (lock); text += t; return *this; }
    std::string str() const { const std::lock_guard<std::mutex> g (lock); return text; }
    bool has (const char* what) const { return str().find (what) != std::string::npos; }

private:
    mutable std::mutex lock;
    std::string text;
};
std::string operator+ (const Label& a, const std::string& b) { return a.str() + b; }
std::string operator+ (const std::string& a, const Label& b) { return a + b.str(); }

struct Rig
{
    std::unique_ptr<SqnProcessor> p;
    PlayHead head;
    std::mutex audio;  // the host never calls prepareToPlay while processBlock runs
    double sr = 48000.0;
    int fixedBlock = 512;  // 0: every block another size
    std::mutex keys;  // held and pending: written by the script, taken by the audio thread
    std::set<int> held;
    std::vector<std::pair<int, juce::MidiMessage>> pending;  // offset as a share of the next block, in 1/1000
    juce::AudioBuffer<float> buffer { 2, 4096 };
    uint64_t hash = 1469598103934665603ull;
    std::vector<float>* capture = nullptr;
    float lastPeak = 0.0f;
    double quietSeconds = 0.0, limiterOnSeconds = 0.0, previewSeconds = 0.0, recentNs = 0.0;
    Label sound { "init" };
    std::atomic<const char*> lastOp { "start" };  // what the script did last, and how many blocks ago: for the slow blocks
    std::atomic<int> blocksSinceOp { 0 };

    Rig()
    {
        p = std::make_unique<SqnProcessor>();
        p->setPlayHead (&head);
        p->prepareToPlay (sr, 4096);
    }
    ~Rig() { p->setPlayHead (nullptr); }

    void send (const juce::MidiMessage& m, int where = 0)
    {
        const std::lock_guard<std::mutex> g (keys);
        pending.emplace_back (where, m);
    }
    std::vector<int> down()
    {
        const std::lock_guard<std::mutex> g (keys);
        return { held.begin(), held.end() };
    }
    void allUp()
    {
        const std::lock_guard<std::mutex> g (keys);
        held.clear();
    }
    void noteOn (int n, float v, int where = 0) { send (juce::MidiMessage::noteOn (1, n, v), where); }
    void noteOff (int n, int where = 0) { send (juce::MidiMessage::noteOff (1, n), where); }

    bool silentVoices() const
    {
        sqn::LiveState s;
        return p->liveSnapshot().read (s) && s.count == 0;
    }
    double setting (sqn::Setting s) const { return sqn::effectiveSetting (p->session().document(), s); }
};

struct Episode
{
    uint64_t seed;
    Mode mode;
    std::vector<std::unique_ptr<Rig>> rigs;
    std::atomic<bool> failed { false };
    std::mutex failLock;
    Failure failure;
    std::atomic<int> step { 0 };
    std::vector<int> ran;

    void fail (const std::string& kind, const std::string& detail)
    {
        const std::lock_guard<std::mutex> l (failLock);
        if (failed.exchange (true))
            return;
        failure = { kind, detail, step.load() };
    }
};

// ---------------------------------------------------------------- rendering and the checks on every block

// `threaded`: the document belongs to the message thread then, so the audio thread only checks what holds for any setting.
void renderBlock (Episode& e, Rig& r, int n, bool threaded, bool bypass = false)
{
    const std::lock_guard<std::mutex> host (r.audio);
    n = juce::jlimit (1, 4096, n);
    juce::AudioBuffer<float> b (r.buffer.getArrayOfWritePointers(), 2, n);
    // What the host leaves in the buffer is not defined: the plug-in has to overwrite all of it.
    for (int ch = 0; ch < 2; ++ch)
        juce::FloatVectorOperations::fill (b.getWritePointer (ch), 7.0f, n);
    juce::MidiBuffer midi;
    std::unique_lock<std::mutex> keys (r.keys);
    for (const auto& [where, m] : r.pending)
        midi.addEvent (m, juce::jlimit (0, n - 1, static_cast<int> ((static_cast<int64_t> (where) * n) / 1000)));
    r.pending.clear();
    for (const auto meta : midi)  // the keys that are down, in the order the plug-in gets them
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            r.held.insert (m.getNoteNumber());
        else if (m.isNoteOff())
            r.held.erase (m.getNoteNumber());
    }
    keys.unlock();

    bool limiter = false;
    double ceiling = 1.0;
    if (! threaded)
    {
        limiter = r.p->session().document().setting (sqn::Setting::Limiter) >= 0.5;
        ceiling = std::pow (10.0, r.p->session().document().setting (sqn::Setting::LimiterCeilingDb) / 20.0);
    }

    const int since = ++r.blocksSinceOp;
    const double t0 = threadSeconds();
    if (bypass)
        r.p->processBlockBypassed (b, midi);
    else
        r.p->processBlock (b, midi);
    const double took = threadSeconds() - t0;
    r.head.advance (n, r.sr);

    float peak = 0.0f;
    double sum[2] = { 0.0, 0.0 };
    for (int ch = 0; ch < 2; ++ch)
    {
        const float* x = b.getReadPointer (ch);
        for (int i = 0; i < n; ++i)
        {
            if (! std::isfinite (x[i]))
            {
                e.fail ("non-finite", "output " + std::to_string (x[i]) + " in " + r.sound);
                return;
            }
            peak = std::max (peak, std::abs (x[i]));
            sum[ch] += x[i];
        }
        const auto* bytes = reinterpret_cast<const unsigned char*> (x);
        for (size_t i = 0; i < static_cast<size_t> (n) * sizeof (float); ++i)
            r.hash = (r.hash ^ bytes[i]) * 1099511628211ull;
    }
    if (r.capture != nullptr)
        for (int ch = 0; ch < 2; ++ch)
            r.capture->insert (r.capture->end(), b.getReadPointer (ch), b.getReadPointer (ch) + n);
    r.lastPeak = peak;
    const double seconds = n / r.sr;
    r.quietSeconds = peak < 1.0e-4f ? r.quietSeconds + seconds : 0.0;

    if (bypass && peak != 0.0f)
        e.fail ("bypass-not-silent", "peak " + std::to_string (peak));
    if (! threaded)
    {
        // Switching the limiter on is a fade of about 10 ms; the preview is added behind it and keeps its own limit.
        r.limiterOnSeconds = limiter ? r.limiterOnSeconds + seconds : 0.0;
        r.previewSeconds = r.p->previewPlaying() ? 0.1 : std::max (0.0, r.previewSeconds - seconds);
        const double limit = r.previewSeconds > 0.0 ? 1.0 : ceiling;
        if (! bypass && limiter && r.limiterOnSeconds > seconds + 0.02 && peak > limit * 1.00001)
            e.fail ("above-ceiling", "peak " + std::to_string (peak) + " ceiling " + std::to_string (limit) + " in " + r.sound);
    }
    if (n >= 2048 && peak > 0.0f)
    {
        const double dc = std::max (std::abs (sum[0]), std::abs (sum[1])) / n;
        const std::lock_guard<std::mutex> l (totals.lock);
        totals.maxDc = std::max (totals.maxDc, dc);
    }

    // Time taken. The first block after anything may be slow for good reasons; what counts is reported, not failed.
    const double ns = took * 1.0e9 / n;
    const double ratio = r.recentNs > 0.0 && n >= 64 ? ns / r.recentNs : 0.0;
    if (n >= 64)
        r.recentNs = r.recentNs > 0.0 ? r.recentNs + 0.1 * (ns - r.recentNs) : ns;
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.blocks;
        totals.samples += static_cast<uint64_t> (n);
        totals.audioSeconds += seconds;
        if (! limiter)
            totals.maxAbsUnlimited = std::max (totals.maxAbsUnlimited, static_cast<double> (peak));
        if (n >= 64)
        {
            const SlowBlock sb { took / seconds, took * 1.0e6, ratio, r.sr, e.seed, e.step.load(), n,
                                 std::string (modeName (e.mode)) + " " + r.sound.str() + ", block " + std::to_string (since) + " after " + r.lastOp.load() };
            if (sb.load > 1.0)
                ++totals.overloads;
            keepWorst (totals.byLoad, sb, false);
            const bool flood = since == 1 && std::strcmp (r.lastOp.load(), "flood") == 0;
            if (! flood)
                keepWorst (totals.calm, sb, false);
            if (! flood && ratio > 4.0 && took > 50.0e-6)
                keepWorst (totals.byRatio, sb, true);
        }
    }
    progress.fetch_add (1, std::memory_order_relaxed);
}

int blockSize (Rig& r, Rng& g)
{
    if (r.fixedBlock > 0)
        return r.fixedBlock;
    return juce::jlimit (1, 4096, static_cast<int> (std::exp (g.unit() * std::log (4096.0))) + (g.chance (0.05) ? 0 : 1));
}

void render (Episode& e, Rig& r, double seconds, Rng& g, bool bypass = false)
{
    int left = std::max (1, static_cast<int> (seconds * r.sr));
    for (int blocks = 0; left > 0 && blocks < 3000 && ! e.failed; ++blocks)
    {
        const int n = std::min (left, blockSize (r, g));
        renderBlock (e, r, n, false, bypass);
        left -= n;
    }
}

void idle (int ms = 1) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

std::string stateOf (SqnProcessor& p)
{
    juce::MemoryBlock b;
    p.getStateInformation (b);
    return { static_cast<const char*> (b.getData()), b.getSize() };
}

// The bytes of a state that failed a check, for looking at them: <user folder>/failed-state.sqnpatch.
void keepState (const std::string& state)
{
    ui::UserSettings::folder().createDirectory();
    ui::UserSettings::folder().getChildFile ("failed-state.sqnpatch").replaceWithData (state.data(), state.size());
}

// ---------------------------------------------------------------- "no note sounds for ever"

// The effect tail until -80 dB from the settings, without the 10 s cap of the figure the host gets.
double effectTail (Rig& r)
{
    double total = 0.0;
    if (r.setting (sqn::Setting::ChorusOn) >= 0.5)
        total += 0.1;
    if (r.setting (sqn::Setting::DelayOn) >= 0.5)
    {
        const double t = r.setting (sqn::Setting::DelaySync) >= 0.5
                             ? sqn::delayNoteBeats (juce::roundToInt (r.setting (sqn::Setting::DelayNote))) * 60.0 / std::max (1.0, r.head.have ? r.head.bpm : 1.0)
                             : r.setting (sqn::Setting::DelayTimeMs) * 0.001;
        const double fb = juce::jlimit (0.0, 0.95, r.setting (sqn::Setting::DelayFeedback));
        total += std::min (t, 4.0) * ((fb > 1.0e-4 ? std::log (1.0e-4) / std::log (fb) : 0.0) + 2.0);
    }
    if (r.setting (sqn::Setting::ReverbOn) >= 0.5)
        total += r.setting (sqn::Setting::ReverbPredelay) * 0.001 + r.setting (sqn::Setting::ReverbDecay) * 1.5;
    return total;
}

bool renderUntilQuiet (Episode& e, Rig& r, double limit)
{
    r.quietSeconds = 0.0;
    double done = 0.0;
    const int n = std::min (4096, std::max (64, r.fixedBlock));
    while (done < limit && ! e.failed)
    {
        renderBlock (e, r, n, false);
        done += n / r.sr;
        if (done > 0.1 && r.quietSeconds > 0.3 && r.silentVoices() && ! r.p->previewPlaying())
            return true;
    }
    return e.failed;
}

// A key that still counts as down although every key and the pedal are up: no formula can do that.
// The note of such a voice, -1 if there is none.
int stillHeld (Rig& r)
{
    sqn::LiveState s;
    if (r.p->liveSnapshot().read (s))
        for (uint32_t i = 0; i < s.count; ++i)
            if (s.voice[i].gate != 0)
                return s.voice[i].note;
    return -1;
}

// The same sound in a fresh instance, one short note per pitch: does that end? If not, the formulas ring for ever by design.
bool freshInstanceEnds (const std::string& state, const std::vector<std::pair<int, int>>& notes, double sr)
{
    Episode e { 0, Mode::Single, {}, {}, {}, {}, {}, {} };
    for (const auto& [n, velocity] : notes)
    {
        Rig r;
        r.sr = sr;
        r.p->prepareToPlay (sr, 4096);
        r.p->setStateInformation (state.data(), static_cast<int> (state.size()));
        r.noteOn (n, static_cast<float> (velocity) / 127.0f);
        for (int i = 0; i < static_cast<int> (0.5 * sr / 512); ++i)
            renderBlock (e, r, 512, false);
        r.noteOff (n);
        renderBlock (e, r, 512, false);
        if (stillHeld (r) >= 0 || ! renderUntilQuiet (e, r, 30.0 + effectTail (r)))
            return false;
    }
    return true;
}

// Every key up, the pedal up: after a computed time there must be silence.
void settle (Episode& e, Rig& r, Rng& g)
{
    r.p->stopPreview();
    r.p->pollHostParams();
    if (g.chance (0.25))
        r.send (juce::MidiMessage::allNotesOff (1));
    for (const int n : r.down())
        r.noteOff (n);
    r.send (juce::MidiMessage::controllerEvent (1, 64, 0));
    r.send (juce::MidiMessage::pitchWheel (1, 8192));
    renderBlock (e, r, 64, false);

    // A tail of minutes would only slow the run down: then the effects go off and the voices alone are checked.
    if (effectTail (r) > 40.0)
        for (auto s : { sqn::Setting::DelayOn, sqn::Setting::ReverbOn })
            r.p->execute (sqn::SetSetting { s, 0.0 });
    renderBlock (e, r, 512, false);
    if (const int held = stillHeld (r); held >= 0 && ! e.failed)
    {
        e.fail ("hanging-note", r.sound + ": a voice keeps its gate after all keys and the pedal are up, note " + std::to_string (held));
        return;
    }
    const double limit = 30.0 + effectTail (r);
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.settles;
    }
    if (renderUntilQuiet (e, r, limit))
        return;
    // No voice left and still audible: an effect that a preset change turned off rings out with its old settings
    // (SPEC-effekte, by design; the delay lasts up to 600 s and the settings no longer show it). It has to end too.
    if (r.silentVoices() && ! r.p->previewPlaying())
    {
        note ("effects still ringing with no voice left (tail of a turned-off effect)");
        if (renderUntilQuiet (e, r, 700.0))
            return;
    }

    sqn::LiveState live;
    r.p->liveSnapshot().read (live);
    std::vector<std::pair<int, int>> notes;
    std::string what;
    for (uint32_t i = 0; i < live.count; ++i)
    {
        notes.emplace_back (live.voice[i].note, 127);
        notes.emplace_back (live.voice[i].note, 12);
        what += " note " + std::to_string (live.voice[i].note) + " gate " + std::to_string (live.voice[i].gate) + " tOff " + std::to_string (live.voice[i].tOff);
    }
    if (notes.empty())
        notes.emplace_back (48, 100);
    what = r.sound + ": peak " + std::to_string (r.lastPeak) + " after " + std::to_string (limit) + " s, voices " + std::to_string (live.count) + what;
    if (stillHeld (r) >= 0 || freshInstanceEnds (stateOf (*r.p), notes, r.sr))
    {
        e.fail (live.count > 0 ? "hanging-note" : "sound-does-not-end", what);
        return;
    }
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.ringing;
    }
    if (! r.sound.has ("edited"))
        note ("rings for ever in a fresh instance too (by its formulas): " + r.sound);
    r.send (juce::MidiMessage::allSoundOff (1));
    r.p->panic();
    r.send (juce::MidiMessage::controllerEvent (1, 64, 0));
    renderBlock (e, r, 512, false);
}

// ---------------------------------------------------------------- "a saved state loads back to the same sound"

std::vector<float> phrase (Episode& e, Rig& r)
{
    std::vector<float> out;
    r.send (juce::MidiMessage::controllerEvent (1, 121, 0));
    r.send (juce::MidiMessage::controllerEvent (1, 1, 0));
    r.head.have = r.head.playing = true;
    r.head.looping = false;
    r.head.bpm = 120.0;
    r.head.num = r.head.den = 4;
    const auto run = [&] (double seconds)
    {
        for (int i = 0; i < static_cast<int> (seconds * r.sr / 256) + 1; ++i)
            renderBlock (e, r, 256, false);
    };
    r.head.ppq = 0.0;
    run (0.5);
    r.head.ppq = 16.0;
    r.capture = &out;
    for (const int n : { 36, 55, 64 })
        r.noteOn (n, 0.8f);
    run (0.4);
    for (const int n : { 36, 55, 64 })
        r.noteOff (n);
    run (0.2);
    r.capture = nullptr;
    return out;
}

void soundCheck (Episode& e, Rig& r, Rng& g)
{
    settle (e, r, g);
    if (e.failed)
        return;
    r.p->pollHostParams();
    const auto& st = r.p->session().status();
    // A formula with errors keeps playing its last good version in this instance only, and the two states below differ by
    // design. Varying start phases count the strikes of the instance.
    // Nor can formulas with huge values be compared (the script writes some: " / 0" divides by 1e-9): the sine of 1e9 turns
    // the last bit of a phase into another sound.
    bool wild = false;
    for (const auto& slot : r.p->session().document().slots)
        for (const char* t : { "/ 0", "1000000.0", "^ -1.0" })
            wild = wild || slot.formula.find (t) != std::string::npos;
    const bool comparable = st.published && st.slots.empty() && st.patch.empty() && st.nodes.empty()
                            && r.setting (sqn::Setting::StartPhase) < 0.5 && ! wild;
    const auto state = stateOf (*r.p);
    const auto parsed = sqn::parsePatch (state);
    if (! parsed.ok)
    {
        keepState (state);
        e.fail ("saved-state-unreadable", r.sound + ": " + (parsed.errors.empty() ? std::string() : parsed.errors[0].code));
        return;
    }
    Rig fresh;
    fresh.sr = r.sr;
    fresh.p->prepareToPlay (fresh.sr, 4096);
    fresh.p->setStateInformation (state.data(), static_cast<int> (state.size()));
    fresh.sound = r.sound + " (reloaded)";
    if (stateOf (*fresh.p) != state)
    {
        e.fail ("state-not-stable", r.sound + ": save after load gives other bytes");
        return;
    }
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.stateChecks;
    }
    if (! comparable)
        return;
    // The used instance after a host reset against the fresh one that loaded its state.
    r.p->reset();
    const auto here = phrase (e, r);
    const auto there = phrase (e, fresh);
    if (e.failed)
        return;
    float diff = 0.0f;
    size_t at = 0;
    for (size_t i = 0; i < std::min (here.size(), there.size()); ++i)
        if (std::abs (here[i] - there[i]) > diff)
        {
            diff = std::abs (here[i] - there[i]);
            at = i;
        }
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.soundChecks;
    }
    // A loaded knob can be one bit off the saved one (it passes through the host parameter's 0 to 1), and a hard edge in the
    // formula then falls on the other side of a few samples. That is noted; a difference above -40 dB fails.
    double squared = 0.0, reference = 0.0;
    for (size_t i = 0; i < std::min (here.size(), there.size()); ++i)
    {
        squared += static_cast<double> (here[i] - there[i]) * (here[i] - there[i]);
        reference += static_cast<double> (there[i]) * there[i];
    }
    const double db = squared > 0.0 ? 10.0 * std::log10 (squared / std::max (reference, 1.0e-12)) : -999.0;
    if (here.size() != there.size() || (diff > 1.0e-4f && db > -40.0))
        e.fail ("reloaded-state-sounds-different", r.sound + ": difference " + std::to_string (diff) + " at value " + std::to_string (at)
                                                       + ", " + std::to_string (db) + " dB below the sound");
    else if (diff > 1.0e-4f)
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.edges;
        totals.worstEdgeDb = std::max (totals.worstEdgeDb, db);
    }
}

// What a host or another plug-in may do to the process: formulas and files have to be read the same way.
bool useLocale (bool german)
{
    if (! german)
        return std::setlocale (LC_ALL, "C") != nullptr;
    return std::setlocale (LC_ALL, "de_DE.UTF-8") != nullptr || std::setlocale (LC_ALL, "German_Germany.UTF-8") != nullptr;
}

// ---------------------------------------------------------------- "turn a number into a knob" must not change the sound

std::vector<float> phrase (Episode& e, Rig& r);

void numberKnob (Episode& e, Rig& r, Rng& g, bool threaded)
{
    auto& p = *r.p;
    const auto before = threaded ? std::string() : (p.pollHostParams(), stateOf (p));
    // A load from a host thread waits for the next edit. It goes first, so that the plan is made for the sound it is run on.
    p.beginEdit();
    const juce::ScopeGuard end { [&p] { p.endEdit(); } };
    const auto& doc = p.session().document();
    if (doc.slots.empty())
        return;
    const auto& slot = doc.slots[static_cast<size_t> (g.below (static_cast<int> (doc.slots.size())))];
    const auto numbers = static_cast<int> (sqn::scanFormula (slot.formula).literals.size());
    if (numbers == 0)
        return;
    const auto plan = sqn::planNumberKnob (doc, slot.id, g.below (numbers));
    if (! plan.command)
        return;
    const auto result = p.execute (*plan.command);
    if (! result.ok)
    {
        e.fail ("number-to-knob-refused", r.sound + ": the planned command fails" + (result.errors.empty() ? std::string() : ": " + result.errors[0].code + " " + result.errors[0].message)
                                              + (threaded ? " (threaded)" : "") + ", number " + plan.number + " to k" + std::to_string (plan.knob + 1) + " in " + plan.formula);
        return;
    }
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.knobs;
    }
    // Held keys keep playing through the change in this instance; the promise about the sound is checked on two fresh ones.
    const auto& st = p.session().status();
    if (threaded || g.chance (0.5) || ! st.published || ! st.slots.empty() || ! st.patch.empty() || ! st.nodes.empty()
        || r.setting (sqn::Setting::StartPhase) >= 0.5)
        return;
    const auto after = stateOf (p);
    std::vector<float> sound[2];
    int i = 0;
    for (const auto* state : { &before, &after })
    {
        Rig fresh;
        fresh.sr = r.sr;
        fresh.p->prepareToPlay (fresh.sr, 4096);
        fresh.p->setStateInformation (state->data(), static_cast<int> (state->size()));
        fresh.sound = r.sound.str();
        sound[i++] = phrase (e, fresh);
    }
    if (e.failed)
        return;
    float diff = 0.0f;
    for (size_t k = 0; k < std::min (sound[0].size(), sound[1].size()); ++k)
        diff = std::max (diff, std::abs (sound[0][k] - sound[1][k]));
    if (diff > 1.0e-4f)
    {
        keepState (before);
        e.fail ("number-to-knob-changes-the-sound", r.sound + ": difference " + std::to_string (diff) + ", number " + plan.number + " in " + plan.formula);
    }
}

// ---------------------------------------------------------------- the operations of the script

enum class Op
{
    Sound, Dice, Notes, NotesOff, Flood, Pedal, Bend, Controllers, Formula, Slots, UndoRedo, Params, Automation, Settings, Voices,
    Macros, Nodes, Bypass, Rate, Transport, State, Panic, Settle, SoundCheck, Preview, Program, Knob, Count
};
extern const char* const kOpNames[] = { "sound", "dice", "notes", "notesOff", "flood", "pedal", "bend", "controllers", "formula", "slots",
                                 "undoRedo", "params", "automation", "settings", "voices", "macros", "nodes", "bypass", "rate",
                                 "transport", "state", "panic", "settle", "soundCheck", "preview", "program", "knob" };
const int kOpWeights[] = { 9, 3, 14, 10, 3, 4, 3, 3, 10, 6, 7, 7, 9, 7, 6, 4, 3, 3, 3, 6, 5, 1, 4, 2, 1, 2, 6 };
static_assert (std::size (kOpNames) == static_cast<size_t> (Op::Count) && std::size (kOpWeights) == static_cast<size_t> (Op::Count));

Op pickOp (Rng& g)
{
    int total = 0;
    for (int w : kOpWeights)
        total += w;
    int x = g.below (total);
    for (size_t i = 0; i < std::size (kOpWeights); ++i)
        if ((x -= kOpWeights[i]) < 0)
            return static_cast<Op> (i);
    return Op::Notes;
}

void markEdited (Rig& r)
{
    if (! r.sound.has (" edited"))
        r.sound += " edited";
}

sqn::SlotId someSlot (Rig& r, Rng& g)
{
    const auto& s = r.p->session().document().slots;
    return s.empty() ? 0 : s[static_cast<size_t> (g.below (static_cast<int> (s.size())))].id;
}

std::string someFormula (sqn::Role role, const std::string& old, Rng& g)
{
    const auto& all = pool().formulas;
    std::vector<const std::string*> fitting;
    for (const auto& [r, f] : all)
        if (r == role)
            fitting.push_back (&f);
    const std::string other = fitting.empty() ? all[static_cast<size_t> (g.below (static_cast<int> (all.size())))].second
                                              : *fitting[static_cast<size_t> (g.below (static_cast<int> (fitting.size())))];
    static const char* const tails[] = { " * k3", " + m1", " / 0", " * 1000000.0", " - 1000000.0", " * sin(t_off)", " + noise(1000.0)",
                                         " * gate", " + delay(x, 0.05)", " + integ(1.0)", " ^ -1.0", " * beat", " + morph1", " * exp(t_off)" };
    switch (g.below (8))
    {
        case 0: return old.substr (0, old.size() / 2);                             // half typed
        case 1: return "(" + old + ")" + tails[g.below (static_cast<int> (std::size (tails)))];
        case 2: return "(" + other + ") * (" + old + ")";
        case 3: return other;
        case 4: return other + tails[g.below (static_cast<int> (std::size (tails)))];
        case 5: return "(" + old + ") + (" + other + ")";
        case 6: return old;
        default: return other;
    }
}

void runOp (Episode& e, Rig& r, Op op, Rng& g, bool threaded)
{
    r.lastOp = kOpNames[static_cast<int> (op)];
    r.blocksSinceOp = 0;
    auto& p = *r.p;
    const auto& doc = p.session().document();
    const int where = g.below (1000);
    switch (op)
    {
        case Op::Sound:
        {
            const auto& [name, d] = pool().sounds[static_cast<size_t> (g.below (static_cast<int> (pool().sounds.size())))];
            r.sound = name;
            p.beginEdit();
            if (g.chance (0.3))
                p.load (d);
            else
                p.presets().loadSound (d);
            p.endEdit();
            break;
        }
        case Op::Program:
        {
            const int n = g.below (static_cast<int> (sqn::programPresetIds().size()) + 3);
            p.setCurrentProgram (n);
            if (const auto* entry = sqn::programPreset (n))
                r.sound = "preset " + std::string (entry->name);
            break;
        }
        case Op::Dice:
        {
            auto& dice = p.dice();
            const auto type = sqn::kDiceTypes[g.below (sqn::kDiceTypeCount)];
            const auto mode = g.chance (0.3) ? sqn::DiceMode::Mutate : sqn::DiceMode::New;
            const uint64_t seed = g.next() & sqn::kDiceSeedMask;
            dice.setType (type);
            dice.setStrength (mode, g.chance (0.2) ? (g.chance (0.5) ? 0 : 100) : g.below (101));
            dice.enterSeed (juce::String (sqn::formatDiceSeed (seed)));
            dice.setType (type);
            dice.roll (mode);
            const auto until = juce::Time::getMillisecondCounter() + 120000;
            while (dice.rolling() && juce::Time::getMillisecondCounter() < until)
            {
                juce::Thread::sleep (1);
                dice.poll();
                progress.fetch_add (1, std::memory_order_relaxed);
            }
            if (dice.rolling())
                e.fail ("dice-does-not-finish", "type " + std::to_string (static_cast<int> (type)) + " seed " + sqn::formatDiceSeed (seed));
            const auto message = dice.takeMessage();
            const bool refused = message.has_value();
            if (refused && opt.verbose)
                std::printf ("    throw refused: %s %s\n", message->code.c_str(), message->message.c_str());
            {
                const std::lock_guard<std::mutex> l (totals.lock);
                ++totals.dice;
                totals.diceRefused += refused ? 1 : 0;
            }
            if (! refused)
                r.sound = "dice " + std::to_string (static_cast<int> (type)) + " " + sqn::formatDiceSeed (seed);
            break;
        }
        case Op::Notes:
            for (int i = 0, n = g.range (1, 4); i < n; ++i)
                r.noteOn (g.chance (0.05) ? g.range (0, 127) : g.range (24, 96), g.edge (0.01f, 1.0f), std::min (999, where + i * g.below (3) * 100));
            break;
        case Op::NotesOff:
            for (const int n : r.down())
                if (g.chance (0.6))
                    r.noteOff (n, where);
            if (g.chance (0.1))
                r.noteOff (g.range (0, 127), where);  // a note off without a note on
            break;
        case Op::Flood:
            for (int i = 0, n = g.range (20, 600); i < n; ++i)
            {
                const int note_ = g.range (0, 127), at = g.below (1000);
                if (g.chance (0.6))
                    r.noteOn (note_, g.edge (0.01f, 1.0f), at);
                else if (const auto down = r.down(); ! down.empty())
                    r.noteOff (down[static_cast<size_t> (g.below (static_cast<int> (down.size())))], at);
                else
                    r.noteOff (note_, at);
                if (g.chance (0.05))
                    r.send (juce::MidiMessage::noteOn (1, note_, static_cast<juce::uint8> (0)), at);
            }
            break;
        case Op::Pedal: r.send (juce::MidiMessage::controllerEvent (1, 64, g.chance (0.5) ? 0 : g.range (0, 127)), where); break;
        case Op::Bend: r.send (juce::MidiMessage::pitchWheel (1, juce::roundToInt (g.edge (0.0f, 16383.0f))), where); break;
        case Op::Controllers:
        {
            static const int numbers[] = { 1, 1, 120, 121, 123, 7, 11, 74 };
            r.send (juce::MidiMessage::controllerEvent (1, numbers[g.below (8)], g.below (128)), where);
            if (g.chance (0.2))
                r.send (juce::MidiMessage::allNotesOff (1), where);
            break;
        }
        case Op::Formula:
        {
            const auto id = someSlot (r, g);
            const int i = doc.slotIndex (id);
            if (i < 0)
                break;
            const auto& s = doc.slots[static_cast<size_t> (i)];
            const auto text = someFormula (s.role, s.formula, g);
            p.execute (sqn::makeFormulaEdit (doc, id, text));
            markEdited (r);
            break;
        }
        case Op::Slots:
        {
            const auto id = someSlot (r, g);
            const int count = static_cast<int> (doc.slots.size());
            switch (g.below (8))
            {
                case 0:
                {
                    sqn::SlotDoc s;
                    s.role = static_cast<sqn::Role> (g.below (7));
                    s.formula = someFormula (s.role, "0.5", g);
                    p.execute (sqn::AddSlot { 0, g.below (count + 1), s });
                    break;
                }
                case 1: p.execute (sqn::RemoveSlot { id }); break;
                case 2: p.execute (sqn::MoveSlot { id, g.below (std::max (1, count)) }); break;
                case 3: p.execute (sqn::SetRole { id, static_cast<sqn::Role> (g.below (7)) }); break;
                case 4: p.execute (sqn::SetSlotOption { id, sqn::SlotOption::Oversample, std::array { 0, 1, 2, 4, 8 }[static_cast<size_t> (g.below (5))] }); break;
                case 5: p.execute (sqn::SetSlotOption { id, sqn::SlotOption::Adaa, g.below (2) }); break;
                case 6: p.execute (sqn::SetSlotOption { id, sqn::SlotOption::Bypass, g.below (2) }); break;
                default:
                    p.execute (sqn::SetSlotOption { id, sqn::SlotOption::PitchSource, static_cast<int> (g.chance (0.3) ? 0 : someSlot (r, g)) });
                    break;
            }
            markEdited (r);
            break;
        }
        case Op::UndoRedo:
            for (int i = 0, n = g.range (1, g.chance (0.1) ? 40 : 4); i < n; ++i)
            {
                if (g.chance (0.65))
                    p.undo();
                else
                    p.redo();
                if (g.chance (0.3) && ! threaded)
                    render (e, r, 0.002, g);
            }
            markEdited (r);
            break;
        case Op::Params:
        {
            const bool drag = g.chance (0.4);
            if (drag)
                p.beginEdit();
            for (int i = 0, n = g.range (1, 12); i < n; ++i)
            {
                const auto kind = static_cast<sqn::ParamKind> (g.below (5));
                const int count = kind == sqn::ParamKind::Knob ? (g.chance (0.8) ? 8 : sqn::kNumKnobs)
                                  : kind == sqn::ParamKind::Macro ? sqn::kNumMacros : kind == sqn::ParamKind::Morph ? sqn::kNumMorphs : 1;
                const int index = g.below (count);
                float v = g.edge (0.0f, 1.0f);
                if (kind == sqn::ParamKind::Knob)
                {
                    const auto& k = doc.knobs[static_cast<size_t> (index)];
                    if (g.chance (0.08))
                    {
                        const float lim = std::array { 1.0f, 100.0f, 20000.0f, sqn::kMaxKnobAbs }[static_cast<size_t> (g.below (4))];
                        p.execute (sqn::SetParamRange { kind, index, -lim, lim, g.edge (-lim, lim), std::nullopt });
                        markEdited (r);
                        continue;
                    }
                    v = g.edge (k.min, k.max);
                }
                p.execute (sqn::SetParam { kind, index, v });
            }
            if (drag)
                p.endEdit();
            break;
        }
        case Op::Automation:
        {
            const auto& hp = p.hostParams();
            for (int i = 0, n = g.range (1, 30); i < n; ++i)
                static_cast<juce::AudioProcessorParameter*> (hp[static_cast<size_t> (g.below (static_cast<int> (hp.size())))])->setValue (g.edge (0.0f, 1.0f));
            break;
        }
        case Op::Settings:
        {
            const auto s = static_cast<sqn::Setting> (g.below (sqn::kSettingCount));
            const auto& info = sqn::settingInfo (s);
            p.execute (sqn::SetSetting { s, static_cast<double> (g.edge (static_cast<float> (info.min), static_cast<float> (info.max))) });
            break;
        }
        case Op::Voices:
            p.execute (sqn::SetSetting { sqn::Setting::VoiceMode, static_cast<double> (g.below (3)) });
            if (g.chance (0.5))
                p.execute (sqn::SetSetting { sqn::Setting::Polyphony, static_cast<double> (g.chance (0.4) ? 32 : g.range (1, 32)) });
            if (g.chance (0.4))
                p.execute (sqn::SetSetting { sqn::Setting::Unison, static_cast<double> (g.range (1, 8)) });
            if (g.chance (0.3))
                p.execute (sqn::SetSetting { sqn::Setting::GlideTime, static_cast<double> (g.edge (0.0f, 2.0f)) });
            if (g.chance (0.2))
                p.execute (sqn::SetSetting { sqn::Setting::PitchBendRange, static_cast<double> (g.range (0, 24)) });
            break;
        case Op::Macros:
            switch (g.below (6))
            {
                case 0: p.execute (sqn::BindMacro { g.below (8), g.below (8), g.edge (-2.0f, 2.0f), g.edge (-2.0f, 2.0f) }); break;
                case 1: p.execute (sqn::UnbindMacro { g.below (8) }); break;
                case 2:
                {
                    const int fx = g.below (sqn::kFxCount);
                    const auto& info = sqn::fxInfo (static_cast<sqn::Fx> (fx));
                    const auto lo = static_cast<float> (info.min), hi = static_cast<float> (info.max);
                    p.execute (sqn::BindEffectMacro { fx, g.below (8), g.edge (lo, hi), g.edge (lo, hi) });
                    break;
                }
                case 3: p.execute (sqn::UnbindEffectMacro { g.below (sqn::kFxCount) }); break;
                case 4: p.execute (sqn::BindResonanceMacro { g.below (8), g.edge (0.0f, 1.0f), g.edge (0.0f, 1.0f) }); break;
                default: p.execute (sqn::UnbindResonanceMacro {}); break;
            }
            break;
        case Op::Nodes:
        {
            const auto input = [&] (int below)
            {
                sqn::NodeInputDoc in;
                in.morph = below > 0 && g.chance (0.2);
                in.ref = in.morph ? static_cast<uint32_t> (g.range (1, below)) : someSlot (r, g);
                return in;
            };
            if (g.chance (0.65))
            {
                const int i = g.below (sqn::kNumMorphs);
                auto m = doc.morphs[static_cast<size_t> (i)];
                m.present = g.chance (0.85);
                m.a = input (i);
                m.b = input (i);
                m.method = g.chance (0.3) ? sqn::NodeMethod::Params : sqn::NodeMethod::Crossfade;
                m.mix = static_cast<sqn::MixKind> (g.below (3));
                m.control = g.chance (0.3) ? someFormula (sqn::Role::Amp, "0.5", g) : std::string();
                p.execute (sqn::SetMorph { i, m });
            }
            else
            {
                auto xy = doc.xy;
                xy.corners = g.chance (0.8);
                for (auto& c : xy.corner)
                    c = xy.corners ? input (sqn::kNumMorphs) : sqn::NodeInputDoc {};
                xy.mix = static_cast<sqn::MixKind> (g.below (3));
                p.execute (sqn::SetXy { xy });
            }
            markEdited (r);
            break;
        }
        case Op::Bypass:
            if (! threaded)
                render (e, r, 0.05, g, true);
            break;
        case Op::Rate:
        {
            static const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
            const std::lock_guard<std::mutex> host (r.audio);
            r.sr = rates[g.chance (0.6) ? g.below (2) : g.below (6)];
            r.fixedBlock = g.chance (0.4) ? 0 : std::array { 1, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096 }[static_cast<size_t> (g.below (10))];
            r.recentNs = 0.0;
            p.prepareToPlay (r.sr, 4096);
            break;
        }
        case Op::Transport:
        {
            const std::lock_guard<std::mutex> host (r.audio);
            auto& h = r.head;
            switch (g.below (6))
            {
                case 0: h.playing = ! h.playing; break;
                case 1: h.ppq = g.chance (0.2) ? -g.unit() * 16.0 : g.unit() * (g.chance (0.1) ? 1.0e7 : 512.0); break;
                case 2: h.looping = true; h.loopStart = g.range (0, 16); h.loopEnd = h.loopStart + std::array { 0.0625, 1.0, 4.0, 16.0 }[static_cast<size_t> (g.below (4))]; h.ppq = h.loopStart; break;
                case 3: h.bpm = g.chance (0.2) ? (g.chance (0.5) ? 1.0 : 999.0) : 20.0 + g.unit() * 280.0; break;
                case 4: h.have = ! h.have; break;
                default: h.num = g.range (1, 15); h.den = 1 << g.below (5); break;
            }
            break;
        }
        case Op::State:
        {
            p.pollHostParams();
            const auto state = stateOf (p);
            if (! sqn::parsePatch (state).ok)
            {
                keepState (state);
                e.fail ("saved-state-unreadable", r.sound.str());
                break;
            }
            auto& other = *e.rigs[static_cast<size_t> (g.below (static_cast<int> (e.rigs.size())))];
            if (g.chance (0.5))
            {
                other.p->setStateInformation (state.data(), static_cast<int> (state.size()));
                other.sound = r.sound.str();
                if (! threaded && stateOf (*other.p) != state)
                    e.fail ("state-not-stable", r.sound + ": save after load gives other bytes");
                const std::lock_guard<std::mutex> l (totals.lock);
                ++totals.stateChecks;
            }
            else if (! threaded && g.chance (0.2))  // with threads a save in between would rightly hand back the damaged bytes
            {
                // A damaged project: the sound stays and the bytes are handed back unchanged until the next edit.
                const auto broken = state.substr (0, static_cast<size_t> (g.range (1, static_cast<int> (state.size()) / 2)));
                other.p->setStateInformation (broken.data(), static_cast<int> (broken.size()));
                if (stateOf (*other.p) != broken)
                    e.fail ("damaged-state-not-kept", r.sound.str());
                other.p->setStateInformation (state.data(), static_cast<int> (state.size()));
                other.sound = r.sound.str();
            }
            break;
        }
        case Op::Panic:
            if (g.chance (0.5))
                p.panic();
            else
                p.reset();
            r.allUp();
            break;
        case Op::Settle:
            if (! threaded)
                settle (e, r, g);
            break;
        case Op::SoundCheck:
            if (! threaded)
                soundCheck (e, r, g);
            break;
        case Op::Preview:
        {
            const auto& [name, d] = pool().sounds[static_cast<size_t> (g.below (static_cast<int> (pool().sounds.size())))];
            if (g.chance (0.8))
                p.startPreview (d, g.range (24, 72), g.unit());
            else
                p.stopPreview();
            break;
        }
        case Op::Knob:
            numberKnob (e, r, g, threaded);
            break;
        case Op::Count: break;
    }
}

// ---------------------------------------------------------------- the three kinds of episode

void stepOnce (Episode& e, int step, bool threaded)
{
    Rng g (mix64 (e.seed ^ mix64 (static_cast<uint64_t> (step) + 1)));
    auto& r = *e.rigs[static_cast<size_t> (g.below (static_cast<int> (e.rigs.size())))];
    const auto op = pickOp (g);
    e.step = step;
    currentStep = step;
    if (opt.verbose)
        std::printf ("  step %d %s  [%s, %.0f Hz]\n", step, kOpNames[static_cast<int> (op)], r.sound.str().c_str(), r.sr);
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.ops[kOpNames[static_cast<int> (op)]];
        ++totals.steps;
    }
    if (! threaded)
        r.p->pollHostParams();
    runOp (e, r, op, g, threaded);
    if (threaded)
    {
        idle (g.range (1, 4));
        return;
    }
    // Play on: mostly a few blocks, sometimes a long stretch.
    render (e, r, g.chance (0.05) ? 1.0 : g.unit() * g.unit() * 0.15, g);
    for (auto& other : e.rigs)  // the others run on as well
        if (other.get() != &r && g.chance (0.5))
            renderBlock (e, *other, blockSize (*other, g), false);
    r.p->pollHostParams();
    idle();
}

struct Plan
{
    Mode mode;
    int steps = 0, instances = 1;
};

Plan planFor (uint64_t seed, Mode mode)
{
    Rng g (mix64 (seed));
    Plan p { mode };
    p.instances = g.chance (0.6) ? 1 : g.range (2, 4);
    p.steps = mode == Mode::Sweep ? static_cast<int> (pool().sounds.size()) + 24
              : mode == Mode::Threads ? g.range (60, 250)
                                      : (g.chance (0.08) ? g.range (500, 1200) : g.range (40, 220));
    if (mode == Mode::Sweep)
        p.instances = 1;
    return p;
}

// One step of the sweep: every sound in turn, then throws of every type, each played, held, released and reloaded.
void sweepStep (Episode& e, int step)
{
    Rng g (mix64 (e.seed ^ mix64 (static_cast<uint64_t> (step) + 1)));
    auto& r = *e.rigs.front();
    e.step = step;
    currentStep = step;
    {
        const std::lock_guard<std::mutex> l (totals.lock);
        ++totals.sweeps;
        ++totals.steps;
    }
    runOp (e, r, Op::Rate, g, false);
    if (r.fixedBlock > 0 && r.fixedBlock < 32)
        r.fixedBlock = 64;
    const int sounds = static_cast<int> (pool().sounds.size());
    if (step < sounds)
    {
        const auto& [name, d] = pool().sounds[static_cast<size_t> (step)];
        r.sound = name;
        r.p->presets().loadSound (d);
    }
    else
    {
        r.p->presets().loadSound (pool().sounds[static_cast<size_t> (g.below (sounds))].second);
        runOp (e, r, Op::Dice, g, false);
    }
    if (opt.verbose)
        std::printf ("  step %d %s\n", step, r.sound.str().c_str());
    r.p->takeSoundReport();
    for (int i = 0, n = g.range (1, 5); i < n; ++i)
        r.noteOn (g.range (24, 84), g.uniform (0.3f, 1.0f), i * 100);
    render (e, r, 0.4, g);
    if (g.chance (0.5))
        runOp (e, r, Op::Voices, g, false);
    runOp (e, r, Op::Flood, g, false);
    render (e, r, 0.3, g);
    if (const auto report = r.p->takeSoundReport(); report.badMask != 0)
        note ("a slot computed NaN or infinity (played as 0): " + r.sound);
    soundCheck (e, r, g);
    idle();
}

void threadedRun (Episode& e, const std::vector<int>& steps)
{
    std::atomic<bool> stop { false };
    std::vector<std::thread> threads;
    for (size_t i = 0; i < e.rigs.size(); ++i)
        threads.emplace_back ([&e, &stop, i]
        {
            auto& r = *e.rigs[i];
            Rng g (mix64 (e.seed + 1000 + i));
            std::set<int> held;
            while (! stop && ! e.failed)
            {
                {
                    const std::lock_guard<std::mutex> l (r.keys);
                    if (g.chance (0.08))
                    {
                        const int n = g.range (24, 96);
                        if (held.insert (n).second)
                            r.pending.emplace_back (g.below (1000), juce::MidiMessage::noteOn (1, n, g.uniform (0.05f, 1.0f)));
                    }
                    if (! held.empty() && g.chance (0.07))
                    {
                        r.pending.emplace_back (g.below (1000), juce::MidiMessage::noteOff (1, *held.begin()));
                        held.erase (held.begin());
                    }
                }
                int n = 0;
                {
                    const std::lock_guard<std::mutex> l (r.audio);
                    n = blockSize (r, g);
                }
                renderBlock (e, r, n, true, g.chance (0.002));
                std::this_thread::sleep_for (std::chrono::microseconds (g.below (200)));
            }
        });
    // A thread of the host: automation, saving, loading, program changes, reset.
    threads.emplace_back ([&e, &stop]
    {
        Rng g (mix64 (e.seed + 2000));
        while (! stop && ! e.failed)
        {
            auto& r = *e.rigs[static_cast<size_t> (g.below (static_cast<int> (e.rigs.size())))];
            const auto& hp = r.p->hostParams();
            switch (g.below (10))
            {
                case 0:
                {
                    const auto s = stateOf (*r.p);
                    if (const auto parsed = sqn::parsePatch (s); ! parsed.ok)
                    {
                        keepState (s);
                        e.fail ("saved-state-unreadable", "while playing, from a host thread: " + parsed.errors[0].code);
                    }
                    else if (g.chance (0.3))
                        r.p->setStateInformation (s.data(), static_cast<int> (s.size()));
                    break;
                }
                case 1:
                    if (g.chance (0.1))
                        r.p->setCurrentProgram (g.range (1, static_cast<int> (sqn::programPresetIds().size())));
                    break;
                case 2:
                    if (g.chance (0.1))
                        r.p->reset();
                    break;
                case 3:
                    r.p->getTailLengthSeconds();
                    r.p->takePeak();
                    r.p->takeSoundReport();
                    juce::ignoreUnused (r.p->loadMeter().read(), r.p->loadMeter().blocks(), r.p->midiActivity().last());
                    break;
                default:
                    for (int i = 0; i < 4; ++i)
                        static_cast<juce::AudioProcessorParameter*> (hp[static_cast<size_t> (g.below (static_cast<int> (hp.size())))])->setValue (g.edge (0.0f, 1.0f));
                    break;
            }
            std::this_thread::sleep_for (std::chrono::microseconds (500 + g.below (3000)));
        }
    });
    for (const int s : steps)
    {
        if (e.failed)
            break;
        stepOnce (e, s, true);
        e.ran.push_back (s);
    }
    stop = true;
    std::atomic<bool> joined { false };
    std::thread join ([&] { for (auto& t : threads) t.join(); joined = true; });
    while (! joined)
        idle (2);  // a load from the host thread waits for the message thread
    join.join();
    // Whatever the threads played is unknown to the rig: all keys up, then silence and the same-sound check.
    for (auto& r : e.rigs)
    {
        if (e.failed)
            break;
        r->sound += " after threads";
        renderBlock (e, *r, 512, false);  // what was sent and not yet played goes first: a note on must not land behind its off
        for (int n = 0; n < 128; ++n)
            r->send (juce::MidiMessage::noteOff (1, n));
        Rng g (mix64 (e.seed + 3000));
        renderBlock (e, *r, 512, false);
        soundCheck (e, *r, g);
    }
}

struct Outcome
{
    bool failed = false;
    Failure failure;
    std::vector<uint64_t> hashes;
    std::vector<int> ran;
};

Outcome runEpisode (uint64_t seed, Mode mode, const std::set<int>& keep)
{
    currentSeed = seed;
    const auto plan = planFor (seed, mode);
    Episode e { seed, mode, {}, {}, {}, {}, {}, {} };
    for (int i = 0; i < plan.instances; ++i)
        e.rigs.push_back (std::make_unique<Rig>());
    std::vector<int> steps;
    for (int i = 0; i < plan.steps; ++i)
        if (keep.empty() || keep.count (i) > 0)
            steps.push_back (i);
    if (mode == Mode::Threads)
        threadedRun (e, steps);
    else
    {
        for (const int s : steps)
        {
            if (mode == Mode::Sweep)
                sweepStep (e, s);
            else
                stepOnce (e, s, false);
            e.ran.push_back (s);
            if (opt.verbose)
                for (auto& r : e.rigs)
                {
                    const auto state = stateOf (*r->p);
                    std::printf ("    bits %016llx state %016llx\n", (unsigned long long) r->hash,
                                 (unsigned long long) std::hash<std::string>() (state));
                    if (s == opt.dump)
                        std::printf ("%s\n", state.c_str());
                }
            if (e.failed)
                break;
        }
        // At the end everything has to come to rest and the state has to load back.
        for (auto& r : e.rigs)
        {
            if (e.failed)
                break;
            e.step = plan.steps;
            Rng g (mix64 (seed + 3000));
            soundCheck (e, *r, g);
        }
    }
    Outcome o;
    o.failed = e.failed;
    o.failure = e.failure;
    o.ran = e.ran;
    for (auto& r : e.rigs)
        o.hashes.push_back (r->hash);
    e.rigs.clear();
    idle (5);  // what was posted for the instances that are gone
    return o;
}

std::string command (uint64_t seed, Mode mode, const std::vector<int>& keep = {})
{
    std::ostringstream s;
    s << "sqn_endurance --mode " << modeName (mode) << " --episode " << seed << (opt.german ? " --german" : "");
    if (! keep.empty())
    {
        s << " --keep ";
        for (size_t i = 0; i < keep.size(); ++i)
            s << (i ? "," : "") << keep[i];
    }
    return s.str();
}

// Delta debugging on the step list: leave out ever smaller pieces as long as the same kind of failure stays.
std::vector<int> minimise (uint64_t seed, Mode mode, std::vector<int> steps, const std::string& kind)
{
    const auto until = juce::Time::getMillisecondCounter() + 180000;
    for (size_t chunk = std::max<size_t> (1, steps.size() / 2); chunk > 0 && juce::Time::getMillisecondCounter() < until; chunk /= 2)
        for (size_t i = 0; i < steps.size() && steps.size() > 1 && juce::Time::getMillisecondCounter() < until;)
        {
            auto shorter = steps;
            shorter.erase (shorter.begin() + static_cast<std::ptrdiff_t> (i),
                           shorter.begin() + static_cast<std::ptrdiff_t> (std::min (shorter.size(), i + chunk)));
            if (! shorter.empty())
            {
                const auto o = runEpisode (seed, mode, std::set<int> (shorter.begin(), shorter.end()));
                if (o.failed && o.failure.kind == kind)
                {
                    steps = shorter;
                    continue;
                }
            }
            i += chunk;
        }
    return steps;
}

bool parse (int argc, char** argv)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        const auto value = [&] { return i + 1 < argc ? std::string (argv[++i]) : std::string(); };
        if (a == "--seed") opt.seed = std::strtoull (value().c_str(), nullptr, 10);
        else if (a == "--episodes") opt.episodes = std::atoi (value().c_str());
        else if (a == "--seconds") opt.seconds = std::atof (value().c_str());
        else if (a == "--mode") opt.mode = value();
        else if (a == "--episode") { opt.episode = std::strtoull (value().c_str(), nullptr, 10); opt.haveEpisode = true; }
        else if (a == "--keep")
        {
            std::istringstream s (value());
            for (std::string x; std::getline (s, x, ',');)
                opt.keep.insert (std::atoi (x.c_str()));
        }
        else if (a == "--no-twin") opt.twin = false;
        else if (a == "--german") opt.german = true;
        else if (a == "--dump") opt.dump = std::atoi (value().c_str());
        else if (a == "--minimise") opt.minimise = true;
        else if (a == "--verbose") opt.verbose = true;
        else if (a == "--smoke") opt.smoke = true;
        else return false;
    }
    return opt.mode == "mixed" || opt.mode == "single" || opt.mode == "threads" || opt.mode == "sweep";
}

void report (const std::vector<Memory>& memory, double wall)
{
    std::printf ("\n==== summary\nepisodes %llu (run twice and compared: %llu), steps %llu, sweep steps %llu, blocks %llu, audio %.0f s in %.0f s wall\n",
                 (unsigned long long) totals.episodes, (unsigned long long) totals.twins, (unsigned long long) totals.steps,
                 (unsigned long long) totals.sweeps, (unsigned long long) totals.blocks, totals.audioSeconds, wall);
    std::printf ("silence checks %llu, state round trips %llu, same-sound comparisons %llu, throws %llu (refused %llu), ringing by formula %llu\n",
                 (unsigned long long) totals.settles, (unsigned long long) totals.stateChecks, (unsigned long long) totals.soundChecks,
                 (unsigned long long) totals.dice, (unsigned long long) totals.diceRefused, (unsigned long long) totals.ringing);
    std::printf ("reloaded sounds that differ in single samples (below -40 dB) %llu, the loudest %.1f dB\n", (unsigned long long) totals.edges,
                 totals.worstEdgeDb);
    std::printf ("numbers turned into knobs %llu, comparison runs under a German locale %llu%s\n", (unsigned long long) totals.knobs,
                 (unsigned long long) totals.germanTwins, opt.german ? ", the whole run under a German locale" : "");
    std::printf ("largest mean of a block of 2048+ samples %.3f, largest sample with the limiter off %.3g\n", totals.maxDc, totals.maxAbsUnlimited);
    std::printf ("operations:");
    for (const auto& [name, n] : totals.ops)
        std::printf (" %s=%llu", name.c_str(), (unsigned long long) n);
    std::printf ("\nblocks (64+ samples) slower than real time: %llu\n", (unsigned long long) totals.overloads);
    for (const auto* list : { &totals.byLoad, &totals.calm, &totals.byRatio })
    {
        std::printf (list == &totals.byLoad ? "worst blocks by load (CPU time / block length):\n"
                     : list == &totals.calm ? "worst blocks by load without the first block of a note flood:\n"
                                            : "worst blocks against their neighbours (without note floods):\n");
        for (const auto& b : *list)
            std::printf ("  load %.2f  %.0f us  x%.1f  n=%d sr=%.0f  episode %llu step %d  %s\n", b.load, b.micros, b.ratio, b.samples,
                         b.sampleRate, (unsigned long long) b.seed, b.step, b.what.c_str());
    }
    // Memory after each episode (all its instances are gone). The first tenth (at least 5) is warm-up.
    const size_t warm = std::min (memory.size() / 2, std::max<size_t> (5, memory.size() / 10));
    if (kSanitizer)
        std::printf ("memory: not judged in a sanitizer build (its own heap bookkeeping grows)\n");
    else if (memory.size() > warm + 7)
    {
        const size_t n = memory.size() - warm, parts = 8;
        std::printf ("memory after warm-up, 8 equal parts of %zu episodes (median heap MB / rss MB):\n ", n);
        std::vector<double> heap;
        for (size_t p = 0; p < parts; ++p)
        {
            std::vector<double> h, r;
            for (size_t i = warm + p * n / parts; i < warm + (p + 1) * n / parts; ++i)
            {
                h.push_back (memory[i].heapMb);
                r.push_back (memory[i].rssMb);
            }
            std::sort (h.begin(), h.end());
            std::sort (r.begin(), r.end());
            heap.push_back (h.empty() ? 0.0 : h[h.size() / 2]);
            std::printf (" %.2f/%.0f", heap.back(), r.empty() ? 0.0 : r[r.size() / 2]);
        }
        int rises = 0;
        for (size_t p = 1; p < parts; ++p)
            rises += heap[p] > heap[p - 1] + 0.05 ? 1 : 0;
        const double growth = heap.back() - heap.front();
        std::printf ("\n  heap growth from the first to the last part: %.2f MB, parts that rose: %d of 7\n", growth, rises);
        if (growth > 4.0 && rises >= 5)
        {
            ++totals.failures["memory-growth"];
            std::printf ("FAIL memory-growth: %.2f MB over %zu episodes  (sqn_endurance --seed %llu --episodes %zu)\n", growth, n,
                         (unsigned long long) opt.seed, memory.size());
        }
    }
    else
        std::printf ("memory: too few episodes for a curve (%zu)\n", memory.size());
    for (const auto& [s, n] : totals.notes)
        std::printf ("note (%d times): %s\n", n, s.c_str());
    if (totals.failures.empty())
        std::printf ("RESULT ok\n");
    for (const auto& [kind, n] : totals.failures)
        std::printf ("RESULT FAIL %s (%d)\n", kind.c_str(), n);
}
}  // namespace

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IOLBF, BUFSIZ);
    juce::ScopedJuceInitialiser_GUI gui;
    if (! parse (argc, argv) || std::getenv ("SQN_USER_DIR") == nullptr)
    {
        std::printf ("usage: SQN_USER_DIR=<own folder> sqn_endurance [--seed N] [--episodes N] [--seconds S] [--mode mixed|single|threads|sweep]\n"
                     "                     [--episode E] [--keep a,b,c] [--no-twin] [--minimise] [--smoke] [--verbose]\n");
        return 2;
    }
    if (opt.smoke)
    {
        opt.episodes = 3;
        opt.seconds = 10.0;
    }

    // A deadlock or an endless loop is a finding too.
    std::atomic<bool> finished { false };
    std::thread watchdog ([&]
    {
        uint64_t last = 0;
        int still = 0;
        while (! finished)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (250));
            const auto now = progress.load();
            still = now == last ? still + 1 : 0;
            last = now;
            if (still > 4 * 300)
            {
                std::printf ("FAIL no-progress for 300 s: episode %llu step %d\n", (unsigned long long) currentSeed.load(), currentStep.load());
                std::fflush (stdout);
                std::abort();
            }
        }
    });

    if (opt.german && ! useLocale (true))
    {
        std::printf ("no German locale on this system\n");
        return 2;
    }
    pool();
    std::vector<Memory> memory;
    memory.reserve (200000);
    const auto start = std::chrono::steady_clock::now();
    const auto wall = [&] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(); };
    const int episodes = opt.haveEpisode ? 1 : opt.episodes;
    for (int i = 0; i < episodes && (opt.haveEpisode || wall() < opt.seconds); ++i)
    {
        const uint64_t seed = opt.haveEpisode ? opt.episode : mix64 (opt.seed * 1000003ull + static_cast<uint64_t> (i));
        Mode mode = opt.mode == "threads" ? Mode::Threads : opt.mode == "sweep" ? Mode::Sweep : Mode::Single;
        if (opt.mode == "mixed")
            mode = i % 12 == 0 ? Mode::Sweep : (i % 3 == 2 ? Mode::Threads : Mode::Single);
        if (opt.smoke)
            mode = i == 0 ? Mode::Single : i == 1 ? Mode::Threads : Mode::Single;
        const double before = wall();
        auto out = runEpisode (seed, mode, opt.keep);
        bool twinDone = false;
        if (! out.failed && mode != Mode::Threads && opt.twin && (opt.haveEpisode || i % 4 == 1))
        {
            // Every other comparison run under the other locale: the bits have to be the same there too.
            const bool german = totals.twins % 2 == 0 && useLocale (true);
            const auto again = runEpisode (seed, mode, opt.keep);
            useLocale (opt.german);
            twinDone = true;
            totals.germanTwins += german ? 1 : 0;
            if (again.failed)
                out = again;
            else if (again.hashes != out.hashes)
            {
                out.failed = true;
                out.failure = { "not-reproducible", german ? "the second run, under a German locale, gives other output bits" : "the second run gives other output bits", out.ran.empty() ? 0 : out.ran.back() };
            }
        }
        ++totals.episodes;
        totals.twins += twinDone ? 1 : 0;
        if (out.failed)
        {
            ++totals.failures[out.failure.kind];
            std::printf ("FAIL %s: %s\n  seed %llu step %d\n  repeat: %s\n", out.failure.kind.c_str(), out.failure.detail.c_str(),
                         (unsigned long long) seed, out.failure.step, command (seed, mode, {}).c_str());
            if (opt.minimise && mode != Mode::Threads && totals.failures[out.failure.kind] <= 2 && out.failure.kind != "not-reproducible")
            {
                const auto shortest = minimise (seed, mode, out.ran, out.failure.kind);
                std::printf ("  shortest: %s\n", command (seed, mode, shortest).c_str());
            }
        }
        const auto m = memoryNow();
        memory.push_back (m);
        std::printf ("episode %d %s seed %llu steps %zu %.1f s  heap %.2f MB rss %.0f MB  total %.0f s\n", i, modeName (mode),
                     (unsigned long long) seed, out.ran.size(), wall() - before, m.heapMb, m.rssMb, wall());
    }
    finished = true;
    watchdog.join();
    report (memory, wall());
    return totals.failures.empty() ? 0 : 1;
}
