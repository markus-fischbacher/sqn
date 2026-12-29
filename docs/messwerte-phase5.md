# Messwerte Phase 5: Leistung und Stabilität vor der ersten Beta

Stand: 27.12.2026, Zweig `feat/stability` (auf `mcp/ui` bei `4b4f11c`). Alle Zahlen wurden an diesem Tag gemessen.

## Bedingungen

| | |
| --- | --- |
| Rechner | MacBook Pro, Apple M3 Pro (`Mac15,7`), 6 schnelle und 6 sparsame Kerne, 36 GB, macOS 27.3 |
| Bau | Release, AppleClang 21, `SQN_DEV_TOOLS=ON` |
| Last | Der Rechner war **nicht** leer: Ableton Live (etwa 40 % eines Kerns), Spotlight-Indizierung (etwa 40 %), Audio-Dienst, die laufende SQN-App. Load average 1,7 bis 2,3. Eigene Läufe liefen während der Zeitmessung keine |
| Zeitmessung | Wanduhr je Block, bester von 3 Läufen, je 4 s Ton ab dem Anschlag, gehaltene Töne |
| Werkzeug | `sqn_bench --files` (neu, misst ganze Klänge mit Effekten, Unison, Stimmenlimit) |

Alle Prozentwerte sind **Anteil der Blocklänge**: 100 % heißt, ein Kern ist für diesen Block voll belegt. Das Budget aus `PLAN-phase1.md` ist 25 % eines M3-Pro-Kerns bei 32 Stimmen, 48 kHz, 128 Samples (Mittelwert).

## 1. Rechenzeit

139 Klänge: 35 Werks-Presets, 24 Vorlagen und Bibliotheksklänge, 80 von 585 eigenen Presets (70 über die Kategorien gestreut, dazu die 10 nach Kostenmodell teuersten). Die eigenen heißen hier nur `u…`.

### 48 kHz, 128 Samples (Median / schlechtester Klang)

| Stimmen gehalten | Mittel | 99. Perzentil | Maximum |
| --- | --- | --- | --- |
| 1 | 0,5 / 1,0 | 0,6 / 1,2 | 1,1 / 2,2 |
| 4 | 0,9 / 3,3 | 1,0 / 3,5 | 2,1 / 5,4 |
| 8 | 1,4 / 6,2 | 1,5 / 6,8 | 2,7 / 8,0 |
| 16 | 2,6 / 12,3 | 3,0 / 13,8 | 4,4 / 15,3 |
| 32 (oder Stimmenlimit) | 4,7 / **15,4** | 5,1 / 17,1 | 6,5 / **20,0** |

Kein Block über 100 %, kein Klang über dem Budget. Keine NaN, keine Spitze über dem Ceiling.

### Die zehn teuersten bei höheren Raten und kleineren Blöcken (32 Stimmen oder Limit)

| Lauf | Mittel (schlechtester) | Maximum (schlechtester) | Stimmenlimit |
| --- | --- | --- | --- |
| 96 kHz, 128 | 15,4 | 21,1 | 8 bis 20 |
| 192 kHz, 128 | 14,8 | 25,1 | 4 bis 10 |
| 48 kHz, 64 | 16,2 | 20,7 | 16 bis 32 |
| 48 kHz, 32 | 17,4 | 28,3 | 16 bis 32 |

### Kostenmodell: nie zu großzügig, oft zu streng

- Gemessen geteilt durch vorhergesagt (48 kHz, Vorhersage über 3 %, 287 Fälle): Median **0,44**, Spanne 0,16 bis 0,71. Kein Fall wurde unterschätzt.
- `sqn_bench --cost-check` (vorhandenes Werkzeug, ohne Effekte): Schätzung 1,4- bis 4,5-mal so hoch wie die Messung. Kein zugelassener Patch kommt an seiner Stimmengrenze über 18 %.
- Stimmenlimit bei Polyphonie 32: 178 der 585 eigenen Presets werden gekappt, 10 auf unter 16. Kleinste Grenze bei 48 kHz: 12 (eigene), 18 (mitgelieferte). Bei 192 kHz bis hinunter auf 4 Stimmen, die dann nur etwa 13 % brauchen.
- **Folge:** Die Grenze schützt, nimmt aber etwa doppelt so früh Stimmen weg wie nötig, bei teuren Klängen und hohen Raten am deutlichsten. Vorschlag: nach der Beta die Gewichte oder den Effektanteil nachkalibrieren. Nicht geändert.

