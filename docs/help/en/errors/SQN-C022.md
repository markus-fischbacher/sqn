<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C022: Invalid range

**Message:** The range 5 to 5 is invalid: the smallest value must be below the largest

## What happened

The range of a knob has no width or is the wrong way round. The host maps 0 to 1 onto this range, which needs a smallest value below the largest.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Use a smallest value that is below the largest.

## Example

Set the range of a knob to 5 to 5

[All errors](index.md)
