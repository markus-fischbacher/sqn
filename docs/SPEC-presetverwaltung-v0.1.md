# Spezifikation Preset-Verwaltung v0.1

**Status: Freigegeben von Maxx am 23.12.2026.** Dokument-Version 0.1, 23.12.2026. Gilt für Plugin (VST3, AU) und Standalone-App auf macOS Apple Silicon. Windows ist zurückgestellt (19.12.2026). Phase 3 lief ab dem 23.12.2026 und ist seit dem 25.12.2026 abgeschlossen (`PLAN-phase3.md`; beim Abschluss waren die Handtests dazu in Live und Logic nicht getestet).

Was mit **(entschieden Vx)** oder **(entschieden K1)** markiert ist, hat Maxx am 23.12.2026 entschieden. Frage, Möglichkeiten und Grund stehen am Ende unter „Entscheidungen“. Alles andere folgt aus `PLAN.md`, `PLAN-phase3.md`, den Entscheidungen vom 23.12.2026 oder freigegebenen Specs. Angaben zum Code sind mit Datei und Zeile belegt (Stand des Zweigs `docs/phase3-draft`; JUCE 9.0.7). Was eine DAW tut, lässt sich daraus nicht ablesen: Solche Aussagen heißen **Annahme** und haben einen Handtest in Abschnitt 13.

## 1. Was schon entschieden ist

| Thema | Entscheidung |
| --- | --- |
| Kategorie und Favoriten | Kategorie ist ein festes Tag nach Instrumenttyp, Favoriten stehen in einer Benutzerdatei. Dafür keine neuen Patch-Felder |
| Tags | Feste Liste, die Oberfläche übersetzt sie |
| Beschreibung | `meta.description` nur Englisch |
| Werks-Presets | Behalten ihre Baustein-Kopien, nie automatisch aktualisiert |
| Bank | 30 Presets bis M3, 100 bis zum Release, alle −18 LUFS, AGPLv3 wie der Code (Entscheidung Maxx, 24.12.2026) |
| DAW | Die Preset-Liste ist auch in der DAW-eigenen Auswahl sichtbar |
| Würfel | Das Herz speichert ein Benutzer-Preset |
| Sicherheit | Dateien sind nicht vertrauenswürdig, kein Netzwerk |

## 2. Drei Dinge, drei Orte

Ein **Preset** ist eine `.sqnpatch`-Datei, die man als fertigen Klang spielt. Es gibt kein zweites Format (`SPEC-patchformat`, Abschnitt 1).

| Was | Wo Du es findest | Herkunft | Woher Name, Tooltip, Kategorie |
| --- | --- | --- | --- |
| **Preset** (zum Spielen) | Preset-Browser | Werks-Presets (`presets/factory`, eingebettet) und Dein Ordner | `name`, `meta.description`, `meta.tags` |
| **Baustein** (eine Formel) | Bibliothek | `.sqnblock` | die Baustein-Datei |
| **Ganzer Klang** (Lehrbeispiel aus mehreren Slots) | Bibliothek, dieselbe Liste | `presets/templates` und neue wie Shepard oder Doppler | Begleitdatei, siehe unten |

Die Regel für Dich: **Zum Spielen in den Preset-Browser, zum Bauen und Lernen in die Bibliothek.** Vorlagen und ganze Klänge erscheinen deshalb nicht im Preset-Browser **(entschieden V1)**. Sonst stünde „Herzschlag“ zweimal da. Die Vorlagen-Auswahl beim leeren Start bleibt wie freigegeben, sie ist nur ein zweiter Eingang zu denselben Dateien. Die vier Instrumente darin (Kick, Bass, Pad, Arp) sind Werks-Presets. „Leer“ ist eine Vorlage und kein ganzer Klang in der Bibliothek.

**Tooltip und Kategorie eines ganzen Klangs** (diese Frage gibt `SPEC-bausteine`, Abschnitt 1, hierher): Bausteine brauchen den Tooltip in Deutsch und Englisch, ein Patch hat aber nur eine englische Beschreibung. Deshalb steht neben den Patches **eine** Begleitdatei `presets/templates/sounds.json` **(entschieden V2)** mit je Eintrag: `id` (Dateiname ohne Endung), `name` (de, en), `tooltip` (de, en, höchstens 80 Zeichen), `category` (ein Wert aus der Baustein-Liste `template`, `chaos`, `physics`, `sequence`, `rhythm`, `fractal`). Das Patch-Format bleibt unverändert. Die Texte der Vorlagen ziehen von `texts.json` dorthin, damit es eine Quelle bleibt. Ein Test verlangt für jeden ganzen Klang einen vollständigen Eintrag und eine Referenz-Wiedergabe. Die Bibliothek liest die Rollen aus den Slots des Patches.

**So gebaut (23.12.2026):** `sounds.json` ist die einzige Quelle für Name, Tooltip und Kategorie, auch für die Hilfeseiten. Ganze Klänge, die keine Start-Vorlagen sind, stehen in `SQN_LIBRARY_SOUNDS` (`core/CMakeLists.txt`) und sind nur in der Bibliothek; die Start-Auswahl bleibt. Je Eintrag sind zwei Angaben für „Anhören“ möglich: `note` (MIDI-Nummer, sonst 36) und `seconds` (gehaltene Dauer, sonst 2). Kandidaten haben ihre eigene Datei `presets/templates/draft/sounds.json`; aus den `draft/`-Ordnern kommt nichts ins Plugin.

Eigene ganze Klänge gibt es in Version 1 nicht: Was Du selbst speicherst, ist ein Preset.

## 3. Kategorien und Tags

Gespeichert wird immer die **Kennung** (klein, ASCII, englisch) in `meta.tags`. Die Oberfläche übersetzt sie. **Warum:** Ein Preset bleibt in beiden Sprachen auffindbar, und „dunkel“, „Dunkel“ und „dark“ stehen nie nebeneinander.

**Kategorien (entschieden V3).** Jedes Preset hat genau eine. Die Reihenfolge der Tabelle ist auch der Vorrang.

| Kennung | Deutsch | Englisch |
| --- | --- | --- |
| `kick` | Kick | Kick |
| `percussion` | Percussion | Percussion |
| `bass` | Bass | Bass |
| `lead` | Melodie | Lead |
| `arp` | Arpeggio | Arp |
| `stab` | Stab | Stab |
| `pad` | Fläche | Pad |
| `fx` | Effekt-Klang | FX |

**Weitere Tags (entschieden V4),** beliebig viele:

| Gruppe | Kennungen (Deutsch / Englisch) |
| --- | --- |
| Genre | `techno` (Techno), `house` (House), `trance` (Trance), `dnb` (Drum & Bass), `dubstep` (Dubstep), `ambient` (Ambient) |
| Stimmung | `dark` (dunkel / dark), `bright` (hell / bright), `soft` (weich / soft), `hard` (hart / hard), `warm` (warm / warm) |
| Art | `sequence` (Sequenz / sequence), `pluck` (gezupft / pluck), `sustained` (gehalten / sustained) |

