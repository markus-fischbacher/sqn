<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# modwheel: Input

Mod wheel (MIDI CC 1), 0 down to 1 up, the same for all voices.

- **Syntax:** `modwheel`
- **Group:** Inputs: knobs, macros, slots
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

The mod wheel of your keyboard (CC 1, value divided by 127), smoothed over 10 ms so that no steps are audible. It is the same for all voices and all MIDI channels, is not a host parameter and is not stored in the patch. It starts at 0 and returns to 0 after CC 121 (reset controllers). Any formula may read it, including a Pitch or Note-Index slot.

## Example (in an Amp slot)

```
0.5 + 0.5 * modwheel
```

## See also

- [xy_x](xy_x.md)
- [k1–k64](k.md)
- [m1–m8](m.md)

[All entries](index.md)
