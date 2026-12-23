<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-B005: Argument description invalid

**Message:** In example.sqnblock params[0] is invalid

## What happened

Something is wrong with an argument: id, type, range (`min` below `max`, `default` in between, magnitude at most 1000000), knob name (at most 14 characters) or fallback signal. At most 8 arguments.

## Where

The block is not offered. The file is never changed.

## What to do

Correct the named entry.

## Example

`min` 5, `max` 1

[All errors](index.md)
