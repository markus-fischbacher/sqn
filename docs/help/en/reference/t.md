<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# t: Input

Time since the note started, in seconds.

- **Syntax:** `t`
- **Group:** Inputs: time and beat
- **Roles:** all roles
- **Unit:** seconds
- **Value range:** 0 and up

## What for

The most important quantity for envelopes: `exp(-t * 5.0)` is a decay. Every voice has its own time. In legato mode `t` keeps running on an overlapping note.

## Example (in an Amp slot)

```
exp(-t * 5.0)
```

## See also

- [t_off](t_off.md)
- [gate](gate.md)
- [exp](exp.md)

[All entries](index.md)
