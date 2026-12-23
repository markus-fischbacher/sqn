<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# blsqr: Stateful operator

Square and pulse without aliasing, width (0 to 1) is the high part.

- **Syntax:** `blsqr(ph, breite)`
- **Group:** Waves in turns
- **Roles:** Osc, Shaper
- **Unit:** ph in turns, width 0 to 1
- **Value range:** about -1.35 to 1.35

## What for

A direct replacement for `sqr(ph, breite)`. `width = 0.5` is a square, small values give thin, nasal pulses. Move `width` with a slot for pulse width modulation. At the jumps the wave swings beyond 1 (up to about 1.35). Only in Osc and Shaper slots.

## Example (in an Osc slot)

```
0.4 * blsqr(ph, 0.5)
```

## See also

- [sqr](sqr.md)
- [blsaw](blsaw.md)
- [bltri](bltri.md)

[All entries](index.md)
