// The three reference patches the benchmark measures. They are meant to
// be typical, not pretty: short formulas like the plan's templates.
#pragma once

#include <string>
#include <vector>

#include "engine.h"

namespace sqn {

PatchDef kickPatch();  // Gaussian pitch drop, exponential amp, sine with tanh shaper
PatchDef bassPatch();  // saw plus sine, tanh shaper, filter at control rate
PatchDef padPatch();   // four detuned unison voices, slow filter sweep

std::vector<PatchDef> referencePatches();
const PatchDef* findPatch(const std::vector<PatchDef>& patches, const std::string& name);

}  // namespace sqn
