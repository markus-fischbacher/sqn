# Specification of preset management v0.1

English translation of `docs/SPEC-presetverwaltung-v0.1.md` as of commit 54d589c, with the editorial corrections of 29.12.2026. The German version is authoritative.

**Status: Approved by Maxx on 23.12.2026.** Document version 0.1, 23.12.2026. Applies to the plug-in (VST3, AU) and the standalone app on macOS Apple Silicon. Windows is deferred (19.12.2026). Phase 3 ran from 23.12.2026 and has been finished since 25.12.2026 (`PLAN-phase3.md`; at the time of finishing, the hand tests for it in Live and Logic had not been done).

What is marked **(decided Vx)** or **(decided K1)** was decided by Maxx on 23.12.2026. Question, options and reason are at the end under “Decisions”. Everything else follows from `PLAN.md`, `PLAN-phase3.md`, the decisions of 23.12.2026 or approved specs. Statements about the code are backed by file and line (state of the branch `docs/phase3-draft`; JUCE 9.0.7). What a DAW does cannot be read from that: such statements are called **assumption** and have a hand test in section 13.

## 1. What is already decided

| Topic | Decision |
| --- | --- |
| Category and favourites | The category is a fixed tag by instrument type, favourites are in a user file. No new patch fields for this |
| Tags | Fixed list, the interface translates them |
| Description | `meta.description` English only |
| Factory presets | Keep their block copies, never updated automatically |
| Bank | 30 presets up to M3, 100 by the release, all −18 LUFS, AGPLv3 like the code (decision Maxx, 24.12.2026) |
| DAW | The preset list is also visible in the DAW's own selection |
| Dice | The heart saves a user preset |
| Security | Files are untrusted, no network |

## 2. Three things, three places

A **preset** is a `.sqnpatch` file that you play as a finished sound. There is no second format (`SPEC-patch-format-v1.0.md`, section 1).

| What | Where you find it | Origin | Where name, tooltip, category come from |
| --- | --- | --- | --- |
| **Preset** (to play) | preset browser | factory presets (`presets/factory`, embedded) and your folder | `name`, `meta.description`, `meta.tags` |
| **Block** (one formula) | library | `.sqnblock` | the block file |
| **Whole sound** (teaching example made of several slots) | library, the same list | `presets/templates` and new ones such as Shepard or Doppler | companion file, see below |

The rule for you: **to play go into the preset browser, to build and learn go into the library.** Templates and whole sounds therefore do not appear in the preset browser **(decided V1)**. Otherwise “Herzschlag” (heartbeat) would be there twice. The template choice at an empty start stays as approved, it is only a second entrance to the same files. The four instruments in it (Kick, Bass, Pad, Arp) are factory presets. “Empty” is a template and not a whole sound in the library.

**Tooltip and category of a whole sound** (`SPEC-blocks-v0.1.md`, section 1, passes this question here): blocks need the tooltip in German and English, but a patch has only an English description. So beside the patches there is **one** companion file `presets/templates/sounds.json` **(decided V2)** with, per entry: `id` (file name without extension), `name` (de, en), `tooltip` (de, en, at most 80 characters), `category` (a value from the block list `template`, `chaos`, `physics`, `sequence`, `rhythm`, `fractal`). The patch format stays unchanged. The texts of the templates move there from `texts.json`, so that there stays one source. A test requires a complete entry and a reference playback for every whole sound. The library reads the roles from the slots of the patch.

**Built like this (23.12.2026):** `sounds.json` is the only source for name, tooltip and category, also for the help pages. Whole sounds that are not start templates are in `SQN_LIBRARY_SOUNDS` (`core/CMakeLists.txt`) and only in the library; the start choice stays. Per entry two details are possible for “Listen”: `note` (MIDI number, otherwise 36) and `seconds` (held duration, otherwise 2). Candidates have their own file `presets/templates/draft/sounds.json`; nothing from the `draft/` folders gets into the plug-in.

There are no whole sounds of your own in version 1: what you save yourself is a preset.

## 3. Categories and tags

What is stored is always the **id** (lower case, ASCII, English) in `meta.tags`. The interface translates it. **Why:** a preset stays findable in both languages, and “dunkel”, “Dunkel” and “dark” never stand side by side.

**Categories (decided V3).** Every preset has exactly one. The order of the table is also the precedence.

| Id | German | English |
| --- | --- | --- |
| `kick` | Kick | Kick |
| `percussion` | Percussion | Percussion |
| `bass` | Bass | Bass |
| `lead` | Melodie | Lead |
| `arp` | Arpeggio | Arp |
| `stab` | Stab | Stab |
| `pad` | Fläche | Pad |
| `fx` | Effekt-Klang | FX |

**Further tags (decided V4),** any number:

