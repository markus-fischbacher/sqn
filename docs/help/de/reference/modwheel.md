<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# modwheel: Eingang

Modulationsrad (MIDI CC 1), 0 unten bis 1 oben, für alle Stimmen gleich.

- **Schreibweise:** `modwheel`
- **Gruppe:** Eingänge: Regler, Macros, Slots
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Das Modulationsrad Deines Keyboards (CC 1, Wert durch 127), über 10 ms geglättet, damit keine Stufen zu hören sind. Es gilt für alle Stimmen und alle MIDI-Kanäle gleich, ist kein Host-Parameter und steht nicht im Patch. Beim Laden und nach CC 121 (Controller zurücksetzen) steht es auf 0. Jede Formel darf es lesen, auch ein Pitch- oder Note-Index-Slot.

## Beispiel (in einem Amp-Slot)

```
0.5 + 0.5 * modwheel
```

## Siehe auch

- [xy_x](xy_x.md)
- [k1–k64](k.md)
- [m1–m8](m.md)

[Alle Einträge](index.md)
