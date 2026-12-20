<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C002: Position out of range

**Message:** Position 5 does not exist, allowed are 0 to 1

## What happened

The target position of an insert or move is outside the row of slots.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Use a position from 0 (far left) to the number of slots (far right).

## Example

Insert a slot at position 5 when there is only one slot

[All errors](index.md)