Regeln:

- Stehen mehrere Kategorie-Tags in einem Preset, zählt das erste in der Vorrang-Reihenfolge, die übrigen wirken wie normale Tags. So wird der Kick (`percussion`, `kick`) zur Kategorie Kick.
- Ohne Kategorie-Tag steht ein Preset unter „Ohne Kategorie“ (en „Uncategorised“).
- Unbekannte Tags (von Hand geschrieben oder aus neuerer Version) bleiben beim Speichern erhalten, werden in den Details roh angezeigt und von der Suche gefunden, aber nicht als Filter angeboten.
- Die Grenzen des Formats gelten: höchstens 16 Tags zu je 32 Zeichen (`core/include/sqn/document.h:137-138`).
- Die Liste ist eine Datei im Kern (eine Quelle für Oberfläche, Würfel und MCP). Kennungen werden nie umbenannt oder wiederverwendet.

### 3a. Namen von Macros und Reglern (25.12.2026)

**Entschieden (Maxx):** Die Namen in den mitgelieferten Klängen bleiben so, wie sie sind (deutsch). Die englische Oberfläche zeigt englische.

**Entschieden (Maxx, 25.12.2026):** „Ausklang“ heißt englisch **„Tail“** (nicht „Decay“: Das Macro steuert je nach Klang auch das Ausklingen nach dem Loslassen). Die Parameternamen für die DAW **bleiben deutsch**. Die übrige Wortliste ist so freigegeben.

- **Die Datei bleibt unverändert.** Gespeichert ist ein Name je Macro und Regler, ohne neues Feld. Eine feste Wortliste im Kern (`core/include/sqn/param_names.h`, wie die Tag-Liste) ordnet jedem mitgelieferten deutschen Namen ein englisches Wort zu (höchstens 14 Zeichen). **Warum:** Bytes und Prüfsummen der Presets bleiben gleich, ältere Versionen lesen die Dateien wie bisher.
- **Nur die Anzeige übersetzt, und nur ins Englische.** Die deutsche Oberfläche zeigt immer den gespeicherten Namen. Ein Name, der nicht in der Liste steht, erscheint in beiden Sprachen wie getippt. Die Nummer, die ein zweiter Baustein derselben Art anhängt, bleibt („Glanz 2“ wird „Shine 2“). Wörter, die es auch im Englischen gibt (Tempo, Drive, Filter), bleiben unverändert.
- **Umbenennen:** Das Eingabefeld beginnt mit dem angezeigten Namen. Bleibt er unverändert, wird nichts gespeichert und der Klang gilt nicht als geändert. Was Du tippst, wird so gespeichert.
- **Grenze:** Tippst Du selbst ein deutsches Wort aus der Liste (zum Beispiel „Biss“) und stellst auf Englisch, siehst Du das englische Wort („Bite“). Gespeichert bleibt Dein Wort, und die Bedeutung ist dieselbe. Ob ein Name von Dir oder aus dem Werk stammt, wird bewusst nicht gespeichert.
- **Nicht übersetzt:** die Parameternamen, die die DAW bekommt (sie bleiben beim gespeicherten Namen, weil Hosts sie merken und die Sprache je Rechner umstellbar ist), Dateien, Diagnose und die Suche (sie durchsucht keine Regler-Namen).
- **Neue Namen:** `sqn_param_names_tests` sammelt alle Namen aus Werks-Presets, Vorlagen, ganzen Klängen, Würfel-Rezepten und eingebauten Bausteinen und schlägt fehl, wenn einer in der Liste fehlt. Slot-, Morph- und XY-Namen haben die mitgelieferten Klänge keine; bekäme einer welche, schlägt der Test ebenfalls fehl.

**Heutige Dateien:**

| Datei | Tags heute | Ergebnis |
| --- | --- | --- |
| `factory/kick` | `percussion`, `kick` | Kategorie Kick |
| `factory/bass` | `bass` | Kategorie Bass |
| `factory/pad` | `pad` | Kategorie Fläche |
| `factory/arp` | `arp`, `sequence` | Kategorie Arpeggio, Tag Sequenz |
| `factory/init` | `init` | keine Kategorie, kein Listeneintrag: erreichbar über „Initialisieren“ **(entschieden V5)** |
| die 95 Presets der Bank (`factory/bank.json`, 30 seit 25.12.2026, 65 seit 28.12.2026) | genau eine Kategorie, dazu Genre, Stimmung, Art | Kategorie und Tags aus der Liste oben |
| `templates/*` | `template` | keine Presets (Abschnitt 2), `template` bleibt nur Kennzeichen |

### 3b. Marke „von KI“ (26.12.2026)

**Freigegeben von Maxx am 26.12.2026**, das Aussehen ist noch abzunehmen.

- Die Marke ist die reservierte Tag-Kennung `ai` (Deutsch „von KI“, Englisch „by AI“), in derselben Liste wie die anderen, aber keine gewöhnliche Art: Sie steht weder im Filter „Tags“ noch in den Tags, die eine KI wählen kann. **Warum ein Tag:** Das Dateiformat bleibt, und ältere Versionen behalten unbekannte Tags beim Speichern und zeigen `ai` roh an.
- **Gesetzt wird sie nur von SQN**, bei jedem Speichern über den KI-Zugriff. Speichern von Hand setzt sie nie.
- **Sie bleibt**, wenn Du so ein Preset lädst, änderst und unter neuem Namen speicherst: Der Klang stammt von der KI. Im Dialog „Speichern unter“ kannst Du sie abwählen; der Knopf dafür steht nur dort, wo der Klang die Marke hat. „Neu würfeln“ und „Initialisieren“ beginnen ohne sie, „Mutieren“ behält sie.
- **Browser:** Gibt es mindestens ein Preset mit Marke, steht neben „Tags“ der Knopf **„von KI“**; er zeigt nur diese. Ohne ein solches Preset fehlt der Knopf, und ein vorher gewählter Filter wirkt nicht. In den Details steht die Marke in der Zeile mit Kategorie und Herkunft.
- Sind schon 16 Tags belegt, weicht der letzte, der keine Kategorie ist.
- Die Werks-Presets tragen die Marke nicht (Stand 29.12.2026).
- Eine Datei, die schon vorher von Hand den Tag `ai` trug, gilt ab jetzt als markiert. Dateien werden dafür nie umgeschrieben.

## 4. Benutzerordner

Ordner: `~/Library/Klirrwerk/SQN/Presets/`, neben `Themes/`. Der Elternordner kommt aus `UserSettings::folder()` (`src/plugin/UserSettings.cpp:5-10`), `SQN_USER_DIR` ersetzt ihn (Tests).

