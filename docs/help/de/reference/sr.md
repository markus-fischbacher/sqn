<!-- GENERATED from core/reference/functions.json by core/tools/gen_reference.py. Do not edit by hand. -->
# sr: Eingang

Samplerate des Slots nach dem Oversampling, in Hz.

- **Schreibweise:** `sr`
- **Gruppe:** Eingänge: Signale
- **Rollen:** alle Rollen
- **Einheit:** Hz
- **Wertebereich:** größer als 0

## Wozu

Für Formeln, die von der Samplerate abhängen, etwa um eine Grenzfrequenz in Bruchteilen der Nyquist-Frequenz anzugeben. Meist brauchst Du sie nicht.

## Beispiel (in einem Osc-Slot)

```
sin1(ph) * min(1.0, 20000.0 / sr)
```

## Siehe auch

- [freq](freq.md)

[Alle Einträge](index.md)
