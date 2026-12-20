<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C025: Node input points to nothing

**Message:** An input of morph1 points to a slot or node that does not exist

## What happened

A morph node and the XY pad read slots (by ID) and other morph nodes. The target of an input is missing here, or an input is missing.

## Where

The command was not carried out. The patch is unchanged.

## What to do

Use a slot ID that exists, or a morph node that is defined.

## Example

Create a morph node whose input reads slot 99

[All errors](index.md)
