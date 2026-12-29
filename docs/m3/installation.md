# Sine Qua Non – Formel-Synthesizer: Installation für Tester

[English version](installation.en.md)

Stand: 28.12.2026, für die Beta 0.3.0-beta.1. Zum Herunterladen: [Releases](https://github.com/markus-fischbacher/sqn/releases). Was davon ausprobiert ist, steht [am Ende](#was-nicht-ausprobiert-ist).

## Zwei Wege

Beide enthalten dieselben Programme. Nimm nur einen davon, sonst findet Deine DAW zwei Fassungen.

- **Installer** (`SQN-<Version>-<Stand>-mac-arm64.pkg`), der einfachere Weg: kopiert alles selbst an den richtigen Ort und fragt dafür nach dem Passwort eines Administrators.
- **ZIP** (`SQN-<Version>-<Stand>-mac-arm64.zip`): Du kopierst drei Dateien selbst. Geht ohne Administrator, wenn Du die App nicht nach „Programme“, sondern in einen eigenen Ordner legst.

## Mit dem Installer

1. DAW beenden. Hattest Du SQN schon aus dem ZIP installiert, lege zuerst die drei Dateien aus der Tabelle unter „Mit dem ZIP installieren“ in den Papierkorb.
2. `.pkg` herunterladen und doppelklicken. macOS blockiert die Datei beim ersten Mal, warum, steht [weiter unten](#warum-macos-warnt). In der Meldung steht, dass die Datei nicht geöffnet wurde (englisch: “… .pkg” Not Opened). Klick auf **„Fertig“**, nicht auf „In den Papierkorb legen“.
3. Apple-Menü → **Systemeinstellungen** → **Datenschutz & Sicherheit**, nach unten zu **Sicherheit**, **„Dennoch öffnen“** klicken und bestätigen.
4. Dem Installer folgen. Unter „Anpassen“ kannst Du VST3, AU oder App abwählen.
5. DAW neu starten. In **Ableton Live** (Einstellungen → Plug-Ins): „Use Audio Units“ (v2) oder „Use VST3 Plug-In System Folders“ einschalten, dann **Rescan**.

Weiter mit [Der erste Ton](#der-erste-ton).

- **Neuere Version:** DAW und App beenden, den neuen Installer ausführen. Er ersetzt die alten Programme ganz.
- **Deinstallieren:** im Finder „Gehe zu“ → „Gehe zum Ordner …“, `/Library/Application Support/Klirrwerk/SQN` eintippen und dort `Uninstall Sine Qua Non.command` doppelklicken. Deine Presets und Aufnahmen bleiben, außer Du tippst ausdrücklich „ja“.

## Was im ZIP steckt

Ein ZIP `SQN-<Version>-<Stand>-mac-arm64.zip` (SQN ist die Abkürzung für Sine Qua Non, `<Stand>` die Kurzkennung des Quellcodes), etwa 23 MB groß. Entpackt ist es ein Ordner mit demselben Namen (etwa 50 MB):

| Im Ordner | Was es ist |
| --- | --- |
| `Sine Qua Non.vst3` | Plugin im Format VST3 |
| `Sine Qua Non.component` | Plugin im Format AU (Audio Unit) |
| `Sine Qua Non.app` | die App, spielt ohne DAW |
| `README.txt` | diese Schritte in Kurzform, Deutsch und Englisch |
| `CHANGELOG.md` | was neu ist (Englisch) |
| `LICENSE`, `THIRD_PARTY_LICENSES.md`, `SBOM.spdx.json`, `licenses/` | Lizenzen und Stückliste |
| `SOURCE.txt` | wo der Quellcode genau dieser Version liegt |

## Du brauchst

- einen Mac mit **Apple Silicon** (M1 oder neuer) und **macOS 11** oder neuer. Intel-Macs gehen nicht.
- Ableton Live (VST3 oder AU) oder Logic Pro (AU). Ohne DAW genügt die App. In Logic ist diese Version nicht von Hand getestet, zuletzt war es ein früherer Stand (23.12.2026).
- etwa 150 MB freien Platz für ZIP, entpackten Ordner und die installierten Dateien.

## Warum macOS warnt

Die Beta ist nur „ad-hoc“ signiert und nicht von Apple geprüft (notarisiert). macOS kennt also den Herausgeber nicht und blockiert heruntergeladene Dateien. Mach die folgenden Schritte nur mit Dateien von unserer Seite [Releases](https://github.com/markus-fischbacher/sqn/releases).

## Mit dem ZIP installieren

1. ZIP herunterladen und entpacken (Doppelklick). Safari entpackt es vielleicht schon selbst: Dann liegt im Ordner „Downloads“ gleich der Ordner.
2. **Quarantäne entfernen.** macOS markiert Downloads. Öffne das Terminal, tippe `xattr -dr com.apple.quarantine ` (mit Leerzeichen am Ende), zieh den entpackten Ordner in das Fenster und drücke Enter. Es kommt keine Meldung.
3. Kopieren. Den Ordner `Library` in Deinem Benutzerordner versteckt der Finder: „Gehe zu“ → „Gehe zum Ordner …“ (Umschalt+Cmd+G) und den Pfad aus der Tabelle eintippen. Ein fehlender Ordner `VST3` oder `Components` darf neu angelegt werden.

| Datei | Ordner |
| --- | --- |
| `Sine Qua Non.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `Sine Qua Non.component` | `~/Library/Audio/Plug-Ins/Components/` |
| `Sine Qua Non.app` | `Programme` |

`~` ist Dein Benutzerordner.

4. DAW ganz beenden und neu starten.

## Der erste Ton

- **App:** `Sine Qua Non` aus „Programme“ öffnen, einen Start wählen (zum Beispiel „Bass“) und die Tasten A, S, D, F spielen.
- **DAW:** eine MIDI- oder Instrument-Spur anlegen, Sine Qua Non daraufziehen (Logic: AU-Instrumente → Klirrwerk → Sine Qua Non), Spur scharf schalten und spielen.

Fang leise an. Kein Ton? Klick im Fenster oben auf die Pegelanzeige.

## Wenn macOS trotzdem blockiert

Für die App (Apple beschreibt diesen Weg für Apps):

1. Versuch, die App zu öffnen, und schließ die Meldung.
2. Apple-Menü → **Systemeinstellungen** → **Datenschutz & Sicherheit**, nach unten zu **Sicherheit**.
3. **„Dennoch öffnen“** klicken. Der Knopf ist nach dem Startversuch nur etwa eine Stunde da.
4. Bestätigen („Öffnen“) und Anmeldepasswort eingeben.

Der frühere Weg (Rechtsklick → „Öffnen“) geht seit macOS 15 (Sequoia) nicht mehr.

Für Plugins innerhalb einer DAW beschreibt Apple keinen eigenen Weg. Hast Du Schritt 2 ausgelassen und die DAW findet oder lädt SQN nicht, entferne die Quarantäne an den schon kopierten Dateien und starte die DAW neu. Im Terminal, alles in einer Zeile:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/Components/"Sine Qua Non.component" "/Applications/Sine Qua Non.app"
```

Fehlt eine der drei Dateien, meldet `xattr` das nur für diese.

## Das Plugin finden

**Ableton Live** (Einstellungen → Plug-Ins):

- AU: „Use Audio Units“ (v2) einschalten.
- VST3: Deinen Benutzerordner liest Live nicht von selbst. Schalte „Use VST3 Plug-In Custom Folder“ ein und wähle mit „Browse“ den Ordner `~/Library/Audio/Plug-Ins/VST3`.
- Dann **Rescan**. Fehlt SQN noch: Wahltaste (Option) halten und „Rescan“ klicken.
- Automation: Live zeigt nicht alle Regler. In der Titelleiste des Plugins „Configure“ drücken und den Regler in SQN bewegen.

**Logic Pro:** Logic neu starten. Es prüft neue Audio Units beim Start. Fehlt SQN, im Plug-in Manager (Logic Pro → Einstellungen → Plug-in Manager) SQN suchen und „Reset & Rescan Selection“ wählen. Steht SQN auch dort nicht, den Mac neu starten.

## Eine neuere Version aus dem ZIP installieren

1. DAW und App beenden.
2. Die alten drei Dateien (Tabelle oben) in den Papierkorb legen. So bleibt nichts Altes zwischen den neuen Dateien zurück.
3. Wie oben installieren, **auch Schritt 2** (Quarantäne). Jeder Download ist neu markiert.

Deine Einstellungen, Presets und Aufnahmen bleiben, sie liegen woanders. Projekte mit SQN finden die neue Version, weil die Kennungen gleich bleiben. Ein Klang, den die neue Version mit neuen Funktionen gespeichert hat, öffnet in einer alten vielleicht nicht; behalte das alte ZIP, wenn Du zurück willst, und sichere vorher wichtige Projekte.

## Wo Deine Dateien liegen

| Ort | Inhalt |
| --- | --- |
| `~/Library/Klirrwerk/SQN/` | Einstellungen (`settings.xml`, darin auch der letzte Klang der App), Ordner `Presets`, `Blocks`, `Themes`, `mcp` (Token des KI-Zugriffs) |
| `~/Music/Sine Qua Non/` | Aufnahmen der App (Standard, änderbar) |
| wo Du sie ablegst | `.sqnpatch`-Dateien und Diagnose-Dateien |
| Deine DAW-Projekte | der Klang jeder SQN-Spur |

## Deinstallieren (aus dem ZIP installiert)

1. DAW und App beenden.
2. Die drei Dateien aus der Tabelle unter „Mit dem ZIP installieren“ in den Papierkorb legen.

Danach **bleiben** die Orte aus der Tabelle oben auf dem Mac. Nur wenn Du **alles** loswerden willst:

3. auch `~/Library/Klirrwerk/SQN/` und `~/Music/Sine Qua Non/` löschen. Damit sind Deine Presets und Aufnahmen weg.
4. Hattest Du den KI-Zugriff eingerichtet, den Eintrag für SQN in Deinem KI-Programm entfernen.

Projekte, die SQN benutzen, melden danach ein fehlendes Plugin. Was macOS und Deine DAW selbst zwischenspeichern (zum Beispiel die Plugin-Liste), ist hier nicht aufgezählt.

## Was nicht ausprobiert ist

Stand 28.12.2026:

- **Geprüft** mit einem lokal gebauten Paket: Dateinamen, Größen, ad-hoc-Signatur, arm64, dass `xattr -dr` die Markierung im entpackten Ordner entfernt und die Signatur danach gültig ist.
- **Installer:** auf einem frischen GitHub-Rechner installiert, darüber installiert, Plugins und App geprüft und deinstalliert, ohne Fenster. Am 27.12.2026 von Hand probiert, mit einem Paket ohne Download-Markierung: ok. Am 28.12.2026 mit dem Browser aus dem Release-Entwurf geladen: macOS blockiert wie beschrieben, „Dennoch öffnen“ startet den Installer.
- **Nicht ausgeführt:** mit dem ZIP die Installation selbst (kein Kopieren in die Plugin-Ordner oder nach „Programme“), die Schritte in Ableton Live und Logic Pro mit diesem Paket, das neue Einlesen der Audio Unit, die Installation über eine ältere Version und die Deinstallation.

## Quellen (abgerufen am 24.12.2026, am 27.12. nicht neu geprüft)

- [Apple: App eines nicht verifizierten Entwicklers öffnen](https://support.apple.com/de-de/guide/mac-help/mh40616/mac)
- [Apple: Apps sicher öffnen](https://support.apple.com/de-de/102445)
- [Apple Developer: Änderung in macOS Sequoia](https://developer.apple.com/news/?id=saqachfa)
- [Ableton-Handbuch: Plug-Ins](https://www.ableton.com/en/live-manual/12/using-plug-ins/)

Nicht an Apple- oder Hersteller-Seiten geprüft: der `xattr`-Befehl und die Schritte in Logic Pro.
