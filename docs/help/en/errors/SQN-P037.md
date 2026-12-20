<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P037: Node cannot be read here

**Message:** 'morph1' cannot be read here: the node does not exist, or its inputs are not far enough to the left

## What happened

A slot may only read a morph node or the XY pad if all inputs of the node (and of its control formula) sit in slots with a lower number than the reading slot. That way there is no loop and no feedback, as with `s1` to `s8`. A node may also only read morph nodes with a lower number, and no node reads the XY pad. The rule is checked again when slots are moved.

## Where

The name is marked in the formula. For a node that itself reads a later node, the message belongs to the node.

## What to do

Put the reading slot to the right of the node's inputs, create the node (set its inputs), or read a node with a lower number.

## Example

```
morph1
```

[All errors](index.md)
