# Keys and mouse

What you can do with keyboard and mouse, by place in the window. Where two keys are given, the first is for the Mac, the one in brackets for Windows. On the Mac, a **right click** also works as Ctrl and click.

## Anywhere in the window

In a DAW, keys only arrive after you have clicked into the SQN window. The DAW keeps some keys for itself.

| You do | What happens |
|---|---|
| **Cmd+Z** (Ctrl+Z) | Undo |
| **Shift+Cmd+Z** (Shift+Ctrl+Z) or **Cmd+Y** (Ctrl+Y) | Redo |
| **Cmd** (Ctrl) with **+** or **−** | Zoom the window in or out, 75 to 200 % |
| **Cmd+0** (Ctrl+0) | Zoom back to 100 % |
| **Cmd+B** (Ctrl+B), Expert view only | Open and close the [library](../blocks/index.md) |
| **Esc** | Closes what is on top: preset list, template picker, library, help, "Audio and MIDI", the quick tour. Cancels "Connect a knob (learn)" and "MIDI learn" |
| **Tab** | Go to the next control; **Enter** presses the button that has the frame |
| Drag a corner of the window | Change the window size |

## Header

| You do | What happens |
|---|---|
| Click the name of the sound | Open the [preset list](presets.md) |
| Click ◀ or ▶ | Previous or next preset |
| Click the level meter | Asks [No sound?](no-sound.md) |
| Click the lit clip lamp | Switch the lamp off again |
| Click **Panic** | Stop all notes and echoes |

## Knobs and sliders

This goes for rotary knobs and sliders: macros, knobs, settings, effects and master.

