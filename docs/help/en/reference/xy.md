<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# xy: Input

Output of the XY pad: a mix of its four corners.

- **Syntax:** `xy`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Unit:** unit of the role of the four corners
- **Value range:** depends on the role

## What for

The XY pad mixes four slots (A top left, B top right, C bottom left, D bottom right) by the position `xy_x`, `xy_y`. There is only one pad. The forward rule is the same as for `morph1`. A pad without corners only provides the position.

## Example (in an Osc slot)

```
xy
```

## See also

- [xy_x](xy_x.md)
- [xy_y](xy_y.md)
- [morph1–morph4](morph.md)

[All entries](index.md)
