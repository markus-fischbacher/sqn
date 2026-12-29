# In Ableton Live and Logic Pro

In a DAW SQN is an instrument on a track. The DAW delivers notes and tempo, SQN delivers the sound. SQN has no keyboard and no recording of its own there, because the DAW does both better.

## Ableton Live

1. In the plug-in settings switch on the folder that holds SQN, then **Rescan**. After the installer (`.pkg`) that is "Use VST3 Plug-In System Folders". After the ZIP it is your own folder, which Live does not scan by itself: "Use VST3 Plug-In Custom Folder", then choose `Library/Audio/Plug-Ins/VST3` in your user folder.
2. Drag **Sine Qua Non** from the plug-ins onto a MIDI track.
3. Play your MIDI keyboard or write notes into a clip. The track has to be armed for the keyboard to arrive.

**Automation:** Live does not show all parameters by itself. Press **Configure** in the title bar of the device and then move the knob in SQN that you want to automate.

## Logic Pro

1. Create a software instrument track.
2. In the instrument field, among the AU instruments, choose **Klirrwerk**, then **Sine Qua Non**.
3. If it is missing from the list, let the Plug-in Manager check it again.

## What holds in both

- **Saving:** your sound is stored in the project. Save the project and it is back when you open it. To use it in other projects, also save it as a [preset](presets.md).
- **Tempo:** formulas with `beat` follow the tempo of the DAW. While playback is stopped, SQN counts on by itself, so you can still play.
- **Undo:** SQN has its own history with **Undo** and **Redo** in its header.

[First steps](first-steps.md)
