<!-- GENERATED from core/errors/errors*.json by core/tools/gen_errors.py. Do not edit by hand. -->
# SQN-P040: Amp fällt nach dem Loslassen nicht ab

**Meldung:** Amp fällt nach dem Loslassen nicht ab: Noten klingen bis zu 30 s weiter. Tipp: mit gate oder t_off multiplizieren.

## Was ist passiert

Die Amp-Formel liest nichts, das sich nach dem Loslassen einer Taste ändert (weder `gate` noch `t_off` noch die Zeit `t`). Eine Stimme endet erst, wenn Amp unter 0.00001 fällt, spätestens 30 s nach dem Loslassen. Bei einem Amp wie `1` klingt darum jede losgelassene Note bis dahin weiter, und die Noten stapeln sich. Das ist eine Warnung, kein Fehler: Der Patch läuft, und der Tipp unten behebt es.

## Wo

Die Meldung steht in der Statuszeile. Der Patch läuft unverändert weiter. Mit der Schaltfläche „Panik“ in der Kopfzeile verstummt alles sofort.

## Was tun

Multipliziere Amp mit `gate` (hartes Ende beim Loslassen) oder baue eine Ausklingzeit ein, zum Beispiel `gate + (1 - gate) * exp(-t_off * 8)`.

## Beispiel

Amp-Slot mit der Formel `1`

[Alle Fehler](index.md)
