<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P024: Verkettete Vergleiche

**Meldung:** Vergleiche lassen sich nicht verketten. Nimm Klammern oder select()

## Was ist passiert

Zwei Vergleiche stehen ohne Klammern hintereinander, zum Beispiel `1 < 2 < 3`. Das rechnet nicht so, wie es in der Mathematik gelesen wird.

## Wo

Der zweite Vergleich ist markiert.

## Was tun

Setze Klammern, zum Beispiel `(1 < 2) * (2 < 3)`, oder benutze `select()`.

## Beispiel

```
1 < 2 < 3
```

[Alle Fehler](index.md)
