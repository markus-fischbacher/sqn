<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P009: Closing bracket missing

**Message:** Missing closing bracket ')'

## What happened

A bracket was opened and not closed again.

## Where

The mark is where the formula ends or something else follows although `)` is needed.

## What to do

Add the missing `)`. Count the opening and closing brackets.

## Example

```
(1 + 2
```

[All errors](index.md)
