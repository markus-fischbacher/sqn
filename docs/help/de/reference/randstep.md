<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# randstep: Operator mit Zustand

Zufallsstufen: rate neue Zufallswerte pro Sekunde, dazwischen gehalten.

- **Schreibweise:** `randstep(rate)`
- **Gruppe:** Zufall und Chaos
- **Rollen:** alle Rollen
- **Einheit:** rate in neuen Werten pro Sekunde
- **Wertebereich:** −1 bis knapp unter 1

## Wozu

Die Zufallsquelle für Tonhöhe, Lautstärke, Filter und Gate. `rate` geht bis 48 000, in langsamen Rollen bis 1000. Bei `rate = 0` bleibt der erste Wert stehen. Dieselbe Taste gibt jedes Mal dieselbe Folge.

## Beispiel (in einem Pitch-Slot)

```
12.0 * randstep(8.0)
```

## Siehe auch

- [noise](noise.md)
- [logistic](logistic.md)
- [hold](hold.md)

[Alle Einträge](index.md)
