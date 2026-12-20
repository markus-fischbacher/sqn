<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P012: Operator missing

**Message:** Expected an operator before this

## What happened

Two values stand next to each other without an operator between them.

## Where

The second value is marked.

## What to do

Put `+`, `-`, `*` or `/` between them. You cannot leave out a multiplication sign: `2 * t`, not `2t`.

## Example

```
1 2
```

[All errors](index.md)
