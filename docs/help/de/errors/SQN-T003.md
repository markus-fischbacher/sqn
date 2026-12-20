<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T003: Pflichtangabe im Theme fehlt

**Meldung:** Im Theme example.json fehlt die Angabe id, sie ist ungültig oder doppelt vergeben

## Was ist passiert

"id" (nur a–z, 0–9 und Minus, höchstens 48 Zeichen) oder "name" (mit "de" und/oder "en") fehlt oder ist ungültig, oder eine andere Theme-Datei hat dieselbe "id".

## Wo

Das Theme wird nicht angeboten. Bei doppelter "id" gewinnt die Datei, die im Alphabet zuerst kommt.

## Was tun

Ergänze oder ändere die Angabe. Jede Theme-Datei braucht eine eigene "id".

## Beispiel

Eine Datei ohne "id"

[Alle Fehler](index.md)