| Group | Ids (German / English) |
| --- | --- |
| Genre | `techno` (Techno), `house` (House), `trance` (Trance), `dnb` (Drum & Bass), `dubstep` (Dubstep), `ambient` (Ambient) |
| Mood | `dark` (dunkel / dark), `bright` (hell / bright), `soft` (weich / soft), `hard` (hart / hard), `warm` (warm / warm) |
| Kind | `sequence` (Sequenz / sequence), `pluck` (gezupft / pluck), `sustained` (gehalten / sustained) |

Rules:

- If a preset has several category tags, the first in the precedence order counts, the others act like normal tags. So the kick (`percussion`, `kick`) gets the category Kick.
- Without a category tag a preset is under “Uncategorised” (German “Ohne Kategorie”).
- Unknown tags (written by hand or from a newer version) are kept when saving, shown raw in the details and found by the search, but not offered as a filter.
- The limits of the format apply: at most 16 tags of 32 characters each (`core/include/sqn/document.h:137-138`).
- The list is a file in the core (one source for interface, dice and MCP). Ids are never renamed or reused.

### 3a. Names of macros and knobs (25.12.2026)

**Decided (Maxx):** the names in the shipped sounds stay as they are (German). The English interface shows English ones.

**Decided (Maxx, 25.12.2026):** “Ausklang” is **“Tail”** in English (not “Decay”: depending on the sound the macro also controls the ringing out after release). The parameter names for the DAW **stay German**. The rest of the word list is approved as it is.

- **The file stays unchanged.** One name per macro and knob is stored, without a new field. A fixed word list in the core (`core/include/sqn/param_names.h`, like the tag list) assigns an English word (at most 14 characters) to every shipped German name. **Why:** bytes and checksums of the presets stay the same, older versions read the files as before.
- **Only the display translates, and only into English.** The German interface always shows the stored name. A name that is not in the list appears as typed in both languages. The number that a second block of the same kind appends stays (“Glanz 2” becomes “Shine 2”). Words that also exist in English (Tempo, Drive, Filter) stay unchanged.
- **Renaming:** the input field starts with the name shown. If it stays unchanged, nothing is stored and the sound does not count as changed. What you type is stored as typed.
- **Limit:** if you type a German word from the list yourself (for example “Biss”) and switch to English, you see the English word (“Bite”). Your word stays stored, and the meaning is the same. Whether a name comes from you or from the factory is deliberately not stored.
- **Not translated:** the parameter names that the DAW gets (they stay at the stored name because hosts remember them and the language can be switched per computer), files, diagnostics and the search (it does not search knob names).
- **New names:** `sqn_param_names_tests` collects all names from factory presets, templates, whole sounds, dice recipes and built-in blocks and fails if one is missing in the list. The shipped sounds have no slot, morph or XY names; if one got some, the test fails too.

**Today's files:**

| File | Tags today | Result |
| --- | --- | --- |
| `factory/kick` | `percussion`, `kick` | category Kick |
| `factory/bass` | `bass` | category Bass |
| `factory/pad` | `pad` | category Pad |
| `factory/arp` | `arp`, `sequence` | category Arp, tag sequence |
| `factory/init` | `init` | no category, no list entry: reachable via “Initialise” **(decided V5)** |
| the 95 presets of the bank (`factory/bank.json`, 30 since 25.12.2026, 65 since 28.12.2026) | exactly one category, plus genre, mood, kind | category and tags from the list above |
| `templates/*` | `template` | not presets (section 2), `template` stays only a marker |

### 3b. Mark “by AI” (26.12.2026)

**Approved by Maxx on 26.12.2026**, the look is still to be approved.

- The mark is the reserved tag id `ai` (German “von KI”, English “by AI”), in the same list as the others, but not an ordinary kind: it is neither in the filter “Tags” nor among the tags an AI can choose. **Why a tag:** the file format stays, and older versions keep unknown tags when saving and show `ai` raw.
- **It is set only by SQN**, at every save through the AI access. Saving by hand never sets it.
- **It stays** when you load such a preset, change it and save it under a new name: the sound comes from the AI. In the dialog “Save as” you can deselect it; the button for it is only there where the sound has the mark. “Roll new” and “Initialise” start without it, “Mutate” keeps it.
- **Browser:** if there is at least one preset with the mark, the button **“by AI”** stands beside “Tags”; it shows only these. Without such a preset the button is missing, and a previously chosen filter has no effect. In the details the mark is in the line with category and origin.
- If 16 tags are already used, the last one that is no category gives way.
- The factory presets do not carry the mark (state 29.12.2026).
- A file that already carried the tag `ai` by hand counts as marked from now on. Files are never rewritten for this.

## 4. User folder

