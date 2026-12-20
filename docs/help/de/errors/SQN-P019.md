<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P019: Formel hat zu viele Teile

**Meldung:** Die Formel ist zu lang (Grenze: 256 Teile)

## Was ist passiert

Die Formel besteht aus mehr Zahlen, Eingängen und Funktionen, als ein Slot verarbeiten kann.

## Wo

Die Markierung steht an dem Teil, der die Grenze überschreitet.

## Was tun

Vereinfache die Formel oder teile sie auf mehrere Slots auf.

## Beispiel

`t + t + t + ...` mit 200 Summanden

[Alle Fehler](index.md)
