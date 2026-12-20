<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F001: File too large

**Message:** The file is larger than 1048576 bytes

## What happened

A patch file is never this big. It is probably not an SQN file, or it is damaged.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Check that you picked the right file. A real patch file ends in .sqnpatch.

## Example

A file of 1 MiB plus one byte

[All errors](index.md)
