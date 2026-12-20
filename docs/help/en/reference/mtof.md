<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# mtof: Function

Note number to frequency in Hz (69 is A4).

- **Syntax:** `mtof(n)`
- **Group:** Music
- **Roles:** all roles
- **Unit:** n as note number, result in Hz
- **Value range:** above 0

## What for

With `mtof(note + 12.0)` you get the frequency one octave higher. A4 is a plugin setting (default 440 Hz), not an input of the formula.

## Example (in an Amp slot)

```
mtof(note) * 0.01
```

## See also

- [ftom](ftom.md)
- [note](note.md)
- [freq](freq.md)

[All entries](index.md)
