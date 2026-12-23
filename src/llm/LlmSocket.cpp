#include "LlmSocket.h"

#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace tonkori::llm
{
    namespace
    {
        struct Fd
        {
            int fd = -1;
            ~Fd() { if (fd >= 0) ::close (fd); }
        };

        /** The body of an answer sent in chunks, as its chunks arrive in pieces. */
        struct Chunks
        {
            std::string held;
            size_t left = 0;                                         // of the chunk being read
            bool inChunk = false, done = false, bad = false;

            template <typename Out> void take (const char* d, size_t n, Out&& out)
            {
                held.append (d, n);
                while (! done && ! bad)
                {
                    if (inChunk)
                    {
                        const auto k = std::min (left, held.size());
                        if (k > 0) { out (held.data(), k); held.erase (0, k); left -= k; }
                        if (left > 0 || held.size() < 2) return;
                        held.erase (0, 2);                           // the line end after a chunk
                        inChunk = false;
                    }
                    const auto eol = held.find ("\r\n");
                    if (eol == std::string::npos) return;
                    const auto size = juce::String (held.substr (0, eol)).upToFirstOccurrenceOf (";", false, false).trim();
                    if (size.isEmpty() || ! size.containsOnly ("0123456789abcdefABCDEF")) { bad = true; return; }
                    left = (size_t) size.getHexValue64();
                    held.erase (0, eol + 2);
                    if (left == 0) { done = true; return; }
                    inChunk = true;
                }
            }
        };
    }

    Exchange exchange (const juce::File& socketFile, const juce::String& method, const juce::String& path, const juce::String& jsonBody, const ExchangeOptions& o)
    {
        Exchange x;
        sockaddr_un a {};
        a.sun_family = AF_UNIX;
        const auto name = socketFile.getFullPathName();
        if (name.getNumBytesAsUTF8() >= sizeof (a.sun_path)) return x;
        name.copyToUTF8 (a.sun_path, sizeof (a.sun_path));

        Fd s { ::socket (AF_UNIX, SOCK_STREAM, 0) };
        if (s.fd < 0) return x;
        ::fcntl (s.fd, F_SETFD, FD_CLOEXEC);
       #if JUCE_MAC
        const int one = 1;
        ::setsockopt (s.fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof (one));       // a helper that is gone is an error here, never a signal that ends the app
        constexpr int flags = 0;
       #else
        constexpr int flags = MSG_NOSIGNAL;
       #endif
        if (::connect (s.fd, reinterpret_cast<sockaddr*> (&a), sizeof (a)) != 0) return x;
        x.connected = true;
        ::fcntl (s.fd, F_SETFL, ::fcntl (s.fd, F_GETFL, 0) | O_NONBLOCK);

        auto last = juce::Time::getMillisecondCounter();
        bool anything = false;
        // waits for the line, listening for Stop ten times a second; false: the exchange is over (x says why)
        auto ready = [&] (short what)
        {
            for (;;)
            {
                if (o.cancelled && o.cancelled()) { x.cancelled = true; return false; }
                pollfd p { s.fd, what, 0 };
                const int r = ::poll (&p, 1, 100);
                if (r > 0) return true;
                if (r < 0 && errno != EINTR) return false;
                if (o.silentMs > 0 && juce::Time::getMillisecondCounter() - last > (juce::uint32) o.silentMs)
                {
                    if (o.onSilence && o.onSilence (anything)) { last = juce::Time::getMillisecondCounter(); continue; }
                    x.silent = true;
                    return false;
                }
            }
        };

        const auto bodyBytes = jsonBody.getNumBytesAsUTF8();
        juce::MemoryBlock request;
        {
            const auto head = method + " " + path + " HTTP/1.1\r\nHost: tonkori\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: " + juce::String ((juce::int64) bodyBytes) + "\r\n\r\n";
            request.append (head.toRawUTF8(), head.getNumBytesAsUTF8());
            request.append (jsonBody.toRawUTF8(), bodyBytes);
        }
        for (size_t sent = 0; sent < request.getSize();)
        {
            if (! ready (POLLOUT)) return x;
            const auto n = ::send (s.fd, static_cast<const char*> (request.getData()) + sent, request.getSize() - sent, flags);
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
            if (n <= 0) return x;
            sent += (size_t) n;
            last = juce::Time::getMillisecondCounter();
        }

        std::string head;
        bool headDone = false, chunked = false;
        juce::int64 length = -1;
        Chunks chunks;
        auto give = [&] (const char* d, size_t n)
        {
            x.body.append (d, n);
            if (o.onData && x.status == 200) o.onData (d, (int) n);
        };
        char buffer[16384];
        for (;;)
        {
            if (! ready (POLLIN)) return x;
            const auto n = ::recv (s.fd, buffer, sizeof (buffer), 0);
            if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
            if (n <= 0) break;                                       // the other end closed (or died)
            last = juce::Time::getMillisecondCounter();
            const char* d = buffer;
            auto k = (size_t) n;
            if (! headDone)
            {
                head.append (d, k);
                const auto end = head.find ("\r\n\r\n");
                if (end == std::string::npos) { if (head.size() > 65536) return x; continue; }
                headDone = true;
                auto lines = juce::StringArray::fromLines (juce::String::fromUTF8 (head.data(), (int) end));
                x.status = lines[0].fromFirstOccurrenceOf (" ", false, false).getIntValue();
                for (int i = 1; i < lines.size(); ++i)
                    x.headers.set (lines[i].upToFirstOccurrenceOf (":", false, false).trim(), lines[i].fromFirstOccurrenceOf (":", false, false).trim());
                chunked = x.headers.getValue ("Transfer-Encoding", {}).equalsIgnoreCase ("chunked");
                if (const auto l = x.headers.getValue ("Content-Length", {}); l.isNotEmpty()) length = l.getLargeIntValue();
                const auto rest = head.substr (end + 4);
                if (chunked) chunks.take (rest.data(), rest.size(), give); else if (! rest.empty()) give (rest.data(), rest.size());
            }
            else if (chunked) chunks.take (d, k, give);
            else give (d, k);
            // a comment line (": ping") is a sign of life for the line, not an answer: only an event's words count
            anything = anything || x.body.getSize() > 0;
            if (chunked ? (chunks.done || chunks.bad) : (length >= 0 && (juce::int64) x.body.getSize() >= length)) break;
        }
        x.whole = headDone && (chunked ? chunks.done : (length < 0 || (juce::int64) x.body.getSize() >= length));
        return x;
    }
}
