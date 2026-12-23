<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# lorenz: Operator mit Zustand

Chaotische, weiche Schwingung (Lorenz-System), etwa freq Schwingungen pro Sekunde.

- **Schreibweise:** `lorenz(freq)`
- **Gruppe:** Zufall und Chaos
- **Rollen:** alle Rollen
- **Einheit:** freq in Schwingungen pro Sekunde (ungefähr)
- **Wertebereich:** −1 bis 1, meist innerhalb von ±0.9

## Wozu

Pendelt um zwei Zentren und wechselt unvorhersehbar zwischen ihnen. Als LFO bewegt es Filter oder Tonhöhe lebendig, als Klang gibt es raue Texturen. `freq` geht bis 2000, in langsamen Rollen bis 100. Ein Aufruf in einem Osc- oder Shaper-Slot kostet viel Rechenleistung.

## Beispiel (in einem Filter-Slot)

```
24.0 * lorenz(2.0)
```

## Siehe auch

- [logistic](logistic.md)
- [sin1](sin1.md)
- [phasor](phasor.md)

[Alle Einträge](index.md)
