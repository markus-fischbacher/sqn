#include "sqn/preview.h"

#include <algorithm>
#include <cmath>

namespace sqn {

PreviewPlayer::PreviewPlayer() = default;
PreviewPlayer::~PreviewPlayer() = default;

void PreviewPlayer::prepare(double sampleRate) {
    const std::lock_guard<std::mutex> lock(control_);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    if (engine_) {
        engine_->synth.prepare(sampleRate_);
        engine_->session.setSampleRate(sampleRate_);
    }
    // Whatever was asked for before is over.
    seen_ = request_.load(std::memory_order_acquire);
    finished_.store(static_cast<uint32_t>(seen_ >> 8), std::memory_order_release);
    pending_ = active_ = released_ = dirty_ = false;
    flush_ = 0;
}

bool PreviewPlayer::start(Document d, int note, double holdSeconds, double masterGainDb, double bpm) {
    const std::lock_guard<std::mutex> lock(control_);
    if (!engine_) {
        engine_ = std::make_unique<Engine>();
        engine_->synth.prepare(sampleRate_);
        engine_->session.setBlockLibrary(nullptr);  // the preview patch carries its copies; nothing is typed here
        engine_->synth.attachExchange(&engine_->exchange);
        engine_->session.setSynth(&engine_->synth);
    }
    engine_->exchange.collectGarbage();
    const Setting master = Setting::MasterGainDb;
    d.settings[static_cast<size_t>(master)] = std::min(masterGainDb, kMaxMasterGainDb);
    d.settings[static_cast<size_t>(Setting::Polyphony)] = std::min(d.setting(Setting::Polyphony), static_cast<double>(kPolyphony));
    d.settings[static_cast<size_t>(Setting::Limiter)] = 1.0;  // whatever the sound says: the preview keeps its limiter
    d.settings[static_cast<size_t>(Setting::LimiterCeilingDb)] = std::min(d.setting(Setting::LimiterCeilingDb), -1.0);
    const float ceiling = static_cast<float>(std::pow(10.0, d.setting(Setting::LimiterCeilingDb) / 20.0));
    engine_->session.load(std::move(d));
    if (!engine_->session.status().ok()) return false;
    ceiling_.store(ceiling, std::memory_order_relaxed);
    holdSeconds_.store(std::clamp(holdSeconds, 0.05, 30.0), std::memory_order_relaxed);
    bpm_.store(bpm >= 1.0 && bpm <= 999.0 ? bpm : 120.0, std::memory_order_relaxed);
    audio_.store(engine_.get(), std::memory_order_release);
    const uint32_t serial = serial_.fetch_add(1, std::memory_order_relaxed) + 1;
    request_.store(static_cast<uint64_t>(serial) << 8 | static_cast<uint32_t>(std::clamp(note, 0, 127)), std::memory_order_release);
    return true;
}

void PreviewPlayer::stop() {
    const uint32_t serial = serial_.fetch_add(1, std::memory_order_relaxed) + 1;
    request_.store(static_cast<uint64_t>(serial) << 8 | kStopNote, std::memory_order_release);
}

bool PreviewPlayer::playing() const {
    const uint64_t r = request_.load(std::memory_order_acquire);
    return r != 0 && (r & 0xff) != kStopNote && finished_.load(std::memory_order_acquire) != static_cast<uint32_t>(r >> 8);
}

void PreviewPlayer::collectGarbage() {
    const std::lock_guard<std::mutex> lock(control_);
    if (engine_) engine_->exchange.collectGarbage();
}

void PreviewPlayer::beginFlush(bool audible) noexcept {
    Engine* e = audio_.load(std::memory_order_acquire);
    if (!e) return;
    e->synth.requestPanic();
    flush_ = std::max<int64_t>(1, static_cast<int64_t>(kFlushSeconds * sampleRate_));
    audible_ = audible;
    active_ = true;
}

void PreviewPlayer::abort() noexcept {
    const uint64_t r = request_.load(std::memory_order_acquire);
    if (r != seen_) seen_ = r;
    else if (!active_ && !pending_) return;
    // Notes or tails may be left in the engine: the next preview fades them out unheard first.
    dirty_ = dirty_ || active_;
    pending_ = active_ = false;
    flush_ = 0;
    finished_.store(static_cast<uint32_t>(seen_ >> 8), std::memory_order_release);
}

void PreviewPlayer::mix(float* left, float* right, int n) noexcept {
    const uint64_t r = request_.load(std::memory_order_acquire);
    if (r != seen_) {
        seen_ = r;
        note_ = static_cast<int>(r & 0xff);
        if (note_ == static_cast<int>(kStopNote)) {
            pending_ = false;
            if (active_) {
                if (flush_ == 0) beginFlush(true);
            } else {
                finished_.store(static_cast<uint32_t>(r >> 8), std::memory_order_release);
            }
        } else {
            pending_ = true;
            if (dirty_) dirty_ = false, beginFlush(false);
        }
    }
    if (!active_ && !pending_) return;
    Engine* e = audio_.load(std::memory_order_acquire);
    if (!e) return;
    Synth& synth = e->synth;
    const float ceiling = ceiling_.load(std::memory_order_relaxed);
    for (int done = 0; done < n;) {
        int m = std::min(kChunk, n - done);
        MidiEvent events[2];
        int numEvents = 0;
        if (pending_ && flush_ == 0) {
            synth.allSoundOff();  // a preview that was still sounding yields (2 ms), no key of it stays held
            MidiEvent& on = events[numEvents++];
            on.type = MidiEvent::Type::NoteOn;
            on.note = note_;
            on.value = 0.8f;
            pending_ = false;
            active_ = audible_ = true;
            released_ = false;
            t_ = 0;
            tail_ = -1;
            hold_ = static_cast<int64_t>(holdSeconds_.load(std::memory_order_relaxed) * sampleRate_);
        }
        if (!active_) break;
        if (flush_ > 0) m = static_cast<int>(std::min<int64_t>(m, flush_));
        else if (!released_ && hold_ - t_ < m) {
            MidiEvent& off = events[numEvents++];
            off.type = MidiEvent::Type::NoteOff;
            off.note = note_;
            off.offset = static_cast<int>(std::max<int64_t>(0, hold_ - t_));
            released_ = true;
        }
        // Its own transport, so it plays while the host stands still; every preview starts at beat 0.
        HostInfo host;
        host.tempoKnown = host.positionKnown = host.playing = true;
        host.bpm = bpm_.load(std::memory_order_relaxed);
        host.beatPosition = static_cast<double>(t_) * host.bpm / 60.0 / sampleRate_;
        synth.process(l_.data(), r_.data(), m, &host, events, numEvents);
        t_ += m;
        if (audible_)
            for (int i = 0; i < m; ++i) {
                float& a = left[done + i];
                float& b = right[done + i];
                a = std::clamp(a + l_[static_cast<size_t>(i)], std::min(a, -ceiling), std::max(a, ceiling));
                b = std::clamp(b + r_[static_cast<size_t>(i)], std::min(b, -ceiling), std::max(b, ceiling));
            }
        done += m;
        if (flush_ > 0) {
            if ((flush_ -= m) == 0) {
                active_ = false;
                audible_ = true;
                if (!pending_) finished_.store(static_cast<uint32_t>(seen_ >> 8), std::memory_order_release);
            }
        } else if (released_) {
            if (tail_ < 0 && synth.activeVoices() == 0) tail_ = static_cast<int64_t>(synth.effectsTailSeconds() * sampleRate_);
            else if (tail_ > 0) tail_ = std::max<int64_t>(0, tail_ - m);
            if (tail_ == 0 || t_ > hold_ + static_cast<int64_t>(kMaxTailSeconds * sampleRate_)) beginFlush(true);
        }
    }
}

}  // namespace sqn
