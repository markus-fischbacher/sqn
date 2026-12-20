<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# tri: Function

Triangle wave: 0 at 0, +1 at 0.25, -1 at 0.75.

- **Syntax:** `tri(x)`
- **Group:** Waves in turns
- **Roles:** all roles
- **Unit:** x in turns
- **Value range:** -1 to 1

## What for

Has the same phase position as `sin1` but sounds brighter. The wave is not band-limited and can cause unwanted tones (aliasing) at high notes.

## Example (in an Osc slot)

```
tri(ph)
```

## See also

- [saw](saw.md)
- [sqr](sqr.md)
- [sin1](sin1.md)

[All entries](index.md)