```
~/Library/Klirrwerk/SQN/
  settings.xml
  favourites.json
  Presets/
    Mein Bass.sqnpatch
  Themes/
```

- Nur `*.sqnpatch` direkt in `Presets/`, keine Unterordner. Dateien mit `_` oder `.` am Anfang werden ignoriert. **Warum:** dieselbe Regel wie bei Themes, und Kategorien sind Tags, nicht Ordner.
- Angelegt wird der Ordner beim ersten Speichern oder bei „Ordner öffnen“, mit einer `README.txt`.
- Werks-Presets sind in das Programm eingebettet (`core/CMakeLists.txt:68-79`) und damit schreibgeschützt. Ein Update überschreibt nie Deine Dateien.

**Grenzen (entschieden V6):** höchstens 1 MiB je Datei (gilt schon, `core/include/sqn/patch_file.h`, `kMaxPatchFileBytes`), höchstens 2000 Dateien. Darüber zeigt der Browser „2000 von N gelesen“ (Auswahl: erste nach Dateiname).

**Kaputte und riesige Dateien:**

- Die Größe wird vor dem Lesen geprüft, und gelesen werden höchstens 1 MiB plus 1 Byte. **Warum:** Eine Datei kann zwischen Prüfen und Lesen wachsen.
- Gelesen wird mit `parsePatch` (streng, ohne Ausnahmen). Eine abgelehnte Datei steht nicht in der Liste, sondern in einem Bereich „Nicht lesbar (n)“ mit Dateiname und Fehler-ID. SQN ändert oder löscht sie nie.
- Ein Preset mit Formelfehler ist lesbar, steht in der Liste und zeigt nach dem Laden den Fehler am Slot.
- Alle Texte aus Dateien sind Daten: Steuerzeichen entfernen, nur als reiner Text zeichnen, nie als Link oder Befehl.
- Symbolischen Links zu Ordnern wird nicht gefolgt.

**Favoriten:** `favourites.json` enthält nur eine Versionsnummer und eine Liste von Schlüsseln: `factory:<id>` oder `user:<Dateiname>`. Schreiben heißt: neu lesen, ändern, atomar ersetzen. So verliert eine zweite Instanz nichts, was die erste gerade gespeichert hat. Ist die Datei unlesbar, wird sie vor dem ersten Schreiben in `favourites.bad.json` umbenannt, nicht überschrieben. Schlüssel ohne Datei bleiben stehen (die Datei kann zurückkommen). **So gebaut (Stand 29.12.2026):** Beim Schreiben sperrt SQN die leere Datei `favourites.lock` daneben, damit auch zwei Programme nacheinander schreiben. Gibt es `favourites.bad.json` schon, heißt die nächste Sicherung `favourites.bad.2.json` und so weiter.

**Änderungen von außen:** Solange der Browser offen ist, prüft SQN den Ordner etwa einmal je Sekunde (Name, Größe, Zeitstempel), wie beim Theme-Manager. Beim Öffnen wird immer geprüft. Verschwindet oder ändert sich die Datei des gerade geladenen Presets, bleibt der Klang unverändert. Der Name bekommt die Marke „geändert“, und Speichern fragt nach, statt still die fremde Änderung zu überschreiben.

## 5. Browser

Der Preset-Name in der Kopfzeile öffnet den Browser als Ebene über dem ganzen Editor (wie Hilfe und Vorlagen-Auswahl). Er ersetzt das heutige Menü (`src/plugin/PluginEditor.cpp:1338-1349`) und ist in Einfach- und Experten-Ansicht derselbe.

**Kopfzeile:** `◀` Preset-Name `▶`. Bei 800×500 ist für den Namensknopf heute 120 Punkte Platz (`PluginEditor.cpp:356`). Die Pfeile sind je mindestens 18 Punkte breit, der Name wird gekürzt, der Tooltip zeigt ihn ganz. Ob die Pfeile ohne Verschieben anderer Elemente passen, entscheidet der Layout-Test.

**So gebaut (Stand 29.12.2026):** Die Pfeile (je 18 Punkte) sitzen innerhalb des Platzes für den Preset-Namen, sonst verschiebt sich nichts. Der Platz ist zusammen mit den Pfeilen 120 Punkte unter 960×600, 128 Punkte ab 960×600 und 190 Punkte ab 1200 Punkten Breite.

**Aufbau bei 800×500 (entschieden V7):**

```
Suche [                    ]   [♥ nur Favoriten]   [Alle | Werk | Eigene]   [×]
Kategorie: Alle Kick Percussion Bass Melodie Arp Stab Fläche FX
Tags:      [▾ 2 gewählt]
+-----------------------------------+------------------------------+
| ♥ Name              Kategorie     | Name, Autor, Tags            |
|   ...  (mindestens 10 Zeilen)     | Beschreibung (englisch)      |
+-----------------------------------+------------------------------+
[Initialisieren] [Speichern] [Speichern unter …] [Mehr ▾]
```

„Mehr“ enthält: Umbenennen, In den Papierkorb, Ordner öffnen, Importieren, Als Datei exportieren, Patch-Datei laden, Vorlagen und ganze Klänge.

**So gebaut (Stand 29.12.2026):** Oben stehen außerdem der Titel „Presets“ und der Knopf „?“ (Hilfe). Unten stehen neben den gezeigten Knöpfen „Zurück zum Original“, „A“, „B“ und der Kopier-Knopf („A → B“ bzw. „B → A“), unter den Details „Als Favorit merken“ bzw. „Favorit entfernen“. Der letzte Eintrag in „Mehr“ heißt „Vorlagen und Instrumente …“ und öffnet die Start-Auswahl. In der Experten-Ansicht folgt „Bibliothek …“, dort stehen die ganzen Klänge.

**Liste und Suche:**

- Sortiert nach Kategorie (Reihenfolge aus Abschnitt 3), darin nach Name ohne Groß/Klein. Werks- und eigene Presets stehen gemischt, eigene tragen eine Marke (Form, nicht nur Farbe).
- Suche in Name, Autor, Beschreibung und Tags (Kennung, deutsches und englisches Wort). Groß/Klein und Umlaut-Punkte zählen nicht. Mehrere Wörter müssen alle vorkommen. Formeltext wird nicht durchsucht. Die Fundstellen sind in Name, Kategorie und Details markiert (Wunsch Maxx, 27.12.2026). Steht ein Wort nicht im Namen, nennt die Zeile die Stelle dahinter: Tag, Autor oder ein Stück der Beschreibung.
- Filter wirken zusammen: genau eine Kategorie oder „Alle“, mehrere Tags (alle müssen passen), Favoriten, Herkunft. Suche und Filter gelten, bis das Plugin-Fenster schließt, und stehen nicht im Patch.
- Ein Klick oder Enter lädt. Der Browser bleibt offen, damit man durchhören kann. Ein Doppelklick lädt und schließt ihn (Maxx, 27.12.2026). Kein Anhören beim Überfahren.
- **Vor und Zurück** gehen durch die gerade gefilterte Liste und springen am Ende an den Anfang. Ist das geladene Preset nicht darin, gilt der erste Eintrag.

