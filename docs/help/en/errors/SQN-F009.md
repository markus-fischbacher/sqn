<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F009: File version unreadable

**Message:** The format version 0 is not a valid version

## What happened

"formatVersion" is missing, is not a whole number from 1, or there is no upgrade path from this version to the current one.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Write the version the file was saved with. That is usually 1.

## Example

Format version 0

[All errors](index.md)
