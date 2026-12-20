<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P001: Unknown character

**Message:** Unknown character '$'

## What happened

The formula contains a character the formula language does not know.

## Where

The character is marked in the formula. Characters that cannot be shown appear as a hex value, for example 0xC3.

## What to do

Delete the character. Allowed are digits, letters, underscore, round brackets, the characters + - * / % ^ < > = ! and the comma between arguments. Special characters from word processors (typographic quotes, long dashes) are not allowed.

## Example

```
t $ 2
```

[All errors](index.md)
