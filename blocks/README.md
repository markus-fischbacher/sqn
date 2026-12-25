# Built-in blocks

`.sqnblock` files (format: `docs/SPEC-bausteine-v0.1.md`), embedded into the core at build time. A new file also goes into
`SQN_BUILTIN_BLOCKS` (`core/CMakeLists.txt`) and needs a reference render (`cmake --build <build> --target approve_renders`).

Candidates nobody has approved by ear yet go into `draft/` (the folder exists only while there are some): they are **not**
embedded, but loaded and tested like the others (`sqn_science_pack_tests`). The same goes for whole sounds in `presets/templates/draft/`. To ship one, move the file up one
folder and add it to `SQN_BUILTIN_BLOCKS`. A sound: move the patch to `presets/templates/`, add its id to
`SQN_LIBRARY_SOUNDS` (`core/CMakeLists.txt`) and to the list in the test, and move its entry from
`presets/templates/draft/sounds.json` to `presets/templates/sounds.json` (name, tooltip, category). Then run
`python3 core/tools/gen_block_help.py`.

`help.json` holds what only the help pages say (what you hear, the idea, one experiment, the knob texts of whole sounds).
`core/tools/gen_block_help.py` makes `docs/help/*/blocks` and `docs/help/*/sounds` from it, the block files, the patches and
`sounds.json`.

Licence of the files in this folder: CC0 1.0 (decision F10), so that a patch carrying a copy of a formula is free to use.
A legal review is still open before the first release.
