// SPDX-License-Identifier: AGPL-3.0-only
#include "sqn/mcp/hub.h"

#include <algorithm>

#include "sqn/mcp/token.h"

namespace sqn::mcp {

std::string Hub::add(InstanceHost& host) {
    std::string id = randomHex(16);
    if (id.empty()) return id;
    const std::lock_guard<std::mutex> l(m_);
    hosts_.push_back({id, &host});
    return id;
}

void Hub::remove(const std::string& id) {
    {
        const std::lock_guard<std::mutex> l(m_);
        std::erase_if(hosts_, [&id](const HostRef& h) { return h.id == id; });
        std::erase_if(queue_, [&id](const std::shared_ptr<Job>& j) {
            if (j->id != id) return false;
            j->state = Job::State::Cancelled;
            return true;
        });
    }
    cv_.notify_all();
}

InstanceHost* Hub::find(const std::string& id) const {
    for (const auto& h : hosts_)
        if (h.id == id) return h.host;
    return nullptr;
}

bool Hub::has(const std::string& id) const {
    const std::lock_guard<std::mutex> l(m_);
    return find(id) != nullptr;
}

size_t Hub::size() const {
    const std::lock_guard<std::mutex> l(m_);
    return hosts_.size();
}

std::vector<std::string> Hub::ids() const {
    const std::lock_guard<std::mutex> l(m_);
    std::vector<std::string> out;
    for (const auto& h : hosts_) out.push_back(h.id);
    return out;
}

void Hub::service() {
    for (;;) {
        std::shared_ptr<Job> job;
        {
            const std::lock_guard<std::mutex> l(m_);
            if (queue_.empty()) return;
            job = queue_.front();
            queue_.erase(queue_.begin());
            job->state = Job::State::Running;  // claimed: the server thread now waits for the end
        }
        // Without the lock: the job may add or remove instances (a command can lead the host to do that).
        Job::State end = Job::State::Done;
        try {
            for (const std::string& id : ids()) {
                if (!job->id.empty() && id != job->id) continue;
                InstanceHost* host = nullptr;
                {
                    const std::lock_guard<std::mutex> l(m_);
                    host = find(id);
                }
                if (host != nullptr) host->applyPending();
            }
            job->run();
        } catch (...) {
            end = Job::State::Failed;
        }
        {
            const std::lock_guard<std::mutex> l(m_);
            if (job->state == Job::State::Running) job->state = end;
        }
        cv_.notify_all();
    }
}

CallStatus Hub::post(std::shared_ptr<Job> job) {
    std::unique_lock<std::mutex> l(m_);
    if (closed_ || (!job->id.empty() && find(job->id) == nullptr)) return CallStatus::UnknownInstance;
    queue_.push_back(job);
    const auto settled = [&job] { return job->state != Job::State::Waiting && job->state != Job::State::Running; };
    if (!cv_.wait_for(l, timeout_, settled)) {
        if (job->state == Job::State::Waiting) {  // claim it back: it must never run later
            job->state = Job::State::Cancelled;
            std::erase(queue_, job);
            return CallStatus::Timeout;
        }
        cv_.wait(l, settled);
    }
    if (job->state == Job::State::Done) return CallStatus::Ok;
    return job->state == Job::State::Failed ? CallStatus::Failed : CallStatus::UnknownInstance;
}

CallStatus Hub::onInstance(const std::string& id, const std::function<void(InstanceHost&)>& fn) {
    if (id.empty()) return CallStatus::UnknownInstance;
    auto job = std::make_shared<Job>();
    job->id = id;
    bool found = false;
    job->run = [this, &id, &fn, &found] {
        InstanceHost* host = nullptr;
        {
            const std::lock_guard<std::mutex> l(m_);
            host = find(id);
        }
        if (host != nullptr) found = true, fn(*host);
    };
    const CallStatus s = post(job);
    return s == CallStatus::Ok && !found ? CallStatus::UnknownInstance : s;
}

CallStatus Hub::onAll(const std::function<void(const std::vector<HostRef>&)>& fn) {
    auto job = std::make_shared<Job>();
    job->run = [this, &fn] {
        std::vector<HostRef> all;
        {
            const std::lock_guard<std::mutex> l(m_);
            all = hosts_;
        }
        fn(all);
    };
    return post(job);
}

void Hub::close() {
    {
        const std::lock_guard<std::mutex> l(m_);
        closed_ = true;
        for (auto& j : queue_) j->state = Job::State::Cancelled;
        queue_.clear();
    }
    cv_.notify_all();
}

void Hub::open() {
    const std::lock_guard<std::mutex> l(m_);
    closed_ = false;
}

}  // namespace sqn::mcp
