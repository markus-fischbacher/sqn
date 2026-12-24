// SPDX-License-Identifier: AGPL-3.0-only
// Tests of the standalone app's pure logic: key mapping, tap tempo, MIDI learn map, transport, WAV writer, recorder (plain C++, no JUCE).
#include <cmath>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <thread>
#if !defined(_WIN32)
#include <sys/resource.h>
#endif

#include "AppTransport.h"
#include "KeyMap.h"
#include "MidiLearnMap.h"
#include "Recorder.h"
#include "TapTempo.h"
#include "WavWriter.h"
#define SQN_ROWCOVER_NAME "sqn_app_logic_tests"
#define SQN_ROWCOVER_COUNTERS checks, failures
#include "row_cover.h"

using namespace sqn::app;

static int checks = 0, failures = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static std::string tmp(const char* name) { return (std::filesystem::temp_directory_path() / name).string(); }
static std::vector<uint8_t> slurp(const std::string& p)
{
    std::ifstream f(p, std::ios::binary);
    return { std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>() };
}
static uint32_t rd32(const std::vector<uint8_t>& v, size_t at) { return v[at] | (v[at + 1] << 8) | (v[at + 2] << 16) | (static_cast<uint32_t>(v[at + 3]) << 24); }
static int32_t rd24(const std::vector<uint8_t>& v, size_t at)
{
    int32_t x = v[at] | (v[at + 1] << 8) | (v[at + 2] << 16);
    return (x & 0x800000) ? x - 0x1000000 : x;
}

static void keyTests()
{
    // the layout of the spec: A..L white, W E T Z U black
    CHECK(semitoneForKey('a') == 0 && semitoneForKey('s') == 2 && semitoneForKey('d') == 4 && semitoneForKey('f') == 5);
    CHECK(semitoneForKey('g') == 7 && semitoneForKey('h') == 9 && semitoneForKey('j') == 11 && semitoneForKey('k') == 12 && semitoneForKey('l') == 14);
    CHECK(semitoneForKey('w') == 1 && semitoneForKey('e') == 3 && semitoneForKey('t') == 6 && semitoneForKey('z') == 8 && semitoneForKey('u') == 10);
    CHECK(semitoneForKey('y') == -1 && semitoneForKey('x') == -1 && semitoneForKey(' ') == -1 && semitoneForKey('q') == -1 && semitoneForKey('A') == -1);

    ComputerKeys k;
    std::vector<NoteEvent> ev;
    CHECK(k.keyDown('a', ev) && ev.size() == 1 && ev[0].on && ev[0].note == 60);
    ev.clear();
    CHECK(k.keyDown('a', ev) && ev.empty());  // key repeat: swallowed, no second note
    CHECK(k.keyDown('w', ev) && ev.size() == 1 && ev[0].note == 61);
    ev.clear();
    // octave: X up, Y down; the held A keeps the note it started
    CHECK(k.keyDown('x', ev) && ev.empty() && k.octave() == 1);
    CHECK(k.keyDown('x', ev) && k.octave() == 1);  // repeat of X does not move again
    CHECK(k.keyUp('x', ev));
    CHECK(k.keyUp('a', ev) && ev.size() == 1 && !ev[0].on && ev[0].note == 60);
    ev.clear();
    CHECK(k.keyDown('a', ev) && ev[0].note == 72);
    ev.clear();
    CHECK(k.keyUp('a', ev) && ev[0].note == 72 && !ev[0].on);
    ev.clear();
    for (int i = 0; i < 10; ++i)
    {
        k.keyDown('x', ev);
        k.keyUp('x', ev);
    }
    CHECK(k.octave() == kMaxOctave);
    for (int i = 0; i < 20; ++i)
    {
        k.keyDown('y', ev);
        k.keyUp('y', ev);
    }
    CHECK(k.octave() == -kMaxOctave);
    ev.clear();
    CHECK(k.keyDown('l', ev) && ev[0].note >= 0 && ev[0].note <= 127);
    // switching the keyboard off releases what is held and swallows nothing
    ev.clear();
    k.setEnabled(false, ev);
    CHECK(ev.size() == 2 && !ev[0].on && !ev[1].on);  // W and L are still down
    ev.clear();
    CHECK(!k.keyDown('a', ev) && ev.empty());
    k.setEnabled(true, ev);
    k.setOctave(0);
    k.keyDown('a', ev);
    k.keyDown('s', ev);
    ev.clear();
    k.releaseAll(ev);
    CHECK(ev.size() == 2 && !ev[0].on && !ev[1].on && k.heldKeys().empty());
    // extreme octave never leaves 0..127
    k.setOctave(4);
    ev.clear();
    k.keyDown('p', ev);
    CHECK(ev[0].note <= 127);
}

