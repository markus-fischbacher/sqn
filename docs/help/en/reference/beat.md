<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# beat: Input

Position in the song in beats. With the transport stopped an internal counter runs.

- **Syntax:** `beat`
- **Group:** Inputs: time and beat
- **Roles:** all roles
- **Unit:** beats (quarter notes)
- **Value range:** 0 and up

## What for

This ties a sound to the tempo of the DAW, for example `mod(beat, 1.0)` for one pulse per beat. The internal counter runs at the last known tempo (120 BPM if none is known). The standalone app has no host: there Stop holds the counter until you press Start.

## Example (in an Amp slot)

```
1.0 - mod(beat, 1.0)
```

## See also

- [beat_frac](beat_frac.md)
- [bar](bar.md)
- [mod](mod.md)

[All entries](index.md)