Folder: `~/Library/Klirrwerk/SQN/Presets/`, beside `Themes/`. The parent folder comes from `UserSettings::folder()` (`src/plugin/UserSettings.cpp:5-10`), `SQN_USER_DIR` replaces it (tests).

```
~/Library/Klirrwerk/SQN/
  settings.xml
  favourites.json
  Presets/
    Mein Bass.sqnpatch
  Themes/
```

- Only `*.sqnpatch` directly in `Presets/`, no subfolders. Files starting with `_` or `.` are ignored. **Why:** the same rule as for themes, and categories are tags, not folders.
- The folder is created at the first save or at “Open folder”, with a `README.txt`.
- Factory presets are embedded in the program (`core/CMakeLists.txt:68-79`) and therefore write-protected. An update never overwrites your files.

**Limits (decided V6):** at most 1 MiB per file (applies already, `core/include/sqn/patch_file.h`, `kMaxPatchFileBytes`), at most 2000 files. Beyond that the browser shows “2000 of N files read” (selection: the first by file name).

**Broken and huge files:**

- The size is checked before reading, and at most 1 MiB plus 1 byte is read. **Why:** a file can grow between checking and reading.
- Reading is done with `parsePatch` (strict, without exceptions). A rejected file is not in the list but in an area “Not readable (n)” with file name and error ID. SQN never changes or deletes it.
- A preset with a formula error is readable, is in the list and shows the error on the slot after loading.
- All texts from files are data: remove control characters, draw only as plain text, never as a link or command.
- Symbolic links to folders are not followed.

**Favourites:** `favourites.json` contains only a version number and a list of keys: `factory:<id>` or `user:<file name>`. Writing means: read anew, change, replace atomically. So a second instance loses nothing that the first has just saved. If the file is unreadable, it is renamed to `favourites.bad.json` before the first write, not overwritten. Keys without a file stay (the file may come back). **As built (state 29.12.2026):** while writing, SQN locks the empty file `favourites.lock` beside it, so that two programs write one after the other too. If `favourites.bad.json` exists already, the next backup is called `favourites.bad.2.json` and so on.

**Changes from outside:** while the browser is open, SQN checks the folder about once a second (name, size, time stamp), as the theme manager does. It is always checked on opening. If the file of the preset just loaded disappears or changes, the sound stays unchanged. The name gets the mark “changed”, and saving asks instead of silently overwriting the outside change.

## 5. Browser

The preset name in the header opens the browser as a layer over the whole editor (like help and template choice). It replaces today's menu (`src/plugin/PluginEditor.cpp:1338-1349`) and is the same in the simple and the expert view.

**Header:** `◀` preset name `▶`. At 800×500 there are today 120 points of room for the name button (`PluginEditor.cpp:356`). The arrows are each at least 18 points wide, the name is shortened, the tooltip shows it whole. Whether the arrows fit without moving other elements is decided by the layout test.

**As built (state 29.12.2026):** the arrows (18 points each) sit inside the room for the preset name, nothing else moves. Including the arrows, this room is 120 points below 960×600, 128 points from 960×600 and 190 points from a width of 1200 points.

**Layout at 800×500 (decided V7):**

```
Search [                  ]  [♥ Favourites only]  [All | Factory | Own]  [×]
Category: All Kick Percussion Bass Lead Arp Stab Pad FX
Tags:      [▾ 2 chosen]
+-----------------------------------+------------------------------+
| ♥ Name              Category      | Name, Author, Tags           |
|   ...  (at least 10 rows)         | Description (English)        |
+-----------------------------------+------------------------------+
[Initialise] [Save] [Save as …] [More ▾]
```

“More” contains: rename, move to trash, open folder, import, export as a file, load patch file, templates and whole sounds.

**As built (state 29.12.2026):** at the top there are also the title “Presets” and the button “?” (help). At the bottom, beside the buttons shown, are “Back to original”, “A”, “B” and the copy button (“A → B” or “B → A”), under the details “Mark as favourite” or “Remove favourite”. The last entry in “More” is called “Templates and instruments …” and opens the start choice. In the expert view “Library …” follows, the whole sounds are there.

**List and search:**

- Sorted by category (order from section 3), within it by name ignoring upper/lower case. Factory and own presets stand mixed, own ones carry a mark (a shape, not colour alone).
- Search in name, author, description and tags (id, German and English word). Upper/lower case and umlaut dots do not count. Several words must all occur. Formula text is not searched. The places found are marked in name, category and details (wish of Maxx, 27.12.2026). If a word is not in the name, the row names the place behind it: tag, author or a piece of the description.
- Filters work together: exactly one category or “All”, several tags (all must match), favourites, origin. Search and filters apply until the plug-in window closes and are not in the patch.
- A click or Enter loads. The browser stays open so that you can listen through. A double-click loads and closes it (Maxx, 27.12.2026). No listening on hover.
- **Previous and next** go through the currently filtered list and jump from the end to the beginning. If the loaded preset is not in it, the first entry counts.