static void tapTests()
{
    TapTempo t;
    CHECK(t.tap(10.0) == 0.0);
    CHECK(std::fabs(t.tap(10.5) - 120.0) < 1e-9);
    CHECK(std::fabs(t.tap(11.0) - 120.0) < 1e-9);
    CHECK(std::fabs(t.tap(11.6) - (60.0 / (1.6 / 3.0))) < 1e-9);  // the average of all three intervals
    // a pause starts a new series
    CHECK(t.tap(20.0) == 0.0);
    CHECK(std::fabs(t.tap(20.4) - 150.0) < 1e-9);
    // only the last five taps count
    TapTempo u;
    double bpm = 0;
    for (int i = 0; i < 4; ++i)
        u.tap(i * 1.0);  // 60 BPM
    for (int i = 0; i < 6; ++i)
        bpm = u.tap(4.0 + i * 0.5);  // then 120 BPM: the old taps are forgotten
    CHECK(std::fabs(bpm - 120.0) < 1e-9);
    // limits
    TapTempo v;
    v.tap(0.0);
    CHECK(v.tap(0.05) == TapTempo::kMaxBpm);
    TapTempo w;
    w.tap(0.0);
    CHECK(std::fabs(w.tap(1.9) - 60.0 / 1.9) < 1e-9);  // 31.6 BPM is inside the limits
    TapTempo x;
    x.tap(1.0);
    CHECK(x.tap(1.0) == 0.0);  // the same time twice is no interval
    // a clock that goes back starts again
    TapTempo y;
    y.tap(5.0);
    CHECK(y.tap(4.0) == 0.0);
}

static void learnTests()
{
    CHECK(isLearnableController(1) && isLearnableController(74) && isLearnableController(21));
    CHECK(!isLearnableController(64) && !isLearnableController(120) && !isLearnableController(123) && !isLearnableController(-1) && !isLearnableController(0) && !isLearnableController(128));
    MidiLearnMap m;
    m.assign(21, "m1");
    m.assign(74, "k3");
    CHECK(m.ccFor("m1") == 21 && m.ccFor("k3") == 74 && m.ccFor("zz") == -1);
    CHECK(m.paramFor(21) != nullptr && *m.paramFor(21) == "m1" && m.paramFor(22) == nullptr);
    m.assign(22, "m1");  // the parameter listens to one controller only
    CHECK(m.ccFor("m1") == 22 && m.paramFor(21) == nullptr);
    m.assign(74, "m2");  // a controller moves one parameter only
    CHECK(*m.paramFor(74) == "m2" && m.ccFor("k3") == -1);
    m.assign(64, "m3");  // sustain is not learnable
    CHECK(m.ccFor("m3") == -1);
    CHECK(m.serialize() == "22=m1,74=m2");
    const auto back = MidiLearnMap::parse(m.serialize());
    CHECK(back.size() == 2 && back.ccFor("m1") == 22 && back.ccFor("m2") == 74);
    const auto junk = MidiLearnMap::parse("x=m1,,5=,=k1,300=m1,12=a b,9=ok_1,9=also,abc");
    CHECK(junk.size() == 1 && *junk.paramFor(9) == "also");
    CHECK(MidiLearnMap::parse("").size() == 0);
    m.clearParam("m1");
    CHECK(m.size() == 1);
    m.clearAll();
    CHECK(m.size() == 0);

    MidiLearn l;
    std::string id;
    float norm = -1;
    CHECK(l.onController(21, 64, id, norm) == MidiLearn::Result::Ignored);
    l.startLearn("m4");
    CHECK(l.isLearning());
    CHECK(l.onController(64, 127, id, norm) == MidiLearn::Result::Ignored && l.isLearning());  // the pedal cannot be learned
    CHECK(l.onController(21, 127, id, norm) == MidiLearn::Result::Learned && id == "m4" && norm == 1.0f && !l.isLearning());
    CHECK(l.lastLearnedCc() == 21 && l.lastLearnedParam() == "m4" && l.changeCount() == 1);
    CHECK(l.onController(21, 0, id, norm) == MidiLearn::Result::Moved && id == "m4" && norm == 0.0f);
    CHECK(l.onController(22, 0, id, norm) == MidiLearn::Result::Ignored);
    l.startLearn("m5");
    l.cancelLearn();
    CHECK(!l.isLearning() && l.onController(30, 5, id, norm) == MidiLearn::Result::Ignored);
}

