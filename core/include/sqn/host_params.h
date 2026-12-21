// The parameters the plugin shows to the host (DAW): which ones exist, in which order, with which IDs.
// JUCE-free on purpose, so a test can freeze the list (core/tests/host_param_ids.txt).
//
// Order in the DAW (PLAN "Plugin-Host: Review des Host-Experten"): macros, XY pad, fixed parameters, then the pool.
// DAWs list parameters in this order and cut long lists, so the important ones come first.
//
// FROZEN: IDs are never renamed, reordered, reused or removed once a version is released (saved projects and
// automation refer to them). New parameters are only appended to their group's end of the table below AND get a new
// line at the end of core/tests/host_param_ids.txt; changing a line of that file means breaking saved projects.
// Display names are NOT part of this: the user renames them at runtime (RenameParam), the ID stays.
#pragma once

#include <string>
#include <vector>

#include "document.h"

namespace sqn {

// The "version hint" that VST3 and AU get with every parameter ID (JUCE ParameterID). Why it is the position in the
// list (1, 2, 3 ...): the AU wrapper does NOT list parameters in our order but sorts them by version hint first and by
// the ID hash second (found by sqn_host_tests: with one hint for all, Live and Logic got k1..k9 before the macros).
// A distinct, ascending hint per position gives the DAW order below in AU as well. Appended parameters get the next
// number; a released parameter keeps its hint forever (it is part of the frozen contract with the ID).

enum class HostParamKind : uint8_t {
    Macro,  // m1..m8, document macros (0..1)
    Xy,     // xy_x, xy_y: the XY pad position (document field `xy`, read by formulas as xy_x / xy_y)
    Fixed,  // an automatable patch setting
    Knob,   // k1..k64, pool knobs, mapped onto the knob's own range
    Morph,  // morph1..morph4, morph node positions (0..1), appended after the knobs (frozen list: new IDs only go to the end)
    Effect, // fx_*: the fixed effect controls (effects.h), appended after the morph positions (since 1.2.0). Like Fixed: `index` is the Setting
    SlotOn, // slot1_on..slot8_on: switch of the slot at that POSITION (not its id), appended after the effects. Boolean, 1 = on (default), 0 = bypassed. `index` = position 0..7
};

struct HostParamSpec {
    std::string id;           // frozen string ID
    std::string defaultName;  // shown as long as the document has no name for it; at most kMaxKnobNameChars
    HostParamKind kind;
    int index;  // Macro, Knob, Morph: 0-based; Xy: 0 = x, 1 = y; Fixed: the Setting
    int version = 0;  // version hint = position in the list + 1, set by hostParamSpecs()
};

// All host parameters in DAW order: 8 macros, 2 XY, the fixed ones, 64 knobs, then (since 1.1.0) 4 morph positions and (since 1.2.0)
// the 19 effect controls and (since slot bypass) the 8 slot switches "Slot n On" (by position s1..s8, boolean, default on). PLAN.md wanted the effects "right behind the macros"; that would reorder released parameters (AU
// version hints, saved automation), so they are last (SPEC-effekte, deviation). The morph
// positions are last although they are "important": the order of released parameters is frozen (AU version hints).
//
// Fixed parameters today: `master` (Setting::MasterGainDb) and `glide` (Setting::GlideTime), the settings the audio
// thread takes over live (atomics in the Synth). The limiter ceiling is a safety setting, not automatable. Filter resonance, unison detune and unison width are part of the compiled
// patch: a change reaches new notes only, held notes would ignore the automation, so they join once the engine takes
// them live. Voices, mode, pitch bend range and A4 are not automatable on purpose (a change steals voices or resets held
// notes, or is a one-time tuning choice, not a musical gesture).
const std::vector<HostParamSpec>& hostParamSpecs();

// Fixed settings map linearly: normalised 0..1 <-> [min, max] of settingInfo(). The effect controls too, except the Hz controls (delay low cut
// and high cut), which map logarithmically (SettingInfo::logScale, fxFromNorm in effects.h). The plain value stays Hz everywhere (patch, display).
// Pure arithmetic, safe on the audio thread.
double settingFromNorm(Setting s, float norm);
float settingToNorm(Setting s, double value);

}  // namespace sqn
