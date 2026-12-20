<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# db: Function

Decibels to a linear factor: db(-6) is about 0.5.

- **Syntax:** `db(x)`
- **Group:** Music
- **Roles:** all roles
- **Unit:** x in dB, result linear
- **Value range:** above 0

## What for

An Amp formula gives a linear factor from 0 to 1. With `db(-12.0)` you state the level in decibels, as you know it from a mixing desk.

## Example (in an Amp slot)

```
db(-12.0) * exp(-t * 4.0)
```

## See also

- [exp2](exp2.md)
- [pow](pow.md)

[All entries](index.md)
