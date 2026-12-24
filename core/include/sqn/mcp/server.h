// SPDX-License-Identifier: AGPL-3.0-only
// The MCP server of one process (spec sections 2 to 4): a socket on 127.0.0.1 only, an accept thread and at most four
// connection threads, one request per connection. Nothing exists before the first instance attaches (and the plug-in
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
    EndpointOptions protocol;
};

struct ServerStatus {
    bool running = false;
    int port = 0;         // the port really in use
    std::string problem;  // why it is not running although it should be; "" otherwise
};

class Listener;  // server.cpp

// The one object per process. All methods except status() and log() belong to the message thread.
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
    void tick() { hub_.service(); }          // every instance's timer calls this

    // Confirmation mode: the waiting proposals, for the plug-in's UI. Message thread, like every access to them.
    ProposalStore& proposals() { return services_.proposals; }

    ServerStatus status() const;
    std::vector<LogEntry> log() const;
    const std::filesystem::path& userDir() const { return options_.userDir; }

private:
    void start();
    void stop();
    void writeInstanceList();

    const ServerOptions options_;
    Hub hub_;
    ToolRegistry tools_;
    ToolServices services_;
    std::unique_ptr<Endpoint> endpoint_;  // lives as long as the listener, before it
    std::unique_ptr<Listener> listener_;
    mutable std::mutex statusMutex_;
    ServerStatus status_;
    std::vector<LogEntry> log_;  // under statusMutex_, newest last
};

}  // namespace sqn::mcp
