// SPDX-License-Identifier: AGPL-3.0-only
#include "KeyMap.h"

#include <algorithm>

namespace sqn::app
{
int semitoneForKey(int ch)
{
    switch (ch)
    {
        case 'a': return 0;   // C
        case 'w': return 1;
        case 's': return 2;   // D
        case 'e': return 3;
        case 'd': return 4;   // E
        case 'f': return 5;   // F
        case 't': return 6;
        case 'g': return 7;   // G
        case 'z': return 8;
        case 'h': return 9;   // A
        case 'u': return 10;
        case 'j': return 11;  // B
        case 'k': return 12;  // C
        case 'o': return 13;
        case 'l': return 14;  // D
        case 'p': return 15;
        default: return -1;
    }
}

void ComputerKeys::setEnabled(bool on, std::vector<NoteEvent>& out)
{
    if (!on)
        releaseAll(out);
    enabled_ = on;
}

void ComputerKeys::setOctave(int shift) { octave_ = std::clamp(shift, -kMaxOctave, kMaxOctave); }

bool ComputerKeys::keyDown(int ch, std::vector<NoteEvent>& out)
{
    if (!enabled_)
        return false;
    if (ch == 'y' || ch == 'x')
    {
        const bool already = std::any_of(held_.begin(), held_.end(), [ch](const Held& h) { return h.ch == ch; });
        if (!already)
        {
            setOctave(octave_ + (ch == 'x' ? 1 : -1));
            held_.push_back({ ch, -1 });  // remembered only so that key repeat does not move the octave again
        }
        return true;
    }
    const int semi = semitoneForKey(ch);
    if (semi < 0)
        return false;
    if (std::any_of(held_.begin(), held_.end(), [ch](const Held& h) { return h.ch == ch; }))
        return true;  // key repeat
    const int note = std::clamp(kBaseNote + 12 * octave_ + semi, 0, 127);
    held_.push_back({ ch, note });
    out.push_back({ true, note });
    return true;
}

bool ComputerKeys::keyUp(int ch, std::vector<NoteEvent>& out)
{
    const auto it = std::find_if(held_.begin(), held_.end(), [ch](const Held& h) { return h.ch == ch; });
    if (it == held_.end())
        return enabled_ && (semitoneForKey(ch) >= 0 || ch == 'y' || ch == 'x');
    if (it->note >= 0)
        out.push_back({ false, it->note });
    held_.erase(it);
    return true;
}

void ComputerKeys::releaseAll(std::vector<NoteEvent>& out)
{
    for (const auto& h : held_)
        if (h.note >= 0)
            out.push_back({ false, h.note });
    held_.clear();
}

std::vector<int> ComputerKeys::heldKeys() const
{
    std::vector<int> r;
    for (const auto& h : held_)
        r.push_back(h.ch);
    return r;
}
}
