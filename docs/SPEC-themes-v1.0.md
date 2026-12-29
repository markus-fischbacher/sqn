# Spezifikation Theme-Format v1.0 (Phase 2, Paket 3)

**Status:** Freigegeben (Maxx, 20.12.2026), umgesetzt in Phase 2, Paket 3 (Abweichungen und Ergänzungen: Abschnitt „Umsetzung“ am Ende).
**Format-Version:** 1.
**Redaktionelle Korrektur (29.12.2026):** Angaben an den Stand des Codes angeglichen, keine Regel geändert.
**Quellen:** `PLAN.md` (Abschnitt „Themes“, Review „Bedienung und Oberfläche“), die drei Mockups `look-a-neon-cyber.html`, `look-b-industrial.html`, `look-c-oszilloskop.html` und `src/plugin/Ui.h` (heutige Farben).

## 1. Wofür das Format da ist

Ein Theme ist eine JSON-Datei mit benannten Werten (**Design-Token**), kein Code. **Warum Daten statt Code:** Ein Theme kann so nichts ausführen (kein Sicherheitsrisiko), lässt sich ohne Build ändern und im Benutzerordner ablegen. **Warum Token statt freier Farben je Bauteil:** Wenige Namen mit klarer Bedeutung ergeben ein stimmiges Aussehen; wer „Panel“ ändert, ändert alle Panels.

Regeln für den Code (Paket 3): Jede Komponente liest ihre Werte nur aus dem aktuellen Theme. Ein zentraler Theme-Manager meldet jeden Wechsel, alles zeichnet sich neu. Die Farben in `src/plugin/Ui.h` (`ui::col`) entfallen; Neon Cyber ist danach nur noch eine eingebaute Datei.

Die Mockups bestehen aus etwa 35 Werten je Theme. Die Auswertung der drei Dateien ergibt die Token unten (40, weil Syntaxfarben und Raster dazukommen). Werte, die nicht in den Mockups stehen (Syntaxfarben, einzelne Farben von Industrial und Oszilloskop, Raster 24, `nodeHead`, `wireEnds`), sind am 20.12.2026 von Maxx freigegeben und dürfen im Paket 3 am Bildschirm feinjustiert werden.

## 2. Dateiaufbau

```json
{
  "format": 1,
  "id": "neon-cyber",
  "name": { "de": "Neon Cyber", "en": "Neon Cyber" },
  "author": "Klirrwerk",
  "colors":   { "bg": "#0A0A14", "...": "..." },
  "syntax":   { "function": "#22E6FF", "...": "..." },
  "geometry": { "radiusControl": 5, "...": "..." },
  "fonts":    { "ui": "Space Grotesk", "mono": "JetBrains Mono", "sizeBody": 12, "sizeLabel": 10 },
  "style":    { "background": "dots", "nodeHead": "filled", "wireEnds": "round", "signalDots": true, "decoration": "none" },
  "glow":     { "strength": 1.0, "radius": 3, "halo": 0.16, "selection": 0.35 }
}
```

- `format`: Format-Version (Zahl). `id`: eindeutig, nur `a-z 0-9 -`. `name`: Anzeigename, Deutsch und Englisch (fehlt eine Sprache, gilt die andere).
- Farben: `"#RRGGBB"` oder `"#RRGGBBAA"` (Alpha zuletzt). Längen: Zahlen in **logischen Punkten** (skalieren mit HiDPI und Zoom). Kommentare gibt es in JSON nicht; ein Feld `"note"` ist erlaubt und wird ignoriert.
- Unbekannte Felder werden ignoriert (Meldung `SQN-T006`), damit spätere Formatversionen alte Dateien nicht brechen.

## 3. Token

### 3.1 Farben (`colors`)

