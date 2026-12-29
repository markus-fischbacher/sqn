# Messwerte Phase 1 (Paket 10, erster Teil)

*Hinweis 29.12.2026: Messstand vom 20.12.2026; neuere Messungen zu Leistung und Stabilität stehen in [messwerte-phase5.md](messwerte-phase5.md).*

Stand: 2026-12-20, Apple clang 21, arm64, Release. Alle Zahlen kommen aus `sqn_render` und `sqn_measure_tests`.
Aliasing-Grenze: **entschieden am 20.12.2026: 4× reicht, kein 60-dB-Ziel** (Hörtest). Der Test schützt nur vor Verschlechterung. Bei der Hörmappe-Messung (anderer Melodie-Sweep) liegt der schlechteste Fall bei 4× −49,3 dB, 8× −64,7 dB.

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

## Hörmappe (Hörprobe ohne Live)

`cmake --build build/product --target hoermappe` schreibt `build/hoermappe/` (24-Bit-WAV bei 48 kHz und `index.html`, alles offline). Die Seite führt in etwa 15 Minuten durch Pegel (gleiche Spitze gegen gleiche Lautheit), Aliasing (1×, 4×, 8×), Filtervarianten von Bass und Pad (A/B/C), Arp-Varianten und den Knackser-Test beim Stimmenklau; die Entscheidungen werden im Browser gespeichert und lassen sich als Markdown kopieren. Jede Datei wird beim Erzeugen geprüft (Länge, keine NaN/Unendlich, Spitze unter dem Ceiling, nicht stumm). Quelle: `core/tools/sqn_hoermappe.cpp`, Seitenvorlage `core/tools/hoermappe.html.in`. Liegt ein Ordner `build/ui-shots/` mit PNGs, zeigt die Seite sie am Ende. Die Ausgabe ist Build-Ergebnis und nicht im Repository.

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

## Befund: Knackser bei Unison mit Stereobreite (behoben in Paket 4, Schritt c)

Der Test hatte einen echten Fehler gefunden: Wird ein Unison-Patch mit Breite > 0 überspielt (Stimme gestohlen oder im Mono-Modus neu angeschlagen), endete die 2-ms-Ausblendung, bevor die Weiche bei 120 Hz (Linkwitz-Riley) ihren Nachlauf abgegeben hatte, und die Stimme wurde abgeschnitten (Schritt etwa 0,022 = −33 dBFS beim Pad, Verhältnis 10,4).
**Behoben:** die Ausblendung wirkt jetzt hinter Weiche und Pan (auf den Ausgang der Stimme), und sie folgt einer Kosinus-Kurve (Anfang und Ende ohne Knick) statt einer Geraden. Die Ausnahme im Test ist entfernt.
Verhältnis Schritt zu Grenzwert, alle Werkspresets (Init, kick, bass, pad), alle Ereignisse, ohne Ausnahme geprüft (Grenzwert 1,0):

| Preset | Ereignis | vorher | nachher |
| --- | --- | --- | --- |
| Init | Stimmenklau / Mono neu anschlagen | 0,88 | **0,23** |
| pad | Stimmenklau / Mono neu anschlagen | **10,38** | **0,01** |
| alle anderen 20 Fälle | | unverändert (kick 0,00–0,64, bass 0,18–0,63, pad 0,05–0,59, Init 0,03–0,40) | gleich |

Der Init-Wert 0,88 kam vom Knick am Ende der geraden Ausblendung (Init hat ein sauberes Signal, darin sieht man den Knick). Die Hashes von kick, bass und pad ändern sich nicht (die Referenzskripte haben keinen Stimmenklau).

## RealtimeSanitizer

Lokal nicht verfügbar: Apple clang 21 kennt `-fsanitize=realtime` nicht (erst LLVM 20). Der Test `sqn_rtsan_tests` spielt Stimmen, Ereignisse, Einstellungs-Wechsel und einen Patch-Tausch in einem
Echtzeit-Bereich (`__rtsan_realtime_enter`); ohne RTSan rendert er nur und meldet „nothing checked“. Aktivieren: `cmake -S core -B build-rtsan -DSQN_RTSAN=ON` mit clang ≥ 20.
In der CI läuft ein neuer, nicht erforderlicher Job (`rtsan`, `continue-on-error`) mit clang-20 aus den Paketquellen des Runners. Ob dieser Job auf dem Runner läuft, zeigt erst der CI-Lauf.

