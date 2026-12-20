<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# min: Funktion

Der kleinere von zwei Werten.

- **Schreibweise:** `min(a, b)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie die Argumente
- **Wertebereich:** der kleinere Wert

## Wozu

Begrenzt einen Wert nach oben: `min(x, 0.5)` wird nie größer als 0.5. Für eine Begrenzung nach beiden Seiten nimm `clamp`.

## Beispiel (in einem Amp-Slot)

```
min(1.0, t * 4.0)
```

## Siehe auch

- [max](max.md)
- [clamp](clamp.md)

[Alle Einträge](index.md)
