<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P036: Knoten-Eingänge passen nicht zusammen

**Meldung:** Die Eingänge von morph1 passen nicht zusammen: Osc, Amp

## Was ist passiert

Ein Morph-Knoten und das XY-Pad überblenden Eingänge, und das geht nur, wenn alle dieselbe Einheit haben. Osc und Shaper zählen als eine Gruppe (Audio), Pitch, Amp und Filter sind je eine eigene Gruppe. Gate und Note-Index sind nie erlaubt: ein Gate ist eine Ja-Nein-Entscheidung und ein Note-Index eine ganze Zahl, das Mittel zweier Stufen wäre ein Wert, den keiner der beiden Slots wollte.

## Wo

Der Knoten liefert 0, der Patch läuft sonst weiter. Die Meldung gehört zum Knoten, nicht zu einem Slot.

## Was tun

Wähle Eingänge mit derselben Einheit (zum Beispiel zwei Osc-Slots) oder lass die Überblendung per `select` in der Formel eines Slots machen.

## Beispiel

Morph-Knoten zwischen einem Osc- und einem Amp-Slot

[Alle Fehler](index.md)
