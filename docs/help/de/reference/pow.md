<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# pow: Funktion

Potenz: x hoch y. Der Operator `^` macht dasselbe.

- **Schreibweise:** `pow(x, y)`
- **Gruppe:** Potenz und Logarithmus
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** immer eine endliche Zahl

## Wozu

Bei ganzzahligem Exponenten gilt das Vorzeichen der Basis: `(-2)^3` ist −8. Bei krummem Exponenten gilt der Betrag der Basis. Die Basis 0 liefert nie unendlich: `0^0` ist 1, `0^y` ist 0 für y über 0. So kann ein Regler gefahrlos auf 0 fahren.

## Beispiel (in einem Amp-Slot)

```
pow(1.0 - t, 2.0)
```

## Siehe auch

- [exp](exp.md)
- [sqrt](sqrt.md)
- [db](db.md)

[Alle Einträge](index.md)
