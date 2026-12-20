<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# note: Input

The note played, as a note number (69 is A4).

- **Syntax:** `note`
- **Group:** Inputs: note
- **Roles:** all roles
- **Unit:** note number
- **Value range:** 0 to 127, decimals possible

## What for

For formulas that depend on pitch: higher notes shorter, `exp(-t * note * 0.1)`. In legato mode `note` switches to the new key at once while `freq` glides.

## Example (in an Amp slot)

```
exp(-t * note * 0.1)
```

## See also

- [freq](freq.md)
- [vel](vel.md)
- [mtof](mtof.md)

[All entries](index.md)
