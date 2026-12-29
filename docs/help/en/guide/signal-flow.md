# The path of the sound: signal flow from key to output

This page explains in plain words what happens inside Sine Qua Non (formula synthesizer), from a key press to the sound from your speakers. You need no synthesizer knowledge and no DAW. A little maths helps, nothing more. Reading time: about 10 minutes. New here? Start with [First steps](first-steps.md).

**Protect your ears:** a synthesizer can suddenly get very loud, so start at a low volume, especially with headphones.

The short version:

```
Key (computer keyboard, on-screen keyboard, MIDI)
  |  note number, velocity, wheels, pedal
  v
Voice (one per note, several with unison)
  |  every voice calculates your formulas (up to 8 slots):
  |
  |   Note-Index --> pitch
  |   Pitch ------->  (semitones added)
  |   Osc  (signal, ph)   [Shaper (x) bends it]
  |        |
  |        v
  |      Filter --> Gate --> Amp  --> (fade-out, if the voice yields)
  |        |
  |        v
  |      Unison: spread left/right
  v
Sum of all voices (left and right)
  v
Effects: Chorus --> Delay --> Reverb
  v
Master level --> DC filter --> Limiter (-1 dBFS)
  v
Output (speakers, recording)
```

## 1. A key is pressed

Wherever the key comes from, the result is always the same: a **note number** and a **velocity**.

| Source | What happens |
|---|---|
| Computer keyboard (standalone app only) | A S D F G H J K L are the white keys, W E T Z U O P the black ones. Y and X change the octave. In the default position A is C4 (note number 60). The velocity is fixed at 0.8. |
| On-screen keyboard | Click a key, also velocity 0.8. |
| MIDI keyboard | The velocity comes from how you play. A connected MIDI device is switched on automatically. |

- **Note number:** one whole number per key. 69 is A4 at 440 Hz. Each step up is one **semitone** higher. Formulas read it as `note`, the frequency in Hz as `freq`.
- **Velocity:** 0 to 1, in formulas `vel`.
- **Mod wheel** (the "Mod" slider or MIDI controller 1): in formulas `modwheel`, 0 to 1. It is the same for all voices and is smoothed over about 10 ms so it does not crackle.
- **Pitch wheel:** bends the pitch of all sounding notes, by up to ±2 semitones by default (adjustable up to ±24). It feeds into `freq`, is smoothed over about 5 ms and springs back when you let go.
- **Sustain pedal** (the "Hold" switch, the space bar or MIDI controller 64): if you release a key while the pedal is down, the note goes on as if the key were still held (`gate` stays 1). The release only starts when the pedal comes up.

### Voices

A **voice** is one sounding note with its own clock and its own memory. Every key press starts a new voice that begins at zero: its time `t` counts the seconds since the key press. When you release the key, `t_off` counts the seconds since the release and `gate` becomes 0.

- **Polyphony** is the number of voices that may sound at the same time (1 to 32, default 16). When all are in use, the **oldest voice yields**: it is faded out in 2 ms (no click). Voices that are already in their release go first, then voices only held by the pedal, then played voices.
- **Voice mode:** *Poly* gives every key its own voice. *Mono* has a single voice, the last key wins. *Legato* is like Mono, but a new key press while a key is held does not restart the note: the voice goes on and glides to the new pitch in the glide time.
- A voice ends by itself when it has become quiet enough after the release (Amp below 0.00001), at the latest 30 seconds after the release. Without an Amp slot it ends at once with a 2 ms fade.

## 2. What each voice calculates: the 8 slots

Every **slot** has a **formula** and a **role**. The role decides what the number that the formula returns means. You have up to 8 slots.

