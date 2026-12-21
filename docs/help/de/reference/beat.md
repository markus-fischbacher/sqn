<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# beat: Eingang

Position im Song in Beats. Bei gestopptem Transport zählt ein interner Zähler.

- **Schreibweise:** `beat`
- **Gruppe:** Eingänge: Zeit und Takt
- **Rollen:** alle Rollen
- **Einheit:** Beats (Viertelnoten)
- **Wertebereich:** 0 und größer

## Wozu

Damit bindest du einen Klang an das Tempo der DAW, zum Beispiel `mod(beat, 1.0)` für einen Puls pro Beat. Der interne Zähler läuft im letzten bekannten Tempo (ohne bekanntes Tempo 120 BPM). In der Standalone-App gibt es keinen Host: Dort hält „Stopp“ den Zähler an, bis „Start“ gedrückt wird.

## Beispiel (in einem Amp-Slot)

```
1.0 - mod(beat, 1.0)
```

## Siehe auch

- [beat_frac](beat_frac.md)
- [bar](bar.md)
- [mod](mod.md)

[Alle Einträge](index.md)
