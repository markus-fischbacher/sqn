# Spezifikation Effekte v1.0 (Phase 2, Paket 11)

**Status:** freigegeben von Maxx am 21.12.2026 („Alle Vorschläge übernehmen“); Nachtrag am 21.12.2026: Macro-Bindung an Effekt-Regler und logarithmische Grenzfrequenzen (Abschnitte 9a, 9b). Die Regeln stammen aus `PLAN.md` („Eigene Effekte“, „Klang und Signalverarbeitung“, Abschnitt „Schwanz und Leerlauf“). Festlegungen, die der Plan offen ließ, sind als „Freigegeben (Maxx, 21.12.2026)“ markiert. Die Klang-Standardwerte bleiben nach Maxx' Hörtest änderbar.
**Redaktionelle Korrektur (29.12.2026):** Angaben an den Stand des Codes angeglichen (Format-Versionen, Zahl der Host-Parameter, Werks-Presets, Patch-Wechsel), keine Regel geändert.
**Gilt für:** Plugin (VST3, AU) und Standalone-App auf macOS Apple Silicon. Windows bleibt Ziel, ist zurückgestellt.
**Code:** `core/include/sqn/effects.h`, `core/src/effects.cpp`; Einbau in `engine.cpp` (`Synth::renderChunk`), Kostenregel in `cost.cpp`, Einstellungen in `document.h`, Host-Parameter in `host_params.h`, Oberfläche `SidePanels.cpp` (Klasse `EffectsPanel`, Tab „Effekte“). **Tests:** `core/tests/effects_tests.cpp`, `sqn_host_tests`, `sqn_ui_tests`, Fuzzer (`core/fuzz`). **Messwerte:** `docs/messwerte-phase2.md`.

## 1. Was dazugekommen ist

Drei feste Effekte hinter der Stimmen-Mischung, vor dem Limiter: **Chorus**, **Delay** und **Hall**. Mehr nicht (kein EQ, kein Kompressor in Version 1). Sie haben keine Formelsprache; sie sind feste, benannte Regler (Abschnitt 3).

```
Stimmen → Chorus → Delay → Hall → Master-Pegel, Gleichanteil-Filter, Limiter → Ausgang
```

## 2. Grundregeln und warum

