<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# pink: Stateful operator

Pink noise: quieter towards high pitches, softer than white noise.

- **Syntax:** `pink()`
- **Group:** Noise and chaos
- **Roles:** Osc, Shaper
- **Unit:** level
- **Value range:** -1 to 1, clearly quieter than noise()

## What for

Sounds equally loud in every octave, like wind or a waterfall. It is about 10 dB quieter than `noise()`; a factor in the formula makes it louder. Seeds as with `noise()`.

## Example (in an Osc slot)

```
2.0 * pink()
```

## See also

- [noise](noise.md)
- [randstep](randstep.md)

[All entries](index.md)
