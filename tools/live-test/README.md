# SQN live test (Ableton Live remote control)

Automates the Live part of [`docs/TESTPROTOKOLL-phase1.md`](../../docs/TESTPROTOKOLL-phase1.md). German setup guide: [`docs/live-test.md`](../../docs/live-test.md).

```
Live <- SQN_Test (Remote Script, inside Live) <-- 127.0.0.1:47691 + token -- run.py (outside Live) -> build/live-test/report.md + WAVs
```

- `SQN_Test/` is a Live Remote Script (Control Surface). It listens on **127.0.0.1 only** (port 47691, `SQN_TEST_PORT` overrides), writes a random token to `~/Library/Application Support/SQN_Test/token.json` (mode 0600) at start and deletes it on exit. Every request needs the token. Wire format: line-delimited JSON, `{"hello": token}` first, then `{"id", "op", "params", "timeout"}`. All Live Object Model access runs on Live's main thread: `update_display` drains a job queue (30 ms budget per tick), slow ops are generators that yield between ticks, so Live never blocks. It only addresses tracks named `SQN_TEST_*` and only creates/deletes those. No network beyond loopback, no telemetry.
- `run.py` (Python 3.9+, stdlib only) runs the steps for VST3, then AU. It records the master output through an audio track with input "Resampling", analyses the WAVs (`wav_analysis.py`: silence, NaN/Inf, peak against the −1 dBFS limiter ceiling, click check on the second difference) and writes the German report.
- `tests/`: unit tests without Live (`python3 -m unittest discover -s tools/live-test/tests`; also ctest test `sqn_live_test_tools` when Python 3 is found).

## Use

```sh
tools/live-test/install.sh                     # symlink into ~/Music/Ableton/User Library/Remote Scripts
# Live > Settings > Link, Tempo & MIDI > Control Surface: SQN_Test (Input/Output: None)
tools/live-test/restart_live.sh               # quit Live (Don't Save, delete temp recordings), start again
tools/live-test/cycle.sh                       # all of it: build, ctest, install VST3+AU, codesign, auval, restart Live, run.py (--no-build, --no-live)
python3 tools/live-test/run.py --dry-run       # connection, plugin found?
python3 tools/live-test/run.py                 # the run
python3 tools/live-test/run.py --list-params   # what the LOM shows for a fresh SQN
tools/live-test/uninstall.sh
```

Run it in an otherwise idle Live. It sets tempo 120 and launch quantization "None", creates `SQN_TEST_*` tracks, plays through the speakers, and at the end (also after an error) deletes its tracks and restores tempo and quantization.

## Automated

| Protocol | Step |
| --- | --- |
| 1.1, 1.2, 11.1 | plugin found under VST3 / Audio Units in Live's browser, loads on a MIDI track |
| 1.3, 2.1, 11.1 | Init: note C3 recorded (2 bars): not silent, no NaN, peak ≤ −1 dBFS (+0.1 dB margin), no clicks |
| 2.8 | 6-note chord at velocity 127: peak ≤ −1 dBFS (Init preset only); Master and K1 at the Init values for the note and chord takes (the racks are saved far down), restored afterwards; a rack without Master gives `manuell` |
| 5.5 | m1, k1, Master visible in the LOM parameter list |
| 5.2–5.4 | k1 (else Master) low vs high: level differs by > 1 dB; m1 set and read back |
| 5.6 | clip envelope on k1: parameter follows while playing, level falls in the recording |
| 9.5, 11.2 | by hand (`--h2-reopen` covers saving and opening a Set for phase 3) |

### Per protocol row (effects rack and dev mailbox, `live_checks.py`)

These run on VST3 after the steps above and write their result per protocol row (`rowcover.py`, same JSON lines as the C++ tests, into `build/product/rows/sqn_live_tests.jsonl`), so `sqn_auto_fill` fills the "Ergebnis" column. A row is `auto ok` only if its checks ran and passed; without Live (or without the rack or mailbox) the rows say `auto: nicht gelaufen`.

