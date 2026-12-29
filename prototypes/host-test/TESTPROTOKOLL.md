# Testprotokoll: SQN Host Test in Ableton Live

*Hinweis 29.12.2026: Protokoll der Phase 0 (19.12.2026), abgeschlossen. Heutiger Stand: [docs/PLAN.md](../../docs/PLAN.md).*

Stand: Phase 0. Getestet wird vorerst nur in **Live** (VST3 und AU, Apple Silicon). Logic kommt am Ende jeder Phase dazu.
Das Plugin ist ein Messwerkzeug und kein Synth: 79 Parameter, ein Textfeld, ein Echo-Socket und eine Transportanzeige.
Es hat keine eigenen Regler. Parameter bewegst Du über Lives Geräte-Konfiguration („Konfigurieren“-Knopf im Gerät, dann Regler anklicken) oder über die Automation.
Trage Deine Beobachtungen in die Tabelle am Ende ein. Dauer: etwa 45 Minuten.

## 0. Vorbereitung

1. Bauen (im Repo-Ordner):

   ```sh
   cmake -S prototypes/host-test -B build/host-test -G Ninja
   cmake --build build/host-test
   ```

   Der erste Lauf lädt JUCE und dauert einige Minuten.
2. Installieren (der Build kopiert nichts selbst):

   ```sh
   OUT=build/host-test/sqn_host_test_artefacts/Release
   mkdir -p ~/Library/Audio/Plug-Ins/VST3 ~/Library/Audio/Plug-Ins/Components
   cp -R "$OUT/VST3/SQN Host Test.vst3" ~/Library/Audio/Plug-Ins/VST3/
   cp -R "$OUT/AU/SQN Host Test.component" ~/Library/Audio/Plug-Ins/Components/
   ```
3. AU prüfen (geht erst nach dem Kopieren): `auval -v aumu SqHt Klrw`. Erwartet: am Ende `AU VALIDATION SUCCEEDED`.
   Ohne Installation konnten wir das nicht selbst laufen lassen. `pluginval` (Stufe 5, ohne GUI-Tests) lief auf dem VST3 ohne Fehler.
4. Aufräumen nach den Tests:

   ```sh
   rm -rf ~/Library/Audio/Plug-Ins/VST3/"SQN Host Test.vst3" ~/Library/Audio/Plug-Ins/Components/"SQN Host Test.component"
   ```
5. Vor dem Live-Start: `lsof -nP -iTCP:47800-47899 -sTCP:LISTEN` darf nichts liefern.
6. Live starten, Einstellungen, Plug-ins: VST3 und Audio Units aktivieren und neu scannen. Notiere, ob der Scan ohne Meldung durchläuft. Schalte dabei auch den **VST3-Benutzerordner** (`~/Library/Audio/Plug-Ins/VST3`) ein, nicht nur die Systemordner, denn dort liegt das Plugin. Steht ein VST3 in `~/Library/Preferences/Ableton/Live <Version>/PluginScanner.txt` als „not a plugin“, ist meist die Signatur kaputt. Prüfen mit `codesign --verify --deep --strict "<Pfad>"`.
7. Neue MIDI-Spur, „SQN Host Test“ als **VST3** daraufziehen. Eine Note spielen: Du hörst einen leisen Sinus.

## 1. Scan öffnet keinen Port

1. Neues, leeres Live-Set (ohne das Plugin), Plug-ins neu scannen.
2. Terminal: `lsof -nP -iTCP:47800-47899 -sTCP:LISTEN`.
3. Erwartet: keine Zeile. Der Port öffnet erst, wenn eine Instanz Audio vorbereitet oder ihr Fenster öffnet.

## 2. Parameterliste (79 Stück)

1. Plugin-Fenster öffnen, im Gerät „Konfigurieren“ aktivieren und die Parameterliste ansehen, oder die Automation-Auswahl der Spur öffnen.
2. Erwartet, in dieser Reihenfolge: `Macro 1`–`Macro 8`, `XY X`, `XY Y`, `Master`, `Quantize`, `Morph`, `Key`, `Scale`, dann `k1`–`k64`.
3. Notiere: Zeigt Live alle 79? Stimmt die Reihenfolge? Sind Namen gekürzt? Gibt es eine Grenze für die Anzahl?

## 3. Umbenennen zur Laufzeit

1. Zeichne zuerst eine Automation auf `k1` (Test 4), damit es Daten gibt.
2. Klicke im Plugin „Rename k1-k16 to 'Ratio 1..16'“.
3. Beobachte in Live: Heißt `k1` jetzt `Ratio 1`, in der Automation-Auswahl und in der Konfiguration? Notiere „sofort / erst nach Schließen und Öffnen des Fensters / erst nach Neuladen des Sets / nie“.
4. Läuft die aufgenommene Automation auf `Ratio 1` unverändert weiter? Das ist das wichtigste Ergebnis: Die Kennung `k1` bleibt, nur der Name ändert sich.
5. Set speichern, Live schließen, Set öffnen. Das Plugin speichert „umbenannt“ und meldet `Ratio 1` ab dem Laden. Zeigt Live den neuen Namen von selbst? Läuft die Automation noch?
6. Per Knopf zurückbenennen und das Verhalten kurz notieren.