| Regel | Warum |
| --- | --- |
| Die Reihenfolge ist fest: Chorus, Delay, Hall, dann der vorhandene Limiter. | Nach dem Plan. Eine feste Kette braucht keine Oberfläche zum Umstecken, und der Limiter bleibt das Letzte, was das Signal sieht: Er schützt auch vor Spitzen, die ein Echo oder der Hall aufbaut. |
| Jeder Effekt hat Dry/Wet und Ein/Aus. Dry/Wet ist eine **Überblendung mit gleicher Leistung** (trocken · cos, nass · sin, Viertelkreis): bei 100 % hörst Du nur den Effekt, in der Mitte bleibt die Lautstärke etwa gleich. **Freigegeben (Maxx, 21.12.2026).** | Nach dem Plan. Eine lineare Überblendung hätte bei 50 % eine hörbare Lücke von 3 dB bei unabhängigen Signalen. Gemessen (`docs/messwerte-phase2.md`): mit den Standardwerten ändert das Einschalten den Pegel um weniger als 1 dB. |
| **Aus kostet keine Rechenzeit.** Sind alle drei aus, rührt die Engine kein einziges Sample an (der Klang ist dann bit-gleich zu einem Synth ohne Effekte). | Nach dem Plan. Die ersten fünf Werks-Presets und die Vorlagen haben die Effekte aus: ihre Prüfsummen (`sqn_bench`, `sqn_render`) ändern sich nicht (viele Presets der Bank nutzen Effekte). |
| **Ausschalten blendet in 50 ms aus**, statt abzuschneiden. Der Effekt läuft während der Blende weiter und stoppt danach. Einschalten blendet in 50 ms ein, auch der Eingang des Effekts; der Effekt beginnt dabei mit leerem Zustand. **(Eingangsblende: freigegeben von Maxx am 23.12.2026.)** | Ein hartes Abschalten würde knacken, besonders mitten in einem Hall-Schwanz. |
| **Der Schwanz läuft nach dem Loslassen der Noten weiter.** Die Effekte stehen hinter den Stimmen, nicht in ihnen. | Nach dem Plan. |
| **Presetwechsel schneidet nichts ab:** Die Regler laufen weich (Mix, Rückkopplung, Hallzeit 20 bis 50 ms), eine neue Delay-Zeit wird **überblendet** (50 ms, zwei Abtastpunkte), ein Wechsel der Hall-Qualität blendet in 30 ms aus und wieder ein. Ein Effekt, den das neue Preset ausschaltet, klingt natürlich aus (Abschnitt 5). Die Effekt-Zustände gehören dem Synth, nicht dem Patch: sie überleben den Patch-Wechsel. | Nach dem Plan („überblendet“, nicht abgeschnitten). |
| **Alles rechnet je Sample mit Zustand, nie je Block.** Parameter werden einmal am Anfang jedes `process()`-Aufrufs übernommen (wie alle Einstellungen) und dann je Sample geglättet. | Gleiche Samples für jede Blockgröße (1, 7, 64, 4096): dieselbe Regel wie für die Stimmen (`core/README.md`, „Blockgrößen-Gleichheit“). Echtzeit und Offline-Bounce klingen deshalb gleich. |
| **Feste Startwerte für jede Modulation.** Die LFOs von Chorus und Hall starten bei jedem (Wieder-)Start des Effekts mit festen Phasen, es gibt keinen Zufall. | Offline-Render muss reproduzierbar sein (Plan, Abschnitt „Stabilität“). |
| Die Rückkopplung des Delays bleibt **immer unter 100 %**: der Regler endet bei 0,95, und die Engine klemmt nochmals. | Plan: damit nichts aufschaukelt. |
| Die Effekte sehen nur endliche Eingaben (`NaN` und Unendlich werden zu 0, riesige Werte auf ±1e30 geklemmt). Wird dennoch ein Wert nicht endlich, wird er durch 0 ersetzt und der Effekt am Ende des Blocks neu gestartet. | Nach der Regel „NaN oder Unendlich erreichen nie den Ausgang“. Ein NaN in einer Rückkopplungsschleife würde sonst ewig bleiben. |
| Nichts im Audio-Thread blockiert, reserviert Speicher oder sperrt. Aller Speicher entsteht in `prepare()`. | Harte Regel des Projekts; `sqn_rtsan_tests` schaltet Effekte unter RealtimeSanitizer um. |
| Die Mathematik kommt aus der eigenen Bibliothek (`math.h`: `sin`, `exp`), Wurzeln aus der IEEE-Funktion `sqrt`. | Gleiche Werte auf Mac und Windows. |
| **Mono-Bass:** Beim Chorus und beim Hall wird die Stereo-Breite des Effektanteils unter 120 Hz zur Mitte gezogen. | Plan („Mono-Bass“): Der Bass soll in der Mono-Summe nicht auslöschen. Beim Delay nicht, weil es die Eingangsbreite nicht verändert (nur beim Ping-Pong, siehe 4.2; **Vorschlag**, im Zweifel auch dort). |
| **Leerlauf:** Ein eingeschalteter Effekt, der länger als sein Schwanz nur Stille bekommt (Pegel unter −140 dB, 1e-7), rechnet nichts, bis wieder Ton kommt. | Plan („Ohne Stimmen und ohne Schwanz rechnet das Plugin nichts“). Die CPU-Anzeige im Leerlauf bleibt bei null. |

## 3. Die Regler

Alle 19 Regler sind zugleich **Patch-Einstellungen** (`settings` in der Datei, Rückgängig, Befehl `SetSetting`) und **Host-Parameter** (Automation, MIDI-Learn der Standalone-App). Die Schlüssel sind stabil wie alle Einstellungen.

