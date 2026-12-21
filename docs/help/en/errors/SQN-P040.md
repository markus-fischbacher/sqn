<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P040: Amp does not fall after release

**Message:** Amp does not fall after release: notes keep sounding for up to 30 s. Tip: multiply by gate or t_off.

## What happened

The Amp formula reads nothing that changes after a key is released (neither `gate` nor `t_off` nor the time `t`). A voice only ends when Amp falls below 0.00001, at the latest 30 s after the release. With an Amp like `1` every released note therefore keeps sounding until then, and notes pile up. This is a warning, not an error: the patch runs, and the tip below fixes it.

## Where

The message is shown in the status line. The patch keeps running unchanged. The "Panic" button in the header silences everything at once.

## What to do

Multiply Amp by `gate` (a hard end on release) or build in a release time, for example `gate + (1 - gate) * exp(-t_off * 8)`.

## Example

An Amp slot with the formula `1`

[All errors](index.md)
