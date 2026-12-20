<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P002: Single = or !

**Message:** A single '=' is not allowed. Use '==' or '!=' to compare

## What happened

A single `=` or `!` has no meaning in the formula language. Formulas have no assignments, and there is no `!` negation.

## Where

The error is at the marked character.

## What to do

To compare, write `==` (equal) or `!=` (not equal). To invert something, use `select()` or calculate `1 - x`.

## Example

```
1 = 2
```

[All errors](index.md)
