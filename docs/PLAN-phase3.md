# SQN – Plan für Phase 3 „Content und Würfel“

**Status: Freigegeben von Maxx am 23.12.2026.** Die offenen Fragen hat Maxx am 23.12.2026 entschieden (siehe „Entscheidungen“).
**Ergänzt am 23.12.2026** nach den Spec-Entscheidungen: Paket 7a (Engine), `phasor(f)` in Paket 2, Stimmen-Modus in Entscheidung 4.
**Phase 3 ist seit dem 25.12.2026 geschlossen** (Entscheidung Maxx, zusammen mit Phase 2; was nicht getestet ist, steht in Paket 11).
**Phase 3 lief ab dem 23.12.2026** (Entscheidung Maxx). Der Test mit der Testperson dauerte länger, deshalb begann der Bau vorher. Was sie findet, wird eingeschoben. **Erste Welle:** Pakete 2, 3 und 7a, sie sind voneinander unabhängig.

Dieser Plan konkretisiert Phase 3 aus `docs/PLAN.md`. Er erfindet keine neuen Produktentscheidungen. Was zur Wahl stand, steht in „Entscheidungen vom 23.12.2026“. Gilt nur für Apple Silicon, Windows bleibt zurückgestellt (Entscheidung 19.12.2026).

## Ziel und Gate

**Ziel:** Der Synth bekommt Inhalt: das Science-Pack als Baustein-Dateien, den Würfel und die Preset-Bank. Danach folgt M3, die geschlossene Beta mit externen Testern.

**Gate-Kriterien aus `PLAN.md`:**

- 10 000 Würfe: Anteil abgelehnter Patches gemessen, keine stillen oder zu lauten Ergebnisse ausgegeben.
- Gleiche Seeds ergeben gleiche Patches.
- Jeder Baustein hat Tooltip und Referenz-Wiedergabe.

Ein **Seed** ist die Startnummer des Zufallsgenerators. Gleiche Nummer, gleiche „Zufallsfolge“, also gleicher Wurf.

**Reihenfolge der Tests:** Während der Phase in Live, am Ende auch in Logic (Entscheidung 19.12.2026).

## Entscheidungen, die schon gelten

| Thema | Entscheidung (Quelle: `PLAN.md`) |
| --- | --- |
| Bausteine | Dateien aus Formeltext und Metadaten, Aufruf wie Funktionen, Ein-Satz-Tooltip, Anhören-Knopf |
| Würfel | „Mutieren“ und „Neu würfeln“ mit je einem Stärke-Regler, Sperren, Seed, Sicherheitsnetz, Verlauf mit Herz. Klassischer Zufall mit Regeln, keine KI |
| Befehle | Der Würfel ändert den Patch nur über die Befehlsschicht. Prüfung und Undo gibt es so nur einmal |
| Rendern | Die Probe-Wiedergabe läuft im Hintergrund auf einer Kopie, nie im Audio-Thread |
| Preset-Verwaltung | Kategorien nach Instrumenttyp, Tags aus fester Liste, Suche, Favoriten, Vor und Zurück, A/B, Initialisieren, Speichern unter. Sichtbar auch in der DAW-Auswahl |
| Preset-Bank | 100 Presets mit Schwerpunkt EDM, von Dir abgenommen, AGPLv3 wie der Code (Entscheidung Maxx, 24.12.2026; vorher: eigene Lizenz). Siehe Widerspruch 1 |
| Pegel | Alle Werks-Presets −18 LUFS (Entscheidung Phase 1). LUFS ist ein Lautheitsmaß, das dem Ohr folgt |
| Science-Pack | Stufe „Soll“ der Formeltabelle gehört in Phase 3, „Kann“ später |

## Was es schon gibt

- **Elf Vorlagen** in `presets/templates/` decken die Zeile „Aus der Vorlage“ als ganze Klänge ab. Sie bleiben Patches. Bausteine entstehen nur aus den Teilen, die eine Formel sind.
- **Fünf Werks-Presets** in `presets/factory/`, auf −18 LUFS. (Stand beim Planen; seit dem 25.12.2026 liegt dort auch die Bank aus Paket 10.)
- **Werkzeuge:** `sqn_render` (Offline-Wiedergabe mit Messbericht), `sqn_levels` (Pegel), Hörmappe.
- **Befehle:** `Batch` (alles oder nichts, ein Undo-Schritt), `SetPatch` („lädt oder würfelt“ einen Patch), Regler mit Bereich und Name.

