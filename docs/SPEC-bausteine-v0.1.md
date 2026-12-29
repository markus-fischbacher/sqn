# Spezifikation Baustein-Format v0.1 (`.sqnblock`)

**Status: Freigegeben von Maxx am 23.12.2026.** Die Fragen F1 bis F10 hat Maxx am 23.12.2026 entschieden. Dokument-Version 0.1, 23.12.2026. Gebaut; Phase 3 ist seit dem 25.12.2026 abgeschlossen (`PLAN-phase3.md`; beim Abschluss waren die Handtests dazu in Live und Logic nicht getestet).

Was mit **(entschieden F_n_)** markiert ist, hat Maxx am 23.12.2026 entschieden. Frage und Grund stehen in Abschnitt 13. Alles andere folgt aus `PLAN.md` oder den freigegebenen Specs.

## 1. Wofür das Format da ist

Ein **Baustein** ist eine fertige, benannte Formel mit Beschreibung. Du rufst ihn in einer Formel auf wie eine Funktion: `heartbeat(k1, k2)`. So steht es schon in `PLAN.md` und in der Formelsprache.

Bausteine sind Dateien und stehen nicht im Code. **Warum:** Das Science-Pack wächst ohne neue Plugin-Version, und Du kannst eigene Bausteine in einen Ordner legen.

Dieselben Dateien nutzen Oberfläche, Würfel, Presets, Hilfe und der MCP-Server. *(Stand 29.12.2026: Der Würfel nutzt noch keine Bausteine, `SPEC-wuerfel`, Entscheidung W7.)*

**Abgrenzung:**

- Ein Baustein ist **ein Ausdruck**. Er liefert pro Moment eine Zahl und füllt höchstens eine Formel.
- Ein Klang aus mehreren Slots (zum Beispiel Wassertropfen mit Tonhöhe, Lautstärke und Oszillator) ist ein **Patch** (`.sqnpatch`). Die Dateien in `presets/templates/` (die elf Start-Vorlagen und die ganzen Klänge) sind solche Patches.
- **Eine Bibliothek für beides (entschieden F2):** Was mehrere Slots braucht (zum Beispiel Shepard-Riser oder Doppler), steht als „ganzer Klang“ in derselben Liste, mit Tooltip und Anhören-Knopf. Beim Laden ersetzt er den Patch wie eine Vorlage, und Rückgängig holt den alten zurück. **Warum:** Du findest alles an einem Ort, und das Einsetzen eines Bausteins baut nie ungefragt Slots um. Woher Tooltip und Kategorie eines ganzen Klangs kommen, legt die Spec Preset-Verwaltung fest.
- Ein **Preset** ist ebenfalls ein `.sqnpatch`. Es gibt dafür kein zweites Format (`SPEC-patchformat`, Abschnitt 1).

## 2. Regeln für die Datei

| Regel | Warum |
| --- | --- |
| UTF-8 JSON, Endung `.sqnblock`, ein Baustein pro Datei | Lesbar, in git vergleichbar, wie Patches und Themes |
| Gelesen mit demselben strengen JSON-Leser wie Patches (`json.h`) | Ein Leser, einmal geprüft und gefuzzt |
| Nur Daten: kein Programmcode, keine Pfade, keine Verweise auf andere Dateien | Eine fremde Datei kann so nichts ausführen und nichts lesen |
| Texte immer in Deutsch und Englisch (`{"de": …, "en": …}`) | Die Oberfläche hat beide Sprachen |
| Zahlen mit Punkt | Regel der Formelsprache |

## 3. Aufbau

