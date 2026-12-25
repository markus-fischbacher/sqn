// SPDX-License-Identifier: AGPL-3.0-only
// render_preview (spec 5.2): one note of a COPY of the patch, through an engine of its own, on the server thread. The
// live engine is never touched and nothing is written to a file.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "render_lib.h"
#include "sqn/phrases.h"
#include "tools_internal.h"
#include "sqn/mcp/loudness.h"

namespace sqn::mcp {
namespace {

constexpr double kRate = 48000.0, kSeconds = 4.0;
constexpr int kBlock = 128;
constexpr auto kComputeLimit = std::chrono::seconds(10);

std::string base64(const std::string& in) {
    static constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (size_t i = 0; i < in.size(); i += 3) {
        const size_t n = std::min<size_t>(3, in.size() - i);
        uint32_t v = 0;
        for (size_t k = 0; k < 3; ++k) v = (v << 8) | (k < n ? static_cast<unsigned char>(in[i + k]) : 0u);
        for (size_t k = 0; k < 4; ++k) out += k <= n ? kAlphabet[(v >> (18 - 6 * k)) & 63u] : '=';
    }
    return out;
}

// PCM 16 bit, 48 kHz; mono if both channels are the same sample for sample.
std::string wav16(const render::Audio& a, int& channels) {
    channels = a.l.size() == a.r.size() && std::memcmp(a.l.data(), a.r.data(), a.l.size() * sizeof(float)) == 0 ? 1 : 2;
    const uint32_t data = static_cast<uint32_t>(a.l.size()) * static_cast<uint32_t>(channels) * 2u;
    std::string o;
    o.reserve(44 + data);
    const auto u32 = [&o](uint32_t v) { for (int i = 0; i < 4; ++i) o += static_cast<char>((v >> (8 * i)) & 0xffu); };
    const auto u16 = [&o](uint32_t v) { for (int i = 0; i < 2; ++i) o += static_cast<char>((v >> (8 * i)) & 0xffu); };
    o += "RIFF";
    u32(36 + data);
    o += "WAVEfmt ";
    u32(16);
    u16(1);  // PCM
    u16(static_cast<uint32_t>(channels));
    u32(static_cast<uint32_t>(kRate));
    u32(static_cast<uint32_t>(kRate) * static_cast<uint32_t>(channels) * 2u);
    u16(static_cast<uint32_t>(channels) * 2u);
    u16(16);
    o += "data";
    u32(data);
    for (size_t i = 0; i < a.l.size(); ++i)
        for (int c = 0; c < channels; ++c) {
            const float v = c == 0 ? a.l[i] : a.r[i];
            const double s = std::isfinite(v) ? std::clamp(static_cast<double>(v), -1.0, 1.0) : 0.0;
            u16(static_cast<uint32_t>(static_cast<uint16_t>(static_cast<int16_t>(std::lround(s * 32767.0)))));
        }
    return o;
}

// False: stopped (server closing) or over the compute limit.
bool renderNotes(const Document& d, PatchCompileResult& compiled, const std::vector<int>& notes, int velocity,
                 double hold, double masterDb, render::Audio& out, const std::function<bool()>& stop, double seconds, bool guard = false, double rate = kRate) {
    Synth synth;
    applyEngineSettings(d, synth);  // voices, unison, filter, limiter, effects: as the patch says
    synth.setMasterGainDb(static_cast<float>(masterDb));
    synth.setGuard(guard);
    applyParams(d, synth);
    synth.setSlotBypass(compiled.patch->bypassMask);
    synth.prepare(rate);
    synth.setPatch(std::move(compiled.patch));

    long long frames = 0;
    std::vector<Note> played;
    for (const int note : notes) played.push_back(Note{0.0, hold, note, static_cast<double>(velocity)});
    std::vector<TimedEvent> events = toEvents(played, rate, &frames, 0.0);
    frames = static_cast<long long>(seconds * rate);
    out.sampleRate = static_cast<decltype(out.sampleRate)>(rate);
    out.l.assign(static_cast<size_t>(frames), 0.0f);
    out.r.assign(static_cast<size_t>(frames), 0.0f);
    std::vector<MidiEvent> block;
    size_t next = 0;
    int count = 0;
    for (long long pos = 0; pos < frames; pos += kBlock, ++count) {
        if (count % 32 == 0 && stop()) return false;
        const int n = static_cast<int>(std::min<long long>(kBlock, frames - pos));
        block.clear();
        for (; next < events.size() && events[next].pos < pos + n; ++next) {
            block.push_back(events[next].e);
            block.back().offset = static_cast<int>(std::max(0ll, events[next].pos - pos));
        }
        synth.process(out.l.data() + pos, out.r.data() + pos, n, nullptr, block.data(), static_cast<int>(block.size()));
    }
    return true;
}

ToolResult renderPreview(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string instance = textArg(args, "instance_id");
    const int note = static_cast<int>(intArg(args, "note", 48)), velocity = static_cast<int>(intArg(args, "velocity", 100));
    const double hold = numberArg(args, "hold_seconds").value_or(3.0);
    const bool wantAudio = boolArg(args, "include_audio");
    if (!(hold >= 0.05 && hold <= kSeconds)) return toolError(ErrorId::McpRenderLimit, "hold_seconds must be 0.05 to 4.");

    const std::unique_lock<std::mutex> one(ctx.services->render, std::try_to_lock);
    if (!one.owns_lock()) return toolError(ErrorId::McpNotNow, "Another preview is running. Try again.", retryMembers(2));

    Document d;
    const json::Value* draft = args.find("draft");
    if (draft != nullptr)
        if (auto no = readDraft(*draft, d)) return std::move(*no);
    bool allowed = false;
    CallStatus s = ctx.hub.onInstance(instance, [&](InstanceHost& host) {
        if (draft == nullptr) d = host.session().document();
        allowed = host.audioAllowed();
    });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);