## Arbeitspakete in Reihenfolge

### 1. Specs (Deutsch, Du gibst frei)

- **Inhalt:** `SPEC-bausteine-v0.1.md` (freigegeben 23.12.2026), dazu `SPEC-wuerfel-v0.1.md`, `SPEC-presetverwaltung-v0.1.md` (auch: Tooltip und Kategorie für ganze Klänge in der Bibliothek) und `SPEC-formelsprache-v2.0.md`. Alle vier sind freigegeben (Maxx, 23.12.2026). Patch-Format 4 und die neuen Felder des Würfels kommen als Nächstes in `SPEC-patchformat`.
- **Ergebnis:** Freigegebene Specs.
- **Test:** Kein Code. Jede Beispieldatei wird in Paket 3 zum Testfall.

### 2. Neue Operatoren der Sprache (Umfang entschieden: Frage 1)

- **Inhalt:** Was sich nicht als Formel schreiben lässt: Rauschen, Chaos (Lorenz, logistische Abbildung), bandbegrenzte Wellen, dazu der Phasenzähler `phasor(f)` (L14, 23.12.2026). Primzahl-Tabelle und Collatz kommen später. Spec: `SPEC-formelsprache-v2.0.md` (freigegeben 23.12.2026). Rechenregeln aus dem Mathe-Review gelten schon.
- **Stand 23.12.2026:** `noise()`, `pink()`, `randstep`, `logistic`, `lorenz`, `phasor` und Sprachversion 2 im Patch sind gebaut (erste Hälfte). Die bandbegrenzten Wellen (`blsaw`, `blsqr`, `bltri`) sind jetzt auch gebaut (zweite Hälfte). **Nach Gehör entschieden (Maxx, 24.12.2026):** Dämpfung bleibt beim obersten Viertel; harte Phasensprünge werden überbrückt (L18); bei sehr langsamem Gleiten wird in die letzte Tabelle übergeblendet (L19). Beides ist gebaut und stimmt Byte für Byte mit den gehörten Dateien überein; auf ihren Hörphrasen klingen alle Presets, Vorlagen und Bausteine Bit für Bit wie vorher. Einzige Ausnahme ist der Bank-Entwurf Wrist Wax mit einem Unterschied von etwa −133 dB, also nicht hörbar; Unterschiede bei sehr tiefen Noten (C0) liegen ebenfalls weit unter der Hörbarkeit.
- **Ergebnis:** Neue eingebaute Funktionen mit Referenzseite.
- **Test:** Vergleich mit Python in hoher Genauigkeit. Chaos: erste 10 000 Werte immer gleich. Klang bei 44,1 und 96 kHz vergleichbar. Kostenregel zählt die neuen Operatoren mit.

### 3. Baustein-Kern

- **Inhalt:** Loader, Prüfung, Fehler-IDs, Aufruf im Compiler, Kopie im Patch (Format 4), Befehl zum Einsetzen.
- **Ergebnis:** Die drei Beispiele laden, klingen und lassen sich mit einem Undo zurücknehmen.
- **Test:** Fuzzing, Tabellentests je Fehler-ID, Speichern-Laden byte-gleich, alte Patches unverändert, „geänderte Datei ändert alten Patch nicht“.
- **Stand 23.12.2026:** im Kern gebaut (Loader, Aufruf, Format 4, `BlockLibrary`, drei Beispiele mit Referenz-Render, Fuzzing); die Oberfläche folgt mit Paket 4.

### 4. Bibliothek in der Oberfläche

- **Inhalt:** Liste nach Kategorie und Rolle, dazu ganze Klänge (mehrere Slots, öffnen sich wie eine Vorlage), Tooltip, **Anhören**, Einsetzen, Aktualisieren-Hinweis, eigener Ordner. Vervollständigung und Hilfe aus den Baustein-Dateien. Deutsch und Englisch.
- **Ergebnis:** Einen Baustein hören und einsetzen, ohne eine Formel zu lesen.
- **Test:** UI-Tests in beiden Sprachen, 800×500, alle Themes. Anhören stört laufende Noten nicht (Frage 8).
- **Stand 23.12.2026:** gebaut (Liste, Einsetzen, Anhören, Aktualisieren-Hinweis, eigener Ordner, Vervollständigung und Hilfe); die Abnahme des Aussehens durch Maxx stand damals aus (abgenommen am 27.12.2026, Protokoll Zeile 3.3). Beschrieben in `SPEC-oberflaeche-v1.0.md`, Abschnitt 12.

