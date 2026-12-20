// SPDX-License-Identifier: AGPL-3.0-only
// MIDI learn (standalone app, docs/SPEC-oberflaeche-v1.0.md section 10): which controller number (CC) moves which parameter.
// One controller moves one parameter and one parameter listens to one controller; a new assignment replaces the old ones of either side.
// Parameters are named by their frozen host ID ("m1", "k3", "master"). Stored as text "21=m1,74=k3" in the user settings.
// Plain C++, no JUCE.
#pragma once
#include <map>
#include <string>

namespace sqn::app
{
// CC numbers that cannot be learned: bank select (0, 32), data entry (6, 38), sustain pedal (64), and the channel mode messages 120..127.
bool isLearnableController(int cc);

class MidiLearnMap
{
public:
    void assign(int cc, const std::string& paramId);
    void clearParam(const std::string& paramId);
    void clearAll() { byCc_.clear(); }
    int ccFor(const std::string& paramId) const;                // -1 = none
    const std::string* paramFor(int cc) const;                  // null = none
    size_t size() const { return byCc_.size(); }
    std::string serialize() const;
    // Unknown or broken entries are skipped.
    static MidiLearnMap parse(const std::string& text);

private:
    std::map<int, std::string> byCc_;
};

// The learn state machine around the map. Not thread safe: message thread only.
class MidiLearn
{
public:
    enum class Result { Ignored, Learned, Moved };
    MidiLearnMap& map() { return map_; }
    const MidiLearnMap& map() const { return map_; }

    void startLearn(const std::string& paramId) { learning_ = paramId; }
    void cancelLearn() { learning_.clear(); }
    bool isLearning() const { return !learning_.empty(); }
    const std::string& learningTarget() const { return learning_; }

    // A controller message. While learning, the first learnable controller is bound to the target (Learned, paramId = the target).
    // Else a mapped controller moves its parameter (Moved, paramId and norm = value / 127).
    Result onController(int cc, int value, std::string& paramId, float& norm);

    // Counts every Learned result and every change of the map, so that a UI can notice.
    unsigned changeCount() const { return changes_; }
    int lastLearnedCc() const { return lastCc_; }
    const std::string& lastLearnedParam() const { return lastParam_; }
    void noteChanged() { ++changes_; }

private:
    MidiLearnMap map_;
    std::string learning_;
    unsigned changes_ = 0;
    int lastCc_ = -1;
    std::string lastParam_;
};
}