| Token | Typ | Bedeutung | Neon Cyber | Industrial | Oszilloskop |
| --- | --- | --- | --- | --- | --- |
| `bg` | Farbe | Fensterhintergrund, Canvas-Fläche | `#0A0A14` | `#121212` | `#040906` |
| `panel` | Farbe | Kopfzeile, Seitenspalten, Slot-Blöcke | `#10102A` | `#1A1A1A` | `#050C07` |
| `field` | Farbe | Eingabefelder, Formelfeld | `#0F0F28` | `#111111` | `#040906` |
| `curveBg` | Farbe | Hintergrund der Kurvenanzeige | `#0B0B1E` | `#0E0E0E` | `#030705` |
| `raised` | Farbe | Knöpfe, Regler-Körper, Knotenkopf (gefüllt) | `#1A1A42` | `#2A2A2A` | `#0A170D` |
| `line` | Farbe | Trennlinien, Rahmen, Reglerring. **Nur Dekoration**, trägt nie allein eine Information | `#2C2C5E` | `#3E3E3E` | `#1E5130` |
| `text` | Farbe | Haupttext | `#ECECFF` | `#F4F4F4` | `#CFFFDC` |
| `dim` | Farbe | Nebentext, Beschriftungen, Einheiten | `#9C9CCB` | `#A8A8A8` | `#72BB88` |
| `accent` | Farbe | Auswahl, Fokus, Reglerwert, gewählter Knopf | `#22E6FF` | `#FFC400` | `#4DFF88` |
| `onAccent` | Farbe | Text und Symbole auf `accent` | `#04141A` | `#111111` | `#040906` |
| `signalAudio` | Farbe | Kabel und Port für Audio | `#22E6FF` | `#FFC400` | `#4DFF88` |
| `signalPitch` | Farbe | Kabel und Port für Tonhöhe | `#FF2BD6` | `#FF4A1C` | `#FFB02E` |
| `signalControl` | Farbe | Kabel und Port für Steuerung | `#B6FF3C` | `#F4F4F4` | `#5FD4FF` |
| `handle` | Farbe | Griffe der Kurve (Füllung ist `bg`, Rand dies) | `#FF2BD6` | `#FF4A1C` | `#FFB02E` |
| `good` | Farbe | Status „in Ordnung“ | `#B6FF3C` | `#6FD36B` | `#4DFF88` |
| `warn` | Farbe | Status „Warnung“ | `#FFD23F` | `#FFC400` | `#FFB02E` |
| `error` | Farbe | Status „Fehler“, Fehlerunterstrich | `#FF6B8A` | `#FF4A1C` | `#FF6B5F` |

Herkunft: Die Werte stammen aus den Mockups; wo dort ein Wert fehlt (Abschnitt 1), ist er ergänzt. `warn` und `error` von Neon Cyber stammen aus `Ui.h`. Die Zuordnung der Signalfarben zu Audio, Tonhöhe, Steuerung ist aus der Verwendung in den Mockups abgeleitet. Industrial hat nur zwei Akzentfarben; die dritte Signalfarbe ist Weiß, was unproblematisch ist, weil der Signaltyp ohnehin über Linienstil und Port-Form erkennbar bleibt.

**Kontrast (gemessen an `bg`, WCAG-Formel):** Text mindestens 16,9 : 1, `dim` 7,5 bis 8,8 : 1, alle Signalfarben mindestens 5,6 : 1, `onAccent` auf `accent` mindestens 11,8 : 1. Alle drei Themes erfüllen also die Regel „Text 4,5 : 1, Anzeigen und Griffe 3 : 1“. `line` hat nur 1,5 bis 2,2 : 1 und ist deshalb als reine Dekoration ausgenommen.

### 3.2 Syntaxfarben (`syntax`)

Nicht in den Mockups. Alle Werte sind aus der Palette des Themes gewählt, jeder Wert mindestens 4,5 : 1 auf `field`.

| Token | Bedeutung | Neon Cyber | Industrial | Oszilloskop |
| --- | --- | --- | --- | --- |
| `function` | Funktionen (`sin`, `clamp` …) | `#22E6FF` | `#FFC400` | `#4DFF88` |
| `stateful` | Zustandsoperatoren | `#FF2BD6` | `#FF4A1C` | `#FFB02E` |
| `input` | Eingänge (`freq`, `s1` …, `ph`, `t`) | `#B6FF3C` | `#F4F4F4` | `#5FD4FF` |
| `knob` | Regler und Macros (`k1`, `m1`) | `#FFD23F` | `#FFC400` | `#FFB02E` |
| `constant` | Konstanten (`pi`, `tau`) | `#FF2BD6` | `#FF4A1C` | `#5FD4FF` |
| `number` | Zahlen | `#B6FF3C` | `#F4F4F4` | `#CFFFDC` |
| `operator` | Operatoren und Klammern | `#9C9CCB` | `#A8A8A8` | `#72BB88` |
| `comment` | Kommentare | `#9C9CCB` | `#A8A8A8` | `#72BB88` |

