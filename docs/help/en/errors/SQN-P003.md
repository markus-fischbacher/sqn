<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P003: Wrong kind of bracket

**Message:** Only round brackets ( ) are allowed, not '['

## What happened

You used square or curly brackets. The formula language only knows round brackets.

## Where

The error is at the marked bracket.

## What to do

Replace `[ ]` and `{ }` with `( )`.

## Example

```
[t]
```

[All errors](index.md)
