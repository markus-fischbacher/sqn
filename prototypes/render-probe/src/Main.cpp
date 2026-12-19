// SQN render probe (Phase 0): can the UI hold 60 frames per second?
//
// Draws a representative worst-case-ish UI (patch canvas with 8 slot nodes plus
// macro/morph/output nodes, cables in three line styles, 20 knobs, 8 per-slot
// waveform thumbnails, one big oscilloscope, a spectrum, text) and repaints the
// whole window every frame. Audio runs the real sqn interpreter (16 voices) and
// feeds the scopes through a lock-free FIFO. One run = one configuration; see
// README.md for the options and run_matrix.sh for the full matrix.

#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_opengl/juce_opengl.h>

#include <sys/resource.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>

#include "sqn/engine.h"
#include "sqn/patches.h"

namespace {

using namespace juce;

constexpr float kW = 960.0f, kH = 600.0f;  // design size in logical units
constexpr int kHistory = 4096;             // samples kept per channel for the scopes

const Colour kBg(0xff070b14), kPanel(0xff0d1424), kLine(0xff1e2a44), kText(0xffd7e3ff), kDim(0xff6f82a8),
    kCyan(0xff22e6ff), kMagenta(0xffff3dcb), kLime(0xff7cff4d), kAmber(0xffffb020);

struct Options {
    String path = "cg";  // sw | cg | gl
    double scale = 2.0;  // physical pixels per logical unit (100 % = 1, 150 % = 1.5, 200 % = 2)
    int width = 960, height = 600;
    double seconds = 30.0, warmup = 2.0, hz = 60.0;  // hz 0 = every display refresh
    String csv;
    bool audible = false, asyncCG = false;
};

double percentile(std::vector<double> v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, static_cast<size_t>(p * static_cast<double>(v.size())))];
}
double mean(const std::vector<double>& v) {
    double s = 0.0;
    for (double x : v) s += x;
    return v.empty() ? 0.0 : s / static_cast<double>(v.size());
}
double cpuSeconds() {
    rusage ru{};
    getrusage(RUSAGE_SELF, &ru);
    return static_cast<double>(ru.ru_utime.tv_sec + ru.ru_stime.tv_sec)
           + 1e-6 * static_cast<double>(ru.ru_utime.tv_usec + ru.ru_stime.tv_usec);
}
double nowMs() {
    return 1000.0 * static_cast<double>(Time::getHighResolutionTicks()) / static_cast<double>(Time::getHighResolutionTicksPerSecond());
}

// ---------------------------------------------------------------------------
// Audio: sqn synth, 16 voices of the pad patch, mix tapped into a FIFO.
// The audio thread never allocates, locks or waits.
class Audio final : public AudioIODeviceCallback {
public:
    explicit Audio(bool audible) : audible_(audible) {}

    void prepare(double sr) {
        sampleRate_ = sr;
        synth_.prepare(sr);
        auto result = sqn::compilePatch(sqn::padPatch());
        synth_.setPatch(std::move(result.patch));
        synth_.setPolyphony(16);
        scratchL_.assign(8192, 0.0f);
        scratchR_.assign(8192, 0.0f);
        noteAll();
    }

    int readHistory(float* dstL, float* dstR, int n) {  // consumer: drains FIFO into a ring on the UI side
        int s1, z1, s2, z2;
        fifo_.prepareToRead(n, s1, z1, s2, z2);
        int got = 0;
        for (auto [s, z] : {std::pair{s1, z1}, std::pair{s2, z2}}) {
            std::copy_n(&fifoL_[static_cast<size_t>(s)], z, dstL + got);
            std::copy_n(&fifoR_[static_cast<size_t>(s)], z, dstR + got);
            got += z;
        }
        fifo_.finishedRead(got);
        return got;
    }
    int available() const { return fifo_.getNumReady(); }
    float maxCallbackUs() const { return maxUs_.load(std::memory_order_relaxed); }
    int activeVoices() const { return voices_.load(std::memory_order_relaxed); }

