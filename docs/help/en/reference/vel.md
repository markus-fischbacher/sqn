<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# vel: Input

Velocity of the note, from 0 to 1.

- **Syntax:** `vel`
- **Group:** Inputs: note
- **Roles:** all roles
- **Unit:** no unit
- **Value range:** 0 to 1

## What for

Makes the sound dynamic: `vel * exp(-t * 5.0)` is a decay that gets louder with the velocity.

## Example (in an Amp slot)

```
vel * exp(-t * 5.0)
```

## See also

- [note](note.md)
- [sqrt](sqrt.md)

[All entries](index.md)
