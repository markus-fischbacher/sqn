Sine Qua Non - Formel-Synthesizer / formula synthesizer
Windows x64, Vorab-Version (unsigned beta) / preview build
=========================================================

DEUTSCH
-------
Das ist eine Vorab-Version zum Ausprobieren. Es kann Fehler geben. Danke fuers Testen!

Starten
  1. Den Ordner "Standalone" entpacken (nicht aus dem ZIP heraus starten).
  2. "Sine Qua Non.exe" doppelklicken.
  3. Windows SmartScreen warnt ("Der Computer wurde durch Windows geschuetzt"), weil die
     Datei nicht signiert ist. Klick auf "Weitere Informationen" und dann auf
     "Trotzdem ausfuehren". Es werden nur die Dateien in diesem Ordner gestartet.
  Es ist keine Installation und kein VC++-Runtime-Paket noetig.

Audio-Ausgabe waehlen
  Oben in der App (Audio/MIDI-Einstellungen): Treiber-Typ "Windows Audio" (WASAPI) oder
  "DirectSound" waehlen, dann das Ausgabegeraet. ASIO ist nicht enthalten.
  Bei Knacksern die Puffergroesse erhoehen (z. B. 512 oder 1024 Samples).

Tastatur als Klavier
  Weisse Tasten: A S D F G H J K L     Schwarze Tasten: W E T Z U O P
  Y / X = Oktave runter / hoch          Leertaste = Sustain
  (deutsche Tastaturbelegung)
  Ein angeschlossenes MIDI-Keyboard wird unter Audio/MIDI-Einstellungen aktiviert.

Wo liegen meine Einstellungen?
  %APPDATA%\Klirrwerk\SQN\settings.xml  (z. B. C:\Users\<Name>\AppData\Roaming\Klirrwerk\SQN)
  Aufnahmen (WAV) landen standardmaessig in  Dokumente-Nachbar "Musik\Sine Qua Non".
  Zum Zuruecksetzen den Ordner Klirrwerk\SQN loeschen.

Datenschutz
  SQN sendet von sich aus nichts: keine Telemetrie, kein Update-Check. Der KI-Zugriff ist
  aus, bis Du ihn einschaltest. Dann hoert SQN nur auf diesem Rechner zu. Was Dein
  KI-Programm liest, geht an dessen Anbieter.

VST3-Plugin
  Der Ordner "VST3" enthaelt "Sine Qua Non.vst3". Zum Ausprobieren in einer DAW nach
  C:\Program Files\Common Files\VST3 kopieren. Die Windows-Version des Plugins ist noch
  nicht in einer DAW getestet.

Fehler melden: bitte kurz beschreiben, was Du getan hast und was passiert ist.

ENGLISH
-------
This is a preview build for trying things out. There may be bugs. Thanks for testing!

Start
  1. Unzip the "Standalone" folder first (do not run it from inside the ZIP).
  2. Double-click "Sine Qua Non.exe".
  3. Windows SmartScreen will warn you because the file is not signed. Click
     "More info", then "Run anyway". No installation and no VC++ redistributable is needed.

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
  %APPDATA%\Klirrwerk\SQN\settings.xml
  Recordings (WAV) go to "Music\Sine Qua Non" by default. Delete the Klirrwerk\SQN folder
  to reset everything.

Privacy
  SQN sends nothing by itself: no telemetry, no update check. AI access is off until you
  switch it on. Then SQN listens only on this computer. What your AI program reads goes to
  that program's provider.

VST3 plug-in
  The "VST3" folder contains "Sine Qua Non.vst3". To try it in a DAW, copy it to
  C:\Program Files\Common Files\VST3. The Windows plug-in has not been tested in a DAW yet.

Licence: AGPLv3 - https://github.com/markus-fischbacher
