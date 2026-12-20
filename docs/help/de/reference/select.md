<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# select: Funktion

Wählt a, wenn c mindestens 0.5 ist, sonst b.

- **Schreibweise:** `select(c, a, b)`
- **Gruppe:** Grundrechnung
- **Rollen:** alle Rollen
- **Einheit:** wie a und b
- **Wertebereich:** a oder b

## Wozu

Das ist das Wenn-dann der Formelsprache. Als Bedingung nimmst du einen Vergleich wie `t < 0.1`, der 1 oder 0 liefert. Beide Zweige werden immer berechnet, auch Operatoren mit Zustand im nicht gewählten Zweig laufen weiter.

## Beispiel (in einem Amp-Slot)

```
select(t < 0.1, 1.0, 0.3)
```

## Siehe auch

- [sign](sign.md)
- [hold](hold.md)
- [gate](gate.md)

[Alle Einträge](index.md)