## Factory-Presets (Paket 9): Pegel −18 LUFS (Hörtest 20.12.2026)

Die fünf Werks-Presets liegen als Dateien in `presets/factory/*.sqnpatch` (Init, Kick, Bass, Arp, Pad). Die Dateien sind die einzige Quelle: Die Oberfläche bettet sie beim Bauen ein (`builtinPresets()`), Init ist die Datei `init.sqnpatch`. Die Referenz-Patches in `presets/reference/` bleiben unverändert (Hash-Tests: kick `9e7f9d79ff714aef`, bass `75e6e0111cd59feb`, pad `27947519231769cb`).

**Messprotokoll** (`sqn_levels`, Ziel und Phrasen in `core/tools/level_target.h`): Jedes Preset spielt seine typische Phrase (120 BPM, 48 kHz, dieselben fünf Phrasen wie die Hörmappe; Init Arpeggio plus Akkord, Kick acht Schläge C2, Bass Linie, Arp Akkord C Es G, Pad Akkord), gemessen wird die Lautheit nach BS.1770 (integriert). **Ziel (Maxx, Hörtest 20.12.2026): −18 LUFS für alle fünf Presets**, ersetzt die vorläufigen Spitzenziele (−6 dBFS, Kick −3 dBFS; die frühere Messung mit einer einzelnen Note C3 entfällt als Ziel, die Spitze der Note steht nur noch zur Information in der Ausgabe). Nebenbedingung: Spitze der Phrase höchstens −1,5 dBFS, damit der Limiter (−1 dBFS) die Messung nicht verbiegt. Angepasst wird **nur die Einstellung `patch_gain_db` in der Datei** (−24 bis +24 dB, Standard 0, nicht automatisierbar, wirkt in der Engine zusammen mit dem Master vor dem Limiter), nie eine Formel und **nicht der Master**: Der Master bleibt der freie Lautstärkeregler des Nutzers (Standard −6,02 dB in allen Werks-Presets). Das Werkzeug wiederholt die Messung, bis die Lautheit auf etwa 0,02 dB stimmt.

| Preset | patch_gain_db vorher | Lautheit vorher | Änderung | patch_gain_db nachher | Lautheit nachher | Spitze der Phrase nachher | Spitze Einzelnote C3 (Info) |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Init | 6,27 | −6,2 LUFS | −12,58 dB | −6,31 | −18,0 LUFS | −9,08 dBFS | −14,92 dBFS |
| Kick | 8,38 | −9,3 LUFS | −9,09 dB | −0,71 | −18,0 LUFS | −9,10 dBFS | −9,08 dBFS |
| Bass | 4,47 | −13,7 LUFS | −4,34 dB | 0,13 | −18,0 LUFS | −9,59 dBFS | −10,12 dBFS |
| Arp | 6,58 | −16,2 LUFS | −1,97 dB | 4,61 | −18,0 LUFS | −1,76 dBFS | −7,96 dBFS |
| Pad | 5,02 | −7,4 LUFS | −10,97 dB | −5,95 | −18,0 LUFS | −7,36 dBFS | −16,96 dBFS |

- **Die Peaks bleiben alle unter dem Ceiling von −1 dBFS** (und unter der Messgrenze −1,5 dBFS). Der Arp ist der Engpass: Er ist dünn und spitz, bei −18 LUFS liegt seine Akkordspitze nur 0,26 dB unter der Messgrenze (−1,76 dBFS). Alle Phrasen bleiben unter dem Ceiling; bei Anschlagstärke 127 oder mehr Stimmen kann der Limiter eingreifen (das ist seine Aufgabe).
- **Vorher** waren die Werte nach der Spitze einer einzelnen Note C3 (−6 dBFS, Kick −3 dBFS) eingestellt. Akkorde addieren sich, darum lagen Init und Pad in der Phrase bis −6 LUFS laut; die Lautheit-Normierung nimmt sie um 11 bis 13 dB zurück. Das ist gewollt: Die Presets waren in der Hörmappe nach Lautheit deutlich besser zusammen.
- **Neu normalisieren (ein Befehl):** `cmake --build build --target normalize_presets` schreibt die Zuschläge als `patch_gain_db` in die Dateien (und setzt den Master auf den Standard). Anderes Ziel: `build/product/core/sqn_levels --dir presets/factory --lufs -20 --apply` (ohne `--apply` nur messen). Danach `cmake --build build --target approve_renders` (neue Referenz-Wiedergaben) und die Datei-Änderungen im PR zeigen. Der ctest `sqn_factory_levels` schlägt an, wenn ein Preset mehr als 0,25 dB neben dem Ziel liegt.
- Referenz-Wiedergaben der Presets: `core/tests/renders/factory-<name>.json` (Skript „ref“, Master-Gain der Datei).

