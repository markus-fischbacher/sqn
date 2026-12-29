# Presets: find, save, compare

A **preset** is a finished sound to play. Click the name at the top: the preset list opens. The arrows ◀ and ▶ beside it step through the list as you have filtered it.

## Finding

- **Search** looks at name, author, description and tags. Cmd+F jumps into it. What it found is marked. If the word is not in the name, the line says where it is.
- **Category**, **tags**, **favourites only** and **factory / own** work together.
- The heart before a name marks a preset as a favourite.
- The diamond after a name means: this preset is your own.
- The arrow keys walk through the list and load at once, so you can listen through it while you play. A double-click loads and closes the list. Esc closes.

## Saving and comparing

- A **star** after the name means: you have changed something. "Back to original" restores the sound as it was loaded.
- **A** and **B** are two places for comparing.
- **Save** only overwrites your own presets. For a factory preset SQN asks for a new name.
- Your presets are in the folder `Library/Klirrwerk/SQN/Presets` in your home folder ("More", then "Open folder").
- You can also drag files ending in `.sqnpatch` onto the window. SQN copies them into your folder; the original stays.
- The master (the output volume) stays when you switch, so the comparison is fair.

## More buttons

- **Save as …** keeps the sound as a new preset of your own, with name, category and tags.
- **Initialise** loads the starting sound. Undo brings the old one back.
- **More**: rename, trash, open folder, import, export as a file, load a patch file, templates and instruments, in the Expert view also the library.
- A DAW project keeps your sound even without a preset: [In Ableton Live and Logic Pro](daw.md).

## What is lost on closing

Switching presets does not ask. **Undo** brings your sound back, including changes you did not save. This history only lives while the project or the app is open. After closing, it and the places A and B are gone. The project keeps only the sound you hear. To keep a state, save it as a preset.

## Automation when you switch presets

- Loading a preset moves the knobs. If your track in the DAW is set to **write** (latch or touch), the DAW may record these jumps as automation. Set the track to read first.
- Existing automation wins again as soon as it next moves the value.
- The names of the knobs belong to the preset, so automation on `k3` controls something else after a switch. Only the macros `m1` to `m8` stay the same.
- The DAW's own preset menu lists the factory presets only.
