// SPDX-License-Identifier: AGPL-3.0-only
// The MCP server of one process (spec sections 2 to 4): a socket on 127.0.0.1 only, an accept thread and at most four
// connection threads (only for requests with a valid head), one request per connection. Nothing exists before the first instance attaches (and the plug-in
// attaches only while the switch is on); with the last instance the port is closed and every thread has ended.
#pragma once

#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "sqn/mcp/endpoint.h"
#include "sqn/mcp/hub.h"
#include "sqn/mcp/tools.h"

namespace sqn::mcp {

inline constexpr int kDefaultPort = 47800;
inline constexpr size_t kLogEntries = 200;

struct ServerOptions {
    std::filesystem::path userDir;  // token and instance list live in <userDir>/mcp
    int basePort = kDefaultPort;    // 0: any free port (tests)
    int portCount = 100;            // basePort .. basePort + portCount - 1
    int maxConnections = 4;
    std::chrono::milliseconds readTimeout{5000};   // for a whole request; the same again for writing the answer
    std::chrono::milliseconds jobTimeout{2000};    // waiting for the message thread
    std::chrono::milliseconds headTimeout{1000};   // until a head with a valid token is there
    int maxPending = 16;                           // connections without one; the oldest makes room
    std::chrono::milliseconds searchBudget{3000};  // for finding a free port, on the accept thread
    std::chrono::milliseconds retryDelay{10000};   // after a start that failed
    EndpointOptions protocol;
};

struct ServerStatus {
    bool running = false;
    bool starting = false;  // the port search is under way; tick() finishes it
    int port = 0;         // the port really in use
    std::string problem;  // why it is not running although it should be; "" otherwise
    std::string warning;  // for the person: the wished port belongs to somebody else (show it, offer renewToken)
};

class Listener;  // server.cpp

// The one object per process. All methods except status() and log() belong to the message thread; detach() may also
// come from another thread (a host that destroys an instance there) and then waits for a running tick().
class Service {
public:
    explicit Service(ServerOptions options);
    ~Service();
    Service(const Service&) = delete;
    Service& operator=(const Service&) = delete;

    // Add tools before the first attach(); the list does not change while the server runs.
    ToolRegistry& tools() { return tools_; }

    std::string attach(InstanceHost& host);  // the first one starts the server; returns the instance id
    void detach(const std::string& id);      // the last one stops it
    void tick();                             // every instance's timer calls this

    // "Basic tools only" (spec 13.18): counts from the next request on. Any thread.
    void setBasicTools(bool on) { services_.basicTools = on; }

    // A new token for every process; the old one stops counting at once. False: it could not be written.
    bool renewToken();

    // Confirmation mode: the waiting proposals, for the plug-in's UI. Message thread. The UI goes through these: they
    // hold what detach() holds, so an instance that another thread destroys stays until the accept is over.
    std::vector<Proposal> listProposals(const std::string& instanceId);
    AcceptStatus acceptProposal(const std::string& proposalId);
    bool rejectProposal(const std::string& proposalId);
    void clearDecidedProposals(const std::string& instanceId);
    double louderNotice(const std::string& instanceId);  // ProposalStore::notice
    void dismissLouderNotice(const std::string& instanceId);
    ProposalStore& proposals() { return services_.proposals; }  // for jobs and tests

    ServerStatus status() const;
    std::vector<LogEntry> log() const;
    size_t droppedChanges() const;  // older changes that are no longer in log()
    const std::filesystem::path& userDir() const { return options_.userDir; }

private:
    void start();
    void stop();
    void settle();
    void addLog(LogEntry e);
    void writeInstanceList();

    const ServerOptions options_;
    Hub hub_;
    ToolRegistry tools_;
    ToolServices services_;
    std::unique_ptr<Endpoint> endpoint_;  // lives as long as the listener, before it
    std::unique_ptr<Listener> listener_;
    std::recursive_mutex lifecycle_;  // attach, detach, tick; never taken by a server thread
    int ticking_ = 0;
    bool stopWanted_ = false;
    std::chrono::steady_clock::time_point retryAt_{};
    mutable std::mutex statusMutex_;
    ServerStatus status_;
    // Under statusMutex_, newest last. Changes, saves and sent audio have their own list (kLogEntries each), so that any
    // number of harmless calls cannot flush them.
    std::vector<LogEntry> log_, changes_;
    size_t droppedChanges_ = 0;
};

}  // namespace sqn::mcp