**Keyboard:** arrow up/down selects and loads (Maxx, 27.12.2026; before only Enter loaded), with a held key only after 0.12 s of rest, so that not every row becomes an undo step. Enter loads immediately, Esc closes, Cmd+F goes into the search, Tab moves through the controls. Keys only work when the plug-in has the focus. In the app the search field keeps its keys, the computer keyboard then plays no notes (approved rule for text fields).

**Mark “changed”:** an asterisk after the name plus tooltip. When loading or saving, SQN remembers a copy as the **original**. The mark stands when the patch differs from it after a command, undo or redo, and goes away when it is equal again. Values that only DAW automation moves (`Cause::Host`) do not set the mark.

**Unsaved changes on a preset change (decided V8):** no dialog. The change is an undo step (approved in `SPEC-user-interface-v1.0.md`, section 3), a `SetPatch` as today (`PluginEditor.cpp:1363`). The status line says: “Changes discarded, Undo brings them back.” A limit that the help must name: the history (200 steps, `core/include/sqn/session.h`) is lost when the project or the app is closed.

## 6. Original, A/B, initialise

- **Back to original:** puts in the original via `SetPatch`, one undo step. Only active when the mark stands.
- **A/B (decided V9):** two places per instance, only in memory. At the start A and B are equal. Switching remembers the current state in the place left (with name and original) and loads the other as `SetPatch`. “Copy A to B” makes them equal. The DAW project saves only the audible state.
- **Initialise:** loads `factory/init` (the same sound as a new instance) as `SetPatch`, without asking. The result has no origin: “Save” becomes “Save as”.

**After reloading a project** only the patch is there: `getStateInformation` writes exactly the patch bytes (`src/plugin/PluginProcessor.cpp:574-579`). Origin, original and A/B are missing. **(decided V10)** If the loaded state carries the name of exactly one preset, that one is the origin. The original is then the file, the mark follows from the comparison. Otherwise the loaded state is the original and has no origin. **Added (state 29.12.2026):** since Phase 4 the state can additionally carry the note `ai_unreleased` after the patch fields: the sound comes from the AI and has not yet been kept (`SPEC-mcp-v0.1.md`). The note changes nothing about the sound, and preset files do not get it.

## 7. Save, rename, delete

Supreme principle: **SQN never loses a file of yours.**

| Action | Rule |
| --- | --- |
| Save | Only for an own preset with an origin. For a factory preset or without origin “Save as” opens |
| Save as | Dialog in the plug-in layer: name, category, tags, author, description. The target is always `Presets/` |
| Overwriting another preset | Confirmation with both names. The old file goes to the trash first **(decided V11)** |
| Rename | Own ones only. Changes `name` and file name, takes the favourite key along |
| Delete | Own ones only, with confirmation, `File::moveToTrash` (on the Mac `trashItemAtURL`, `juce_Files_mac.mm:294-306`). If that fails, nothing is **deleted** |
| Export, import | “Export as a file” and “Load patch file” stay as today, with a free choice of place |

- **Unknown fields (Maxx, 24.12.2026):** if the file has fields that this version does not know (`SQN-F015`), “Save” first puts it into the trash, like “Rename”. If that does not work, nothing is overwritten (`SQN-R005`). Without unknown fields it is replaced as before. **Why:** the new file does not contain these fields.
- **Write atomically:** into a hidden temporary file in the target folder, check the length, then replace. `savePatchFile` does it this way already (`PluginEditor.cpp:1427-1443`). If the disk is full, the old file stays whole.
- What is saved is `serializePatch(document())`, not `Session::save()`. **Why:** after a rejected state `save()` deliberately returns the old bytes that were not loaded (`session.h`, `save()`). Those belong into the DAW project, not into a new preset.
- **Name:** 1 to 64 characters (patch format). Forbidden are `/ \ :`, control characters, `_` or `.` at the start and the device names of Windows (`CON`, `PRN`, `AUX`, `NUL`, `COM0`–`COM9`, `LPT0`–`LPT9`, also with an extension), on all systems, so that a preset can be a file everywhere (24.12.2026). An existing file with such a name is still loaded. The file name is the name plus `.sqnpatch`. If it is too long for the file system, the dialog rejects it.
- **Duplicate names (decided V12):** names are unique across factory and own ones, ignoring upper/lower case and independent of the Unicode spelling. When saving, the next free number is suggested (“Bass 2”). If duplicates come from outside, both appear, with the file name in the details.
- If someone moves or changes the file from outside, section 4 applies: ask.
- **Dice heart:** saves without a dialog as a new preset “Würfel <Typ> <Seed>” (dice <type> <seed>), category from the dice type, favourite set **(decided V13)**. Never overwriting: if the name is taken (for example after two mutations with the same seed), a number is added (V12). Existing category tags are replaced by the type, the other tags stay, so that the preset has exactly one category. A second heart on the same, unchanged roll creates nothing new (`SPEC-dice-v0.1.md`, W14).
- **Licence field:** `meta.licence` of a factory preset is taken over at “Save as” **(decided V14)**.