    PatchCompileResult compiled = compilePatch(toPatchDef(d));
    if (!compiled.patch) {
        if (compiled.errors.empty()) return noServices();
        return diagnosticError(compiled.errors.front().diag, "The patch does not compile. get_status shows all errors.");
    }
    const auto deadline = std::chrono::steady_clock::now() + kComputeLimit;
    const auto stop = [&ctx, &instance, deadline] {
        return ctx.cancelled() || !ctx.hub.has(instance) || std::chrono::steady_clock::now() > deadline;
    };
    render::Audio audio;
    // The person's volume does not count here: the client hears every patch alike.
    if (!renderNotes(d, compiled, {note}, velocity, hold, settingInfo(Setting::MasterGainDb).def, audio, stop, kSeconds))
        return !ctx.hub.has(instance) ? ToolResult::callFailed(CallStatus::UnknownInstance)
                                      : toolError(ErrorId::McpRenderLimit, "The preview took more than 10 seconds to compute.");
    const render::Report m = render::measure(audio);

    // The instance may have gone while this thread was computing: then there is nothing to say about it.
    s = ctx.hub.onInstance(instance, [](InstanceHost&) {});
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);

    const auto db = [](double v) { return std::isfinite(v) ? numberJson(v) : std::string("null"); };
    std::string o = "{\"measurements\":{\"peak_db\":" + db(m.peakDb) + ",\"true_peak_db\":" + db(m.truePeakDb) + ",\"lufs\":" + db(m.lufs) +
                    ",\"rms_db\":" + db(render::toDb(m.rms)) + ",\"dc_left\":" + numberJson(m.dcLeft) + ",\"dc_right\":" + numberJson(m.dcRight) +
                    ",\"nan_count\":" + std::to_string(m.nanCount) + ",\"inf_count\":" + std::to_string(m.infCount) +
                    "}" + (draft != nullptr ? ",\"draft\":true" : "") + ",\"note\":" + std::to_string(note) + ",\"velocity\":" + std::to_string(velocity) + ",\"hold_seconds\":" + numberJson(hold);
    ToolResult r;
    Warnings warnings;
    o += std::string(",\"audio\":{\"requested\":") + (wantAudio ? "true" : "false") + ",\"included\":" + (wantAudio && allowed ? "true" : "false");
    if (wantAudio && allowed) {
        int channels = 2;
        const std::string file = wav16(audio, channels);
        o += ",\"channels\":" + std::to_string(channels) + ",\"seconds\":" + numberJson(kSeconds);
        r.extraContent.push_back("{\"type\":\"audio\",\"data\":\"" + base64(file) +
                                 "\",\"mimeType\":\"audio/wav\",\"annotations\":{\"audience\":[\"assistant\"]}}");
        r.note = "audio sent";
    } else if (wantAudio) {
        o += ",\"reason\":\"The person has not switched sending audio to the AI on.\"";
        warnings.add(ErrorId::McpAudioOff);
    }
    r.structured = o + "},\"warnings\":" + warnings.json() + "}";
    return r;
}

}  // namespace

