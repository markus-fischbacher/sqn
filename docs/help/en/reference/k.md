<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# k1–k64: Input

One of the 64 knobs k1 to k64 that you can automate.

- **Syntax:** `k1 … k64`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** range per knob
- **Value range:** range per knob

## What for

Write `k1` to `k64` into a formula and it reads that knob. Blocks, templates and the dice bring their knobs with them. A number you type gets no knob; right-click the number to turn it into one. The DAW sees and automates the knobs as parameters.

## Example (in an Osc slot)

```
sin1(ph) * k1
```

## See also

- [m1–m8](m.md)
- [s1–s8](s.md)

[All entries](index.md)
