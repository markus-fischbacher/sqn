<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C027: Slot is read by a node

**Message:** Slot 1 is read by morph1 and cannot be deleted

## What happened

A morph node or the XY pad uses the output of this slot. Deleting the slot would silently lose the automation and the morph.

## Where

The command was not carried out. The patch is unchanged.

## What to do

First delete the node or take the slot out of its inputs, then the slot. The user interface offers to delete the node as well.

## Example

Delete slot 1 that `morph1` reads

[All errors](index.md)
