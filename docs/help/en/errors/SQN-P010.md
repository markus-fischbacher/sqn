<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P010: Unexpected closing bracket

**Message:** A closing bracket ')' is in the wrong place

## What happened

A `)` has no matching opening bracket, or a value is missing before it.

## Where

The `)` is marked.

## What to do

Remove the `)` or add the missing `(` or the missing value.

## Example

```
1 + 2)
```

[All errors](index.md)