Syntaxfarben werden nie allein genutzt: Funktionen stehen im selben Text wie ihre Klammern; Fehler tragen Unterstrich und Randsymbol (siehe `SPEC-oberflaeche-v1.0.md`).

### 3.3 Maße (`geometry`)

| Token | Typ | Bedeutung | Neon Cyber | Industrial | Oszilloskop |
| --- | --- | --- | --- | --- | --- |
| `radiusControl` | Zahl ≥ 0 | Ecken von Knöpfen, Feldern | 5 | 1 | 0 |
| `radiusNode` | Zahl ≥ 0 | Ecken von Canvas-Knoten | 10 | 2 | 0 |
| `borderWidth` | Zahl > 0 | Rahmenstärke von Knöpfen, Feldern, Knoten | 1 | 2 | 1 |
| `curveWidth` | Zahl > 0 | Linienstärke der Kurven | 2.5 | 3 | 1.6 |
| `wireWidth` | Zahl > 0 | Kabelstärke | 2.5 | 4.5 | 2.1 |
| `gridSize` | Zahl > 0 | Abstand von Punkten oder Linien im Hintergrund | 24 | 24 | 24 |
| `gridColor` | Farbe | Farbe der Punkte oder Linien | `#2C2C5E` | `#242424` | `#4DFF8814` |

Grenzen: Radien 0–24, Stärken 0.5–12, `gridSize` 8–96. Werte außerhalb werden auf die Grenze gesetzt (Meldung `SQN-T004`). **Warum Grenzen:** Ein Tippfehler wie `wireWidth: 400` darf das Canvas nicht unbenutzbar machen. Die Werte für `curveWidth` und `wireWidth` sind aus den Mockups abgelesen und beim Bau am Bildschirm zu prüfen.

### 3.4 Schriften (`fonts`)

| Token | Typ | Bedeutung | Neon Cyber | Industrial | Oszilloskop |
| --- | --- | --- | --- | --- | --- |
| `ui` | Schriftname | Beschriftungen, Knöpfe, Überschriften | Space Grotesk | Barlow Condensed | Share Tech Mono |
| `mono` | Schriftname | Formeln, Zahlen, Einheiten, Kleintext | JetBrains Mono | IBM Plex Mono | Share Tech Mono |
| `sizeBody` | Zahl 9–20 | Grundgröße in logischen Punkten | 12 | 12 | 12 |
| `sizeLabel` | Zahl 8–16 | Reglerbeschriftung, Einheiten | 10 | 10 | 10 |

Nur Namen aus der gebündelten Liste (Abschnitt 7) sind erlaubt. **Warum:** Fremde Schriften könnten auf einem anderen Rechner fehlen, und die Lizenz jeder gebündelten Schrift ist geprüft.

### 3.5 Stil-Schalter (`style`)

Fünf Schalter decken die Unterschiede ab, die Farben nicht erklären.

| Schalter | Werte | Neon Cyber | Industrial | Oszilloskop |
| --- | --- | --- | --- | --- |
| `background` | `dots`, `grid`, `none` | `dots` | `grid` | `grid` |
| `nodeHead` | `filled`, `outline` | `filled` (`raised`) | `filled` (`accent`, Text `onAccent`) | `outline` |
| `wireEnds` | `round`, `square`, `plug` | `round` | `square` | `round` |
| `signalDots` | `true`, `false` | `true` | `false` | `true` |
| `decoration` | `none`, `hazardStripes` | `none` | `hazardStripes` | `none` |

Bedeutung: `signalDots` sind die Punkte, die das Signal auf einem Kabel zeigen. Sie wandern nur, wenn etwas klingt, und nur auf Kabeln mit Signalfluss, sonst stehen sie still (Maxx, 23.12.2026; Regel in `SPEC-oberflaeche` Abschnitt 6). `hazardStripes` sind die gelb-schwarzen Warnstreifen (im Mockup unter dem gewählten Knoten, `accent` und `#111`). Die Zuweisung von `nodeHead` und `wireEnds` je Theme ist aus dem Charakter in `PLAN.md` abgeleitet, die Mockups zeigen sie nur teilweise.

### 3.6 Glow (`glow`)

