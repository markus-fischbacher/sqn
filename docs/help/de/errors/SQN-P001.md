<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P001: Unbekanntes Zeichen

**Meldung:** Unbekanntes Zeichen '$'

## Was ist passiert

In der Formel steht ein Zeichen, das die Formelsprache nicht kennt.

## Wo

Das Zeichen ist in der Formel markiert. Nicht darstellbare Zeichen erscheinen als Hex-Wert, zum Beispiel 0xC3.

## Was tun

Lösche das Zeichen. Erlaubt sind Ziffern, Buchstaben, Unterstrich, runde Klammern und die Zeichen + - * / % ^ < > = ! und das Komma zwischen Argumenten. Sonderzeichen aus Textverarbeitungen (typografische Anführungszeichen, lange Striche) sind nicht erlaubt.

## Beispiel

```
t $ 2
```

[Alle Fehler](index.md)
