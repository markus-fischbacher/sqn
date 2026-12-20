<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-F002: Kein gültiges JSON

**Meldung:** Die Datei ist kein gültiges JSON (Fehler bei Byte 7)

## Was ist passiert

Die Datei lässt sich nicht lesen: ein Komma, eine Klammer oder ein Anführungszeichen fehlt oder ist zu viel, oder die Datei ist abgeschnitten.

## Wo

Die Datei wurde nicht geladen. Der aktuelle Patch bleibt unverändert.

## Was tun

Öffne die Datei in einem Texteditor und gehe zu der genannten Stelle. Kommentare und ein Komma vor der schließenden Klammer sind in JSON nicht erlaubt. Ist die Datei abgeschnitten, nimm die Sicherung.

## Beispiel

Ein Komma vor der schließenden Klammer

[Alle Fehler](index.md)