### 5. Science-Pack Inhalt

- **Nach Gehör aufgenommen (Maxx, 23.12.2026):** alle 13 Kandidaten aus `presets/science-draft` (FM-Glocke, FM-Bass, Marimba, Trommelfell-Tom, Chebyshev-Lead, 808-Hi-Hat, Log-Riser, Shepard-Riser, Goldener-Schnitt-Melodie, Euklidische Percussion, Doppler, Pump-Pad, Sägezahn ohne Aliasing). `naive-saw` ist nur der Vergleich zum Sägezahn. Heute sind es Patches; was in einen Slot passt, wird ein Baustein, der Rest ein ganzer Klang (F2).
- **Inhalt:** Bausteine der Stufen „Muss“ und „Soll“, soweit Paket 2 sie ermöglicht. Formeln und Texte selbst geschrieben (nichts aus dem Instagram-Beitrag übernehmen). Je Baustein eine Anleitung oder Hilfeseite.
- **Ergebnis:** Science-Pack mit Tooltips und Referenzen.
- **Test:** Jede Datei lädt, klingt, hat Tooltip de/en und Referenz (Gate-Kriterium 3). Hörmappe: Du gibst jeden Baustein frei.
- **Stand 23.12.2026:** 9 Bausteine und 12 ganze Klänge aus den abgenommenen Entwürfen eingebaut (bitgleich geprüft). Offen: Sägezahn ohne Aliasing (wartet auf die bandbegrenzten Wellen).
- **Stand 24.12.2026:** Du hast die Kandidaten gehört. In die Bibliothek aufgenommen: Tonhöhen-Sturz, Wellenfalter, Rausch-Schlag, Höhen durchlassen, Snare, Zufalls-Stufen, Lorenz-Drift, FM-Glocke gleitfest (Bausteine) und Rausch-Hi-Hat (ganzer Klang). **Nach dem Hören gestrichen (Maxx, 24.12.2026):** Zufalls-Melodie (`randmelody`) und Chaos-Melodie (`chaosmelody`); ihre Dateien, Hilfeseiten und Referenzen sind aus dem Repository entfernt. Die Funktionen `randstep` und `logistic` bleiben in der Sprache.

### 6. Würfel-Kern

- **Inhalt:** Eigener Zufallsgenerator mit Seed. **Mutieren:** Reglerwerte und passende Bausteine ändern, Stärke steuert wie weit. **Neu würfeln:** Rezept je Instrumenttyp (ein Kick bekommt immer Pitch-Drop und Ausklang, ein Bass bleibt tief). Sperren für Slots und Regler. Ergebnis ist ein `SetPatch`.
- **Ergebnis:** Würfeln ohne Oberfläche, wiederholbar.
- **Test:** Gleicher Seed, gleicher Ausgangspatch, gleiche Einstellungen: byte-gleicher Patch. Gesperrtes bleibt unverändert. Jeder Wurf besteht die Dokumentprüfung.
- **Stand 23.12.2026:** im Kern gebaut (Generator, vier Rezepte, Mutieren, Sperren, Patch-Felder, Schnittstelle für das Netz); Netz (Paket 7) und Oberfläche (Paket 8) folgen. Hörbeispiele: `cmake --build build/coreonly --target hoermappe_wuerfel`.

### 7. Sicherheitsnetz

- **Inhalt:** Jeden Wurf kurz im Hintergrund rendern und messen: still, zu laut, nur Rauschen oder NaN wird verworfen und neu gewürfelt. Danach Pegel angleichen. Grenzwerte: Frage 3. „Nur Rauschen“ heißt: die Energie ist gleichmäßig über alle Tonhöhen verteilt, ohne erkennbare Töne.
- **Ergebnis:** Kein schlechter Wurf erreicht Dich.
- **Test:** **10 000 Würfe** mit festen Seeds (Gate-Kriterien 1 und 2). Bericht: Anteil abgelehnt, je Grund und Instrumenttyp. Alle ausgegebenen Patches werden nachgemessen. Zweiter Lauf liefert dieselben Patches.
- **Stand 24.12.2026:** im Kern gebaut (Prüfungen 3 bis 10, Pegelangleich, Abbrechen). 10 000-er-Lauf mit `sqn_dice_net_run` und `dice_net_report.py` auf Apple Silicon: kein `SQN-D001`, 13 abgelehnte Versuche (alle Pad, Ausklang), zweiter Lauf byte-gleich. Offen war damals: von Maxx gehört (`hoermappe_wuerfel_netz`), Grenzwerte danach bestätigt. Beim Abschluss am 25.12.2026 waren die Hörabnahmen der Würfe da (Paket 11).

