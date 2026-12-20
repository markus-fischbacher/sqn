# Messwerte Phase 1 (Paket 10, erster Teil)

Stand: 2026-12-20, Apple clang 21, arm64, Release. Alle Zahlen kommen aus `sqn_render` und `sqn_measure_tests`.
Die Aliasing-Grenze (Vorschlag 60 dB) ist **noch nicht entschieden**. Du entscheidest nach dem Hörtest, der Test schützt bis dahin nur vor Verschlechterung.

## Neu erzeugen

```sh
cmake -S core -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
build/sqn_measure_tests                 # alle Messungen mit Zahlen im Klartext (ctest: sqn_measure_tests)
build/sqn_render --patch kick --out kick.wav   # eine Datei rendern, Bericht auf dem Bildschirm
cmake --build build --target approve_renders   # Referenzberichte bewusst neu freigeben (schreibt core/tests/renders/*.json)
```

`sqn_render --help` zeigt alle Optionen (Notenskript, Samplerate, Blockgröße oder zufällige Blöcke, Ausgabe-WAV, Bericht).
Referenzdateien: die Hashes und Berichte liegen in `core/tests/renders/` (je Patch eine `.json`, 1 KB). Die WAV-Dateien liegen **nicht** im Repository
(3 × 768 KB = 2,3 MB, über der Grenze von etwa 1 MB). Sie lassen sich mit `sqn_render --out` jederzeit exakt neu erzeugen, der Hash beweist, dass sie gleich sind.
Der Test `sqn_measure_tests` rendert neu und vergleicht Hash (exakt) und Pegelzahlen (0,02 dB) mit den gespeicherten Berichten. Ändert sich der Klang absichtlich:
`approve_renders` ausführen, die geänderten `.json` im PR zeigen und begründen.

## Referenz-Patches (Skript „ref“: 2 s bei 48 kHz, zwei Noten, wie die Hashes des Benchmarks)

| Patch | Spitze | True Peak (4×) | Lautheit (BS.1770-4) | Gleichanteil (Mittelwert) | Hash |
| --- | --- | --- | --- | --- | --- |
| kick | −6,30 dBFS | −6,30 dBFS | −16,2 LUFS | −3,6e-9 | `9e7f9d79ff714aef` |
| bass | −4,71 dBFS | −4,71 dBFS | −15,7 LUFS | 1,5e-6 | `75e6e0111cd59feb` |
| pad | −7,76 dBFS | −7,76 dBFS | −19,6 LUFS | 5,2e-6 (links), −7e-7 (rechts) | `27947519231769cb` |

Die Hashes sind die bekannten Werte (unverändert). Stresstest: zwölf Noten mit voller Anschlagstärke, Master +12 dB: Spitze bei allen drei Patches −1,002 dBFS (Ceiling −1 dBFS hält), keine NaN, keine Unendlich.
Die Lautheit ist unter der Hörprobe noch nicht bewertet (Pegelziele sind deine Entscheidung 1 im Phasenplan).

## Aliasing (Sinus-Sweep, Shaper `tanh(27·x)/tanh(27)`, ADAA an, 48 kHz)

Abstand des stärksten Alias zur Grundwelle bis 20 kHz, in dB (kleiner ist besser). Der Sweep geht in Drittel-Oktav-Schritten von 315 Hz bis 12,7 kHz.
Frequenzen, die in 48 kHz aufgehen (1, 2, 4, 8, 16 kHz), fehlen absichtlich: dort fallen die Aliase auf Obertöne, und die Messung zeigt nur ihren eigenen Boden (−94 dB).

| f0 | 4× | 8× |
| --- | --- | --- |
| 2,5 kHz | −73,7 | −79,2 |
| 3,2 kHz | −67,0 | −75,4 |
| 5,0 kHz | **−57,9** | −82,8 |
| 6,3 kHz | **−56,3** | −70,3 |
| 10,1 kHz | **−48,1** | −67,9 |
| 12,7 kHz | −60,6 | −60,8 |
| **schlechtester Wert im Sweep** | **−48,1** | **−60,8** |

- Das 60-dB-Ziel verfehlt 4× bei 5, 6,3 und 10 kHz (Grundton im Bereich der Höhen mit k = 27). 8× hält 60 dB im ganzen Sweep, aber nur knapp bei 12,7 kHz (−60,8).
- Die frühere Zahl „4× bei 5 kHz: −57“ stimmt. Neu ist, dass 4× bei 10 kHz mit −48 dB deutlich schlechter liegt. Das sind sehr hohe Grundtöne (Obertöne von Bässen oder Kicks liegen dort selten mit voller Verzerrung).
- Test: jede Zeile darf höchstens 1 dB schlechter werden als der hier eingetragene Wert (Regression). 60 dB wird nur ausgegeben, nicht geprüft.

## Grenzwerte der Messtests und warum

