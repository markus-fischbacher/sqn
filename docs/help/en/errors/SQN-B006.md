<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-B006: Formula inside the block has an error

**Message:** In example.sqnblock formula has an error (SQN-P014)

## What happened

`formula`, `insert` or `preview` does not compile, or reads something forbidden (knobs, macros, other slots, morph nodes, the XY pad, or `x` in `formula`). A block does not call a block.

## Where

The block is not offered. The file is never changed.

## What to do

Look up the named ID and correct the formula.

## Example

`formula` reads `k1`

[All errors](index.md)