| Row | Check |
| --- | --- |
| P2-3.7 | Morph1, XY X, XY Y automated: parameter follows, level changes, no click |
| P2-3.4 | K1 bound to M1 (and Reverb Mix to M2) automated: sound unchanged, the plug-in reports the ignored move once per 2 s (mailbox `state`); the hint text is in `sqn_ui_tests` |
| P2-7.9 | all 19 effect names in Live's list, switches show Off/On, Reverb Mix and Delay Feedback automated without click; the order at the end of the list is `sqn_host_params_tests` |
| P2-7.11 | Delay 1/8 at 120 and 60 BPM: echo spacing 0.25 s / 0.5 s; tempo change while playing: no click |
| P1-5.7 | rename K1 to "Cutoff" (mailbox): Live's list shows it, the recorded envelope stays and still plays, empty name gives "K1" again; the double-click is `sqn_ui_tests` |
| P2-7.8, P2-7.10, P2-11.7 | only the parts Live can do are checked and reported as "(Teil)" (reported tail, tail audible in playback; plug-in state through Live's track copy; slot switch automated with fade). Export dialog, Set file and restart, recording a window gesture stay by hand; these rows get no auto entry |

`python3 tools/live-test/run.py --fx-only P2-7.9,P1-5.7` runs a subset, `--no-fx` skips them all.

**Rack for these checks:** Live shows scripts only configured parameters, so `make_racks.py` copies Maxx's saved rack "SQN Test VST3" into "SQN Test FX VST3" (next to it in the user library) and adds the 19 effect controls and "Slot 1..8 On" to its configured list by VST3 parameter ID (hash of the host ID, 31 bits). `cycle.sh` runs it before Live.

**Dev mailbox** (`dev_mailbox.py` ↔ `src/plugin/DevMailbox.cpp`): Live cannot choose a patch in the plug-in, rename or bind a knob, and its API cannot see what the plug-in did with the host's automation. A developer build (`SQN_DEV_TOOLS=ON`, which `cycle.sh` uses) polls `<user dir>/dev/commands/*.json` every 200 ms on the message thread (only once that folder exists; run.py creates it) and answers into `dev/results/`. Files only, no socket, no network, and never in a release: the marker `SQN-DEV-MAILBOX-MARKER` is scanned for by `ctest sqn_dev_tools_guard` (absent without the option, present with it). The audio thread never touches it. Commands: `ping`, `state` (also the state hash, program, preset, dice and block load), `clear_ignored`, `reset_load`, `host_param`, `set_param`, `load_patch` and `sound` (only files inside `dev/` or the repository), `preset`, `load_preset`, `save_as`, `rename_preset`, `initialise`, `ab`, `throw`, `undo`, `redo`, `preview`, `stop_preview`, `bind`, `bind_fx`, `unbind`, `rename`. Isolation: `restart_live.sh` starts Live with `SQN_USER_DIR=~/Library/Klirrwerk/SQN-livetest` (`SQN_LIVETEST_DIR` overrides), and `dev_mailbox.py` uses that folder by default, so an SQN standalone app or another developer build running at the same time does not take commands meant for the plug-in in Live (a standalone never polls the mailbox unless `SQN_DEV_MAILBOX_STANDALONE` is set). If you start Live by hand, set `SQN_USER_DIR` for it the same way. Python: `Mailbox(user_dir).call("rename", knob="k1", name="Cutoff")`.

The rest stays manual; the report lists each step with its reason (GUI, hearing decisions, Logic, the general steps do not choose factory presets (the report still gives the old reason "one host program"; SQN reports 128 program places, which the phase 3 checks use), Live's API has no pitch-bend envelope).

## The "Konfigurieren" issue and the racks

Live gives a Remote Script only the parameters of a VST3/AU that were *configured* (Configure button), plus "Device On". SQN has 107 host parameters, so a fresh instance shows one, and plugin-native presets do not keep the configuration. Workaround: two Instrument Racks with SQN configured (Master, m1, k1), saved in the user library as `Presets/Instruments/Instrument Rack/SQN Test VST3` and `SQN Test AU` (how to build them: `docs/live-test.md`).

- `run.py` looks them up with `browser.search {category: "user_library", under: [Presets, Instruments, Instrument Rack]}`, loads the rack and addresses the plugin as device 0 → chain 0 → device 0. Device ops (`device.params`, `device.param`, `clip.envelope`) take optional `chain` and `inner` next to `device` for this.
- No rack (or the plugin inside shows only "Device On"): falls back to the bare plugin; parameter steps are then `manuell`, not `nok`. The report names the way that was used ("Ladeweg").
- `run.py --list-params` and `--dry-run` also say whether the rack was found.
- Not verified in a running Live: that `clip.automation_envelope` works for a plugin parameter inside a rack. If Live refuses, step 5.6 is reported `manuell`.

## The Mac in use (`mac_ui.py`)

System Events sends keys to whatever application is in front, not to the one a script names; on 2026-12-24 a run typed a file path into the text field of another app. So the live test **sends no keys and does not use the clipboard**. `mac_ui.py` is the only code that drives Live's windows: menu items and buttons of the Live process (accessibility), which cannot reach another app. It acts only while Live is in front or the Mac has had no input for `SQN_UI_QUIET_S` (120 s), waits `SQN_UI_WAIT_S` (600 s) for that and then skips. `restart_live.sh` quits or starts Live only when nobody is at work, and starts it in the background (`open -g`). There is no "Save As" (its folder would need typing) and no dialog stays open: every step that can open one runs inside `no_dialog_left()`, which cancels it also after an error or a kill, and `restart_live.sh` cancels first. Add new window actions there, never a `keystroke`; `tests/test_mac_ui.py` checks both.

## Phase 3 (`live_phase3.py`)

Rows `P3-2.x` of [`docs/TESTPROTOKOLL-phase3.md`](../../docs/TESTPROTOKOLL-phase3.md), for VST3 and (H1, H2) AU: Live's preset list; "Program" in the parameter list and automated; a chosen program never overwrites a changed sound (Live repeats its stored "Program" value after restoring a state; track duplicate, device delete and undo, and with `--h2-reopen` a saved Set); whole patch changes and a dice throw under a held note (gap, click, NaN, block load); dice undo/redo as Live sees it; "listen" in the library. They run after the other checks by default.

```sh
SQN_LIVETEST_DIR="$PWD/build/live-test/user" tools/live-test/cycle.sh --reopen   # everything, the full run
tools/live-test/cycle.sh --phase3 --reopen      # only the phase 3 Live checks
python3 tools/live-test/run.py --phase3-only    # against a Live that already runs; --no-phase3 skips them
```

- **Racks:** `make_racks.py` also writes "SQN Test P3 VST3" (the FX rack plus JUCE's program parameter, VST3 ID `'prst'`). The AU uses "SQN Test AU".
- **`--h2-reopen`** restarts Live twice (`restart_live.sh <set>`). The Set is a copy of `build/live-test/h2 Project/template.als` (or `SQN_LIVE_TEMPLATE`), a Set saved by this Live version inside a project folder, so a plain save needs no question. Make it once: an empty Set, File > Save Live Set As, that name. Without it Live's default Set is copied; if Live then asks, the dialog is cancelled and the row is not run. It needs an unlocked screen and the Accessibility right.
- **Instances:** several plug-ins poll the same mailbox folder. A command says which one it means (`to`, `not`, `where` = the value of a host parameter); the check marks its instance with a Master value of its own.
- **Extra ops** of `SQN_Test`: `device.preset`, `device.delete_and_undo`. After updating this folder restart Live; if the symlink points to another checkout, run that checkout's `install.sh` first.

## Provenance

Socket server, executor, browser walk and clip-envelope writing are derived from MidiBakery, a Remote Script by the same author, used here under AGPL-3.0-only with the author's agreement.