| Effekt | Einstellung (Datei) | Host-ID | Name im Host | Bereich | Standard | Bedeutung |
| --- | --- | --- | --- | --- | --- | --- |
| Chorus | `chorus_on` | `fx_chorus_on` | Chorus On | 0 / 1 | 0 | Schalter |
| | `chorus_mix` | `fx_chorus_mix` | Chorus Mix | 0 … 1 | 0,30 | Dry/Wet |
| | `chorus_rate_hz` | `fx_chorus_rate` | Chorus Rate | 0,05 … 5 Hz | 0,6 | Geschwindigkeit der Modulation |
| | `chorus_depth` | `fx_chorus_depth` | Chorus Depth | 0 … 1 | 0,50 | Tiefe der Modulation (bis ±6 ms) |
| Delay | `delay_on` | `fx_delay_on` | Delay On | 0 / 1 | 0 | Schalter |
| | `delay_mix` | `fx_delay_mix` | Delay Mix | 0 … 1 | 0,25 | Dry/Wet |
| | `delay_sync` | `fx_delay_sync` | Delay Sync | 0 / 1 | 1 | 0 = freie Zeit in ms, 1 = Tempo-synchron |
| | `delay_time_ms` | `fx_delay_time` | Delay Time | 1 … 2000 ms | 350 | freie Zeit (gilt bei `delay_sync` 0) |
| | `delay_note` | `fx_delay_note` | Delay Note | 0 … 12 | 5 (1/8) | Notenwert (gilt bei `delay_sync` 1), Liste unten |
| | `delay_feedback` | `fx_delay_fb` | Delay Feedback | 0 … 0,95 | 0,35 | Rückkopplung |
| | `delay_pingpong` | `fx_delay_pp` | Delay PingPong | 0 / 1 | 0 | Ping-Pong |
| | `delay_lowcut_hz` | `fx_delay_lowcut` | Delay LowCut | 20 … 1000 Hz | 20 | Hochpass in der Rückkopplung |
| | `delay_highcut_hz` | `fx_delay_highcut` | Delay HighCut | 1000 … 20 000 Hz | 6000 | Tiefpass in der Rückkopplung |
| Hall | `reverb_on` | `fx_reverb_on` | Reverb On | 0 / 1 | 0 | Schalter |
| | `reverb_mix` | `fx_reverb_mix` | Reverb Mix | 0 … 1 | 0,20 | Dry/Wet |
| | `reverb_decay_s` | `fx_reverb_decay` | Reverb Decay | 0,2 … 10 s | 2,0 | Nachhallzeit der Tiefen (Zeit bis −60 dB) |
| | `reverb_damping` | `fx_reverb_damp` | Reverb Damp | 0 … 1 | 0,5 | Dämpfung der Höhen |
| | `reverb_predelay_ms` | `fx_reverb_pre` | Reverb PreDly | 0 … 100 ms | 10 | Vorverzögerung |
| | `reverb_quality` | `fx_reverb_qual` | Reverb Quality | 0 … 2 | 1 | 0 Niedrig (4 Leitungen), 1 Normal (8), 2 Hoch (16) |

**Notenwerte** (`delay_note`, in Viertelnoten, aufsteigend): 0 = 1/32, 1 = 1/16T, 2 = 1/16, 3 = 1/8T, 4 = 1/16., 5 = 1/8, 6 = 1/4T, 7 = 1/8., 8 = 1/4, 9 = 1/2T, 10 = 1/4., 11 = 1/2, 12 = 1/1. T = Triole, ein Punkt = anderthalbfach.

**Standardwerte, freigegeben (Maxx, Hörmappe Effekte, 22.12.2026):** Chorus, Delay und Hall-Menge passen, der Hall klingt natürlich, „Normal“ bleibt die Standard-Qualität, kein Pegelsprung beim Einschalten. alle Effekte **aus**, Mixe maßvoll (Chorus 30 %, Delay 25 %, Hall 20 %), Hall 2 s, Delay 1/8 mit Rückkopplung 35 %. Die Standardwerte stehen so in der Tabelle und in `effects.cpp`; ein Ändern der Zahlen verändert keine gespeicherte Datei (Werte, die dem Standard gleichen, werden nicht geschrieben, Abschnitt 7).

**Warum fast alle linear:** Die Host-Regler bilden linear auf den Bereich ab (wie `master` und `glide`). **Entschieden (Maxx, 21.12.2026):** Die beiden Grenzfrequenzen (`delay_lowcut_hz` 20 … 1000 Hz, `delay_highcut_hz` 1000 … 20 000 Hz) bilden **logarithmisch** ab, denn das Ohr hört Tonhöhe in Verhältnissen: bei linearer Abbildung läge fast der ganze Regelweg im Bereich oberhalb von 5 kHz, und der Bereich 20 … 200 Hz wäre ein Millimeter breit. Die Formel steht in Abschnitt 9a.

## 4. Wie sie arbeiten

### 4.1 Chorus

Eine modulierte Verzögerung, zwei Abgriffe je Kanal. Mittelpunkt 14 ms, ausgelenkt um bis zu ±6 ms mal Tiefe. Die beiden Abgriffe eines Kanals schwingen gegenläufig, die Kanäle liegen eine Viertelumdrehung auseinander: das gibt Breite. Gelesen wird mit **kubischer Interpolation** (Catmull-Rom). **Warum kubisch:** Eine lineare Interpolation rauscht hörbar bei modulierten Zeiten (Plan: „mindestens kubisch“). Der LFO ist ein Sinus, der bei jedem Start mit Phase 0 beginnt.

