<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T001: Theme-Datei nicht lesbar

**Meldung:** Die Theme-Datei example.json lässt sich nicht lesen (Zeile 1)

## Was ist passiert

Die Datei ist kein gültiges JSON (ein Komma, eine Klammer oder ein Anführungszeichen fehlt oder ist zu viel), sie enthält kein Objekt, sie ist größer als 256 KB oder sie lässt sich nicht öffnen. Zeile 0 heißt: Die Datei ist zu groß oder nicht lesbar.

## Wo

Das Theme wird nicht angeboten. Ist es gerade aktiv, bleibt das bisher gültige Theme; beim Start gilt Neon Cyber. Die Datei wird nie verändert.

## Was tun

Prüfe die genannte Zeile. Eine Vorlage zum Kopieren liegt im Themes-Ordner (_vorlage.json). Sobald Du die Datei speicherst, wird sie neu gelesen.

## Beispiel

Eine Datei mit einem Komma zu viel: {"a":1,}

[Alle Fehler](index.md)
