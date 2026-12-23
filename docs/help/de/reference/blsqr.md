<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# blsqr: Operator mit Zustand

Rechteck und Puls ohne Aliasing, breite (0 bis 1) ist der Anteil oben.

- **Schreibweise:** `blsqr(ph, breite)`
- **Gruppe:** Wellen in Umdrehungen
- **Rollen:** Osc, Shaper
- **Einheit:** ph in Umdrehungen, breite 0 bis 1
- **Wertebereich:** etwa −1.35 bis 1.35

## Wozu

Ersetzt `sqr(ph, breite)` direkt. `breite = 0.5` ist ein Rechteck, kleine Werte geben schmale, nasale Pulse. Bewege `breite` mit einem Slot für Pulsweiten-Modulation. An den Sprungstellen schwingt die Welle über 1 hinaus (bis etwa 1.35). Nur in Osc- und Shaper-Slots.

## Beispiel (in einem Osc-Slot)

```
0.4 * blsqr(ph, 0.5)
```

## Siehe auch

- [sqr](sqr.md)
- [blsaw](blsaw.md)
- [bltri](bltri.md)

[Alle Einträge](index.md)
