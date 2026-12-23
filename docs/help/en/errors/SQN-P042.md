<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P042: Block inside the patch invalid

**Message:** The copy of the block heartbeat inside the patch is invalid (SQN-P014)

## What happened

A patch carries a copy of every block it uses and always computes with it. This copy fails the check: its formula has an error or reads something a block must not read. The message names the ID of the actual error. This happens with files that were edited by hand or damaged.

## Where

The place in the text is marked: the name of the block in your formula. The slot plays what worked last, the others keep running.

## What to do

Insert the block again from the library, or correct the `blocks` entry in the file.

## Example

A patch file whose copy reads `k1`

[All errors](index.md)