### 4.2 Delay

Zwei Verzögerungsleitungen (links, rechts, bis 4 s). **Zeit:** frei (`delay_time_ms`) oder aus Tempo und Notenwert: `Zeit = Notenwert in Vierteln · 60 / Tempo`. Das Tempo ist das des Hosts, bei stehendem Transport und in der App der interne Zähler (die gleiche Quelle wie `beat`). Längere Zeiten als 4 s werden auf 4 s begrenzt (bei 40 BPM wäre 1/1 schon 6 s; **Vorschlag**).

**Zeitwechsel überblenden:** Ändert sich die Zeit (Tempowechsel, Regler, anderer Notenwert), wird nicht gleitend umgestimmt (das gäbe Tonhöhensprünge), sondern in 50 ms von der alten zur neuen Zeit **überblendet** (zwei Leseköpfe, kubisch interpoliert). Das Tempo wird einmal je `process()`-Aufruf übernommen.

**Filter in der Rückkopplung:** ein Hochpass (`delay_lowcut_hz`, erster Ordnung) und ein Tiefpass (`delay_highcut_hz`, erster Ordnung). Jedes Echo klingt damit dumpfer und dünner als das davor, wie bei einem Bandecho. **Vorschlag:** erster Ordnung genügt für Version 1.

**Ping-Pong:** Das Eingangssignal geht (als Mono-Summe) nur in die linke Leitung; jede Leitung speist die andere. Die Echos springen also von links nach rechts. Der Schalter blendet in 20 ms um (kein Knacken). Der Effektanteil ist dann sehr breit; der Mono-Bass-Schutz (2) gilt beim Delay **nicht** (Vorschlag).

**Rückkopplung unter 100 %:** höchstens 0,95; das ist 0,45 dB Verlust je Echo. Der Schwanz nach dem letzten Ton: bei 0,35 und 350 ms etwa 3,4 s bis −80 dB; bei 0,95 hundertzwanzig Echos und mehr, die Obergrenze für den Host sind 10 s (Abschnitt 6).

### 4.3 Hall

Ein **Feedback Delay Network (FDN)**: 4, 8 oder 16 Verzögerungsleitungen mit Primzahl-Längen (zwischen 30 und 84 ms, logarithmisch verteilt, damit keine Längen einen gemeinsamen Teiler haben), gemischt durch eine **Hadamard-Matrix**. Die Matrix verliert keine Energie; die Abklingzeit kommt nur aus der Verstärkung je Leitung (`g = 10^(−3 · Länge / (Abtastrate · Nachhallzeit))`). **Dämpfung:** ein Tiefpass in jeder Leitung (`reverb_damping` 0 … 1 entspricht 18 kHz … 1 kHz, exponentiell); die Höhen klingen schneller ab als die Tiefen. Dazu **langsam modulierte Leseorte** (±0,5 ms, feste Phasen, ab Qualität „Normal“), damit der Hall nicht metallisch klingt, die **Vorverzögerung** (0 … 100 ms) und 1 bis 3 **Allpass-Diffusoren** (Niedrig 1, Normal 2, Hoch 3) am Eingang. Gerade Leitungen gehen zum linken, ungerade zum rechten Ausgang.

**Qualitätsstufe (Plan: „Er bekommt eine Qualitätsstufe“):** Niedrig (4 Leitungen, ohne Modulation), Normal (8), Hoch (16). Mehr Leitungen klingen dichter und kosten mehr Rechenzeit, der Hall zählt in der Kostenregel (Abschnitt 8). **Vorschlag:** Standard „Normal“. Der Wechsel der Qualität blendet in 30 ms aus und wieder ein, der Hall beginnt dabei leer.

**Der Hall ersetzt nicht den JUCE-Hall:** `juce::Reverb` (Freeverb) klingt metallisch (Plan); er kommt nicht vor.

## 5. Ein, Aus, Presetwechsel und der Schwanz

