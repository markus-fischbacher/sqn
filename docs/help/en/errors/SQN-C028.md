<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C028: Not enough free knobs

**Message:** The block heartbeat is 2 free knobs short

## What happened

Every knob argument of a block gets a free knob when inserted. Free means: no formula reads it, nothing is bound to it, and it is untouched (value 0, no name, range 0 to 1).

## Where

The command was not carried out. The patch is unchanged.

## What to do

Free some knobs: remove formulas or bindings that use them and reset them.

## Example

All 64 knobs are taken, `heartbeat` needs two

[All errors](index.md)