| Feld | Pflicht | Bedeutung und Grenzen |
| --- | --- | --- |
| `format` | ja | `"sqn-block"` |
| `formatVersion` | ja | Version dieses Dateiformats, jetzt 1 |
| `languageVersion` | ja | Version der Formelsprache |
| `id` | ja | Der Funktionsname in der Formel. Kleinbuchstaben, Ziffern, `_`, beginnt mit einem Buchstaben, 2 bis 24 Zeichen. Kein Name, den die Sprache schon nutzt (Funktionen, Eingänge, Konstanten, `k1`…, `m1`…, `s1`…, `morph1`…) |
| `version` | ja | Ganze Zahl ab 1. Steigt bei **jeder** Änderung an Formel, Reglern oder Rollen |
| `name` | ja | Anzeigename de/en, je bis 32 Zeichen |
| `tooltip` | ja | **Ein Satz** de/en, je bis 120 Zeichen, ohne Mathe verständlich |
| `category` | ja | Ein Wert aus der festen Liste: `template`, `chaos`, `physics`, `sequence`, `rhythm`, `fractal` (die Zeilen der Science-Pack-Tabelle) **(entschieden F3)** |
| `roles` | ja | Rollen, in denen der Baustein angeboten wird und gültig ist: `osc`, `pitch`, `amp`, `filter`, `shaper`, `gate`, `note_index` |
| `params` | ja | 0 bis 8 Argumente in der Reihenfolge des Aufrufs, siehe unten |
| `formula` | ja | Der Ausdruck. Grenzen wie bei einem Slot |
| `maxFrequencyHz` | ja | Höchste Frequenz, die das Ergebnis im schlimmsten Fall der Regler enthält |
| `nonlinearity` | nein | `none` (Standard) oder `strong` (verzerrt, wie `tanh`) **(entschieden F4)** |
| `insert` | nein | Je Rolle der fertige Formeltext, der beim Einsetzen entsteht, mit `{id}` als Platzhalter für Regler. Fehlt er, wird nur der Aufruf eingesetzt |
| `preview` | ja | Kleiner Patch zum Anhören und für die Referenz-Wiedergabe: Slots (`role`, `formula`, optional `pitchSource`) und eine Note. `{call}` steht für die eingesetzte Formel |
| `author`, `licence` | nein | Freier Text, je bis 64 Zeichen |

**Argument (`params`):**

| Feld | Bedeutung |
| --- | --- |
| `id` | Name im Ausdruck, Regeln wie bei `id` oben |
| `type` | `knob` (bekommt beim Einsetzen einen Regler) oder `signal` (ein Eingangssignal wie `x`, ohne Regler) |
| `name` | Nur `knob`: musikalischer Name de/en, je bis **14 Zeichen** (so kurz wie Regler-Namen, weil DAWs kürzen) |
| `tooltip` | Nur `knob`: ein Satz de/en |
| `min`, `max`, `default` | Nur `knob`: `min` < `max`, `default` dazwischen, Betrag höchstens 1 000 000 (Regeln der Regler) |
| `signal` | Nur `signal`: was ohne eigene Eingabe eingesetzt wird, zum Beispiel `"x"` |

**Warum `insert`:** Eine Amp-Formel muss auch das Ausklingen nach dem Loslassen enthalten. Der Baustein `heartbeat` liefert nur die Pulse. Ohne den Zusatz klänge die Note endlos weiter.

## 4. Die Formel im Baustein

- Erlaubt sind die Funktionen und Operatoren der Sprache, die Namen aus `params`, Konstanten und die Eingänge `t`, `t_off`, `gate`, `beat`, `beat_frac`, `bar`, `note`, `freq`, `vel`, `sr`, `modwheel`, `ph`.
- **Verboten** sind `k…`, `m…`, `s…`, `morph…`, `xy…` und `x`. **Warum:** Ein Baustein darf nicht davon abhängen, was zufällig im Patch steht. Alles Äußere kommt als Argument herein.
- `ph`, `freq` und `x` (als Argument) begrenzen die Rollen wie in der Sprache. Passt `roles` nicht dazu, ist die Datei ungültig.
- **Kein Baustein ruft einen Baustein auf** (in Version 1). **Warum:** Keine Schleifen zwischen Dateien, und die Größe bleibt leicht prüfbar. **(entschieden F5)**
- Beim Übersetzen setzt der Compiler die Formel an die Stelle des Aufrufs. Jedes Argument wird nur einmal ausgerechnet. Danach gelten die normalen Grenzen für den **ganzen** Slot: 256 Teile, Tiefe 32, 16 Operatoren mit Gedächtnis, Kostenregel.
- Ob ein Baustein ein Gedächtnis hat (`integ`, `delay`, `smooth`, `hold`), liest der Prüfer aus der Formel. `PLAN.md` will die Angabe in den Metadaten: Das Anzeigefeld wird berechnet statt abgetippt, damit es nie falsch ist. **(entschieden F6)**

