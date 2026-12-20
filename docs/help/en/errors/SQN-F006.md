<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F006: Duplicate key

**Message:** The key "format" appears twice in the same object

## What happened

Two entries have the same name. It is not clear which one should count, so SQN does not load the file.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Delete one of the two entries in a text editor.

## Example

The key "format" appears twice

[All errors](index.md)