## 1a. Nachtrag 28.12.2026: Stimmengrenze gelockert (E12)

### Was falsch bepreist war

Das Kostenmodell wurde am 19./20.12. geeicht. Am 24.12. wurden die Rechenschleifen beschleunigt (SIMD), die Gewichte blieben. Die verzweigungsfreien Funktionen (`sin`, `cos`, `tanh`, `exp`, `log`, `sin1`, `floor`, `mod` und Verwandte) waren dadurch 3- bis 5-mal so teuer bepreist, wie sie sind. **Geändert:** Nur ihre Gewichte für Audio-Rate, auf etwa 0,6 des alten Werts (`core/src/cost.cpp`). Jedes bleibt mindestens doppelt so hoch wie gemessen. Budget, `pow`, `tan`, ADAA, Zustands-, Rausch- und Wellenoperatoren, Control-Gewichte und Aufschläge sind unverändert.

**Warum nicht das Budget erhöht:** Manche Patches liegen schon heute am Budget (siehe unten). Ein höheres Budget hätte genau diese weiter belastet.

### Gemessen

Apple M3 Pro, Release, 32 Stimmen Polyphonie, 48 kHz, Block 128, wenn nicht anders genannt; Last in Prozent eines Kerns an der Stimmengrenze, bester von 3 Läufen. Der Rechner war **nicht** leer (andere Bauläufe, Load average 3,5 bis 10). Einzelne Werte schwanken dadurch um etwa ±10 %, einmal um 40 % (ein Fall zeigte 28 %, in drei Wiederholungen mit je 5 Läufen 20 bis 21 %).

| | Beta (`v0.3.0-beta.1`) | jetzt |
| --- | --- | --- |
| 77 Klänge im Repository: an der Grenze gekappt | 12 | 8 |
| 561 eigene Presets: gekappt / unter 16 Stimmen / kleinste Grenze | 178 / 9 / 13 | 112 / 1 / 15 |
| Klänge mit weniger Stimmen als vorher | | 0 |
| `triple-lift`: Stimmen (Last) | 29 (17,4 %) | 31 (18,3 %) |
| `wide-dawn` | 29 (16,2 %) | 30 (18,1 %) |
| `bandlimited-saw` | 18 (7,4 %) | 27 (10,1 %) |
| `shepard-riser` | 19 (5,7 %) | 27 (6,7 %) |
| `cellar-weather` | 18 (11,2 %) | 19 (10,9 %) |
| Höchste Last eines Klangs, der Stimmen gewonnen hat (mitgeliefert / eigene, Stichprobe 58) | | 18,3 / 17,3 % |
| `sqn_bench --cost-check`: kleinstes Verhältnis Schätzung zu Messung / höchste Last | 1,37 / 18,1 % | 1,30 / 18,8 % |

**Gezielt gebaute Patches** (113 Stück, je eine Funktion möglichst oft, dazu reine Überabtast-Ketten):

| Lauf | höchste Last, unverändert bepreist (schon in der Beta zugelassen) | höchste Last, mit mehr Stimmen als in der Beta |
| --- | --- | --- |
| 48 kHz, 128 | 25,2 % (`tan`), 24,4 % (`pow`) | etwa 20 % (`clamp` in 4-fach, fast unverändert: 26 → 27 Stimmen) |
| 48 kHz, 32 | 22,8 % | 21,1 % |
| 48 kHz, 16 | 23,3 % | 21,7 % |
| 96 kHz, 128 | 21,9 % | 20,0 % |
| 192 kHz, 128 | 21,9 % | 17,9 % |

