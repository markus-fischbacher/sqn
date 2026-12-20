<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# vel: Eingang

Anschlagstärke der Note, von 0 bis 1.

- **Schreibweise:** `vel`
- **Gruppe:** Eingänge: Note
- **Rollen:** alle Rollen
- **Einheit:** ohne Einheit
- **Wertebereich:** 0 bis 1

## Wozu

Macht den Klang dynamisch: `vel * exp(-t * 5.0)` ist ein Ausklang, der mit der Anschlagstärke lauter wird.

## Beispiel (in einem Amp-Slot)

```
vel * exp(-t * 5.0)
```

## Siehe auch

- [note](note.md)
- [sqrt](sqrt.md)

[Alle Einträge](index.md)
