// SPDX-License-Identifier: AGPL-3.0-only
// Sockets and threads. Everything about the protocol is in endpoint.cpp.
#include "sqn/mcp/server.h"

#include <atomic>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <iterator>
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
using PollEntry = WSAPOLLFD;
int pollAll(PollEntry* p, size_t n, int ms) { return ::WSAPoll(p, static_cast<ULONG>(n), ms); }
int pollOne(Socket s, short events, int ms) {
    PollEntry p{s, events, 0};
    return pollAll(&p, 1, ms);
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
using PollEntry = pollfd;
int pollAll(PollEntry* p, size_t n, int ms) { return ::poll(p, static_cast<nfds_t>(n), ms); }
int pollOne(Socket s, short events, int ms) {
    PollEntry p{s, events, 0};
    return pollAll(&p, 1, ms);
}
// Never SIGPIPE, and without touching the host's signal handlers. Linux has the send flag. The macOS SDK declares it
// too, but an older macOS may not know it, so there the socket option is what counts (prepare).
#if defined(MSG_NOSIGNAL)
constexpr int kSendFlags = MSG_NOSIGNAL;
#else
constexpr int kSendFlags = 0;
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
    // A socket that did not take the option (macOS: the peer has reset it already) is never written to.
    if (::setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one) != 0) return false;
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

// Somebody already answers there, also a program that listens on every address. Waits at most `wait`.
bool answers(int port, milliseconds wait, const std::atomic<bool>& stop) {
    const Socket s = ::socket(AF_INET, SOCK_STREAM, 0);
    if (s == kNoSocket) return false;
    bool yes = false;
    const sockaddr_in a = loopback(port);
    if (prepare(s)) {
        if (::connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) == 0)
            yes = true;
        else if (wouldBlock()) {
            const auto until = Clock::now() + wait;
            int n = 0;
            while (n == 0 && !stop.load() && Clock::now() < until) n = pollOne(s, POLLOUT, 10);
            if (n != 1) {
                closeSocket(s);
                return false;
            }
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
    if (::bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 || ::listen(s, 64) != 0 || !prepare(s) ||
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

// A live SQN process lists this port (after removeDeadLists).
bool servedBySqn(const fs::path& dir, int port) {
    const std::string end = "-" + std::to_string(port) + ".json";
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), last; !ec && it != last; it.increment(ec))
        if (it->path().filename().string().ends_with(end)) return true;
    return false;
}

}  // namespace

// One thread accepts and reads the heads; a connection thread exists only for a request whose head passed every
// check (token included). So a stranger never holds one of them, and the accept thread never waits for anybody.
class Listener {
public:
    using Log = std::function<void(LogEntry)>;
    enum class State { Searching, Listening, Failed };

    Listener(Endpoint& endpoint, const ServerOptions& options, Log log)
        : endpoint_(endpoint), options_(options), log_(std::move(log)), slots_(static_cast<size_t>(options.maxConnections)) {}

    ~Listener() {
        stop_.store(true);
        if (accept_.joinable()) accept_.join();
        for (auto& s : slots_)
            if (s.thread.joinable()) s.thread.join();
        for (auto& p : pending_) closeSocket(p.socket);
        if (socket_ != kNoSocket) closeSocket(socket_);
    }

    // The port search happens on the accept thread: occupied ports must not hold the caller.
    bool start() {
        if (!initSockets()) return false;
        accept_ = std::thread([this] {
            try {
                if (search()) {
                    state_.store(State::Listening);
                    acceptLoop();
                    return;
                }
            } catch (...) {
            }
            state_.store(State::Failed);
        });
        return true;
    }
    State state() const { return state_.load(); }
    int port() const { return port_; }  // valid once Listening

private:
    struct Slot {
        std::thread thread;
        std::atomic<bool> busy{false};
        std::atomic<bool> answered{false};  // the answer is on its way, the place is free in a moment
    };
    // A connection without a checked head, or one that only still gets its refusal.
    struct Pending {
        Socket socket = kNoSocket;
        std::string in, out;
        Clock::time_point accepted, deadline;
        bool closing = false;
        // Its head has passed and it waits for a place (handOver): nothing more is read or checked until then.
        bool checked = false;
        HttpRequest request;
        size_t headBytes = 0;
        LogEntry entry;
    };

