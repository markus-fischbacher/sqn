# Sine Qua Non, formula synthesizer: installing the beta

[Deutsche Fassung](installation.md) (authoritative)

As of 24 December 2026. **Draft for the beta (M3).** No Mac package is published for download yet. `tools/package-mac.sh` builds it (version 0.2.0): a ZIP `SQN-<version>-<commit>-mac-arm64.zip` with `Sine Qua Non.vst3`, `Sine Qua Non.component`, `Sine Qua Non.app`, a short form of these steps (`README.txt`), the licences and `SOURCE.txt` (the source code of exactly this build). Walk through this note once with the real package before sending it out.

## You need

- a Mac with **Apple Silicon** (M1 or newer) and **macOS 11** or newer. Intel Macs do not work.
- Ableton Live (VST3 or AU) or Logic Pro (AU). Without a DAW the app is enough.

## Why macOS warns you

The beta is only ad-hoc signed and not notarized by Apple. macOS does not know the publisher and blocks downloaded files. Follow these steps only with files from the link we sent you.

## Install

1. Download and unzip.
2. **Remove the quarantine flag.** macOS marks downloads. Open Terminal, type `xattr -dr com.apple.quarantine ` (with a trailing space), drag the unzipped folder into the window and press Return. No message appears.
3. Copy the files (in Finder: Go → Go to Folder…; create `VST3` or `Components` if missing):

| File | Folder |
| --- | --- |
| `Sine Qua Non.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `Sine Qua Non.component` | `~/Library/Audio/Plug-Ins/Components/` |
| `Sine Qua Non.app` | `Applications` |

`~` is your user folder.

4. Quit your DAW completely and start it again.

## If macOS still blocks it

For the app (Apple documents this for apps):

1. Try to open the app and close the message.
2. Apple menu → **System Settings** → **Privacy & Security**, scroll to **Security**.
3. Click **Open Anyway**. The button stays for about an hour after your attempt.
4. Confirm ("Open") and enter your login password.

The old way (Control-click → Open) no longer works since macOS 15 (Sequoia). Apple does not document a separate way for plug-ins inside a DAW. Use step 2 above (remove the quarantine flag).

## Finding the plug-in

**Ableton Live** (Settings → Plug-Ins):

- AU: turn on "Use Audio Units" (v2).
- VST3: Live does not read your user folder by itself. Turn on "Use VST3 Plug-In Custom Folder" and select `~/Library/Audio/Plug-Ins/VST3` with "Browse".
- Click **Rescan**. If SQN is still missing, hold Option and click "Rescan".
- Automation: Live does not list every knob. Press "Configure" in the plug-in title bar and move the knob in SQN.

**Logic Pro:** restart Logic. If SQN is missing, open the Plug-in Manager (Logic Pro → Settings → Plug-in Manager), select SQN and choose "Reset & Rescan Selection".

## Where your files are

| Location | Content |
| --- | --- |
| `~/Library/Klirrwerk/SQN/` | `settings.xml`, folders `Presets`, `Blocks`, `Themes` |
| `~/Music/Sine Qua Non/` | recordings made in the app (default, can be changed) |
| your DAW projects | the sound of every SQN track |

## Uninstall

1. Quit the DAW and the app.
2. Move the three files from the table under "Install" to the Trash.
3. Only if you want to remove **everything**: also `~/Library/Klirrwerk/SQN/` and `~/Music/Sine Qua Non/`. Your presets and recordings are then gone.

Projects using SQN will report a missing plug-in.

## Sources (read 24 December 2026)

- [Apple: open an app from an unidentified developer](https://support.apple.com/guide/mac-help/mh40616/mac)
- [Apple: safely open apps on your Mac](https://support.apple.com/en-us/102445)
- [Apple Developer: change in macOS Sequoia](https://developer.apple.com/news/?id=saqachfa)
- [Ableton manual: using plug-ins](https://www.ableton.com/en/live-manual/12/using-plug-ins/)

Not checked against vendor documentation: the `xattr` command and the Logic Pro steps.
