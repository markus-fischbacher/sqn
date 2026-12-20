<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F016: Upgrade failed

**Message:** The file of format version 0 cannot be upgraded to the current version

## What happened

Old files are upgraded step by step on load. This did not work for this file because it does not match the old format.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Use another file. The original file is never changed.

## Example

A version 0 file with broken content

[All errors](index.md)