| You do | What happens |
|---|---|
| Drag | Change the value: rotary knobs up and down, sliders left and right |
| Hold **Shift** and drag | Fine adjustment |
| Hold **Cmd** (Ctrl) and turn the mouse wheel | Change the value. Without a key the wheel changes nothing, it scrolls (only the app's tempo reacts anyway) |
| Hold **Shift** and turn the mouse wheel | Fine adjustment |
| Double-click | Back to the default value (not on the strength sliders of the dice) |
| Hold **Opt** (Alt) and click | Also back to the default value |
| Click into the number box, type, **Enter** | Type a value (where a number box is shown) |
| Arrow keys, when the control has the frame | Change the value in steps |
| **Shift** with the arrow keys | Change in finer steps (controls with fixed steps move one step) |

## Expert: knobs, macros and effects

| You do | What happens |
|---|---|
| Right-click a knob on the **Knobs** tab | Connect to a macro, disconnect, **Go to**, default value |
| Right-click a macro, **Go to** | Everything that belongs to it: formulas that read it, knobs, effect controls and the resonance. A click goes there |
| **Cmd-click** (Windows: Ctrl-click) `k1`, `m1` or `s2` in a formula | Goes to the knob, the macro or the formula. Without a mouse: **Shift+F10** in the formula, then **Go to …** |
| Right-click a control of an effect | Connect to a [macro](macros.md) or disconnect |
| Double-click the name of a knob or macro | Rename |
| Right-click a macro in the **Sound** tab, **Connect a knob (learn)**, then drag a knob | Connects the two |
| Drag the bar below a connected knob | At one end: move that limit. In the middle: move the whole range. Fine with **Shift** |
| Click a lock | Protect from the [dice](dice.md), or release it |

## Expert: slots and formulas

| You do | What happens |
|---|---|
| **F1** in the formula field | Help for the name at the cursor |
| Hold **Cmd** (Ctrl) and click a name | Also its help page |
| Arrow up and down, Page Up and Page Down | Choose among the suggestions while typing |
| **Tab**, **Enter** or a click | Take the suggestion |
| **Esc** | Close the suggestions |
| **Cmd+C**, **Cmd+X**, **Cmd+V**, **Cmd+A** (with Ctrl) or right click | Copy, cut, paste, select all |
| Right click on a number, or **Shift+F10** with the cursor in the number | [Turn the number into a knob](change-formula.md), and the menu of the field |
| Click the coloured dot of a slot | Shows the message about the slot at the bottom |
| Click a name in the legend | Puts it into the formula |
| Click an entry on the **Functions** tab, or arrow keys and **Enter** | Puts it into the formula |
| Click an entry of the library | Insert the block or load the whole sound |

## Curve of a slot

| You do | What happens |
|---|---|
| Drag a handle on the curve | Turn the knob behind it |
| Hold **Shift** and drag a handle or the mark | Move finely |
| Double-click the handle | Knob back to its default value |
| Drag the mark for letting go | Changes how long the curve shows the key as held (in quarter beats). The sound stays the same |
| Double-click that mark | Mark back to the default |

## XY pad

| You do | What happens |
|---|---|
| Click or drag | Set the dot |
| Hold **Shift** and drag | Move finely |
| Double-click | Dot back to the default value |

## Canvas

| You do | What happens |
|---|---|
| Drag from an output to an input | Connect a cable |
| Drag a node | Move the node |
| Drag the empty area, or hold the **space bar** and drag | Move the view |
| Mouse wheel, or two fingers on the trackpad | Move the view |
| Hold **Cmd** (Ctrl) and use the wheel, or pinch with two fingers | Zoom |
| Double-click a slot node | Open the slot |
| Click a macro node | Show its knob and turn it; a click elsewhere or **Esc** closes it |
| Double-click a macro node | Go to the knob in the **Sound** tab |
| Click **Chorus**, **Delay** or **Reverb** | Show all controls of this effect; what a macro turns has a bar for its range |
| Double-click **Chorus**, **Delay** or **Reverb** | Go to the controls in the **Effects** tab |
| Click a cable or a node, then **Delete** or Backspace | Cut the cable, delete the slot or the morph node |

When a Shaper takes the signal as `x`, a cable runs to it from the nearest Osc or Shaper below. You cannot cut this cable: the slot number decides where `x` comes from. Change it in the formula.

An effect that is on stands behind the output as a node **Chorus**, **Delay** or **Reverb**.

When a macro turns the filter resonance or an effect, you see that as a cable too: to the Filter slot (input **Reso**) or to the node of the effect, even while it is off. Point at the cable and it says what the macro turns. These cables only show the connection; you make and remove it as usual by right-clicking the control. A cable with a node in its way goes around it.

If it gets hard to read, click **Arrange** at the top. SQN puts the nodes from left to right in the order of the signal, with the macros next to what they turn. The sound stays the same and **Undo** brings the old layout back. SQN never moves anything by itself.

Every slot node shows the slot's curve in small, in the colour and line style of its signal. Zoomed far out it is left out.

**Switching a node into a cable:** drag a slot onto a cable until the cable lights up, then let go. A → B becomes A → your slot → B. The line below the canvas tells you beforehand what will happen, or why it cannot. If the formula of the target reads the source in several places, **all** of them are replaced. **Undo** takes the whole thing back in one step.

**Deleting a slot** (right-click or **Delete**) is the opposite: A → slot → B becomes A → B. A is the signal of the same kind that the slot took: the name added at the very end of its formula (like `s1` in `sin(tau * ph) + s1`), else for a Shaper its `x`, else the slot or morph node named last. What cannot be joined is cut. A switched-off slot goes without changing the sound. The line below the canvas says what happened, and **Undo** brings it all back in one step. Nothing is deleted if a morph node or the XY pad needs the slot and nothing can take its place, or if the patch would no longer run without it (without an Osc, for example).

**Right-click** (or **Shift+F10**) on a node, a cable, a port or the empty area opens a menu with what you can do there. What you cannot do is grey, with the reason below.

## Preset list

| You do | What happens |
|---|---|
| **Cmd+F** (Ctrl+F) | Jump into the search field |
| **Enter** in the search field | On to the list |
| Arrow up and down | Load the next preset (held: only where you let go) |
| **Enter** or a click | Load |
| Double-click | Load and close the list |
| Click the heart | Mark or unmark as favourite |
| Drag a file ending in `.sqnpatch` onto the window | Import it as your own preset |

## Dice

| You do | What happens |
|---|---|
| Type a number into **Seed**, **Enter** | Take the number |
| **Esc** in the **Seed** field | Drop what you typed |

## Help window

| You do | What happens |
|---|---|
| **Opt** (Alt) or **Cmd** (Ctrl) with arrow left or right | Page back or forward |
| Arrow up and down, Page Up and Down, **space bar**, **Home**, **End** | Scroll |
| Drag across text, double-click a word | Select text |
| **Cmd+C** (Ctrl+C), **Cmd+A** (Ctrl+A) or right click | Copy, select all |
| **Esc** or a click beside the window | Close the help |
| Button **Open in browser** | Shows the help in your browser (a file on your computer, nothing goes over the network) |

## In the app only

The letters play notes as long as you are not typing into a text field. You can switch this off in the gear menu.

| You do | What happens |
|---|---|
| **A S D F G H J K L** | White keys |
| **W E T Z U O P** | Black keys |
| **Y** and **X** | One octave down or up |
| **Space bar** | "Hold" (sustain pedal) on or off |
| **Esc**, when nothing else is open | Panic |
| Click a key of the on-screen keyboard | Play a note |
| Let go of the **Pitch** slider | It springs back to the middle |
| Double-click **Mod** or the tempo | Mod to 0, tempo to 120 BPM |
| Click **Tap** in time | Set the tempo |
| Click the MIDI lamp | Asks [No sound?](no-sound.md) |
| Right-click a macro, knob, morph position, master, glide or an effect control | MIDI learn: assign a controller or remove the assignment |

[First steps](first-steps.md)
