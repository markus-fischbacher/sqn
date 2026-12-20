<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C006: Invalid pitch source

**Message:** The pitch source of slot 2 would not be a Pitch slot to its left

## What happened

An Osc slot may only take its pitch from a Pitch slot with a lower number. This also happens when the Pitch slot would be deleted, moved or changed.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Choose another source, or remove it from the Osc slot first.

## Example

Delete a Pitch slot that an Osc slot uses as its source

[All errors](index.md)
