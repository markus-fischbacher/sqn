<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C030: Too many blocks in the patch

**Message:** A patch can use at most 32 different blocks

## What happened

The patch carries a copy of every block it uses. The limit keeps the file small and checkable.

## Where

The command was not carried out. The patch is unchanged.

## What to do

Use fewer different blocks.

## Example

33 different blocks

[All errors](index.md)
