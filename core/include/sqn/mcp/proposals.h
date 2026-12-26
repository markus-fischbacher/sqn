// SPDX-License-Identifier: AGPL-3.0-only
// Confirmation mode (spec section 7, O18): a change of the AI waits here until the person accepts or rejects it in the
// plug-in. Message thread only: the tools reach it inside a job of the hub, the UI is on that thread anyway.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sqn {
struct Document;
}

namespace sqn::mcp {

class InstanceHost;
struct ToolResult;

enum class ProposalState { Waiting, Accepted, Rejected, Expired };
enum class Measure { Done, Pending, Failed };  // how loud it would be: known, still being played, could not be told

struct Proposal {
    std::string id, instanceId;
    std::string tool;     // "set_formula", ...
    std::string client;   // self-description of the client, cleaned
    std::string summary;  // JSON of the arguments, texts cleaned: what would change
    uint64_t revision = 0;  // the content revision it was made for
    ProposalState state = ProposalState::Waiting;
    std::string result;   // once accepted: the tool's answer (JSON)
    // For the person's view: the patch it was made for, and as it would be. No `after`: an undo. For save_preset `after`
    // is the file that would be written.
    std::shared_ptr<const Document> before, after;
    bool timedOut = false;  // Expired because nobody decided it in time
    bool revoked = false;   // Expired because the access token was renewed
    size_t tokenKey = 0;    // which token asked for it (a hash, never the token)
    bool failed = false;    // accepted, but applying gave an error
    // save_preset of a draft: `after` is a new sound that has nothing to do with the instance's patch, so it does not
    // expire when that changes. `lufs`: the level it was matched to.
    bool newSound = false;
    double lufs = 0.0;
    double louderDb = 0.0;  // measured rise of loudness if it is clear, else 0
    Measure measure = Measure::Done;  // Pending: it cannot be accepted yet
    std::chrono::steady_clock::time_point made{};
};

enum class AcceptStatus {
    Accepted,
    Failed,   // accepted, but applying gave an error (see result)
    Expired,  // the patch changed meanwhile
    Revoked,  // the token was renewed meanwhile
    Busy,     // a gesture or an offline bounce: still waiting
    Unknown,  // no waiting proposal with this id
    Incomplete,  // no complete description of what it would do: it can only be rejected
};

class ProposalStore {
public:
    // Per instance and token. There is one token, and a client names itself as it likes: the share cannot go by name.
    static constexpr size_t kMaxWaiting = 4;      // changes: accepting one makes the others expire
    static constexpr size_t kMaxWaitingNew = 20;  // new sounds: they wait side by side
    static constexpr size_t kMaxKept = 32;    // per instance, old decided ones are dropped
    static constexpr std::chrono::minutes kWaitingTimeout{10};     // changes
    static constexpr std::chrono::minutes kWaitingTimeoutNew{60};  // new sounds: time to look through twenty of them
    static constexpr std::chrono::seconds kMeasureTimeout{30};

    struct Apply {
        std::string structured;  // JSON
        bool isError = false;
        // Work for another thread (files are not for the message thread); its answer replaces the one above. It must not
        // touch an instance.
        std::function<Apply()> background;
    };
    using Run = std::function<Apply(InstanceHost&)>;

    // "": too many are waiting.
    std::string add(const std::string& instanceId, InstanceHost& host, Proposal p, Run apply);
    std::optional<Proposal> get(const std::string& instanceId, const std::string& id);
    std::vector<Proposal> list(const std::string& instanceId);  // oldest first
    AcceptStatus accept(const std::string& id);
    bool reject(const std::string& id);
    void revoke();  // what another token than the current one asked for expires (the person no longer trusts it)
    void clearDecided(const std::string& instanceId);  // the waiting ones stay
    void dropInstance(const std::string& instanceId);  // the instance goes away
    void setMeasured(const std::string& id, std::optional<double> riseDb);  // nothing: it could not be measured
    // Without confirmation: a change made the sound clearly louder. Holds until the person dismisses it or makes a change
    // of their own. 0: nothing to say.
    void setNotice(const std::string& instanceId, InstanceHost& host, double riseDb);
    double notice(const std::string& instanceId);
    void dismissNotice(const std::string& instanceId) { notices_.erase(instanceId); }
    std::function<size_t()> tokenKey;  // of the current token, read anew: another process may have renewed it. Empty: no check
    std::function<std::chrono::steady_clock::time_point()> now = [] { return std::chrono::steady_clock::now(); };  // tests set it

private:
    struct Item {
        Proposal p;
        InstanceHost* host;
        Run apply;
        std::future<Apply> pending;  // of background work; destroying it waits for the work
        size_t releases = 0;         // Session::releases() when it was made
        double sampleRate = 0.0;     // and the rate its loudness is measured at
    };
    void expire();
    void collect();  // takes over the answers of finished background work
    Item* find(const std::string& id);
    std::deque<Item> items_;
    // Writes that still run for an instance that is gone. dropInstance() must not wait for them: a write waits for the save
    // lock, whose holder may wait for the message thread. They touch no instance; the end of the store waits for them.
    std::vector<std::future<Apply>> orphans_;
    std::map<std::string, std::pair<InstanceHost*, double>> notices_;
};

}  // namespace sqn::mcp
