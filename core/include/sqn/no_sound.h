// "Why is there no sound?" (docs/SPEC-oberflaeche-v1.0.md, "Kein Ton?").
//
// The engine measures, per process() call, up to which stage of the signal path anything audible arrived (SoundReport). The monitor
// below collects these reports from the first note that stayed silent until something sounds again, and names the first stage that
// swallowed the signal. It names a cause only if a measurement or the document proves it; otherwise the answer is Unknown.
//
// SoundReport and the flags are filled by the audio thread (engine.h, relaxed atomics); SilenceMonitor belongs to the UI thread.
#pragma once

#include <cstdint>

namespace sqn {

// "Audible" means above -60 dBFS, the floor of the level meter.
inline constexpr float kAudibleLevel = 1.0e-3f;

namespace heard {
inline constexpr uint32_t kNoteOn = 1u << 0;    // a note-on arrived
inline constexpr uint32_t kVoice = 1u << 1;     // a voice was rendered (voices that only fade out do not count)
inline constexpr uint32_t kSignal = 1u << 2;    // the signal slot (last Osc/Shaper) delivered something
inline constexpr uint32_t kFiltered = 1u << 3;  // ... and it came through the filter
inline constexpr uint32_t kGated = 1u << 4;     // ... and through the gate
inline constexpr uint32_t kAmpOpen = 1u << 5;   // the Amp slot (1 without one) was above zero
inline constexpr uint32_t kAfterAmp = 1u << 6;  // ... and the voice still carried something after it
inline constexpr uint32_t kMix = 1u << 7;       // voices and effects, before the master
inline constexpr uint32_t kOutput = 1u << 8;    // what leaves the plug-in
}  // namespace heard

struct SoundReport {
    uint32_t flags = 0;     // heard::*
    uint32_t oscMask = 0;   // bit s: Osc slot s delivered something
    uint32_t badMask = 0;   // bit s: slot s computed NaN or infinity (the engine plays 0 there)
    uint64_t samples = 0;   // samples rendered
};

// What the monitor needs to know about the patch: positions in the slot list (0-based), -1 = the patch has no such slot.
struct SoundChain {
    int signalSlot = -1, filterSlot = -1, gateSlot = -1, ampSlot = -1, firstOscSlot = -1;
    bool signalIsOsc = true;
    uint32_t oscMask = 0;      // the Osc slots
    uint32_t bypassMask = 0;   // the slots that are switched off
    bool masterOff = false;    // the master is all the way down
    bool masterVeryLow = false;
};

enum class NoSoundCause : uint8_t { Master, OscOff, OscSilent, ShaperSilent, Filter, Gate, Amp, BadNumber, Unknown };

struct NoSound {
    NoSoundCause cause = NoSoundCause::Unknown;
    int slot = -1;  // the slot the cause is about (0-based), -1 = none
};

class SilenceMonitor {
public:
    // How long it stays silent after a note before the hint appears. Longer if this document has already sounded: a pattern may
    // pause, and it must not be called broken for that.
    static constexpr double kSilentSeconds = 4.0, kSilentAfterSoundSeconds = 15.0;

    // Takes one report. `revision` is the document's (Session::revision): after a change everything is measured afresh.
    void update(const SoundReport& r, double sampleRate, uint64_t revision) {
        if (revision != revision_) {
            revision_ = revision;
            heardSomething_ = false;
            endEpisode();
        }
        if (r.flags & heard::kNoteOn) noteSeen_ = true;
        if (r.flags & heard::kOutput) {
            heardSomething_ = true;
            endEpisode();
            return;
        }
        if (!active_ && !(r.flags & heard::kNoteOn)) return;  // nobody is playing
        active_ = true;
        sum_.flags |= r.flags;
        sum_.oscMask |= r.oscMask;
        sum_.badMask |= r.badMask;
        if (sampleRate > 0.0) seconds_ += static_cast<double>(r.samples) / sampleRate;
    }

    // Notes were played and nothing has sounded for long enough: the interface says so without being asked.
    // `revision` is the document's now: right after a change the old measurement does not count, even before the next update().
    bool hint(uint64_t revision) const {
        return revision == revision_ && active_ && seconds_ >= (heardSomething_ ? kSilentAfterSoundSeconds : kSilentSeconds);
    }
    bool silentSinceNote() const { return active_; }  // a note arrived and nothing has sounded since
    bool noteSeen() const { return noteSeen_; }        // any note since the start
    bool heardSomething() const { return heardSomething_; }

    // The first stage that swallowed the signal.
    NoSound diagnose(const SoundChain& c) const {
        using N = NoSoundCause;
        if (c.masterOff) return {N::Master, -1};
        const uint32_t f = sum_.flags;
        if (!(f & heard::kVoice)) return {N::Unknown, -1};
        const auto at = [this](N cause, int slot) {
            return NoSound{slot >= 0 && (sum_.badMask >> slot & 1u) ? N::BadNumber : cause, slot};
        };
        if (!(f & heard::kSignal)) {
            if (c.firstOscSlot >= 0 && (sum_.oscMask & c.oscMask) == 0) {
                if ((c.bypassMask & c.oscMask) == c.oscMask) return {N::OscOff, c.firstOscSlot};
                return at(N::OscSilent, c.firstOscSlot);
            }
            if (!c.signalIsOsc) return at(N::ShaperSilent, c.signalSlot);
            return at(N::OscSilent, c.signalSlot);
        }
        if (!(f & heard::kFiltered) && c.filterSlot >= 0) return at(N::Filter, c.filterSlot);
        if (!(f & heard::kGated) && c.gateSlot >= 0) return at(N::Gate, c.gateSlot);
        if (!(f & heard::kAmpOpen) && c.ampSlot >= 0) return at(N::Amp, c.ampSlot);
        if ((f & heard::kMix) && c.masterVeryLow) return {N::Master, -1};
        return {N::Unknown, -1};
    }

private:
    void endEpisode() {
        active_ = false;
        seconds_ = 0.0;
        sum_ = {};
    }

    SoundReport sum_;
    double seconds_ = 0.0;
    uint64_t revision_ = 0;
    bool active_ = false, noteSeen_ = false, heardSomething_ = false;
};

}  // namespace sqn
