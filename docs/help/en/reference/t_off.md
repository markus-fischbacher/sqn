<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# t_off: Input

Time since the key was released, 0 while it is held.

- **Syntax:** `t_off`
- **Group:** Inputs: time and beat
- **Roles:** all roles
- **Unit:** seconds
- **Value range:** 0 and up

## What for

This defines the release of an Amp formula, for example `exp(-t_off * 8.0)`. An Amp formula has to define the release after the key goes up itself, otherwise the voice keeps sounding.

## Example (in an Amp slot)

```
exp(-t_off * 8.0)
```

## See also

- [t](t.md)
- [gate](gate.md)

[All entries](index.md)