| Role | What the formula returns | Compute rate | Example |
|---|---|---|---|
| **Osc** | the sound signal, −1 to 1. Input `ph` (phase, see below) | fast | `sin(tau * ph)` |
| **Pitch** | semitones added to the note (vibrato, pitch drop). Acts on the Osc slots that choose it as their pitch source | slow | `0.3 * sin(tau * 5 * t)` |
| **Amp** | loudness 0 to 1. It also defines the **release** after the key is let go | slow | `exp(-t * 3)` |
| **Filter** | cutoff in semitones above or below the played note | slow | `12 + 36 * exp(-t * 6)` |
| **Shaper** | bends the signal. Input `x` (−1 to 1) is the signal coming in | fast | `tanh(3 * x)` |
| **Gate** | 0 (silent) or 1 (open), for example for rhythms | slow | `select(frac(beat * 2) < 0.5, 1, 0)` |
| **Note-Index** | a whole number: the step in a scale (arpeggio) | slow | `mod(floor(beat * 4), 4)` |

**Compute rate fast/slow:** Fast slots (Osc, Shaper) calculate for every single audio sample, at 48 kHz that is 48,000 times per second. Slow slots calculate about 1500 times per second. That is enough for loudness and filter and saves computing time. When a fast slot reads a slow one, the values in between are joined by straight lines, otherwise you would hear steps. The Note-Index is the exception: it jumps from step to step.

### What formulas can read (inputs)

| Name | Meaning |
|---|---|
| `ph` | phase, Osc only: where the oscillation currently is, in turns from 0 to 1 |
| `t`, `t_off`, `gate` | seconds since the key press, seconds since the release, key held (1) or not (0) |
| `note`, `freq`, `vel` | note number, frequency in Hz (with pitch wheel), velocity |
| `x` | Shaper only: the signal coming in |
| `beat`, `beat_frac`, `bar` | position in beats (quarter notes), its fractional part, position in the bar. In the standalone app the beat counter runs at the set tempo (Stop holds it, Start sets it to 0) |
| `k1` to `k64` | knobs |
| `m1` to `m8` | macros |
| `s1` to `s8` | output of another slot |
| `modwheel`, `xy_x`, `xy_y` | mod wheel, position of the XY pad |
| `morph1` to `morph4`, `xy` | output of a morph node or of the XY pad |
| `pi`, `tau`, `phi`, `e` | constants (`tau` is 2 · π) |

Not every role may read everything (`ph` only in Osc, `x` only in Shaper). The reference tells you for each entry.

### Phase in turns

A tone is an oscillation, and `ph` says where it currently is: 0 is the start, 0.5 is halfway, 1 is the start again. The engine advances `ph` by `freq / sample rate` per sample and wraps from 1 back to 0. That is why `sin(tau * ph)` makes exactly one sine oscillation per turn and sounds at the pitch of the key. The `tau` converts turns into the angle that `sin` expects. Pitch slots and the pitch wheel change how fast `ph` runs. If an Osc has no Pitch slot as its source, the note plus pitch wheel is used.

### Oscillation start: same or varying

Normally every strike starts at the same point of the oscillation: a kick sounds alike at every hit. In the "Sound" tab you can set **Oscillation start** to **varying**. Then `ph` starts elsewhere at every strike, for all Osc slots and every unison voice. Pads, basses and wide leads sound more alive that way.

The price: the point depends on the key and on the position in the song. Playback and bounce at the same place sound alike, a **moved clip sounds slightly different**. With the DAW stopped every strike differs and you cannot repeat a particular one. The attack of wide sounds (unison) varies in level. Formulas that use `t` or `phasor(f)` instead of `ph` do not change.

### Order and "read forward only"

First the Note-Index calculates (it sets the pitch that all others see), then the slots 1 to 8. **A slot reads only slots with a lower number** (`s1` to `s(n−1)`). This is the "chaining is forward-only" rule. It exists so that every slot already has all its inputs ready at every moment. A slot that read itself or a later slot would need a value from the future, or a feedback loop, which version 1 does not have. That is also why the canvas runs from left to right.

### How the slots become a sound

1. **The signal** comes from the **last Osc or Shaper slot** (the highest number). Further Osc slots below it are only ingredients that another slot reads as `sN`. A Shaper reads as `x` the nearest Osc or Shaper slot with a lower number.
2. The signal goes through the **Filter**. Type (low-pass, high-pass, band-pass) and resonance are settings of the patch. A [macro](macros.md) can drive the resonance too. The Filter slot only delivers the cutoff, relative to the note: the filter follows the played pitch.
3. Then the **Gate**: the signal is multiplied by the number of the Gate slot (0 to 1).
4. Then the **Amp**: the signal is multiplied by the loudness (0 to 1).
5. If the voice was made to yield, it fades out here in 2 ms.
6. **Unison** (1 to 8 voices per note, slightly detuned against each other, detune in cents: 100 cents are one semitone): every unison voice gets a place in the stereo picture (width 0 to 1) and the level 1/√N, so that many voices do not get much louder. Low parts below 120 Hz stay in the middle so the bass does not cancel in mono. Unison voices count toward polyphony.

