<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C007: Slot reads to the right

**Message:** Slot 2 would read a slot to its right. Slots only read to the left

## What happened

Slots may only read slots with a lower number (forward-only chaining). Inserting, deleting, moving or changing would make a formula point at a slot to its right.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Change the formula that uses `s1` to `s8` first, or move the slot somewhere else.

## Example

Move slot 1 behind a slot that reads `s1`

[All errors](index.md)
