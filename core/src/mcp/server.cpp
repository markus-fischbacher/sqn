// SPDX-License-Identifier: AGPL-3.0-only
// Sockets and threads. Everything about the protocol is in endpoint.cpp.
#include "sqn/mcp/server.h"

#include <atomic>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <system_error>
#include <thread>

#include "sqn/mcp/text.h"
#include "sqn/mcp/token.h"

#if defined(_WIN32)
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <process.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace sqn::mcp {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

namespace {

constexpr milliseconds kSlice{50};  // how fast a waiting thread notices that the server stops
constexpr milliseconds kLinger{500};

#if defined(_WIN32)
using Socket = SOCKET;
using Length = int;
constexpr Socket kNoSocket = INVALID_SOCKET;
void closeSocket(Socket s) { ::closesocket(s); }
bool wouldBlock() { const int e = ::WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
int pollOne(Socket s, short events, int ms) {
    WSAPOLLFD p{s, events, 0};
    return ::WSAPoll(&p, 1, ms);
}
constexpr int kSendFlags = 0;
constexpr int kShutdownWrite = SD_SEND;
bool initSockets() {
    static const bool ok = [] {
        WSADATA d;
        return ::WSAStartup(MAKEWORD(2, 2), &d) == 0;  // shortcut: never cleaned up, Winsock counts per process
    }();
    return ok;
}
int processId() { return ::_getpid(); }
bool processAlive(int pid) {
    const HANDLE h = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
    if (h == nullptr) return false;
    DWORD code = 0;
    const bool alive = ::GetExitCodeProcess(h, &code) != 0 && code == STILL_ACTIVE;
    ::CloseHandle(h);
    return alive;
}
#else
using Socket = int;
using Length = size_t;
constexpr Socket kNoSocket = -1;
void closeSocket(Socket s) { ::close(s); }
bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR; }
int pollOne(Socket s, short events, int ms) {
    pollfd p{s, events, 0};
    return ::poll(&p, 1, ms);
}
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;  // never SIGPIPE, and without touching the host's signal handlers
#else
constexpr int kSendFlags = 0;             // macOS: SO_NOSIGPIPE, set per socket
#endif
constexpr int kShutdownWrite = SHUT_WR;
bool initSockets() { return true; }
int processId() { return static_cast<int>(::getpid()); }
bool processAlive(int pid) { return ::kill(pid, 0) == 0 || errno == EPERM; }
#endif

bool prepare(Socket s) {
#if defined(_WIN32)
    u_long on = 1;
    return ::ioctlsocket(s, FIONBIO, &on) == 0;
#else
    ::fcntl(s, F_SETFD, FD_CLOEXEC);  // a program the host starts must not inherit our port
#if defined(SO_NOSIGPIPE)
    const int one = 1;
    ::setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    const int flags = ::fcntl(s, F_GETFL, 0);
    return flags >= 0 && ::fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

sockaddr_in loopback(int port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<uint16_t>(port));
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // 127.0.0.1, never any other address
    return a;
}

// Somebody already answers there, also a program that listens on every address.
bool answers(int port) {
    const Socket s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kNoSocket) return false;
    bool yes = false;
    const sockaddr_in a = loopback(port);
    if (prepare(s)) {
        if (::connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0)
            yes = true;
        else if (wouldBlock() && pollOne(s, POLLOUT, 200) == 1) {
            int err = 0;
            socklen_t len = sizeof err;
            yes = ::getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&err), &len) == 0 && err == 0;
        }
    }
    closeSocket(s);
    return yes;
}

Socket listenOn(int port, int& actual) {
    const Socket s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kNoSocket) return s;
    const int one = 1;
#if defined(_WIN32)
    ::setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&one), sizeof one);
#else
    // So a restart gets the same port again while old connections still linger. An occupied port stays occupied.
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
#endif
    sockaddr_in a = loopback(port);
    socklen_t len = sizeof a;
    if (::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 || ::listen(s, 8) != 0 || !prepare(s) ||
        ::getsockname(s, reinterpret_cast<sockaddr*>(&a), &len) != 0) {
        closeSocket(s);
        return kNoSocket;
    }
    actual = ntohs(a.sin_port);
    return s;
}

long long unixMs() {
    return std::chrono::duration_cast<milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Removes the lists of processes that are gone ("<pid>-<port>.json").
void removeDeadLists(const fs::path& dir) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        int pid = 0;
        size_t i = 0;
        while (i < name.size() && i < 9 && name[i] >= '0' && name[i] <= '9') pid = pid * 10 + (name[i++] - '0');
        if (i > 0 && i < name.size() && name[i] == '-' && !processAlive(pid)) {
            std::error_code gone;
            fs::remove(it->path(), gone);
        }
    }
}

}  // namespace

class Listener {
public:
    using Log = std::function<void(LogEntry)>;

    Listener(Endpoint& endpoint, const ServerOptions& options, Log log)
        : endpoint_(endpoint), options_(options), log_(std::move(log)), slots_(static_cast<size_t>(options.maxConnections)) {}