| Token | Typ | Bedeutung | Neon Cyber | Industrial | Oszilloskop |
| --- | --- | --- | --- | --- | --- |
| `strength` | Zahl 0–1 | Gesamtstärke; 0 = aus | 1.0 | 0 | 1.0 |
| `radius` | Zahl 0–12 | Weichzeichnerradius der Kurven und Kabel in Punkten | 3 | 0 | 3 |
| `halo` | Zahl 0–1 | Deckkraft des breiten Hofs hinter Kabeln | 0.16 | 0 | 0.16 |
| `selection` | Zahl 0–1 | Deckkraft des Leuchtens um den gewählten Knoten | 0.35 | 0 | 0.30 |

**Warum Zwischenspeicher:** Glow kostet Grafikleistung, besonders bei HiDPI. Weichgezeichnete Flächen werden einmal in ein Bild gerendert und nur bei Änderung von Größe, Theme oder Skalierung neu erzeugt; beim Monitorwechsel (neue Pixeldichte) werden sie neu gebaut. **Aus-Schalter:** Eine Benutzereinstellung (global, nicht im Theme) „Glow: Aus / Schwach / Voll“ multipliziert `strength` mit 0, 0.5 oder 1. Schaltet der Nutzer ihn aus, wird nichts mehr gezeichnet und nichts zwischengespeichert. Seine Wahl gewinnt immer gegen das Theme.

## 4. Mitgelieferte Themes

| Theme | Datei | Charakter |
| --- | --- | --- |
| Neon Cyber (Standard) | `neon-cyber.json` | Dunkles Blauviolett mit Cyan, Magenta, Limette, leuchtende Kabel, abgerundete Knoten |
| Industrial | `industrial.json` | Schwarz, Warngelb, Rot, Gefahrenstreifen, gelbe Knotenköpfe, dicke Kabel |
| Oszilloskop | `oszilloskop.json` | Phosphorgrün mit Amber, Raster, dünne Linien, leuchtende Kurven |

Die drei sind in das Plugin eingebaut (nicht auf der Festplatte nötig) und können nicht überschrieben werden. Eine Benutzerdatei mit gleicher `id` erscheint mit dem Zusatz „(eigene)“ und ersetzt das eingebaute Theme nie. **Warum:** Neon Cyber muss immer existieren, weil es der Fallback ist.

Die Wahl: Dropdown in der Kopfzeile (Live-Vorschau beim Überfahren ist optional, in Phase 2 nicht). Sie gilt **global** für Plugin und Standalone-App und nicht pro Preset, gespeichert in der Benutzereinstellung (wie die Sprache). Ein Preset trägt kein Aussehen.

## 5. Benutzerordner und eigene Themes

