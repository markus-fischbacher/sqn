<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P021: Slot reads forward

**Message:** Slot 3 cannot read slot 3. A slot can only read slots below its number

## What happened

A formula reads its own slot or a later one. Slots are calculated from left to right, and there is no feedback in version 1.

## Where

The name of the slot being read (`s3`) is marked.

## What to do

Only read slots with a smaller number. If needed, swap the order of the slots.

## Example

```
s3
```

[All errors](index.md)
