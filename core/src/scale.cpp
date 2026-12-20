#include "sqn/scale.h"

namespace sqn::scale {

namespace {

// Order is part of the file format (Setting::Scale stores the index): only ever append.
const Info kTable[] = {
    {"chromatic", "Chromatisch", "Chromatic", 12, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
    {"major", "Dur", "Major", 7, {0, 2, 4, 5, 7, 9, 11}},
    {"minor", "Moll", "Natural minor", 7, {0, 2, 3, 5, 7, 8, 10}},
    {"harmonic_minor", "Harmonisch Moll", "Harmonic minor", 7, {0, 2, 3, 5, 7, 8, 11}},
    {"dorian", "Dorisch", "Dorian", 7, {0, 2, 3, 5, 7, 9, 10}},
    {"phrygian", "Phrygisch", "Phrygian", 7, {0, 1, 3, 5, 7, 8, 10}},
    {"pentatonic_major", "Pentatonik Dur", "Major pentatonic", 5, {0, 2, 4, 7, 9}},
    {"pentatonic_minor", "Pentatonik Moll", "Minor pentatonic", 5, {0, 3, 5, 7, 10}},
    {"triad_major", "Dreiklang Dur", "Major triad", 3, {0, 4, 7}},
    {"triad_minor", "Dreiklang Moll", "Minor triad", 3, {0, 3, 7}},
};
constexpr int kCount = static_cast<int>(sizeof kTable / sizeof kTable[0]);

int floorDiv(int a, int b) { return a / b - ((a % b != 0) && ((a < 0) != (b < 0)) ? 1 : 0); }

}  // namespace

int count() { return kCount; }

const Info& info(int index) { return kTable[index >= 0 && index < kCount ? index : 0]; }

int stepOffset(int scaleIndex, int root, int note, int step) {
    const Info& sc = info(scaleIndex);
    const int n = sc.count;
    step = step < -kMaxStep ? -kMaxStep : (step > kMaxStep ? kMaxStep : step);
    const int rel = note - (root < 0 ? 0 : (root > 11 ? 11 : root));
    const int oct = floorDiv(rel, 12);
    const int pc = rel - 12 * oct;
    int d0 = 0;
    for (int i = 0; i < n; ++i)
        if (sc.tones[i] <= pc) d0 = i;
    const int target = d0 + step;  // degree inside the octave of the note, may leave 0..n-1
    const int o2 = floorDiv(target, n);
    const int r2 = target - o2 * n;
    return o2 * 12 + sc.tones[r2] - sc.tones[d0];
}

}  // namespace sqn::scale