**Oversampling and ADAA:** A Shaper creates new high tones that would fold back past half the sample rate and sound wrong (aliasing). To prevent this, depending on the formula it automatically calculates at 2, 4 or (never automatically) 8 times the rate and smooths sharp corners with ADAA, with no delay (latency 0).

**Morph nodes and XY pad:** Up to 4 morph nodes blend two slots of the same kind smoothly (position 0 = only A, 1 = only B). The XY pad mixes four inputs A to D according to the position of the dot. With *crossfade* both slots calculate, with *parameter morph* only one formula calculates, with blended knob values. A node is not an output: a later Osc or Shaper slot has to read it, for example with the formula `morph1`.

## 3. All voices together

```
voices (left/right) --> sum
   --> Chorus --> Delay --> Reverb
   --> master level --> DC filter --> limiter --> output
```

1. **Sum:** the voices are added per side (left, right).
2. **Effects** in a fixed order: **Chorus** (makes the sound wider and livelier), **Delay** (echo, with a note value in tempo or in milliseconds), **Reverb** (a room). Each has on/off and dry/wet (0 = only the original sound, 1 = only the effect, with the same loudness in between). An effect that is off costs no computing time.
3. **Master level:** loudness of everything in dB (default −6 dB), changed smoothly. The patch also carries a fixed level adjustment so that sounds are about equally loud.
4. **DC filter:** removes a standing "constant plus" below about 5 Hz that you cannot hear but that eats headroom.
5. **Limiter:** limits to −1 dBFS and bends peaks softly, without delay. You can switch it off in the patch settings, then the output can go above 0 dBFS.
6. Finally the engine makes sure that only finite numbers leave (never `NaN` or infinity). Then it goes to the **output** and, if you record, into the WAV file (after the limiter, so as you hear it).

**Tails:** The effects sit behind the voices. An echo or reverb therefore goes on sounding after all notes have ended. The MIDI message "All notes off" does not cut it either, only the Panic button does. Changing the preset cuts nothing. The on/off switch of an effect fades it out in 50 ms.

## 4. Where knobs, macros and automation act

| What | Where it acts |
|---|---|
| **Knobs** `k1` to `k64` | A formula reads a knob when you write `k1` to `k64` into it. Blocks, templates and the dice bring their knobs with them. A number you type gets no knob; right-click the number to turn it into one. The knob acts **in the middle of the formula**, in every slot that reads this knob. Changes apply from the next calculation block. |
| **Macros** `m1` to `m8` | Two ways: a formula reads `m1` directly. Or you bind a macro to a knob with a right-click: the knob then reads "from + macro · (to − from)", and the macro takes priority over the automation of that knob. |
| **Automation and MIDI learn** | In a DAW the host automates knobs, macros and settings. In the standalone app you assign a MIDI controller by right-clicking a macro, knob, morph position, master, glide or an effect control ("MIDI learn", value 0 to 127 becomes 0 to 1). The assignment acts where the knob acts, not at a place of its own in the flow. |
| **Patch settings** | Filter type and resonance (step Filter), unison (step Unison), voice mode, voices, glide and pitch bend range (step "A key is pressed"), scale (Note-Index), master and limiter (at the end), effects (behind the voices). |
| **Changing a formula** | A new formula is taken over after 400 ms without typing. An error leaves the last working sound playing. |

## 5. An example to type along

In the standalone app, start with the template "Empty" and switch to the Expert view with the "Expert" button at the top. It already has two slots: an Amp (slot 1) and an Osc (slot 2) with `sin(tau * ph)`. Keep playing a key, for example A on the computer keyboard. New slots ("+ Add slot") go to the end of the list.

