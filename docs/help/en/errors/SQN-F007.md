<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F007: Number out of range

**Message:** The number at byte 5 is too large or too long

## What happened

A number in the file is not finite (for example 1e999) or has an absurd number of digits.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Replace the number with a sensible value.

## Example

The number 1e999

[All errors](index.md)