| Prüfung | Grenzwert | Begründung |
| --- | --- | --- |
| NaN / Unendlich | 0 | Regel aus CLAUDE.md |
| Spitze | ≤ 0,891 (−1 dBFS) | harte Zusage des Limiters (Clamp nach dem tanh), gilt auch im Stresstest |
| Gleichanteil | Mittelwert < 1e-4 (−80 dBFS) | unhörbar, unter dem Rauschen von 16 Bit (−96 dBFS); gemessen liegen alle Patches 20× darunter |
| Knackser | Schritt (zweite Differenz) ≤ 1,5 × was die Noten allein tun, mindestens −54 dBFS | Die zweite Differenz ist ein Hochpass ohne Filterzustand. Ein Schritt der Höhe s ergibt s, ein Sinus unter 1 kHz höchstens 0,017. Maßstab ist derselbe Zeitabschnitt mit den Noten einzeln (ohne das Ereignis), damit Einschwingen und Tonhöhen-Absenkung der Kick nicht als Knackser zählen. Der Detektor wird mit einem künstlichen Schritt von 0,02 geprüft |
| Sampleraten 44,1 / 96 kHz | Lautheit ±0,5 dB, Spektralschwerpunkt ±5 % | gemessen: 0,00 bis −0,02 dB und unter 0,1 % |
| Echtzeit = Offline | bit-gleich (Hash) | Blockgrößen 1, 2, 3, 7, 32, 64, 100, 127, 129, 256, 500, 1000, 1024, 2048, 4096 und vier zufällige Aufteilungen (bis 300, einmal bis 4096) gegen Blöcke von 128, mit Noten mitten im Block |

Lautheit nach ITU-R BS.1770-4: K-Gewichtung (Anhang 1: Hochregal-Vorfilter und RLB-Hochpass 38 Hz, Koeffizienten für jede Samplerate aus den Filterformeln),
Blöcke von 400 ms mit 75 % Überlappung, absolutes Tor −70 LUFS, relatives Tor 10 LU, Kanalgewichte 1 (links, rechts). Geprüft mit dem Test aus EBU Tech 3341:
Stereo-Sinus 997 Hz, −23 dBFS Spitze gibt −23,000 LUFS (bei 44,1, 48 und 96 kHz). True Peak: vierfach überabgetastet (48-Tap-Sinc mit Blackman-Fenster, nicht der Filter der Norm);
auf einem Sinus bei Fs/4 mit 45° Phase zeigt er +0,09 dB zu viel (Tech 3341 erlaubt +0,2 / −0,4 dB). Bei den Referenz-Patches liegt er höchstens 0,002 dB über der Sample-Spitze.

## Befund: Knackser bei Unison mit Stereobreite (Engine)

Der Test hat einen echten Fehler gefunden. Wird ein Unison-Patch mit Breite > 0 überspielt (Stimme wird gestohlen oder im Mono-Modus neu angeschlagen), endet die 2-ms-Ausblendung,
bevor die Weiche bei 120 Hz (Linkwitz-Riley) ihren Nachlauf abgegeben hat. Die Stimme wird dann abgeschnitten: Schritt von etwa 0,022 (−33 dBFS) beim Pad, zehnmal größer als erlaubt.
Ursache in `core/src/engine.cpp`: die Ausblendung wirkt vor der Weiche, `freeVoice` beendet die Stimme zugleich mit dem Ende der Ausblendung.
Vorschlag: die Stimme noch etwa 4 ms (Nachlauf der Weiche) mit Eingang 0 weiterlaufen lassen, oder die Ausblendung hinter die Weiche legen. Das ist eine Änderung an der Engine (Zustand mit Hashes), darum nicht in diesem PR.
Bis dahin gilt im Test für „pad, Stimmen-Diebstahl“ und „pad, Mono neu anschlagen“ nur: Schritt unter 0,03 (nicht schlechter als heute), die Ausgabe nennt „KNOWN ISSUE“. Alle anderen Fälle (Poly neu anschlagen, Legato, Note-Off, kick, bass) sind unter dem Grenzwert.

## RealtimeSanitizer

Lokal nicht verfügbar: Apple clang 21 kennt `-fsanitize=realtime` nicht (erst LLVM 20). Der Test `sqn_rtsan_tests` spielt Stimmen, Ereignisse, Einstellungs-Wechsel und einen Patch-Tausch in einem
Echtzeit-Bereich (`__rtsan_realtime_enter`); ohne RTSan rendert er nur und meldet „nothing checked“. Aktivieren: `cmake -S core -B build-rtsan -DSQN_RTSAN=ON` mit clang ≥ 20.
In der CI läuft ein neuer, nicht erforderlicher Job (`rtsan`, `continue-on-error`) mit clang-20 aus den Paketquellen des Runners. Ob dieser Job auf dem Runner läuft, zeigt erst der CI-Lauf.
