<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C019: Patch not valid

**Message:** The patch is not consistent: duplicate slot IDs, bindings without a slot, or too many slots

## What happened

A whole patch (load or dice) fails the structure check. Formulas with errors, on the other hand, are allowed: they are stored and reported.

## Where

The command that caused the message was not carried out. The patch is unchanged.

## What to do

Use another patch. For a file: it is damaged or comes from another version.

## Example

A patch with two slots of the same ID

[All errors](index.md)