**Tastatur:** Pfeil auf/ab wählt und lädt (Maxx, 27.12.2026; vorher lud erst Enter), bei gehaltener Taste erst nach 0,12 s Ruhe, damit nicht jede Zeile ein Undo-Schritt wird. Enter lädt sofort, Esc schließt, Cmd+F setzt in die Suche, Tab wandert durch die Bedienelemente. Tasten wirken nur, wenn das Plugin den Fokus hat. In der App behält das Suchfeld seine Tasten, die Computertastatur spielt dann keine Töne (freigegebene Regel für Textfelder).

**Marke „geändert“:** Sternchen hinter dem Namen plus Tooltip. SQN merkt sich beim Laden oder Speichern eine Kopie als **Original**. Die Marke steht, wenn sich der Patch nach einem Befehl, Rückgängig oder Wiederholen davon unterscheidet, und geht weg, wenn er wieder gleich ist. Werte, die nur die DAW-Automation bewegt (`Cause::Host`), setzen die Marke nicht.

**Ungespeicherte Änderungen beim Preset-Wechsel (entschieden V8):** kein Dialog. Der Wechsel ist ein Rückgängig-Schritt (freigegeben in `SPEC-oberflaeche`, Abschnitt 3), ein `SetPatch` wie heute (`PluginEditor.cpp:1363`). Die Statuszeile sagt: „Änderungen verworfen, Rückgängig holt sie zurück.“ Grenze, die die Hilfe nennen muss: Der Verlauf (200 Schritte, `core/include/sqn/session.h`) geht beim Schließen des Projekts oder der App verloren.

## 6. Original, A/B, Initialisieren

- **Zurück zum Original:** setzt per `SetPatch` das Original ein, ein Rückgängig-Schritt. Nur aktiv, wenn die Marke steht.
- **A/B (entschieden V9):** zwei Plätze je Instanz, nur im Speicher. Beim Start sind A und B gleich. Umschalten merkt den aktuellen Stand im verlassenen Platz (mit Name und Original) und lädt den anderen als `SetPatch`. „A nach B kopieren“ gleicht an. Das DAW-Projekt speichert nur den hörbaren Stand.
- **Initialisieren:** lädt `factory/init` (derselbe Klang wie eine neue Instanz) als `SetPatch`, ohne Rückfrage. Ergebnis hat keinen Ursprung: „Speichern“ wird zu „Speichern unter“.

**Nach dem Neuladen eines Projekts** ist nur der Patch da: `getStateInformation` schreibt genau die Patch-Bytes (`src/plugin/PluginProcessor.cpp:574-579`). Ursprung, Original und A/B fehlen. **(entschieden V10)** Trägt der geladene Zustand den Namen genau eines Presets, ist dieses der Ursprung. Original ist dann die Datei, die Marke ergibt sich aus dem Vergleich. Sonst ist der geladene Stand das Original und hat keinen Ursprung. **Ergänzt (Stand 29.12.2026):** Seit Phase 4 kann der Zustand hinter den Patch-Feldern zusätzlich den Vermerk `ai_unreleased` tragen: Der Klang stammt von der KI und ist noch nicht behalten (`SPEC-mcp`). Am Klang ändert der Vermerk nichts, und Preset-Dateien bekommen ihn nicht.

## 7. Speichern, Umbenennen, Löschen

Oberster Grundsatz: **SQN verliert nie eine Datei von Dir.**

| Aktion | Regel |
| --- | --- |
| Speichern | Nur bei eigenem Preset mit Ursprung. Bei Werks-Preset oder ohne Ursprung öffnet sich „Speichern unter“ |
| Speichern unter | Dialog in der Plugin-Ebene: Name, Kategorie, Tags, Autor, Beschreibung. Ziel ist immer `Presets/` |
| Überschreiben eines anderen Presets | Rückfrage mit beiden Namen. Die alte Datei geht vorher in den Papierkorb **(entschieden V11)** |
| Umbenennen | Nur eigene. Ändert `name` und Dateiname, zieht den Favoriten-Schlüssel mit |
| Löschen | Nur eigene, mit Rückfrage, `File::moveToTrash` (auf dem Mac `trashItemAtURL`, `juce_Files_mac.mm:294-306`). Schlägt das fehl, wird **nicht** gelöscht |
| Export, Import | „Als Datei exportieren“ und „Patch-Datei laden“ bleiben wie heute, mit freier Ortswahl |

- **Unbekannte Felder (Maxx, 24.12.2026):** Hat die Datei Felder, die diese Version nicht kennt (`SQN-F015`), legt „Speichern“ sie erst in den Papierkorb, wie „Umbenennen“. Geht das nicht, wird nichts überschrieben (`SQN-R005`). Ohne unbekannte Felder wird wie bisher ersetzt. **Warum:** Die neue Datei enthält diese Felder nicht.
- **Atomar schreiben:** in eine versteckte Zwischendatei im Zielordner, Länge prüfen, dann ersetzen. So macht es `savePatchFile` schon (`PluginEditor.cpp:1427-1443`). Bei voller Platte bleibt die alte Datei ganz.
- Gespeichert wird `serializePatch(document())`, nicht `Session::save()`. **Warum:** Nach einem abgelehnten Zustand liefert `save()` absichtlich die alten, nicht geladenen Bytes (`session.h`, `save()`). Die gehören ins DAW-Projekt, nicht in ein neues Preset.
- **Name:** 1 bis 64 Zeichen (Patch-Format). Verboten sind `/ \ :`, Steuerzeichen, `_` oder `.` am Anfang und die Gerätenamen von Windows (`CON`, `PRN`, `AUX`, `NUL`, `COM0`–`COM9`, `LPT0`–`LPT9`, auch mit Endung), auf allen Systemen, damit ein Preset überall eine Datei sein kann (24.12.2026). Geladen wird eine vorhandene Datei mit so einem Namen weiterhin. Dateiname ist Name plus `.sqnpatch`. Ist er für das Dateisystem zu lang, lehnt der Dialog ihn ab.
- **Doppelte Namen (entschieden V12):** Namen sind über Werk und Eigene eindeutig, ohne Groß/Klein und unabhängig von der Unicode-Schreibweise. Beim Speichern wird die nächste freie Nummer vorgeschlagen („Bass 2“). Kommen Doppelte von außen, erscheinen beide, mit Dateiname in den Details.
- Verschiebt oder ändert jemand die Datei von außen, gilt Abschnitt 4: nachfragen.
- **Würfel-Herz:** speichert ohne Dialog als neues Preset „Würfel <Typ> <Seed>“, Kategorie aus dem Würfel-Typ, Favorit gesetzt **(entschieden V13)**. Nie überschreibend: Ist der Name vergeben (zum Beispiel nach zwei Mutationen mit demselben Seed), kommt eine Nummer dazu (V12). Vorhandene Kategorie-Tags werden durch den Typ ersetzt, die übrigen Tags bleiben, damit das Preset genau eine Kategorie hat. Ein zweites Herz auf denselben, unveränderten Wurf legt nichts Neues an (`SPEC-wuerfel`, W14).
- **Lizenzfeld:** `meta.licence` eines Werks-Presets wird beim „Speichern unter“ übernommen **(entschieden V14)**.

