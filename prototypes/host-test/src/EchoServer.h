#pragma once
#include <juce_core/juce_core.h>

// Listening TCP socket on 127.0.0.1 for the host test. Everything runs on its own
// thread, never on the audio thread. Tries basePort..basePort+99 (fallback to the
// next free one). Serves one client at a time and echoes each line back.
class EchoServer : private juce::Thread
{
public:
    static constexpr int basePort = 47800;

    EchoServer() : juce::Thread ("SQN host test echo") {}
    ~EchoServer() override { stop(); }

    void start() { if (! isThreadRunning()) startThread(); }
    void stop()  { stopThread (3000); }  // thread polls with 200 ms timeouts, exits fast

    int getPort() const        { return port.load(); }          // 0 = none yet
    int getConnections() const { return connections.load(); }
    int getLinesEchoed() const { return lines.load(); }

private:
    void run() override
    {
        juce::StreamingSocket listener;
        int p = basePort;
        for (; p < basePort + 100; ++p)
            if (listener.createListener (p, "127.0.0.1"))
                break;
        if (p >= basePort + 100)
        {
            port = -1;  // no free port
            return;
        }
        port = p;

        while (! threadShouldExit())
        {
            if (listener.waitUntilReady (true, 200) != 1)
                continue;
            std::unique_ptr<juce::StreamingSocket> client (listener.waitForNextConnection());
            if (client == nullptr)
                continue;
            ++connections;
            serve (*client);
        }
    }

    void serve (juce::StreamingSocket& c)
    {
        juce::String pending;
        char buf[256];
        while (! threadShouldExit())
        {
            const int ready = c.waitUntilReady (true, 200);
            if (ready < 0) return;      // error / closed
            if (ready == 0) continue;   // timeout, re-check exit flag
            const int n = c.read (buf, (int) sizeof (buf), false);
            if (n <= 0) return;         // peer closed
            pending += juce::String::fromUTF8 (buf, n);
            if (pending.length() > 65536) pending = {};  // no unbounded growth
            int nl;
            while ((nl = pending.indexOfChar ('\n')) >= 0)
            {
                const auto reply = "echo: " + pending.substring (0, nl).trimEnd() + "\n";
                pending = pending.substring (nl + 1);
                c.write (reply.toRawUTF8(), (int) reply.getNumBytesAsUTF8());
                ++lines;
            }
        }
    }

    std::atomic<int> port { 0 }, connections { 0 }, lines { 0 };
};
