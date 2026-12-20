<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# morph1–morph4: Input

Output of a morph: a blend of two slots, for example `morph1`.

- **Syntax:** `morph1 … morph4`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Unit:** unit of the role of the two inputs
- **Value range:** depends on the role

## What for

A morph belongs to the patch and blends two slots into each other (or tunes their knobs between two settings). Its position (0 to 1) is the host parameter `morph1` to `morph4` or a control formula. As with `s1` to `s8`, slot n may only read a morph if all its inputs are to the left of slot n (SQN-P037). A Note-Index slot reads no morph (SQN-P035).

## Example (in an Osc slot)

```
morph1
```

## See also

- [s1–s8](s.md)
- [xy](xy.md)
- [xy_x](xy_x.md)

[All entries](index.md)
