<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# blsaw: Operator mit Zustand

Sägezahn ohne Aliasing: wie saw, aber nur mit den Obertönen, die Platz haben.

- **Schreibweise:** `blsaw(ph)`
- **Gruppe:** Wellen in Umdrehungen
- **Rollen:** Osc, Shaper
- **Einheit:** ph in Umdrehungen (0 bis 1 ist eine Schwingung)
- **Wertebereich:** etwa −1.18 bis 1.18

## Wozu

Ersetzt `saw(ph)` direkt und klingt auch bei hohen Tönen sauber. An der Sprungstelle schwingt die Welle über 1 hinaus (bis etwa 1.17), sehr hohe Töne werden leiser. Die Tonhöhe misst `blsaw` aus der Phase selbst, deshalb stimmt es auch bei Pitch-Bend, Glide, `frac(2 * ph)` oder `phasor(f)`. Springt die Phase hart (Hard-Sync, gestufte Phasenmodulation), gilt für diesen Moment die letzte Tonhöhe, bei `blsqr` und `bltri` ebenso. Nur in Osc- und Shaper-Slots.

## Beispiel (in einem Osc-Slot)

```
0.5 * blsaw(ph)
```

## Siehe auch

- [saw](saw.md)
- [blsqr](blsqr.md)
- [bltri](bltri.md)

[Alle Einträge](index.md)
