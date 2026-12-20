<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T004: Theme value invalid

**Message:** In the theme example.json the value colors.bg is invalid. The value of Neon Cyber or the limit is used

## What happened

The value is missing, has the wrong type, is not a valid colour ("#RRGGBB" or "#RRGGBBAA"), or is outside the allowed limits.

## Where

The theme is offered anyway and shows a warning sign. Only this value is replaced: colours and switches take the value of Neon Cyber, numbers outside the limits are set to the limit.

## What to do

Correct the value named. The limits are in the theme specification and in the template _vorlage.json.

## Example

"bg": "red" instead of a colour like "#0A0A14"

[All errors](index.md)
