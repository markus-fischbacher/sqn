# Beta-Test: Sine Qua Non – Formel-Synthesizer

Stand: 28.12.2026, für die Beta 0.3.0-beta.1. Danke, dass Du Sine Qua Non (kurz SQN), den Formel-Synthesizer, testest.

## Was Du bekommst

Eine **Vorabversion**. Sie kostet nichts, kann Fehler haben, und Klänge und Dateiformate können sich noch ändern. Benutz sie nicht für Projekte, die fertig werden müssen. Installation: [installation.md](installation.md), dieselben Schritte kurz in der `README.txt` im Download.

SQN sendet von sich aus nichts: keine Telemetrie, keine Update-Prüfung. Der KI-Zugriff ist aus, bis Du ihn einschaltest. Dann hört SQN nur auf diesem Rechner zu; was Dein KI-Programm liest, geht an dessen Anbieter. Der Quellcode ist offen (AGPL-3.0): <https://github.com/markus-fischbacher/sqn>.

**Ohren:** Ein Synthesizer kann plötzlich sehr laut sein. Fang leise an.

## Was Du tun sollst

Die Hilfe steckt im Plugin: Zahnrad → „Erste Schritte“.

1. Spiel damit, am besten in einem eigenen Track. Ohne DAW: die App, Tasten A, S, D, F.
2. Probier: Preset wählen, Macros drehen, „Neu würfeln“ und „Mutieren“, speichern, in der DAW automatisieren, Projekt schließen und wieder öffnen.
3. Melde, was kaputt, unklar oder langweilig ist. „Das habe ich nicht verstanden“ ist eine gute Meldung.

Kurzer Fragebogen am Ende: Welcher Mac, welches macOS, welche DAW? Was hat Dir gefallen? Was hat gefehlt? Welcher Klang fehlt? Wo warst Du ratlos?

## Fehler melden

Als [GitHub-Issue](https://github.com/markus-fischbacher/sqn/issues/new/choose) (braucht ein GitHub-Konto). **Issues sind öffentlich.** Einen anderen Meldeweg als GitHub gibt es nicht. Sicherheitsprobleme nie als Issue, sondern über „Security“ → „Report a vulnerability“.

Schreib dazu: was Du erwartet hast und was passiert ist, die Schritte, Mac und macOS, DAW und Format (VST3, AU, App), die SQN-Version mit Commit (Zahnrad → „Über Sine Qua Non“, in Plugin und App).

**Diagnose-Datei mitschicken.** Zahnrad → „Diagnose speichern …“, am besten direkt nachdem der Fehler aufgetreten ist. „Anzeigen“ zeigt den Inhalt, „Speichern …“ legt ihn als Textdatei ab (vorgeschlagen: Schreibtisch, `sqn-diagnose-<Datum>.txt`). Öffne die Datei mit einem Texteditor, lies sie und zieh sie dann in das Feld „Diagnostics file“ des Issues. SQN selbst schickt nichts. Darin stehen Versionen, Rechner, Audio-Einstellungen und Fehlerkennungen, keine Namen und Pfade. Dein Klang steht nur darin, wenn Du den Haken dafür setzt.

**Schick nichts Privates.** Vor dem Anhängen prüfen:

- keine Namen, E-Mail-Adressen oder Pfade wie `/Users/deinname/…`
- Screenshots: nur das SQN-Fenster
- Keine ganzen DAW-Projekte und keine eigenen Tracks. Zum Nachstellen reicht meist ein `.sqnpatch` („Speichern unter“, dann „Ordner öffnen“). Lass das Feld „Autor“ leer.
- Absturzberichte von macOS enthalten Pfade und Angaben zu Deinem Rechner. Erst lesen und schwärzen, sonst nicht anhängen.

## Bekannte Grenzen

- Nur Apple Silicon, ab macOS 11. Windows und Linux gehören nicht zu dieser Beta.
- Getestet ist Ableton Live. In Logic Pro ist diese Version noch nicht von Hand geprüft, Berichte von dort helfen besonders. Andere DAWs sind ungeprüft, Berichte sind willkommen.
- Nicht notarisiert, deshalb die Warnung von macOS.
- Bis zu 32 Stimmen (Standard 16). Aufwendige Klänge haben eine kleinere Obergrenze, SQN meldet das.
- Der Würfel kennt Kick, Bass, Arp, Pad, Stab und FX.
- Preset-Wechsel ändern Regler. Steht die Spur auf Schreiben (Latch, Touch), kann die DAW das als Automation aufzeichnen. Automation auf `k`-Reglern steuert nach dem Wechsel etwas anderes, nur die Macros `m1`–`m8` bleiben gleich.
- In der Preset-Auswahl der DAW stehen nur die Werks-Presets.
- Rückgängig-Verlauf, A/B und Würfel-Verlauf gehen beim Schließen verloren. Was Du behalten willst, speichere als Preset.
- Ableton Live zeigt nicht alle Regler zur Automation an, siehe Installation.
- Wenn nichts klingt: Klick oben auf die Pegelanzeige oder Zahnrad → „Kein Ton?“. SQN nennt den Grund, so weit es ihn messen kann.
- KI-Zugriff (MCP): neu, ab Werk aus, nur auf diesem Rechner erreichbar. Claude Desktop und Claude im Browser können sich nicht direkt verbinden (Hilfe: „KI-Zugriff“).
- Die Preset-Bank hat in der ersten Beta 34 Werks-Presets, ab der nächsten Version 79 (geplant sind 100). Sie steht wie der Code unter der AGPL-3.0.