- **macOS:** `~/Library/Klirrwerk/SQN/Themes/`. Der Ordner wird beim ersten Start angelegt und enthält eine Datei `README.txt` und `_vorlage.json` (Kopie von Neon Cyber zum Ändern).
- **Windows** (zurückgestellt): `%APPDATA%\Klirrwerk\SQN\Themes\`.
- Dateien `*.json` direkt in diesem Ordner, nicht in Unterordnern. Höchstens 64 Dateien und 256 KB je Datei werden gelesen (alles darüber wird übersprungen). **Warum:** Eine zufällig abgelegte Riesendatei darf das Öffnen des Plugin-Fensters nicht verzögern.
- **Änderungen sofort übernehmen** (Entscheidung `PLAN.md`): Der Theme-Manager prüft den Ordner im Abstand von etwa einer Sekunde, solange das Fenster sichtbar ist (Zeitstempel und Größe), und lädt geänderte Dateien neu. Während Du eine Datei speicherst, ist sie manchmal halb geschrieben; eine ungültige Datei bei einem Neuladen behält deshalb das bisher gültige Theme (Abschnitt 6), statt zum Fallback zu springen.
- Der Ordner wird nur gelesen, nie beschrieben (außer der einmaligen Erstanlage). Kein Theme kann Dateien außerhalb des Ordners lesen; es gibt keine Verweise auf Bilder oder Schriftdateien.

## 6. Prüfung und Ausweichregeln

Grundsatz: **Ein kaputtes Theme darf das Plugin nie zum Absturz bringen und nie unbenutzbar machen.** Die Prüfung läuft im Parser, nicht beim Zeichnen; das Zeichnen sieht nur geprüfte Werte. Jede Meldung steht mit Kennung und Hilfeseite im Fehlerkatalog (zweisprachig, Alltagstext, Reihenfolge Was, Wo, Was tun). Kennungen `SQN-T001` ff.: der Bereich muss im Katalog frei sein (beim Umsetzen prüfen).

| Kennung | Fall | Folge |
| --- | --- | --- |
| `SQN-T001` | Datei nicht lesbar, kein gültiges JSON, größer als 256 KB, kein Objekt | Das Theme wird **nicht angeboten**. Ist es das aktive, bleibt das bisher gültige Theme, beim Start dagegen Neon Cyber. Meldung mit Dateiname und Zeile. |
| `SQN-T002` | `format` fehlt oder ist höher als bekannt | Das Theme wird nicht angeboten. Meldung: „Dieses Theme ist für eine neuere Version von SQN.“ |
| `SQN-T003` | Pflichtfelder `id` oder `name` fehlen oder ungültig, doppelte `id` | Nicht angeboten; bei doppelter `id` gewinnt die erste Datei nach Dateiname, die zweite bekommt die Meldung. |
| `SQN-T004` | Einzelner Token fehlt, hat falschen Typ, ist keine gültige Farbe oder liegt außerhalb der Grenzen | **Nur dieser Token** nimmt den Wert von Neon Cyber (Zahlen außerhalb der Grenzen werden auf die Grenze gesetzt). Das Theme wird angeboten und trägt ein Warnzeichen. Meldung nennt den Token. |
| `SQN-T005` | `fonts` nennt eine Schrift, die nicht gebündelt ist | Dieser Token nimmt die Schrift von Neon Cyber. Meldung nennt die erlaubten Namen. |
| `SQN-T006` | Unbekanntes Feld, unbekannter Wert eines Stil-Schalters | Unbekanntes Feld wird ignoriert (Hinweis). Unbekannter Schalterwert nimmt den Wert von Neon Cyber. |
| `SQN-T007` | Kontrast zu niedrig (Text oder Syntaxfarbe unter 4,5 : 1 auf `field`/`bg`/`panel`, `signal*`, `handle`, `accent` unter 3 : 1 auf `bg`) | Das Theme wird **trotzdem angewendet** und trägt ein Warnzeichen mit Liste der Paare. `line` ist ausgenommen. **Warum nicht ablehnen:** Der Prüfer meldet, entscheidet aber nicht über Geschmack. |
| `SQN-T008` | Mitgeliefertes Theme selbst ist beim Start ungültig (Programmierfehler) | Fest eingebaute Notwerte für Neon Cyber im Code, damit auch dann ein lesbares Fenster erscheint; ein Test in CI verhindert, dass es dazu kommt. |

- **Wo die Meldung steht:** In der Theme-Auswahl neben dem betroffenen Theme (Warnzeichen, Klick zeigt Text mit „Hilfe“) und in der Statuszeile beim Wechsel. Nie als modaler Dialog, der den Host blockiert.
- **Fallback:** Immer Neon Cyber. Fällt das aktive Theme beim Start aus (Datei gelöscht, ungültig), startet das Plugin mit Neon Cyber, zeigt einmal die Meldung und **merkt sich die Wahl nicht** um: Kommt die Datei zurück, wird sie wieder aktiv.
- **Tests (Paket 3):** Fuzz- und Tabellentests mit leeren, abgeschnittenen, verschachtelten, zu großen und typfalschen Dateien, nie Absturz, nie ungeprüfter Wert im Zeichencode. Ein Test prüft, dass jedes mitgelieferte Theme alle Token hat und die Kontrastregel erfüllt.

## 7. Schriften und Lizenzen

Alle fünf Schriften aus den Mockups werden im Plugin gebündelt (Binärdaten im Programm, keine Installation auf dem Rechner). **Alle fünf sind am 20.12.2026 aus der Quelle geprüft und stehen unter der SIL Open Font License 1.1 (OFL).** Geprüft wurden: die Lizenzdatei im Repository der Schrift, die Lizenzerkennung von GitHub (SPDX `OFL-1.1`), bei den Google-Fonts-Schriften der Eintrag `license: "OFL"` in `google/fonts`, und die Lizenzangabe in den Schriftdateien selbst. Der Lizenztext samt Urheberhinweis liegt im Quellcode neben den Schriften (`src/plugin/fonts/licenses/`) und wird in `THIRD_PARTY_LICENSES.md` mit Quelle und Version geführt; dem Installer und dem Über-Dialog muss er vor dem ersten Release beigelegt werden (`PLAN.md`, Review „Recht und Lizenzen“).

| Schrift | Genutzt von | Schnitte (aus den Mockups) | Lizenz | Prüfstatus (20.12.2026) |
| --- | --- | --- | --- | --- |
| Space Grotesk 2.000 | Neon Cyber, `ui` | 400, 500, 700 | OFL 1.1 | geprüft, gebündelt (Quelle: `floriankarsten/space-grotesk`) |
| JetBrains Mono 2.305 | Neon Cyber, `mono` | 400, 500, 600 | OFL 1.1 | geprüft, gebündelt (Quelle: `JetBrains/JetBrainsMono`) |
| Barlow Condensed 1.422 | Industrial, `ui` | 500, 600, 700 | OFL 1.1 | geprüft, gebündelt (Quelle: `jpt/barlow`) |
| IBM Plex Mono 2.005 | Industrial, `mono` | 400, 500, 600 | OFL 1.1 (Reserved Font Name „Plex“) | geprüft, gebündelt (Quelle: `IBM/plex`) |
| Share Tech Mono 1.003 | Oszilloskop, `ui` und `mono` | nur Regular (die Mockups zeigen 600/700 als künstlich verstärkte Schrift; im Plugin entfällt das) | OFL 1.1 (Reserved Font Name „Share“) | geprüft, gebündelt (Quelle: `google/fonts`, `ofl/sharetechmono`) |

OFL-Punkte, die bei der Prüfung abzuhaken sind: Einbettung in Software erlaubt; Lizenztext und Urheberhinweis mitliefern; die Schrift darf nicht allein verkauft werden; bei Änderungen an der Schriftdatei gilt ein eventuell reservierter Name („Reserved Font Name“), deshalb unverändert bündeln und, wenn nötig, nur Teilmengen mit erlaubter Umbenennung erzeugen; Kompatibilität der OFL mit der AGPL des Programms (Schriften sind Daten, keine Programmteile). Kosten: die 13 gebündelten Schnitte sind zusammen rund 2,1 MB (gemessen). Pro Schrift entsteht ein Eintrag in der Lizenzliste (Name, Version, Quelle, Lizenz, Prüfdatum).

Eigene Themes dürfen nur diese fünf Namen verwenden.

## Entscheidungen (Maxx, 20.12.2026)

Alle acht Empfehlungen aus dem Entwurf sind übernommen. Freigegeben am 20.12.2026; die Werte dürfen im umsetzenden Paket am Bildschirm feinjustiert werden.

1. **Signalfarben:** Zuordnung wie in 3.1; Industrial bekommt Weiß als dritte Signalfarbe.
2. **Knotenkopf und Kabelenden** je Theme wie in 3.5.
3. **Ordnerort:** `~/Library/Klirrwerk/SQN/Themes/`, derselbe Elternordner auch für Spracheinstellung und MIDI-Learn-Zuordnungen der App.
4. **Live-Vorschau** beim Überfahren der Theme-Auswahl: nicht in Phase 2.
5. **Kontrastprüfung** warnt nur; die drei mitgelieferten Themes müssen sie in CI erfüllen.
6. **Schriften:** nur die in den Mockups benutzten Schnitte bündeln (Tabelle in Abschnitt 7).
7. **Syntaxfarben** wie in 3.2; mit Maxx am echten Editor (Paket 6) durchsehen.
8. **Kennungen `SQN-T001`–`T008`** in den Fehlerkatalog aufnehmen, sofern der Bereich frei ist (beim Umsetzen prüfen).

## Umsetzung (Paket 3, 20.12.2026)

Was beim Bau anders oder genauer ist als im Entwurf, und warum:

1. **Anzahl Token:** Es sind 45, nicht 40 (17 Farben, 8 Syntaxfarben, 7 Maße, 4 Schriftwerte, 5 Schalter, 4 Glow-Werte). Die Zahl 40 im Entwurf war eine Schätzung.
2. **Dateien, die mit `_` oder `.` beginnen, werden nicht gelesen.** Sonst erschiene `_vorlage.json` (Kopie von Neon Cyber) als zweites „Neon Cyber (eigene)“, und macOS-Nebendateien (`._x.json`) würden als kaputte Themes gemeldet. Die `README.txt` im Ordner sagt das.
3. **Schlüssel der Auswahl:** Eingebaute Themes heißen nach ihrer `id`, Benutzer-Themes `user:<id>`. Damit kann eine Benutzerdatei mit der `id` `neon-cyber` das eingebaute Theme nie ersetzen (Entwurf, Abschnitt 4). Gespeichert werden Schlüssel und Dateiname; folgt eine Datei einer geänderten `id`, folgt die gespeicherte Wahl mit.
4. **Kontrastprüfung:** Zusätzlich zu den Paaren aus Abschnitt 6 prüft `SQN-T007` `onAccent` auf `accent` (Text auf dem Akzent, 4,5 : 1), weil Knopf- und Knotentexte darauf stehen. Gemessen ist der Wert von `text` auf `bg` bei Neon Cyber 16,89 : 1 (der Entwurf rundet auf 16,9). Verhältnisse in der Meldung werden auf eine Stelle **abgerundet**, damit ein durchgefallenes Paar nie als „4,5“ erscheint.
5. **Meldungen der Kennungen:** `SQN-T001` nennt die Zeile des JSON-Fehlers (Zeile 0 = Datei zu groß oder nicht lesbar). `SQN-T003` gilt auch für die doppelte `id` (Feld „id“). Fehlt ein ganzer Abschnitt, meldet `SQN-T004` jeden seiner Token einzeln.
6. **Beim Start fehlende oder kaputte Datei:** Neon Cyber mit der Meldung der Datei (`SQN-T001`/`T002`/`T003`); die Wahl bleibt gespeichert. Während des Betriebs bleibt das bisher gültige Theme (auch wenn die Datei gelöscht wird), mit Meldung.
7. **Meldungen mit Hilfe:** Die Statuszeile zeigt sie 12 Sekunden lang in der Warnfarbe mit dem Knopf „Hilfe“; das Menü der Theme-Auswahl listet alle Meldungen aller Themes unter „Hinweise zu Themes“, ein Klick zeigt sie erneut. Themes mit Meldungen tragen im Menü ein Warnzeichen.
8. **Einstellungsdatei:** `~/Library/Klirrwerk/SQN/settings.xml` (Schlüssel `theme`, `themeFile`, `glow`; Paket 4 hängt die Sprache an). Die Umgebungsvariable `SQN_USER_DIR` ersetzt den Ordner `Klirrwerk/SQN` (Tests, Screenshots).
9. **Schriften:** Die gebündelten Schriften haben keine Kursivschnitte; kursiver Text der Hilfeseiten erscheint aufrecht. `sizeBody` skaliert alle Schriftgrößen der Oberfläche (Grundgröße 12 = Faktor 1), `sizeLabel` bestimmt die Größe kleiner Beschriftungen.
10. **Glow:** Der Zwischenspeicher (`GlowCache` in `src/plugin/ThemeDraw.h`) ist fertig und im Einsatz an Pegelanzeige und Clip-Lampe; der Aus-Schalter („Aus / Schwach / Voll“) steht im Theme-Menü. Kurven und Kabel (Pakete 7 und 8) benutzen dieselbe Klasse. Die Werte `halo` und `selection` und die Stil-Schalter `nodeHead`, `wireEnds`, `signalDots` sowie die Maße `curveWidth` und `wireWidth` sind geladen und geprüft, werden aber erst vom Canvas und der Kurvenanzeige gezeichnet (noch nichts zu zeichnen). Hintergrundmuster (`background`) und Warnstreifen (`decoration`) sind schon sichtbar. *(Stand 29.12.2026: Canvas und Kurvenanzeige sind gebaut und zeichnen diese Werte.)*
11. **Kopfzeile:** Der Theme-Knopf zeigt den Namen erst ab 1200 Punkten Breite (bis zum 24.12.2026: 1100; dort blieb für den Master-Schieber kein Platz), darunter nur „Theme“ (die Kopfzeile ist bei 800 Punkten voll; das kompakte Layout kommt in Paket 9). *(Stand 29.12.2026: Im kompakten Layout, unter 960×600, zeigt der Knopf nur sein Symbol.)*
12. **Tests:** `sqn_theme_tests` (Kern: Format, Token-Ausweichwerte, Fuzz, Katalog, Kontrast der drei mitgelieferten Themes), `sqn_error_catalog_tests` (Beispiele T001–T007), `sqn_ui_tests_de/en` (alles je Theme, Wechsel im laufenden Fenster, Benutzer-Themes, Ausweichregeln, Glow, Schriften), `sqn_no_hardcoded_colours` (Quelltext-Prüfung).
