<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# floor: Function

Rounds down to the next whole number.

- **Syntax:** `floor(x)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as x
- **Value range:** whole number

## What for

`floor(2.7)` is 2, `floor(-0.2)` is -1. Useful to cut a number into steps, for example a note value into semitone steps.

## Example (in an Pitch slot)

```
floor(note + 0.5) - note
```

## See also

- [ceil](ceil.md)
- [round](round.md)
- [frac](frac.md)

[All entries](index.md)
