<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P035: Note-Index cannot read this

**Message:** A Note-Index slot cannot read 'freq'

## What happened

The Note-Index slot decides which step of the scale the note plays, and that happens before all other slots. So it may not read the pitch (`freq`, it depends on the slot itself) or the value of another slot (`s1`, `s2`, ...).

## Where

The name of the input is marked.

## What to do

Calculate the step from time (`t`, `beat`, `beat_frac`, `bar`), the note (`note`), the velocity (`vel`), `gate`, knobs and macros. If you want to read another slot, move that calculation into the Note-Index slot.

## Example

```
freq
```

[All errors](index.md)