    ~Listener() {
        stop_.store(true);
        if (accept_.joinable()) accept_.join();
        for (auto& s : slots_)
            if (s.thread.joinable()) s.thread.join();
        if (socket_ != kNoSocket) closeSocket(socket_);
    }

    bool open(int& port) {
        if (!initSockets()) return false;
        const int count = options_.basePort == 0 ? 1 : options_.portCount;
        for (int i = 0; i < count && socket_ == kNoSocket; ++i) {
            const int p = options_.basePort == 0 ? 0 : options_.basePort + i;
            if (p > 65535) break;
            if (p != 0 && answers(p)) continue;
            socket_ = listenOn(p, port_);
        }
        if (socket_ == kNoSocket) return false;
        port = port_;
        accept_ = std::thread([this] { acceptLoop(); });
        return true;
    }

private:
    struct Slot {
        std::thread thread;
        std::atomic<bool> busy{false};
    };

    bool stopping() const { return stop_.load(); }

    // Waits for `events` until the deadline; false: time is up or the server stops.
    bool wait(Socket s, short events, Clock::time_point deadline) const {
        while (!stopping()) {
            const auto left = std::chrono::duration_cast<milliseconds>(deadline - Clock::now());
            if (left.count() <= 0) return false;
            const int n = pollOne(s, events, static_cast<int>(std::min(left, kSlice).count()));
            if (n > 0) return true;
            if (n < 0 && !wouldBlock()) return false;
        }
        return false;
    }

    // Appends what arrives; false: closed, failed, too late.
    bool receive(Socket s, std::string& buf, Clock::time_point deadline) const {
        char tmp[8192];
        for (;;) {
            if (!wait(s, POLLIN, deadline)) return false;
            const auto n = ::recv(s, tmp, sizeof tmp, 0);
            if (n > 0) {
                buf.append(tmp, static_cast<size_t>(n));
                return true;
            }
            if (n == 0 || !wouldBlock()) return false;
        }
    }

    bool sendAll(Socket s, std::string_view bytes) const {
        const auto deadline = Clock::now() + options_.readTimeout;
        while (!bytes.empty()) {
            if (!wait(s, POLLOUT, deadline)) return false;
            const auto n = ::send(s, bytes.data(), static_cast<Length>(bytes.size()), kSendFlags);
            if (n > 0)
                bytes.remove_prefix(static_cast<size_t>(n));
            else if (!wouldBlock())
                return false;
        }
        return true;
    }

    // Answers, then reads away what the client still sends: closing with unread data would destroy the answer.
    void answer(Socket s, const HttpResponse& r) const {
        if (!sendAll(s, serialize(r))) return;
        ::shutdown(s, kShutdownWrite);
        const auto deadline = Clock::now() + kLinger;
        std::string sink;
        size_t total = 0;
        while (total <= kMaxBodyBytes && receive(s, sink, deadline)) total += sink.size(), sink.clear();
    }

    void serve(Socket s) {
        const auto deadline = Clock::now() + options_.readTimeout;
        LogEntry log;
        HttpRequest req;
        std::string buf;
        HeadResult head;
        const auto finish = [&](const HttpResponse& r) {
            log.unixMs = unixMs();
            log.status = r.status;
            log_(log);
            answer(s, r);
        };
        const auto late = [&] {  // the request did not arrive in time, or the client went away
            if (!stopping() && !buf.empty()) finish({408, {}, {}});
        };
        for (;;) {
            head = parseHead(buf, req);
            if (head.state != ParseState::NeedMore) break;
            if (!receive(s, buf, deadline)) return late();
        }
        if (head.state == ParseState::Bad) {
            if (head.status == 413) log.error = errorInfo(ErrorId::McpTooLarge).code;
            return finish({head.status, {}, {}});
        }
        if (auto refused = endpoint_.checkHead(req, port_, readToken(options_.userDir), log)) return finish(*refused);
        req.body = buf.substr(head.headBytes);
        const std::string* expect = req.header("expect");
        if (expect != nullptr && *expect == "100-continue" && req.body.size() < req.contentLength &&
            !sendAll(s, "HTTP/1.1 100 Continue\r\n\r\n"))
            return;
        while (req.body.size() < req.contentLength)
            if (!receive(s, req.body, deadline)) return late();
        req.body.resize(req.contentLength);
        finish(endpoint_.handle(req, [this] { return stopping(); }, log));
    }

