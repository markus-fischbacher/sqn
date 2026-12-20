<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P037: Knoten hier nicht lesbar

**Meldung:** 'morph1' kann hier nicht gelesen werden: Der Knoten fehlt, oder seine Eingänge liegen nicht weit genug links

## Was ist passiert

Ein Slot darf einen Morph-Knoten oder das XY-Pad nur lesen, wenn alle Eingänge des Knotens (und der Steuerformel) in Slots mit kleinerer Nummer liegen als der lesende Slot. So gibt es keine Schleife und keine Rückkopplung, wie bei `s1` bis `s8`. Ein Knoten darf außerdem nur Morph-Knoten mit kleinerer Nummer lesen, und kein Knoten liest das XY-Pad. Beim Verschieben von Slots wird die Regel neu geprüft.

## Wo

Der Name ist in der Formel markiert. Bei einem Knoten, der selbst einen späteren Knoten liest, steht die Meldung am Knoten.

## Was tun

Lege den lesenden Slot rechts von den Eingängen des Knotens, lege den Knoten an (Eingänge setzen) oder lies einen Knoten mit kleinerer Nummer.

## Beispiel

```
morph1
```

[Alle Fehler](index.md)
