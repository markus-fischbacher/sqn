<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P025: Eingang in dieser Rolle nicht lesbar

**Meldung:** 'ph' kann nur in Osc-Slots gelesen werden

## Was ist passiert

`x` hat nur in Shaper-Slots einen Sinn (das Signal, das hineinläuft), `ph` nur in Osc-Slots (die Phase).

## Wo

Der Name des Eingangs ist markiert.

## Was tun

Stelle die Rolle des Slots um, oder lies den Wert eines anderen Slots mit `s1`, `s2`, ...

## Beispiel

```
ph
```

[Alle Fehler](index.md)
