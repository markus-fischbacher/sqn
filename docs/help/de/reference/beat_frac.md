<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# beat_frac: Eingang

Nachkommaanteil von beat: wo du innerhalb des aktuellen Beats bist.

- **Schreibweise:** `beat_frac`
- **Gruppe:** Eingänge: Zeit und Takt
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Läuft pro Beat einmal von 0 bis 1. Praktisch für einen Ausklang pro Beat: `1.0 - beat_frac`.

## Beispiel (in einem Amp-Slot)

```
1.0 - beat_frac
```

## Siehe auch

- [beat](beat.md)
- [bar](bar.md)

[Alle Einträge](index.md)