    bool stopping() const { return stop_.load(); }

    bool search() {
        const int count = options_.basePort == 0 ? 1 : options_.portCount;
        const auto end = Clock::now() + options_.searchBudget;
        for (int i = 0; i < count && !stopping(); ++i) {
            const int p = options_.basePort == 0 ? 0 : options_.basePort + i;
            if (p > 65535) break;
            const auto left = std::chrono::duration_cast<milliseconds>(end - Clock::now());
            if (left.count() <= 0) break;
            if (p != 0 && answers(p, std::min(left, milliseconds(100)), stop_)) continue;
            socket_ = listenOn(p, port_);
            if (socket_ != kNoSocket) return true;
        }
        return false;
    }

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

    // Sends first and waits only when the socket is full: an answer still goes out while the server stops (the last
    // instance closes and its waiting request says so), and stopping never waits for a client.
    bool sendAll(Socket s, std::string_view bytes) const {
        const auto deadline = Clock::now() + options_.readTimeout;
        while (!bytes.empty()) {
            const auto n = ::send(s, bytes.data(), static_cast<Length>(bytes.size()), kSendFlags);
            if (n > 0)
                bytes.remove_prefix(static_cast<size_t>(n));
            else if (!wouldBlock() || !wait(s, POLLOUT, deadline))
                return false;
        }
        return true;
    }

    // Answers, then reads away what the client still sends: closing with unread data would destroy the answer.
    void answer(Socket s, const HttpResponse& r, Slot& slot) const {
        slot.answered.store(true);  // before the client can have it and ask again
        if (!sendAll(s, serialize(r))) return;
        ::shutdown(s, kShutdownWrite);
        const auto deadline = Clock::now() + kLinger;
        std::string sink;
        size_t total = 0;
        while (total <= kMaxBodyBytes && receive(s, sink, deadline)) total += sink.size(), sink.clear();
    }

    void finish(Socket s, const HttpResponse& r, LogEntry log, Slot& slot) const {
        log.unixMs = unixMs();
        log.status = r.status;
        log_(log);
        answer(s, r, slot);
    }

    // A connection thread: the rest of a request whose head has passed.
    void serve(Socket s, HttpRequest req, std::string body, LogEntry log, Clock::time_point deadline, Slot& slot) {
        req.body = std::move(body);
        const std::string* expect = req.header("expect");
        if (expect != nullptr && *expect == "100-continue" && req.body.size() < req.contentLength &&
            !sendAll(s, "HTTP/1.1 100 Continue\r\n\r\n"))
            return;
        while (req.body.size() < req.contentLength)
            if (!receive(s, req.body, deadline)) {  // too late, or the client went away
                if (!stopping()) finish(s, {408, {}, {}}, std::move(log), slot);
                return;
            }
        req.body.resize(req.contentLength);
        const HttpResponse r = endpoint_.handle(req, [this] { return stopping(); }, log);
        finish(s, r, std::move(log), slot);
    }

    // Accept thread: the refusal is sent and drained by the loop, nobody waits for it.
    void refuse(Pending& p, const HttpResponse& r, LogEntry log) {
        log.unixMs = unixMs();
        log.status = r.status;
        log_(std::move(log));
        p.out = serialize(r);
        p.in.clear();
        p.closing = true;
        p.deadline = Clock::now() + kLinger;
    }

