# Glossar

Die Wörter, die Dir in SQN und in dieser Hilfe begegnen, in einfachen Sätzen.

## Ton und Schwingung

| Begriff | Bedeutung | Mehr dazu |
|---|---|---|
| Frequenz, Hertz (Hz) | Wie oft pro Sekunde eine Schwingung von vorn beginnt; mehr Hertz heißt höherer Ton. | [Seite](../reference/freq.md) |
| Halbton | Der Abstand von einer Klaviertaste zur nächsten, schwarze Tasten mitgezählt. 12 Halbtöne sind eine Oktave: doppelte Frequenz. | – |
| Notennummer | Die Zahl einer Taste, 69 ist das A mit 440 Hz. Jede Zahl mehr ist ein Halbton höher. | [Seite](../reference/note.md) |
| Sinus | Die einfachste Schwingung, ein weicher Ton ohne Beiklang. Viele Formeln bauen darauf auf. | [Seite](../reference/sin.md) |
| Obertöne | Die höheren Töne, die in einem Klang mitschwingen. Viele Obertöne klingen hell oder scharf, wenige weich und dumpf. | [Seite](../reference/saw.md) |
| Phase, Umdrehung | Wo eine Schwingung gerade steht: 0 ist der Anfang, 1 ist eine volle Umdrehung und damit wieder der Anfang. | [Seite](../reference/ph.md) |
| Sample, Samplerate | Digitaler Ton ist eine lange Reihe einzelner Zahlen, jede heißt Sample. Die Samplerate sagt, wie viele davon eine Sekunde hat, zum Beispiel 48 000. | [Seite](../reference/sr.md) |
| dB, dBFS | Maß für den Pegel, also wie groß das Signal ist. 0 dBFS ist die größte Zahl, die ein digitaler Ausgang fassen kann; etwa −6 dB ist der halbe Ausschlag. | [Seite](../reference/db.md) |
| Aliasing | Falsche Töne, die entstehen, wenn ein Klang höhere Obertöne hat, als die Samplerate darstellen kann. | [Seite](signalfluss.md) |
| Überabtastung, ADAA | Zwei Mittel gegen Aliasing: intern mit mehr Samples rechnen und harte Knicke glätten. | [Seite](signalfluss.md) |

## Formeln und Slots

| Begriff | Bedeutung | Mehr dazu |
|---|---|---|
| Formel | Eine Rechnung, die für jeden Moment eine Zahl liefert. Daraus entsteht der Klang oder seine Form. | [Seite](formeln-aendern.md) |
| Slot | Einer von 8 Plätzen für eine Formel. Die Slots rechnen von 1 nach 8. | [Seite](signalfluss.md) |
| Rolle | Die Aufgabe eines Slots. Sie legt fest, was die Zahl seiner Formel bedeutet: Osc, Pitch, Amp, Filter, Shaper, Gate oder Note-Index. | [Seite](../reference/roles.md) |
| Osc (Oszillator) | Die Rolle, die den Klang selbst erzeugt, also die Schwingung. | [Seite](../reference/roles.md) |
| Shaper (Verzerrer) | Die Rolle, die ein Signal verformt. Meist kommen dabei Obertöne dazu. | [Seite](../reference/x.md) |
| Gate | Die Rolle, die den Klang auf und zu schaltet, zum Beispiel für Rhythmen. | [Seite](../reference/gate.md) |
| Note-Index, Skala, Grundton | Die Rolle Note-Index wählt Stufen einer Skala (Tonleiter) ab einem Grundton. So bleiben errechnete Melodien in der Tonart. | [Seite](../reference/roles.md) |
| Funktion | Eine fertige Rechnung mit Namen, zum Beispiel `sin` oder `clamp`. In Klammern steht, womit sie rechnet. | [Seite](../reference/index.md) |
| Eingang | Ein Name mit einem Wert, den SQN liefert, zum Beispiel `t` (Sekunden seit dem Anschlag) oder `vel` (wie hart Du spielst). | [Seite](../reference/index.md) |
| Konstante | Eine Zahl, die Du in eine Formel tippst. Sie bleibt eine Zahl und wird nicht von selbst zum Regler. Mit Rechtsklick auf die Zahl machst Du einen daraus. | [Seite](../reference/k.md) |
| Verkettung | Ein Slot liest, was ein Slot mit kleinerer Nummer liefert, als `s1` bis `s8`. | [Seite](../reference/s.md) |
| Rechenrate schnell, langsam | Wie oft ein Slot rechnet. Schnell heißt jedes Sample (für den Klang), langsam etwa 1500-mal pro Sekunde (für Verläufe). | [Seite](signalfluss.md) |
| Fehlerkennung | Die Nummer einer Meldung, zum Beispiel `SQN-P001`. Zu jeder gibt es eine Hilfeseite. | [Seite](../errors/index.md) |

## Spielen