namespace {

// Where to listen: not one note only, a sound can be loud somewhere else.
struct Scenario {
    std::vector<int> notes;
    int velocity;
    double hold, seconds;
    int ends;  // 0: knobs and macros as they are, -1: all down, +1: all up
};

// The loudest 400 ms of the situation in LUFS; -inf if silent. Nothing: did not compile or was stopped.
std::optional<double> loudest(Document d, const Scenario& s, const std::function<bool()>& stop, double rate, bool guard = false) {
    if (s.ends != 0) {
        for (ParamDoc& p : d.knobs) p.value = s.ends < 0 ? p.min : p.max;
        for (ParamDoc& p : d.macros) p.value = s.ends < 0 ? p.min : p.max;
    }
    PatchCompileResult compiled = compilePatch(toPatchDef(d));
    if (!compiled.patch) return std::nullopt;
    render::Audio audio;
    if (!renderNotes(d, compiled, s.notes, s.velocity, s.hold, d.setting(Setting::MasterGainDb), audio, stop, s.seconds, guard, rate)) return std::nullopt;
    const size_t window = static_cast<size_t>(0.4 * rate), step = window / 2;
    double most = -std::numeric_limits<double>::infinity();
    render::Audio part;
    part.sampleRate = audio.sampleRate;
    for (size_t at = 0; at + window <= audio.l.size(); at += step) {
        part.l.assign(audio.l.begin() + static_cast<std::ptrdiff_t>(at), audio.l.begin() + static_cast<std::ptrdiff_t>(at + window));
        part.r.assign(audio.r.begin() + static_cast<std::ptrdiff_t>(at), audio.r.begin() + static_cast<std::ptrdiff_t>(at + window));
        const double lufs = render::measure(part).lufs;
        if (std::isfinite(lufs)) most = std::max(most, lufs);
    }
    return most;
}

}  // namespace

namespace {

const Scenario kScenarios[] = {
    {{36}, 100, 1.0, 1.5, 0}, {{60}, 127, 1.0, 1.5, 0}, {{84}, 100, 1.0, 1.5, 0}, {{48, 55, 60, 64}, 127, 1.0, 1.5, 0},
    // what follows only if the time allows:
    {{48}, 100, 6.0, 6.0, 0}, {{48}, 100, 1.0, 1.5, -1}, {{48}, 100, 1.0, 1.5, 1}};
constexpr size_t kMustRun = 4;

}  // namespace

std::optional<double> releaseRise(const Document& d, double masterDb, const std::function<bool()>& stop, double sampleRate) {
    Document a = d;
    a.settings[static_cast<size_t>(Setting::MasterGainDb)] = masterDb;
    double rise = 0.0;
    for (size_t i = 0; i < std::size(kScenarios); ++i) {
        const std::optional<double> open = loudest(a, kScenarios[i], stop, sampleRate);
        const std::optional<double> held = open ? loudest(a, kScenarios[i], stop, sampleRate, true) : std::nullopt;
        if (!held) {
            if (i < kMustRun) return std::nullopt;
            break;
        }
        if (std::isfinite(*open) && std::isfinite(*held)) rise = std::max(rise, *open - *held);
    }
    return rise;
}

std::optional<double> loudnessRise(const Document& before, const Document& after, double masterDb, const std::function<bool()>& stop,
                                   double sampleRate) {
    Document a = before, b = after;
    a.settings[static_cast<size_t>(Setting::MasterGainDb)] = b.settings[static_cast<size_t>(Setting::MasterGainDb)] = masterDb;
    // Where the sound before is silent or very quiet, the new one is compared with the usual level of a preset.
    const double usual = kPresetLufs + (masterDb - settingInfo(Setting::MasterGainDb).def);
    double rise = 0.0;
    for (size_t i = 0; i < std::size(kScenarios); ++i) {
        const std::optional<double> now = loudest(b, kScenarios[i], stop, sampleRate);
        const std::optional<double> was = now ? loudest(a, kScenarios[i], stop, sampleRate) : std::nullopt;
        if (!now || (!was && stop())) {
            if (i < kMustRun) return std::nullopt;
            break;
        }
        if (std::isfinite(*now)) rise = std::max(rise, *now - (was && std::isfinite(*was) && *was > -70.0 ? *was : usual));
    }
    return rise;
}

void addRenderFunctions(Functions& f) { f.emplace_back("render_preview", renderPreview); }

}  // namespace sqn::mcp