    void audioDeviceAboutToStart(AudioIODevice* d) override { if (std::abs(d->getCurrentSampleRate() - sampleRate_) > 0.5) prepare(d->getCurrentSampleRate()); }
    void audioDeviceStopped() override {}

    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out, int numOut, int n,
                                          const AudioIODeviceCallbackContext&) override {
        const auto t0 = Time::getHighResolutionTicks();
        n = std::min(n, static_cast<int>(scratchL_.size()));
        if (samplesSinceNotes_ >= static_cast<int64_t>(3.0 * sampleRate_)) noteAll();  // keep all voices busy
        samplesSinceNotes_ += n;
        synth_.process(scratchL_.data(), scratchR_.data(), n);
        voices_.store(synth_.activeVoices(), std::memory_order_relaxed);

        int s1, z1, s2, z2;
        fifo_.prepareToWrite(n, s1, z1, s2, z2);  // if the UI is not draining, extra samples are dropped
        int at = 0;
        for (auto [s, z] : {std::pair{s1, z1}, std::pair{s2, z2}}) {
            std::copy_n(scratchL_.data() + at, z, &fifoL_[static_cast<size_t>(s)]);
            std::copy_n(scratchR_.data() + at, z, &fifoR_[static_cast<size_t>(s)]);
            at += z;
        }
        fifo_.finishedWrite(at);

        const float gain = audible_ ? 0.15f : 0.0f;
        for (int c = 0; c < numOut; ++c)
            for (int i = 0; i < n; ++i) out[c][i] = gain * (c == 0 ? scratchL_[static_cast<size_t>(i)] : scratchR_[static_cast<size_t>(i)]);

        const float us = 1e6f * static_cast<float>(Time::highResolutionTicksToSeconds(Time::getHighResolutionTicks() - t0));
        if (us > maxUs_.load(std::memory_order_relaxed)) maxUs_.store(us, std::memory_order_relaxed);
    }

private:
    void noteAll() {
        synth_.allNotesOff();
        for (int i = 0; i < 16; ++i) synth_.noteOn(40 + i * 3, 0.8f);
        samplesSinceNotes_ = 0;
    }

    bool audible_;
    double sampleRate_ = 0.0;
    sqn::Synth synth_;
    std::vector<float> scratchL_, scratchR_;
    std::array<float, 32768> fifoL_{}, fifoR_{};
    AbstractFifo fifo_{32768};
    int64_t samplesSinceNotes_ = 0;
    std::atomic<float> maxUs_{0.0f};
    std::atomic<int> voices_{0};
};

// ---------------------------------------------------------------------------
// The UI: one opaque component, repainted completely every frame (worst case).
class ProbeUI final : public Component {
public:
    ProbeUI(Audio& a, const Options& o) : audio_(a), opt_(o) {
        setOpaque(true);
        histL_.fill(0.0f);
        histR_.fill(0.0f);
        intervals_.reserve(1 << 18);
        paintMs_.reserve(1 << 18);
        buildGlow();
    }

    bool isRecording() const { return recording_.load(); }
    void startRecording() {
        cpu0_ = cpuSeconds();
        wall0_ = nowMs();
        recording_.store(true);
    }
    void stopRecording() {
        recording_.store(false);
        cpu1_ = cpuSeconds();
        wall1_ = nowMs();
    }
    // Call only after painting has stopped (GL context detached or message thread).
    void report(double displayHz, double backing) {
        const double period = opt_.hz > 0.0 ? 1000.0 / opt_.hz : std::max(1.0, percentile(intervals_, 0.5));
        int dropped = 0;
        for (double d : intervals_)
            if (d > 1.5 * period) dropped += static_cast<int>(std::lround(d / period)) - 1;
        const double wall = (wall1_ - wall0_) / 1000.0;
        const double fps = wall > 0 ? static_cast<double>(intervals_.size()) / wall : 0.0;
        const double cpu = 100.0 * (cpu1_ - cpu0_) / std::max(wall, 1e-9);
        const double iMean = mean(intervals_), iP99 = percentile(intervals_, 0.99), iMax = percentile(intervals_, 1.0);
        const double pMean = mean(paintMs_), pP99 = percentile(paintMs_, 0.99), pMax = percentile(paintMs_, 1.0);
        const bool pass = fps >= 59.0 && iP99 <= 1.5 * period && pP99 <= period;

        std::printf("\nrender probe  path=%s scale=%.2f (backing %.1f) size=%dx%d  display=%.0f Hz  target=%.0f Hz  %.1f s\n",
                    opt_.path.toRawUTF8(), opt_.scale, backing, opt_.width, opt_.height, displayHz, opt_.hz, wall);
        std::printf("  frames %zu  fps %.2f  dropped %d  cpu %.0f %% of one core  audio callback max %.0f us  voices %d\n",
                    intervals_.size(), fps, dropped, cpu, static_cast<double>(audio_.maxCallbackUs()), audio_.activeVoices());
        std::printf("  frame interval ms: mean %.2f  p99 %.2f  max %.2f\n", iMean, iP99, iMax);
        std::printf("  paint() ms:        mean %.2f  p99 %.2f  max %.2f\n", pMean, pP99, pMax);
        std::printf("  60 fps gate (fps>=59, p99 interval<=1.5 periods, p99 paint<=1 period; period %.1f ms): %s\n", period,
                    opt_.hz > 0.0 ? (pass ? "PASS" : "FAIL") : "n/a (uncapped run)");

        if (opt_.csv.isNotEmpty()) {
            File f(opt_.csv);
            const bool fresh = !f.existsAsFile();
            FileOutputStream out(f);
            if (out.openedOk()) {
                out.setPosition(f.getSize());
                if (fresh)
                    out << "path,scale,width,height,display_hz,target_hz,seconds,frames,fps,dropped,interval_mean_ms,interval_p99_ms,"
                           "interval_max_ms,paint_mean_ms,paint_p99_ms,paint_max_ms,cpu_pct,audio_max_us,gate\n";
                out << String::formatted("%s,%.2f,%d,%d,%.0f,%.0f,%.1f,%zu,%.2f,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.0f,%.0f,%s\n",
                                         opt_.path.toRawUTF8(), opt_.scale, opt_.width, opt_.height, displayHz, opt_.hz, wall,
                                         intervals_.size(), fps, dropped, iMean, iP99, iMax, pMean, pP99, pMax, cpu,
                                         static_cast<double>(audio_.maxCallbackUs()), opt_.hz > 0.0 ? (pass ? "PASS" : "FAIL") : "n/a");
            }
        }
    }

