# Messwerte Phase 2

*Hinweis 29.12.2026: Messstand vom 21.12.2026; neuere Messungen zu Leistung und Stabilität stehen in [messwerte-phase5.md](messwerte-phase5.md).*

Stand: 21.12.2026, Apple clang 21, arm64, Release, Apple M3 Pro. Zahlen aus `sqn_bench --cost-effects`, `sqn_effects_tests` und `sqn_host_tests`.

## Effekte (Paket 11)

Neu erzeugen: `cmake --build build/core --target sqn_bench sqn_effects_tests && build/core/sqn_bench --cost-effects && build/core/sqn_effects_tests`.

### Rechenzeit (ns je Ausgabe-Sample, 48 kHz, Stereo, Block 128, bester von 5 Läufen, zwei Messungen; Rechner nicht im Leerlauf, Last etwa 10)

| Effekt | Messung | Modell (mit Sicherheitsfaktor 1,15) | Anteil am Budget (5208 ns) |
| --- | --- | --- | --- |
| Chorus | 26,7 … 28,4 | 32 | 0,6 % |
| Delay (Stereo, Ping-Pong gleich) | 9,1 … 9,4 | 11 | 0,2 % |
| Hall Niedrig (4 Leitungen) | 17,9 … 18,2 | 21 | 0,4 % |
| Hall Normal (8) | 48,4 … 49,4 | 57 | 1,1 % |
| Hall Hoch (16) | 120,4 … 121,0 | 140 | 2,7 % |
| alle drei (Hall Normal) | 85,8 | 100 | 1,9 % |

Die Effekte nehmen also höchstens rund 3 % des Stimmen-Budgets; sie ziehen es ab (`cost::effectsNs`).

### Pegel (Standardwerte, Rauschen mit Tiefpass, RMS gegen trocken; Spitzen ähnlich)

| Einstellung | Änderung des Pegels |
| --- | --- |
| Chorus an | −0,5 dB |
| Delay an | +0,1 dB |
| Hall an | −0,2 dB |
| alle drei an | −0,7 dB |

Dazu 100 % nass (`sqn_effects_tests`, Sinus-Eingang): Chorus −3,3 dB, Delay 0,0 dB, Hall −2,3 dB. Die Überblendung ist gleichmäßig in der Leistung; die Standardwerte klingen deshalb beim Einschalten nicht lauter.

### Schwanz (−80 dB, Obergrenze 10 s) und Ausklingen

| Einstellung | gemeldet | Spitze danach |
| --- | --- | --- |
| Delay 350 ms, Rückkopplung 0,35 | 3,42 s | −102 dB |
| Delay 120 ms, Rückkopplung 0,9 | 10,00 s (gedeckelt) | −98 dB |
| Hall 2 s | 2,68 s | −106 dB |
| Hall 6 s, Hoch | 8,01 s | −100 dB |
| Hall 0,3 s, Niedrig | 0,41 s | −93 dB |
| alle drei (Standard) | 5,15 s | −197 dB |

Gemessene Nachhallzeit des Halls (Schroeder-Integration): 0,8 bis 0,97 mal die eingestellte Zeit bei Dämpfung 0, kürzer mit Dämpfung (eingestellt 2,0 s, Dämpfung 0,5: etwa 1,4 s). Der Regler heißt deshalb „Nachhallzeit der Tiefen“.

### Prüfungen ohne Zahl

NaN und Unendlich erreichen den Ausgang nie (Zufallstest über alle Regler, ungültige Werte, NaN-Eingang, riesige Eingänge, 457 Prüfungen in `sqn_effects_tests`). Gleiche Samples für die Blockgrößen 1, 7, 64, 333 und 4096 (bit-gleich, mit und ohne Host-Tempo). Im Host (VST3 und AU): variable Blöcke, 64 und 4096 sind bit-gleich zu 512. Ohne Effekte sind alle Render-Prüfsummen unverändert (kick `9e7f9d79ff714aef`, bass `75e6e0111cd59feb`, pad `27947519231769cb`).
