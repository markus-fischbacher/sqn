<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C005: Option does not fit the role

**Message:** The option 'oversampling' does not exist for the role Osc

## What happened

Oversampling only applies to Shaper slots, the pitch source only to Osc slots.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Change the role of the slot first or leave the option at its default.

## Example

Oversampling 2 on an Osc slot

[All errors](index.md)