### 7a. Engine: ganzer Patch-Wechsel beim Spielen (K1) ✅

*Erledigt 23.12.2026: ganzer Wechsel blendet 10 ms aus und startet gehaltene Tasten neu, Formel-Änderungen warten nie mehr auf alte Noten; Kern-Test `sqn_patch_change_tests`, noch nicht von Hand in Live gehört.*

- **Inhalt:** Beim Wechsel eines ganzen Patches (Preset, A/B, Würfel, auch deren Rückgängig) blenden klingende Stimmen in etwa 10 ms aus, gehaltene Tasten starten mit dem neuen Patch neu, Hall- und Delay-Fahnen klingen weiter. Außerdem wird die Wartekette in `core/src/engine.cpp` (`pickUpPatches`) behoben: Eine neuere Fassung wartet nie auf eine alte Note. Formel-Änderungen beim Tippen bleiben sonst wie heute. Regel: `SPEC-presetverwaltung-v0.1.md`, 9.1.
- **Ergebnis:** Man hört immer den Klang, der angezeigt wird. Muss **vor** den Paketen 8 und 9 fertig sein.
- **Test:** Eigener Kern-Test: mehrere Wechsel bei gehaltener Note, jedes Mal ist der neueste Patch hörbar, kein Knacken, Effekt-Fahne klingt weiter, RealtimeSanitizer.

### 8. Würfel-Oberfläche

- **Inhalt:** Zwei Knöpfe, zwei Stärke-Regler, Instrumenttyp, Sperren, Seed anzeigen und eingeben, Verlauf vor und zurück, Herz. Auch in der Einfach-Ansicht (Einsteiger-Review). Würfel-Hilfe.
- **Ergebnis:** Würfeln in Plugin und App, während Du spielst.
- **Test:** Klickfreier Wechsel bei gehaltener Note, Automation bleibt, Undo, Projekt speichern und laden.
- **Stand 24.12.2026:** gebaut mit Sicherheitsnetz und Herz (Preset-Verwaltung), wartet auf Deine Abnahme des Aussehens (Aussehen: `SPEC-oberflaeche-v1.0.md` 13). Offen: noch nicht von Hand in Live gehört; ob „Speichern“ nach einem Wurf oder Verlaufs-Schritt das vorher geladene Preset kennen soll (bis dahin vergisst SQN die Herkunft, damit nie etwas überschrieben wird). **Nachtrag 27.12.2026:** Aussehen abgenommen (Protokoll Zeile 3.3).

### 9. Preset-Verwaltung

- **Inhalt:** Browser mit Kategorien, Tags, Suche, Favoriten, Vor und Zurück, A/B, „Zurück zum Original“, Initialisieren, Speichern unter, Benutzerordner, Import per Drag-and-Drop, Programme (VST3) und Werks-Presets (AU). Heute meldet das Plugin nur ein Programm „Default“.
- **Ergebnis:** Presets finden und speichern, in SQN und in der DAW.
- **Test:** UI-Tests, Host-Tests, pluginval, `auval`. Kaputte oder riesige Dateien im Ordner stören nicht. Live, am Ende Logic.
- **Stand 24.12.2026 (9a):** Alles außer dem sichtbaren Browser ist gebaut: Kategorien und Tags, `PresetLibrary` mit Suche, Filtern und Favoriten, Speichern, Umbenennen, Löschen, Import und Würfel-Herz (ohne je eine Datei zu verlieren), Original, „geändert“, A/B, Initialisieren, Master bleibt (V16), die Programmliste der DAW (128 Plätze) und `SQN-R001` bis `R009`. Offen: der Browser (9b), Drag-and-Drop im Fenster und die Handtests H1 bis H7.
- **Stand 24.12.2026 (9b):** Der Browser ist gebaut: Name und Pfeile in der Kopfzeile, Suche und Filter, Liste mit Herz und Angaben, „Speichern unter“ und die Rückfragen, „Mehr“, Zurück zum Original und A/B, Drag-and-Drop, die Hilfeseite „Presets“ (de, en). Offen: die Abnahme des Aussehens (Galerie) und die Handtests H1 bis H7.
- **Nachtrag 27.12.2026:** Aussehen abgenommen (Protokoll 3.3), H4 und H5 ok (3.5, 3.6), H2 automatisch geprüft. **Nicht getestet** und nicht nachgeholt: H1 von Hand, H3, H6, H7.

