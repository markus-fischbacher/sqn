Sine Qua Non - Formel-Synthesizer / formula synthesizer
macOS Apple Silicon, Vorab-Version (beta) / preview build
=========================================================

DEUTSCH
-------
Vorab-Version zum Ausprobieren: Sie kann Fehler haben, Klänge und Dateiformate können sich
noch ändern.

Schütz Deine Ohren: Ein Synthesizer kann plötzlich sehr laut werden. Fang leise an.

Du brauchst einen Mac mit Apple Silicon (M1 oder neuer) und macOS 11 oder neuer.

Die Beta ist nur "ad-hoc" signiert und nicht von Apple geprüft (notarisiert), darum blockiert
macOS den Download. Mach die folgenden Schritte nur mit Dateien aus dem Link, den Du von uns
bekommen hast.

Installieren
  1. ZIP entpacken.
  2. Quarantäne entfernen: Im Terminal "xattr -dr com.apple.quarantine " tippen (mit
     Leerzeichen am Ende), den entpackten Ordner ins Fenster ziehen, Enter drücken.
  3. Kopieren:
       Sine Qua Non.vst3       nach  ~/Library/Audio/Plug-Ins/VST3/
       Sine Qua Non.component  nach  ~/Library/Audio/Plug-Ins/Components/
       Sine Qua Non.app        nach  Programme
     (~ ist Dein Benutzerordner. Ein fehlender Ordner darf neu angelegt werden.)
  4. DAW ganz beenden und neu starten.

Blockiert macOS die App trotzdem: einmal öffnen, Meldung schließen, dann Systemeinstellungen
> Datenschutz & Sicherheit > "Dennoch öffnen".

Ableton Live (Einstellungen > Plug-Ins)
  AU: "Use Audio Units" (v2) einschalten.
  VST3: "Use VST3 Plug-In Custom Folder" einschalten, mit "Browse" den Ordner
  ~/Library/Audio/Plug-Ins/VST3 wählen, dann "Rescan".
  Nicht alle Regler sichtbar: in der Titelleiste des Plugins "Configure" drücken und den
  Regler in SQN bewegen.

Logic Pro lädt die AU. Fehlt SQN: Plug-in Manager, "Reset & Rescan Selection".

Deinstallieren: die drei Dateien in den Papierkorb legen. Einstellungen und eigene Presets
liegen in ~/Library/Klirrwerk/SQN/, Aufnahmen der App in ~/Music/Sine Qua Non/.

Datenschutz: SQN sendet von sich aus nichts, keine Telemetrie, keine Update-Prüfung. Der
KI-Zugriff ist aus, bis Du ihn einschaltest. Dann hört SQN nur auf diesem Rechner zu. Was
Dein KI-Programm liest, geht an dessen Anbieter.

Fehler melden: https://github.com/markus-fischbacher/sqn/issues (öffentlich - schick
nichts Privates).

ENGLISH
-------
A preview build for trying things out: there may be bugs, sounds and file formats can still
change.

Protect your ears: a synthesizer can suddenly get very loud. Start quietly.

You need a Mac with Apple Silicon (M1 or later) and macOS 11 or newer.

The beta is only ad-hoc signed and not checked (notarized) by Apple, so macOS blocks the
download. Only follow these steps for files from the link you got from us.

Install
  1. Unzip.
  2. Remove the quarantine flag: in Terminal type "xattr -dr com.apple.quarantine " (with the
     trailing space), drag the unzipped folder into the window, press Enter.
  3. Copy:
       Sine Qua Non.vst3       to  ~/Library/Audio/Plug-Ins/VST3/
       Sine Qua Non.component  to  ~/Library/Audio/Plug-Ins/Components/
       Sine Qua Non.app        to  Applications
     (~ is your home folder. Create a folder if it is missing.)
  4. Quit your DAW completely and start it again.

If macOS still blocks the app: open it once, close the message, then System Settings >
Privacy & Security > "Open Anyway".

Ableton Live (Settings > Plug-Ins)
  AU: switch on "Use Audio Units" (v2).
  VST3: switch on "Use VST3 Plug-In Custom Folder", choose ~/Library/Audio/Plug-Ins/VST3
  with "Browse", then "Rescan".
  Not every knob listed: press "Configure" in the plug-in's title bar and move the knob in SQN.

Logic Pro loads the AU. If SQN is missing: Plug-in Manager, "Reset & Rescan Selection".

Uninstall: move the three files to the Trash. Settings and your presets are in
~/Library/Klirrwerk/SQN/, recordings of the app in ~/Music/Sine Qua Non/.

Privacy: SQN sends nothing by itself, no telemetry, no update check. AI access is off until
you switch it on. Then SQN listens only on this computer. What your AI program reads goes
to that program's provider.

Report bugs: https://github.com/markus-fischbacher/sqn/issues (public - send nothing
private).

Licence: AGPL-3.0-only, see LICENSE. What changed: CHANGELOG.md. Third-party software:
THIRD_PARTY_LICENSES.md, SBOM.spdx.json and the licenses folder. Source code of exactly
this build: SOURCE.txt.