**Rückgängig und Dateien:** Rückgängig betrifft den Patch, nie Dateien. Speichern, Umbenennen und Löschen sind kein Rückgängig-Schritt. Dafür gibt es Rückfrage und Papierkorb.

## 8. Import per Drag-and-Drop

- Ziel ist das ganze Plugin- oder App-Fenster, angenommen werden nur `.sqnpatch`-Dateien.
- Jede Datei wird wie in Abschnitt 4 geprüft, dann in `Presets/` **kopiert**. Das Original bleibt. Nie überschreiben: bei Namensgleichheit kommt eine Nummer dazu. Eine byte-gleiche vorhandene Datei wird nicht doppelt angelegt.
- Genau eine Datei wird danach geladen, mehrere werden nur importiert. Die Meldung nennt: importiert n, abgelehnt m (mit Grund).
- Höchstens 100 Dateien je Zug, Ordner werden abgelehnt.
- **Annahme:** Live und Logic reichen Dateien aus dem Finder an das Plugin-Fenster durch (Test H5). Der Knopf „Importieren“ mit Dateiauswahl geht in jedem Fall.

## 9. Threads und Laden beim Spielen

- Ein Dienst `PresetLibrary` (Kern, ohne JUCE-Oberfläche) liest den Ordner auf einem **Hintergrund-Thread** und übergibt der Oberfläche eine unveränderliche Liste. Der Audio-Thread liest nie Dateien und kennt die Liste nicht. Beim Konstruieren des Plugins wird nichts gelesen (DAW-Scan).
- Werks-Presets werden einmal eingelesen und sind sofort da. Eigene dürfen später erscheinen („wird gelesen …“).
- Geladen (parsen, `SetPatch`, kompilieren) wird auf dem Message-Thread. `Session` ist nicht für andere Threads gebaut.
- Schreiben (Speichern, Import) läuft auf demselben Hintergrund-Thread. Das Ergebnis kommt als Meldung zurück.

### 9.1 Gehaltene Noten beim Wechsel eines ganzen Patches (entschieden K1)

Diese Regel steht nur hier. Die Würfel-Spec verweist darauf.

**Ein ganzer Patch wechselt** beim Laden eines Presets (Browser, Vor und Zurück, DAW-Programm, Datei), einer Vorlage oder eines ganzen Klangs, bei A/B, „Zurück zum Original“, Initialisieren, bei jedem Wurf (Neu würfeln, Mutieren, voriger und nächster Wurf) und bei Rückgängig und Wiederholen dieser Schritte.

| Was | Was passiert |
| --- | --- |
| Klingende Stimmen, auch ausklingende | blenden in etwa 10 ms aus |
| Gehaltene Tasten | starten mit dem neuen Patch neu, wie neu angeschlagen mit derselben Anschlagstärke. Es gelten Stimmen-Modus und Stimmenzahl des neuen Patches (bei Mono klingt die zuletzt gedrückte Taste) |
| Hall- und Delay-Fahnen | klingen weiter (`SPEC-effekte`, Abschnitt 5) |

**Warum:** Immer hört man, was angezeigt wird. Ohne die Regel spielt eine gehaltene Note den alten Klang weiter, liest dabei aber schon die neuen Reglerwerte und kann plötzlich laut oder schräg klingen.

**Reglerwerte:** Die alten Stimmen während der 10 ms auf ihren alten Werten festzuhalten ist damit nicht nötig. Der Test prüft, dass nichts knackt.

**Formel-Änderungen beim Tippen** bleiben wie heute: Eine gehaltene Note behält ihre alte Formel, neue Anschläge nehmen die neue. Regler- und Macro-Werte gelten weiter für alle Stimmen gemeinsam, also auch für die alte Formel. Eine Sache ändert sich: **Eine neuere Fassung wartet nie auf eine alte Note.** Heute hält die Engine höchstens einen alten Patch, und solange eine Stimme ihn benutzt, bleibt jede weitere Fassung liegen (`core/src/engine.cpp`, `pickUpPatches`). Wer bei gehaltener Note zweimal ändert, hört beim zweiten Mal nichts Neues, auch nicht bei neuen Noten. Diese Wartekette wird behoben. Wie genau, wird beim Bauen festgelegt. **Erledigt (23.12.2026, `PLAN-phase3.md`, Paket 7a):** Formel-Änderungen warten nicht mehr auf alte Noten; die Funktion `pickUpPatches` gibt es nicht mehr.

**Reihenfolge:** Das ist Arbeit im Kern, mit eigenem Test, und kommt **vor** der Würfel-Oberfläche und dem Preset-Browser (`PLAN-phase3.md`, Paket 7a).

**Sustain-Pedal (entschieden, Maxx, 23.12.2026):** Noten, die nur noch das Pedal hält (Taste schon losgelassen), starten ebenfalls mit dem neuen Patch neu und bleiben gehalten, bis das Pedal hochgeht. **Warum:** Auch sonst gilt eine Note mit Pedal als gehalten (`gate` bleibt 1, Formelsprache).

**Automation der DAW:**

- Laden eines Presets schreibt jeden geänderten Host-Parameter als Geste (begin, Wert, end; `PluginProcessor.cpp`, `syncHostFromDocument`). **Annahme:** Steht die Spur auf Schreiben (Latch, Touch), zeichnet die DAW diese Werte auf (Test H6). Die Hilfe sagt das.
- Vorhandene Automation gewinnt, sobald sie den Wert das nächste Mal bewegt. Bis dahin gilt der Wert des Presets (`pollHostParams` reagiert nur auf Änderungen des Host-Werts).
- Die Parameter-IDs bleiben, die Namen folgen dem Preset. Automation auf `k3` steuert nach dem Wechsel also etwas anderes. Stabil gemeint sind nur die Macros. Ein Macro, das einen Regler bindet, gewinnt wie heute.
- Ein Preset bringt **alle** Einstellungen mit, auch Master, Tonart und Stimmung A4. **(entschieden V16)** Master (`master_gain_db`) bleibt beim Preset-Wechsel stehen, alles andere kommt aus dem Preset. Das gilt genauso für A/B, „Zurück zum Original“, Initialisieren und den Würfel-Verlauf (entschieden, Maxx, 23.12.2026). **Warum:** Sonst wirkt beim Vergleichen eine Seite nur deshalb besser, weil sie lauter ist. Nur „Patch-Datei laden“ und Projekt-Laden bringen den eigenen Wert mit, wie heute.

