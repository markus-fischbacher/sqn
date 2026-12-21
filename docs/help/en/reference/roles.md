<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# What the value of a slot formula means

Every slot has a role. The role decides what the number the formula returns means. The legend at the slot shows the same texts.

## Osc

- **Unit:** Level (sound signal)
- **Value range:** -1 to 1, 0 is silence

The sound signal of the voice, recalculated for every single sample. This is where you write the waveform, for example `sin(tau * ph)`.

## Pitch

- **Unit:** semitones
- **Value range:** 0 = the played note, 12 = one octave up

The number is added to the note. Use it for vibrato or a pitch drop. It acts on the Osc slots that pick this slot as their pitch source.

## Amp

- **Unit:** volume (linear)
- **Value range:** 0 to 1, 0 is silent, 1 is full volume

The signal is multiplied by this number. Values outside 0 to 1 are cut off. The formula also sets the decay after the key is released: the voice ends once it is quiet enough after the release.

## Filter

- **Unit:** semitones above or below the played note
- **Value range:** 0 = cutoff on the note, 12 = one octave above

The cutoff frequency of the filter, relative to the note: the filter follows the played pitch. For a fixed frequency subtract `note`, for example `69 - note` for 440 Hz. Type and resonance are patch settings. The cutoff stays between 20 Hz and just below half the sample rate.

## Shaper

- **Unit:** level (signal)
- **Value range:** -1 to 1, like the input x

The incoming signal `x` becomes a new signal: x → y. This is how you bend the wave, for example `tanh(3 * x)` makes it softly edgy. Calculated for every sample.

## Gate

- **Unit:** switch
- **Value range:** 0 = closed, 1 = open

The signal is multiplied by this number, values outside 0 to 1 are cut off. With 0 and 1 you build rhythms, for example `select(frac(beat * 2) < 0.5, 1, 0)`.

## Note index

- **Unit:** step in the scale
- **Value range:** whole number, -64 to 64, 0 = the played note

The number is rounded to a whole number and picks the step in the chosen scale, relative to the played note. This is the role for arpeggios, for example `mod(floor(beat * 4), 4)`. This slot runs before all others, so it reads no slots and no `freq`, `ph` or `x`.

[All entries](index.md)