### 10. Preset-Bank

- **Inhalt:** 30 Presets bis M3, 100 bis zum Release, die ersten zehn zuerst (Hörprobe und Videos). Beschreibung, Tags, Macro-Namen. Checkliste aus dem Sound-Review. A/B gegen Referenz-Synths.
- **Ergebnis:** Von Dir abgenommene Bank unter der AGPLv3.
- **Stand 25.12.2026:** Alle 30 Presets für die Beta sind nach Gehör abgenommen (Maxx), es fehlt nichts. Sie sind in die feste Bank umgezogen (`presets/factory`, mit `bank.json` für Phrasen und Prüfangaben) und ins Programm eingebettet: 34 Presets im Browser und in der DAW (Programme 1 bis 34), dazu Init. Klang unverändert (Referenz-Wiedergaben bitgleich). `presets/draft` bleibt leer für spätere Kandidaten. Offen für M3 ist hier nichts mehr; bis zum Release folgen 70 weitere.
- **Stand 28.12.2026:** Aus einer Hörmappe hat Maxx 65 weitere Presets behalten. Alle 65 sind in der Bank (Programme 35 bis 99), damit hat SQN 99 Werks-Presets. 20 davon hatten zuerst eine automatische Prüfung nicht bestanden: 19 wurden repariert und von Maxx am 28.12.2026 nach Gehör freigegeben, „Break Talker“ brauchte nur die Korrektur der Oberfläche („Ordnen“).
- **Stand 29.12.2026:** 40 vorausgewählte Kandidaten warten auf Maxx' Hörtest. Mehr als 127 Werks-Presets sind erlaubt, die weiteren dann ohne DAW-Programm nur im Preset-Fenster von SQN (Maxx, 28.12.2026, noch nicht gebaut).
- **Stand 24.12.2026:** Ein Macro kann die Filter-Resonanz steuern (wird gerade gebaut).
- **Entscheidung Maxx, 25.12.2026 (Hörmappe):** Bei Bass und Pad dreht M1 „Helligkeit“ auch die Resonanz. Bass: 0,167 bis 0,9, beim Laden 0,35. Pad: 0 bis 0,3, beim Laden 0,15 (ein eigenes Macro „Resonanz“ wurde verworfen). Klang beim Laden bitgleich.
- **Test:** Automatisch: −18 LUFS, kein NaN, kein Gleichanteil, Mono-Verträglichkeit unter 150 Hz, Referenz-Wiedergabe. Gehört: Hörmappe als HTML, Du wählst je Preset ok oder nicht ok.
- **Hinweis:** Das ist der größte Anteil Deiner Zeit. Er kann ab Paket 5 nebenher beginnen.

### 11. Abschluss

- **Inhalt:** Handtests in Live, dann Logic. Eintrag in `PLAN.md`. Vorbereitung M3: Marken- und Domain-Prüfung, Installationshinweis, Testergruppe, Einsteiger-Test, „Kein Ton?“-Hilfe (Frage 10).
- **Ergebnis:** Gate bestanden, M3 möglich.
- **Test:** Testprotokoll Phase 3.
- **Stand 24.12.2026:** Die automatischen Prüfungen in Live sind gelaufen, ohne Fehler (nur H1 bleibt Handtest). Der erste Lauf fand einen Fehler: Beim VST3 lud Live nach dem Kopieren einer Spur das Werks-Preset über den geänderten Klang. Er ist behoben. „Kein Ton?“-Hilfe, Mac-Paket (`tools/package-mac.sh`) und Beta-Unterlagen (`docs/m3/`) sind gebaut. Offen: Handtests in Live und Logic, Hörabnahmen.
- **Stand 25.12.2026, Abschluss:** Maxx schließt Phase 3 mit ok. Die drei Gate-Kriterien sind automatisch geprüft und bestanden, die Hörabnahmen der Presets und Würfe sind da. **Nicht getestet:** die Handtests in Live (Klickliste, nicht durchgespielt; Maxx geht davon aus, dass alles funktioniert) und Logic (zurückgestellt). Beides zählt nicht als bestanden und wird vor dem Release nachgeholt. Die übrige Vorbereitung für M3 steht in `docs/m3/checkliste.md`.
- **Nachtrag 27.12.2026:** Die Klickliste in Live ist gespielt. Die übersprungenen Zeilen (Live 2.1, 3.4, 3.7 und ganz Logic) werden **nicht** nachgeholt und bleiben „nicht getestet“ (Maxx).