## 10. Die Preset-Auswahl der DAW

**Vor Phase 3:** ein Programm „Default“, Umschalten tut nichts (`src/plugin/PluginProcessor.h:83-87`).

**In JUCE nachgesehen** (`juce_audio_plugin_client`):

| Befund | Stelle |
| --- | --- |
| VST3: eine Programmliste „Factory Presets“, Namen aus `getProgramName` | `_VST3.cpp:449-486` |
| VST3: ab zwei Programmen entsteht ein zusätzlicher, automatisierbarer Parameter „Program“ (ID `prst`), dessen Stufenzahl einmal beim Erzeugen festgelegt wird | `_VST3.cpp:717-731`, `1021-1037` |
| VST3: gespeicherter Wert 0 bis 1 wird mit der Programmzahl in eine Nummer umgerechnet | `_VST3.cpp:1085-1092` |
| VST3: `setCurrentProgram` kommt aus dem Controller, nur wenn sich die Nummer ändert. Der Audio-Weg setzt nur den Parameter | `_VST3.cpp:1042-1046`, `3722-3725`, `1483` |
| VST3: `updateHostDisplay(programChanged)` schreibt den Parameter „Program“ als Geste (also aufzeichenbar) | `_VST3.cpp:1528-1546` |
| AU: Werks-Presets entstehen aus `getNumPrograms` und `getProgramName`, Auswahl ruft `setCurrentProgram` | `_AU_1.mm:1620-1668` |
| Weder VST3 noch AU melden eine **geänderte Liste** (kein `notifyProgramListChange`, kein `kAudioUnitProperty_FactoryPresets`) | Suche ohne Treffer |
| AU: Projekt speichert Preset-Namen und unsere Bytes. Beim Laden wird die Nummer −1, `setCurrentProgram` wird nicht gerufen | `AUBase.cpp:1755`, `1876-1891`, `_AU_1.mm:870-925` |

**Folgen und Regeln:**

- **In der DAW stehen nur Werks-Presets.** Eigene Presets ändern die Liste zur Laufzeit, und das kommt nirgends verlässlich an. Sie sind im SQN-Browser **(entschieden V17)**.
- Die Liste ist für die ganze Lebenszeit einer Instanz unveränderlich. Damit darf `getProgramName` von jedem Thread kommen.
- **Nummern sind für immer:** neue Presets nur hinten, nichts umsortieren oder löschen. Ein zurückgezogenes Preset behält seinen Platz. Ein Test vergleicht die Liste mit einer abgelegten Datei, wie `core/tests/host_param_ids.txt`.
- **Reihenfolge (25.12.2026):** 1 bis 4 sind Kick, Bass, Arp, Pad. Danach folgen die 30 Presets der Bank, nach Kategorie wie im Browser (Abschnitt 3), in der Kategorie in der Reihenfolge von `presets/factory/bank.json` (Programme 5 bis 34). Ab der ersten Beta ist diese Reihenfolge für Hosts eingefroren. Am 28.12.2026 kamen 65 Presets dazu (Programme 35 bis 99), untereinander wieder nach Kategorie, in der Kategorie in der Reihenfolge der Hörmappe (nach Namen). Sie sind in keiner Beta enthalten, die Reihenfolge wird mit der nächsten Veröffentlichung fest. Weitere Presets kommen ans Ende, auch wenn ihre Kategorie weiter vorne steht. Der Browser sortiert unabhängig davon.
- **Mehr als 127 Werks-Presets (Entscheidung Maxx, 28.12.2026, noch nicht gebaut):** Die Bank darf mehr als 127 Werks-Presets haben. Die DAW-Liste bleibt bei 128 Plätzen; Presets ohne Platz darin stehen nur im Preset-Browser von SQN. Stand 29.12.2026: 99 Werks-Presets, 28 Programmplätze sind frei, und `core/tests/preset_test.cpp` verlangt noch weniger als 128.
- **Programm 0 heißt „Aktueller Klang“** (bei anderer Systemsprache als Deutsch „Current sound“) und tut nichts. Es ist auch der Stand nach neuer Instanz und nach dem Laden eines Projekts. **Warum:** Manche Hosts rufen nach dem Laden noch eine Programmwahl auf (**Annahme**, Test H2), die den gespeicherten Klang sonst überschriebe.
- **Feste Länge (entschieden V18):** Die Liste hat immer 128 Plätze: Programm 0, danach die Werks-Presets, der Rest ist frei und tut nichts. **Warum:** Wüchse die Liste von 30 auf 100, verschöbe sich bei VST3 die Umrechnung, und eine aufgezeichnete Automation von „Program“ wählte ein anderes Preset. Preis: leere Einträge in der DAW.
- `setCurrentProgram` und `setStateInformation` können von einem anderen Thread kommen. Geladen wird immer auf dem Message-Thread; der Aufrufer wartet darauf höchstens 2 s und kehrt sonst zurück. Das Laden folgt, sobald der Message-Thread frei ist; bis dahin spielt der alte Klang, und Speichern liefert das zuletzt Geladene. **Warum:** Wartet der Host selbst auf den Aufrufer, hingen sonst beide für immer. Eine Programmwahl ist ein `SetPatch` mit denselben Regeln wie im Browser, ein Rückgängig-Schritt.
- Lädt Du in SQN ein Werks-Preset, meldet SQN dessen Nummer (`programChanged`), bei eigenen Presets die 0.
- **(freigegeben von Maxx, 24.12.2026)** Ableton Live merkt sich beim VST3 den Wert von „Program“ selbst und setzt ihn nach dem Wiederherstellen eines Zustands erneut (beobachtet nach Spur duplizieren und beim Öffnen eines Sets). Darum gilt nur beim VST3: Die erste Programmwahl des Hosts kurz nach einem geladenen Zustand (etwa 10 s, bis Du am Klang arbeitest) lädt nichts, wenn der Klang schon so heißt wie dieses Werks-Preset; einen Zustand, den diese Version nicht lesen kann, überschreibt sie nie. **Warum:** Sonst liegt das Werks-Preset über Deinem geänderten Klang. Preis: Wählst Du genau in diesem Moment dasselbe Programm von Hand, passiert beim ersten Mal nichts.
- **(freigegeben von Maxx, 24.12.2026)** Wählt der Host das Programm (VST3), meldet SQN ihm die Nummer nicht noch einmal zurück. **Warum:** Live hält die Rückmeldung für eine Bedienung und schaltet die Automation von „Program“ nach dem ersten Wechsel ab.
- Die DAW hat eigene Ablagen (zum Beispiel `.aupreset` in Logic, `.vstpreset`). Sie enthalten unsere Patch-Bytes und erscheinen nicht im SQN-Browser.