    // True: the socket now belongs to a connection thread. False: it stays pending, refused or to be tried again.
    bool handOver(Pending& p) {
        Slot* free = nullptr;
        bool soon = false;
        for (auto& s : slots_) {
            if (!s.busy.load()) {
                free = &s;
                break;
            }
            soon = soon || s.answered.load();
        }
        // A client that asks again right after its answer can be faster than the thread that closes the old connection:
        // then the request waits for that place, but not for long.
        if (free == nullptr && soon && Clock::now() < p.accepted + 2 * kLinger) return false;
        LogEntry& log = p.entry;
        if (free == nullptr) {
            log.error = errorInfo(ErrorId::McpTooMany).code;
            refuse(p, {429, {{"Retry-After", "1"}}, {}}, log);
            return false;
        }
        if (free->thread.joinable()) free->thread.join();
        free->answered.store(false);
        free->busy.store(true);
        const Socket c = p.socket;
        try {
            free->thread = std::thread([this, c, free, req = std::move(p.request), body = p.in.substr(p.headBytes), log,
                                        deadline = p.accepted + options_.readTimeout]() mutable {
                try {
                    serve(c, std::move(req), std::move(body), std::move(log), deadline, *free);
                } catch (...) {  // no exception leaves a server thread (spec 3.6)
                }
                closeSocket(c);
                free->busy.store(false);
            });
        } catch (...) {
            closeSocket(c);
            free->busy.store(false);
        }
        return true;
    }

    // One step of a pending connection; false: it is gone from the list (closed or handed over).
    bool step(Pending& p) {
        const bool late = Clock::now() >= p.deadline;
        char tmp[8192];
        if (p.closing) {
            if (!p.out.empty()) {
                const auto n = ::send(p.socket, p.out.data(), static_cast<Length>(p.out.size()), kSendFlags);
                if (n > 0)
                    p.out.erase(0, static_cast<size_t>(n));
                else if (!wouldBlock())
                    return drop(p);
                if (p.out.empty()) ::shutdown(p.socket, kShutdownWrite);
            }
            const auto n = ::recv(p.socket, tmp, sizeof tmp, 0);
            if (n == 0 || (n < 0 && !wouldBlock()) || late) return drop(p);
            return true;
        }
        if (p.checked) return !handOver(p);
        const auto n = ::recv(p.socket, tmp, sizeof tmp, 0);
        if (n > 0) p.in.append(tmp, static_cast<size_t>(n));
        const bool gone = n == 0 || (n < 0 && !wouldBlock());
        LogEntry& log = p.entry;
        HttpRequest& req = p.request;
        const HeadResult head = parseHead(p.in, req);
        if (head.state == ParseState::NeedMore) {
            if (!gone && !late) return true;
            if (p.in.empty()) return drop(p);
            refuse(p, {408, {}, {}}, log);  // the head did not arrive in time, or the client went away
            return true;
        }
        if (head.state == ParseState::Bad) {
            if (head.status == 413) log.error = errorInfo(ErrorId::McpTooLarge).code;
            refuse(p, {head.status, {}, {}}, log);
            return true;
        }
        if (auto refused = endpoint_.checkHead(req, port_, readToken(options_.userDir), log)) {
            refuse(p, *refused, log);
            return true;
        }
        p.checked = true;
        p.headBytes = head.headBytes;
        return !handOver(p);
    }

    static bool drop(Pending& p) {
        closeSocket(p.socket);
        return false;
    }

    void acceptNew() {
        // As many as listen() lets wait: with a short queue Linux drops a burst and the client tries again only after 1 s.
        for (int i = 0; i < 64; ++i) {  // bounded, so a flood cannot keep the loop from serving
            const Socket c = ::accept(socket_, nullptr, nullptr);
            if (c == kNoSocket) {
                if (!wouldBlock()) std::this_thread::sleep_for(kSlice);  // e.g. the process is out of descriptors
                return;
            }
            if (!prepare(c)) {
                closeSocket(c);
                continue;
            }
            if (pending_.size() >= static_cast<size_t>(options_.maxPending)) {  // the oldest stranger makes room
                // Who makes room: one that is refused already, else one that has sent nothing, else the oldest.
                auto out = std::find_if(pending_.begin(), pending_.end(), [](const Pending& p) { return p.closing; });
                if (out == pending_.end()) out = std::find_if(pending_.begin(), pending_.end(), [](const Pending& p) { return p.in.empty(); });
                if (out == pending_.end()) out = pending_.begin();
                if (!out->closing) {
                    LogEntry e;
                    e.unixMs = unixMs();
                    e.status = 429;
                    e.error = errorInfo(ErrorId::McpTooMany).code;
                    log_(e);
                }
                closeSocket(out->socket);
                pending_.erase(out);
            }
            Pending p;
            p.socket = c;
            p.accepted = Clock::now();
            p.deadline = p.accepted + std::min(options_.headTimeout, options_.readTimeout);
            pending_.push_back(std::move(p));
        }
    }

