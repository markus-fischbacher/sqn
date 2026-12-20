<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C026: Node reads itself or a later one

**Message:** morph1 may only read morph nodes with a lower number

## What happened

A morph node may not read itself or a node with a higher number, and no node may read the XY pad. That way there is no loop and no feedback.

## Where

The command was not carried out. The patch is unchanged.

## What to do

Read a morph node with a lower number, or slots.

## Example

Morph node 1 reads itself

[All errors](index.md)