**Nachmessung der entscheidenden Fälle** (7 Läufe je 3 s, Load average etwa 8), Beta → jetzt: `tan` 23,4 → 23,4 %, `pow` 22,2 → 22,4 %, `heavy` 18,9 → 18,9 %, `clamp` in 4-fach 20,5 → 21,3 %, `triple-lift` 15,5 → 16,5 %, `wide-dawn` 14,1 → 15,6 %. Die Unterschiede zwischen Beta und jetzt folgen den Stimmenzahlen.

### Korrektur zu Abschnitt 1

„Kein zugelassener Patch kommt an seiner Stimmengrenze über 18 %“ und „Kein Fall wurde unterschätzt“ galten nur für die damals gemessenen Fälle. Patches, die fast nur aus `pow` oder `tan` bestehen, und `presets/test/heavy.sqnpatch` liegen **am Budget von 25 %** (Schätzung zu Messung 0,95 bis 1,0). Das war in der Beta schon so und ist unverändert. Ihre Gewichte anzuheben, würde bestehenden Klängen Stimmen wegnehmen.

### Reserve und Grenzen

- Der höchste Wert bleibt der der Beta: etwa 25 % eines M3-Pro-Kerns. Kein Patch kommt durch die Änderung darüber.
- **Apple M1 und macOS 11 wurden nicht gemessen.** Angenommen, ein M1-Kern ist etwa 1,3-mal langsamer: Dann braucht der schlechteste zugelassene Patch etwa 33 % eines Kerns, ein gekappter Klang mit mehr Stimmen etwa 27 %. Mehrere Instanzen addieren sich.
- Nicht gemessen: in Live oder Logic, sparsame Kerne, Akkubetrieb, Block 1.
- Ein Patch, den die Beta knapp mit `SQN-P033` abgelehnt hat, kann jetzt angenommen werden. Ein Projekt, das eine so abgelehnte Formel gespeichert hat, spielt sie dann, statt der Ersatzfassung.
- Nicht geändert, als nächster Schritt möglich: Die Schätzung zählt doppelt geschriebene Teilausdrücke doppelt, die Engine rechnet sie einmal.

## 2. Befunde

### A. Viele Anschläge im selben Block können einen Block sprengen

Alle Noten im selben Block, 48 kHz und 176,4 kHz, ein Lauf je Fall (Größenordnung, kein Perzentil):

| Klang | 16 Noten, 48 kHz, 64 | 32 Noten, 48 kHz, 64 | 16 Noten, 176,4 kHz, 64 |
| --- | --- | --- | --- |
| golden-mist | 48 bis 60 % | **130 %** | **129 %** |
| wide-dawn | 29 % | 80 % | **110 %** |
| pad | 21 % | 59 % | 81 % |
| triple-lift | 11 % | 29 % | 42 % |

Mit 300 Anschlägen und Loslassen in einem Block (künstlich, wie im Dauerlauf) sind es bis zum 37-Fachen der Blocklänge.

**Ursache:** Das Kostenmodell rechnet nur klingende Stimmen. (1) Jeder Anschlag kostet beim Start selbst Zeit, bei Unison mehrfach. (2) Verdrängte Stimmen rechnen 2 ms weiter, und ihre Zahl ist nur durch den Stimmen-Vorrat begrenzt: `kVoicePool` = 272 (Messgrenze 128 Stimmen), nicht 64. Nur Patches mit `delay` sind auf 64 begrenzt. Die Spec spricht von „32 klingende plus bis zu 32 ausblendende“.

**Umgesetzt (E10, 27.12.2026, Zweig `feat/voice-pool-tail`):** Der Vorrat im Produkt hat 64 Stimmen; ist er voll, wird die älteste ausblendende abgeschnitten. Die 272 kamen nicht von Unison oder den 2-ms-Blenden, sondern von der Messgrenze: `2 · 128 + 16`. Messwerkzeuge fordern den großen Vorrat weiter an (`kMaxVoicePool`).

