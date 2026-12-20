<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P028: Role used twice

**Message:** Only one Amp slot per patch

## What happened

Amp, Filter and Gate may only appear once in a patch. More slots with the same role would be ambiguous.

## Where

The second slot with this role is meant.

## What to do

Change the role of the second slot or delete it.

## Example

A patch with two Amp slots

[All errors](index.md)
