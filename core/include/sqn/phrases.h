// Note scripts and the phrases that sounds are measured with: the factory preset level rule (sqn_levels), the listening
// tools and the dice safety net (docs/SPEC-wuerfel-v0.1.md 8.1) play the same notes. JUCE-free, header only.
//
// Note script (text): one note per line, `time note velocity length`, separated by blanks, `;` also ends a line,
// `#` starts a comment. time and length in seconds, note as MIDI number or name (C3 = 48, middle C is C4 = 60,
// `#` is written `s`: Cs3), velocity 1..127 (decimals allowed). Built-in script "ref" is the fixed sequence of the benchmark hashes.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "sqn/engine.h"

namespace sqn {

struct Note {
    double time = 0, length = 1;
    int note = 60;
    double velocity = 100;  // 1..127 (decimals allowed)
};

inline bool parseNoteName(const std::string& s, int& out) {
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (end != s.c_str() && *end == 0) return out = static_cast<int>(v), v >= 0 && v <= 127;
    static const int base[7] = {9, 11, 0, 2, 4, 5, 7};  // A B C D E F G
    if (s.size() < 2 || s[0] < 'A' || s[0] > 'G') return false;
    size_t i = 1;
    int semis = base[s[0] - 'A'];
    if (s[i] == 's') ++semis, ++i;
    else if (s[i] == 'b') --semis, ++i;
    if (i >= s.size()) return false;
    const int oct = std::atoi(s.c_str() + i);
    out = (oct + 1) * 12 + semis;
    return out >= 0 && out <= 127;
}

// The fixed sequence of the benchmark hashes (core README): 2 s at 48 kHz, blocks of 128.
inline const char* refScript() { return "0 C2 114.3 1.0666666667; 0.1333333333 G2 76.2 1.2"; }

// Returns false and sets `error` on a bad line. A name "ref" selects the built-in script.
inline bool parseScript(const std::string& textIn, std::vector<Note>& notes, std::string& error) {
    const std::string text = textIn == "ref" ? refScript() : textIn;
    std::string norm = text;
    std::replace(norm.begin(), norm.end(), ';', '\n');
    std::istringstream in(norm);
    std::string line;
    int lineNo = 0;
    notes.clear();
    while (std::getline(in, line)) {
        ++lineNo;
        line = line.substr(0, line.find('#'));
        std::istringstream ls(line);
        std::string t, n, v, l, extra;
        if (!(ls >> t)) continue;
        if (!(ls >> n >> v >> l) || (ls >> extra)) return error = "line " + std::to_string(lineNo) + ": expected: time note velocity length", false;
        Note x;
        x.time = std::atof(t.c_str());
        x.length = std::atof(l.c_str());
        x.velocity = std::atof(v.c_str());
        if (!parseNoteName(n, x.note)) return error = "line " + std::to_string(lineNo) + ": bad note '" + n + "'", false;
        if (!(x.time >= 0) || !(x.length > 0) || !(x.velocity >= 1 && x.velocity <= 127))
            return error = "line " + std::to_string(lineNo) + ": time >= 0, length > 0, velocity 1..127", false;
        notes.push_back(x);
    }
    if (notes.empty()) return error = "empty note script", false;
    return true;
}

// An event at an absolute sample position.
struct TimedEvent {
    long long pos;
    MidiEvent e;
};

// The notes as events in order; `totalFrames` = the last note-off plus `tail` seconds.
inline std::vector<TimedEvent> toEvents(const std::vector<Note>& notes, double sr, long long* totalFrames, double tail) {
    std::vector<TimedEvent> ev;
    long long end = 0;
    for (const Note& n : notes) {
        const long long on = std::llround(n.time * sr), off = std::llround((n.time + n.length) * sr);
        MidiEvent a;
        a.type = MidiEvent::Type::NoteOn;
        a.note = n.note;
        a.value = static_cast<float>(n.velocity / 127.0);
        ev.push_back({on, a});
        MidiEvent b;
        b.type = MidiEvent::Type::NoteOff;
        b.note = n.note;
        ev.push_back({std::max(off, on + 1), b});
        end = std::max(end, off);
    }
    std::stable_sort(ev.begin(), ev.end(), [](const TimedEvent& x, const TimedEvent& y) { return x.pos < y.pos; });
    *totalFrames = end + std::llround(tail * sr);
    return ev;
}

// The typical phrase of a factory preset, template or dice type (120 bpm, so one beat = 0.5 s); `tail` = seconds after
// the last note-off that count for the loudness.
struct Phrase {
    const char* key;
    const char* script;
    double tail;
};

inline const Phrase* phrases(size_t& n) {
    static const Phrase defs[] = {
        {"init", "0 C3 100 0.4; 0.5 E3 100 0.4; 1 G3 100 0.4; 1.5 C4 100 0.4; 2.2 C3 100 1.8; 2.2 G3 100 1.8; 2.2 E4 100 1.8", 0.6},
        {"kick", "0 C2 100 0.3; 0.5 C2 100 0.3; 1 C2 100 0.3; 1.5 C2 100 0.3; 2 C2 100 0.3; 2.5 C2 100 0.3; 3 C2 100 0.3; 3.5 C2 100 0.3", 0.6},
        {"bass", "0 C2 100 0.4; 0.5 C2 85 0.4; 1 C3 100 0.4; 1.5 C2 85 0.4; 2 Ds2 100 0.4; 2.5 F2 90 0.4; 3 G2 100 0.4; 3.5 As1 95 0.4", 0.6},
        {"arp", "0 C3 100 4; 0 Ds3 100 4; 0 G3 100 4", 0.6},
        {"pad", "0 C3 100 4.5; 0 G3 100 4.5; 0 As3 100 4.5; 0 Ds4 100 4.5", 1.5},
        // presets/templates (the start choice): one phrase for all, two low held notes
        {"empty", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"heartbeat", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"waterdrop", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"siren", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"arpeggio", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"rollercoaster", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"piano", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"distortion", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"inverse", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"gravity", "0 C2 100 2; 2.4 G2 100 2", 1.0},
        {"finalboss", "0 C2 100 2; 2.4 G2 100 2", 1.0},
    };
    n = sizeof(defs) / sizeof(defs[0]);
    return defs;
}

inline const Phrase* findPhrase(const std::string& key) {
    size_t n = 0;
    const Phrase* p = phrases(n);
    for (size_t i = 0; i < n; ++i)
        if (key == p[i].key) return &p[i];
    return nullptr;
}

}  // namespace sqn