    void acceptLoop() {
        std::vector<PollEntry> polled;
        while (!stopping()) {
            try {
                polled.clear();
                polled.push_back({socket_, POLLIN, 0});
                for (const auto& p : pending_)
                    if (p.closing || !p.checked)  // a waiting one is left alone: its bytes would wake the loop for nothing
                        polled.push_back({p.socket, static_cast<short>(p.out.empty() ? POLLIN : (POLLIN | POLLOUT)), 0});
                const int n = pollAll(polled.data(), polled.size(), static_cast<int>(kSlice.count()));
                if (n < 0 && !wouldBlock()) std::this_thread::sleep_for(kSlice);
                for (size_t i = 0; i < pending_.size();) {
                    if (step(pending_[i]))
                        ++i;
                    else
                        pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
                }
                // After the steps, so a request that is already here is never the one that makes room.
                if (n > 0 && (polled[0].revents & POLLIN) != 0) acceptNew();
            } catch (...) {
                std::this_thread::sleep_for(kSlice);
            }
        }
    }

    Endpoint& endpoint_;
    const ServerOptions& options_;
    Log log_;
    std::vector<Slot> slots_;
    std::vector<Pending> pending_;  // accept thread only, oldest first
    Socket socket_ = kNoSocket;
    int port_ = 0;
    std::atomic<bool> stop_{false};
    std::atomic<State> state_{State::Searching};
    std::thread accept_;
};

Service::Service(ServerOptions options) : options_(std::move(options)), hub_(options_.jobTimeout) {
    services_.userDir = options_.userDir;
    services_.proposals.tokenKey = [dir = options_.userDir] { return sqn::mcp::tokenKey(readToken(dir)); };
    addAllTools(tools_);
}

Service::~Service() { stop(); }

void Service::start() {
    if (listener_ != nullptr) return;
    std::string problem;
    try {
        hub_.open();
        if (ensureToken(options_.userDir).empty()) {
            problem = "no token file";
        } else {
            EndpointOptions protocol = options_.protocol;
            protocol.services = &services_;
            auto endpoint = std::make_unique<Endpoint>(hub_, tools_, protocol);
            auto listener = std::make_unique<Listener>(*endpoint, options_, [this](LogEntry e) { addLog(std::move(e)); });
            if (listener->start()) {
                endpoint_ = std::move(endpoint);
                listener_ = std::move(listener);
            } else {
                problem = "could not start";
            }
        }
    } catch (...) {
        problem = "could not start";
    }
    const std::lock_guard<std::mutex> l(statusMutex_);
    status_.starting = listener_ != nullptr;
    if (listener_ == nullptr) {
        status_.problem = problem;
        retryAt_ = Clock::now() + options_.retryDelay;
    }
}

// The end of the port search, seen by the message thread.
void Service::settle() {
    if (listener_ == nullptr || status().running) return;
    const Listener::State state = listener_->state();
    if (state == Listener::State::Searching) return;
    if (state == Listener::State::Failed) {
        listener_.reset();
        endpoint_.reset();
        retryAt_ = Clock::now() + options_.retryDelay;
        const std::lock_guard<std::mutex> l(statusMutex_);
        status_ = {};
        status_.problem = "no free port";
        return;
    }
    ServerStatus st;
    st.running = true;
    st.port = listener_->port();
    const fs::path lists = options_.userDir / "mcp" / "instances";
    removeDeadLists(lists);
    // Another program has the wished port (another SQN process is fine): a client still set to it gives away the token.
    if (options_.basePort != 0 && st.port != options_.basePort && !servedBySqn(lists, options_.basePort))
        st.warning = "Another program uses port " + std::to_string(options_.basePort) + ", SQN listens on 127.0.0.1:" +
                     std::to_string(st.port) + ". An AI program that is still set to the old port sends its token to that "
                     "program: enter the new address there and renew the token.";
    {
        const std::lock_guard<std::mutex> l(statusMutex_);
        status_ = st;
    }
    writeInstanceList();
}

