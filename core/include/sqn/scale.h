// Scales and chords for the Note-Index role (SPEC 1.0.7, "Rolle Note-Index"). A table of interval lists, no state.
//
// Every entry lists the tones of one octave in semitones above the root (ascending, first = 0). A chord is the same
// thing with fewer tones, so "step 2 of a minor triad" and "step 2 of a scale" use the same rule. Which entry is used and
// the root note are patch settings (Setting::Scale, Setting::ScaleRoot). Later quantizer features (strength, glide,
// custom tone lists, PLAN "Skalen-Quantisierer") read their target tones from this table too.
#pragma once

namespace sqn::scale {

inline constexpr int kMaxTones = 12;
inline constexpr int kMaxStep = 64;  // Note-Index values are limited to -64..64 (then rounded as integers)

struct Info {
    const char* key;      // stable name for files and MCP, English
    const char* nameDe;
    const char* nameEn;
    int count;            // tones per octave
    int tones[kMaxTones];
};

int count();
const Info& info(int index);  // index outside 0..count()-1 gives entry 0 (chromatic)

// Semitone offset to add to `note` (MIDI note number, any integer) for `step` steps in scale `scaleIndex` with the key
// root pitch class `root` (0..11, 0 = C). Rule: the played note counts as scale degree d0 = the nearest tone at or below
// it in the key (so a note that is in the key is exactly that degree, a note outside the key keeps its distance to the
// tone below); step 0 always gives offset 0. Steps are counted in degrees, a step past the last tone of the octave
// continues in the next octave (negative steps go down, floor division, no mirroring at 0). Deterministic, integers only.
int stepOffset(int scaleIndex, int root, int note, int step);

}  // namespace sqn::scale
