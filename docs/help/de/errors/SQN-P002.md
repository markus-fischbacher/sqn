<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P002: Einzelnes = oder !

**Meldung:** Ein einzelnes '=' ist nicht erlaubt. Zum Vergleichen nimmst Du '==' oder '!='

## Was ist passiert

Ein einzelnes `=` oder `!` bedeutet in der Formelsprache nichts. Formeln haben keine Zuweisungen, und Verneinung gibt es als `!` nicht.

## Wo

Der Fehler liegt an dem markierten Zeichen.

## Was tun

Willst Du vergleichen, schreibe `==` (gleich) oder `!=` (ungleich). Willst Du etwas umkehren, nimm `select()` oder rechne `1 - x`.

## Beispiel

```
1 = 2
```

[Alle Fehler](index.md)
