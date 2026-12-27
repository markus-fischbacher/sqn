// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/proposals.h"

#include <algorithm>
#include <chrono>

#include "sqn/mcp/hub.h"
#include "sqn/mcp/token.h"

namespace sqn::mcp {

// A waiting proposal of an older state can never be applied: the person changed something since it was made.
void ProposalStore::collect() {
    std::erase_if(orphans_, [](const std::future<Apply>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    for (Item& i : items_) {
        if (!i.pending.valid() || i.pending.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
        Apply done{"{}", true, {}};
        try {
            done = i.pending.get();
        } catch (...) {
        }
        i.p.result = done.structured;
        i.p.failed = done.isError;
    }
}

void ProposalStore::expire() {
    collect();
    const auto at = now();
    for (Item& i : items_) {
        if (i.p.measure == Measure::Pending && at - i.p.made >= kMeasureTimeout) i.p.measure = Measure::Failed;
        if (i.p.state != ProposalState::Waiting) continue;
        const bool late = at - i.p.made >= (i.p.newSound ? kWaitingTimeoutNew : kWaitingTimeout);
        // After "Klang behalten" a warning was measured against a sound that no longer counts, after a new sample rate at a
        // rate that no longer plays: read and propose again.
        // An undo is for the AI's own last step only: any step of the person on top, even of the master, ends it.
        const bool stale = i.p.tool != "save_preset" &&
                           (i.host->session().releases() != i.releases || i.host->session().sampleRate() != i.sampleRate ||
                            (i.p.tool == "undo" && !i.host->session().topStepIsMcp()));
        if (late || (!i.p.newSound && (stale || i.host->session().contentRevision() != i.p.revision))) {
            i.p.state = ProposalState::Expired;
            i.p.timedOut = late;
            i.apply = nullptr;
        }
    }
}

ProposalStore::Item* ProposalStore::find(const std::string& id) {
    for (Item& i : items_)
        if (i.p.id == id) return &i;
    return nullptr;
}

std::string ProposalStore::add(const std::string& instanceId, InstanceHost& host, Proposal p, Run apply) {
    expire();
    size_t waiting = 0, kept = 0;
    for (const Item& i : items_)
        if (i.p.instanceId == instanceId) {
            ++kept;
            waiting += i.p.state == ProposalState::Waiting && i.p.newSound == p.newSound;
        }
    if (waiting >= (p.newSound ? kMaxWaitingNew : kMaxWaiting)) return {};
    for (auto it = items_.begin(); kept >= kMaxKept && it != items_.end();)
        if (it->p.instanceId == instanceId && it->p.state != ProposalState::Waiting && !it->pending.valid())
            it = items_.erase(it), --kept;
        else
            ++it;
    p.id = randomHex(8);
    if (p.id.empty()) return {};
    p.instanceId = instanceId;
    p.state = ProposalState::Waiting;
    p.made = now();
    const std::string id = p.id;
    items_.push_back({std::move(p), &host, std::move(apply), {}, host.session().releases(), host.session().sampleRate()});
    revoke();  // the token was renewed while the call was computing
    return id;
}

void ProposalStore::revoke() {
    if (!tokenKey) return;
    const size_t current = tokenKey();
    for (Item& i : items_) {
        if (i.p.state != ProposalState::Waiting || i.p.tokenKey == current) continue;
        i.p.state = ProposalState::Expired;
        i.p.revoked = true;
        i.apply = nullptr;
    }
}

std::optional<Proposal> ProposalStore::get(const std::string& instanceId, const std::string& id) {
    expire();
    const Item* i = find(id);
    if (i == nullptr || i->p.instanceId != instanceId) return std::nullopt;
    return i->p;
}

std::vector<Proposal> ProposalStore::list(const std::string& instanceId) {
    expire();
    std::vector<Proposal> out;
    for (const Item& i : items_)
        if (i.p.instanceId == instanceId) out.push_back(i.p);
    return out;
}

AcceptStatus ProposalStore::accept(const std::string& id) {
    if (const Item* waiting = find(id)) waiting->host->applyPending();  // a load that waits makes the proposal out of date
    revoke();
    expire();
    Item* i = find(id);
    if (i == nullptr) return AcceptStatus::Unknown;
    if (i->p.state == ProposalState::Expired) return i->p.revoked ? AcceptStatus::Revoked : AcceptStatus::Expired;
    if (i->p.state != ProposalState::Waiting) return AcceptStatus::Unknown;
    if (i->p.summary.empty() || i->p.after == nullptr) return AcceptStatus::Incomplete;
    if (i->p.measure == Measure::Pending || i->host->renderingOffline() || i->host->session().inGesture()) return AcceptStatus::Busy;
    InstanceHost* host = i->host;
    Run run = std::move(i->apply);
    i->apply = nullptr;
    i->p.state = ProposalState::Accepted;  // before it runs: it can never run twice
    Apply done = run(*host);
    Item* after = find(id);  // (running it may have changed the list)
    if (done.background) {
        if (after != nullptr) {
            try {
                after->pending = std::async(std::launch::async, std::move(done.background));
            } catch (...) {  // no thread: it did not happen
                after->p.failed = true;
                return AcceptStatus::Failed;
            }
        }
        return AcceptStatus::Accepted;
    }
    if (after != nullptr) {
        after->p.result = done.structured;
        after->p.failed = done.isError;
    }
    return done.isError ? AcceptStatus::Failed : AcceptStatus::Accepted;
}

bool ProposalStore::reject(const std::string& id) {
    expire();
    Item* i = find(id);
    if (i == nullptr || i->p.state != ProposalState::Waiting) return false;
    i->p.state = ProposalState::Rejected;
    i->apply = nullptr;
    return true;
}

void ProposalStore::clearDecided(const std::string& instanceId) {
    expire();
    std::erase_if(items_, [&instanceId](const Item& i) {
        return i.p.instanceId == instanceId && i.p.state != ProposalState::Waiting && !i.pending.valid();
    });
}

void ProposalStore::setMeasured(const std::string& id, std::optional<double> riseDb) {
    if (Item* i = find(id)) {
        i->p.measure = riseDb ? Measure::Done : Measure::Failed;
        i->p.louderDb = riseDb.value_or(0.0);
    }
}

void ProposalStore::setNotice(const std::string& instanceId, InstanceHost& host, double riseDb) { notices_[instanceId] = {&host, riseDb}; }

double ProposalStore::notice(const std::string& instanceId) {
    const auto it = notices_.find(instanceId);
    if (it == notices_.end()) return 0.0;
    if (!it->second.first->session().holdsMcpChanges()) {
        notices_.erase(it);
        return 0.0;
    }
    return it->second.second;
}

void ProposalStore::dropInstance(const std::string& instanceId) {
    notices_.erase(instanceId);
    for (Item& i : items_)
        if (i.p.instanceId == instanceId && i.pending.valid()) orphans_.push_back(std::move(i.pending));
    std::erase_if(items_, [&instanceId](const Item& i) { return i.p.instanceId == instanceId; });
}

}  // namespace sqn::mcp
