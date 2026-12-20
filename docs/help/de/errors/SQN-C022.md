<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C022: Ungültiger Bereich

**Meldung:** Der Bereich 5 bis 5 ist ungültig: der kleinste Wert muss unter dem größten liegen

## Was ist passiert

Der Bereich eines Reglers hat keine Breite oder ist verkehrt herum. Der Host bildet 0 bis 1 auf diesen Bereich ab, das geht nur mit einem kleinsten Wert unter dem größten.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Nimm einen kleinsten Wert, der kleiner ist als der größte.

## Beispiel

Den Bereich eines Reglers auf 5 bis 5 setzen

[Alle Fehler](index.md)
