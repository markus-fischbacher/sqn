<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# saw: Function

Sawtooth: 0 at 0, rises to +1 just before 0.5, jumps to -1.

- **Syntax:** `saw(x)`
- **Group:** Waves in turns
- **Roles:** all roles
- **Unit:** x in turns
- **Value range:** -1 to 1

## What for

Sounds bright and rough, a good start for basses and pads that you shape with a filter. No jump at the note start. Not band-limited, high notes can cause aliasing.

## Example (in an Osc slot)

```
saw(ph)
```

## See also

- [tri](tri.md)
- [sqr](sqr.md)
- [frac](frac.md)

[All entries](index.md)
