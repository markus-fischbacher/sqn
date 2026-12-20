<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P014: Unknown name

**Message:** Unknown name 'foo'

## What happened

The name is neither an input (`t`, `ph`, `k1` to `k64`, `m1` to `m8`, `s1` to `s8`, ...) nor a constant (`pi`, `tau`, `phi`, `e`).

## Where

The name is marked.

## What to do

Check the spelling (lowercase) and whether the knob exists: there are `k1` to `k64`, not `k0` or `k65`. The list of all names is in the reference.

## Example

```
foo
```

[All errors](index.md)
