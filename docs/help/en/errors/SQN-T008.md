<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T008: Built-in theme invalid

**Message:** The built-in theme {id} is invalid. SQN uses fixed fallback values

## What happened

One of the built-in theme files contains an error. This is a bug in SQN, not a mistake of yours.

## Where

Neon Cyber runs with fixed values built into the program so the window stays readable. A broken Industrial or Oscilloscope is not offered.

## What to do

Report the error with its ID. Your own themes are not affected.

## Example

Cannot be triggered with the shipped files: a CI test checks that every built-in theme is valid and meets the contrast rule. The check stays as a safety net.

[All errors](index.md)
