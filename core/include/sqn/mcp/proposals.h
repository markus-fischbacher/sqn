// SPDX-License-Identifier: AGPL-3.0-only
// Confirmation mode (spec section 7, O18): a change of the AI waits here until the person accepts or rejects it in the
// plug-in. Message thread only: the tools reach it inside a job of the hub, the UI is on that thread anyway.
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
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
    bool failed = false;    // accepted, but applying gave an error
    double louderDb = 0.0;  // measured rise of loudness if it is clear, else 0
    std::chrono::steady_clock::time_point made{};
};

enum class AcceptStatus {
    Accepted,
    Failed,   // accepted, but applying gave an error (see result)
    Expired,  // the patch changed meanwhile
    Busy,     // a gesture or an offline bounce: still waiting
    Unknown,  // no waiting proposal with this id
    Incomplete,  // no complete description of what it would do: it can only be rejected
};

class ProposalStore {
public:
    static constexpr size_t kMaxWaiting = 8;  // per instance
    static constexpr size_t kMaxKept = 32;    // per instance, old decided ones are dropped
    static constexpr size_t kMaxPerClient = 4;  // of the waiting ones, so one client cannot shut the others out
    static constexpr std::chrono::minutes kWaitingTimeout{10};

    struct Apply {
        std::string structured;  // JSON
        bool isError = false;
        // Work for another thread (files are not for the message thread); its answer replaces the one above. It must not
        // touch an instance.
        std::function<Apply()> background;
    };
    using Run = std::function<Apply(InstanceHost&)>;

    // "": too many are waiting (in all, or of this client).
    std::string add(const std::string& instanceId, InstanceHost& host, Proposal p, Run apply);
    std::optional<Proposal> get(const std::string& instanceId, const std::string& id);
    std::vector<Proposal> list(const std::string& instanceId);  // oldest first
    AcceptStatus accept(const std::string& id);
    bool reject(const std::string& id);
    void clearDecided(const std::string& instanceId);  // the waiting ones stay
    void dropInstance(const std::string& instanceId);  // the instance goes away
    void setLouder(const std::string& id, double db);
    std::function<std::chrono::steady_clock::time_point()> now = [] { return std::chrono::steady_clock::now(); };  // tests set it

private:
    struct Item {
        Proposal p;
        InstanceHost* host;
        Run apply;
        std::future<Apply> pending;  // of background work; destroying it waits for the work
    };
    void expire();
    void collect();  // takes over the answers of finished background work
    Item* find(const std::string& id);
    std::deque<Item> items_;
};

}  // namespace sqn::mcp
