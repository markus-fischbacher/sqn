// SPDX-License-Identifier: AGPL-3.0-only
// render_preview (spec 5.2): notes played by a COPY of the patch, through an engine of its own, on the server thread. The
// live engine is never touched and nothing is written to a file.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "render_lib.h"
#include "sound.h"
#include "sqn/clock_clicks.h"
#include "sqn/phrases.h"
#include "sqn/tags.h"
#include "sqn/ui_logic.h"
#include "tools_internal.h"
#include "sqn/mcp/loudness.h"

namespace sqn::mcp {
namespace {

constexpr double kRate = 48000.0, kSeconds = 4.0;
constexpr int kBlock = 128;
constexpr auto kComputeLimit = std::chrono::seconds(10);
constexpr auto kCheckLimit = std::chrono::seconds(6);  // of it, for the check of save_preset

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

// False: stopped (server closing) or over the compute limit. bpm <= 0: no host tempo (120).
bool renderNotes(const Document& d, PatchCompileResult& compiled, const std::vector<Note>& played, double masterDb, render::Audio& out,
                 const std::function<bool()>& stop, double seconds, bool guard = false, double rate = kRate, double bpm = 0.0) {
    Synth synth;
    applyEngineSettings(d, synth);  // voices, unison, filter, limiter, effects: as the patch says
    synth.setMasterGainDb(static_cast<float>(masterDb));
    synth.setGuard(guard);
    applyParams(d, synth);
    synth.setSlotBypass(compiled.patch->bypassMask);
    synth.prepare(rate);
    synth.setPatch(std::move(compiled.patch));

    long long frames = 0;
    std::vector<TimedEvent> events = toEvents(played, rate, &frames, 0.0);
    frames = static_cast<long long>(seconds * rate);
    out.sampleRate = static_cast<decltype(out.sampleRate)>(rate);
    out.l.assign(static_cast<size_t>(frames), 0.0f);
    out.r.assign(static_cast<size_t>(frames), 0.0f);
    std::vector<MidiEvent> block;
    size_t next = 0;
    int count = 0;
    HostInfo host;
    host.tempoKnown = bpm > 0.0;
    if (host.tempoKnown) host.bpm = bpm;
    for (long long pos = 0; pos < frames; pos += kBlock, ++count) {
        if (count % 32 == 0 && stop()) return false;
        const int n = static_cast<int>(std::min<long long>(kBlock, frames - pos));
        block.clear();
        for (; next < events.size() && events[next].pos < pos + n; ++next) {
            block.push_back(events[next].e);
            block.back().offset = static_cast<int>(std::max(0ll, events[next].pos - pos));
        }
        synth.process(out.l.data() + pos, out.r.data() + pos, n, host.tempoKnown ? &host : nullptr, block.data(), static_cast<int>(block.size()));
    }
    return true;
}

Signal signalOf(const render::Audio& a) {
    Signal s;
    s.rate = static_cast<double>(a.sampleRate);
    for (const float v : a.l) s.l.push_back(std::isfinite(v) ? static_cast<double>(v) : 0.0);
    for (const float v : a.r) s.r.push_back(std::isfinite(v) ? static_cast<double>(v) : 0.0);
    return s;
}

// `note`, `velocity` and `hold_seconds`, or the list `notes` with those two as defaults of its entries.
std::optional<ToolResult> readNotes(const json::Value& args, std::vector<PlayedNote>& out) {
    const int velocity = static_cast<int>(intArg(args, "velocity", 100));
    const std::optional<double> hold = numberArg(args, "hold_seconds");
    if (hold && !(*hold >= 0.05 && *hold <= kSeconds)) return toolError(ErrorId::McpRenderLimit, "hold_seconds must be 0.05 to 4.", retryMembers(-1));
    const json::Value* list = args.find("notes");
    if (list == nullptr) {
        out.push_back({0.0, hold.value_or(3.0), static_cast<int>(intArg(args, "note", 48)), velocity});
        return std::nullopt;
    }
    if (args.find("note") != nullptr) return ToolResult::invalid("give note or notes, not both");
    for (const json::Value& item : list->items) {
        PlayedNote n;
        n.note = static_cast<int>(intArg(item, "note"));
        n.velocity = static_cast<int>(intArg(item, "velocity", velocity));
        n.start = numberArg(item, "start_seconds").value_or(0.0);
        const std::optional<double> own = numberArg(item, "hold_seconds");
        n.hold = own ? *own : std::min(hold.value_or(3.0), kSeconds - n.start);
        if (!(n.start >= 0.0 && n.hold >= 0.05 && n.start + n.hold <= kSeconds))
            return toolError(ErrorId::McpRenderLimit, "Each note needs start_seconds from 0, hold_seconds from 0.05 and both together at most 4.",
                             retryMembers(-1));
        out.push_back(n);
    }
    // In the order of time: a key released and struck again at the same moment stays struck.
    std::stable_sort(out.begin(), out.end(), [](const PlayedNote& a, const PlayedNote& b) { return a.start < b.start; });
    return std::nullopt;
}

std::vector<Note> played(const std::vector<PlayedNote>& notes) {
    std::vector<Note> out;
    for (const PlayedNote& n : notes) out.push_back(Note{n.start, n.hold, n.note, static_cast<double>(n.velocity)});
    return out;
}

// Jumps of the loudness. Every oscillator plays a constant instead of its wave, shapers pass it through, filters and
// effects are off: what comes out is the course of the level itself (amp, gate and whatever drives them), so a jump there
// cannot come from a wave and cannot hide in a zero crossing.
constexpr double kClickSeconds = 3.0, kClickHold = 2.6;
constexpr double kClickAfter = 0.1;       // the start of a note may be hard
constexpr double kClickThreshold = 0.007; // second difference against the peak; measured on the factory and AI presets
constexpr double kClickApart = 0.02;      // jumps closer than this are one
constexpr size_t kClickTimes = 8;

Document levelOnly(Document d) {
    for (SlotDoc& s : d.slots) {
        if (s.role == Role::Filter) s.bypass = true;  // kept in place: later slots are counted by position
        const char* formula = s.role == Role::Osc ? "0.5" : s.role == Role::NoteIndex ? "0" : s.role == Role::Shaper ? "x" : nullptr;
        if (formula == nullptr) continue;
        s.formula = formula;
        s.pitchSource = 0;
        s.oversample = 0;
        std::erase_if(d.bindings, [&s](const ConstBinding& b) { return b.slot == s.id; });  // its numbers are gone
    }
    for (int i = 0; i < kSettingCount; ++i) {
        const Setting s = static_cast<Setting>(i);
        if (isEffectSetting(s) && std::string_view(settingInfo(s).name).ends_with("_on")) d.settings[static_cast<size_t>(i)] = 0;
    }
    d.settings[static_cast<size_t>(Setting::Unison)] = 1;
    d.settings[static_cast<size_t>(Setting::PatchGainDb)] = 0;
    d.settings[static_cast<size_t>(Setting::Limiter)] = 0;
    return d;
}

// The macros that are meant to do something: read by a formula or bound to a knob, an effect or the resonance.
std::vector<int> drivingMacros(const Document& d) {
    std::vector<int> out = usedMacros(d);
    for (const MacroBinding& b : d.macroBindings)
        if (b.macro >= 0 && b.macro < kNumMacros) out.push_back(b.macro);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

ToolResult renderPreview(const json::Value& args, ToolContext& ctx) {
    if (ctx.services == nullptr) return noServices();
    const std::string instance = textArg(args, "instance_id");
    const bool wantAudio = boolArg(args, "include_audio"), wantPicture = boolArg(args, "include_picture");
    const double bpm = numberArg(args, "bpm").value_or(0.0);
    std::vector<PlayedNote> notes;
    if (auto no = readNotes(args, notes)) return std::move(*no);
    // What is played: a draft, a saved preset, or without both the instance's patch. Only that one needs an instance; a
    // named one must exist in any case.
    const bool draft = args.find("draft") != nullptr || args.find("draft_id") != nullptr;
    const bool preset = args.find("preset_id") != nullptr, own = !draft && !preset;
    const bool named = args.find("instance_id") != nullptr;
    if ((args.find("draft") != nullptr) + (args.find("draft_id") != nullptr) + preset > 1)
        return ToolResult::invalid("give one of draft, draft_id and preset_id");
    if (!draft && args.find("changes") != nullptr) return ToolResult::invalid("changes go with draft_id");
    const std::string category = textArg(args, "category");
    if (!draft && !category.empty()) return ToolResult::invalid("category goes with draft or draft_id");
    if (own && !named) return ToolResult::invalid("arguments lacks the property instance_id");

    const std::unique_lock<std::mutex> one(ctx.services->render, std::try_to_lock);
    if (!one.owns_lock()) return toolError(ErrorId::McpNotNow, "Another preview is running. Try again.", retryMembers(2));

    Document d;
    std::string draftId;
    if (draft)
        if (auto no = readSentDraft(args, ctx, d, draftId)) return std::move(*no);
    if (!category.empty()) d.meta.tags = withCategory(d.meta.tags, category);
    if (preset)
        if (auto no = readPreset(ctx.services->userDir, textArg(args, "preset_id"), d)) return std::move(*no);
    bool allowed = false;
    CallStatus s = CallStatus::Ok;
    if (named)
        s = ctx.hub.onInstance(instance, [&](InstanceHost& host) {
            if (own) d = host.session().document();
            allowed = host.audioAllowed();
        });
    else if (wantAudio)  // "send audio to the AI" is one setting for all instances
        s = ctx.hub.onAll([&](const std::vector<HostRef>& hosts) { allowed = !hosts.empty() && hosts.front().host->audioAllowed(); });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);

    PatchCompileResult compiled = compilePatch(toPatchDef(d));
    if (!compiled.patch) {
        if (compiled.errors.empty()) return noServices();
        return diagnosticError(compiled.errors.front().diag, "The patch does not compile. get_status shows all errors.");
    }
    const auto deadline = std::chrono::steady_clock::now() + kComputeLimit;
    // True if the instance this preview belongs to has gone; without one, only the server's end counts.
    const auto closed = [&ctx, &instance, named] { return named && !ctx.hub.has(instance); };
    const auto gone = [&ctx, &closed] { return ctx.cancelled() || closed(); };
    const auto stop = [&gone, deadline] { return gone() || std::chrono::steady_clock::now() > deadline; };
    const auto stopped = [&gone] {
        return gone() ? ToolResult::callFailed(CallStatus::UnknownInstance)
                      : toolError(ErrorId::McpRenderLimit, "The preview took more than 10 seconds to compute.", retryMembers(-1));
    };
    // The person's volume does not count here: the client hears every patch alike.
    const double master = settingInfo(Setting::MasterGainDb).def;
    render::Audio audio;
    if (!renderNotes(d, compiled, played(notes), master, audio, stop, kSeconds, false, kRate, bpm)) return stopped();
    const render::Report m = render::measure(audio);
    const Signal signal = signalOf(audio);
    const SoundValues sound = analyse(signal, notes, d.setting(Setting::TuningA4));

    const std::string clicks = clicksJson(d, bpm, stop);
    const std::string clockClicks = clockClicksMember(d, stop);

    // What save_preset would refuse, found with its own check, on a copy (it sets the patch level).
    std::string saveCheck;
    if (draft) {
        const auto checkDeadline = std::min(deadline, std::chrono::steady_clock::now() + kCheckLimit);
        Document checked = d;
        double lufs = 0.0;
        const auto refused = levelDraft(checked, [&gone, checkDeadline] { return gone() || std::chrono::steady_clock::now() > checkDeadline; }, lufs);
        if (gone()) return stopped();
        if (!refused)
            saveCheck = "{\"would_save\":true,\"lufs\":" + numberJson(lufs) + ",\"patch_gain_db\":" +
                        numberJson(checked.setting(Setting::PatchGainDb)) + "}";
        else if (refused->errorId != makeDiagnostic(ErrorId::McpRenderLimit, 0, 1).code)
            saveCheck = "{\"would_save\":false,\"refusal\":" + refused->structured + "}";
        else
            saveCheck = "null";  // the check did not finish in time: nothing to say
    }

    // Each macro at 0 and at 1, everything else as it is, as long as the time lasts.
    std::string macroTest;
    if (boolArg(args, "macro_test")) {
        std::string tested, missed;
        for (const int macro : drivingMacros(d)) {
            const std::string name = "\"m" + std::to_string(macro + 1) + "\"";
            std::array<Profile, 2> at;
            bool done = true;
            for (int end = 0; end < 2 && done; ++end) {
                Document moved = d;
                moved.macros[static_cast<size_t>(macro)].value = static_cast<float>(end);
                PatchCompileResult again = compilePatch(toPatchDef(moved));
                render::Audio other;
                done = again.patch && renderNotes(moved, again, played(notes), master, other, stop, kSeconds, false, kRate, bpm);
                if (done) at[static_cast<size_t>(end)] = profile(signalOf(other), notes);
            }
            if (gone()) return stopped();
            if (done)
                tested += std::string(tested.empty() ? "" : ",") + "{\"macro\":" + name + "," + changeMembers(at[0], at[1]) + "}";
            else
                missed += std::string(missed.empty() ? "" : ",") + name;
        }
        macroTest = "{\"macros\":[" + tested + "],\"not_tested\":[" + missed + "]}";
    }

    ToolResult r;
    int width = 0, height = 0;
    if (wantPicture)
        r.extraContent.push_back("{\"type\":\"image\",\"data\":\"" + base64(picturePng(signal, notes, width, height)) +
                                 "\",\"mimeType\":\"image/png\",\"annotations\":{\"audience\":[\"assistant\"]}}");

    // The instance may have gone while this thread was computing: then there is nothing to say about it. And the person may
    // have switched sending audio off meanwhile.
    const bool sends = wantAudio && allowed;
    if (named)
        s = ctx.hub.onInstance(instance, [&](InstanceHost& host) { allowed = sends && host.audioAllowed(); });
    else if (sends)
        s = ctx.hub.onAll([&](const std::vector<HostRef>& hosts) { allowed = !hosts.empty() && hosts.front().host->audioAllowed(); });
    if (s != CallStatus::Ok) return ToolResult::callFailed(s);

    const auto db = [](double v) { return std::isfinite(v) ? numberJson(v) : std::string("null"); };
    std::string o = "{\"measurements\":{\"peak_db\":" + db(m.peakDb) + ",\"true_peak_db\":" + db(m.truePeakDb) + ",\"lufs\":" + db(m.lufs) +
                    ",\"rms_db\":" + db(render::toDb(m.rms)) + ",\"dc_left\":" + numberJson(m.dcLeft) + ",\"dc_right\":" + numberJson(m.dcRight) +
                    ",\"nan_count\":" + std::to_string(m.nanCount) + ",\"inf_count\":" + std::to_string(m.infCount) +
                    "},\"sound\":" + soundJson(sound) + ",\"clicks\":" + clicks + clockClicks + (draft ? ",\"draft\":true" : "") +
                    (preset ? ",\"preset\":true" : "");
    if (!draftId.empty()) o += ",\"draft_id\":" + jsonString(draftId);
    if (!saveCheck.empty()) o += ",\"save_check\":" + saveCheck;
    if (args.find("notes") == nullptr) {
        o += ",\"note\":" + std::to_string(notes[0].note) + ",\"velocity\":" + std::to_string(notes[0].velocity) +
             ",\"hold_seconds\":" + numberJson(notes[0].hold);
    } else {
        std::string list;
        for (size_t i = 0; i < notes.size(); ++i) {
            const PlayedNote& n = notes[i];
            list += std::string(list.empty() ? "" : ",") + "{\"note\":" + std::to_string(n.note) + ",\"velocity\":" + std::to_string(n.velocity) +
                    ",\"start_seconds\":" + numberJson(n.start) + ",\"hold_seconds\":" + numberJson(n.hold) +
                    pitchAloneMembers(signal, notes, i, d.setting(Setting::TuningA4)) + "}";
        }
        o += ",\"notes\":[" + list + "]";
    }
    if (bpm > 0.0) o += ",\"bpm\":" + numberJson(bpm);
    if (!macroTest.empty()) o += ",\"macro_test\":" + macroTest;
    if (wantPicture) o += ",\"picture\":{\"width\":" + std::to_string(width) + ",\"height\":" + std::to_string(height) + "}";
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

std::string clicksJson(const Document& d, double bpm, const std::function<bool()>& stop) {
    if (std::find(d.meta.tags.begin(), d.meta.tags.end(), "arp") != d.meta.tags.end()) return "null";
    const Document plain = levelOnly(d);
    PatchCompileResult compiled = compilePatch(toPatchDef(plain));
    render::Audio a;
    if (!compiled.patch || !renderNotes(plain, compiled, {Note{0.0, kClickHold, 44, 100.0}}, settingInfo(Setting::MasterGainDb).def, a, stop,
                                        kClickSeconds, false, kRate, bpm))
        return "null";
    // The engine ends with a DC filter (5 Hz, engine.cpp), which would let a held level sink to nothing and leave the peak
    // to whatever moves fastest. Undone here: what is left is the level itself.
    const double r = 1.0 - 2.0 * 3.14159265358979 * 5.0 / kRate;
    std::vector<double> level(a.l.size());
    double peak = 0, before = 0, sum = 0;
    for (size_t i = 0; i < a.l.size(); ++i) {
        const double y = std::isfinite(a.l[i]) ? static_cast<double>(a.l[i]) : 0.0;
        sum += y - r * before;
        before = y;
        level[i] = sum;
        peak = std::max(peak, std::fabs(sum));
    }
    int count = 0;
    std::vector<double> times;
    double strongest = 0, last = -1;
    constexpr size_t kAround = 48;  // 1 ms: the engine spreads a jump of a formula over a few samples
    for (size_t i = std::max<size_t>(2, static_cast<size_t>(kClickAfter * kRate)); peak > 1e-4 && i < level.size(); ++i) {
        const double bend = std::fabs(level[i] - 2.0 * level[i - 1] + level[i - 2]) / peak;
        if (!(bend > kClickThreshold)) continue;
        const double at = static_cast<double>(i) / kRate;
        if (count > 0 && at - last <= kClickApart) continue;
        last = at;
        ++count;
        if (times.size() < kClickTimes) times.push_back(std::round(at * 1000.0) / 1000.0);
        const auto from = level.begin() + static_cast<std::ptrdiff_t>(i - kAround);
        const auto [lo, hi] = std::minmax_element(from, level.begin() + static_cast<std::ptrdiff_t>(std::min(level.size(), i + kAround)));
        strongest = std::max(strongest, (*hi - *lo) / peak);
    }
    if (count == 0) return "{\"count\":0}";
    std::string list;
    for (const double t : times) list += (list.empty() ? "" : ",") + numberJson(t);
    return "{\"count\":" + std::to_string(count) + ",\"seconds\":[" + list + "],\"strength\":" + numberJson(std::round(strongest * 100.0) / 100.0) + "}";
}

std::string clockClicksMember(const Document& d, const std::function<bool()>& stop) {
    std::string slots, names;
    for (const int n : clockClickSlots(d, stop)) {
        slots += (slots.empty() ? "" : ",") + std::to_string(n);
        names += (names.empty() ? "s" : ", s") + std::to_string(n);
    }
    if (slots.empty()) return {};
    return ",\"clock_clicks\":{\"slots\":[" + slots + "],\"hint\":" +
           jsonString("Click at the steps: an Osc or Shaper formula reads " + names +
                      ", a Pitch slot that jumps and is only computed every 32 samples; give " + names +
                      " the role osc (computed every sample, and only read by others).") +
           "}";
}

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
    std::vector<Note> notes;
    for (const int note : s.notes) notes.push_back(Note{0.0, s.hold, note, static_cast<double>(s.velocity)});
    if (!renderNotes(d, compiled, notes, d.setting(Setting::MasterGainDb), audio, stop, s.seconds, guard, rate)) return std::nullopt;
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