## Arbeitsweise

- Wie in Phase 2: je Paket ein oder mehrere PRs von Agenten, der Hauptthread prüft und merged. Specs gibst Du vor dem Code frei.
- Reihenfolge: 1 zuerst. 3 kann neben 2 laufen. 4 und 5 bauen auf 3 auf, 6 auf 3, 7 auf 6, 7a ist unabhängig und kommt vor 8 und 9. 8 baut auf 7 und 7a auf, 9 auf 7a. 10 braucht 5 und 9.
- Wird es eng, gilt die Streichliste aus `PLAN.md`: Würfel-Stärkeregler und weitere Kategorien (Physik, Fraktale) später.

## Risiken

| Risiko | Gegenmaßnahme |
| --- | --- |
| Würfel liefert langweilige oder unbrauchbare Klänge | Rezept je Instrumenttyp, früh hören, Ablehnungsquote messen |
| Gleicher Seed ergibt auf zwei Systemen verschiedene Patches, weil ein Messwert knapp an der Grenze liegt | Messen mit eigener Mathe-Bibliothek, Grenzen mit Abstand, Werte runden vor dem Vergleich |
| Neue Version ändert Würfel oder Bausteine, alte Seeds stimmen nicht mehr | Seed immer mit Versionsnummer; Teilen über die Patch-Datei |
| 10 000 Würfe dauern in der CI zu lang | Kurz rendern; in der CI eine Stichprobe, der volle Lauf lokal vor dem Gate |
| Neue Operatoren wachsen zu einem zweiten Sprachprojekt | Umfang in Paket 1 festlegen, Rest später |
| Der Pool von 64 Reglern reicht für gewürfelte Patches nicht | Rezepte begrenzen die Regler je Wurf; im 10 000er-Lauf mitzählen |
| 100 Presets brauchen sehr viel Zeit | In Zehnerschritten abnehmen, Frage 6 |

## Entscheidungen vom 23.12.2026

Maxx hat alle elf Fragen **wie empfohlen** entschieden. Die Tabelle zeigt, was zur Wahl stand und warum. Die Fragen zum Dateiformat (F1 bis F10) stehen in `SPEC-bausteine-v0.1.md`, Abschnitt 13.

