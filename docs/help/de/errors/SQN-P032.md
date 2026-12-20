<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P032: Delay-Speicher zu groß

**Meldung:** Die Delays dieses Patches brauchen zu viel Speicher. Nimm weniger Delays oder setze sie in Slots mit langsamer Rechenrate

## Was ist passiert

Jeder `delay` belegt pro Stimme einen Ringspeicher, und in schnellen Slots (Osc, Shaper) ist er groß. Alle Delays zusammen überschreiten die Grenze von 1 MiB pro Stimme.

## Wo

Der Slot, in dem die Grenze überschritten wird, ist gemeint.

## Was tun

Nimm weniger `delay`, setze sie in Slots mit langsamer Rechenrate (Pitch, Amp, Filter, Gate) oder senke die Überabtastung.

## Beispiel

14 Delays in Osc-Slots

[Alle Fehler](index.md)
