<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P016: Falsche Anzahl Argumente

**Meldung:** Falsche Anzahl Argumente bei sin: erwartet werden 1

## Was ist passiert

Die Funktion wurde mit zu vielen oder zu wenigen Werten aufgerufen.

## Wo

Markiert ist der Funktionsname, bei zu vielen Argumenten das erste überzählige.

## Was tun

Gib genau so viele Werte an, wie die Meldung nennt, getrennt durch Kommas: `clamp(x, 0, 1)`. Die Referenz zeigt jede Funktion mit Beispiel.

## Beispiel

```
sin(t, t)
```

[Alle Fehler](index.md)
