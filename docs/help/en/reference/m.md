<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# m1–m8: Input

One of the 8 macros m1 to m8, from 0 to 1.

- **Syntax:** `m1 … m8`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

A macro is a control you can use as a source in as many formulas as you like, so a single move steers several places in the sound.

## Example (in an Amp slot)

```
exp(-t * (1.0 + m1 * 10.0))
```

## See also

- [k1–k64](k.md)
- [s1–s8](s.md)

[All entries](index.md)
