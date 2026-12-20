<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C021: Slot is read by others

**Message:** Slot 1 is read by slot 2 and cannot be deleted

## What happened

Another formula uses the output of this slot (`s1` to `s8`). After deleting it, that formula would silently read a different slot.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

First change the formulas of the slots named so they no longer read this slot, then delete the slot.

## Example

Delete slot 1 that slot 2 reads with `s1`

[All errors](index.md)
