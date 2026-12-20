<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P025: Input not readable in this role

**Message:** 'ph' can only be read in Osc slots

## What happened

`x` only makes sense in Shaper slots (the signal that flows in), `ph` only in Osc slots (the phase).

## Where

The name of the input is marked.

## What to do

Change the role of the slot, or read the value of another slot with `s1`, `s2`, ...

## Example

```
ph
```

[All errors](index.md)
