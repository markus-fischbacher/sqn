// SPDX-License-Identifier: AGPL-3.0-only
#include "MidiLearnMap.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace sqn::app
{
bool isLearnableController(int cc)
{
    if (cc < 0 || cc > 119)
        return false;
    return cc != 0 && cc != 6 && cc != 32 && cc != 38 && cc != 64;
}

void MidiLearnMap::assign(int cc, const std::string& paramId)
{
    if (!isLearnableController(cc) || paramId.empty())
        return;
    clearParam(paramId);
    byCc_[cc] = paramId;
}

void MidiLearnMap::clearParam(const std::string& paramId)
{
    for (auto it = byCc_.begin(); it != byCc_.end();)
        it = it->second == paramId ? byCc_.erase(it) : std::next(it);
}

int MidiLearnMap::ccFor(const std::string& paramId) const
{
    for (const auto& [cc, id] : byCc_)
        if (id == paramId)
            return cc;
    return -1;
}

const std::string* MidiLearnMap::paramFor(int cc) const
{
    const auto it = byCc_.find(cc);
    return it == byCc_.end() ? nullptr : &it->second;
}

std::string MidiLearnMap::serialize() const
{
    std::string s;
    for (const auto& [cc, id] : byCc_)
    {
        if (!s.empty())
            s += ',';
        s += std::to_string(cc) + '=' + id;
    }
    return s;
}

MidiLearnMap MidiLearnMap::parse(const std::string& text)
{
    MidiLearnMap m;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find(',', pos);
        if (end == std::string::npos)
            end = text.size();
        const std::string item = text.substr(pos, end - pos);
        pos = end + 1;
        const auto eq = item.find('=');
        if (eq == std::string::npos || eq == 0 || eq + 1 >= item.size())
            continue;
        const std::string num = item.substr(0, eq), id = item.substr(eq + 1);
        if (!std::all_of(num.begin(), num.end(), [](unsigned char c) { return std::isdigit(c) != 0; }) || num.size() > 3)
            continue;
        if (!std::all_of(id.begin(), id.end(), [](unsigned char c) { return std::isalnum(c) != 0 || c == '_'; }))
            continue;
        m.assign(std::atoi(num.c_str()), id);
    }
    return m;
}

MidiLearn::Result MidiLearn::onController(int cc, int value, std::string& paramId, float& norm)
{
    if (isLearning())
    {
        if (!isLearnableController(cc))
            return Result::Ignored;
        paramId = learning_;
        map_.assign(cc, learning_);
        lastCc_ = cc;
        lastParam_ = learning_;
        learning_.clear();
        ++changes_;
        norm = static_cast<float>(std::clamp(value, 0, 127)) / 127.0f;
        return Result::Learned;
    }
    if (const std::string* id = map_.paramFor(cc))
    {
        paramId = *id;
        norm = static_cast<float>(std::clamp(value, 0, 127)) / 127.0f;
        return Result::Moved;
    }
    return Result::Ignored;
}
}