### Arp (Gestaltung)

Der Arp nutzt die Rolle Note-Index (seit Paket 4, Schritt c, SPEC 1.0.7): **Gate** = Euklid-Rhythmus 7 auf 16 Schritte (`hit(i) = floor((i+1)·7/16) − floor(i·7/16)`, Schritt `i` = 16tel aus `beat`), **Note-Index** = Stufen einer Skala hoch und runter (0, 2, 4, 6, 7, 6, 4, 2) in **natürlich Moll, Grundton C** (`scale` = 2, `scale_root` = 0; für C-Moll-Noten sind das dieselben Töne wie vorher: 0, 3, 7, 10, 12, 10, 7, 3 Halbtöne, bei anderen Noten bleibt das Muster in der Tonart), **Amp** = kurze Hüllkurve pro Schritt (kein Knackser an den Schrittgrenzen), **Filter** = Zupf-Hüllkurve pro Schritt. Alles hängt an `beat`, nicht am Notenstart: Mit gehaltenem Akkord spielt jede Stimme dasselbe Muster. Der Pitch-Slot entfällt. Neu gemessen: Hash `a42e2d18da73460b` (vorher `48d9caac0f140f77`), Klicktest (alle sechs Ereignisse) Verhältnis höchstens 0,63.

### Preset-Checkliste (automatisch, `sqn_measure_tests`)

Je Preset: Testnote unter dem Ceiling und ohne Gleichanteil; mono-kompatibel unter 150 Hz (vierte Ordnung Tiefpass, Akkord C1 G1 C2 E2, Mono-Summe höchstens 1 dB unter der mittleren Kanalleistung); Retrigger, Stimmen-Diebstahl und Note-Off ohne Knackser (Detektor wie oben); Tonumfang C-1 bis C8 bei Anschlagstärke 1 und 127 endlich und unter dem Ceiling; 44,1 und 96 kHz gleich (±0,5 dB, ±5 % Spektralschwerpunkt). Ergebnis (Stand 2026-12-20, nach den Korrekturen aus Paket 4 Schritt c): alle bestanden, ohne Ausnahme; die Spalten „Retrigger“ bis „Tonumfang“ sind nach der Lautheit-Normierung vom 20.12.2026 neu gemessen. Die Diebstahl-Spalte zeigt die neuen Werte, die beiden früheren Befunde (Pad 17,55, Init 1,38) sind behoben.

| Preset | Mono < 150 Hz (Summe / Korrelation) | Retrigger | Diebstahl | Note-Off | Tonumfang, schlechteste Spitze | 44,1 / 96 kHz |
| --- | --- | --- | --- | --- | --- | --- |
| Init | 0,00 dB / 1,000 | 0,09 | 0,13 | 0,02 | −14,66 | +0,00 / −0,02 dB |
| Kick | 0,00 dB / 1,000 | 0,59 | 0,64 | 0,01 | −6,74 | +0,00 / −0,02 dB |
| Bass | 0,00 dB / 1,000 | 0,27 | 0,30 | 0,18 | −8,84 | +0,00 / −0,02 dB |
| Arp | 0,00 dB / 1,000 | 0,07 | 0,36 | 0,59 | −7,84 | +0,00 / −0,02 dB |
| Pad | −0,02 dB / 0,989 | 0,02 | 0,01 | 0,02 | −25,89 | +0,00 / −0,02 dB |

(Knackser-Zahlen: Verhältnis Schritt zu Erlaubtem, höchstens 1,0 ist bestanden.)

- **Diebstahl (Pad, Init):** früher 17,55 und 1,38, behoben durch die Ausblendung hinter Weiche und Pan mit Kosinus-Kurve (Abschnitt „Befund: Knackser bei Unison“ oben).

### Maxx hört: entschieden am 20.12.2026

Bass A, Pad A, Arp A (aktuelle Werte bleiben), Knackser beim Stimmenklau ok, Pegel −18 LUFS, Aliasing 4× reicht. Siehe `docs/PLAN-phase1.md`, Entscheidungen 18 bis 21.