| Begriff | Bedeutung | Mehr dazu |
|---|---|---|
| Stimme, Polyphonie | Eine klingende Note mit eigener Uhr. Wie viele gleichzeitig klingen dürfen, heißt Polyphonie. | [Seite](signalfluss.md) |
| Poly, Mono, Legato | Die Stimmen-Modi: Poly gibt jeder Taste eine Stimme, Mono hat nur eine, Legato ist Mono ohne neuen Anschlag bei gebundenen Noten. | [Seite](signalfluss.md) |
| Gleiten | Die Tonhöhe rutscht in einer eingestellten Zeit zur nächsten Note, statt zu springen. | [Seite](signalfluss.md) |
| Anschlagstärke | Wie hart Du eine Taste anschlägst, von 0 bis 1. | [Seite](../reference/vel.md) |
| Pitch-Rad, Mod-Rad | Zwei Räder am Keyboard: eines verbiegt die Tonhöhe, das andere liefert Formeln einen Wert von 0 bis 1. | [Seite](../reference/modwheel.md) |
| Halten (Haltepedal) | Losgelassene Töne klingen weiter, als wäre die Taste noch gedrückt, bis das Pedal hochgeht. | [Seite](signalfluss.md) |
| MIDI, MIDI-Learn | MIDI ist die Sprache, in der Keyboards und DAWs Noten und Reglerbewegungen senden. MIDI-Learn (nur App) verbindet einen Controller mit einem Regler. | [Seite](bedienung.md) |
| Beat, Takt, BPM | Ein Beat ist ein Schlag (eine Viertelnote), ein Takt fasst mehrere zusammen, BPM sind Beats pro Minute. | [Seite](../reference/beat.md) |

## Klang formen

| Begriff | Bedeutung | Mehr dazu |
|---|---|---|
| Hüllkurve, Ausklang | Wie ein Wert über die Zeit verläuft, vor allem die Lautstärke. Der Ausklang ist der Teil nach dem Loslassen. | [Seite](../reference/t_off.md) |
| Filter, Cutoff, Resonanz | Ein Filter nimmt einen Teil der Höhen oder Tiefen weg. Der Cutoff sagt, ab welcher Tonhöhe, die Resonanz betont die Stelle dort. | [Seite](signalfluss.md) |
| Tiefpass, Hochpass, Bandpass | Die drei Filtertypen: Der Tiefpass lässt die Tiefen durch, der Hochpass die Höhen, der Bandpass einen Bereich dazwischen. | [Seite](signalfluss.md) |
| Unison, Verstimmung, Breite | Unison spielt jede Note mehrfach. Die Verstimmung legt die Kopien leicht daneben, die Breite verteilt sie auf links und rechts. | [Seite](signalfluss.md) |
| Regler | Einer der 64 Griffe `k1` bis `k64`, den eine Formel liest und den Deine DAW automatisieren kann. | [Seite](../reference/k.md) |
| Macro | Einer der 8 großen Griffe `M1` bis `M8`, der mehrere Dinge im Klang zugleich bewegen kann. | [Seite](macros.md) |
| Morph, XY-Pad | Morph blendet stufenlos zwischen zwei Slots. Das XY-Pad ist eine Fläche, auf der ein Punkt vier Ziele mischt. | [Seite](morph-xy.md) |
| Effekte: Chorus, Delay, Hall | Sie wirken auf alle Noten zusammen: Chorus macht breiter, Delay ist ein Echo, Hall klingt nach Raum. | [Seite](signalfluss.md) |
| Dry/Wet | Wie viel vom Effekt zu hören ist: 0 ist nur der Originalton, 1 nur der Effekt. | [Seite](signalfluss.md) |
| Master | Die Lautstärke ganz am Ende. | [Seite](signalfluss.md) |
| Limiter | Ein Schutz am Ausgang, der zu laute Spitzen weich begrenzt. Er ist an, Du kannst ihn ausschalten. | [Seite](signalfluss.md) |
| Latenz | Die Verzögerung, die ein Plugin der DAW meldet. SQN fügt keine hinzu. | [Seite](signalfluss.md) |

## Klänge bauen und behalten

| Begriff | Bedeutung | Mehr dazu |
|---|---|---|
| Patch | Der ganze Klang mit allen Formeln und Einstellungen. | [Seite](presets.md) |
| Preset, Favorit, Tags | Ein gespeicherter Klang zum Spielen. Favoriten merkst Du Dir mit dem Herz, Tags sind Schlagwörter zum Filtern. | [Seite](presets.md) |
| Baustein, Ganzer Klang, Bibliothek | Die Bibliothek sammelt Bausteine (fertige Formeln für einen Slot) und ganze Klänge (ein kompletter Patch). | [Seite](../blocks/index.md) |
| Würfel, Mutieren, Seed | Der Würfel baut Klänge nach Regeln, Mutieren ändert den vorhandenen ein Stück. Der Seed ist die Nummer eines Wurfs. | [Seite](wuerfel.md) |
| Canvas, Knoten, Kabel | Das Canvas zeigt die Slots als Bild: Jeder Kasten ist ein Knoten, die Linien dazwischen sind Kabel. | [Seite](bedienung.md) |
| DAW, Plugin, App | Eine DAW ist ein Musikprogramm wie Ableton Live oder Logic Pro. SQN läuft darin als Plugin oder allein als App. | [Seite](daw.md) |
| Automation | Die DAW zeichnet auf, wie Du einen Regler bewegst, und spielt die Bewegung später wieder ab. | [Seite](daw.md) |

[Erste Schritte](erste-schritte.md)
