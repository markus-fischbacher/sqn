<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# phasor: Stateful operator

Its own phase, running from 0 to 1 f times per second, independent of the note.

- **Syntax:** `phasor(f)`
- **Group:** Stateful operators
- **Roles:** all roles
- **Unit:** f in Hz
- **Value range:** 0 to just below 1

## What for

For uneven frequency ratios (bells, FM) without a jump on pitch bend: `sin1(phasor(freq * 1.4142))`. Starts at 0 with every note and runs forever, without the limit of `integ`. `f` goes from -20000 to 20000, negative values run backwards.

## Example (in an Osc slot)

```
sin1(ph + 0.3 * sin1(phasor(freq * 1.4142)))
```

## See also

- [integ](integ.md)
- [ph](ph.md)
- [sin1](sin1.md)

[All entries](index.md)
