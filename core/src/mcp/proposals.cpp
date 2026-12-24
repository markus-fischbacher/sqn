// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/proposals.h"

#include <algorithm>

#include "sqn/mcp/hub.h"
#include "sqn/mcp/token.h"

namespace sqn::mcp {

// A waiting proposal of an older state can never be applied: the person changed something since it was made.
void ProposalStore::expire() {
    const auto at = now();
    for (Item& i : items_) {
        if (i.p.state != ProposalState::Waiting) continue;
        const bool late = at - i.p.made >= kWaitingTimeout;
        if (late || i.host->session().contentRevision() != i.p.revision) {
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
    size_t waiting = 0, kept = 0, theirs = 0;
    for (const Item& i : items_)
        if (i.p.instanceId == instanceId) {
            ++kept;
            waiting += i.p.state == ProposalState::Waiting;
            theirs += i.p.state == ProposalState::Waiting && i.p.client == p.client;
        }
    if (waiting >= kMaxWaiting || theirs >= kMaxPerClient) return {};
    for (auto it = items_.begin(); kept >= kMaxKept && it != items_.end();)
        if (it->p.instanceId == instanceId && it->p.state != ProposalState::Waiting)
            it = items_.erase(it), --kept;
        else
            ++it;
    p.id = randomHex(8);
    if (p.id.empty()) return {};
    p.instanceId = instanceId;
    p.state = ProposalState::Waiting;
    p.made = now();
    const std::string id = p.id;
    items_.push_back({std::move(p), &host, std::move(apply)});
    return id;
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
    expire();
    Item* i = find(id);
    if (i == nullptr) return AcceptStatus::Unknown;
    if (i->p.state == ProposalState::Expired) return AcceptStatus::Expired;
    if (i->p.state != ProposalState::Waiting) return AcceptStatus::Unknown;
    if (i->p.summary.empty() || i->p.after == nullptr) return AcceptStatus::Incomplete;
    if (i->host->renderingOffline() || i->host->session().inGesture()) return AcceptStatus::Busy;
    InstanceHost* host = i->host;
    Run run = std::move(i->apply);
    i->apply = nullptr;
    i->p.state = ProposalState::Accepted;  // before it runs: it can never run twice
    const Apply done = run(*host);
    if (Item* after = find(id)) after->p.result = done.structured;  // (running it may have changed the list)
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
    std::erase_if(items_, [&instanceId](const Item& i) { return i.p.instanceId == instanceId && i.p.state != ProposalState::Waiting; });
}

void ProposalStore::dropInstance(const std::string& instanceId) {
    std::erase_if(items_, [&instanceId](const Item& i) { return i.p.instanceId == instanceId; });
}

}  // namespace sqn::mcp