**Undo and files:** undo concerns the patch, never files. Saving, renaming and deleting are not undo steps. For that there are confirmation and trash.

## 8. Import by drag and drop

- The target is the whole plug-in or app window, only `.sqnpatch` files are accepted.
- Each file is checked as in section 4, then **copied** into `Presets/`. The original stays. Never overwrite: on a name clash a number is added. A byte-identical existing file is not created twice.
- Exactly one file is loaded afterwards, several are only imported. The message names: imported n, rejected m (with reason).
- At most 100 files per drag, folders are rejected.
- **Assumption:** Live and Logic pass files from the Finder through to the plug-in window (test H5). The button “Import” with file selection works in any case.

## 9. Threads and loading while playing

- A service `PresetLibrary` (core, without the JUCE interface) reads the folder on a **background thread** and hands the interface an immutable list. The audio thread never reads files and does not know the list. Nothing is read when the plug-in is constructed (DAW scan).
- Factory presets are read once and are there immediately. Own ones may appear later (“Reading your presets …”).
- Loading (parse, `SetPatch`, compile) happens on the message thread. `Session` is not built for other threads.
- Writing (save, import) runs on the same background thread. The result comes back as a message.

### 9.1 Held notes when a whole patch changes (decided K1)

This rule is only stated here. The dice spec refers to it.

**A whole patch changes** when a preset is loaded (browser, previous and next, DAW program, file), a template or a whole sound, at A/B, “Back to original”, initialise, at every roll (roll new, mutate, previous and next roll) and at undo and redo of these steps.

| What | What happens |
| --- | --- |
| Sounding voices, fading ones too | fade out in about 10 ms |
| Held keys | restart with the new patch, as if struck anew with the same velocity. The voice mode and voice count of the new patch apply (in mono the key pressed last sounds) |
| Reverb and delay tails | keep sounding (`SPEC-effects-v1.0.md`, section 5) |

**Why:** you always hear what is displayed. Without the rule a held note keeps playing the old sound but already reads the new knob values and can suddenly sound loud or skewed.

**Knob values:** holding the old voices at their old values during the 10 ms is therefore not necessary. The test checks that nothing crackles.

**Formula changes while typing** stay as today: a held note keeps its old formula, new strikes take the new one. Knob and macro values still apply to all voices together, so to the old formula too. One thing changes: **a newer version never waits for an old note.** Today the engine holds at most one old patch, and as long as a voice uses it, every further version stays waiting (`core/src/engine.cpp`, `pickUpPatches`). Whoever changes twice while a note is held hears nothing new the second time, not even on new notes. This queue is fixed. Exactly how is decided while building. **Done (23.12.2026, `PLAN-phase3.md`, package 7a):** formula changes no longer wait for old notes; the function `pickUpPatches` no longer exists.

**Order:** this is work in the core, with its own test, and comes **before** the dice interface and the preset browser (`PLAN-phase3.md`, package 7a).

**Sustain pedal (decided, Maxx, 23.12.2026):** notes held only by the pedal (key already released) also restart with the new patch and stay held until the pedal comes up. **Why:** otherwise too a note with pedal counts as held (`gate` stays 1, formula language).

**Automation of the DAW:**

- Loading a preset writes every changed host parameter as a gesture (begin, value, end; `PluginProcessor.cpp`, `syncHostFromDocument`). **Assumption:** if the track is on write (latch, touch), the DAW records these values (test H6). The help says so.
- Existing automation wins as soon as it moves the value the next time. Until then the value of the preset applies (`pollHostParams` reacts only to changes of the host value).
- The parameter IDs stay, the names follow the preset. So automation on `k3` controls something else after the change. Only the macros are meant to be stable. A macro that binds a knob wins as today.
- A preset brings **all** settings with it, also master, scale and A4 tuning. **(decided V16)** The master (`master_gain_db`) stays where it is on a preset change, everything else comes from the preset. This applies just the same to A/B, “Back to original”, initialise and the dice history (decided, Maxx, 23.12.2026). **Why:** otherwise when comparing, one side sounds better only because it is louder. Only “Load patch file” and project loading bring their own value along, as today.

## 10. The DAW's preset selection

