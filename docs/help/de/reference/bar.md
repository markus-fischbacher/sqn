<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# bar: Eingang

Position im Takt in Beats, von 0 bis zur Taktlänge (Standard 4).

- **Schreibweise:** `bar`
- **Gruppe:** Eingänge: Zeit und Takt
- **Rollen:** alle Rollen
- **Einheit:** Beats
- **Wertebereich:** 0 bis zur Länge des Takts in Beats

## Wozu

Damit unterscheidest du die Zählzeiten eines Takts, zum Beispiel `select(bar < 1.0, 1.0, 0.5)` für einen betonten ersten Schlag. Das ist der musikalische Takt, nicht die Rechenrate.

## Beispiel (in einem Amp-Slot)

```
select(bar < 1.0, 1.0, 0.5)
```

## Siehe auch

- [beat](beat.md)
- [beat_frac](beat_frac.md)
- [select](select.md)

[Alle Einträge](index.md)
