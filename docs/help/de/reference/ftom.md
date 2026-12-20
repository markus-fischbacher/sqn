<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# ftom: Funktion

Frequenz in Hz zu Notennummer (69 ist A4).

- **Schreibweise:** `ftom(f)`
- **Gruppe:** Musik
- **Rollen:** alle Rollen
- **Einheit:** f in Hz, Ergebnis in Notennummer
- **Wertebereich:** endliche Zahl

## Wozu

Die Umkehrung von `mtof`. Das Ergebnis hat Nachkommastellen, wenn die Frequenz zwischen zwei Halbtönen liegt.

## Beispiel (in einem Pitch-Slot)

```
ftom(freq) - note
```

## Siehe auch

- [mtof](mtof.md)
- [freq](freq.md)
- [log2](log2.md)

[Alle Einträge](index.md)
