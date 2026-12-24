# Sine Qua Non – Formel-Synthesizer: Installation für Tester

[English version](installation.en.md)

Stand: 24.12.2026. **Entwurf für die Beta (M3).** Ein Mac-Paket zum Herunterladen ist noch nicht veröffentlicht. Das Paket baut `tools/package-mac.sh` (Version 0.2.0): ein ZIP `SQN-<Version>-<Commit>-mac-arm64.zip`. Darin liegen `Sine Qua Non.vst3`, `Sine Qua Non.component`, `Sine Qua Non.app`, eine Kurzfassung dieser Schritte (`README.txt`), die Lizenzen und `SOURCE.txt` (Quellcode genau dieser Version). Vor dem Verschicken die Anleitung einmal mit dem echten Paket durchgehen.

## Du brauchst

- einen Mac mit **Apple Silicon** (M1 oder neuer) und **macOS 11** oder neuer. Intel-Macs gehen nicht.
- Ableton Live (VST3 oder AU) oder Logic Pro (AU). Ohne DAW genügt die App.

## Warum macOS warnt

Die Beta ist nur „ad-hoc“ signiert und nicht von Apple geprüft (notarisiert). macOS kennt also den Herausgeber nicht und blockiert heruntergeladene Dateien. Mach die folgenden Schritte nur mit Dateien aus dem Link, den Du von uns bekommen hast.

## Installieren

1. ZIP herunterladen und entpacken.
2. **Quarantäne entfernen.** macOS markiert Downloads. Öffne das Terminal, tippe `xattr -dr com.apple.quarantine ` (mit Leerzeichen am Ende), zieh den entpackten Ordner in das Fenster und drücke Enter. Es kommt keine Meldung.
3. Kopieren (im Finder: „Gehe zu“ → „Gehe zum Ordner …“, ein fehlender Ordner `VST3` oder `Components` darf neu angelegt werden):

| Datei | Ordner |
| --- | --- |
| `Sine Qua Non.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `Sine Qua Non.component` | `~/Library/Audio/Plug-Ins/Components/` |
| `Sine Qua Non.app` | `Programme` |

`~` ist Dein Benutzerordner.

4. DAW ganz beenden und neu starten.

## Wenn macOS trotzdem blockiert

Für die App (Apple beschreibt diesen Weg für Apps):

1. Versuch, die App zu öffnen, und schließ die Meldung.
2. Apple-Menü → **Systemeinstellungen** → **Datenschutz & Sicherheit**, nach unten zu **Sicherheit**.
3. **„Dennoch öffnen“** klicken. Der Knopf ist nach dem Startversuch nur etwa eine Stunde da.
4. Bestätigen („Öffnen“) und Anmeldepasswort eingeben.

Der frühere Weg (Rechtsklick → „Öffnen“) geht seit macOS 15 (Sequoia) nicht mehr. Für Plugins innerhalb einer DAW beschreibt Apple keinen eigenen Weg. Nimm dort Schritt 2 oben (Quarantäne entfernen).

## Das Plugin finden

**Ableton Live** (Einstellungen → Plug-Ins):

- AU: „Use Audio Units“ (v2) einschalten.
- VST3: Deinen Benutzerordner liest Live nicht von selbst. Schalte „Use VST3 Plug-In Custom Folder“ ein und wähle mit „Browse“ den Ordner `~/Library/Audio/Plug-Ins/VST3`.
- Dann **Rescan**. Fehlt SQN noch: Wahltaste (Option) halten und „Rescan“ klicken.
- Automation: Live zeigt nicht alle Regler. In der Titelleiste des Plugins „Configure“ drücken und den Regler in SQN bewegen.

**Logic Pro:** Logic neu starten. Fehlt SQN, im Plug-in Manager (Logic Pro → Einstellungen → Plug-in Manager) SQN suchen und „Reset & Rescan Selection“ wählen.

## Wo Deine Dateien liegen

| Ort | Inhalt |
| --- | --- |
| `~/Library/Klirrwerk/SQN/` | `settings.xml`, Ordner `Presets`, `Blocks`, `Themes` |
| `~/Music/Sine Qua Non/` | Aufnahmen der App (Standard, änderbar) |
| Deine DAW-Projekte | der Klang jeder SQN-Spur |

## Deinstallieren

1. DAW und App beenden.
2. Die drei Dateien aus der Tabelle unter „Installieren“ in den Papierkorb legen.
3. Nur wenn Du **alles** loswerden willst: auch `~/Library/Klirrwerk/SQN/` und `~/Music/Sine Qua Non/`. Damit sind Deine Presets und Aufnahmen weg.

Projekte, die SQN benutzen, melden danach ein fehlendes Plugin.

## Quellen (abgerufen am 24.12.2026)

- [Apple: App eines nicht verifizierten Entwicklers öffnen](https://support.apple.com/de-de/guide/mac-help/mh40616/mac)
- [Apple: Apps sicher öffnen](https://support.apple.com/de-de/102445)
- [Apple Developer: Änderung in macOS Sequoia](https://developer.apple.com/news/?id=saqachfa)
- [Ableton-Handbuch: Plug-Ins](https://www.ableton.com/en/live-manual/12/using-plug-ins/)

Nicht an Apple- oder Hersteller-Seiten geprüft: der `xattr`-Befehl und die Schritte in Logic Pro.
