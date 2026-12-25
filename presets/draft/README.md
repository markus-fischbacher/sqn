# Preset candidates

Put new candidates for the bank here: one `<id>.sqnpatch` per preset and an entry in `bank.json` (same fields as in
`presets/factory/bank.json`). Nothing in this folder is embedded in the plug-in or listed in the DAW.

- CMake finds the files and adds one test per candidate (`sqn_draft_<id>`); run cmake again after adding one.
- Level: `sqn_bank_tests --dir presets/draft --apply`
- Reference renders: `sqn_bank_tests --dir presets/draft --approve core/tests/renders`
- Listening files: `sqn_bank_tests --dir presets/draft --listen build/hoermappe-draft`

An accepted preset moves to `presets/factory`: the file and its `bank.json` entry, its id at the **end** of
`SQN_BANK_PRESETS` (`core/CMakeLists.txt`), of `programPresetIds()` and of `core/tests/program_list.txt`. Never reorder:
hosts store the numbers.
