// SPDX-License-Identifier: AGPL-3.0-only
// The measured values of render_preview (spec 5.2). The guide in tools_draft.cpp explains them to the client.
#include <algorithm>
#include <cmath>
#include <limits>

#include "sound.h"
#include "sqn/fft.h"
#include "sqn/meter.h"
#include "sqn/math.h"
#include "tools_internal.h"

namespace sqn::mcp {
namespace {

constexpr double kSilentPeak = 1e-5;  // -100 dBFS
constexpr double kLowestHz = 20.0, kHighestPitchHz = 5000.0;
constexpr int kSpectrumSize = 4096, kSpectrumHop = kSpectrumSize / 4;

double db10(double power) { return 10.0 * meter::log10Of(std::max(power, 1e-30)); }
double rounded(double v, double perUnit) { return std::floor(v * perUnit + 0.5) / perUnit; }

// Calls use(power) with the power spectrum of both channels (bins 0 to n/2) of every step. The first window starts before
// the sound, so that a click at the very start counts as much as one in the middle.
template <class Use>
void spectra(const Signal& s, const Fft& fft, int hop, const Use& use) {
    const long long n = fft.n, frames = static_cast<long long>(s.l.size());
    std::vector<double> re(static_cast<size_t>(n)), im(static_cast<size_t>(n)), p(static_cast<size_t>(n / 2 + 1));
    for (long long at = hop - n; at < frames; at += hop) {
        for (long long i = 0; i < n; ++i) {
            const long long j = at + i;
            const bool in = j >= 0 && j < frames;
            re[static_cast<size_t>(i)] = in ? s.l[static_cast<size_t>(j)] * fft.window[static_cast<size_t>(i)] : 0.0;
            im[static_cast<size_t>(i)] = in ? s.r[static_cast<size_t>(j)] * fft.window[static_cast<size_t>(i)] : 0.0;
        }
        fft.run(re, im);  // left as the real part, right as the imaginary part
        for (long long k = 0; k <= n / 2; ++k) {
            const size_t i = static_cast<size_t>(k), j = static_cast<size_t>((n - k) % n);
            p[i] = re[i] * re[i] + im[i] * im[i] + re[j] * re[j] + im[j] * im[j];
        }
        use(p);
    }
}

double peakOf(const Signal& s) {
    double peak = 0;
    for (size_t i = 0; i < s.l.size(); ++i) peak = std::max({peak, std::fabs(s.l[i]), std::fabs(s.r[i])});
    return peak;
}

// Brightness, band shares and the noise share from the spectrum of the whole render.
void spectrumValues(const Signal& s, SoundValues& out) {
    static const Fft fft(kSpectrumSize);
    const double binHz = s.rate / kSpectrumSize;
    const size_t first = static_cast<size_t>(kLowestHz / binHz) + 1, last = kSpectrumSize / 2;
    double total = 0, amplitudes = 0, weighted = 0, noise = 0;
    std::array<double, 5> bands{};
    // Noise is what is spread evenly: per octave and step, the flatness (geometric mean of the bins by their mean) says how
    // much of the energy there is noise. A tone, also a gliding one, leaves most bins of its octave nearly empty.
    constexpr std::array<double, 8> kOctaves{20.0, 375.0, 750.0, 1500.0, 3000.0, 6000.0, 12000.0, 24000.0};
    constexpr double kFlatnessOfNoise = 0.56;  // of white noise: exp(-Euler's constant)
    spectra(s, fft, kSpectrumHop, [&](const std::vector<double>& p) {
        for (size_t k = first; k <= last; ++k) {
            const double hz = static_cast<double>(k) * binHz;
            size_t band = 0;
            while (band < kBandEdges.size() && hz >= kBandEdges[band]) ++band;
            bands[band] += p[k];
            const double a = std::sqrt(p[k]);
            weighted += hz * a;
            amplitudes += a;
            total += p[k];
        }
        for (size_t o = 0; o + 1 < kOctaves.size(); ++o) {
            const size_t from = std::max(first, static_cast<size_t>(kOctaves[o] / binHz) + 1), to = std::min(last, static_cast<size_t>(kOctaves[o + 1] / binHz));
            double sum = 0, logs = 0;
            for (size_t k = from; k <= to; ++k) sum += p[k], logs += meter::log2Of(p[k] + 1e-30);
            const double count = static_cast<double>(to - from + 1);
            if (sum < 1e-9) continue;
            const double flatness = static_cast<double>(math::exp2(static_cast<float>(logs / count - meter::log2Of(sum / count))));
            noise += sum * std::min(1.0, flatness / kFlatnessOfNoise);
        }
    });
    if (!(total > 0)) return;
    out.brightnessHz = weighted / amplitudes;
    for (double& b : bands) b /= total;
    out.energyShare = bands;
    out.noiseShare = std::clamp(noise / total, 0.0, 1.0);
}

// Attack, decay, the level at the release and the tail, from the level in steps of 1 ms.
void envelopeValues(const Signal& s, const std::vector<PlayedNote>& notes, SoundValues& out) {
    const size_t step = static_cast<size_t>(s.rate / 1000.0), count = s.l.size() / step;
    std::vector<double> peak(count), power(count);
    for (size_t i = 0; i < count; ++i)
        for (size_t j = i * step; j < (i + 1) * step; ++j) {
            peak[i] = std::max({peak[i], std::fabs(s.l[j]), std::fabs(s.r[j])});
            power[i] += (s.l[j] * s.l[j] + s.r[j] * s.r[j]) / static_cast<double>(2 * step);
        }
    double start = 1e9, off = 0;
    bool together = true;
    for (const PlayedNote& n : notes) {
        start = std::min(start, n.start);
        off = std::max(off, n.start + n.hold);
        together = together && n.start == notes.front().start;
    }
    // The attack belongs to the first note (or chord): until it is released or the next note starts.
    double firstOff = 0, next = 1e9;
    for (const PlayedNote& n : notes)
        if (n.start == start) firstOff = std::max(firstOff, n.start + n.hold);
        else next = std::min(next, n.start);
    const auto ms = [count](double seconds) { return std::min(count, static_cast<size_t>(seconds * 1000.0 + 0.5)); };
    const size_t from = ms(start), to = ms(off), firstTo = ms(std::min(firstOff, next));

    // Attack: the highest sample of the last 25 ms, so that a low note does not dip between its crests.
    std::vector<double> crest(count);
    double most = 0, all = 0;
    for (size_t i = 0; i < count; ++i) {
        for (size_t j = i >= 24 ? i - 24 : 0; j <= i; ++j) crest[i] = std::max(crest[i], peak[j]);
        all = std::max(all, peak[i]);
        if (i >= from && i < firstTo) most = std::max(most, crest[i]);
    }
    if (most > kSilentPeak)
        for (size_t i = from; i < firstTo; ++i)
            if (crest[i] >= 0.7 * most) {
                out.attackMs = static_cast<double>(i - from);
                break;
            }

    // Level while held: the mean power of the last 50 ms. Only for notes struck together.
    if (together && to > from) {
        std::vector<double> level(count);
        for (size_t i = from; i < to; ++i) {
            const size_t a = i >= from + 49 ? i - 49 : from;
            for (size_t j = a; j <= i; ++j) level[i] += power[j];
            level[i] /= static_cast<double>(i - a + 1);
        }
        // The first milliseconds of a mean are one crest or one zero crossing: from 25 ms on.
        const size_t a = std::min(to - 1, from + 24);
        const size_t top = static_cast<size_t>(std::max_element(level.begin() + static_cast<std::ptrdiff_t>(a), level.begin() + static_cast<std::ptrdiff_t>(to)) - level.begin());
        if (level[top] > kSilentPeak * kSilentPeak) {
            out.levelAtReleaseDb = std::max(-80.0, db10(level[to - 1]) - db10(level[top]));
            for (size_t i = top; i < to; ++i)
                if (level[i] <= 0.01 * level[top]) {
                    out.decayMs = static_cast<double>(i - from);
                    break;
                }
        }
    }

    // Tail: the last moment within 40 dB of the loudest sample.
    size_t end = 0;
    for (size_t i = 0; i < count; ++i)
        if (peak[i] > 0.01 * all) end = i + 1;
    out.stillSounding = end + 25 >= count;
    if (!out.stillSounding) out.releaseMs = static_cast<double>(end > to ? end - to : 0);
}

// The fundamental by the difference function of YIN (de Cheveigne and Kawahara 2002, written from the description):
// the shortest period after which the wave repeats. Nothing if it does not repeat clearly.
std::optional<double> periodAt(const std::vector<double>& x, size_t at, double rate) {
    const size_t window = 2400, longest = static_cast<size_t>(rate / kLowestHz), shortest = static_cast<size_t>(rate / kHighestPitchHz);
    std::vector<double> d(longest + 2, 0.0), norm(longest + 2, 1.0);
    double sum = 0;
    for (size_t lag = 1; lag <= longest + 1; ++lag) {
        for (size_t i = 0; i < window; ++i) {
            const double e = x[at + i] - x[at + i + lag];
            d[lag] += e * e;
        }
        sum += d[lag];
        norm[lag] = sum > 0 ? d[lag] * static_cast<double>(lag) / sum : 1.0;
        // The first dip under the threshold, at its bottom: no need to look further.
        if (lag > shortest + 1 && norm[lag - 1] < 0.12 && norm[lag] >= norm[lag - 1]) {
            const size_t t = lag - 1;
            const double a = d[t - 1], b = d[t], c = d[t + 1], bend = a - 2.0 * b + c;
            const double shift = bend > 0 ? std::clamp(0.5 * (a - c) / bend, -0.5, 0.5) : 0.0;
            return static_cast<double>(t) + shift;
        }
    }
    return std::nullopt;
}

// The pitch of the first `held` samples of x: what can be heard of them, at most 9 places. `quiet`: under this is not heard.
std::optional<double> medianPitch(const std::vector<double>& x, size_t held, double quiet, double rate) {
    const size_t need = 2400 + static_cast<size_t>(rate / kLowestHz) + 2;
    held = std::min(x.size(), held);
    size_t first = x.size(), last = 0;
    for (size_t i = 0; i < held; ++i)
        if (std::fabs(x[i]) > quiet) first = std::min(first, i), last = i;
    if (first >= x.size() || x.size() < need) return std::nullopt;
    const size_t a = std::min(first, x.size() - need), b = std::min(std::max(a, last > need ? last - need : 0), x.size() - need);
    std::vector<double> found;
    constexpr size_t kPlaces = 9;
    for (size_t i = 0; i < kPlaces; ++i)
        if (const auto period = periodAt(x, a + (b - a) * i / (kPlaces - 1), rate)) found.push_back(rate / *period);
    if (found.size() * 2 < kPlaces) return std::nullopt;
    std::sort(found.begin(), found.end());
    const double median = found[found.size() / 2];
    size_t agree = 0;  // within 50 cents of the middle one: a gliding pitch has none
    for (const double f : found) agree += f > median / 1.0293 && f < median * 1.0293;
    if (agree * 2 < kPlaces) return std::nullopt;
    return median;
}

// The louder channel, not the sum: channels against each other would cancel.
const std::vector<double>& louder(const Signal& s) {
    double el = 0, er = 0;
    for (size_t i = 0; i < s.l.size(); ++i) el += s.l[i] * s.l[i], er += s.r[i] * s.r[i];
    return el >= er ? s.l : s.r;
}

double centsFrom(double hz, int note, double tuningA4) {
    return 1200.0 * meter::log2Of(hz / (tuningA4 * static_cast<double>(math::exp2(static_cast<float>(note - 69) / 12.0f))));
}

void pitchValues(const Signal& s, const std::vector<PlayedNote>& notes, double tuningA4, SoundValues& out) {
    double off = 0;
    for (const PlayedNote& n : notes) {
        if (n.note != notes.front().note) return;  // several pitches: no single answer
        off = std::max(off, n.start + n.hold);
    }
    out.pitchHz = medianPitch(louder(s), static_cast<size_t>(off * s.rate), 0.03 * peakOf(s), s.rate);
    if (out.pitchHz) out.pitchCents = centsFrom(*out.pitchHz, notes.front().note, tuningA4);
}

void stereoValues(const Signal& s, std::optional<double>& width, std::optional<double>* monoLoss, std::optional<double>* balance) {
    double l = 0, r = 0, mid = 0, side = 0;
    for (size_t i = 0; i < s.l.size(); ++i) {
        const double m = 0.5 * (s.l[i] + s.r[i]), d = 0.5 * (s.l[i] - s.r[i]);
        l += s.l[i] * s.l[i], r += s.r[i] * s.r[i], mid += m * m, side += d * d;
    }
    if (!(mid + side > 0)) return;
    width = side / (mid + side);
    if (monoLoss) *monoLoss = std::max(-60.0, db10(mid / (mid + side)));
    if (balance) *balance = std::clamp(db10(l) - db10(r), -60.0, 60.0);
}

std::string value(const std::optional<double>& v, double perUnit) {
    if (!v) return "null";
    const double r = rounded(*v, perUnit);
    return numberJson(r == 0.0 ? 0.0 : r);  // no "-0"
}

}  // namespace

std::string pitchAloneMembers(const Signal& s, const std::vector<PlayedNote>& notes, size_t index, double tuningA4) {
    // The longest part of the note in which no other one is held, without its first 20 ms.
    constexpr double kSettle = 0.02, kShortest = 0.13;
    const PlayedNote& n = notes[index];
    std::vector<std::pair<double, double>> others;
    for (size_t i = 0; i < notes.size(); ++i)
        if (i != index) others.emplace_back(notes[i].start, notes[i].start + notes[i].hold);
    std::sort(others.begin(), others.end());
    const double end = n.start + n.hold;
    double at = n.start, from = 0, length = 0;
    const auto gap = [&](double to) {
        if (to - at > length) from = at, length = to - at;
    };
    for (const auto& [a, b] : others) {
        if (b <= at || a >= end) continue;
        gap(a);
        at = std::max(at, b);
    }
    gap(end);
    std::optional<double> hz, cents;
    if (length - kSettle >= kShortest) {
        const std::vector<double>& x = louder(s);
        const size_t a = std::min(x.size(), static_cast<size_t>((from + kSettle) * s.rate)), b = std::min(x.size(), static_cast<size_t>((from + length) * s.rate));
        const std::vector<double> part(x.begin() + static_cast<std::ptrdiff_t>(a), x.begin() + static_cast<std::ptrdiff_t>(b));
        hz = medianPitch(part, part.size(), 0.03 * peakOf(s), s.rate);
        if (hz) cents = centsFrom(*hz, n.note, tuningA4);
    }
    return ",\"pitch_hz\":" + value(hz, 10) + ",\"pitch_cents_from_note\":" + value(cents, 1);
}

SoundValues analyse(const Signal& s, const std::vector<PlayedNote>& notes, double tuningA4) {
    SoundValues out;
    out.silent = !(peakOf(s) > kSilentPeak);
    if (out.silent || notes.empty()) return out;
    spectrumValues(s, out);
    envelopeValues(s, notes, out);
    pitchValues(s, notes, tuningA4, out);
    stereoValues(s, out.width, &out.monoLossDb, &out.balanceDb);
    return out;
}

std::string soundJson(const SoundValues& s) {
    std::string bands = "null";
    if (s.energyShare) {
        bands = "{";
        for (size_t i = 0; i < kBandNames.size(); ++i)
            bands += std::string(i ? "," : "") + "\"" + kBandNames[i] + "\":" + value((*s.energyShare)[i], 1000);
        bands += "}";
    }
    return std::string("{\"silent\":") + (s.silent ? "true" : "false") + ",\"brightness_hz\":" + value(s.brightnessHz, 1) +
           ",\"energy_share\":" + bands + ",\"noise_share\":" + value(s.noiseShare, 100) + ",\"attack_ms\":" + value(s.attackMs, 1) +
           ",\"decay_ms\":" + value(s.decayMs, 1) + ",\"level_at_release_db\":" + value(s.levelAtReleaseDb, 10) +
           ",\"release_ms\":" + value(s.releaseMs, 1) + ",\"still_sounding_at_end\":" + (s.stillSounding ? "true" : "false") +
           ",\"pitch_hz\":" + value(s.pitchHz, 10) + ",\"pitch_cents_from_note\":" + value(s.pitchCents, 1) +
           ",\"stereo_width\":" + value(s.width, 100) + ",\"mono_loss_db\":" + value(s.monoLossDb, 10) +
           ",\"left_minus_right_db\":" + value(s.balanceDb, 10) + "}";
}

Profile profile(const Signal& s, const std::vector<PlayedNote>& notes) {
    Profile out;
    if (SoundValues envelope; !notes.empty() && peakOf(s) > kSilentPeak) {
        envelopeValues(s, notes, envelope);
        out.attackMs = envelope.attackMs, out.releaseMs = envelope.releaseMs;
    }
    std::vector<float> l(s.l.begin(), s.l.end()), r(s.r.begin(), s.r.end());
    const double lufs = meter::integratedLufs(l.data(), r.data(), l.size(), s.rate, meter::kShelf48, meter::kRlb48);
    if (std::isfinite(lufs) && lufs > -90.0) out.lufs = lufs;
    stereoValues(s, out.width, nullptr, nullptr);
    static const Fft fft(kSpectrumSize);
    const double binHz = s.rate / kSpectrumSize;
    // Half octaves from 30 Hz up: 19 bands.
    std::vector<size_t> edges;
    for (double hz = 30.0; hz < 16000.0; hz *= 1.4142135623730951) edges.push_back(static_cast<size_t>(hz / binHz));
    edges.push_back(static_cast<size_t>(20000.0 / binHz));
    double total = 0, weighted = 0, amplitudes = 0;
    spectra(s, fft, kSpectrumSize / 2, [&](const std::vector<double>& p) {
        for (size_t b = 0; b + 1 < edges.size(); ++b) {
            double sum = 0;
            for (size_t k = edges[b]; k < std::max(edges[b + 1], edges[b] + 1); ++k) sum += p[k];
            out.cells.push_back(db10(sum));
        }
        for (size_t k = static_cast<size_t>(kLowestHz / binHz) + 1; k < p.size(); ++k) {
            const double a = std::sqrt(p[k]);
            total += p[k], amplitudes += a, weighted += static_cast<double>(k) * binHz * a;
        }
    });
    if (out.lufs && total > 0) out.brightnessHz = weighted / amplitudes;
    return out;
}

std::string changeMembers(const Profile& at0, const Profile& at1) {
    std::optional<double> level, brightness, spectrum, width;
    if (at0.lufs && at1.lufs) {
        level = *at1.lufs - *at0.lufs;
        if (at0.brightnessHz && at1.brightnessHz) brightness = meter::log2Of(*at1.brightnessHz / *at0.brightnessHz);
        if (at0.width && at1.width) width = *at1.width - *at0.width;
        // The mean difference of the cells, the level difference taken out; cells 50 dB under the loudest are left out.
        double top = -1e30;
        for (size_t i = 0; i < at0.cells.size(); ++i) top = std::max({top, at0.cells[i], at1.cells[i] - *level});
        const double floor = top - 50.0;
        double sum = 0;
        size_t count = 0;
        for (size_t i = 0; i < at0.cells.size(); ++i) {
            const double a = at0.cells[i], b = at1.cells[i] - *level;
            if (a > floor || b > floor) sum += std::fabs(std::max(a, floor) - std::max(b, floor)), ++count;
        }
        spectrum = count ? sum / static_cast<double>(count) : 0.0;
    }
    std::optional<double> attack, release;
    if (at0.attackMs && at1.attackMs) attack = *at1.attackMs - *at0.attackMs;
    if (at0.releaseMs && at1.releaseMs) release = *at1.releaseMs - *at0.releaseMs;
    const char* verdict = "changes_the_sound";
    if (!at0.lufs && !at1.lufs)
        verdict = "silent";
    else if (!at0.lufs)
        verdict = "silent_at_0";
    else if (!at1.lufs)
        verdict = "silent_at_1";
    else if (*level >= 6.0)
        verdict = "much_louder_at_1";
    else if (*level <= -6.0)
        verdict = "much_quieter_at_1";
    else if (std::fabs(*level) < 0.5 && *spectrum < 1.0 && std::fabs(brightness.value_or(0.0)) < 0.1 && std::fabs(width.value_or(0.0)) < 0.03 &&
             std::fabs(attack.value_or(0.0)) < 20.0 && std::fabs(release.value_or(0.0)) < 50.0)
        verdict = "no_audible_effect";
    return "\"level_change_db\":" + value(level, 10) + ",\"brightness_change_octaves\":" + value(brightness, 100) +
           ",\"spectrum_change_db\":" + value(spectrum, 10) + ",\"width_change\":" + value(width, 100) + ",\"attack_change_ms\":" + value(attack, 1) +
           ",\"release_change_ms\":" + value(release, 1) + ",\"verdict\":\"" + verdict + "\"";
}

}  // namespace sqn::mcp
