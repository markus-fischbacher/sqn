<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P008: Unexpected comma

**Message:** Unexpected ','. The decimal separator is '.', the comma only separates function arguments

## What happened

A comma stands where no function call is running. Most often it was meant as a decimal separator.

## Where

The comma is marked.

## What to do

Write `1.5` instead of `1,5`. You only need the comma between arguments, for example `pow(2, 3)`.

## Example

```
1,5 * t
```

[All errors](index.md)
