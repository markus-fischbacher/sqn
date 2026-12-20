<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F008: Not an SQN patch file

**Message:** The file is not an SQN patch file

## What happened

The file is valid JSON, but the entry "format": "sqn-patch" is missing at the top.

## Where

The file was not loaded. The current patch stays unchanged.

## What to do

Check that you picked the right file.

## Example

An empty JSON file {}

[All errors](index.md)