**Was im DAW-Projekt steht:** die Patch-Bytes mit Name, Tags und Beschreibung. Kein Dateipfad. Ein Projekt klingt deshalb auch ohne die Preset-Datei gleich.

**Annahmen zu den Hosts:** Logic zeigt AU-Werks-Presets im Preset-Menü des Plugin-Fensters. Ob und wo Live eine VST3-Programmliste oder AU-Werks-Presets zeigt, ist offen (Test H1). Zeigt Live sie nicht, ist das Gate-Ziel „in der DAW sichtbar“ dort nur über den Parameter „Program“ oder gar nicht erreichbar.

## 11. Standalone-App

- Gleicher Browser, gleicher Ordner. Keine Programmliste einer DAW.
- Die App merkt sich den letzten Patch (`app_patch`, `src/plugin/StandaloneApp.cpp:91-109`). Ursprung nach dem Neustart wie V10.
- Beim Beenden gibt es keine Rückfrage, der Stand bleibt in `app_patch` erhalten.
- MIDI Program Change wählt in Version 1 kein Preset **(entschieden V19)**.

## 12. Fehler-IDs

Neuer Bereich `SQN-R`, Zahlen ab 6000 (`SQN-B` belegt 4000, `SQN-D` des Würfels 5000), eigene Datei `core/errors/errors_presets.json` **(entschieden V20)**. Aufbau wie die anderen Kataloge (Was, Wo, Was tun, de/en, Hilfeseite). Fehler im Dateiinhalt behalten ihre `SQN-F`- und `SQN-C`-IDs.

| Kennung | Fall | Folge |
| --- | --- | --- |
| `SQN-R001` | Ordner nicht anlegbar oder nicht lesbar | Werks-Presets gehen weiter |
| `SQN-R002` | Schreiben fehlgeschlagen (Platte voll, Rechte) | alte Datei unverändert |
| `SQN-R003` | Name ungültig oder zu lang | Dialog bleibt offen |
| `SQN-R004` | Name vergeben | Vorschlag mit Nummer |
| `SQN-R005` | Papierkorb nicht möglich | nichts wird gelöscht |
| `SQN-R006` | Datei wurde von außen geändert oder entfernt | Rückfrage |
| `SQN-R007` | Import abgelehnt (mit `SQN-F`/`C`-ID) | Datei nicht kopiert |
| `SQN-R008` | Zu viele Dateien im Ordner | Hinweis, erste 2000 |
| `SQN-R009` | `favourites.json` unlesbar | gesichert, neu angelegt |

## 13. Tests

**Automatisch:**

- Kern: Kategorie-Vorrang, unbekannte Tags bleiben, jede mitgelieferte Datei nutzt nur Kennungen der Liste und jedes Werks-Preset außer Init hat eine Kategorie. Suche und Filter in beiden Sprachen.
- Dateien: kaputt, leer, riesig, abgeschnitten, 2001 Stück, symbolische Links, doppelte Namen, Umlaute und Leerzeichen im Pfad. Schreiben in einen schreibgeschützten Ordner. Fuzzing für `favourites.json` und Dateinamen.
- „Kein Datenverlust“: nach jeder Aktion aus Abschnitt 7 ist jeder alte Inhalt noch als Datei oder im Test-Papierkorb vorhanden (Papierkorb im Test ersetzbar).
- Oberfläche: 800×500 und 960×600, beide Sprachen, alle Themes, nur Tastatur.
- Engine (K1): fünf Wechsel bei gehaltener Note, jedes Mal ist der neueste Patch hörbar, kein Knackser, Effekt-Fahne klingt weiter (RTSan wie bisher). Dazu: zwei Formel-Änderungen bei gehaltener Note, ein neuer Anschlag spielt die zweite.
- Host: Programmliste gleich der abgelegten Datei, `setCurrentProgram` von fremdem Thread, Zustand laden und dann Programm 0 ändert nichts, pluginval, `auval`, VST3-Validator.

**Von Hand (Live, am Ende Logic):**

| Nr. | Test | Klärt |
| --- | --- | --- |
| H1 | Plugin als VST3 und AU laden und nach Preset-Liste in Live und Logic suchen | wo die Liste sichtbar ist |
| H2 | Preset wählen, ändern, Projekt speichern, neu öffnen. Ebenso nach Duplizieren der Spur | ob der Host den Klang mit einem Programm überschreibt |
| H3 | Parameter „Program“ automatisieren und abspielen, auch Offline-Bounce | ob Programm-Automation wirkt |
| H4 | DAW-eigenes Preset speichern und laden | Zusammenspiel mit `.aupreset` und `.vstpreset` |
| H5 | `.sqnpatch` aus dem Finder ins Fenster ziehen | Drag-and-Drop |
| H6 | Spur auf Latch, Preset wechseln | was als Automation aufgezeichnet wird |
| H7 | Speichern, Ordner öffnen und Papierkorb in Logic (AU) | ob der Host den Zugriff auf den Ordner einschränkt |

## 14. Widersprüche und Lücken

1. **Zweisprachiger Tooltip gegen englische Beschreibung:** `SPEC-bausteine` verlangt Tooltips in de und en (`SQN-B008`), Entscheidung 7 lässt Presets nur Englisch. **Geklärt (V2)** für ganze Klänge, Abschnitt 2.
2. **Zwei Bedeutungen von „Kategorie“:** Bausteine nach Science-Pack-Zeile, Presets nach Instrumenttyp. Die Oberfläche zeigt beide nie in derselben Liste. **Geklärt (V1, V3).**
3. **„Preset-Liste in der DAW“:** `PLAN.md` sagt das allgemein. JUCE kann die Liste nicht zur Laufzeit melden, eigene Presets erscheinen dort also nicht. **Geklärt (V17):** nur Werks-Presets.
4. **Werks-Presets im Systemordner:** `PLAN.md` (Zeile „Installer“) legt sie schreibgeschützt in einen Systemordner. Der Code bettet sie ein. Diese Spec folgt dem Code. In `PLAN.md` mit Datum vermerkt.
5. **Namen „ohne Sonderzeichen“:** so in `PLAN.md`. Die Vorlage „1/x sine“ enthält `/`. Als ganzer Klang hat sie keinen Namen als Dateiname, Abschnitt 7 gilt nur für Presets. Ob Umlaute Sonderzeichen sind, sagt `PLAN.md` nicht; diese Spec erlaubt sie.
6. **Preset-Checkliste:** `PLAN.md` will Aftertouch ausprobiert haben. Die Sprache hat keinen Aftertouch-Eingang. **Entschieden (Maxx, 24.12.2026):** Aftertouch als Formel-Eingang kommt nach der Beta.
7. **Vor der Bank zu klären** (`PLAN-phase3`, Widerspruch 7): „Phase pro Note zurücksetzen“ und die Qualitätsstufen fehlen als Einstellung. Beides ist nicht Teil dieser Spec. **Entschieden (Maxx, 24.12.2026):** eine Qualitätsstufe; Schalter „Beginn der Schwingung: gleich / wechselnd“ je Patch statt „Phase zurücksetzen“.
8. **Status der Oberflächen-Spec:** Ihr Kopf sagt „Entwurf“, einzelne Abschnitte sind freigegeben.
9. **Erledigt (23.12.2026):** `SPEC-formelsprache-v1.0.md` sagt, laufende Stimmen behalten beim Patch-Tausch den alten Stand. Dort steht jetzt ein Hinweis: Ab Phase 3 gilt für den Wechsel ganzer Patches K1.
10. **Erledigt (Maxx, 23.12.2026):** V16 nannte nur den „Preset-Wechsel“. Der Master bleibt auch bei A/B, „Zurück zum Original“, Initialisieren und im Würfel-Verlauf stehen (Abschnitt 9).

