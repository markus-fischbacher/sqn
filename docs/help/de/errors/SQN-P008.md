<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P008: Unerwartetes Komma

**Meldung:** Unerwartetes Komma. Der Dezimalpunkt ist '.', das Komma trennt nur Argumente einer Funktion

## Was ist passiert

Ein Komma steht an einer Stelle, an der kein Funktionsaufruf läuft. Meist ist es als Dezimalzeichen gedacht.

## Wo

Das Komma ist markiert.

## Was tun

Schreibe `1.5` statt `1,5`. Das Komma brauchst du nur zwischen Argumenten, zum Beispiel `pow(2, 3)`.

## Beispiel

```
1,5 * t
```

[Alle Fehler](index.md)