static void transportTests()
{
    AppTransport t;
    auto b = t.take();
    CHECK(b.bpm == 120.0 && b.playing && !b.restart);  // the app opens running
    CHECK(t.running());
    t.setBpm(90.0);
    t.start();
    b = t.take();
    CHECK(b.bpm == 90.0 && b.playing && b.restart);
    b = t.take();
    CHECK(b.playing && !b.restart);  // the restart is one block only
    t.stop();
    b = t.take();
    CHECK(!b.playing && !b.restart);  // stopped: the processor holds `beat` (HostInfo::holdBeat)
    CHECK(!t.running());
    b = t.take();
    CHECK(!b.playing && !b.restart);  // stays stopped for any number of blocks
    t.start();
    b = t.take();
    CHECK(b.playing && b.restart);  // Start resets to 0 (one block)
    t.start();
    t.start();
    CHECK(t.take().restart && !t.take().restart);
    t.setBpm(5.0);
    CHECK(t.bpm() == AppTransport::kMinBpm);
    t.setBpm(900.0);
    CHECK(t.bpm() == AppTransport::kMaxBpm);
}

static void wavTests()
{
    CHECK(WavWriter::toInt24(0.0f) == 0 && WavWriter::toInt24(1.0f) == 8388607 && WavWriter::toInt24(-1.0f) == -8388607);
    CHECK(WavWriter::toInt24(2.5f) == 8388607 && WavWriter::toInt24(-9.0f) == -8388607);  // clamped
    CHECK(WavWriter::toInt24(std::nanf("")) == 0);
    CHECK(WavWriter::toInt24(0.5f) == 4194304 || WavWriter::toInt24(0.5f) == 4194303);

    const auto h = WavWriter::makeHeader(48000, 2, 600);
    CHECK(std::memcmp(h.data(), "RIFF", 4) == 0 && std::memcmp(h.data() + 8, "WAVEfmt ", 8) == 0 && std::memcmp(h.data() + 36, "data", 4) == 0);
    std::vector<uint8_t> hv(h.begin(), h.end());
    CHECK(rd32(hv, 4) == 36 + 600 && rd32(hv, 16) == 16 && hv[20] == 1 && hv[22] == 2 && rd32(hv, 24) == 48000);
    CHECK(rd32(hv, 28) == 48000u * 6 && hv[32] == 6 && hv[34] == 24 && rd32(hv, 40) == 600);

    const auto path = tmp("sqn_wav_test.wav");
    {
        WavWriter w;
        CHECK(!w.open("/nonexistent-dir-sqn/x.wav", 48000, 2));
        CHECK(!w.open(path, 0, 2));
        CHECK(w.open(path, 44100, 2));
        const float data[8] = { 0.0f, 1.0f, -1.0f, 0.5f, -0.5f, 0.25f, 3.0f, -3.0f };  // 4 frames
        CHECK(w.write(data, 4));
        CHECK(w.write(data, 0));
        CHECK(w.close() == 4);
    }
    const auto v = slurp(path);
    CHECK(v.size() == 44 + 4 * 2 * 3);
    CHECK(rd32(v, 4) == v.size() - 8 && rd32(v, 40) == 24 && rd32(v, 24) == 44100);
    CHECK(rd24(v, 44) == 0 && rd24(v, 47) == 8388607 && rd24(v, 50) == -8388607);
    CHECK(rd24(v, 62) == 8388607 && rd24(v, 65) == -8388607);
    std::filesystem::remove(path);
}