    void acceptLoop() {
        while (!stopping()) {
            try {
                if (pollOne(socket_, POLLIN, static_cast<int>(kSlice.count())) <= 0) continue;
                const Socket c = ::accept(socket_, nullptr, nullptr);
                if (c == kNoSocket) continue;
                if (!prepare(c)) {
                    closeSocket(c);
                    continue;
                }
                Slot* free = nullptr;
                for (auto& s : slots_)
                    if (!s.busy.load()) {
                        free = &s;
                        break;
                    }
                if (free == nullptr) {  // no free connection: say so without ever waiting for this client
                    LogEntry e;
                    e.unixMs = unixMs();
                    e.status = 429;
                    e.error = errorInfo(ErrorId::McpTooMany).code;
                    log_(e);
                    const std::string r = serialize({429, {}, {}});
                    ::send(c, r.data(), static_cast<Length>(r.size()), kSendFlags);
                    ::shutdown(c, kShutdownWrite);
                    char sink[4096];
                    if (pollOne(c, POLLIN, 20) > 0) (void)::recv(c, sink, sizeof sink, 0);
                    closeSocket(c);
                    continue;
                }
                if (free->thread.joinable()) free->thread.join();
                free->busy.store(true);
                try {
                    free->thread = std::thread([this, c, free] {
                        try {
                            serve(c);
                        } catch (...) {  // no exception leaves a server thread (spec 3.6)
                        }
                        closeSocket(c);
                        free->busy.store(false);
                    });
                } catch (...) {
                    closeSocket(c);
                    free->busy.store(false);
                }
            } catch (...) {
            }
        }
    }

    Endpoint& endpoint_;
    const ServerOptions& options_;
    Log log_;
    std::vector<Slot> slots_;
    Socket socket_ = kNoSocket;
    int port_ = 0;
    std::atomic<bool> stop_{false};
    std::thread accept_;
};

Service::Service(ServerOptions options) : options_(std::move(options)), hub_(options_.jobTimeout) {
    services_.userDir = options_.userDir;
    addAllTools(tools_);
}

Service::~Service() { stop(); }

void Service::start() {
    if (listener_ != nullptr) return;
    ServerStatus st;
    try {
        hub_.open();
        if (ensureToken(options_.userDir).empty()) {
            st.problem = "no token file";
        } else {
            EndpointOptions protocol = options_.protocol;
            protocol.services = &services_;
            auto endpoint = std::make_unique<Endpoint>(hub_, tools_, protocol);
            auto listener = std::make_unique<Listener>(*endpoint, options_, [this](LogEntry e) {
                const std::lock_guard<std::mutex> l(statusMutex_);
                if (log_.size() >= kLogEntries) log_.erase(log_.begin());
                log_.push_back(std::move(e));
            });
            if (listener->open(st.port)) {
                st.running = true;
                endpoint_ = std::move(endpoint);
                listener_ = std::move(listener);
                removeDeadLists(options_.userDir / "mcp" / "instances");
            } else {
                st.problem = "no free port";
            }
        }
    } catch (...) {
        st.problem = "could not start";
    }
    const std::lock_guard<std::mutex> l(statusMutex_);
    status_ = st;
}

void Service::stop() {
    if (listener_ == nullptr) return;
    hub_.close();  // first: no server thread may wait for us while we wait for it
    listener_.reset();
    endpoint_.reset();
    std::error_code ec;
    fs::remove(options_.userDir / "mcp" / "instances" /
                   (std::to_string(processId()) + "-" + std::to_string(status_.port) + ".json"),
               ec);
    const std::lock_guard<std::mutex> l(statusMutex_);
    status_ = {};
}

void Service::writeInstanceList() {
    if (listener_ == nullptr) return;
    try {
        const int port = status().port;
        std::string o = "{\"pid\":" + std::to_string(processId()) + ",\"port\":" + std::to_string(port) + ",\"instances\":[";
        const auto ids = hub_.ids();
        for (size_t i = 0; i < ids.size(); ++i) o += (i ? "," : "") + jsonString(ids[i]);
        o += "]}\n";
        const fs::path dir = options_.userDir / "mcp" / "instances";
        std::error_code ec;
        fs::create_directories(dir, ec);
        const fs::path file = dir / (std::to_string(processId()) + "-" + std::to_string(port) + ".json");
        fs::path temp = file;
        temp += ".tmp";
#if defined(_WIN32)
        FILE* f = _wfopen(temp.c_str(), L"wb");
#else
        FILE* f = std::fopen(temp.c_str(), "wb");
#endif
        if (f == nullptr) return;
        std::fwrite(o.data(), 1, o.size(), f);
        std::fclose(f);
        fs::rename(temp, file, ec);
    } catch (...) {
    }
}

std::string Service::attach(InstanceHost& host) {
    const std::string id = hub_.add(host);
    start();
    writeInstanceList();
    return id;
}

void Service::detach(const std::string& id) {
    services_.proposals.dropInstance(id);
    hub_.remove(id);  // waiting jobs for it end now
    if (hub_.size() == 0)
        stop();
    else
        writeInstanceList();
}

ServerStatus Service::status() const {
    const std::lock_guard<std::mutex> l(statusMutex_);
    return status_;
}

std::vector<LogEntry> Service::log() const {
    const std::lock_guard<std::mutex> l(statusMutex_);
    return log_;
}

}  // namespace sqn::mcp
