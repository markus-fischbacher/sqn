# Glossary

The words you meet in SQN and in this help, in plain sentences.

## Sound and oscillation

| Term | Meaning | More |
|---|---|---|
| Frequency, hertz (Hz) | How often per second an oscillation starts over; more hertz means a higher note. | [Page](../reference/freq.md) |
| Semitone | The step from one piano key to the next, black keys included. 12 semitones are an octave: double the frequency. | – |
| Note number | The number of a key, 69 is the A at 440 Hz. One more is one semitone higher. | [Page](../reference/note.md) |
| Sine | The simplest oscillation, a soft tone with nothing added. Many formulas are built on it. | [Page](../reference/sin.md) |
| Overtones | The higher tones that ring along inside a sound. Many sound bright or sharp, few sound soft and dull. | [Page](../reference/saw.md) |
| Phase, turn | Where an oscillation stands right now: 0 is the start, 1 is one full turn and so the start again. | [Page](../reference/ph.md) |
| Sample, sample rate | Digital sound is a long row of single numbers, each one a sample. The sample rate says how many of them make one second, for example 48,000. | [Page](../reference/sr.md) |
| dB, dBFS | A measure of level, that is how big the signal is. 0 dBFS is the largest number a digital output can hold; about −6 dB is half the swing. | [Page](../reference/db.md) |
| Aliasing | Wrong tones that appear when a sound has higher overtones than the sample rate can show. | [Page](signal-flow.md) |
| Oversampling, ADAA | Two cures for aliasing: compute with more samples inside, and smooth hard corners. | [Page](signal-flow.md) |

## Formulas and slots

| Term | Meaning | More |
|---|---|---|
| Formula | A calculation that gives one number for every moment. It makes the sound or shapes it. | [Page](change-formula.md) |
| Slot | One of 8 places for a formula. The slots are computed from 1 to 8. | [Page](signal-flow.md) |
| Role | The job of a slot. It decides what the number of its formula means: Osc, Pitch, Amp, Filter, Shaper, Gate or Note-Index. | [Page](../reference/roles.md) |
| Osc (oscillator) | The role that makes the sound itself, the oscillation. | [Page](../reference/roles.md) |
| Shaper (distortion) | The role that bends a signal into another shape. This usually adds overtones. | [Page](../reference/x.md) |
| Gate | The role that switches the sound open and shut, for rhythms for example. | [Page](../reference/gate.md) |
| Note-Index, scale, root | The role Note-Index picks steps of a scale, counted from a root note. So computed melodies stay in key. | [Page](../reference/roles.md) |
| Function | A ready-made calculation with a name, for example `sin` or `clamp`. The brackets hold what it works with. | [Page](../reference/index.md) |
| Input | A name with a value that SQN supplies, for example `t` (seconds since the key went down) or `vel` (how hard you play). | [Page](../reference/index.md) |
| Constant | A number you type into a formula. It stays a number and does not turn into a knob by itself. Right-click the number to make one. | [Page](../reference/k.md) |
| Chaining | A slot reads what a slot with a smaller number returns, as `s1` to `s8`. | [Page](../reference/s.md) |
| Compute rate fast, slow | How often a slot is computed. Fast means every sample (for the sound), slow about 1500 times a second (for movements). | [Page](signal-flow.md) |
| Error ID | The number of a message, for example `SQN-P001`. Each one has its own help page. | [Page](../errors/index.md) |

## Playing

| Term | Meaning | More |
|---|---|---|
| Voice, polyphony | One sounding note with its own clock. How many may sound at once is called polyphony. | [Page](signal-flow.md) |
| Poly, mono, legato | The voice modes: poly gives each key a voice, mono has only one, legato is mono without a new attack for tied notes. | [Page](signal-flow.md) |
| Glide | The pitch slides to the next note in a set time instead of jumping. | [Page](signal-flow.md) |
| Velocity | How hard you strike a key, from 0 to 1. | [Page](../reference/vel.md) |
| Pitch wheel, mod wheel | Two wheels on a keyboard: one bends the pitch, the other gives formulas a value from 0 to 1. | [Page](../reference/modwheel.md) |
| Hold (sustain pedal) | Released notes go on as if the key were still down, until the pedal comes up. | [Page](signal-flow.md) |
| MIDI, MIDI learn | MIDI is the language in which keyboards and DAWs send notes and knob movements. MIDI learn (app only) ties a controller to a control. | [Page](controls.md) |
| Beat, bar, BPM | A beat is one pulse (a quarter note), a bar groups several of them, BPM means beats per minute. | [Page](../reference/beat.md) |

## Shaping the sound

| Term | Meaning | More |
|---|---|---|
| Envelope, release | How a value runs over time, above all the loudness. The release is the part after you let go of the key. | [Page](../reference/t_off.md) |
| Filter, cutoff, resonance | A filter takes away part of the highs or lows. The cutoff says from which pitch on, the resonance stresses that spot. | [Page](signal-flow.md) |
| Low-pass, high-pass, band-pass | The three filter types: low-pass lets the lows through, high-pass the highs, band-pass a range in between. | [Page](signal-flow.md) |
| Unison, detune, width | Unison plays every note several times. Detune puts the copies slightly off, width spreads them left and right. | [Page](signal-flow.md) |
| Knob | One of the 64 handles `k1` to `k64` that a formula reads and your DAW can automate. | [Page](../reference/k.md) |
| Macro | One of the 8 big handles `M1` to `M8` that can move several things in the sound at once. | [Page](macros.md) |
| Morph, XY pad | Morph blends smoothly between two slots. The XY pad is an area where one dot mixes four targets. | [Page](morph-xy.md) |
| Effects: chorus, delay, reverb | They act on all notes together: chorus widens, delay is an echo, reverb sounds like a room. | [Page](signal-flow.md) |
| Dry/Wet | How much of an effect you hear: 0 is only the original, 1 only the effect. | [Page](signal-flow.md) |
| Master | The loudness at the very end. | [Page](signal-flow.md) |
| Limiter | A guard at the output that softly holds back peaks that are too loud. It is on, you can switch it off. | [Page](signal-flow.md) |
| Latency | The delay a plug-in reports to the DAW. SQN adds none. | [Page](signal-flow.md) |

## Building and keeping sounds

| Term | Meaning | More |
|---|---|---|
| Patch | The whole sound with all its formulas and settings. | [Page](presets.md) |
| Preset, favourite, tags | A saved sound to play. You mark favourites with the heart, tags are keywords to filter by. | [Page](presets.md) |
| Block, whole sound, library | The library holds blocks (ready-made formulas for one slot) and whole sounds (a complete patch). | [Page](../blocks/index.md) |
| Dice, mutate, seed | The dice build sounds by rules, mutate changes the present one a little. The seed is the number of a roll. | [Page](dice.md) |
| Canvas, node, cable | The canvas shows the slots as a picture: each box is a node, the lines between them are cables. | [Page](controls.md) |
| DAW, plug-in, app | A DAW is a music program such as Ableton Live or Logic Pro. SQN runs inside it as a plug-in, or on its own as an app. | [Page](daw.md) |
| Automation | The DAW records how you move a control and plays the movement back later. | [Page](daw.md) |

[First steps](first-steps.md)
