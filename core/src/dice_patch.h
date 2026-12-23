// The patch file fields `dice` and `locks` (SPEC-patchformat 3c), kept out of patch_file.cpp. Optional fields: they do
// not change the sound, so they raise no format version and a patch without them keeps its bytes.
#pragma once

#include <string>
#include <vector>

#include "sqn/document.h"
#include "sqn/json.h"

namespace sqn {

// Appends `  "dice": {..},\n` and `  "locks": {..},\n` (nothing for a patch without them; locks of removed slots are not written).
void writeDiceFields(std::string& out, const Document& d);
// Reads both fields and takes them out of `root`. False: `error` says why (SQN-F012, F013, F014). Unknown members of the
// two objects are added to `warnings` (SQN-F015). Slot ids are checked later (checkDiceLockSlots), when the slots are read.
bool readDiceFields(json::Value& root, Document& d, Diagnostic& error, std::vector<Diagnostic>& warnings);
bool checkDiceLockSlots(const Document& d, Diagnostic& error);  // a slot id that no slot has: SQN-F014

}  // namespace sqn
