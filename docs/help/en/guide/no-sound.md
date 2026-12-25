# No sound?

You play but hear nothing. SQN then measures how far the sound gets and writes the reason into the status line at the bottom. On its own the sentence only appears after you have played notes and it has stayed silent for a few seconds. You can also ask: click the level meter at the top or the MIDI lamp at the bottom right or choose "No sound?" in the gear menu.

## What the sentences mean

| Sentence | What you can do |
| --- | --- |
| No audio output is selected (app only) | Click the button "No audio output selected" and choose a device. |
| No note has arrived | Connect and switch on your keyboard. In a DAW: arm the track with SQN and check its MIDI input. In the app: "Audio and MIDI …". |
| The Master is turned down | Turn up the "Master" control at the top. |
| The oscillator is switched off | Switch the slot on again with the switch in its header. |
| The oscillator gives only silence | Check the formula. An oscillator needs something that swings, for example `sin(tau * ph)`. |
| The shaper gives only silence | Check the formula. Often the `x` is missing, the sound that goes in. |
| The filter lets nothing through | Raise the cutoff. The number of the filter formula counts in semitones above the played note. |
| The gate stays closed | The gate formula has to give at least 0.5 at some point. |
| The volume formula gives zero | The Amp formula has to be above 0 while the key is down, for example `gate`. Also check knobs and macros used in it. |
| The numbers in a slot get too large | The formula computes something the computer cannot hold any more, such as `pow(10, 30) * pow(10, 30)`. SQN plays silence for it, so that nothing breaks. Use smaller numbers. |

## It only says "it stays silent"

Then SQN cannot name the reason for certain. Go through this:

1. Load a factory preset at the top. If it sounds, the previous sound was the cause.
2. Check the Master at the top and the effects (a delay with "Dry/Wet" fully on the effect only sounds after its delay time).
3. Play a note in the middle of the keyboard, not very low and not very high.

## It says "There is sound" but you hear nothing

SQN sends a signal. The problem is after it: speakers, headphones, the volume of your computer or the mixer of your DAW (track muted, other output).

## Error messages

If the status line shows a message with an ID such as `SQN-P001`, it comes first: fix the error, then ask again.

## Nothing helps

Report it. You can write the technical details into a file: [Save diagnostics](diagnostics.md).
