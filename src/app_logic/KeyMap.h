// SPDX-License-Identifier: AGPL-3.0-only
// The computer keyboard as a piano keyboard (standalone app only, docs/SPEC-oberflaeche-v1.0.md section 10): the row A S D F G H J K L
// is the white keys, W E T Z U (and O P) the black ones, Y and X move the octave down and up. Keys are matched by the character on
// the key (German layout: Z is on the top row, Y bottom left), as the spec names them. Plain C++, no JUCE.
#pragma once
#include <set>
#include <vector>

namespace sqn::app
{
struct NoteEvent
{
    bool on;
    int note;  // 0..127
};

// The semitone above the layout's C for a key character (lower case), or -1 when the key is no note key.
int semitoneForKey(int ch);
inline constexpr int kBaseNote = 60;    // the A key plays this note with octave shift 0 (C4)
inline constexpr int kMaxOctave = 4;    // shifts -4..+4

// Which keys are down, which note each one started (so that a key goes up with the note it started, even after an octave change).
class ComputerKeys
{
public:
    bool enabled() const { return enabled_; }
    // Turning it off releases every held note into `out`.
    void setEnabled(bool on, std::vector<NoteEvent>& out);
    int octave() const { return octave_; }
    void setOctave(int shift);
    // Returns true when the key belongs to the keyboard (the caller then swallows it). Key repeat (down while down) gives no event.
    bool keyDown(int ch, std::vector<NoteEvent>& out);
    bool keyUp(int ch, std::vector<NoteEvent>& out);
    void releaseAll(std::vector<NoteEvent>& out);
    // The characters that are down now (for polling the real key state: a key that is no longer down gets keyUp).
    std::vector<int> heldKeys() const;
    bool isNoteKey(int ch) const { return semitoneForKey(ch) >= 0; }

private:
    struct Held
    {
        int ch;
        int note;
    };
    bool enabled_ = true;
    int octave_ = 0;
    std::vector<Held> held_;
};
}