    void paint(Graphics& g) override {
        const double t0 = nowMs();
        if (lastStart_ > 0.0 && recording_.load() && intervals_.size() < intervals_.capacity()) intervals_.push_back(t0 - lastStart_);
        lastStart_ = t0;

        drain();
        const double t = t0 / 1000.0;
        g.addTransform(AffineTransform::scale(static_cast<float>(getWidth()) / kW, static_cast<float>(getHeight()) / kH));
        g.fillAll(kBg);
        drawTopBar(g, t);
        drawCanvas(g, t);
        drawKnobs(g, t);
        drawScope(g);
        drawSideBottom(g, t);

        const double dt = nowMs() - t0;
        lastPaintMs_ = dt;
        if (recording_.load() && paintMs_.size() < paintMs_.capacity()) paintMs_.push_back(dt);
    }

private:
    // Slot nodes: left to right by slot number, two rows. Everything below is laid out in design units.
    struct Node { Rectangle<float> r; String title, formula; Colour col; };
    std::vector<Node> nodes_;
    struct Cable { int from, to; int kind; };  // kind 0 audio solid, 1 control dashed, 2 modulation dotted
    std::vector<Cable> cables_;

    void buildGlow() {
        static const char* roles[8] = {"OSC", "PITCH", "AMP", "FILTER", "SHAPER", "GATE", "OSC", "AMP"};
        static const char* formulas[8] = {"sin(tau*ph)+0.3*sin(2*tau*ph)", "0.03*sin(tau*0.3*t)", "clamp(t*0.8,0,1)*gate",
                                          "k1+k2*sin(tau*k3*t)", "tanh(k4*x)", "step(0.5,gate)", "2*ph-1", "exp(-t_off*3)"};
        const Colour cols[3] = {kCyan, kLime, kMagenta};
        for (int i = 0; i < 8; ++i)
            nodes_.push_back({{18.0f + 77.0f * static_cast<float>(i), i % 2 ? 190.0f : 62.0f, 68.0f, 112.0f},
                              "S" + String(i + 1) + " " + roles[i], formulas[i], cols[i % 3]});
        nodes_.push_back({{18.0f, 322.0f, 110.0f, 62.0f}, "MACRO m1-m8", "m1 = 0.62", kAmber});
        nodes_.push_back({{150.0f, 322.0f, 110.0f, 62.0f}, "MORPH A-B", "mix = 0.35", kMagenta});
        nodes_.push_back({{500.0f, 322.0f, 120.0f, 62.0f}, "OUTPUT", "limiter -1 dB", kCyan});
        const Cable cs[] = {{0, 2, 0}, {1, 2, 1}, {2, 3, 0}, {3, 4, 0}, {4, 5, 0}, {5, 7, 1}, {0, 6, 2}, {6, 7, 0}, {1, 4, 2}, {2, 6, 1},
                            {8, 3, 1}, {8, 5, 2}, {9, 4, 2}, {7, 10, 0}, {4, 10, 0}, {9, 10, 1}, {8, 9, 1}, {0, 3, 2}};
        cables_.assign(std::begin(cs), std::end(cs));
        // Glow is a pre-blurred image per node colour, rendered once and drawn every frame.
        for (int i = 0; i < 4; ++i) {
            const Colour c = i == 0 ? kCyan : i == 1 ? kLime : i == 2 ? kMagenta : kAmber;
            Image img(Image::ARGB, 160, 160, true);
            Graphics gi(img);
            DropShadow(c.withAlpha(0.9f), 14, {0, 0}).drawForRectangle(gi, Rectangle<int>(40, 40, 80, 80));
            glow_[static_cast<size_t>(i)] = img;
        }
    }

