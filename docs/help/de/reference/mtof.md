<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# mtof: Funktion

Notennummer zu Frequenz in Hz (69 ist A4).

- **Schreibweise:** `mtof(n)`
- **Gruppe:** Musik
- **Rollen:** alle Rollen
- **Einheit:** n in Notennummer, Ergebnis in Hz
- **Wertebereich:** größer als 0

## Wozu

Mit `mtof(note + 12.0)` bekommst du die Frequenz eine Oktave höher. A4 ist eine Einstellung des Plugins (Standard 440 Hz), keine Eingabe der Formel.

## Beispiel (in einem Amp-Slot)

```
mtof(note) * 0.01
```

## Siehe auch

- [ftom](ftom.md)
- [note](note.md)
- [freq](freq.md)

[Alle Einträge](index.md)