**Before Phase 3:** one program “Default”, switching does nothing (`src/plugin/PluginProcessor.h:83-87`).

**Looked up in JUCE** (`juce_audio_plugin_client`):

| Finding | Place |
| --- | --- |
| VST3: one program list “Factory Presets”, names from `getProgramName` | `_VST3.cpp:449-486` |
| VST3: from two programs on, an additional automatable parameter “Program” (ID `prst`) arises, whose number of steps is set once at creation | `_VST3.cpp:717-731`, `1021-1037` |
| VST3: a saved value 0 to 1 is converted into a number with the program count | `_VST3.cpp:1085-1092` |
| VST3: `setCurrentProgram` comes from the controller, only when the number changes. The audio path only sets the parameter | `_VST3.cpp:1042-1046`, `3722-3725`, `1483` |
| VST3: `updateHostDisplay(programChanged)` writes the parameter “Program” as a gesture (so it can be recorded) | `_VST3.cpp:1528-1546` |
| AU: factory presets arise from `getNumPrograms` and `getProgramName`, a selection calls `setCurrentProgram` | `_AU_1.mm:1620-1668` |
| Neither VST3 nor AU report a **changed list** (no `notifyProgramListChange`, no `kAudioUnitProperty_FactoryPresets`) | search without a hit |
| AU: the project saves preset name and our bytes. On loading the number becomes −1, `setCurrentProgram` is not called | `AUBase.cpp:1755`, `1876-1891`, `_AU_1.mm:870-925` |

**Consequences and rules:**

- **The DAW shows only factory presets.** Own presets change the list at run time, and that does not arrive reliably anywhere. They are in the SQN browser **(decided V17)**.
- The list is immutable for the whole lifetime of an instance. So `getProgramName` may come from any thread.
- **Numbers are for ever:** new presets only at the back, never re-sort or delete anything. A withdrawn preset keeps its place. A test compares the list with a stored file, like `core/tests/host_param_ids.txt`.
- **Order (25.12.2026):** 1 to 4 are Kick, Bass, Arp, Pad. Then follow the 30 presets of the bank, by category as in the browser (section 3), within a category in the order of `presets/factory/bank.json` (programs 5 to 34). From the first beta on this order is frozen for hosts. On 28.12.2026 65 presets were added (programs 35 to 99), again by category among themselves, within a category in the order of the listening folder (by name). They are in no beta, the order becomes fixed with the next release. Further presets come at the end, even if their category is further to the front. The browser sorts independently of this.
- **More than 127 factory presets (decision Maxx, 28.12.2026, not yet built):** the bank may have more than 127 factory presets. The DAW list stays at 128 places; presets without a place in it are only in the preset browser of SQN. State 29.12.2026: 99 factory presets, 28 program places are free, and `core/tests/preset_test.cpp` still requires fewer than 128.
- **Program 0 is called “Aktueller Klang”** (with a system language other than German “Current sound”) and does nothing. It is also the state after a new instance and after loading a project. **Why:** some hosts call a program selection again after loading (**assumption**, test H2), which would otherwise overwrite the saved sound.
- **Fixed length (decided V18):** the list always has 128 places: program 0, then the factory presets, the rest is free and does nothing. **Why:** if the list grew from 30 to 100, the conversion in VST3 would shift, and recorded automation of “Program” would choose a different preset. Price: empty entries in the DAW.
- `setCurrentProgram` and `setStateInformation` can come from another thread. Loading always happens on the message thread; the caller waits at most 2 s for it and returns otherwise. Loading follows as soon as the message thread is free; until then the old sound plays, and saving delivers what was loaded last. **Why:** if the host itself waits for the caller, otherwise both would hang for ever. A program selection is a `SetPatch` with the same rules as in the browser, one undo step.
- When you load a factory preset in SQN, SQN reports its number (`programChanged`), for own presets 0.
- **(approved by Maxx, 24.12.2026)** With VST3, Ableton Live remembers the value of “Program” itself and sets it again after restoring a state (observed after duplicating a track and on opening a set). So only for VST3: the first program selection of the host shortly after a loaded state (about 10 s, until you work on the sound) loads nothing if the sound already has the name of this factory preset; it never overwrites a state that this version cannot read. **Why:** otherwise the factory preset lies over your changed sound. Price: if you choose exactly the same program by hand at exactly this moment, nothing happens the first time.
- **(approved by Maxx, 24.12.2026)** If the host chooses the program (VST3), SQN does not report the number back to it again. **Why:** Live takes the report as an operation and switches off the automation of “Program” after the first change.
- The DAW has its own storage (for example `.aupreset` in Logic, `.vstpreset`). It contains our patch bytes and does not appear in the SQN browser.