**Nachmessung** mit `sqn_bench --burst N` (N Anschläge in **einem** 64-Sample-Block, Anschlagkosten mitgezählt, Polyphonie 32, Werks-Presets). Median aus 15 frischen Prozessen je Fall; Load average 4,9, nebenher Live und Testläufe anderer Arbeiten. Die Werte oben (bis 130 %) stammen aus einem Einzellauf mit anderer Methode und ließen sich so nicht nachstellen.

| Klang | 32 Noten, 48 kHz: vorher → nachher | 16 Noten, 48 kHz | 16 Noten, 176,4 kHz |
| --- | --- | --- | --- |
| golden-mist | 45 → 32 % | 22 → 22 % | 85 → 82 % |
| wide-dawn | 68 → 48 % | 34 → 34 % | 128 → **126 %** |
| pad | 38 → 25 % | 19 → 18 % | 69 → 66 % |
| triple-lift | 24 → 23 % | 13 → 13 % | 48 → 46 % |

- Die Grenze nimmt nur den Stau der verdrängten Stimmen weg. Die **Startkosten** je Anschlag bleiben: wide-dawn mit 16 Noten bei 176,4 kHz liegt weiter über 100 %.
- **Klang:** Alle 69 mitgelieferten Klänge (Presets, Bibliothek, Vorlagen), Akkordfolgen bis 36 Stimmen gleichzeitig, bei 44,1 / 48 / 96 kHz: bitgleich zu vorher. Der Schnitt greift erst, wenn innerhalb von 2 ms (10 ms beim Patch-Wechsel) mehr als 32 Stimmen verdrängt werden.
- **Knacken beim Schnitt** (künstlich: 3 × 32 Anschläge innerhalb von 2 ms, gegen den Vorrat von 272 verglichen): keine NaN. Weggeschnitten werden bis zu −11 dBFS (triple-lift, Schnitt 1 Sample nach Beginn der Blende), pad bis −30, golden-mist bis −22, wide-dawn bis −18 dBFS. Der Sprung am Schnitt-Sample blieb in allen 16 Fällen unter dem größten Sample-Schritt des gehaltenen Akkords davor (engster Fall triple-lift: −10,6 gegen −9,5 dBFS). Gehört wurde es nicht.

### B. Ende einer losgelassenen Stimme hängt von der Samplerate ab

Vorlage `euclid-perc`, eine Note, losgelassen nach 0,26 bis 0,27 s, erster Schlag bei 0,375 s: bei 48 kHz ist der Ausklang zu hören (etwa −33 dBFS), bei 96 kHz ist Stille.

**Ursache:** Eine losgelassene Stimme endet nach `kQuietSamples` = 32 stillen Samples (`core/src/engine.cpp`). Das ist eine feste Zahl von Samples, bei 96 kHz also die halbe Zeit. Klänge, deren Amp an jedem Schrittende kurz auf 0 geht, verlieren ihren Ausklang dann früher.

**Umgesetzt (E11, 27.12.2026):** Die Stille wird in Sekunden gemessen (`32/48000` s, gerundet auf Samples: 29 bei 44,1, 32 bei 48, 64 bei 96 kHz).

| `euclid-perc`, Note nach 0,265 s losgelassen | 44,1 | 48 | 88,2 | 96 | 192 kHz |
| --- | --- | --- | --- | --- | --- |
| vorher: Spitze nach 0,37 s | −33,0 | −32,9 | Stille | Stille | Stille dBFS |
| nachher | −33,0 | −32,9 | −32,9 | −32,9 | −32,9 dBFS |

- **48 kHz bitgleich** (alle 69 mitgelieferten Klänge, je ein Lauf mit einzelnen Noten und einer mit schnellen Vierklängen).
- **Bei anderen Raten ändert sich die Ausgabe**, auch beim normalen Spielen (123 von 138 Läufen bei 44,1 kHz, 122 bei 96 kHz nicht mehr bitgleich). Fast alles liegt unter −96 dBFS. Darüber (größte Sample-Differenz): bei 96 kHz `clay-circle` −20, `euclid-perc` −23, `arpeggio` −42, `golden-melody` −48 dBFS; bei 44,1 kHz nur `euclid-perc` (−37 dBFS: ein Nachschlag nach dem Loslassen entfällt, wie bei 48 kHz). Die RMS der ganzen Läufe ändert sich um höchstens 0,01 dB. Gehört wurde es nicht.
- Rest: Die Control-Ticks liegen bei 44,1 und 88,2 kHz nicht auf denselben Zeiten wie bei 48 kHz; dort kann das Ende um bis zu einen Tick (0,7 ms) anders liegen.

