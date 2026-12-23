<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# phasor: Operator mit Zustand

Eigene Phase, die f-mal pro Sekunde von 0 bis 1 läuft, unabhängig von der Note.

- **Schreibweise:** `phasor(f)`
- **Gruppe:** Operatoren mit Zustand
- **Rollen:** alle Rollen
- **Einheit:** f in Hz
- **Wertebereich:** 0 bis knapp unter 1

## Wozu

Für krumme Frequenzverhältnisse (Glocken, FM) ohne Sprung bei Pitch-Bend: `sin1(phasor(freq * 1.4142))`. Beginnt bei jeder Note bei 0 und läuft endlos, anders als `integ` ohne Grenze. `f` geht von −20 000 bis 20 000, negative Werte laufen rückwärts.

## Beispiel (in einem Osc-Slot)

```
sin1(ph + 0.3 * sin1(phasor(freq * 1.4142)))
```

## Siehe auch

- [integ](integ.md)
- [ph](ph.md)
- [sin1](sin1.md)

[Alle Einträge](index.md)
