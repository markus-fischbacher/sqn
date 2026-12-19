# Korrekturvorschläge für PLAN.md (drei Widersprüche)

Stand: 19.12.2026. Diese Korrekturen sind inzwischen von Maxx freigegeben und in PLAN.md und CLAUDE.md eingearbeitet; die Datei bleibt als Begründung erhalten. Zeilennummern beziehen sich auf PLAN.md in diesem Stand.

---

## 1. Determinismus: bitgleich oder Toleranz −100 dB?

**Der Widerspruch:** Die Teststrategie (Z. 679) und das QA-Review (Z. 796) erlauben zwischen den Systemen Abweichungen unter −100 dB. Das Mathe-Review (Z. 861, 925) und CLAUDE.md (Z. 30) versprechen dagegen „bitgleichen“ bzw. „identischen“ Klang dank eigener Mathe-Bibliothek. Der CI-Gleichheits-Test (Z. 1024) liegt schon dazwischen.

**Vorschlag (Empfehlung):** Zwei Stufen, so wie Z. 1024 es bereits beschreibt.
- **Exakt gleich (bitgleich) auf Mac und Windows:** Zufallsgenerator, Chaos-Bausteine und jede einzelne Funktion der eigenen Mathe-Bibliothek.
- **Mit Toleranz (unter −100 dB):** Der fertige Klang eines ganzen Patches. Grund: Auch mit eigener Bibliothek können Compiler (Clang auf dem Mac, MSVC unter Windows) Rechenschritte anders zusammenfassen (z. B. FMA), SIMD-Pfade unterscheiden sich, und JUCE-Teile wie Oversampling-Filter nutzen nicht unsere Bibliothek. Volle Bitgleichheit des Gesamtklangs wäre ein großer Zusatzaufwand ohne hörbaren Nutzen.
- **Gleiches System:** Echtzeit- und Offline-Render bleiben exakt gleich.

**Änderungen im Text:**

| Stelle | Bisher | Neu |
| --- | --- | --- |
| Z. 291 | „… müssen auf Mac, Windows und Linux dieselben Werte liefern …“ | „… müssen auf Mac und Windows dieselben Werte liefern …“ (Linux wird nicht getestet, siehe Punkt 2) |
| Z. 679 | „Der Zufallsgenerator und die Chaos-Bausteine sind exakt reproduzierbar, weil wir sie selbst implementieren …“ | „Der Zufallsgenerator, die Chaos-Bausteine und die Funktionen der eigenen Mathe-Bibliothek sind auf Mac und Windows exakt reproduzierbar, weil wir sie selbst implementieren und nur Grundrechenarten nutzen. Der fertige Klang eines Patches darf zwischen Systemen minimal abweichen (Grenzwert: unter −100 dB gegenüber dem Signal), weil Compiler und SIMD-Pfade die Rechenreihenfolge leicht verändern können.“ |
| Z. 796 | „Exakt reproduzierbar nur Zufall und Chaos-Bausteine, alles andere mit Toleranz …“ | „Exakt reproduzierbar: Zufall, Chaos-Bausteine und die Funktionen der eigenen Mathe-Bibliothek. Der Gesamtklang mit Toleranz (unter −100 dB).“ |
| Z. 861 | „Mit eigenen Funktionen klingt derselbe Patch auf Mac und PC identisch …“ | „Mit eigenen Funktionen liefern die Bausteine auf Mac und PC dieselben Werte, und derselbe Patch klingt praktisch gleich (Abweichung unter −100 dB) …“ |
| Z. 925 | „Eigene Mathe-Bibliothek für bitgleichen Klang auf Mac und PC …“ | „Eigene Mathe-Bibliothek für bitgleiche Funktionswerte und praktisch gleichen Klang auf Mac und PC …“ |
| Z. 1024 | bleibt | passt schon |
| CLAUDE.md Z. 30 | „… so Mac and Windows sound bit-identical.“ | „… so the math functions return bit-identical values on Mac and Windows; full patch output must match within −100 dB.“ |

*Alternative:* Vollständige Bitgleichheit des Gesamtklangs. Dann müssten auch Filter, Oversampling und alle SIMD-Pfade selbst geschrieben und Compiler-Optimierungen eng festgezurrt werden. Nicht empfohlen.

---

## 2. „Alle drei Systeme“, obwohl Linux nicht getestet wird

**Der Widerspruch:** Gate 0 (Z. 695) verlangt 60 Bilder pro Sekunde „auf allen drei Systemen“, Gate 5 (Z. 699) Installation „auf sauberen Rechnern aller drei Systeme“. Laut Host-Matrix (Z. 687), Z. 721 und Z. 804 wird Linux nur gebaut. Es gibt auch keinen Linux-Testrechner (Z. 805).

**Vorschlag:** Gates beziehen sich auf Mac und Windows, Linux bleibt reiner CI-Build.

| Stelle | Bisher | Neu |
| --- | --- | --- |
| Z. 695 (Gate 0) | „… hält 60 Bilder pro Sekunde auf allen drei Systemen.“ | „… hält 60 Bilder pro Sekunde auf dem M3 Pro und dem Windows-Notebook.“ |
| Z. 699 (Gate 5) | „Installation und Deinstallation auf sauberen Rechnern aller drei Systeme.“ | „Installation und Deinstallation auf sauberen Rechnern mit macOS und Windows. Der Linux-Build läuft in der CI durch.“ |
| Z. 7 (Einleitung) | „… läuft auf Mac, Windows und Linux …“ | „… läuft auf Mac und Windows, Linux wird mitgebaut, aber nicht getestet …“ |
| Z. 768 (Risiken) | „virtuelle Maschinen für Windows und Linux“ | „virtuelle Maschinen für saubere Windows-Installationen“ |

Unverändert bleiben Stellen, die nur vom Bauen reden (Z. 634, 715, 721, 726, 1045), denn dort ist „drei Plattformen“ richtig.

---

## 3. Reaper in Gate 2 statt Live und Logic

**Der Widerspruch:** Gate 2 (Z. 697) prüft Automation „in Live und Reaper“. Pflicht-DAWs sind aber Ableton Live und Logic Pro (Z. 685, 797). Reaper testen nur Beta-Tester (Z. 689).

**Vorschlag:**

| Stelle | Bisher | Neu |
| --- | --- | --- |
| Z. 697 (Gate 2) | „Parameter-Automation in Live und Reaper verlustfrei aufgezeichnet und abgespielt.“ | „Parameter-Automation in Live (VST3) und Logic (AU) verlustfrei aufgezeichnet und abgespielt.“ |
| Z. 695 (Gate 0) | „… Socket-Test in Live und einer zweiten DAW ausgewertet.“ | „… Socket-Test in Live und Logic ausgewertet.“ |
| Z. 170 | „… in Ableton Live und mindestens einer weiteren DAW.“ | „… in Ableton Live und Logic Pro.“ |

Die letzten beiden sind kein direkter Widerspruch, aber dieselbe Unschärfe. Die Phase-0-Testliste (Z. 956) nennt ohnehin schon Live und Logic.