**What is in the DAW project:** the patch bytes with name, tags and description. No file path. A project therefore sounds the same even without the preset file.

**Assumptions about the hosts:** Logic shows AU factory presets in the preset menu of the plug-in window. Whether and where Live shows a VST3 program list or AU factory presets is open (test H1). If Live does not show them, the gate goal “visible in the DAW” is reachable there only via the parameter “Program” or not at all.

## 11. Standalone app

- Same browser, same folder. No program list of a DAW.
- The app remembers the last patch (`app_patch`, `src/plugin/StandaloneApp.cpp:91-109`). Origin after the restart as in V10.
- On quitting there is no confirmation, the state is kept in `app_patch`.
- MIDI program change chooses no preset in version 1 **(decided V19)**.

## 12. Error IDs

New range `SQN-R`, numbers from 6000 (`SQN-B` takes 4000, `SQN-D` of the dice 5000), own file `core/errors/errors_presets.json` **(decided V20)**. Structure like the other catalogues (what, where, what to do, de/en, help page). Errors in the file content keep their `SQN-F` and `SQN-C` IDs.

| Id | Case | Consequence |
| --- | --- | --- |
| `SQN-R001` | folder cannot be created or read | factory presets keep working |
| `SQN-R002` | writing failed (disk full, permissions) | old file unchanged |
| `SQN-R003` | name invalid or too long | dialog stays open |
| `SQN-R004` | name taken | suggestion with number |
| `SQN-R005` | trash not possible | nothing is deleted |
| `SQN-R006` | file was changed or removed from outside | confirmation |
| `SQN-R007` | import rejected (with `SQN-F`/`C` ID) | file not copied |
| `SQN-R008` | too many files in the folder | notice, first 2000 |
| `SQN-R009` | `favourites.json` unreadable | backed up, created anew |

## 13. Tests

**Automatic:**

- Core: category precedence, unknown tags stay, every shipped file uses only ids from the list, and every factory preset except Init has a category. Search and filters in both languages.
- Files: broken, empty, huge, truncated, 2001 of them, symbolic links, duplicate names, umlauts and spaces in the path. Writing into a write-protected folder. Fuzzing for `favourites.json` and file names.
- “No data loss”: after every action from section 7 every old content still exists as a file or in the test trash (the trash can be replaced in the test).
- Interface: 800×500 and 960×600, both languages, all themes, keyboard only.
- Engine (K1): five changes while a note is held, each time the newest patch is audible, no click, effect tail keeps sounding (RTSan as before). In addition: two formula changes while a note is held, a new strike plays the second.
- Host: program list equal to the stored file, `setCurrentProgram` from a foreign thread, load a state and then program 0 changes nothing, pluginval, `auval`, VST3 validator.

**By hand (Live, at the end Logic):**

| No. | Test | Clarifies |
| --- | --- | --- |
| H1 | Load the plug-in as VST3 and AU and look for the preset list in Live and Logic | where the list is visible |
| H2 | Choose a preset, change it, save the project, reopen. Likewise after duplicating the track | whether the host overwrites the sound with a program |
| H3 | Automate the parameter “Program” and play, also offline bounce | whether program automation works |
| H4 | Save and load the DAW's own preset | interplay with `.aupreset` and `.vstpreset` |
| H5 | Drag a `.sqnpatch` from the Finder into the window | drag and drop |
| H6 | Track on latch, change preset | what is recorded as automation |
| H7 | Save, open folder and trash in Logic (AU) | whether the host restricts access to the folder |

## 14. Contradictions and gaps

1. **Bilingual tooltip versus English description:** `SPEC-blocks-v0.1.md` requires tooltips in de and en (`SQN-B008`), decision 7 allows presets only English. **Settled (V2)** for whole sounds, section 2.
2. **Two meanings of “category”:** blocks by science pack line, presets by instrument type. The interface never shows both in the same list. **Settled (V1, V3).**
3. **“Preset list in the DAW”:** `PLAN.md` says this in general. JUCE cannot report the list at run time, so own presets do not appear there. **Settled (V17):** factory presets only.
4. **Factory presets in the system folder:** `PLAN.md` (row “Installer”) puts them write-protected into a system folder. The code embeds them. This spec follows the code. Noted with a date in `PLAN.md`.
5. **Names “without special characters”:** so in `PLAN.md`. The template “1/x sine” contains `/`. As a whole sound it has no name as a file name, section 7 applies only to presets. Whether umlauts are special characters `PLAN.md` does not say; this spec allows them.
6. **Preset checklist:** `PLAN.md` wants aftertouch to have been tried. The language has no aftertouch input. **Decided (Maxx, 24.12.2026):** aftertouch as a formula input comes after the beta.
7. **To be clarified before the bank** (`PLAN-phase3`, contradiction 7): “reset phase per note” and the quality levels are missing as a setting. Both are not part of this spec. **Decided (Maxx, 24.12.2026):** one quality level; switch “Oscillation start: same / varying” per patch instead of “reset phase”.
8. **Status of the interface spec:** its head says “Draft”, individual sections are approved.
9. **Done (23.12.2026):** `SPEC-formula-language-v1.0.md` says that running voices keep the old state at a patch swap. A note is there now: from Phase 3 on, K1 applies to the change of whole patches.
10. **Done (Maxx, 23.12.2026):** V16 only named the “preset change”. The master also stays at A/B, “Back to original”, initialise and in the dice history (section 9).

