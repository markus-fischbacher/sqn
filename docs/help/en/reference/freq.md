<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# freq: Input

Fundamental frequency of the note in Hz, including pitch bend.

- **Syntax:** `freq`
- **Group:** Inputs: note
- **Roles:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Unit:** Hz
- **Value range:** above 0

## What for

With it you build your own oscillators with `integ(freq)` or calculate frequency ratios. In legato mode it glides to the new pitch in the glide time. It also contains the step of the Note-Index slot; that slot itself cannot read `freq` (SQN-P035).

## Example (in an Osc slot)

```
sin1(integ(freq))
```

## See also

- [note](note.md)
- [mtof](mtof.md)
- [integ](integ.md)

[All entries](index.md)