| Nr. | Frage | Möglichkeiten | Entschieden und Grund |
| --- | --- | --- | --- |
| 1 | Welche neuen Operatoren kommen in Phase 3? | (a) alle; (b) Rauschen, Lorenz, logistische Abbildung, bandbegrenzte Wellen; (c) keine | (b). Rauschen ist „Muss“ für Hi-Hats und Snares, der Würfel braucht es. Primzahlen und Collatz später. **Erweitert (Maxx, 23.12.2026, L14):** zusätzlich `phasor(f)` |
| 2 | Welche Instrumenttypen kann der Würfel? | (a) Kick, Bass, Arp, Pad, Stab, Melody, FX (Vision); (b) zuerst Kick, Bass, Arp, Pad | (b), dann erweitern. Jeder Typ braucht ein eigenes Rezept und Hörproben. **Stand (Maxx, 25.12.2026):** Stab, FX und der neue Arp nach Gehör abgenommen, Melody entfällt |
| 3 | Grenzen des Sicherheitsnetzes | (a) fest im Code, in Paket 7 gemessen und von Dir gehört; (b) einstellbar | (a). Startwerte: still unter −50 LUFS, zu laut vor Angleichung mit dauerndem Limiter-Einsatz; danach −18 LUFS wie die Presets |
| 4 | Was darf der Würfel ändern? | (a) Slots und Regler; (b) zusätzlich Filter, Unison; (c) alles samt Effekten und Skala | (b). Tonart, Skala, Master und Effekte sind Deine Umgebung und bleiben. **Erweitert (Maxx, 23.12.2026, W6):** „Neu würfeln“ setzt auch den Stimmen-Modus je Typ (Bass Mono) |
| 5 | Wo leben Sperren, Verlauf und Herz? | (a) nur im Speicher; (b) Sperren und Seed im Patch, Verlauf je Instanz, Herz speichert ein Benutzer-Preset | (b). Nach dem Neuladen bleiben die Sperren, und Treffer gehen nie verloren. Braucht ein Zusatzfeld im Patch (ändert den Klang nicht) |
| 6 | Umfang der Bank zum Gate | (a) 100 Presets; (b) 30 zum M3, 100 bis zum Release | (b). Das Gate verlangt die Bank nicht. Tester hören früher. Ändert die Zeit, nicht das Ziel |
| 7 | Beschreibungen der Presets in zwei Sprachen? | (a) nur Englisch; (b) Deutsch und Englisch im Patch; (c) Übersetzungstabelle für Werks-Presets | (a). `meta.description` ist ein Text, Namen und Tags sind international. Die Oberfläche übersetzt die festen Tags |
| 8 | Wie spielt „Anhören“? | (a) eigene zweite Engine nur für die Vorschau; (b) Patch kurz ersetzen | (a). Dein Patch und Undo bleiben unberührt. Der Audio-Thread darf dabei nichts neu anlegen |
| 9 | Kategorie und Favoriten der Presets | (a) Kategorie als festes Tag, Favoriten in einer Benutzerdatei; (b) neue Felder im Patch | (a). Kein neues Format, und Favoriten sind Deine Sache, nicht die des Presets |
| 10 | Erste-Start-Tour und „Kein Ton?“-Hilfe (Einsteiger-Review, keiner Phase zugeordnet) | (a) Phase 3 vor M3; (b) Phase 5 | (a) für „Kein Ton?“, (b) für die Tour. In M3 testen erstmals Fremde |
| 11 | Was passiert mit Werks-Presets, wenn ein Baustein eine neue Version bekommt? | (a) Presets behalten ihre Kopie, Neuaufnahme von Hand; (b) automatisch | (a). Abgenommener Klang ändert sich nie von selbst |

## Widersprüche zwischen Dokumenten und Code

1. **Preset-Bank:** Das Produzenten-Review führt „100 Presets“ als übernommen. „Offene Punkte“ in `PLAN.md` nennt „Anzahl und Art der Preset-Bank“ noch offen. **Entschieden (Maxx, 23.12.2026):** Es bleibt bei 100 bis zum Release, davon 30 bis M3.
2. **Pegelziel:** Das Sound-Review schlägt Spitze −6 dBFS vor, Phase 1 hat −18 LUFS entschieden. Es gilt −18 LUFS.
3. **„Muss“-Formeln:** Das Mathe-Review ordnet Pitch-Drop, Pump, Euklid, Wavefolder und bandbegrenzte Reihe der Phase 1 zu. Als Bausteine gibt es sie nicht. Sie wandern hier in Paket 5.
4. **Science-Pack als Daten:** Chaos, Primzahlen, Collatz und bandbegrenzte Wellen brauchen eingebaute Operatoren und können keine reinen Daten sein.
5. ~~**`noise()`** fehlt.~~ **Erledigt (Maxx, 24.12.2026):** `noise()` ist gebaut. Aftertouch als Formel-Eingang kommt nach der Beta.
6. ~~**DAW-Programme:** Das Plugin meldet nur ein Programm.~~ **Erledigt (Maxx, 24.12.2026):** Die Programmliste der DAW ist gebaut (Paket 9).
7. ~~**Phase pro Note** und **Qualitätsstufen** fehlen.~~ **Entschieden (Maxx, 24.12.2026, nach Hörvergleich):** Es gibt eine Qualitätsstufe, keine Stufen Live/Standard/Hoch. Statt „Phase zurücksetzen“ je Slot gibt es je Patch den Schalter „Beginn der Schwingung: gleich / wechselnd“ (standardmäßig gleich, bestehende Klänge unverändert).
