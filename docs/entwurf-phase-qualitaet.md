# Entwurf, nicht freigegeben: Startphase pro Note und Qualitätsstufen

Zu `PLAN-phase3.md`, Widerspruch 7. Prototyp nur im Kern, Branch `draft/phase-quality`, standardmäßig aus: bestehende Patches klingen bitgleich (Referenz-Renders, alle Kern-Tests grün). Messwerkzeug `core/tools/sqn_phase_quality.cpp`, Test `core/tests/phase_quality_tests.cpp`, Hörproben in `build/hoermappe-phase-qualitaet/`.

## 1. Startphase pro Note

**Phase** ist die Stelle in der Schwingung, an der der Oszillator gerade steht. Beginnt jede Note an derselben Stelle, klingt jeder Anschlag gleich.

**Heute (per Test belegt): Die Phase wird bei jeder neuen Stimme zurückgesetzt.** Der „Muss“-Punkt aus dem Plan ist also erfüllt, nur ohne Schalter.

| Fall | Verhalten |
| --- | --- |
| Neue Stimme, geklaute Stimme, Mono-Neuanschlag | `ph` und `phasor()` beginnen bei 0, `t` bei 0, Rauschen beginnt je Taste gleich |
| Unison | jede der bis zu 8 Stimmen hat eine feste, eigene Startphase aus einer Tabelle |
| Legato | nichts wird zurückgesetzt, alles läuft weiter |
| Slots, die andere lesen | bekommen dieselben Werte wie oben, keine eigene Phase |

Offen ist also das Gegenteil: Wollen wir für Pads und Unison eine **wechselnde** Startphase? Schon heute geht das in der Formel: `ph + randstep(0.0)` gibt jeder Taste und jeder Unison-Stimme eine eigene, aber immer gleiche Phase (Test vorhanden).

| Möglichkeit | Wirkung | Preis |
| --- | --- | --- |
| A. So lassen, Trick mit `randstep(0.0)` in die Hilfe | je Patch, je Taste anders, gleiche Taste immer gleich | nichts am Code. Bounce = Abspielen bitgenau |
| B. Einstellung „je Taste“ | wie A, ein Schalter statt Formel | Patchformat, Oberfläche, Tests. Kaum Gewinn gegenüber A |
| C. Einstellung „je Songposition“ | jeder Anschlag anders, derselbe Takt immer gleich | Bounce = Abspielen nur an derselben Stelle im Song. Verschobener Clip klingt etwas anders. Mit gestopptem Transport nicht wiederholbar |
| D. Frei laufend (wie analog) | jeder Anschlag anders, nie wiederholbar | **Bounce ≠ Abspielen**, zwei Bounces verschieden. Verstößt gegen die Regel im Plan |

**Gemessen** (32 gleiche Noten, Spitze der ersten 30 ms, Unterschied zwischen lautestem und leisestem Anschlag):

| Patch | heute | je Taste | je Songposition |
| --- | --- | --- | --- |
| Werks-Kick | 0,0 dB | 0,0 dB | 0,1 dB (in der ersten ms 0,9 dB: der Klick ändert sich) |
| Werks-Bass | 0,0 dB | 0,0 dB | 0,2 dB (Lautheit der ersten 30 ms: 2,4 dB) |
| Unison-Lead, 7 Stimmen | 0,0 dB | 0,0 dB | **9,5 dB** |

„Je Taste“ streut je Note nicht, die Tasten sind aber untereinander verschieden laut (Lead: die Testnote 1,3 dB lauter als heute). Die feste Unison-Tabelle wurde gerade so gewählt, dass nichts stark schwankt. Zufall gibt das auf.

**Empfehlung: A.** Keine neue Einstellung. Feste Phase bleibt, Pads bekommen bei Bedarf `randstep(0.0)` in der Formel. Falls Dir im Hörtest C bei Pad oder Lead klar besser gefällt, wäre C (nie D) der zweite Schritt. Der Plan („Pro Slot gibt es den Schalter Phase zurücksetzen. Pads laufen frei.“) müsste angepasst werden.

## 2. Qualitätsstufen Live, Standard, Hoch

**Oversampling** heißt: Ein Slot rechnet 2-, 4- oder 8-mal so oft, damit Verzerrung weniger falsche Töne (**Aliasing**) erzeugt. **ADAA** ist ein zweiter, billiger Trick dagegen bei `tanh` und `clamp`. Beides gibt es **nur in Shaper-Slots**. Auf Sägezahn oder FM im Osc-Slot wirkt keine Stufe. Heute wählt der Compiler je Slot 1, 2 oder 4, ein Patch kann bis 8 festlegen.

Prototyp: Live deckelt auf 2, Standard = heute, Hoch = 8 für alle Shaper mit Oversampling. ADAA bleibt an: Abschalten spart höchstens ein Zehntel CPU, verändert aber Rauschen (Burst-Clap: 0,4 LU).

**Aliasing**, Sinus durch `tanh(k·x)`, stärkster falscher Ton unter 20 kHz (tiefer ist besser):

