# The screen

SQN has two views. Both show the same sound: switching changes nothing you hear. The **Expert** or **Simple** button in the header switches. In small windows some buttons show only a symbol instead of the word (the view switch, for example, two arrows); rest the mouse on it and it says what the button does.

## At the top, in both views

- **Name of the sound** with ◀ and ▶: the [preset list](presets.md).
- **Undo** and **Redo**. Try anything, you can always go back.
- **Master** (loudness, with slider and number box) and level meter. A click on the meter asks [No sound?](no-sound.md)
- **Panic**: stops all notes, and the echo and reverb too.
- **Reference** (Expert only): all functions, inputs and constants of the formula language.
- **Theme**: choose the look, set the glow, your own themes.
- **Gear**: language, "Animate curves", "AI access …", "First steps", "Quick tour", "No sound?", "Save diagnostics …", About Sine Qua Non. In the Expert view also "Always show legends", in the app also audio and MIDI, recording folder and keyboard.

## Bottom right: MIDI and CPU

- **MIDI**: the ring turns into a full dot for a moment when a note, a controller, the pitch wheel or a program change arrives. Rest the mouse on it and it says what came last (for example "note C4 (60), channel 1"; Live and Logic call this note C3). The keys in the app window and "Listen" do not light it: it only shows what comes from outside. A click asks [No sound?](no-sound.md)
- **CPU**: how much of the time for one audio block SQN needs. The mark in the bar holds the highest peak of the last seconds. Your DAW shows another number because it adds up all tracks and plug-ins.
- If a **triangle** appears (from a peak of 70 %), it may crackle. Then: fewer voices or unison voices ("Sound" tab), less oversampling in the slot, simplify slots with the "fast" compute rate.

## Setting a control finely

Hold **Shift** while you drag: the value moves only a tenth as far. This works on every rotary knob and slider, on the XY dot and on the handles of the curves. **Shift** with the mouse wheel or the arrow keys is fine, too. The wheel alone scrolls the view and changes no control; with **Cmd** (Mac) or **Ctrl** (Windows) it does.

## Simple

For playing and changing without formulas:

- **Macros M1 to M8**: see [Macros](macros.md). Faded macros do nothing in this sound.
- **Sound**: filter, unison, voice mode and so on.
- **Effects**: Chorus, Delay and Reverb, each with a switch and Dry/Wet (how much of the effect you hear).
- **Dice**: new sounds from rules, see [Dice](dice.md).
- **XY pad**: only shown when the sound uses it, see [Morph and XY pad](morph-xy.md).

## Expert

On the left are the **slots**, up to 8 places for formulas, each with a curve. On the right are the tabs:

| Tab | What for |
| --- | --- |
| Sound | macros and the settings of the sound |
| Knobs | the knobs `k1` to `k64` that a formula uses |
| Morph | [Morph and XY pad](morph-xy.md) |
| Functions | everything you can write in a formula, with a search |
| Effects | Chorus, Delay, Reverb |
| Canvas | the same slots as a picture with cables; a click on a node shows its controls |
| Dice | [roll new sounds](dice.md) |

Below the slots there is a fixed bar that does not scroll away. It holds **+ Add slot** and the **Library** with finished [blocks](../blocks/index.md) and [whole sounds](../sounds/index.md). A block replaces the formula of one slot, a whole sound replaces the whole patch. Undo brings either back.

## Only in the app

Below the header the app has tempo, start and stop for the beat, "Record" (writes a WAV file) and "Audio and MIDI …". At the bottom there is a keyboard. In a DAW all of this is the DAW's job.

[First steps](first-steps.md)
