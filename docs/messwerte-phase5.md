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

**Vorschlag (ändert den Klang nur in diesen Extremfällen, darum nicht umgesetzt):** den Vorrat im Produkt auf 64 begrenzen (`kStateVoices`) und bei Überlauf die älteste ausblendende Stimme abschneiden. Das begrenzt Punkt 2, nicht die Startkosten aus Punkt 1.

### B. Ende einer losgelassenen Stimme hängt von der Samplerate ab

Vorlage `euclid-perc`, eine Note, losgelassen nach 0,26 bis 0,27 s, erster Schlag bei 0,375 s: bei 48 kHz ist der Ausklang zu hören (etwa −33 dBFS), bei 96 kHz ist Stille.

**Ursache:** Eine losgelassene Stimme endet nach `kQuietSamples` = 32 stillen Samples (`core/src/engine.cpp`). Das ist eine feste Zahl von Samples, bei 96 kHz also die halbe Zeit. Klänge, deren Amp an jedem Schrittende kurz auf 0 geht, verlieren ihren Ausklang dann früher.

**Vorschlag:** die Zahl mit der Rate skalieren (`32 · sr / 48000`). Bei 48 kHz bleibt alles bitgleich, die Referenz-Hashes ändern sich nicht. Bei anderen Raten ändert sich der Klang, darum Deine Entscheidung.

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

## Nicht gemessen

- Kein Windows, kein Linux-Zeitverhalten, kein Vergleich Mac gegen Windows (−100 dB aus `CLAUDE.md`).
- Keine Messung in Live oder Logic, kein echter Offline-Bounce in einer DAW, keine Audio-Treiber, keine Aussetzer-Zählung im Betrieb.
- Kein leerer Rechner, kein Akkubetrieb, keine Drosselung nach langer Last, keine sparsamen Kerne gezielt.
- Die eigenen Presets nur als Stichprobe (80 von 585) bei der Zeitmessung. Stimmenlimit und „endlich“ wurden kurz für alle gelesen.
- Kein 8-Stunden-Lauf, kein Dauerlauf mit Sanitizern.