## Entscheidungen (Maxx, 23.12.2026)

Maxx hat alle offenen Fragen am 23.12.2026 entschieden. Wo nichts anderes steht, gilt die Empfehlung des Entwurfs. Die Spalte „Möglichkeiten“ zeigt, was zur Wahl stand.

| Nr. | Frage | Möglichkeiten | Entschieden und Grund |
| --- | --- | --- | --- |
| V1 | Stehen Vorlagen und ganze Klänge auch im Preset-Browser? | (a) nein, nur in der Bibliothek; (b) ja, mit eigener Marke; (c) Vorlagen als Presets, neue ganze Klänge nur in der Bibliothek | (a). Jedes Ding hat einen Ort |
| V2 | Woher kommen Tooltip und Kategorie ganzer Klänge? | (a) Begleitdatei `sounds.json`; (b) aus `meta`, Tooltip nur Englisch; (c) neue Patch-Felder | (a). Zweisprachig ohne Formatänderung |
| V3 | Welche Preset-Kategorien? | (a) die acht aus Abschnitt 3; (b) zusätzlich Snare und Hi-Hat statt Percussion; (c) nur die sieben Typen der Vision, ohne Percussion | (a). Deckt Vision und heutige Dateien, ohne fast leere Kategorien |
| V4 | Welche weiteren Tags? | (a) Liste aus Abschnitt 3; (b) kleinere Liste nur mit Stimmung; (c) Du gibst eine eigene Liste | (a). Folgt „Genre, Instrumenttyp, Stimmung“, erweitern geht immer |
| V5 | Steht Init in der Liste? | (a) nein, nur „Initialisieren“; (b) ja, ohne Kategorie; (c) ja, eigene Kategorie | (a). Init ist ein Ausgangspunkt, kein Klang der Bank |
| V6 | Grenze für den Ordner? | (a) 2000 Dateien; (b) 500; (c) keine | (a). Weit über dem Bedarf, hält das Lesen begrenzt |
| V7 | Aufbau des Browsers? | (a) Ebene mit Liste und Details; (b) Aufklappmenü nach Kategorien; (c) feste Spalte im Fenster | (a). Suche und Filter passen nicht in ein Menü, eine Spalte nicht in 800×500 |
| V8 | Ungespeicherte Änderungen beim Wechsel? | (a) kein Dialog, Rückgängig; (b) immer fragen; (c) fragen, abschaltbar | (a). Durchhören bleibt flüssig, der Schritt ist umkehrbar. Preis: nach Projekt-Schließen weg |
| V9 | Wie wirkt A/B? | (a) zwei Plätze, Umschalten ist ein Rückgängig-Schritt; (b) Umschalten ohne Verlauf, eigener Verlauf je Platz; (c) A ist immer das Original, B der Stand | (a). Braucht keinen zweiten Verlauf. (c) kann keine zwei Varianten vergleichen |
| V10 | Ursprung nach Projekt-Neuladen? | (a) über den Namen suchen; (b) neues optionales Zustandsfeld `source`; (c) vergessen | (a). Kein neues Feld. (b) ist genauer und wäre ohne Formatsprung möglich |
| V11 | Alte Datei beim Überschreiben? | (a) Papierkorb nur beim Überschreiben eines anderen Presets; (b) auch bei jedem Speichern; (c) nie | (a). Schützt vor dem Versehen, ohne den Papierkorb bei jedem Speichern zu füllen |
| V12 | Doppelte Namen? | (a) beim Speichern verhindern, von außen beide zeigen; (b) erlaubt; (c) nur eigene untereinander eindeutig | (a). `PLAN.md` will eindeutige Namen. Bekommt ein Update ein gleichnamiges Werks-Preset, bleiben beide sichtbar |
| V13 | Was macht das Herz genau? | (a) sofort speichern mit Auto-Namen und Favorit; (b) Speichern-Dialog öffnen; (c) wie (a), ohne Favorit | (a). Ein Klick beim Würfeln, nichts unterbricht |
| V14 | Lizenzfeld in abgeleiteten Presets? | (a) übernehmen; (b) leeren; (c) Hinweis mit Wahl | (a). Ein abgeändertes Preset bleibt abgeleitet. Die Bank steht unter der AGPLv3 (Entscheidung Maxx, 24.12.2026) |
| V15 | Gehaltene Noten beim Patch-Wechsel? | (a) ausblenden und neu starten; (b) heutiges Verhalten; (c) mehrere alte Patches ausklingen lassen | **K1**, eine gemeinsame Entscheidung mit W12 der Würfel-Spec: (a) ausblenden und neu starten. Dazu wartet eine neuere Fassung nie auf eine alte Note (Abschnitt 9.1) |
| V16 | Bleibt Master beim Preset-Wechsel? | (a) ja, sonst alles aus dem Preset; (b) alles aus dem Preset (heute); (c) auch Tonart und A4 bleiben | (a). Deine Abhörlautstärke ist keine Eigenschaft des Klangs, die Presets sind auf −18 LUFS |
| V17 | Eigene Presets in der DAW-Liste? | (a) nein, nur Werk; (b) Stand beim Erzeugen der Instanz anhängen | (a). Bei (b) verschieben sich Nummern von Instanz zu Instanz |
| V18 | Länge der Programmliste (in der DAW)? | (a) wächst mit jedem Release; (b) fest 128 Plätze, freie tun nichts; (c) VST3 ohne Liste, nur AU | (b). Nummern und Automation bleiben stabil. Preis: leere Einträge in der DAW. (c) widerspricht „in der DAW sichtbar“ |
| V19 | MIDI Program Change in der App? | (a) nicht in Version 1; (b) Werks-Presets; (c) Favoriten | (a). Steht in keinem Plan |
| V20 | Fehlerbereich? | (a) neuer Bereich `SQN-R`; (b) an `SQN-F` anhängen | (a). Ordnerfehler sind keine Formatfehler |
