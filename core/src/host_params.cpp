#include "sqn/host_params.h"

#include <algorithm>

namespace sqn {

const std::vector<HostParamSpec>& hostParamSpecs() {
    static const std::vector<HostParamSpec> specs = [] {
        std::vector<HostParamSpec> v;
        for (int i = 0; i < kNumMacros; ++i) v.push_back({"m" + std::to_string(i + 1), "M" + std::to_string(i + 1), HostParamKind::Macro, i});
        v.push_back({"xy_x", "XY X", HostParamKind::Xy, 0});
        v.push_back({"xy_y", "XY Y", HostParamKind::Xy, 1});
        v.push_back({"master", "Master", HostParamKind::Fixed, static_cast<int>(Setting::MasterGainDb)});
        v.push_back({"glide", "Glide", HostParamKind::Fixed, static_cast<int>(Setting::GlideTime)});
        for (int i = 0; i < kNumKnobs; ++i) v.push_back({"k" + std::to_string(i + 1), "K" + std::to_string(i + 1), HostParamKind::Knob, i});
        for (int i = 0; i < kNumMorphs; ++i) v.push_back({"morph" + std::to_string(i + 1), "Morph" + std::to_string(i + 1), HostParamKind::Morph, i});
        for (int i = 0; i < kFxCount; ++i) {
            const FxInfo& f = fxInfo(static_cast<Fx>(i));
            v.push_back({f.hostId, f.hostName, HostParamKind::Effect, static_cast<int>(settingOf(static_cast<Fx>(i)))});
        }
        for (int i = 0; i < kNumSlots; ++i) v.push_back({"slot" + std::to_string(i + 1) + "_on", "Slot " + std::to_string(i + 1) + " On", HostParamKind::SlotOn, i});
        for (size_t i = 0; i < v.size(); ++i) v[i].version = static_cast<int>(i) + 1;
        return v;
    }();
    return specs;
}

double settingFromNorm(Setting s, float norm) {
    if (isEffectSetting(s)) return fxFromNorm(fxInfo(effectOf(s)), norm);  // linear, or log for the Hz controls
    const SettingInfo& si = settingInfo(s);
    const double n = norm == norm ? std::clamp(static_cast<double>(norm), 0.0, 1.0) : 0.0;
    return std::clamp(si.min + n * (si.max - si.min), si.min, si.max);
}
float settingToNorm(Setting s, double value) {
    if (isEffectSetting(s)) return static_cast<float>(fxToNorm(fxInfo(effectOf(s)), value));
    const SettingInfo& si = settingInfo(s);
    if (!(value == value)) return 0.0f;
    return static_cast<float>(std::clamp((value - si.min) / (si.max - si.min), 0.0, 1.0));
}

}  // namespace sqn
