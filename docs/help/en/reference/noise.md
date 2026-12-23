<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# noise: Stateful operator

White noise: all pitches equally strong.

- **Syntax:** `noise()`
- **Group:** Noise and chaos
- **Roles:** Osc, Shaper
- **Unit:** level
- **Value range:** -1 to just below 1

## What for

For hi-hats, snares, breath and the click of a kick. The same key gives exactly the same noise on every hit, other keys, slots and unison voices give different noise. To use the same noise twice, put it into a slot and read `s1`. In slow roles use `randstep`.

## Example (in an Osc slot)

```
0.5 * noise()
```

## See also

- [pink](pink.md)
- [randstep](randstep.md)
- [phasor](phasor.md)

[All entries](index.md)