    void drain() {
        std::array<float, 2048> l{}, r{};
        while (audio_.available() > 0) {
            const int n = audio_.readHistory(l.data(), r.data(), 2048);
            if (n <= 0) break;
            for (int i = 0; i < n; ++i) {
                histL_[head_] = l[static_cast<size_t>(i)];
                histR_[head_] = r[static_cast<size_t>(i)];
                head_ = (head_ + 1) % kHistory;
            }
        }
    }
    float sample(const std::array<float, kHistory>& h, int back) const {  // back = 0 is the newest sample
        return h[(head_ + kHistory - 1 - static_cast<size_t>(back) % kHistory) % kHistory];
    }

    static void strokeGlow(Graphics& g, const Path& p, Colour c, float w, const PathStrokeType* dashing = nullptr, const float* dash = nullptr, int nd = 0) {
        for (auto [mul, a] : {std::pair{4.0f, 0.10f}, std::pair{2.5f, 0.18f}, std::pair{1.0f, 0.95f}}) {
            g.setColour(c.withAlpha(a));
            if (dash != nullptr) {
                Path d;
                PathStrokeType(w * mul).createDashedStroke(d, p, dash, nd);
                g.fillPath(d);
            } else {
                g.strokePath(p, PathStrokeType(w * mul, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }
        (void) dashing;
    }

    static void drawPort(Graphics& g, Point<float> c, int kind, Colour col) {
        g.setColour(col);
        if (kind == 0) g.fillEllipse(c.x - 4, c.y - 4, 8, 8);
        else if (kind == 1) g.fillRect(c.x - 3.5f, c.y - 3.5f, 7.0f, 7.0f);
        else {
            Path d;
            d.addQuadrilateral(c.x, c.y - 5, c.x + 5, c.y, c.x, c.y + 5, c.x - 5, c.y);
            g.fillPath(d);
        }
    }

    void drawTopBar(Graphics& g, double t) {
        g.setColour(kPanel);
        g.fillRect(0.0f, 0.0f, kW, 40.0f);
        g.setColour(kLine);
        g.drawHorizontalLine(40, 0, kW);
        g.setColour(kText);
        g.setFont(FontOptions(17.0f, Font::bold));
        g.drawText("SINE QUA NON", 18, 8, 160, 24, Justification::left);
        g.setColour(kDim);
        g.setFont(FontOptions(11.0f));
        g.drawText("Formel-Synthesizer", 150, 12, 140, 16, Justification::left);
        g.setColour(kCyan);
        g.setFont(FontOptions(13.0f, Font::bold));
        g.drawText("FINAL BOSS - KICK", 380, 8, 200, 24, Justification::centred);
        g.setColour(kDim);
        g.setFont(FontOptions(11.0f));
        g.drawText(String::formatted("%.0f fps  paint %.1f ms  voices %d", 1000.0 / std::max(1.0, lastIntervalMs()), lastPaintMs_, audio_.activeVoices()),
                   640, 10, 300, 20, Justification::right);
        (void) t;
    }
    double lastIntervalMs() const { return intervals_.empty() ? 16.7 : intervals_.back(); }

    void drawCanvas(Graphics& g, double t) {
        g.setColour(kPanel.darker(0.3f));
        g.fillRect(8.0f, 48.0f, 632.0f, 352.0f);
        g.setColour(kLine.withAlpha(0.5f));
        for (float x = 8; x < 640; x += 24) g.drawVerticalLine(static_cast<int>(x), 48, 400);
        for (float y = 48; y < 400; y += 24) g.drawHorizontalLine(static_cast<int>(y), 8, 640);

        // Cables first (below the nodes), with animated dash phase.
        const float dashed[2] = {8.0f, 5.0f}, dotted[2] = {1.5f, 5.0f};
        const float phase = static_cast<float>(std::fmod(t * 20.0, 13.0));
        (void) phase;
        for (const auto& c : cables_) {
            const auto& a = nodes_[static_cast<size_t>(c.from)];
            const auto& b = nodes_[static_cast<size_t>(c.to)];
            const Point<float> p0(a.r.getRight(), a.r.getCentreY() + 8), p1(b.r.getX(), b.r.getCentreY() - 8);
            Path p;
            const float dx = std::max(30.0f, std::abs(p1.x - p0.x) * 0.5f);
            p.startNewSubPath(p0);
            p.cubicTo(p0.x + dx, p0.y, p1.x - dx, p1.y, p1.x, p1.y);
            const Colour col = c.kind == 0 ? kCyan : c.kind == 1 ? kAmber : kMagenta;
            if (c.kind == 0) strokeGlow(g, p, col, 1.6f);
            else strokeGlow(g, p, col, 1.4f, nullptr, c.kind == 1 ? dashed : dotted, 2);
        }

        for (size_t i = 0; i < nodes_.size(); ++i) {
            const auto& n = nodes_[i];
            const size_t gi = n.col == kCyan ? 0 : n.col == kLime ? 1 : n.col == kMagenta ? 2 : 3;
            g.setColour(Colours::white.withAlpha(0.55f + 0.35f * static_cast<float>(std::sin(t * 2.0 + static_cast<double>(i)))));
            g.drawImageAt(glow_[gi], static_cast<int>(n.r.getCentreX()) - 80, static_cast<int>(n.r.getCentreY()) - 80);
            g.setGradientFill(ColourGradient(kPanel.brighter(0.15f), n.r.getX(), n.r.getY(), kPanel, n.r.getX(), n.r.getBottom(), false));
            g.fillRoundedRectangle(n.r, 6.0f);
            g.setColour(n.col);
            g.drawRoundedRectangle(n.r, 6.0f, 1.4f);
            g.setFont(FontOptions(10.5f, Font::bold));
            g.drawText(n.title, n.r.withHeight(18).reduced(6, 0), Justification::centredLeft);
            g.setColour(kDim);
            g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 8.5f, Font::plain));
            g.drawFittedText(n.formula, n.r.getSmallestIntegerContainer().withTrimmedTop(20).withHeight(30).reduced(5, 0), Justification::topLeft, 3);
            if (i < 8) drawThumb(g, n.r.withTrimmedTop(54).reduced(6, 8).withHeight(40), static_cast<int>(i), n.col);
            drawPort(g, {n.r.getX(), n.r.getCentreY() - 8}, static_cast<int>(i % 3), n.col);
            drawPort(g, {n.r.getRight(), n.r.getCentreY() + 8}, static_cast<int>(i % 3), n.col);
        }
    }

    // Per-slot thumbnail: 96 points. The engine only exposes the mixed output, so each
    // thumbnail shows a different zoom and offset of that one tap (same drawing cost).
    void drawThumb(Graphics& g, Rectangle<float> r, int slot, Colour c) {
        g.setColour(kBg);
        g.fillRect(r);
        const int span = 192 * (slot + 1), off = slot * 37;
        Path p, fill;
        for (int i = 0; i < 96; ++i) {
            const int back = off + (95 - i) * span / 96;
            const float v = jlimit(-1.0f, 1.0f, 1.6f * sample(slot % 2 ? histR_ : histL_, back));
            const float x = r.getX() + r.getWidth() * static_cast<float>(i) / 95.0f, y = r.getCentreY() - v * r.getHeight() * 0.45f;
            if (i == 0) { p.startNewSubPath(x, y); fill.startNewSubPath(x, r.getCentreY()); fill.lineTo(x, y); }
            else { p.lineTo(x, y); fill.lineTo(x, y); }
        }
        fill.lineTo(r.getRight(), r.getCentreY());
        fill.closeSubPath();
        g.setColour(c.withAlpha(0.18f));
        g.fillPath(fill);
        g.setColour(c);
        g.strokePath(p, PathStrokeType(1.1f));
    }

    void drawKnobs(Graphics& g, double t) {
        g.setColour(kPanel);
        g.fillRect(648.0f, 48.0f, 304.0f, 352.0f);
        static const char* names[20] = {"CUTOFF", "RES", "RATE", "DRIVE", "DETUNE", "WIDTH", "ATTACK", "DECAY", "SUSTAIN", "RELEASE",
                                        "MORPH", "GLIDE", "BEND", "FM", "PWM", "FOLD", "SHAPE", "MIX", "LEVEL", "PAN"};
        for (int i = 0; i < 20; ++i) {
            const int col = i % 5, row = i / 5;
            const Point<float> c(678.0f + 59.0f * static_cast<float>(col), 92.0f + 86.0f * static_cast<float>(row));
            const float v = 0.5f + 0.5f * static_cast<float>(std::sin(t * (0.4 + 0.07 * i) + i));
            const float a0 = MathConstants<float>::pi * 1.25f, a1 = MathConstants<float>::pi * 2.75f, a = a0 + v * (a1 - a0);
            Path track, val;
            track.addCentredArc(c.x, c.y, 20, 20, 0, a0, a1, true);
            val.addCentredArc(c.x, c.y, 20, 20, 0, a0, a, true);
            g.setColour(kLine);
            g.strokePath(track, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded));
            const Colour kc = i % 3 == 0 ? kCyan : i % 3 == 1 ? kLime : kMagenta;
            strokeGlow(g, val, kc, 1.6f);
            g.setColour(kText);
            g.drawLine(c.x + 8 * std::sin(a), c.y - 8 * std::cos(a), c.x + 15 * std::sin(a), c.y - 15 * std::cos(a), 2.0f);
            g.setColour(kDim);
            g.setFont(FontOptions(9.0f, Font::bold));
            g.drawText(names[i], static_cast<int>(c.x) - 28, static_cast<int>(c.y) + 24, 56, 11, Justification::centred);
            g.setColour(kText);
            g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 9.5f, Font::plain));
            g.drawText(String(v * 100.0f, 1), static_cast<int>(c.x) - 28, static_cast<int>(c.y) + 35, 56, 12, Justification::centred);
        }
    }

    void drawScope(Graphics& g) {
        const Rectangle<float> r(18.0f, 408.0f, 622.0f, 184.0f);
        g.setColour(Colour(0xff030806));
        g.fillRect(r);
        g.setColour(kLine);
        g.drawRect(r, 1.0f);
        for (int i = 1; i < 10; ++i) g.drawVerticalLine(static_cast<int>(r.getX() + r.getWidth() * static_cast<float>(i) / 10.0f), r.getY(), r.getBottom());
        for (int i = 1; i < 6; ++i) g.drawHorizontalLine(static_cast<int>(r.getY() + r.getHeight() * static_cast<float>(i) / 6.0f), r.getX(), r.getRight());
        // Rising zero-crossing trigger on the left channel so the trace holds still.
        int trig = 1100;
        for (int b = 1100; b < 3000; ++b)
            if (sample(histL_, b) < 0.0f && sample(histL_, b - 1) >= 0.0f) { trig = b; break; }
        for (int ch = 0; ch < 2; ++ch) {
            Path p;
            for (int i = 0; i < 1024; ++i) {
                const float v = jlimit(-1.2f, 1.2f, 1.4f * sample(ch ? histR_ : histL_, trig - i));
                const float x = r.getX() + r.getWidth() * static_cast<float>(i) / 1023.0f, y = r.getCentreY() - v * r.getHeight() * 0.42f;
                if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
            }
            strokeGlow(g, p, ch ? kMagenta : kLime, 1.2f);
        }
        g.setColour(kDim);
        g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 9.0f, Font::plain));
        g.drawText("SCOPE  L/R  1024 samples  trig + zero-cross", r.getSmallestIntegerContainer().reduced(6, 4), Justification::topLeft);
    }

    void drawSideBottom(Graphics& g, double t) {
        g.setColour(kPanel);
        g.fillRect(648.0f, 408.0f, 304.0f, 184.0f);
        // 48-bar "spectrum": cheap magnitude estimate from the newest samples (looks and costs like the real thing).
        for (int i = 0; i < 48; ++i) {
            float m = 0.0f;
            for (int k = 0; k < 16; ++k) m += std::abs(sample(histL_, i * 16 + k));
            const float h = jlimit(2.0f, 100.0f, m * 14.0f);
            const float x = 660.0f + 6.0f * static_cast<float>(i);
            g.setGradientFill(ColourGradient(kCyan, x, 520.0f - h, kMagenta, x, 520.0f, false));
            g.fillRect(x, 520.0f - h, 4.5f, h);
        }
        g.setColour(kLine);
        g.drawHorizontalLine(522, 656, 944);
        for (int ch = 0; ch < 2; ++ch) {  // two level meters
            float peak = 0.0f;
            for (int i = 0; i < 512; ++i) peak = std::max(peak, std::abs(sample(ch ? histR_ : histL_, i)));
            g.setColour(kBg);
            g.fillRect(660.0f, 530.0f + 14.0f * static_cast<float>(ch), 280.0f, 9.0f);
            g.setColour(peak > 0.9f ? kAmber : kLime);
            g.fillRect(660.0f, 530.0f + 14.0f * static_cast<float>(ch), 280.0f * jlimit(0.0f, 1.0f, peak), 9.0f);
        }
        g.setColour(kDim);
        g.setFont(FontOptions(Font::getDefaultMonospacedFontName(), 9.5f, Font::plain));
        g.drawText(String::formatted("t %.2f s  voices %d  audio max %.0f us", t - tStart_, audio_.activeVoices(), static_cast<double>(audio_.maxCallbackUs())),
                   660, 560, 280, 14, Justification::left);
        g.drawText("poly 16  unison 4  rate: fast  Phase 0 render probe", 660, 575, 280, 14, Justification::left);
    }

    Audio& audio_;
    Options opt_;
    std::array<Image, 4> glow_;
    std::array<float, kHistory> histL_{}, histR_{};
    size_t head_ = 0;
    std::vector<double> intervals_, paintMs_;
    double lastStart_ = 0.0, lastPaintMs_ = 0.0, tStart_ = nowMs() / 1000.0;
    double cpu0_ = 0, cpu1_ = 0, wall0_ = 0, wall1_ = 0;
    std::atomic<bool> recording_{false};
};

