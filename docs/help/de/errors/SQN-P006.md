<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P006: Zahl zu groß

**Meldung:** Die Zahl ist zu groß

## Was ist passiert

Die Zahl liegt außerhalb dessen, was die Rechnung mit 32-Bit-Kommazahlen darstellen kann (etwa 3e38).

## Wo

Die Zahl ist markiert.

## Was tun

Nimm eine kleinere Zahl oder schreibe sie als Rechnung, zum Beispiel `1000 * k1` statt einer riesigen Konstanten.

## Beispiel

```
1e999
```

[Alle Fehler](index.md)
