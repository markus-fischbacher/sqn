<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# ftom: Function

Frequency in Hz to note number (69 is A4).

- **Syntax:** `ftom(f)`
- **Group:** Music
- **Roles:** all roles
- **Unit:** f in Hz, result as note number
- **Value range:** finite number

## What for

The inverse of `mtof`. The result has decimals when the frequency lies between two semitones.

## Example (in an Pitch slot)

```
ftom(freq) - note
```

## See also

- [mtof](mtof.md)
- [freq](freq.md)
- [log2](log2.md)

[All entries](index.md)
