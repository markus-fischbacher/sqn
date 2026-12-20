<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# gate: Input

1 while the key is held, otherwise 0.

- **Syntax:** `gate`
- **Group:** Inputs: time and beat
- **Roles:** all roles
- **Unit:** 1 or 0
- **Value range:** 0 or 1

## What for

For formulas that react to key down or key up, for example `smooth(gate, 0.02)` as a simple envelope with soft attack and release.

## Example (in an Amp slot)

```
smooth(gate, 0.02)
```

## See also

- [t](t.md)
- [t_off](t_off.md)
- [smooth](smooth.md)

[All entries](index.md)
