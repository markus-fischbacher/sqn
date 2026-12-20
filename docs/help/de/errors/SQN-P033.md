<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P033: Patch zu rechenintensiv

**Meldung:** Dieser Patch ist zu rechenintensiv: Schon eine einzelne Stimme braucht mehr als das ganze Rechenbudget

## Was ist passiert

SQN schätzt die Rechenzeit einer Stimme aus den Befehlen der Formeln, der Rechenrate, der Überabtastung, den Operatoren mit Zustand, dem Filter und dem Unison. Schon eine einzelne Stimme würde mehr als ein Viertel eines Prozessorkerns brauchen (Referenz: M3 Pro, 48 kHz). Dann gäbe es Aussetzer, und auch eine einzige Stimme lässt sich nicht retten.

## Wo

Der Slot mit dem größten Anteil an den Kosten ist markiert. Die Formel dieses Slots wird nicht übernommen; es bleibt die letzte Version, die ging.

## Was tun

Nimm weniger teure Funktionen (`pow`, `tan`, `sin1` und `cos1` kosten viel), senke die Überabtastung im Shaper (8-fach kostet das Achtfache der Formel), nimm weniger Slots mit schneller Rechenrate (Osc, Shaper) oder verschiebe Rechnungen in Slots mit langsamer Rechenrate (Pitch, Amp, Filter, Gate).

## Beispiel

Osc und Shaper mit 8-facher Überabtastung und vielen `pow` in jedem Slot

[Alle Fehler](index.md)
