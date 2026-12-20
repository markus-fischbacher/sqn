<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# beat_frac: Input

Fractional part of beat: where you are inside the current beat.

- **Syntax:** `beat_frac`
- **Group:** Inputs: time and beat
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

Runs from 0 to 1 once per beat. Handy for a decay per beat: `1.0 - beat_frac`.

## Example (in an Amp slot)

```
1.0 - beat_frac
```

## See also

- [beat](beat.md)
- [bar](bar.md)

[All entries](index.md)