- **Presetwechsel (Regel aus `PLAN.md`: Schwänze werden nicht abgeschnitten):** Der Wechsel eines ganzen Patches (Preset wählen, Datei laden, Rückgängig eines Patch-Wechsels; im Code `ChangeAll`) wird dem Synth gemeldet (`Synth::markEffectsPatchSwap`).
  - **Das neue Preset lässt den Effekt an:** Mix, Zeit, Rückkopplung, Hallzeit und alles andere laufen weich auf die neuen Werte (Abschnitt 2). Der Schwanz klingt ohne Unterbrechung weiter.
  - **Das neue Preset schaltet den Effekt aus:** Der Eingang des Effekts blendet in 50 ms aus (ein harter Schnitt käme später als Knacken aus den Puffern) **(Eingangsblende: freigegeben von Maxx am 23.12.2026.)**, dann bekommt er **keinen Eingang mehr**, und seine Einstellungen werden **eingefroren**. Sein Schwanz klingt mit den alten Einstellungen **natürlich aus**; das trockene Signal kehrt in etwa 20 ms auf volle Lautstärke zurück (bei Mix 100 % sonst ein Sprung). Ist der Schwanz verklungen (mindestens 200 ms), wird der Effekt umgangen und kostet nichts mehr. Schaltet das nächste Preset ihn vorher wieder an, läuft er einfach weiter; Eingang und trockenes Signal gehen dabei weich auf ihre Werte zurück.
  - Der Schwanz, den `getTailLengthSeconds()` meldet, kommt aus den **neuen** Einstellungen; ein ausklingender Effekt zählt dort nicht mehr. Das betrifft nur einen Offline-Bounce, der mitten im Export das Preset wechselt, und ist so gewollt.
  - Getestet in `sqn_effects_tests` („Presetwechsel“): Schwanz klingt nach dem Wechsel weiter (nicht unter 30 % in den ersten 300 ms), fällt danach unter −130 dB, kein Knacken; auch der Weg über die `Session` (`SetPatch`).
- **Aus mit dem eigenen Schalter ist 50 ms Ausblenden**, dann steht der Effekt (null Rechenzeit, Abschnitt 2). Ein Hall, der klingt und mit dem Ein/Aus-Schalter des Effekts (oder per Automation) ausgeschaltet wird, endet also nach 50 ms. **Freigegeben (Maxx, 21.12.2026):** Ein Schalter, den Du selbst bedienst, soll sofort wirken. Ein „Ausklingen lassen“ auch hier wäre die Alternative.
- Die **Stimmen** eines alten Patches laufen beim Patch-Wechsel weiter (wie bisher); der Effekt hört sie wie jede andere Stimme. *(Ab Phase 3 gilt für den Wechsel ganzer Patches stattdessen `SPEC-presetverwaltung-v0.1.md`, 9.1: Die alten Stimmen blenden in etwa 10 ms aus, die Effekt-Fahnen klingen weiter.)*
- **Noten-Aus-Befehle** (CC 123 und CC 120) betreffen nur die Stimmen. Auch „Alle Töne aus“ (CC 120) schneidet den Hall-Schwanz **nicht** ab. **Vorschlag:** so lassen. Der **Panik-Knopf** (SPEC-oberflaeche, Abschnitt 2) löscht dagegen auch die Schwänze: Er blendet die Effekt-Ausgabe in etwa 30 ms aus und leert danach die Puffer. **Freigegeben (Maxx, 21.12.2026).**

## 6. Schwanzlänge für den Host

`getTailLengthSeconds()` meldet die Zeit, bis die **eingeschalteten** Effekte nach dem Ende des Eingangs unter −80 dB gefallen sind, höchstens **10 Sekunden**. Alle drei laufen hintereinander, die Zeiten addieren sich:

| Effekt | Beitrag |
| --- | --- |
| Chorus | 30 ms |
| Delay | Zeit · (Wiederholungen + 1), Wiederholungen = `ln(10⁻⁴) / ln(Rückkopplung)` (bei Rückkopplung 0: nur das erste Echo) |
| Hall | Vorverzögerung + Nachhallzeit · 80 / 60 (die Nachhallzeit zählt bis −60 dB) |

Alle Effekte aus: 0 s. Die Zahl kommt aus den Einstellungen und dem letzten bekannten Tempo (Atomics, aus jedem Thread lesbar). Sie verfolgt **nur die Effekte**; ein langes Ausklingen der Stimmen (Amp-Formel) meldet das Plugin weiter nicht (Plan: „aus den aktuellen Effekt-Einstellungen berechnet“).

## 7. Patch-Datei: Format 3

