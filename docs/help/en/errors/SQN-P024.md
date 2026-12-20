<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P024: Chained comparisons

**Message:** Comparisons cannot be chained. Use brackets or select()

## What happened

Two comparisons follow each other without brackets, for example `1 < 2 < 3`. It does not calculate the way it reads in mathematics.

## Where

The second comparison is marked.

## What to do

Add brackets, for example `(1 < 2) * (2 < 3)`, or use `select()`.

## Example

```
1 < 2 < 3
```

[All errors](index.md)
