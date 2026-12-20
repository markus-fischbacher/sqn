<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-T004: Theme-Wert fehlerhaft

**Meldung:** Im Theme example.json ist der Wert colors.bg fehlerhaft. Es gilt der Wert von Neon Cyber oder die Grenze

## Was ist passiert

Der Wert fehlt, hat den falschen Typ, ist keine gültige Farbe ("#RRGGBB" oder "#RRGGBBAA") oder liegt außerhalb der erlaubten Grenzen.

## Wo

Das Theme wird trotzdem angeboten und trägt ein Warnzeichen. Nur dieser Wert wird ersetzt: Farben und Schalter nehmen den Wert von Neon Cyber, Zahlen außerhalb der Grenzen werden auf die Grenze gesetzt.

## Was tun

Korrigiere den genannten Wert. Die Grenzen stehen in der Theme-Spezifikation und in der Vorlage _vorlage.json.

## Beispiel

"bg": "red" statt einer Farbe wie "#0A0A14"

[Alle Fehler](index.md)