Die Effekt-Einstellungen stehen in `settings`. Das Format ist eine **Erweiterung**, die ein älteres Programm nicht ohne Klangänderung ignorieren kann (es ließe den Hall weg). Nach der Regel der Patch-Spezifikation (Abschnitt 5) heißt das: **Format-Version 3, aber nur wenn nötig**.

- Eine Effekt-Einstellung wird **nur geschrieben, wenn sie vom Standard abweicht**. Alle Dateien ohne geänderte Effekt-Einstellung bleiben byte-identisch (Speichern, Laden, Speichern ändert nichts), und ihre Render-Prüfsummen bleiben gleich.
- Weicht **irgendeine** Effekt-Einstellung vom Standard ab **oder** bindet ein Macro einen Effekt-Regler (Abschnitt 9b), schreibt SQN `"formatVersion": 3`. Sonst bleibt es bei 1 oder 2 (Morph, XY, Macro-Bindung). Höhere Nummern gehen vor: 4 (Bausteine) und 5 (Macro an der Filter-Resonanz oder wechselnder Beginn der Schwingung), siehe Patch-Spezifikation, Abschnitt 5.
- Ältere Dateien (Format 1 und 2) laden unverändert, die Effekte sind aus, der Klang ist bit-gleich.
- Eine neuere Datei (Format 6 und höher) lädt dieses Programm nicht (`SQN-F010`). Die Fehlermeldung nennt dann zum Beispiel „Version 6, bis 5“.

Bereich und Typ der Einstellungen werden beim Laden wie bei jeder Einstellung geprüft (Schalter und Auswahl müssen ganze Zahlen sein; Bereichsfehler sind `SQN-F014`).

## 8. Rechenbudget

Die Effekte brauchen Rechenzeit unabhängig von der Stimmenzahl. Sie wird **vom Budget abgezogen**, bevor die Stimmen gezählt werden:

`Stimmen = floor((Budget · 48000 / Abtastrate − Kosten der eingeschalteten Effekte) / Kosten je Stimme)`, mindestens 1.

Die Kosten (Modell, Referenzrechner Apple M3 Pro, ns je Ausgabe-Sample, mit Sicherheitsfaktor, gemessen mit `sqn_bench --cost-effects`): Chorus 32, Delay 11, Hall Niedrig 21 / Normal 57 / Hoch 140. Alle drei mit Hall „Normal“: 100 ns, rund 2 % des Budgets von 5208 ns. Die Abweisung eines zu teuren Patches (`SQN-P033`) hängt **nicht** von den Effekten ab (sie ist bei 48 kHz für eine Stimme definiert und darf sich nicht mit einem Regler ändern). Schaltet man einen Effekt ein oder aus, ändert sich die Stimmenobergrenze, und `SQN-P034` meldet sie wie bisher.

## 9. Parameterliste: Abweichung vom Plan

`PLAN.md` sagt: Die Effekt-Regler stehen „in der Parameterliste direkt hinter den Macros“. **Das geht nicht**, ohne freigegebene Parameter umzusortieren: Die Liste ist seit Phase 1 eingefroren (Entscheidung 15, Test `host_param_ids.txt`), und AU sortiert nach dem Versionshinweis, der die Position in der Liste ist. Eine Umordnung ließe alte Projekte ihre Automation verlieren.

**Festlegung (Entschieden, Maxx, 21.12.2026):** Die 19 Effekt-Regler stehen **am Ende**, hinter den Morph-Positionen (Positionen 81 bis 99), mit den Versionshinweisen 81 bis 99 (danach folgen seit dem Slot-Bypass die 8 Schalter „Slot n On“ auf 100 bis 107). Alte Projekte behalten ihre Automation. Die Reihenfolge in der Oberfläche ist davon unabhängig (eigener Tab „Effekte“).

Folge: Live zeigt die Parameter nur nach „Konfigurieren“ (Phase-1-Befund); die Effekt-Regler müssen deshalb in SQNs eigenem Fenster bedienbar sein (sind sie, Tab „Effekte“).

**MIDI-Learn:** Die Effekt-Regler sind Host-Parameter wie `master`. Die **MIDI-Learn-Zuordnung der Standalone-App** (Paket 10) bindet jeden Host-Parameter und gilt damit auch für sie.

**Macros: Entschieden (Maxx, 21.12.2026).** Macros steuern auch die Effekt-Regler, alle 19, also auch die Schalter und die Auswahlen (siehe 9b). Die Bindung hat dieselbe Bedeutung wie bei den Pool-Reglern (Spec Oberfläche, Abschnitt 3): Bereich `min` bis `max`, das Macro hat Vorrang vor der Automation des Reglers.

