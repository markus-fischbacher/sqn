<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C029: Another version of the block in the patch

**Message:** The patch holds heartbeat in version 2, the library has version 1

## What happened

A patch knows only one version of each block, otherwise the same name would mean two things. Inserting would switch every call in the patch to the new version. That never happens on its own.

## Where

The command was not carried out. The patch is unchanged.

## What to do

Confirm that all calls in the patch should switch to the new version, or cancel.

## Example

Version 2 in the patch, version 1 in the library

[All errors](index.md)