1. **Only the Osc:** first remove the Amp slot ("Remove slot"). What is left is `sin(tau * ph)`: a pure, round tone, a sine. It sounds as long as you hold the key and stops at once when you let go (without an Amp slot there is only the 2 ms fade).
2. **Add an Amp slot:** `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12))`. The tone starts in 5 ms (`t * 200` reaches 1 after 5 ms). While the key is held, `gate` is 1 and the rest of the bracket is 1. After the release `gate` becomes 0, and `exp(-t_off * 12)` lets the loudness fall smoothly (after 0.1 seconds to about a third). That is the loudness over time.
3. Extend the Amp formula with `* exp(-t * 3)`: `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12)) * exp(-t * 3)`. The tone now dies away by itself, even with the key held, like a plucked string. `exp(-t * 3)` falls to about 5 % every second.
4. **Make the Osc richer in overtones:** `0.5 * (sin(tau * ph) + 0.5 * sin(2 * tau * ph) + 0.33 * sin(3 * tau * ph) + 0.25 * sin(4 * tau * ph))`. Each extra sine (double, triple, four times the frequency) adds an overtone. The sound gets brighter. The factor 0.5 keeps it quiet enough.
5. **Add a Filter slot:** `12 + 36 * exp(-t * 6)`. The cutoff starts 48 semitones (four octaves) above the note and falls in about half a second to 12 semitones (one octave) above: the tone starts bright and gets duller, a "wow" effect. The filter lets low parts through and damps high ones (low-pass is the default).
6. **Add a Shaper slot** (it then sits behind the Osc): `tanh(3 * x)`. `x` is the signal from the Osc. `tanh` flattens large values (like overdrive). That makes the sound rougher and louder. Because the Shaper is now the last Osc or Shaper slot, the signal comes from it. To turn the strength while playing, write `tanh((1 + 4 * k1) * x)` and turn up the knob `k1`.
7. **Beat pulse:** change the Amp to `min(t * 200, 1) * (gate + (1 - gate) * exp(-t_off * 12)) * exp(-t * 3) * (0.6 + 0.4 * sin(tau * beat))`. `beat` counts quarter notes, `sin(tau * beat)` swings once per beat. The loudness pumps in tempo. Change the tempo in the bar at the top and hear it follow.

Afterwards you can switch on Chorus, Delay or Reverb (tab "Effects") and hear how a tail goes on sounding after you let go.

## 6. Small glossary

| Term | In plain words |
|---|---|
| **Formula** | A text that calculates one number for every moment. |
| **Slot** | One of 8 places for a formula. |
| **Role** | The job of a slot (Osc, Pitch, Amp, Filter, Shaper, Gate, Note-Index). |
| **Input** | A name every formula may read, such as `t` or `note`. |
| **Knob / macro** | A dial value (`k1`…`k64`) for numbers in formulas / a master dial (`m1`…`m8`) that can be bound to knobs. |
| **Voice** | One sounding note with its own time. |
| **Polyphony** | How many voices may sound at the same time. |
| **Phase / turn** | Where an oscillation is. 1 turn = one full oscillation (0 to 1). |
| **Hz (hertz)** | Oscillations per second. 440 Hz is A4. |
| **Semitone** | The smallest step on a piano keyboard. 12 semitones are an octave (frequency times 2). A cent is a hundredth of a semitone. |
| **dB / dBFS** | Level on a logarithmic scale. 0 dBFS is the largest number a digital output can show. −6 dB is about half the amplitude. |
| **Gate** | Yes/no: key held (1) or not (0). |
| **Release** | What still sounds after you let go of the key. The Amp slot decides it. |
| **Beat** | Position in beats (quarter notes). Not the bar. |
| **Compute rate fast/slow** | How often a slot calculates: per sample or about 1500 times per second. |
| **Oversampling, ADAA, aliasing** | Means against false high tones that appear with distortion. |
| **Unison** | Several slightly detuned voices per note for a wide, thick sound. |
| **Dry/wet** | Share of original sound / effect. |
| **Limiter** | Holds back peaks that are too loud so the output does not clip. |

Next: [Formula language reference](../reference/index.md)
