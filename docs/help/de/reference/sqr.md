<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# sqr: Funktion

Rechteck: +1 solange frac(x) kleiner als die Breite ist, sonst −1.

- **Schreibweise:** `sqr(x, breite)`
- **Gruppe:** Wellen in Umdrehungen
- **Rollen:** alle Rollen
- **Einheit:** x in Umdrehungen, breite 0 bis 1
- **Wertebereich:** −1 oder 1

## Wozu

Die Breite 0.5 gibt ein gleichmäßiges Rechteck, kleinere Werte klingen dünner und nasaler (Pulswelle). Die Breite wird auf 0 bis 1 begrenzt. Nicht bandbegrenzt, hohe Töne können Aliasing erzeugen.

## Beispiel (in einem Osc-Slot)

```
sqr(ph, 0.25)
```

## Siehe auch

- [saw](saw.md)
- [tri](tri.md)
- [frac](frac.md)

[Alle Einträge](index.md)
