<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# arccos: Funktion

Umkehrung des Kosinus. Das Argument wird auf −1 bis 1 geklemmt.

- **Schreibweise:** `arccos(x)`
- **Gruppe:** Trigonometrie in Radiant
- **Rollen:** alle Rollen
- **Einheit:** Radiant
- **Wertebereich:** 0 bis π

## Wozu

Das Gegenstück zu `arcsin`. Auch hier verhindert das Klemmen ungültige Werte.

## Beispiel (in einem Osc-Slot)

```
arccos(cos1(ph)) / pi * 2.0 - 1.0
```

## Siehe auch

- [arcsin](arcsin.md)
- [cos](cos.md)

[Alle Einträge](index.md)
