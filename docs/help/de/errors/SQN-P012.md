<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P012: Rechenzeichen fehlt

**Meldung:** Vor dieser Stelle fehlt ein Rechenzeichen

## Was ist passiert

Zwei Werte stehen nebeneinander, ohne dass dazwischen ein Rechenzeichen steht.

## Wo

Der zweite Wert ist markiert.

## Was tun

Setze `+`, `-`, `*` oder `/` dazwischen. Ein Malzeichen darfst du nicht weglassen: `2 * t`, nicht `2t`.

## Beispiel

```
1 2
```

[Alle Fehler](index.md)
