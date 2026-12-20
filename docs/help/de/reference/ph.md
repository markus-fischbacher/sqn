<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# ph: Eingang

Phase des Oszillators in Umdrehungen von 0 bis 1, nur in Osc-Slots.

- **Schreibweise:** `ph`
- **Gruppe:** Eingänge: Signale
- **Rollen:** Osc
- **Einheit:** Umdrehungen
- **Wertebereich:** 0 bis 1

## Wozu

Sie sagt, wo die Schwingung gerade steht. Die Engine rechnet sie aus der Tonhöhe: eine Umdrehung pro Schwingung. `sin1(ph)` ist ein Sinuston, `saw(ph)` ein Sägezahn. In anderen Rollen meldet SQN einen Fehler.

## Beispiel (in einem Osc-Slot)

```
sin1(ph)
```

## Siehe auch

- [sin1](sin1.md)
- [saw](saw.md)
- [freq](freq.md)

[Alle Einträge](index.md)
