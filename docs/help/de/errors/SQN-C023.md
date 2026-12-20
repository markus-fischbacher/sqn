<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C023: Bereich fest

**Meldung:** Macros, Morph-Positionen und das XY-Pad haben immer den Bereich 0 bis 1

## Was ist passiert

Nur die Pool-Regler (`k1` bis `k64`) haben einen eigenen Bereich. Macros, die Positionen der Morph-Knoten und das XY-Pad laufen immer von 0 bis 1, damit sie in jedem Patch gleich zu bedienen sind.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Ändere den Bereich eines Pool-Reglers statt eines Macros.

## Beispiel

Den Bereich eines Macros ändern

[Alle Fehler](index.md)
