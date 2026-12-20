<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F014: Invalid value

**Message:** The entry "slots[0].role" has an invalid value

## What happened

The value has the right type but is not allowed: out of range, not a whole number where one is needed, or an unknown name (for example a role).

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Use an allowed value. Roles are osc, pitch, amp, filter, shaper and gate.

## Example

A role "banjo"

[All errors](index.md)
