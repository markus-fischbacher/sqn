<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-B006: Formel im Baustein fehlerhaft

**Meldung:** In example.sqnblock hat formula einen Fehler (SQN-P014)

## Was ist passiert

`formula`, `insert` oder `preview` lässt sich nicht übersetzen oder liest Verbotenes (Regler, Macros, andere Slots, Morph-Knoten, das XY-Pad oder `x` in `formula`). Ein Baustein ruft keinen Baustein auf.

## Wo

Der Baustein wird nicht angeboten. Die Datei wird nie verändert.

## Was tun

Schlage die genannte ID nach und korrigiere die Formel.

## Beispiel

`formula` liest `k1`

[Alle Fehler](index.md)
