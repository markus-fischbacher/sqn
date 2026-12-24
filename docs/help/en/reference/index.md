<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# Formula language reference

All functions, stateful operators, inputs and constants you can write in a formula. Each page says what the entry is for, in which roles it works and shows an example formula.

[What the value of a slot formula means](roles.md)

## Basic arithmetic

| Name | In short |
|---|---|
| [abs](abs.md) | Absolute value: makes negative numbers positive. |
| [sign](sign.md) | Sign: -1, 0 or 1. |
| [min](min.md) | The smaller of two values. |
| [max](max.md) | The larger of two values. |
| [clamp](clamp.md) | Clamps x to the range from lo to hi. |
| [floor](floor.md) | Rounds down to the next whole number. |
| [ceil](ceil.md) | Rounds up to the next whole number. |
| [round](round.md) | Rounds to the nearest whole number, halves away from zero. |
| [frac](frac.md) | Fractional part: x minus floor(x), always from 0 to 1. |
| [mod](mod.md) | Remainder of a division: x - y*floor(x/y), from 0 to y even for negative x. |
| [select](select.md) | Picks a if c is at least 0.5, otherwise b. |

## Power and logarithm

| Name | In short |
|---|---|
| [pow](pow.md) | Power: x to the power y. The operator `^` does the same. |
| [exp](exp.md) | e to the power x. The argument is limited to -87 to 88. |
| [exp2](exp2.md) | 2 to the power x. |
| [log](log.md) | Natural logarithm. The argument is at least 1e-30. |
| [log2](log2.md) | Base-2 logarithm: counts octaves. |
| [sqrt](sqrt.md) | Square root. Negative values count as 0. |

## Trigonometry in turns

| Name | In short |
|---|---|
| [sin1](sin1.md) | Sine, x in turns: one turn is one full cycle. |
| [cos1](cos1.md) | Cosine, x in turns: like `sin1`, a quarter turn earlier. |

## Trigonometry in radians

| Name | In short |
|---|---|
| [sin](sin.md) | Sine, x in radians: one cycle takes 2*pi (tau). |
| [cos](cos.md) | Cosine, x in radians. |
| [tan](tan.md) | Tangent, x in radians: sine divided by cosine. |
| [arcsin](arcsin.md) | Inverse of the sine. The argument is clamped to -1 to 1. |
| [arccos](arccos.md) | Inverse of the cosine. The argument is clamped to -1 to 1. |
| [arctan](arctan.md) | Inverse of the tangent: squeezes any number softly into a narrow range. |
| [tanh](tanh.md) | Soft saturation: gently pushes large values to +/-1. |

## Waves in turns

| Name | In short |
|---|---|
| [tri](tri.md) | Triangle wave: 0 at 0, +1 at 0.25, -1 at 0.75. |
| [saw](saw.md) | Sawtooth: 0 at 0, rises to +1 just before 0.5, jumps to -1. |
| [sqr](sqr.md) | Square: +1 while frac(x) is below the width, otherwise -1. |
| [wrapdist](wrapdist.md) | Wrapped distance from x to c, always from -0.5 to 0.5. |
| [blsaw](blsaw.md) | Saw without aliasing: like saw, but only with the harmonics that fit. |
| [blsqr](blsqr.md) | Square and pulse without aliasing, width (0 to 1) is the high part. |
| [bltri](bltri.md) | Triangle without aliasing, soft and hollow. |

## Curves

| Name | In short |
|---|---|
| [smoothstep](smoothstep.md) | Smooth transition from 0 at x = a to 1 at x = b. |
| [gauss](gauss.md) | Bell curve: 1 at d = 0, falls off to both sides with the width. |

## Music

| Name | In short |
|---|---|
| [mtof](mtof.md) | Note number to frequency in Hz (69 is A4). |
| [ftom](ftom.md) | Frequency in Hz to note number (69 is A4). |
| [db](db.md) | Decibels to a linear factor: db(-6) is about 0.5. |

## Stateful operators

| Name | In short |
|---|---|
| [integ](integ.md) | Integrator: adds x up over time, starts at 0 with every note. |
| [delay](delay.md) | Delay: the value of x from sek seconds ago. |
| [smooth](smooth.md) | Smooths x with the time constant sek (first-order low-pass). |
| [hold](hold.md) | Sample and hold: takes x when trig rises through 0.5 and holds it. |
| [phasor](phasor.md) | Its own phase, running from 0 to 1 f times per second, independent of the note. |

## Noise and chaos

| Name | In short |
|---|---|
| [noise](noise.md) | White noise: all pitches equally strong. |
| [pink](pink.md) | Pink noise: quieter towards high pitches, softer than white noise. |
| [randstep](randstep.md) | Random steps: rate new random values per second, held in between. |
| [logistic](logistic.md) | Chaotic step sequence (logistic map): r sets how wild it is. |
| [lorenz](lorenz.md) | Chaotic, smooth oscillation (Lorenz system), about freq oscillations per second. |

## Inputs: time and beat

| Name | In short |
|---|---|
| [t](t.md) | Time since the note started, in seconds. |
| [t_off](t_off.md) | Time since the key was released, 0 while it is held. |
| [gate](gate.md) | 1 while the key is held, otherwise 0. |
| [beat](beat.md) | Position in the song in beats. With the transport stopped an internal counter runs. |
| [beat_frac](beat_frac.md) | Fractional part of beat: where you are inside the current beat. |
| [bar](bar.md) | Position in the bar in beats, from 0 to the bar length (default 4). |

## Inputs: note

| Name | In short |
|---|---|
| [note](note.md) | The note played, as a note number (69 is A4). |
| [freq](freq.md) | Fundamental frequency of the note in Hz, including pitch bend. |
| [vel](vel.md) | Velocity of the note, from 0 to 1. |

## Inputs: signals

| Name | In short |
|---|---|
| [sr](sr.md) | Sample rate of the slot after oversampling, in Hz. |
| [ph](ph.md) | Oscillator phase in turns from 0 to 1, only in Osc slots. |
| [x](x.md) | Input signal of a shaper: output of the nearest Osc or Shaper slot below. |

## Inputs: knobs, macros, slots

| Name | In short |
|---|---|
| [k1–k64](k.md) | One of the 64 knobs k1 to k64 that you can automate. |
| [m1–m8](m.md) | One of the 8 macros m1 to m8, from 0 to 1. |
| [s1–s8](s.md) | Output of a slot with a lower number, for example `s1`. |
| [morph1–morph4](morph.md) | Output of a morph: a blend of two slots, for example `morph1`. |
| [xy](xy.md) | Output of the XY pad: a mix of its four corners. |
| [xy_x](xy_x.md) | Horizontal position of the XY pad, 0 left to 1 right. |
| [xy_y](xy_y.md) | Vertical position of the XY pad, 0 bottom to 1 top. |
| [modwheel](modwheel.md) | Mod wheel (MIDI CC 1), 0 down to 1 up, the same for all voices. |

## Constants

| Name | In short |
|---|---|
| [pi](pi.md) | The circle constant pi, about 3.14159. |
| [tau](tau.md) | One full turn in radians: 2*pi, about 6.28319. |
| [phi](phi.md) | The golden ratio phi, about 1.61803. |
| [e](e.md) | Euler's number e, about 2.71828. |

New here? [First steps](../guide/first-steps.md). The page [Signal flow](../guide/signal-flow.md) explains the path of the sound from the key to the output. The [Glossary](../guide/glossary.md) explains words, the page [Keys and mouse](../guide/controls.md) the handling.