### 9a. Logarithmische Grenzfrequenzen (Entschieden, Maxx, 21.12.2026)

- **Abbildung:** Der normierte Host-Wert `n` (0 … 1) wird zu `Hz = min · (max / min)^n`, die Gegenrichtung ist `n = ln(Hz / min) / ln(max / min)`. `n = 0` ist genau `min`, `n = 1` genau `max` (die Enden sind exakt, nicht berechnet). Für den ganzen hörbaren Bereich 20 … 20 000 Hz wäre die Mitte (`n = 0,5`) bei etwa 632 Hz; die beiden Regler haben ihre eigenen Bereiche (Low Cut 20 … 1000 Hz: Mitte 141 Hz; High Cut 1000 … 20 000 Hz: Mitte 4472 Hz), weil sich die beiden Schnitte nicht überkreuzen sollen. Der Bereich der Einstellung bleibt unverändert, ein Patch oder Preset ändert sich dadurch nicht.
- **Was bleibt:** Der **Wert** ist weiter Hz: in der Patch-Datei (`delay_lowcut_hz`, `delay_highcut_hz`), in der Anzeige (Host-Text und Oberfläche) und im Befehl `SetSetting`. Nur die Zuordnung **normierter Host-Wert ↔ Hz** ist logarithmisch. Die Host-Parameter-IDs, ihre Reihenfolge und ihre Anzahl (107) ändern sich nicht (Test gegen `host_param_ids.txt`).
- **Folge für Automation (bewusst, keine Vorschau-Rücksicht):** Eine in der DAW aufgezeichnete Automation dieser beiden Regler meint nach dieser Änderung andere Hz-Werte als vorher (bei `n = 0,5` zum Beispiel 141 Hz statt 510 Hz beim Low Cut). Das ist vertretbar, weil es noch keine Veröffentlichung gibt, nur Vorschauen. Vor der ersten Beta wird die Abbildung eingefroren, genau wie die IDs.
- **Oberfläche:** Der Schieber im Tab „Effekte“ benutzt dieselbe Abbildung (`fxFromNorm` / `fxToNorm`, `core/include/sqn/effects.h`), fühlt sich also genauso an wie die Host-Regler. Der Bereich einer Macro-Bindung dieser Regler wird **ebenfalls geometrisch** überstrichen (`von · (bis / von)^m`), sonst läge fast der ganze Macro-Weg oben im Bereich.
- **Rechnen:** Mit der eigenen Mathe-Bibliothek (`math::exp`, `math::log`), also auf Mac und Windows gleich; ohne Sperre und ohne Speicher, damit auch im Audio-Thread benutzbar (dort wird die Host-Automation umgerechnet).

### 9b. Macro-Bindung an Effekt-Regler (Entschieden, Maxx, 21.12.2026)

