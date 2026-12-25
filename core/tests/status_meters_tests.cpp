// The CPU meter and the MIDI lamp's data (sqn/status_meters.h).
#include <cmath>
#include <cstdio>

#include "sqn/status_meters.h"

namespace {
int failures = 0, checks = 0;
#define CHECK(c) \
    do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

bool near(float a, float b, float tolerance = 0.005f) { return std::fabs(a - b) <= tolerance; }

void run(sqn::LoadMeter& m, double load, double seconds, double block = 0.01) {
    for (int i = 0; i < static_cast<int>(seconds / block + 0.5); ++i) m.add(load * block, block);
}

void loadTests() {
    sqn::LoadMeter m;
    CHECK(m.read().average == 0.0f && m.read().peak == 0.0f && m.blocks() == 0);

    // The first blocks after prepare do not count.
    for (int i = 0; i < sqn::LoadMeter::kWarmUpBlocks; ++i) m.add(0.05, 0.01);
    CHECK(m.read().peak == 0.0f);
    CHECK(m.blocks() == static_cast<uint32_t>(sqn::LoadMeter::kWarmUpBlocks));

    run(m, 0.2, 5.0);
    CHECK(near(m.read().average, 0.2f));
    CHECK(near(m.read().peak, 0.2f));

    // One slow block: the peak shows it at once, the average hardly moves.
    m.add(0.9 * 0.01, 0.01);
    CHECK(near(m.read().peak, 0.9f));
    CHECK(m.read().average < 0.23f);
    // held for at least 2.5 s, gone after 3 s
    run(m, 0.2, 2.4);
    CHECK(near(m.read().peak, 0.9f));
    run(m, 0.2, 0.7);
    CHECK(near(m.read().peak, 0.2f));

    // Smoothing follows audio time, not the number of blocks.
    sqn::LoadMeter small, large;
    for (auto* x : {&small, &large})
        for (int i = 0; i < sqn::LoadMeter::kWarmUpBlocks; ++i) x->add(0.0, 0.01);
    run(small, 0.5, 0.64, 0.00133);
    run(large, 0.5, 0.64, 0.02133);
    CHECK(near(small.read().average, large.read().average, 0.02f));
    CHECK(small.read().average > 0.3f && small.read().average < 0.45f);  // 1 - exp(-0.64/0.5) = 0.72 of 0.5

    // Nonsense in: ignored or capped.
    const auto before = m.blocks();
    m.add(1.0, 0.0);
    m.add(-1.0, 0.01);
    CHECK(m.blocks() == before);
    m.add(1000.0, 0.01);
    CHECK(near(m.read().peak, sqn::LoadMeter::kMaxLoad));

    m.reset();
    CHECK(m.read().average == 0.0f && m.read().peak == 0.0f);

    // The scope measures, and an offline render does not count.
    sqn::LoadMeter s;
    { sqn::LoadMeter::Scope off(s, 480, 48000.0, false); }
    { sqn::LoadMeter::Scope noRate(s, 480, 0.0, true); }
    { sqn::LoadMeter::Scope noSamples(s, 0, 48000.0, true); }
    CHECK(s.blocks() == 0);
    { sqn::LoadMeter::Scope on(s, 480, 48000.0, true); }
    CHECK(s.blocks() == 1);
}

void midiTests() {
    using Kind = sqn::MidiActivity::Kind;
    sqn::MidiActivity a;
    CHECK(a.last().kind == Kind::None && a.last().count == 0);
    const auto see = [&a](int b0, int b1, int b2, int size = 3) {
        const uint8_t bytes[3] = {static_cast<uint8_t>(b0), static_cast<uint8_t>(b1), static_cast<uint8_t>(b2)};
        a.see(bytes, size);
    };
    see(0x80, 60, 0);    // note off
    see(0x90, 60, 0);    // note off written as note on
    see(0xb0, 123, 0);   // all notes off (a host stop)
    see(0xb0, 120, 0);   // all sound off
    see(0xf8, 0, 0, 1);  // clock
    see(0xfe, 0, 0, 1);  // active sensing
    see(0xd0, 40, 0, 2);  // channel pressure
    see(0xa0, 60, 40);    // poly pressure
    a.see(nullptr, 3);
    CHECK(a.last().count == 0);

    see(0x92, 60, 100);
    auto m = a.last();
    CHECK(m.kind == Kind::Note && m.channel == 3 && m.data1 == 60 && m.data2 == 100 && m.count == 1);
    see(0x82, 60, 0);  // letting the key go keeps the note
    CHECK(a.last().count == 1);
    see(0xbf, 1, 64);
    m = a.last();
    CHECK(m.kind == Kind::Controller && m.channel == 16 && m.data1 == 1 && m.data2 == 64 && m.count == 2);
    see(0xe0, 0, 80);
    CHECK(a.last().kind == Kind::PitchBend && a.last().channel == 1 && a.last().count == 3);
    see(0xc9, 5, 0, 2);
    m = a.last();
    CHECK(m.kind == Kind::Program && m.channel == 10 && m.data1 == 5 && m.count == 4);

    sqn::MidiActivity other;  // no shared state
    CHECK(other.last().count == 0);
}
}  // namespace

int main() {
    loadTests();
    midiTests();
    std::printf("status meters: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
