// SPDX-License-Identifier: AGPL-3.0-only
// What render_preview tells a client that cannot hear about a rendered sound (spec 5.2): numbers (sound.cpp) and a
// picture (picture.cpp). Only + - * /, sqrt, the project's own math and meter.h, so the same samples give the same
// values on every machine.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sqn::mcp {

struct PlayedNote {
    double start = 0.0, hold = 1.0;  // seconds
    int note = 48, velocity = 100;
};

// A rendered preview; NaN and infinity count as silence.
struct Signal {
    std::vector<double> l, r;
    double rate = 48000.0;
};

// The borders of the energy bands, in Hz, and the names of the bands between them.
inline constexpr std::array<double, 4> kBandEdges{80.0, 300.0, 2000.0, 8000.0};
inline constexpr std::array<const char*, 5> kBandNames{"below_80hz", "80_to_300hz", "300_to_2000hz", "2000_to_8000hz", "above_8000hz"};

// Every value without a meaning for this sound is empty (silence: all of them).
struct SoundValues {
    bool silent = true, stillSounding = false;
    std::optional<double> brightnessHz, attackMs, decayMs, levelAtReleaseDb, releaseMs, pitchHz, pitchCents, noiseShare, width,
        monoLossDb, balanceDb;
    std::optional<std::array<double, 5>> energyShare;
};
SoundValues analyse(const Signal& s, const std::vector<PlayedNote>& notes, double tuningA4);
std::string soundJson(const SoundValues& s);
// ,"pitch_hz":...,"pitch_cents_from_note":... of notes[index], measured where it is held and no other note is; null if
// that is too short or has no clear pitch.
std::string pitchAloneMembers(const Signal& s, const std::vector<PlayedNote>& notes, size_t index, double tuningA4);

// What the macro test compares: the same notes at two positions of a macro.
struct Profile {
    std::optional<double> lufs, brightnessHz, width, attackMs, releaseMs;
    std::vector<double> cells;  // dB per half-octave band and time step
};
Profile profile(const Signal& s, const std::vector<PlayedNote>& notes);
// {"level_change_db":...,"brightness_change_octaves":...,"spectrum_change_db":...,"width_change":...,
// "attack_change_ms":...,"release_change_ms":...,"verdict":"..."}
std::string changeMembers(const Profile& at0, const Profile& at1);

std::string noteName(int note);  // "C3" is note 48, as the note parameter is described
// The picture of spec 5.2 as a PNG file: level over time, a spectrogram with a logarithmic frequency axis, the notes.
std::string picturePng(const Signal& s, const std::vector<PlayedNote>& notes, int& width, int& height);

}  // namespace sqn::mcp
