<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-C007: Slot liest nach rechts

**Meldung:** Slot 2 würde einen Slot rechts von sich lesen. Slots lesen nur nach links

## Was ist passiert

Slots dürfen nur Slots mit kleinerer Nummer lesen (Verkettung nur vorwärts). Durch Einfügen, Löschen, Verschieben oder Umstellen würde eine Formel auf einen Slot rechts von ihr zeigen.

## Wo

Der Befehl, der die Meldung ausgelöst hat, wurde nicht ausgeführt. Der Patch ist unverändert.

## Was tun

Ändere zuerst die Formel, die `s1` bis `s8` benutzt, oder verschiebe den Slot an eine andere Stelle.

## Beispiel

Slot 1 hinter einen Slot schieben, der `s1` liest

[Alle Fehler](index.md)