## 4. Automation verlustfrei

1. Zeichne eine Hüllkurve für `Macro 1`, `XY X` und `k1`, mit krummen Werten (z. B. 0.123457).
2. Spiele ab und beobachte „PARAMETERS“ im Plugin (6 Nachkommastellen). Halte den Transport an Stellen an, deren Wert Du kennst.
3. Nimm Automation per Hand auf: Automation-Aufnahme in Live einschalten, einen konfigurierten Regler im Gerät ziehen, stoppen, abspielen. Stimmt die Kurve?
4. Erwartet: Die Anzeige im Plugin gibt die Werte der Hüllkurve exakt wieder (auf 6 Stellen). Notiere Abweichungen.
5. Speichern, schließen, öffnen: Automation unverändert?

## 5. Tastatur und Formeleingabe

Das Textfeld unten im Plugin. Darüber steht die Referenzformel (mit `^`, `(`, `)`, `.`, Leerzeichen, Buchstaben, Ziffern). Darunter loggt das Plugin jede Taste, die es erreicht. „Match: YES“ heißt, die Formel ist richtig angekommen.

1. Klicke ins Textfeld und tippe die Referenzformel auf der **deutschen Tastatur** ab. `^` ist eine Tottaste: Taste drücken, dann Leertaste.
2. Mach das einmal **mit** und einmal **ohne** aktivierte Computertastatur als Klaviatur (Live: Taste `M`). Mit ihr kann Live Buchstaben als Noten abfangen.
3. Notiere: Kommt jedes Zeichen an? Welche Tasten fehlen im Log (= von Live abgefangen)? Wie verhält sich die Leertaste (Live: Start/Stopp)? Startet der Transport beim Tippen?
4. Rechtsklick ins Textfeld: Menü mit Ausschneiden, Kopieren, Einfügen, Rückgängig sichtbar? Kopiere einen Teil, füge ihn ein, mache es per Menü rückgängig.
5. Cmd+C, Cmd+V, Cmd+Z, Cmd+A: funktionieren sie oder fängt Live sie ab?
6. Klicke in Lives Hintergrund und zurück ins Textfeld: Bleibt der Fokus? Notiere Auffälligkeiten.

## 6. Socket

1. Plugin-Fenster öffnen. Das Statusfeld zeigt den Port (zuerst 47800) und den `nc`-Befehl.
2. Terminal: `nc 127.0.0.1 47800`, eine Zeile tippen, Enter. Erwartet: `echo: <Deine Zeile>`.
3. „connections“ und „lines echoed“ im Plugin zählen mit.
4. **Firewall:** Hat macOS einen Dialog „… eingehende Netzwerkverbindungen akzeptieren?“ gezeigt? Notiere wann und für welches Programm (Live oder Plugin). Das Plugin lauscht nur auf 127.0.0.1, ein Dialog wäre trotzdem wichtig.
5. Zweite Instanz auf einer anderen Spur: Sie zeigt Port 47801, `nc 127.0.0.1 47801` antwortet getrennt von der ersten.
6. Spur mit dem Plugin löschen. Dann `lsof -nP -iTCP:47800-47899 -sTCP:LISTEN`: Der Port der gelöschten Instanz ist frei. Danach Live beenden: Kein Port bleibt offen, Live hängt nicht und stürzt nicht ab.
7. Notiere Verzögerungen beim Öffnen des Sets oder Schließen von Live.

## 7. Transport und Taktart

Beobachte „TRANSPORT“ im Plugin. Jede Zeile zeigt `yes` oder `NO`: ob Live den Wert überhaupt meldet.

1. Transport steht (Position 1.1.1): Welche Felder sind `yes`? Ist „playing“ `NO`? Läuft „blocks seen“ weiter (ruft Live das Plugin auch im Stillstand auf)?
2. Note bei stehendem Transport spielen: hörbar? „beats (ppq)“ bleibt stehen?
3. Start: BPM, Beats und Takt zählen mit? Stimmt „bar (own …)“ mit Lives Taktanzeige überein?
4. Taktart des Sets auf 3/4, 7/8 und 6/8 stellen. Erwartet: „time sig“ zeigt jeweils die richtige Taktart. Notiere, ob 7/8 und 6/8 richtig ankommen (nicht als 7/4 oder 3/4) und ob „bar start“ und „bar count“ vorhanden sind. Das entscheidet Entscheidung 7 der Spezifikation (Taktart aus der DAW, wenn sie zuverlässig meldet).
5. Taktart-Wechsel mitten im Stück (Taktart-Marker im Arrangement): Folgt die Anzeige?
6. Tempo ändern, auch per Tempo-Automation: Folgt „BPM“?
7. Sprung an eine andere Stelle, Loop einschalten: „looping“ und „beats“ stimmen?
8. Stopp: Welche Werte bleiben stehen, was wird `NO`?
9. Aufnahme starten: „recording“ `yes`?

