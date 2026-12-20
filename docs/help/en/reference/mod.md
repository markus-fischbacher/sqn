<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# mod: Function

Remainder of a division: x - y*floor(x/y), from 0 to y even for negative x.

- **Syntax:** `mod(x, y)`
- **Group:** Basic arithmetic
- **Roles:** all roles
- **Unit:** same as y
- **Value range:** 0 up to less than y

## What for

Wraps a number into a range, for example `mod(beat, 4.0)` counts the beats 0 to 4 and then starts again. The operator `%` does the same.

## Example (in an Amp slot)

```
mod(beat, 4.0) / 4.0
```

## See also

- [frac](frac.md)
- [floor](floor.md)

[All entries](index.md)