**Höchste Frequenz, in einfachen Worten:** Langsame Rollen rechnen nur etwa 1500-mal pro Sekunde. Eine Kurve, die schneller wackelt als etwa halb so oft, wird falsch abgetastet. Meldet der Baustein mehr, rechnet der Slot mit Rechenrate „schnell“ und zeigt eine gelbe Warnung (Regel der Formelsprache).

## 5. Wo die Dateien liegen

| Ort | Inhalt |
| --- | --- |
| Im Plugin eingebaut (Quelle im Repository: `blocks/`) | Mitgelieferte Bausteine. Wie die Themes: nicht auf der Platte nötig, nicht überschreibbar |
| macOS: `~/Library/Klirrwerk/SQN/Blocks/` | Deine eigenen Bausteine (derselbe Elternordner wie `Themes/`; `SQN_USER_DIR` ersetzt ihn in Tests) |
| Windows (zurückgestellt): `%APPDATA%\Klirrwerk\SQN\Blocks\` | ebenso |

- Nur `*.sqnblock` direkt im Ordner, keine Unterordner. Dateien mit `_` oder `.` am Anfang werden ignoriert.
- Höchstens 256 Dateien, je höchstens 64 KiB.
- Der Ordner wird beim Öffnen der Bibliothek neu gelesen, nie beschrieben (außer der Erstanlage).
- **Gleiche `id` zweimal:** Der eingebaute Baustein gewinnt immer. Zwischen zwei eigenen Dateien gewinnt die erste nach Dateiname. Die andere meldet einen Fehler. **Warum anders als bei Themes:** In einer Formel muss ein Name genau eine Bedeutung haben.

## 6. Einsetzen in einen Slot

Du wählst einen Slot und klickst auf einen Baustein, der zu seiner Rolle passt.

1. **Regler suchen.** Für jedes `knob`-Argument nimmt SQN den niedrigsten freien Regler. **Frei** heißt: keine Formel und keine Steuerformel liest ihn, keine Konstante und kein Macro ist daran gebunden, und er ist unberührt (Wert 0, ohne Namen, Bereich 0 bis 1).
2. **Regler belegen:** Bereich, Wert, Standard und Name aus der Datei. Der Name in der Sprache Deiner Oberfläche **(entschieden F7)**. Ist er schon vergeben, kommt eine Nummer dazu („Breite 2“).
3. **Formel schreiben:** `insert` der Rolle oder der nackte Aufruf, mit `k…` statt der Platzhalter. Die bisherige Formel wird ersetzt. Nur die Vervollständigung im Formeleditor fügt den Aufruf an der Schreibmarke ein **(entschieden F8)**.
4. **Alles als ein Befehl** (`Batch`). Ein Rückgängig nimmt Formel, Regler und die Kopie nach Abschnitt 7 zusammen zurück.

**Konflikte:**

| Fall | Verhalten |
| --- | --- |
| Zu wenige freie Regler | Nichts ändert sich. Meldung: wie viele fehlen |
| Rolle passt nicht | Der Baustein ist ausgegraut, mit Grund |
| Der Slot wird zu groß oder zu teuer | Nichts ändert sich, Meldung mit der bestehenden ID |
| Die ersetzte Formel hatte gebundene Konstanten | Warnung wie heute (`SQN-C024`), weil Automation ins Leere liefe |
| Im Patch steckt eine andere Version desselben Bausteins | Frage: „Alle Aufrufe im Patch auf die neue Version umstellen?“ Ja oder Abbrechen **(entschieden F9)** |

Regler, die nach dem Ersetzen niemand mehr liest, behalten Wert und Name. **Warum:** Die DAW kann Automation darauf haben, und das Plugin weiß das nicht sicher.

Ein von Hand getippter Aufruf belegt keine Regler. Schreibst Du `heartbeat(1.25, 0.035)`, bleiben die Zahlen wie jede getippte Konstante Zahlen: Zum Regler werden sie erst auf Wunsch (Rechtsklick). *(Korrigiert am 29.12.2026 nach der Entscheidung Maxx vom 24.12.2026 in `PLAN.md`: Eine getippte Zahl wird nicht von selbst zum Regler.)*

## 7. Gespeicherte Patches, wenn sich ein Baustein ändert

**Ziel: Ein gespeicherter Patch klingt nach einem Update genauso wie vorher.** Er darf auch nicht davon abhängen, ob Deine Datei auf einem anderen Rechner liegt.

**(entschieden F1)** Der Patch trägt eine **Kopie** jedes benutzten Bausteins:

```json
"blocks": {
  "heartbeat": {"version": 1, "params": ["rate", "width"], "formula": "…", "maxFrequencyHz": 400, "roles": ["amp"]}
}
```

- `roles` sind die Rollen des Bausteins. Das Feld steht nicht da, wenn alle Rollen erlaubt sind *(ergänzt am 29.12.2026)*.
- Gerechnet wird immer mit der Kopie im Patch.
- Ist in der Bibliothek eine neuere Version, zeigt der Slot einen Hinweis mit „Aktualisieren“ (ein Befehl, rückgängig machbar). Nie von selbst.
- Fehlt der Baustein in der Bibliothek, klingt der Patch trotzdem.
- Das ist **Patch-Format 4**, geschrieben nur, wenn `blocks` vorkommt. Ältere Versionen lehnen die Datei dann ab (`SQN-F010`), statt falsch zu klingen. Gleiche Regel wie bei Format 2 und 3.
- Höchstens 32 verschiedene Bausteine je Patch. Die Grenze von 1 MiB je Patch bleibt.
- Unbenutzte Kopien werden nicht gespeichert.
- Bekommt die Sprache später eine eingebaute Funktion mit dem Namen eines Bausteins, benennt die Migration die Kopie im Patch um.

## 8. Sicherheit

Eine Baustein-Datei und die Kopie im Patch sind **nicht vertrauenswürdig**.

- Strenges Lesen mit den Grenzen aus Abschnitt 3 und 5. Verschachtelung höchstens 16 Ebenen. Doppelte Schlüssel und ungültiges UTF-8 sind Fehler.
- Die Kopie im Patch durchläuft **dieselbe Prüfung** wie eine Datei.
- Die Formel läuft durch Parser, Prüfer und Kostenregel wie Deine eigene. Ein Baustein kann den Audio-Thread nicht bremsen und den Limiter nicht umgehen.
- Texte: Längengrenze, Steuerzeichen werden entfernt, nie als Befehl oder Link ausgeführt. In MCP-Antworten gelten Texte aus eigenen Dateien und Patches als „unvertraut“ (`PLAN.md`, Security-Review).
- Geladen und geprüft wird auf dem Message- oder Hintergrund-Thread, nie im Audio-Thread.
- Unbekannte Felder werden mit Warnung ignoriert, wie beim Patch.
- Loader und Einsetzen werden gefuzzt.

## 9. Fehler-IDs

Neuer Bereich `SQN-B` für Baustein-Dateien (Zahlen ab 4000 im Katalog, beim Bauen prüfen, dass frei). Aufbau wie `errors_themes.json`: Was, Wo, Was tun, de/en, Hilfeseite.

| Kennung | Fall | Folge |
| --- | --- | --- |
| `SQN-B001` | Datei nicht lesbar, kein gültiges JSON, zu groß | nicht angeboten |
| `SQN-B002` | `format` falsch oder Version neuer als SQN | nicht angeboten |
| `SQN-B003` | Pflichtfeld fehlt oder hat falschen Typ | nicht angeboten |
| `SQN-B004` | `id` ungültig, reserviert oder doppelt | nicht angeboten |
| `SQN-B005` | Regler-Angaben ungültig (Bereich, Standard, Name zu lang) | nicht angeboten |
| `SQN-B006` | Formel, `insert` oder `preview` hat einen Fehler oder liest Verbotenes (mit der `SQN-P`-ID) | nicht angeboten |
| `SQN-B007` | Unbekanntes Feld | **Warnung**, wird angeboten |
| `SQN-B008` | Tooltip fehlt in einer Sprache oder ist zu lang | nicht angeboten |

Fehler beim **Benutzen** gehören zur Formel und bekommen die nächsten freien `SQN-P`-Nummern (umgesetzt als `P042` bis `P044`; `P041` gehört zur Sprache 2): Aufruf in falscher Rolle, Kopie im Patch ungültig. Ein unbekannter Name bleibt `SQN-P015`, die falsche Zahl von Argumenten `SQN-P016`. Zu wenige freie Regler ist ein Befehlsfehler (`SQN-C`, nächste freie Nummer).

## 10. Referenz-Wiedergabe

Das Gate verlangt: **Jeder Baustein hat Tooltip und Referenz-Wiedergabe.**

- `preview` legt fest, was gespielt wird: Standardwerte der Regler, eine Note, 2 Sekunden bei 48 kHz.
- Ein Test rendert jeden mitgelieferten Baustein mit `sqn_render` und vergleicht mit einem abgelegten Bericht (Prüfsumme, Pegel, Lautheit, keine NaN). Erlaubte Abweichung zwischen Systemen: unter −100 dB.
- Klingt ein Baustein absichtlich anders, steigt seine `version`, und die Referenz wird bewusst neu freigegeben.
- Der Test schlägt fehl, wenn eine Datei keine Referenz hat oder stumm ist.
- Derselbe `preview` speist den Knopf **Anhören** (Einsteiger-Review).
- Eigene Bausteine haben keine abgelegte Referenz, nur den Anhören-Knopf.

## 11. Schnittstelle zu Oberfläche, Würfel, Presets und MCP

Ein Modul im Kern (ohne JUCE), Arbeitsname `BlockLibrary`:

| Aufruf | Liefert oder tut |
| --- | --- |
| `list(filter: role, category)` | Kennung, Version, Namen, Tooltip, Rollen, Herkunft (mitgeliefert oder eigen) |
| `get(id)` | die ganze geprüfte Definition |
| `makeInsertCommand(document, slot, id, knobNames, updateVersions)` | den `Batch` aus Abschnitt 6, oder einen Fehler. `updateVersions`: die Antwort „Ja“ auf die Frage nach der anderen Version |
| `newerVersion(document, slot)`, `makeUpdateCommand(document, id)` | den Hinweis und den Befehl für „Aktualisieren“ (Abschnitt 7) *(ergänzt am 29.12.2026)* |
| `diagnostics()` | alle Meldungen beim Laden |

- Der Würfel soll `list` und `makeInsertCommand` nutzen, sobald er Bausteine verwendet (ab Würfel-Version 2, `SPEC-wuerfel`, W7). *(Stand 29.12.2026: Heute nutzt er keine.)*
- Referenz, Tooltips und Editor-Hilfe für Bausteine entstehen aus diesen Dateien (eine Quelle, wie bei `functions.json`).
- Der **MCP-Server** (`SPEC-mcp-v0.1.md`, freigegeben am 23.12.2026) ruft dieselben vier Aufrufe auf. Er nennt Bausteine nur über die `id`, nie über Pfade. Änderungen laufen als Befehl mit Patch-Revision. Der Server selbst wird hier nicht festgelegt.

## 12. Drei Beispiele

Die eingesetzten Formeln wurden am 23.12.2026 mit `sqn_render` in Test-Patches gerechnet (klingend). Die Dateien selbst kann erst der neue Loader prüfen. *(Stand 29.12.2026: Alle drei liegen in `blocks/`, und der Loader prüft sie.)*

`heartbeat.sqnblock` (aus der Vorlage „Heartbeat“; `wrapdist` ist der Abstand auf einem Kreis, damit am Ende jeder Runde nichts springt):

```json
{
  "format": "sqn-block", "formatVersion": 1, "languageVersion": 1,
  "id": "heartbeat", "version": 1,
  "name": {"de": "Herzschlag", "en": "Heartbeat"},
  "tooltip": {"de": "Zwei weiche Pulse wie ein Herz, der zweite etwas leiser.", "en": "Two soft pulses like a heart, the second a bit quieter."},
  "category": "template",
  "roles": ["amp"],
  "params": [
    {"id": "rate", "type": "knob", "name": {"de": "Schläge/s", "en": "Beats/s"},
     "tooltip": {"de": "Wie oft das Herz pro Sekunde schlägt.", "en": "How often the heart beats per second."}, "min": 0, "max": 4, "default": 1.25},
    {"id": "width", "type": "knob", "name": {"de": "Pulsbreite", "en": "Pulse width"},
     "tooltip": {"de": "Schmal klingt hart, breit klingt weich.", "en": "Narrow sounds hard, wide sounds soft."}, "min": 0.005, "max": 0.2, "default": 0.035}
  ],
  "formula": "gauss(wrapdist(t * rate, 0.1), width) + 0.7 * gauss(wrapdist(t * rate, 0.32), width * 1.2)",
  "maxFrequencyHz": 400,
  "insert": {"amp": "heartbeat({rate}, {width}) * (gate + (1 - gate) * exp(-t_off * 30))"},
  "preview": {"note": "C2", "slots": [{"role": "amp", "formula": "{call}"}, {"role": "osc", "formula": "sin(tau * ph)"}]},
  "author": "Klirrwerk"
}
```

`waterdrop.sqnblock` (nur die Tonhöhenkurve der Vorlage; `12 * log2(…)` rechnet ein Frequenzverhältnis in Halbtöne um):

```json
{
  "format": "sqn-block", "formatVersion": 1, "languageVersion": 1,
  "id": "waterdrop", "version": 1,
  "name": {"de": "Wassertropfen", "en": "Water drop"},
  "tooltip": {"de": "Die Tonhöhe steigt schnell an, wie bei einem Tropfen ins Wasser.", "en": "The pitch rises quickly, like a drop falling into water."},
  "category": "template",
  "roles": ["pitch"],
  "params": [
    {"id": "rise", "type": "knob", "name": {"de": "Steigtempo", "en": "Rise speed"},
     "tooltip": {"de": "Höher heißt: der Ton klettert schneller.", "en": "Higher means the tone climbs faster."}, "min": 0, "max": 40, "default": 6}
  ],
  "formula": "12 * log2(1 + rise * t)",
  "maxFrequencyHz": 20,
  "preview": {"note": "C5", "slots": [
    {"role": "pitch", "formula": "{call}"},
    {"role": "amp", "formula": "min(t * 400, 1) * exp(-t * 9) * (gate + (1 - gate) * exp(-t_off * 30))"},
    {"role": "osc", "formula": "sin(tau * ph)", "pitchSource": 1}
  ]},
  "author": "Klirrwerk"
}
```

`softclip.sqnblock` (aus der Vorlage „Distortion“; das Teilen durch `tanh(drive)` hält die Lautstärke gleich):

```json
{
  "format": "sqn-block", "formatVersion": 1, "languageVersion": 1,
  "id": "softclip", "version": 1,
  "name": {"de": "Weiche Verzerrung", "en": "Soft clip"},
  "tooltip": {"de": "Macht den Klang dicker und rauer, ohne ihn viel lauter zu machen.", "en": "Makes the sound thicker and rougher without making it much louder."},
  "category": "template",
  "roles": ["shaper"],
  "params": [
    {"id": "input", "type": "signal", "signal": "x"},
    {"id": "drive", "type": "knob", "name": {"de": "Drive", "en": "Drive"},
     "tooltip": {"de": "Wie stark verzerrt wird.", "en": "How hard the sound is driven."}, "min": 0.1, "max": 30, "default": 6}
  ],
  "formula": "tanh(drive * input) / tanh(drive)",
  "maxFrequencyHz": 20000,
  "nonlinearity": "strong",
  "insert": {"shaper": "softclip(x, {drive})"},
  "preview": {"note": "C2", "slots": [
    {"role": "amp", "formula": "min(t * 300, 1) * (gate + (1 - gate) * exp(-t_off * 30))"},
    {"role": "osc", "formula": "sin(tau * ph)"},
    {"role": "shaper", "formula": "{call}"}
  ]},
  "author": "Klirrwerk"
}
```

## 13. Entscheidungen (Maxx, 23.12.2026)

Alle Fragen sind **wie empfohlen** entschieden. Die Tabelle zeigt, was zur Wahl stand und warum.

| Nr. | Frage | Möglichkeiten | Entschieden und Grund |
| --- | --- | --- | --- |
| F1 | Wie bleibt ein Patch stabil, wenn sich ein Baustein ändert? | (a) Kopie im Patch; (b) nur Name und Version, alte Versionen bleiben für immer im Plugin; (c) Aufruf beim Einsetzen als Text auflösen | (a). Funktioniert auch mit eigenen Bausteinen auf fremden Rechnern. (b) versagt dort. (c) braucht kein Format 4, widerspricht aber „Aufruf wie eine Funktion“ |
| F2 | Darf ein Baustein mehrere Slots füllen? | (a) nein, das sind Patches und Vorlagen; (b) ja; (c) nein, aber ganze Klänge stehen in derselben Bibliothek | (c). Ein Funktionsaufruf liefert eine Zahl, und für ganze Klänge gibt es das Patch-Format schon. Eine gemeinsame Liste, damit niemand an zwei Orten sucht |
| F3 | Kategorien | (a) die sechs aus dem Science-Pack; (b) zusätzlich `distortion`, `modulation`; (c) freier Text | (a), später erweitern. Freier Text ergibt „Chaos“, „chaos“ und „Chaotisch“ |
| F4 | Wie wird Verzerrung deklariert? | (a) `none`/`strong`; (b) Zahl „Grad“; (c) weglassen | (a). `tanh` hat keinen endlichen Grad, und der Prüfer erkennt Verzerrer schon selbst |
| F5 | Darf ein Baustein andere Bausteine aufrufen? | (a) nein; (b) ja, ohne Kreise | (a) für Version 1. Lässt sich später öffnen, ohne alte Dateien zu brechen |
| F6 | „Hat Gedächtnis“ als Feld in der Datei? | (a) berechnet; (b) Pflichtfeld, das geprüft wird | (a). Kein Feld, das falsch sein kann. Weicht vom Wortlaut in `PLAN.md` ab |
| F7 | Sprache der Regler-Namen im Patch | (a) Sprache der Oberfläche beim Einsetzen; (b) immer Englisch; (c) beide speichern | (a). Regler-Namen sind heute ein einziger Text. (c) änderte das Patch-Format |
| F8 | Einsetzen ersetzt oder ergänzt die Formel? | (a) ersetzen, Rückgängig hilft; (b) an der Schreibmarke einfügen; (c) beides | (c): Klick in der Bibliothek ersetzt, Vervollständigung im Editor fügt den Aufruf an der Schreibmarke ein |
| F9 | Zwei Versionen desselben Bausteins in einem Patch? | (a) nein; (b) ja, `heartbeat@2` | (a). Sonst bedeutet derselbe Name zweierlei |
| F10 | Lizenz der mitgelieferten Bausteine | (a) AGPLv3 wie der Code; (b) freier (CC0); (c) wie die Preset-Bank | (b). Sonst ist unklar, ob ein Preset eines Nutzers mit kopierter Formel frei nutzbar ist. **Offen:** Prüfung durch eine Rechtsberatung vor der ersten Veröffentlichung |

## 14. Widersprüche und Lücken

- **Chaos, Primzahlen, Collatz, bandbegrenzte Wellen und Rauschen lassen sich nicht als Baustein-Datei schreiben.** Die Sprache hat keine Schleifen, keine Tabellen und keinen eigenen Zustand außer vier Operatoren. `PLAN.md` will sie trotzdem als Daten. Sie brauchen zuerst neue eingebaute Operatoren (Sprachversion 2). Siehe `PLAN-phase3.md`.
- `noise()` steht im Produzenten-Review unter „Muss in Version 1“, fehlt aber in Sprache und Code.
- Die Formelsprache erlaubt Bausteine schon in der Funktionstabelle. Parser und Katalog kennen sie noch nicht.
- **Stand 29.12.2026:** Die Punkte oben sind der Stand vom 23.12.2026. Sprachversion 2 ist gebaut (darunter `noise()` und bandbegrenzte Wellen), und Parser und Bibliothek kennen Bausteine.
