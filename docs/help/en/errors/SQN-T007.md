<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T007: Contrast too low

**Message:** In the theme example.json the contrast is too low: syntax.comment/field 1.8

## What happened

Text or syntax colours have less than 4.5 : 1 on their background, or signal colours, handles and the accent colour have less than 3 : 1 (WCAG formula). The message shows the measured ratio for each pair.

## Where

The theme is applied anyway and shows a warning sign. SQN only reports and does not decide on taste.

## What to do

Make the first colour of the pair lighter or darker, or change the background. The colour "line" is exempt from the check.

## Example

"comment" in "syntax" almost as dark as the formula field

[All errors](index.md)
