# Install the SQN Host Test (probe release)

This is a **test plugin**, not the synth. It only checks how Ableton Live and Logic Pro handle things the
synth will need (parameters, text input, transport). It plays a quiet sine per MIDI note. It is part of the
release probe: it tests the path from tag to installer to GitHub release.

- Mac with **Apple Silicon** only (no Intel).
- **Not notarized**, only ad-hoc signed. After a download, macOS Gatekeeper blocks it. That is expected.

## Install with the .pkg

1. Download `SQN-Host-Test-<version>.pkg`.
2. Right-click the file, choose **Open**, then **Open** again. If there is no such button: try to open it once,
   then go to **System Settings → Privacy & Security**, scroll down and click **Open Anyway**.
3. Follow the installer (it asks for your password).
4. Restart your DAW and rescan plugins.

Files go to the system folders (Live does not scan the VST3 user folder by default):

- `/Library/Audio/Plug-Ins/VST3/SQN Host Test.vst3`
- `/Library/Audio/Plug-Ins/Components/SQN Host Test.component`

## Install from the .zip (manual)

Unzip, then clear the quarantine flag and copy the two bundles to the folders above:

```sh
xattr -dr com.apple.quarantine "SQN Host Test.vst3" "SQN Host Test.component"
```

## Uninstall

```sh
sudo rm -rf "/Library/Audio/Plug-Ins/VST3/SQN Host Test.vst3" "/Library/Audio/Plug-Ins/Components/SQN Host Test.component"
```
