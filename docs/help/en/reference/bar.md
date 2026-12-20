<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# bar: Input

Position in the bar in beats, from 0 to the bar length (default 4).

- **Syntax:** `bar`
- **Group:** Inputs: time and beat
- **Roles:** all roles
- **Unit:** beats
- **Value range:** 0 up to the bar length in beats

## What for

This tells the counts of a bar apart, for example `select(bar < 1.0, 1.0, 0.5)` for an accented first beat. This is the musical bar, not the compute rate.

## Example (in an Amp slot)

```
select(bar < 1.0, 1.0, 0.5)
```

## See also

- [beat](beat.md)
- [beat_frac](beat_frac.md)
- [select](select.md)

[All entries](index.md)
