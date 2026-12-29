Sine Qua Non - Formel-Synthesizer / formula synthesizer
Windows x64, Vorab-Version (unsigned beta) / preview build
=========================================================

DEUTSCH
-------
Vorab-Version zum Ausprobieren: Sie kann Fehler haben, Klänge und Dateiformate können sich
noch ändern.

Schütz Deine Ohren: Ein Synthesizer kann plötzlich sehr laut werden. Fang leise an.

Starten
  1. Das ZIP ganz entpacken (nicht aus dem ZIP heraus starten).
  2. Im Ordner "Standalone" auf "Sine Qua Non.exe" doppelklicken.
  3. Windows SmartScreen warnt ("Der Computer wurde durch Windows geschützt"), weil die
     Datei nicht signiert ist. Klick auf "Weitere Informationen" und dann auf
     "Trotzdem ausführen". Mach das nur mit Dateien von unserer Seite
     github.com/markus-fischbacher/sqn/releases.
  Es ist keine Installation und kein VC++-Runtime-Paket nötig.

Audio-Ausgabe wählen
  Oben in der App (Audio/MIDI-Einstellungen): Treiber-Typ "Windows Audio" (WASAPI) oder
  "DirectSound" wählen, dann das Ausgabegerät. ASIO ist nicht enthalten.
  Bei Knacksern die Puffergröße erhöhen (z. B. 512 oder 1024 Samples).

Tastatur als Klavier
  Weiße Tasten: A S D F G H J K L     Schwarze Tasten: W E T Z U O P
  Y / X = Oktave runter / hoch          Leertaste = Sustain
  (deutsche Tastaturbelegung)
  Ein angeschlossenes MIDI-Keyboard wird unter Audio/MIDI-Einstellungen aktiviert.

Wo liegen meine Einstellungen?
  Einstellungen und eigene Presets: %APPDATA%\Klirrwerk\SQN
  (z. B. C:\Users\<Name>\AppData\Roaming\Klirrwerk\SQN)
  Aufnahmen (WAV) landen standardmäßig im Musik-Ordner unter "Sine Qua Non".
  Zum Zurücksetzen den Ordner Klirrwerk\SQN löschen (Deine Presets sind dann auch weg).

Datenschutz
  SQN sendet von sich aus nichts: keine Telemetrie, kein Update-Check. Der KI-Zugriff ist
  aus, bis Du ihn einschaltest. Dann hört SQN nur auf diesem Rechner zu. Was Dein
  KI-Programm liest, geht an dessen Anbieter.

VST3-Plugin
  Der Ordner "VST3" enthält "Sine Qua Non.vst3". Zum Ausprobieren in einer DAW nach
  C:\Program Files\Common Files\VST3 kopieren. Die Windows-Version des Plugins ist noch
  nicht in einer DAW getestet.

Fehler melden: https://github.com/markus-fischbacher/sqn/issues (öffentlich - schick
nichts Privates). Beschreib kurz, was Du getan hast und was passiert ist.

ENGLISH
-------
A preview build for trying things out: there may be bugs, sounds and file formats can still
change.

Protect your ears: a synthesizer can suddenly get very loud. Start quietly.

Start
  1. Unzip the whole ZIP first (do not run anything from inside it).
  2. In the "Standalone" folder, double-click "Sine Qua Non.exe".
  3. Windows SmartScreen will warn you because the file is not signed. Click
     "More info", then "Run anyway". Only do this with files from
     our page github.com/markus-fischbacher/sqn/releases.
  No installation and no VC++ redistributable is needed.

Choosing the audio output
  Open the audio/MIDI settings in the app, pick the device type "Windows Audio" (WASAPI)
  or "DirectSound", then the output device. ASIO is not included. If you hear crackling,
  raise the buffer size (e.g. 512 or 1024 samples).

Computer keyboard as piano
  White keys: A S D F G H J K L        Black keys: W E T Z U O P
  Y / X = octave down / up              Space = sustain
  (German keyboard layout)
  A connected MIDI keyboard is enabled in the audio/MIDI settings.

Where are my settings?
  Settings and your presets: %APPDATA%\Klirrwerk\SQN
  Recordings (WAV) go to "Sine Qua Non" in your Music folder by default. Delete the
  Klirrwerk\SQN folder to reset everything (your presets go with it).

Privacy
  SQN sends nothing by itself: no telemetry, no update check. AI access is off until you
  switch it on. Then SQN listens only on this computer. What your AI program reads goes to
  that program's provider.

VST3 plug-in
  The "VST3" folder contains "Sine Qua Non.vst3". To try it in a DAW, copy it to
  C:\Program Files\Common Files\VST3. The Windows plug-in has not been tested in a DAW yet.

Report bugs: https://github.com/markus-fischbacher/sqn/issues (public - send nothing
private).

Licence: AGPL-3.0-only, see LICENSE. What changed: CHANGELOG.md. Third-party software:
THIRD_PARTY_LICENSES.md, SBOM.spdx.json and the licenses folder. Source code of exactly
this build: SOURCE.txt.
