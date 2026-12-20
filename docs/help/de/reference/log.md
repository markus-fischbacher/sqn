<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# log: Funktion

Natürlicher Logarithmus. Das Argument ist mindestens 1e-30.

- **Schreibweise:** `log(x)`
- **Gruppe:** Potenz und Logarithmus
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** endliche Zahl

## Wozu

Die Umkehrung von `exp`. Weil das Argument nach unten begrenzt ist, liefert `log(0)` eine sehr große negative Zahl statt minus unendlich.

## Beispiel (in einem Amp-Slot)

```
log(1.0 + t * 10.0) / 3.0
```

## Siehe auch

- [exp](exp.md)
- [log2](log2.md)

[Alle Einträge](index.md)
