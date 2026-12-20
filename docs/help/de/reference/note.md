<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# note: Eingang

Die gespielte Note als Notennummer (69 ist A4).

- **Schreibweise:** `note`
- **Gruppe:** Eingänge: Note
- **Rollen:** alle Rollen
- **Einheit:** Notennummer
- **Wertebereich:** 0 bis 127, mit Nachkommastellen möglich

## Wozu

Für Formeln, die von der Tonhöhe abhängen: höhere Töne kürzer, `exp(-t * note * 0.1)`. Im Legato-Modus wechselt `note` sofort auf die neue Taste, `freq` gleitet.

## Beispiel (in einem Amp-Slot)

```
exp(-t * note * 0.1)
```

## Siehe auch

- [freq](freq.md)
- [vel](vel.md)
- [mtof](mtof.md)

[Alle Einträge](index.md)
