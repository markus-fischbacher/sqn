# Changelog

What changes for people who play Sine Qua Non (formula synthesizer). Newest first. Versions are the tags on
[GitHub](https://github.com/markus-fischbacher/sqn/releases); sounds and file formats can still change before version 1.0.

## Unreleased

- **65 new factory presets** (basses, leads, arpeggios, stabs and pads), 99 in total. They are programs 35 to 99 in your DAW;
  programs 1 to 34 stay as they were.
- **AI access: "Basic tools only".** A new switch for small AI models on your computer: the AI gets 10 instead of 26 tools and answers faster. It is off unless you switch it on.
- Many expensive sounds now get more voices at once: formulas with `sin`, `exp`, `tanh` and similar functions were counted as more costly than they are.
  No sound gets fewer voices.
- "Arrange" on the canvas could leave nodes out of view in a small window although a layout that fits was there.
- AI access: when a limit is reached, every answer now says whether and when trying again helps.

## 0.3.0-beta.1 - 2026-12-28

The first beta. Changes since the preview `v0.2.0-preview.4`.

### New

- **For the Mac** (Apple Silicon): an installer with an uninstaller, or a ZIP to copy by hand, each with the plug-ins and the app. Neither is notarized by Apple;
  the [installation note](https://github.com/markus-fischbacher/sqn/blob/main/docs/m3/installation.en.md) says how to get past the warning.
  The earlier previews were for Windows only.
- **AI access (MCP).** An AI program on your computer can read and change your sound; its changes wait for your OK.
  It can also build new presets, marked "by AI". It is off until you switch it on, and SQN listens only on this computer. What your AI program
  reads goes to its provider.
- **AI without asking:** you can switch "Ask before every change" off. The AI then changes your sound at once and saves presets without showing
  them first. Undo takes its changes back; saved presets stay.
- **A guard for AI changes:** until you press "Keep sound", the limiter is on and lets through at most 5 dB above your master.
- **An icon** for the app and the plug-in: a sine wave between brackets.
- **Dice.** "Roll" builds a new kick, bass, arp, pad, stab or effect sound from fixed rules (random numbers, no AI), "Mutate" changes the sound you have. Locks keep
  what you like, every throw has a seed you can copy, and every throw is checked for silence and level before you hear it. One undo step per throw.
- **Block library and science sounds.** 20 building blocks (FM, membranes, Chebyshev shaping, Euclidean rhythms and more) and whole sounds to
  start from, with a "Listen" button before you insert anything.
- **Preset browser** with search, categories, tags, favourites, your own presets, A/B comparison and drag and drop of `.sqnpatch` files.
  A click or the arrow keys load a preset, a double-click also closes the browser.
  The search marks what it found and says where.
- **34 factory presets.** They also appear in your DAW's own preset list.
- **New formula functions:** `noise()`, `pink()`, `randstep(rate)`, `logistic(r, rate)`, `lorenz(freq)`, `phasor(f)` and the band-limited waves
  `blsaw`, `blsqr`, `bltri`.
- **A macro can drive the filter resonance.**
- **Start of the oscillation:** "same" or "varying", per sound. With "varying", repeated notes sound less mechanical.
- **Quick tour** on the first start: four short steps (choose a sound, turn a macro, roll the dice, save). Skip it at once; the gear
  menu starts it again. The "First steps" help page is now a five-minute quick start.
- **Open the help in your browser:** a button in the help writes it as a file on your computer. Nothing goes over the network.
- **"No sound?"** tells you why the notes you play stay silent.
- **Save diagnostics** (gear menu): a text file for bug reports that you read and send yourself. SQN sends nothing.
- **Help:** first steps, the screen, formulas, macros, morph, DAW notes, a glossary and all keys and mouse actions, in German and English.
- **Fine mode:** hold Shift while you drag, use the wheel or the arrow keys, on every knob, slider and curve handle.
- **Turn a number into a knob:** right-click a number in a formula. The sound stays exactly the same.
- **Knobs on the canvas:** a click on a node shows its controls (formula, curve and knobs of a slot, macro, effect, pad, voices), a double-click goes to them.
  Every effect that is on has a node.
- **Arrange** on the canvas sorts the nodes and untangles the cables. Cables run around nodes, and you see which macro drives the resonance or an effect.
- **Canvas:** every slot shows its curve, dropping a node onto a cable switches it in between, a right-click opens a menu, and the way into a
  Shaper's `x` has a cable.
- **Deleting a slot on the canvas** joins what led into it with what it fed; what cannot be joined is cut. One undo step.
- A **MIDI lamp** and SQN's own **CPU load** in the status line.
- "Add slot" and "Library" stay visible in a bar under the slots; the Master has its slider in small windows too.
- **Jump** between a formula and what it uses: Cmd-click `k1`, `m1` or `s2` in a formula, or right-click a knob or macro and pick "Go to".
  A renamed knob or macro still shows its id, for example "Cutoff (k1)".
- "About Sine Qua Non" is also in the plug-in's settings menu, now with privacy and trademark notes.

### Changed

- The "Learn" button under each macro is gone: right-click a macro in the Expert view and choose "Connect a knob (learn)".
- Much less CPU, with identical sound.
- Factory presets and start templates have named macros. The dots on the canvas cables move only where signal flows.
- Loading a preset or throwing the dice keeps your Master volume. Held notes continue with the new sound, echo and reverb tails ring out.
- "Save" over your own preset file that holds settings this version does not know keeps the old file in the Trash.

### Fixed

- Deleting, moving or inserting a slot now also keeps the control formulas of morph nodes pointing at the same slots.
- Dragging a handle on a curve could make a value jump.
- At sample rates other than 48 kHz a released note could stop at another time; at 96 kHz some sounds lost their tail.
- Very many notes at once could cause dropouts. At most 32 voices now fade out besides the 32 that can play; beyond that the oldest fading one is cut.
- A note could sound for ever after you bypassed the plug-in; held notes and echoes could come back after the DAW asked for silence.
- Saving a project while you were editing could damage it or crash the DAW; loading from a DAW background thread could hang.
- A held note could sound for ever if you switched from Poly to Mono or Legato and struck the same key again.
- Dice throws could vanish without a message in a DAW that runs with German number format.
- A preset with a faulty formula could play the formula of the sound before it.
- "Save patch" wrote the wrong sound after the plug-in had rejected a project state.
- The app could report "Recording saved" for a cut-off file, and could lose the last sound after a restart.
- The voice limit message was wrong at 96 and 192 kHz.
- Sliders and tab names can be reached with the Tab key; tab names are no longer cut off.
- Closing the window by keyboard while you dragged a control left the DAW recording that move, and Undo took back everything since in one step.

### Files

- A sound that uses a new feature may not open in the preview (building blocks, the new functions, resonance on a macro, varying start). Sounds
  and projects from the preview open unchanged and sound the same.
