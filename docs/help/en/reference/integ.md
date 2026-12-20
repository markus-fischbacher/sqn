<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# integ: Stateful operator

Integrator: adds x up over time, starts at 0 with every note.

- **Syntax:** `integ(x)`
- **Group:** Stateful operators
- **Roles:** all roles
- **Unit:** x times seconds
- **Value range:** -10000 to 10000

## What for

`integ(1.0)` is the time since the note started. With `integ(freq)` you build your own phase, for example for frequency modulation. The value is limited to +/-10000. Every voice has its own state, and at most 16 stateful operators are allowed per slot.

## Example (in an Osc slot)

```
sin1(integ(freq) + 0.5 * sin1(integ(freq * 2.0)))
```

## See also

- [smooth](smooth.md)
- [delay](delay.md)
- [t](t.md)

[All entries](index.md)
