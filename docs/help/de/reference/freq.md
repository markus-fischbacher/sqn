<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# freq: Eingang

Grundfrequenz der Note in Hz, einschließlich Pitch-Bend.

- **Schreibweise:** `freq`
- **Gruppe:** Eingänge: Note
- **Rollen:** Osc, Pitch, Amp, Filter, Shaper, Gate
- **Einheit:** Hz
- **Wertebereich:** größer als 0

## Wozu

Damit baust du eigene Oszillatoren mit `integ(freq)` oder rechnest Frequenzverhältnisse. Im Legato-Modus gleitet sie in der Glide-Zeit zur neuen Tonhöhe. Sie enthält auch die Stufe des Note-Index-Slots; dieser Slot selbst kann `freq` nicht lesen (SQN-P035).

## Beispiel (in einem Osc-Slot)

```
sin1(integ(freq))
```

## Siehe auch

- [note](note.md)
- [mtof](mtof.md)
- [integ](integ.md)

[Alle Einträge](index.md)