// ---------------------------------------------------------------------------
class ProbeWindow final : public DocumentWindow {
public:
    explicit ProbeWindow(ProbeUI& ui, const Options& o)
        : DocumentWindow("SQN Render Probe", kBg, DocumentWindow::closeButton) {
        setUsingNativeTitleBar(true);
        ui.setSize(o.width, o.height);
        setContentNonOwned(&ui, true);
        setResizable(false, false);
        // Synchronous CoreGraphics: paint() then covers the whole raster cost on the message thread.
        // (The default async mode moves part of it to another thread, which paint() timing would not see.)
        addToDesktop(getDesktopWindowStyleFlags() | (o.asyncCG ? 0 : ComponentPeer::windowRequiresSynchronousCoreGraphicsRendering));
        setTopLeftPosition(30, 50);
        setVisible(true);
    }
    void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class ProbeApp final : public JUCEApplication {
public:
    const String getApplicationName() override { return "SQN Render Probe"; }
    const String getApplicationVersion() override { return "0.1.0"; }

    void initialise(const String&) override {
        const auto args = getCommandLineParameterArray();
        for (int i = 0; i < args.size(); ++i) {
            const auto& a = args[i];
            const auto next = [&] { return i + 1 < args.size() ? args[++i] : String(); };
            if (a == "--path") opt_.path = next();
            else if (a == "--scale") opt_.scale = next().getDoubleValue();
            else if (a == "--size") { auto s = StringArray::fromTokens(next(), "x", ""); opt_.width = s[0].getIntValue(); opt_.height = s[1].getIntValue(); }
            else if (a == "--seconds") opt_.seconds = next().getDoubleValue();
            else if (a == "--warmup") opt_.warmup = next().getDoubleValue();
            else if (a == "--hz") opt_.hz = next().getDoubleValue();
            else if (a == "--csv") opt_.csv = next();
            else if (a == "--audible") opt_.audible = true;
            else if (a == "--async") opt_.asyncCG = true;
            else { std::printf("unknown option %s\n", a.toRawUTF8()); setApplicationReturnValue(2); quit(); return; }
        }
        if (!(opt_.path == "sw" || opt_.path == "cg" || opt_.path == "gl") || opt_.width < 100 || opt_.height < 100 || opt_.scale <= 0.0) {
            std::printf("usage: --path sw|cg|gl --scale 1|1.5|2 --size 960x600 --seconds 30 --warmup 2 --hz 60|0 --csv file [--audible] [--async]\n");
            setApplicationReturnValue(2);
            quit();
            return;
        }

        vblankDt_.reserve(1 << 16);
        const auto* disp = Desktop::getInstance().getDisplays().getPrimaryDisplay();
        backing_ = disp != nullptr ? disp->scale : 1.0;
        displayHz_ = disp != nullptr && disp->verticalFrequencyHz.has_value() ? *disp->verticalFrequencyHz : 60.0;
        // Physical pixels per logical unit = global scale factor x backing scale.
        Desktop::getInstance().setGlobalScaleFactor(static_cast<float>(opt_.scale / backing_));

        audio_ = std::make_unique<Audio>(opt_.audible);
        audio_->prepare(48000.0);
        const auto err = devices_.initialiseWithDefaultDevices(0, 2);
        if (err.isNotEmpty()) std::printf("warning: no audio device (%s)\n", err.toRawUTF8());
        devices_.addAudioCallback(audio_.get());

        ui_ = std::make_unique<ProbeUI>(*audio_, opt_);
        window_ = std::make_unique<ProbeWindow>(*ui_, opt_);
        Timer::callAfterDelay(600, [this] { startPath(); });
    }

    void shutdown() override {
        gl_.reset();
        vblank_ = {};
        devices_.removeAudioCallback(audio_.get());
        devices_.closeAudioDevice();
        window_.reset();
        ui_.reset();
    }
    void systemRequestedQuit() override { quit(); }

private:
    void startPath() {
        auto* peer = window_->getPeer();
        if (peer == nullptr) { std::printf("no window peer (headless?)\n"); setApplicationReturnValue(3); quit(); return; }
        if (opt_.path == "gl") {
            // JUCE paints components into a GL framebuffer only when they are invalidated,
            // so the vblank callback below still has to call repaint() every frame.
            gl_ = std::make_unique<OpenGLContext>();
            gl_->setPreferredVersion(OpenGLVersion{3, 2});
            gl_->setContinuousRepainting(false);
            gl_->setSwapInterval(1);
            gl_->attachTo(*ui_);
        } else {
            peer->setCurrentRenderingEngine(opt_.path == "sw" ? 0 : 1);
        }
        const double period = opt_.hz > 0.0 ? 1.0 / opt_.hz : 0.0;
        vblank_ = VBlankAttachment(ui_.get(), [this, period](double ts) {
            if (lastVblank_ > 0.0 && ui_->isRecording() && vblankDt_.size() < vblankDt_.capacity()) vblankDt_.push_back(ts - lastVblank_);
            lastVblank_ = ts;
            if (ts + 0.002 >= due_) {
                due_ = std::max(due_ + period, ts + period * 0.5);
                ui_->repaint();
            }
        });
        std::printf("path=%s engine=%s  backing=%.1f  global scale=%.3f  display(JUCE)=%.0f Hz\n", opt_.path.toRawUTF8(),
                    opt_.path == "gl" ? "OpenGL" : peer->getAvailableRenderingEngines()[peer->getCurrentRenderingEngine()].toRawUTF8(),
                    backing_, opt_.scale / backing_, displayHz_);
        std::fflush(stdout);
        Timer::callAfterDelay(static_cast<int>(opt_.warmup * 1000), [this] {
            ui_->startRecording();
            Timer::callAfterDelay(static_cast<int>(opt_.seconds * 1000), [this] { finish(); });
        });
    }

    void finish() {
        ui_->stopRecording();
        vblank_ = {};
        if (gl_) gl_->detach();  // stops the render thread before the data is read
        // JUCE reports 60 Hz on this ProMotion panel; the real refresh rate is what the vblank callback delivers.
        if (!vblankDt_.empty()) displayHz_ = 1.0 / percentile(vblankDt_, 0.5);
        ui_->report(displayHz_, backing_);
        std::fflush(stdout);
        quit();
    }

    Options opt_;
    double backing_ = 1.0, displayHz_ = 60.0, due_ = 0.0, lastVblank_ = 0.0;
    std::vector<double> vblankDt_;
    AudioDeviceManager devices_;
    std::unique_ptr<Audio> audio_;
    std::unique_ptr<ProbeUI> ui_;
    std::unique_ptr<ProbeWindow> window_;
    std::unique_ptr<OpenGLContext> gl_;
    VBlankAttachment vblank_;
};

}  // namespace

START_JUCE_APPLICATION(ProbeApp)