- **Befehle:** `BindEffectMacro` (`fx`, `macro`, `lo`, `hi`) und `UnbindEffectMacro` (`fx`) (`core/docs/commands.md`). `fx` ist die Nummer des Reglers in der Tabelle von Abschnitt 3 (0 = Chorus On). Es gibt höchstens eine Bindung je Regler, ein Macro darf viele Regler steuern. `lo` und `hi` liegen im Bereich des Reglers (`SQN-C011` sonst), in beliebiger Reihenfolge (`lo` > `hi` dreht die Richtung um). Rückgängig und Wiederholen gehen wie bei `BindMacro`. Es ist eine reine Wert-Änderung: kein Neuübersetzen des Patches.
- **Bedeutung:** Der Regler liest `lo + m · (hi − lo)` (`m` = Wert des Macros, 0 … 1), bei den beiden Hz-Reglern geometrisch (9a). Eigener Wert und Host-Automation des Reglers zählen nicht, solange die Bindung besteht („Automation ruht, solange M… steuert.“). Das Dokument behält den eigenen Wert (er kommt zurück, wenn man die Bindung löst).
- **Schalter und Auswahlen:** Der Wert wird auf die nächste ganze Zahl gerundet. Ein Schalter von 0 bis 1 ist also **aus unter 0,5 und an ab 0,5**; eine Auswahl (Notenwert 0 … 12, Qualität 0 … 2, Sync, Ping-Pong) rastet an ganzen Zahlen. Das bestehende Bindungsmodell (Wert und Bereich in den Einheiten des Reglers) trägt das ohne Sonderfall; nur das Runden kommt hinzu. Ein Schalter, den ein Macro an- und ausschaltet, blendet wie ein von Hand betätigter in 50 ms ein und aus (Abschnitt 2).
- **Audio-Thread:** Der Synth bekommt die Bindung als Atomics (`Synth::setEffectMacro`) und rechnet den Wert einmal je `process()`-Aufruf neu, danach glättet die Effektkette je Sample wie bisher. Keine Sperre, kein Speicher. Eine Macro-Bewegung ist wie jede Host-Automation auf Blockgrenzen quantisiert. Schwanzlänge, Kostenregel und Stimmenobergrenze rechnen mit dem Wert, den das Macro gerade macht.
- **Oberfläche:** Im Tab „Effekte“ öffnet Rechtsklick auf einen Regler dasselbe Menü wie im Tab „Regler“: „Mit Macro verbinden“ → M1 bis M8, „Verbindung lösen“ (Spec Oberfläche, Abschnitt 3). Ein gebundener Regler zeigt wie ein gebundener Pool-Regler „← M1 Name“ rechts, einen Bereichsbalken mit zwei Griffen und einer Marke für den Macro-Stand unter der Zeile, seinen Schieber (oder die Auswahl) gesperrt und den Hinweis „Automation ruht, solange M1 steuert.“ als Tooltip. Der Tab wird dadurch um die Höhe des Balkens höher.
- **Patch-Datei:** siehe `SPEC-patchformat`, Abschnitt 3a („Macro-Bindung an Effekt-Regler“): ein Eintrag mit `"setting"` statt `"knob"`, **Format 3**.

## 10. Prüfung

- `sqn_effects_tests`: Tabellen und Standardwerte, **Aus = Bypass** (die Kette rührt nichts an, `active()` ist falsch), **Blockgrößen 1, 7, 64, 333, 4096 bit-gleich** für jeden Effekt, mit und ohne Host-Tempo, endliche Ausgabe unter Zufall (alle Regler, ungültige Werte, NaN, Unendlich, riesige Eingaben, Stille), Rückkopplung am Anschlag bleibt beschränkt und klingt ab, **Schwanz** unter −80 dB nach der gemeldeten Länge, **Leerlauf** (exakte Nullen nach dem Schwanz), **Umschalten ohne Knackser** (13 Änderungen, größter Sprung nach dem Umschalten höchstens das Doppelte davor), **Tempo-Sync** gleich der freien Zeit in ms und Tempowechsel ohne Sprung, Pegel, Patch-Datei (Format 3, Rundlauf, byte-gleich ohne Effekte, ältere Formate, Fehlerfälle), keine Neuübersetzung beim Ändern eines Effekt-Reglers, Kostenregel.
- Macro-Bindung und Log-Abbildung: `sqn_effects_tests` („Macros“: Befehle, Wert, Vorrang vor Automation, Schalter, Datei-Rundlauf, alte Dateien, Fehlerfälle), `sqn_host_params_tests` (0 → min, 1 → max, Mitte, streng steigend, Umkehrung, die Zahl und Reihenfolge der IDs, alle anderen Einstellungen linear), `sqn_ui_tests` (Menü, Anzeige, Band, Schalter, Schieber mit Log-Gefühl).
- `sqn_host_tests` (VST3 und AU): 107 Parameter, Namen, Standardwerte, Schalter als Zwei-Schritt-Parameter, Anzeigetexte, **Schwanzlänge** (aus: 0 s, Hall 2 s: 2,68 s, 10 s gedeckelt), Hall klingt nach dem Notenende weiter, drei Abtastraten, Blockgrößen-Gleichheit durch den Host.
- Fuzzer (`core/fuzz`): Effekt-Setzer in den Ereignis-Skripten, zufällige Dokumente mit Effekten werden gespeichert und geladen.
- `sqn_rtsan_tests`: Effekte werden im Echtzeit-Bereich umgeschaltet (läuft nur mit clang ≥ 20, im CI-Job „RealtimeSanitizer“).
- Presetwechsel: Schwanz klingt weiter und klingt aus, kein Knacken, Benutzerschalter blendet in 50 ms aus (`sqn_effects_tests`).
- Von Hand (`TESTPROTOKOLL-phase2.md`, Abschnitt 7): Hören von Chorus, Delay, Hall; Schwanz im Live-Bounce.
