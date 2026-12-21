// The host parameter list is frozen: IDs and order must match the checked-in list (core/tests/host_param_ids.txt).
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "sqn/host_params.h"

using namespace sqn;

static int gChecks = 0, gFailures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++gChecks;                                                      \
        if (!(cond)) {                                                  \
            ++gFailures;                                                \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

int main() {
    std::ifstream in(SQN_REPO_ROOT "/core/tests/host_param_ids.txt");
    CHECK(in.good());
    std::vector<std::string> frozen;
    for (std::string line; std::getline(in, line);)
        if (!line.empty() && line[0] != '#') frozen.push_back(line);

    const auto& specs = hostParamSpecs();
    // The checked-in list is the prefix-compatible truth: same IDs in the same order (appending needs a new line in the file).
    CHECK(specs.size() == frozen.size());
    for (size_t i = 0; i < std::min(specs.size(), frozen.size()); ++i) {
        if (specs[i].id != frozen[i]) std::printf("  position %zu: code has '%s', frozen list has '%s'\n", i, specs[i].id.c_str(), frozen[i].c_str());
        CHECK(specs[i].id == frozen[i]);
    }

    // Order of groups: macros, XY, fixed, knobs. Names fit into narrow DAW fields. IDs are unique.
    std::set<std::string> seen;
    HostParamKind last = HostParamKind::Macro;
    int macros = 0, knobs = 0, morphs = 0;
    for (const HostParamSpec& s : specs) {
        CHECK(seen.insert(s.id).second);
        CHECK(s.version == static_cast<int>(seen.size()));  // AU orders by version hint: one ascending number per position
        CHECK(static_cast<int>(s.defaultName.size()) <= kMaxKnobNameChars && !s.defaultName.empty());
        CHECK(static_cast<int>(s.kind) >= static_cast<int>(last));
        last = s.kind;
        macros += s.kind == HostParamKind::Macro;
        knobs += s.kind == HostParamKind::Knob;
        morphs += s.kind == HostParamKind::Morph;
        if (s.kind == HostParamKind::Morph) CHECK(s.id == "morph" + std::to_string(s.index + 1) && s.defaultName == "Morph" + std::to_string(s.index + 1));
        if (s.kind == HostParamKind::Macro) CHECK(s.id == "m" + std::to_string(s.index + 1) && s.defaultName == "M" + std::to_string(s.index + 1));
        if (s.kind == HostParamKind::Knob) CHECK(s.id == "k" + std::to_string(s.index + 1) && s.defaultName == "K" + std::to_string(s.index + 1));
        if (s.kind == HostParamKind::Fixed) CHECK(s.index >= 0 && s.index < kSettingCount);
        if (s.kind == HostParamKind::Effect) CHECK(s.index >= kFirstEffectSetting && s.index < kSettingCount && s.id.rfind("fx_", 0) == 0);
    }
    CHECK(macros == kNumMacros && knobs == kNumKnobs && morphs == kNumMorphs);
    // The effects (1.2.0) come after the morph positions (also appended at the end of the frozen list), all of them, in the order of Fx.
    // (the 8 slot switches come last)
    const size_t fxEnd = specs.size() - static_cast<size_t>(kNumSlots);
    CHECK(fxEnd > static_cast<size_t>(kFxCount) && specs[fxEnd - kFxCount - 1].id == "morph4" && specs[fxEnd - kFxCount - kNumMorphs].id == "morph1");
    for (int i = 0; i < kFxCount; ++i) {
        const HostParamSpec& s = specs[fxEnd - static_cast<size_t>(kFxCount) + static_cast<size_t>(i)];
        CHECK(s.kind == HostParamKind::Effect && s.index == static_cast<int>(settingOf(static_cast<Fx>(i))) && s.id == fxInfo(static_cast<Fx>(i)).hostId);
    }
    CHECK(specs.size() == 8 + 2 + 2 + 64 + 4 + 19 + 8);
    // The slot switches (slot bypass) are appended after the effects: "Slot 1 On" .. "Slot 8 On", by position.
    for (int i = 0; i < kNumSlots; ++i) {
        const HostParamSpec& s = specs[specs.size() - static_cast<size_t>(kNumSlots) + static_cast<size_t>(i)];
        CHECK(s.kind == HostParamKind::SlotOn && s.index == i && s.id == "slot" + std::to_string(i + 1) + "_on" && s.defaultName == "Slot " + std::to_string(i + 1) + " On");
    }
    CHECK(specs[specs.size() - kNumSlots - 1].id == "fx_reverb_qual");

    // Fixed settings map linearly onto their range.
    CHECK(settingFromNorm(Setting::GlideTime, 0.0f) == settingInfo(Setting::GlideTime).min);
    CHECK(settingFromNorm(Setting::GlideTime, 1.0f) == settingInfo(Setting::GlideTime).max);
    CHECK(settingFromNorm(Setting::GlideTime, 7.0f) == settingInfo(Setting::GlideTime).max && settingFromNorm(Setting::GlideTime, std::nanf("")) == settingInfo(Setting::GlideTime).min);
    CHECK(settingToNorm(Setting::GlideTime, settingFromNorm(Setting::GlideTime, 0.25f)) > 0.2499f);

    std::printf("%d checks, %d failures, %zu host parameters\n", gChecks, gFailures, specs.size());
    return gFailures == 0 ? 0 : 1;
}
