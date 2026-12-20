<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P005: Number starts with a point

**Message:** A number must start with a digit, for example 0.5

## What happened

A point stands without a digit before it. The formula language requires the zero before the decimal point.

## Where

The point is marked.

## What to do

Write `0.5` instead of `.5`.

## Example

```
.5 * t
```

[All errors](index.md)
