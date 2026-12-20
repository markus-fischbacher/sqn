<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P026: Zu viele Operatoren mit Gedächtnis

**Meldung:** Ein Slot darf höchstens 16 Operatoren mit Gedächtnis haben (integ, delay, smooth, hold)

## Was ist passiert

`integ`, `delay`, `smooth` und `hold` merken sich Werte, und dieser Speicher wird für jede Stimme belegt. Deshalb ist die Zahl pro Slot begrenzt.

## Wo

Der Operator, der die Grenze überschreitet, ist markiert.

## Was tun

Verteile die Operatoren auf mehrere Slots oder verzichte auf einige.

## Beispiel

17 mal `integ(t)` addiert

[Alle Fehler](index.md)