void Service::addLog(LogEntry e) {
    const std::lock_guard<std::mutex> l(statusMutex_);
    // Refused requests of the same kind share one line, so a stranger cannot push the real client's lines out.
    if (e.status != 200 && e.what.empty())
        for (auto it = log_.begin(); it != log_.end(); ++it)
            if (it->what.empty() && it->status == e.status && it->error == e.error) {
                e.count = it->count + 1;
                log_.erase(it);
                break;
            }
    std::vector<LogEntry>& list = e.change || !e.note.empty() ? changes_ : log_;
    if (list.size() >= kLogEntries) {
        droppedChanges_ += &list == &changes_;
        list.erase(list.begin());
    }
    list.push_back(std::move(e));
}

void Service::stop() {
    if (listener_ != nullptr) {
        hub_.close();  // first: no server thread may wait for us while we wait for it
        const int port = status().port;
        listener_.reset();
        endpoint_.reset();
        std::error_code ec;
        fs::remove(options_.userDir / "mcp" / "instances" /
                       (std::to_string(processId()) + "-" + std::to_string(port) + ".json"),
                   ec);
    }
    const std::lock_guard<std::mutex> l(statusMutex_);
    status_ = {};
}

void Service::writeInstanceList() {
    if (listener_ == nullptr || !status().running) return;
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
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    const std::string id = hub_.add(host);
    // A failed start is retried after a while, not by every new instance.
    if (status().problem.empty() || Clock::now() >= retryAt_) start();
    writeInstanceList();
    return id;
}

void Service::detach(const std::string& id) {
    // Waits for a running tick() of another thread: no job may still use an instance that is being destroyed.
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    services_.proposals.dropInstance(id);
    hub_.remove(id);  // waiting jobs for it end now
    if (hub_.size() != 0)
        writeInstanceList();
    else if (ticking_ > 0)
        stopWanted_ = true;  // called by a job: its server thread waits for the job, so stop() would never return
    else
        stop();
}

void Service::tick() {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    ++ticking_;
    hub_.service();
    if (--ticking_ > 0) return;
    if (stopWanted_) {
        stopWanted_ = false;
        if (hub_.size() == 0) stop();
    }
    if (hub_.size() == 0) return;
    settle();
    if (listener_ == nullptr && !status().problem.empty() && Clock::now() >= retryAt_) start();
}

std::vector<Proposal> Service::listProposals(const std::string& instanceId) {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    return services_.proposals.list(instanceId);
}

AcceptStatus Service::acceptProposal(const std::string& proposalId) {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    // Like a job: what runs here may close an instance, then stop() waits for the next tick.
    ++ticking_;
    const AcceptStatus status = services_.proposals.accept(proposalId);
    --ticking_;
    return status;
}

bool Service::rejectProposal(const std::string& proposalId) {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    return services_.proposals.reject(proposalId);
}

void Service::clearDecidedProposals(const std::string& instanceId) {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    services_.proposals.clearDecided(instanceId);
}

double Service::louderNotice(const std::string& instanceId) {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    return services_.proposals.notice(instanceId);
}

void Service::dismissLouderNotice(const std::string& instanceId) {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    services_.proposals.dismissNotice(instanceId);
}

bool Service::renewToken() {
    const std::lock_guard<std::recursive_mutex> l(lifecycle_);
    if (!sqn::mcp::renewToken(options_.userDir)) return false;
    services_.proposals.revoke();
    return true;
}

ServerStatus Service::status() const {
    const std::lock_guard<std::mutex> l(statusMutex_);
    return status_;
}

size_t Service::droppedChanges() const {
    const std::lock_guard<std::mutex> l(statusMutex_);
    return droppedChanges_;
}

std::vector<LogEntry> Service::log() const {
    const std::lock_guard<std::mutex> l(statusMutex_);
    std::vector<LogEntry> all;
    all.reserve(log_.size() + changes_.size());
    std::merge(log_.begin(), log_.end(), changes_.begin(), changes_.end(), std::back_inserter(all),
               [](const LogEntry& a, const LogEntry& b) { return a.unixMs < b.unixMs; });
    return all;
}

}  // namespace sqn::mcp
