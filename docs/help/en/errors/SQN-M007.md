<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-M007: Plug-in does not answer

**Message:** The plug-in did not take the request in time.

## What happened

The server waits at most 2 seconds for the DAW's user interface thread. Then the job is dropped and never run later.

## Where

In the answer to the AI program and in the activity log.

## What to do

Close open dialogs in the DAW and ask the AI to try again.

## Example

A call while the DAW is busy

[All errors](index.md)