static void recorderTests()
{
    const auto path = tmp("sqn_rec_test.wav");
    std::filesystem::remove(path);
    Recorder r;
    CHECK(!r.isRecording());
    float l[512], rr[512];
    for (int i = 0; i < 512; ++i)
    {
        l[i] = std::sin(0.05f * static_cast<float>(i)) * 0.5f;
        rr[i] = -l[i];
    }
    r.push(l, rr, 512);  // not recording: ignored
    CHECK(r.stop() == 0);
    CHECK(!r.start("/nonexistent-dir-sqn/x.wav", 48000) && !r.isRecording());
    CHECK(r.start(path, 48000) && r.isRecording());
    CHECK(!r.start(path, 48000));  // already running
    const int blocks = 300;
    for (int b = 0; b < blocks; ++b)
    {
        r.push(l, rr, 512);
        if (b % 16 == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    const uint64_t frames = r.stop();
    CHECK(!r.isRecording() && !r.failed());
    CHECK(frames + r.droppedFrames() == static_cast<uint64_t>(blocks) * 512);
    CHECK(r.droppedFrames() == 0);
    const auto v = slurp(path);
    CHECK(v.size() == 44 + frames * 6);
    CHECK(rd32(v, 40) == frames * 6 && rd32(v, 24) == 48000);
    // the first frames are the signal, both channels, 24 bit
    bool same = true;
    for (int i = 0; i < 512; ++i)
        same = same && rd24(v, 44 + static_cast<size_t>(i) * 6) == WavWriter::toInt24(l[i]) && rd24(v, 44 + static_cast<size_t>(i) * 6 + 3) == WavWriter::toInt24(rr[i]);
    CHECK(same);
    // a second recording starts clean
    CHECK(r.start(path, 44100));
    r.push(l, rr, 100);
    CHECK(r.stop() == 100);
    CHECK(slurp(path).size() == 44 + 600);
    // requestStop from the audio side
    CHECK(r.start(path, 48000));
    r.requestStop();
    CHECK(!r.isRecording());
    r.push(l, rr, 100);  // ignored
    CHECK(r.stop() == 0);
    // a ring that cannot keep up drops whole blocks and says so
    Recorder q;
    CHECK(q.start(path, 48000));
    std::vector<float> big(Recorder::kRingFrames, 0.1f);
    q.push(big.data(), big.data(), static_cast<int>(Recorder::kRingFrames));
    q.push(big.data(), big.data(), 1000);
    q.stop();
    CHECK(q.droppedFrames() + q.framesWritten() >= 1000);
#if !defined(_WIN32)
    // A disk that is full only when the last bytes leave the buffer: the recording is cut, and it must say so.
    {
        struct rlimit old {};
        getrlimit(RLIMIT_FSIZE, &old);
        auto* const handler = std::signal(SIGXFSZ, SIG_IGN);  // the write then fails like on a full disk
        const struct rlimit small { 1000, old.rlim_max };
        setrlimit(RLIMIT_FSIZE, &small);
        Recorder full;
        CHECK(full.start(path, 48000));
        full.push(l, rr, 300);  // 1800 bytes: less than the stream buffers, so only close() writes them
        full.stop();
        setrlimit(RLIMIT_FSIZE, &old);
        std::signal(SIGXFSZ, handler);
        CHECK(full.failed());
    }
#endif
    std::filesystem::remove(path);
}

int main()
{
    SQN_COVERS ("P2-6.7");
    keyTests();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-6.11");
    tapTests();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-6.12", "P2-6.13");
    learnTests();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-6.10");
    transportTests();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-6.15");
    wavTests();
    SQN_COVERS_END ();
    SQN_COVERS ("P2-6.15", "P2-6.17");
    recorderTests();
    SQN_COVERS_END ();
    std::printf("app logic tests: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
