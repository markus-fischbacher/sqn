# In Ableton Live und Logic Pro

In einer DAW ist SQN ein Instrument auf einer Spur. Die DAW liefert Noten und Tempo, SQN liefert den Ton. Eine eigene Klaviatur und eine Aufnahme hat SQN dort nicht, weil die DAW beides besser kann.

## Ableton Live

1. Schalte in den Einstellungen bei den Plug-ins den Ordner ein, in dem SQN liegt, und lass neu suchen (**Rescan**). Nach dem Installer (`.pkg`) ist das „Use VST3 Plug-In System Folders“. Nach dem ZIP ist es Dein eigener Ordner, den Live nicht von selbst durchsucht: „Use VST3 Plug-In Custom Folder“, dann `Library/Audio/Plug-Ins/VST3` in Deinem Benutzerordner wählen.
2. Zieh **Sine Qua Non** aus den Plug-ins auf eine MIDI-Spur.
3. Spiele Dein MIDI-Keyboard oder schreibe Noten in einen Clip. Die Spur muss scharf geschaltet sein, damit das Keyboard ankommt.

**Automation:** Live zeigt nicht von selbst alle Parameter. Drücke in der Titelleiste des Geräts **Konfigurieren** und bewege dann in SQN den Regler, den Du automatisieren willst.

## Logic Pro

1. Lege eine Software-Instrument-Spur an.
2. Wähle im Instrumenten-Feld unter den AU-Instrumenten **Klirrwerk**, dann **Sine Qua Non**.
3. Fehlt es in der Liste, lass es im Plug-in-Manager neu prüfen.

## Was in beiden gilt

- **Speichern:** Dein Klang steckt im Projekt. Speicherst Du das Projekt, kommt er beim Öffnen wieder. Willst Du ihn in anderen Projekten benutzen, speichere ihn zusätzlich als [Preset](presets.md).
- **Tempo:** Formeln mit `beat` folgen dem Tempo der DAW. Steht die Wiedergabe, zählt SQN selbst weiter, damit Du trotzdem spielen kannst.
- **Rückgängig:** SQN hat seinen eigenen Verlauf mit **Zurück** und **Wieder** in seiner Kopfzeile.

[Erste Schritte](erste-schritte.md)
