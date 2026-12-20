<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# k1–k64: Input

One of the 64 knobs k1 to k64 that you can automate.

- **Syntax:** `k1 … k64`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** range per knob
- **Value range:** range per knob

## What for

Every number you type into a formula automatically gets a free knob. You can also write `k1` into a formula yourself. The DAW sees and automates these knobs as parameters.

## Example (in an Osc slot)

```
sin1(ph) * k1
```

## See also

- [m1–m8](m.md)
- [s1–s8](s.md)

[All entries](index.md)
