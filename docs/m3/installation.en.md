# Sine Qua Non, formula synthesizer: installing the beta

[Deutsche Fassung](installation.md) (authoritative)

As of 28 December 2026, for the beta 0.3.0-beta.1. Download: [Releases](https://github.com/markus-fischbacher/sqn/releases). What has been tried is listed [at the end](#what-has-not-been-tried).

## Two ways

Both contain the same programs. Use only one of them, otherwise your DAW finds two copies.

- **Installer** (`SQN-<version>-<build>-mac-arm64.pkg`), the easier way: it copies everything to the right place and asks for an administrator's password.
- **ZIP** (`SQN-<version>-<build>-mac-arm64.zip`): you copy three files yourself. Works without an administrator if you put the app into a folder of your own instead of "Applications".

## With the installer

1. Quit your DAW. If you had installed SQN from the ZIP before, first move the three files from the table under "Install from the ZIP" to the Trash.
2. Download the `.pkg` and double-click it. macOS blocks the file the first time; the reason is [below](#why-macos-warns-you). The message says that the file was not opened (“… .pkg” Not Opened). Click **Done**, not “Move to Trash”.
3. Apple menu → **System Settings** → **Privacy & Security**, scroll down to **Security**, click **Open Anyway** and confirm.
4. Follow the installer. Under "Customize" you can leave out the VST3, the AU or the app.
5. Restart your DAW. In **Ableton Live** (Settings → Plug-Ins): switch on "Use Audio Units" (v2) or "Use VST3 Plug-In System Folders", then **Rescan**.

Continue with [The first sound](#the-first-sound).

- **Newer version:** quit the DAW and the app, run the new installer. It replaces the old programs completely.
- **Uninstall:** in Finder Go → Go to Folder…, type `/Library/Application Support/Klirrwerk/SQN` and double-click `Uninstall Sine Qua Non.command` there. Your presets and recordings stay unless you type "yes".

## What the ZIP contains

A ZIP `SQN-<version>-<build>-mac-arm64.zip` (SQN is short for Sine Qua Non, `<build>` the short id of the source code), about 23 MB. Unzipped it is a folder of the same name (about 50 MB):

| In the folder | What it is |
| --- | --- |
| `Sine Qua Non.vst3` | plug-in, VST3 format |
| `Sine Qua Non.component` | plug-in, AU (Audio Unit) format |
| `Sine Qua Non.app` | the app, plays without a DAW |
| `README.txt` | a short form of these steps, German and English |
| `CHANGELOG.md` | what is new |
| `LICENSE`, `THIRD_PARTY_LICENSES.md`, `SBOM.spdx.json`, `licenses/` | licences and bill of materials |
| `SOURCE.txt` | where the source code of exactly this build is |

## You need

- a Mac with **Apple Silicon** (M1 or newer) and **macOS 11** or newer. Intel Macs do not work.
- Ableton Live (VST3 or AU) or Logic Pro (AU). Without a DAW the app is enough. This version has not been tested by hand in Logic; the last one was an earlier build (23 December 2026).
- about 150 MB of free space for the ZIP, the unzipped folder and the installed files.

## Why macOS warns you

The beta is only ad-hoc signed and not notarized by Apple. macOS does not know the publisher and blocks downloaded files. Follow these steps only with files from our [Releases](https://github.com/markus-fischbacher/sqn/releases) page.

## Install from the ZIP

1. Download and unzip (double-click). Safari may already have unzipped it: then the folder itself is in "Downloads".
2. **Remove the quarantine flag.** macOS marks downloads. Open Terminal, type `xattr -dr com.apple.quarantine ` (with a trailing space), drag the unzipped folder into the window and press Return. No message appears.
3. Copy the files. Finder hides the `Library` folder in your user folder: use Go → Go to Folder… (Shift+Cmd+G) and type the path from the table. Create `VST3` or `Components` if missing.

| File | Folder |
| --- | --- |
| `Sine Qua Non.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `Sine Qua Non.component` | `~/Library/Audio/Plug-Ins/Components/` |
| `Sine Qua Non.app` | `Applications` |

`~` is your user folder.

4. Quit your DAW completely and start it again.

## The first sound

- **App:** open `Sine Qua Non` from "Applications", choose a starting point (for example "Bass") and play the keys A, S, D, F.
- **DAW:** create a MIDI or instrument track, put Sine Qua Non on it (Logic: AU Instruments → Klirrwerk → Sine Qua Non), arm the track and play.

Start quietly. No sound? Click the level meter at the top of the window.

## If macOS still blocks it

For the app (Apple documents this for apps):

1. Try to open the app and close the message.
2. Apple menu → **System Settings** → **Privacy & Security**, scroll to **Security**.
3. Click **Open Anyway**. The button stays for about an hour after your attempt.
4. Confirm ("Open") and enter your login password.

The old way (Control-click → Open) no longer works since macOS 15 (Sequoia).

Apple does not document a separate way for plug-ins inside a DAW. If you skipped step 2 and the DAW does not find or load SQN, remove the quarantine flag from the copied files and start the DAW again. In Terminal, all on one line:

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"Sine Qua Non.vst3" ~/Library/Audio/Plug-Ins/Components/"Sine Qua Non.component" "/Applications/Sine Qua Non.app"
```

If one of the three files is not there, `xattr` only says so for that one.

## Finding the plug-in

**Ableton Live** (Settings → Plug-Ins):

- AU: turn on "Use Audio Units" (v2).
- VST3: Live does not read your user folder by itself. Turn on "Use VST3 Plug-In Custom Folder" and select `~/Library/Audio/Plug-Ins/VST3` with "Browse".
- Click **Rescan**. If SQN is still missing, hold Option and click "Rescan".
- Automation: Live does not list every knob. Press "Configure" in the plug-in title bar and move the knob in SQN.

**Logic Pro:** restart Logic. It checks new Audio Units at the start. If SQN is missing, open the Plug-in Manager (Logic Pro → Settings → Plug-in Manager), select SQN and choose "Reset & Rescan Selection". If SQN is not listed there either, restart the Mac.

## Installing a newer version from the ZIP

1. Quit the DAW and the app.
2. Move the three old files (table above) to the Trash. This way nothing old stays between the new files.
3. Install as above, **including step 2** (quarantine). Every download is marked anew.

Your settings, presets and recordings stay, they are elsewhere. Projects using SQN find the new version because the ids stay the same. A sound that the new version saved with new features may not open in an older one; keep the old ZIP if you want to go back, and copy important projects first.

## Where your files are

| Location | Content |
| --- | --- |
| `~/Library/Klirrwerk/SQN/` | settings (`settings.xml`, which also holds the app's last sound), folders `Presets`, `Blocks`, `Themes`, `mcp` (token of the AI access) |
| `~/Music/Sine Qua Non/` | recordings made in the app (default, can be changed) |
| where you put them | `.sqnpatch` files and diagnostics files |
| your DAW projects | the sound of every SQN track |

## Uninstall (installed from the ZIP)

1. Quit the DAW and the app.
2. Move the three files from the table under "Install from the ZIP" to the Trash.

The places in the table above **stay** on your Mac. Only if you want to remove **everything**:

3. also delete `~/Library/Klirrwerk/SQN/` and `~/Music/Sine Qua Non/`. Your presets and recordings are then gone.
4. If you had set up AI access, remove the entry for SQN from your AI program.

Projects using SQN will report a missing plug-in. What macOS and your DAW cache themselves (for example the plug-in list) is not listed here.

## What has not been tried

As of 28 December 2026:

- **Checked** with a locally built package: file names, sizes, ad-hoc signature, arm64, that `xattr -dr` removes the mark in the unzipped folder and the signature is still valid afterwards.
- **Installer:** installed, installed over, plug-ins and app checked and uninstalled on a fresh GitHub machine, without windows. Tried by hand on 27 December 2026 with a package without the download mark: fine. Downloaded with a browser from the draft release on 28 December 2026: macOS blocks it as described, “Open Anyway” starts the installer.
- **Not executed:** with the ZIP the installation itself (nothing was copied into the plug-in folders or "Applications"), the steps in Ableton Live and Logic Pro with this package, the rescan of the Audio Unit, installing over an older version, and uninstalling.

## Sources (read 24 December 2026, not read again on 27 December)

- [Apple: open an app from an unidentified developer](https://support.apple.com/guide/mac-help/mh40616/mac)
- [Apple: safely open apps on your Mac](https://support.apple.com/en-us/102445)
- [Apple Developer: change in macOS Sequoia](https://developer.apple.com/news/?id=saqachfa)
- [Ableton manual: using plug-ins](https://www.ableton.com/en/live-manual/12/using-plug-ins/)

Not checked against vendor documentation: the `xattr` command and the Logic Pro steps.