## 8. Speichern und Laden

1. Einige Parameter auf krumme Werte setzen, Set speichern, Live neu starten, Set öffnen.
2. Erwartet: Werte, Umbenennung und Automation wie vorher. Notiere, ob Live eine Meldung zum Plugin zeigt.

## 9. AU statt VST3

Wiederhole die Tests 2, 3 und 6 mit dem **AU** (neue Spur, „SQN Host Test“ aus der Audio-Units-Liste) und notiere Unterschiede zu VST3. VST3 und AU gleichzeitig im Set sind erlaubt: Die zweite Instanz nimmt Port 47801.

## Ergebnistabelle

| Nr. | Test                                              | erwartet                                    | beobachtet                                                             | ok? |
| --- | ------------------------------------------------- | ------------------------------------------- | ---------------------------------------------------------------------- | --- |
| 0   | auval (`aumu SqHt Klrw`)                        | AU VALIDATION SUCCEEDED                     |                                                                        |     |
| 1   | Scan, kein Port                                   | `lsof` leer                               |                                                                        | ok  |
| 2a  | Parameterliste vollständig                       | 79 Einträge                                | Parameter müssen kurz verändert werden, damit sie in Live auftauchen | ok  |
| 2b  | Reihenfolge wie geplant                           | m, xy, fest, k1–k64                        |                                                                        | ok  |
| 3a  | Umbenennen sichtbar                               | k1 heißt sofort `Ratio 1`                |                                                                        | ok  |
| 3b  | Automation überlebt Umbenennung                  | Kurve läuft auf Ratio 1 weiter             |                                                                        | ok  |
| 3c  | Umbenennung nach Neuladen                         | neuer Name beim Laden                       |                                                                        | ok  |
| 4a  | Gezeichnete Automation                            | Anzeige = Hüllkurve, 6 Stellen             |                                                                        | ok  |
| 4b  | Aufgenommene Automation                           | Wiedergabe = Aufnahme                       |                                                                        | ok  |
| 4c  | Automation nach Speichern/Laden                   | unverändert                                |                                                                        | ok  |
| 5a  | Formel mit `^ ( ) .` (Klaviatur aus)            | Match: YES                                  | Referenz-Formel erscheint erst, wenn man ein Zeichen getippt hat       | ok  |
| 5b  | dito, Computertastatur als Klaviatur an           | Match: YES                                  | Referenz-Formel erscheint erst, wenn man ein Zeichen getippt hat       | ok  |
| 5c  | Leertaste / Buchstaben abgefangen?                | nicht abgefangen                            |                                                                        | ok  |
| 5d  | Rechtsklick-Menü Kopieren/Einfügen/Rückgängig | funktioniert                                |                                                                        | ok  |
| 5e  | Cmd+C / V / Z / A                                 | funktioniert                                |                                                                        | ok  |
| 6a  | Echo über `nc`                                 | `echo: <Zeile>`                           |                                                                        | ok  |
| 6b  | Firewall-Dialog                                   | keiner                                      |                                                                        | ok  |
| 6c  | Zwei Instanzen                                    | Ports 47800 und 47801, getrennt             |                                                                        | ok  |
| 6d  | Aufräumen beim Löschen/Beenden                  | Port frei, kein Hänger                     |                                                                        | ok  |
| 7a  | Transport steht: Felder vorhanden                 | bpm, Taktart, beats `yes`, playing `NO` |                                                                        | ok  |
| 7b  | Note bei stehendem Transport                      | hörbar, beats stehen                       |                                                                        | ok  |
| 7c  | Taktart 3/4, 7/8, 6/8                             | korrekt                                     |                                                                        | ok  |
| 7d  | Taktart-Wechsel im Stück                         | folgt                                       |                                                                        | ok  |
| 7e  | Tempo-Änderung                                   | folgt                                       |                                                                        | ok  |
| 7f  | Sprung und Loop                                   | korrekt                                     |                                                                        | ok  |
| 7g  | Aufnahme-Flag                                     | `yes`                                     | wird nicht ins plugin übergeben. immer NO                             | nok |
| 8   | Speichern/Laden                                   | alles wie vorher                            |                                                                        | ok  |
| 9   | AU: Tests 2, 3, 6                                 | wie VST3                                    | ich habe mit AU getestet. VST3 sehe ich in Live nicht.                 | ok  |

**Logic Pro (AU), 19.12.2026: alle übrigen Tests ok.** Test 7g (Aufnahme-Flag) verhält sich wie in Live: wird nie gemeldet, immer aus.

Offene Beobachtungen:
