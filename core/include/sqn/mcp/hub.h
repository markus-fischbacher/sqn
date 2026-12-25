// SPDX-License-Identifier: AGPL-3.0-only
// The instances of one process and the way from a server thread to the message thread (spec section 4).
//
// Rules: only the message thread touches an InstanceHost (and with it the Session). A server thread posts a job and
// waits; both sides claim the job atomically, so a job that timed out is never run later. The message thread never
// waits for a server thread. An instance that goes away cancels its waiting jobs first. Nothing here is ever called
// by the audio thread, and nothing here calls the engine.
#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "sqn/session.h"

namespace sqn::mcp {

// Implemented by the plug-in. Every method is called on the message thread only.
class InstanceHost {
public:
    virtual ~InstanceHost() = default;
    virtual Session& session() = 0;
    // Brings the session up to date before anything of it is read or changed for a client: a load the host asked for from
    // another thread may still wait. Never in the middle of one request: what arrives then replaces its result.
    virtual void applyPending() {}
    virtual std::string displayName() = 0;  // the track name from the host, else the patch name (spec O19)
    virtual bool renderingOffline() { return false; }  // then writing is refused (SQN-M009)
    virtual CommandResult execute(const Command& c) { return session().execute(c); }  // so the DAW sees the gesture
};

enum class CallStatus {
    Ok,
    UnknownInstance,  // unknown, or closed while waiting: SQN-M005
    Timeout,          // the message thread did not take the job in time: SQN-M007, it will never run
    Failed,           // the job threw: the server answers with an internal error
};

struct HostRef {
    std::string id;
    InstanceHost* host;
};

class Hub {
public:
    explicit Hub(std::chrono::milliseconds timeout = std::chrono::milliseconds(2000)) : timeout_(timeout) {}

    // Message thread.
    std::string add(InstanceHost& host);  // a new random id, never saved; "" if the system gave no random bytes
    void remove(const std::string& id);
    void service();  // runs the waiting jobs
    size_t size() const;
    std::vector<std::string> ids() const;

    // Server threads. `fn` runs on the message thread, inside service(). If it has started, the call waits for its end.
    CallStatus onInstance(const std::string& id, const std::function<void(InstanceHost&)>& fn);
    CallStatus onAll(const std::function<void(const std::vector<HostRef>&)>& fn);

    // While closed, waiting and new jobs end with UnknownInstance. The server closes the hub before it waits for its
    // threads, so the message thread cannot deadlock with them.
    void close();
    void open();

private:
    struct Job {
        enum class State { Waiting, Running, Done, Cancelled, Failed };
        std::string id;  // "" = the job for all instances
        std::function<void()> run;
        State state = State::Waiting;
    };
    CallStatus post(std::shared_ptr<Job> job);
    InstanceHost* find(const std::string& id) const;

    const std::chrono::milliseconds timeout_;
    mutable std::mutex m_;  // never held while a job runs
    std::condition_variable cv_;
    std::vector<HostRef> hosts_;
    std::vector<std::shared_ptr<Job>> queue_;
    bool closed_ = false;
};

}  // namespace sqn::mcp