## 3. Robustheit

| Prüfung | Wo | Ergebnis |
| --- | --- | --- |
| Blockgrößen 1 bis 4096 und wechselnde, bitgleich zu 128 (3 Referenz-Patches) | `sqn_measure_tests` (vorhanden) | bestanden |
| VST3 und AU: Werks-Presets bei 44,1 / 48 / 96 kHz, wechselnde Blöcke mit Effekten | `sqn_host_tests` (vorhanden) | bestanden |
| **Neu:** 59 mitgelieferte Klänge, 44,1 / 48 / 88,2 / 96 / 192 kHz, Blöcke 1, 16, 32, 64, 128, 441, 512, 1024, 2048, 4096, wechselnd, dazu je ein lauter Lauf | `sqn_sweep_tests --full` | 3540 Läufe, 0 Fehler: endlich, unter dem Ceiling, nicht stumm, bitgleich zu 128 |
| Offline-Bounce gegen Echtzeit | Code geprüft: Der Prozessor nutzt `isNonRealtime()` nur für die CPU-Anzeige und das Vorhören. Die Klangberechnung hat keinen Offline-Weg | folgt aus der Blockunabhängigkeit |
| Ganze Testsuite | `ctest`, 121 Tests | alle bestanden (vor dieser Datei) |

`sqn_sweep_tests` läuft in `ctest` in einer kurzen Auswahl (295 Läufe, etwa 5 s).

## 4. Dauerlauf

`sqn_endurance --seconds 3600 --seed 20261227` (zu Beginn parallel zu Bau und Tests):

- 1657 Episoden, 330 761 Schritte, 70,7 Millionen Blöcke, 41,8 Stunden Ton in 60 Minuten, davon 276 Episoden zweimal gerechnet und verglichen. **Ergebnis: ok**, kein Absturz, kein Hänger.
- Speicher: belegter Heap 6,11 → 6,12 MB (+0,01 MB, kein Leck). RSS schwankt zwischen 170 und 190 MB, im letzten Achtel am höchsten.
- 6214 Blöcke (ab 64 Samples) dauerten länger als der Ton darin. Darin stecken die künstlichen Notenfluten (Befund A) und Episoden mit mehreren Threads auf belegtem Rechner. Die Zahl ist kein Maß für den Alltag.
- Hinweise ohne Fehler: 54-mal klang ein ausgeschalteter Effekt ohne Stimme nach, einmal unterschied sich ein neu geladener Klang in einzelnen Samples (−80,8 dB).

## 5. Nächtlicher Lauf

`.github/workflows/nightly.yml` liegt auf dem Zweig `ci/nightly` (Entwurf-PR #222). Er ist noch nie gelaufen: GitHub startet ihn erst, wenn die Datei auf `main` liegt.

*Nachtrag 29.12.2026:* Die Datei liegt seit PR #222 auf `main`; die Läufe vom 27.12. (von Hand) und 28.12.2026 (Zeitplan) waren grün.

## Nicht gemessen

- Kein Windows, kein Linux-Zeitverhalten, kein Vergleich Mac gegen Windows (−100 dB aus `CLAUDE.md`).
- Keine Messung in Live oder Logic, kein echter Offline-Bounce in einer DAW, keine Audio-Treiber, keine Aussetzer-Zählung im Betrieb.
- Kein leerer Rechner, kein Akkubetrieb, keine Drosselung nach langer Last, keine sparsamen Kerne gezielt.
- Die eigenen Presets nur als Stichprobe (80 von 585) bei der Zeitmessung. Stimmenlimit und „endlich“ wurden kurz für alle gelesen.
- Kein 8-Stunden-Lauf, kein Dauerlauf mit Sanitizern.
