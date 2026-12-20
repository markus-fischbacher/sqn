<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# s1–s8: Input

Output of a slot with a lower number, for example `s1`.

- **Syntax:** `s1 … s8`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** unit of the role of the source slot
- **Value range:** depends on the role

## What for

This is how you chain slots: slot n may only read `s1` to `s(n-1)`. A reference to its own or a higher slot is an error, so there is no feedback.

## Example (in an Amp slot)

```
s1 * 0.5
```

## See also

- [k1–k64](k.md)
- [m1–m8](m.md)
- [x](x.md)

[All entries](index.md)