| Ton, k | Live 2× | Standard 4× | Hoch 8× |
| --- | --- | --- | --- |
| 1250 Hz, k = 10 | −94 dB | −94 dB | −94 dB |
| 2500 Hz, k = 10 | −66 dB | −93 dB | −89 dB |
| 5000 Hz, k = 10 | −52 dB | −80 dB | −91 dB |
| 5000 Hz, k = 27 (Extrem) | −44 dB | −57 dB | −81 dB |

**Echte Patches** (19 Stück: Werk, `presets/draft`, zwei Science, Verzerrer-Vorlage, schwerer Testpatch; je eine tiefe und eine hohe Phrase):

- Bei 8 Patches ändert die Stufe **kein einziges Bit** (ohne Shaper oder Faktor 1).
- Hoch gegen Standard: Unterschied im Spektrum höchstens −37 dB, meist unter −50 dB, Lautheit höchstens 0,08 LU. Das ist rechnerisch sehr wenig.
- Gegen eine Referenz (192 kHz, 8×) bringt Hoch bei echten Patches praktisch nichts (höchstens 3 dB, beim Dub-Chord). Andere Fehler überwiegen. Ausnahme: Verzerrer-Vorlage hoch gespielt (−51 → −71 dB).
- Live gegen Standard: bei hohen Noten bis −29 dB (Fold-Kick), sonst unter −45 dB.

**CPU je Stimme** (Anteil eines M3-Pro-Kerns, 48 kHz, Blöcke 128, Median aus 9 abwechselnden Läufen):

| Patch (Faktor heute) | Live | Standard | Hoch |
| --- | --- | --- | --- |
| Kick, Bass, Dub-Chord, Verzerrer (2×) | 0,21 bis 0,44 % | gleich | 0,64 bis 0,88 % |
| Acid, Reese, Vowel, Fold-Kick (4×) | 0,21 bis 0,36 % | 0,35 bis 0,51 % | 0,67 bis 0,85 % |
| Schwerer Testpatch (8×) | 1,28 % | 2,83 % | 2,83 % |
| ohne Shaper (Pad, Arp, FM-Glocke …) | 0,09 bis 0,87 % | gleich | gleich |

Streuung: Minimum und Maximum liegen meist innerhalb weniger Prozent um den Median, vereinzelt bis +50 % (Mac mit anderen Agenten belegt).

**Stimmengrenze:** Die Kostenregel erlaubt bei Hoch weniger Stimmen (Patches mit Shaper: teils 22 bis 28 statt 32). Der schwere Testpatch hat heute 8 Stimmen, in Live 18.

**Umschalten beim Spielen:** Auf dem normalen Weg (Patch neu übersetzen) knackt nichts: Die gehaltene Note bleibt bitgleich, die Stufe gilt ab der nächsten Note.

**Hoch nur beim Bounce:** technisch machbar (die DAW meldet Offline-Rendern), aber dann klingt der Bounce anders: anderer Höhenanteil, und wegen der Stimmengrenze können andere Noten abgeschnitten werden. Der Plan widerspricht sich hier: „Qualitätsstufen“ und „Render-Qualität“ sehen die Option vor, die Tabelle aus Phase 1 sagt „Keine eigene Offline-Qualität“.

**Regelrate** (Pitch, Amp, Filter rechnen 1500-mal pro Sekunde): 3000 verändert den Klang stärker als jedes Oversampling (Fold-Kick −13 dB, Kick −18 dB) und wäre kein „besser“, sondern „anders“. Gehört in keine Stufe.

**Empfehlung: Eine Stufe reicht.** Kein Live/Standard/Hoch in Version 1, keine Offline-Qualität. Die Automatik je Slot bleibt, wer mehr braucht, setzt `oversample` 8 im einzelnen Slot (geht heute schon). Ein Sparmodus „Live“ hilft nur bei sehr schweren Patches und kann später kommen. Im Plan zu ändern: „Qualitätsstufen“, „Render-Qualität“, „Klangqualität: Schnell, Ausgewogen, Beste“. Nebenbefund: Der Plan sagt, bei 96 kHz sinke der Faktor automatisch. Das ist nicht gebaut.

## Folgen und Aufwand

| | Empfehlung (A, eine Stufe) | Falls Du Einstellungen willst |
| --- | --- | --- |
| Patchformat | unverändert | neue Einstellung, nur geschrieben, wenn nicht Standard; neue Formatnummer, damit alte Versionen nicht falsch klingen |
| Host-Parameter | unverändert (IDs sind eingefroren) | kein neuer Parameter. Die Stufe gehört ohnehin in die Programm-Einstellung, nicht in den Patch |
| Würfel | unverändert | rührt die Startphase nicht an |
| Presets und Bank | unverändert, Bank kann gebaut werden | vor der Bank festlegen |
| Aufwand (Agentenarbeit, grob) | unter 1 Stunde: Hilfetext und Plan | je Einstellung 2 bis 3 Stunden, plus Dein Hörtest |

## Nicht geprüft

Nichts davon ist mit den Ohren beurteilt, alle Aussagen zur Hörbarkeit folgen aus Messungen. Nichts in Live oder Logic, kein echter DAW-Bounce (auch nicht, wie Chorus und Hall sich dort verhalten). Kein Windows. „Je Songposition“ nur mit simuliertem Transport bei vier Blockgrößen. `phasor()` lässt der Prototyp bei 0 beginnen.
