#pragma once
#include "Protocol.h"

namespace assistant
{
/** A small web server that only this computer can reach. */
class Server : private juce::Thread
{
public:
    Server (Tools& t, const Protocol& p) : Thread ("assistant"), tools (t), protocol (p) {}
    ~Server() override { stop(); }

    bool start (int port) { if (! listener.createListener (port, "127.0.0.1")) return false; startThread(); return true; }
    /** Message thread. Anything half done is let go. */
    void stop()
    {
        tools.closing = true; signalThreadShouldExit(); listener.close(); stopThread (5000);
        while (callers.getNumJobs() > 0) juce::Thread::sleep (5);
        tools.closing = false;
    }

private:
    static constexpr int longestHead = 16384, longestBody = 1 << 20, together = 6;
    Tools& tools; const Protocol& protocol; juce::StreamingSocket listener; juce::ThreadPool callers { juce::ThreadPoolOptions{}.withNumberOfThreads (together) };

    void run() override
    {
        while (! threadShouldExit())
        {
            std::shared_ptr<juce::StreamingSocket> c (listener.waitForNextConnection()); if (c == nullptr) { if (! threadShouldExit()) wait (20); continue; }
            if (! c->isLocal() || callers.getNumJobs() >= 4 * together) continue;
            callers.addJob ([this, c] { serve (*c); });
        }
    }
    void serve (juce::StreamingSocket& c)
    {
        Request r; const auto deadline = juce::Time::getMillisecondCounterHiRes() + 5000; juce::MemoryBlock got; int head = -1, body = 0; char part[8192];
        for (;;)
        {
            if (head < 0)
            {
                const auto text = juce::String::fromUTF8 (static_cast<const char*> (got.getData()), (int) juce::jmin (got.getSize(), (size_t) longestHead)); const auto* d = static_cast<const char*> (got.getData());
                for (size_t i = 0; i + 3 < got.getSize() && head < 0; ++i) if (std::memcmp (d + i, "\r\n\r\n", 4) == 0) head = (int) i + 4;
                if (head < 0 && got.getSize() > (size_t) longestHead) { send (c, { 431, {} }); return; }
                if (head >= 0)
                {
                    auto lines = juce::StringArray::fromLines (juce::String::fromUTF8 (d, head - 4)); const auto first = juce::StringArray::fromTokens (lines[0], " ", ""); if (first.size() != 3) { send (c, { 400, {} }); return; }
                    r.method = first[0]; r.path = first[1]; for (int i = 1; i < lines.size(); ++i) r.headers.set (lines[i].upToFirstOccurrenceOf (":", false, false).trim(), lines[i].fromFirstOccurrenceOf (":", false, false).trim());
                    const auto length = r.headers["Content-Length"]; if (r.headers.containsKey ("Transfer-Encoding") || (r.method == "POST" && (length.isEmpty() || ! length.containsOnly ("0123456789")))) { send (c, { 411, {} }); return; }
                    if (length.length() > 8 || length.getIntValue() > longestBody) { send (c, { 413, {} }); return; } body = length.getIntValue();
                }
            }
            if (head >= 0 && got.getSize() >= (size_t) (head + body)) break;
            if (tools.closing || juce::Time::getMillisecondCounterHiRes() > deadline) return;
            const int ready = c.waitUntilReady (true, 100); if (ready < 0) return; if (ready == 0) continue;
            const int n = c.read (part, sizeof (part), false); if (n <= 0) return; got.append (part, (size_t) n);
        }
        r.body = juce::String::fromUTF8 (static_cast<const char*> (got.getData()) + head, body); send (c, protocol.answer (r));
    }
    static void send (juce::StreamingSocket& c, const Answer& a)
    {
        static const std::map<int, const char*> words { { 200, "OK" }, { 202, "Accepted" }, { 400, "Bad Request" }, { 401, "Unauthorized" }, { 403, "Forbidden" }, { 404, "Not Found" }, { 405, "Method Not Allowed" }, { 411, "Length Required" }, { 413, "Content Too Large" }, { 431, "Request Header Fields Too Large" } };
        juce::String h; h << "HTTP/1.1 " << a.status << " " << words.at (a.status) << "\r\nContent-Length: " << (int) a.body.getNumBytesAsUTF8() << "\r\nConnection: close\r\nCache-Control: no-store\r\n" << (a.body.isNotEmpty() ? "Content-Type: application/json\r\n" : "") << (a.status == 405 ? "Allow: POST\r\n" : "") << "\r\n" << a.body;
        const char* d = h.toRawUTF8(); for (int left = (int) h.getNumBytesAsUTF8(); left > 0;) { const int n = c.write (d, left); if (n <= 0) return; d += n; left -= n; }
    }
};
}