## Decisions (Maxx, 23.12.2026)

Maxx decided all open questions on 23.12.2026. Where nothing else is stated, the draft's recommendation applies. The column “Options” shows what was on offer.

| No. | Question | Options | Decided and reason |
| --- | --- | --- | --- |
| V1 | Do templates and whole sounds also appear in the preset browser? | (a) no, only in the library; (b) yes, with their own mark; (c) templates as presets, new whole sounds only in the library | (a). Every thing has one place |
| V2 | Where do tooltip and category of whole sounds come from? | (a) companion file `sounds.json`; (b) from `meta`, tooltip English only; (c) new patch fields | (a). Bilingual without a format change |
| V3 | Which preset categories? | (a) the eight from section 3; (b) additionally snare and hi-hat instead of percussion; (c) only the seven types of the vision, without percussion | (a). Covers vision and today's files without almost empty categories |
| V4 | Which further tags? | (a) the list from section 3; (b) a smaller list with mood only; (c) you give your own list | (a). Follows “genre, instrument type, mood”, extending always works |
| V5 | Is Init in the list? | (a) no, only “Initialise”; (b) yes, without category; (c) yes, own category | (a). Init is a starting point, not a sound of the bank |
| V6 | Limit for the folder? | (a) 2000 files; (b) 500; (c) none | (a). Far above the need, keeps reading bounded |
| V7 | Layout of the browser? | (a) layer with list and details; (b) pop-up menu by categories; (c) fixed column in the window | (a). Search and filters do not fit into a menu, a column not into 800×500 |
| V8 | Unsaved changes on a change? | (a) no dialog, undo; (b) always ask; (c) ask, can be switched off | (a). Listening through stays fluent, the step can be reverted. Price: gone after closing the project |
| V9 | How does A/B work? | (a) two places, switching is an undo step; (b) switching without history, own history per place; (c) A is always the original, B the state | (a). Needs no second history. (c) cannot compare two variants |
| V10 | Origin after reloading a project? | (a) search by name; (b) new optional state field `source`; (c) forget | (a). No new field. (b) is more exact and would be possible without a format jump |
| V11 | Old file when overwriting? | (a) trash only when overwriting another preset; (b) also at every save; (c) never | (a). Protects against mistakes without filling the trash at every save |
| V12 | Duplicate names? | (a) prevent when saving, show both from outside; (b) allowed; (c) only own ones unique among themselves | (a). `PLAN.md` wants unique names. If an update brings a factory preset with the same name, both stay visible |
| V13 | What exactly does the heart do? | (a) save immediately with auto name and favourite; (b) open the save dialog; (c) like (a), without favourite | (a). One click while rolling, nothing interrupts |
| V14 | Licence field in derived presets? | (a) take over; (b) empty; (c) notice with a choice | (a). A modified preset stays derived. The bank is under the AGPLv3 (decision Maxx, 24.12.2026) |
| V15 | Held notes at a patch change? | (a) fade out and restart; (b) today's behaviour; (c) let several old patches ring out | **K1**, a common decision with W12 of the dice spec: (a) fade out and restart. In addition a newer version never waits for an old note (section 9.1) |
| V16 | Does the master stay at a preset change? | (a) yes, otherwise everything from the preset; (b) everything from the preset (today); (c) scale and A4 also stay | (a). Your listening volume is not a property of the sound, the presets are at −18 LUFS |
| V17 | Own presets in the DAW list? | (a) no, factory only; (b) append the state at creation of the instance | (a). With (b) numbers shift from instance to instance |
| V18 | Length of the program list (in the DAW)? | (a) grows with every release; (b) fixed 128 places, free ones do nothing; (c) VST3 without a list, AU only | (b). Numbers and automation stay stable. Price: empty entries in the DAW. (c) contradicts “visible in the DAW” |
| V19 | MIDI program change in the app? | (a) not in version 1; (b) factory presets; (c) favourites | (a). It is in no plan |
| V20 | Error range? | (a) new range `SQN-R`; (b) append to `SQN-F` | (a). Folder errors are not format errors |
