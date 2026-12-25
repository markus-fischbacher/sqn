<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# blsaw: Stateful operator

Saw without aliasing: like saw, but only with the harmonics that fit.

- **Syntax:** `blsaw(ph)`
- **Group:** Waves in turns
- **Roles:** Osc, Shaper
- **Unit:** ph in turns (0 to 1 is one cycle)
- **Value range:** about -1.18 to 1.18

## What for

A direct replacement for `saw(ph)` that stays clean on high notes. At the jump the wave swings beyond 1 (up to about 1.17), very high notes get quieter. `blsaw` measures the pitch from the phase itself, so it is right with pitch bend, glide, `frac(2 * ph)` or `phasor(f)` too. When the phase jumps hard (hard sync, stepped phase modulation), the last pitch is kept for that moment, in `blsqr` and `bltri` too. Only in Osc and Shaper slots.

## Example (in an Osc slot)

```
0.5 * blsaw(ph)
```

## See also

- [saw](saw.md)
- [blsqr](blsqr.md)
- [bltri](bltri.md)

[All entries](index.md)
