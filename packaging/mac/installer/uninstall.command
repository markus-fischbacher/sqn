#!/bin/bash
# SPDX-License-Identifier: AGPL-3.0-only
# Removes what the SQN installer put on this Mac: VST3, AU, app, licence folder and the package receipts. Presets, settings and
# recordings stay unless the answer to the question is "ja" or "yes"; no answer keeps them.
# Every path that is deleted is written out here in full (tools/tests/test_installer.py holds that).
set -euo pipefail

say() { printf '%s\n' "$@"; }

confirmed() {  # <German question> <English question>
    local answer=""
    printf '\n%s\n%s\n' "$1" "$2"
    printf 'Tippe "ja" zum Löschen, Enter behält es. / Type "yes" to delete, Enter keeps it: '
    read -r answer || answer=""
    case "$answer" in
        ja|Ja|JA|yes|Yes|YES) return 0 ;;
        *) say "" "Behalten. / Kept."; return 1 ;;
    esac
}

main() {
    # As root, HOME may not be yours: the question about your files would look in the wrong place.
    if (( EUID == 0 )); then
        say "Bitte ohne sudo starten. / Please start without sudo." >&2
        exit 1
    fi
    if [[ "${HOME:-}" != /?* ]]; then
        say "Kein Benutzerordner. / No home folder." >&2
        exit 1
    fi

    say "Sine Qua Non (Formel-Synthesizer / formula synthesizer) wird entfernt / is being removed." \
        "Beende vorher DAW und App. / Quit your DAW and the app first." \
        "Dafür fragt macOS nach Deinem Passwort. / macOS asks for your password."
    sudo -v

    sudo rm -rf "/Library/Audio/Plug-Ins/VST3/Sine Qua Non.vst3"
    sudo rm -rf "/Library/Audio/Plug-Ins/Components/Sine Qua Non.component"
    sudo rm -rf "/Applications/Sine Qua Non.app"
    sudo rm -rf "/Library/Application Support/Klirrwerk/SQN"
    sudo rmdir "/Library/Application Support/Klirrwerk" 2>/dev/null || true  # only when empty
    local id
    for id in com.klirrwerk.sqn.pkg.vst3 com.klirrwerk.sqn.pkg.au com.klirrwerk.sqn.pkg.app com.klirrwerk.sqn.pkg.support; do
        if pkgutil --pkg-info "$id" > /dev/null 2>&1; then
            sudo pkgutil --forget "$id"
        fi
    done

    # Copies made by hand from the ZIP are not the installer's: named, not touched.
    local own
    for own in "$HOME/Library/Audio/Plug-Ins/VST3/Sine Qua Non.vst3" "$HOME/Library/Audio/Plug-Ins/Components/Sine Qua Non.component"; do
        if [[ -e "$own" ]]; then
            say "" "Noch da, von Hand kopiert (bitte selbst löschen) / Still there, copied by hand (delete it yourself):" "  $own"
        fi
    done

    if [[ -d "$HOME/Library/Klirrwerk/SQN" ]] && confirmed \
        "Auch Deine Einstellungen, eigenen Presets, Bausteine und Themes löschen (~/Library/Klirrwerk/SQN)?" \
        "Also delete your settings, own presets, blocks and themes (~/Library/Klirrwerk/SQN)?"; then
        rm -rf "$HOME/Library/Klirrwerk/SQN"
        rmdir "$HOME/Library/Klirrwerk" 2>/dev/null || true
    fi
    if [[ -d "$HOME/Music/Sine Qua Non" ]] && confirmed \
        "Auch Deine Aufnahmen löschen (~/Music/Sine Qua Non)?" \
        "Also delete your recordings (~/Music/Sine Qua Non)?"; then
        rm -rf "$HOME/Music/Sine Qua Non"
    fi
    say "" "Fertig. / Done."
}

main "$@"
