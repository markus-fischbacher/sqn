<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# max: Funktion

Der größere von zwei Werten.

- **Schreibweise:** `max(a, b)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie die Argumente
- **Wertebereich:** der größere Wert

## Wozu

Begrenzt einen Wert nach unten: `max(x, 0.0)` schneidet alles Negative ab. Für eine Begrenzung nach beiden Seiten nimm `clamp`.

## Beispiel (in einem Osc-Slot)

```
max(0.0, sin1(ph))
```

## Siehe auch

- [min](min.md)
- [clamp](clamp.md)

[Alle Einträge](index.md)
