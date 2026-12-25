#include "AiCore.h"
#include "../net/Gate.h"

#if JUCE_MAC
namespace tonkori::platform
{
    bool keychainSave (const std::string&);
    std::string keychainLoad();
    void keychainRemove();
}
#endif

namespace tonkori::ai
{
    Transport httpsTransport()
    {
        return [] (const Request& rq, const std::function<bool()>& cancelled)
        {
            Response rs;
            juce::String headers;
            for (auto& k : rq.headers.getAllKeys()) headers << k << ": " << rq.headers[k] << "\r\n";
            int status = 0;
            juce::String refused;
            auto stream = net::open (net::What::claude, juce::URL (rq.url).withPOSTData (rq.body),
                                     juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                                         .withExtraHeaders (headers).withConnectionTimeoutMs (30000).withStatusCode (&status).withHttpRequestCmd ("POST")
                                         .withResponseHeaders (&rs.headers), refused);
            if (stream == nullptr) { rs.networkError = refused.isNotEmpty() ? refused : juce::String ("no connection"); return rs; }
            juce::MemoryOutputStream out;
            char buffer[8192];
            while (! stream->isExhausted())
            {
                if (cancelled && cancelled()) { rs.networkError = "stopped"; return rs; }
                // a streamed answer is read in small pieces: a read may wait until its whole size has come
                const auto n = stream->read (buffer, rq.onChunk ? 256 : (int) sizeof (buffer));
                if (n <= 0) break;
                out.write (buffer, (size_t) n);
                if (rq.onChunk && status == 200) rq.onChunk (buffer, n);       // a streamed answer, as it comes
            }
            rs.status = status;
            rs.body = out.toUTF8();
            return rs;
        };
    }

    namespace keys
    {
       #if JUCE_MAC
        bool save (const juce::String& key)   { return platform::keychainSave (key.trim().toStdString()); }
        juce::String load()                   { return juce::String (platform::keychainLoad()); }
        void remove()                         { platform::keychainRemove(); }
        bool kept()                           { return true; }
       #else
        // no keychain here: the key lives for this run only and is written nowhere
        static juce::String& held() { static juce::String k; return k; }
        bool save (const juce::String& key)   { held() = key.trim(); return true; }
        juce::String load()                   { return held(); }
        void remove()                         { held().clear(); }
        bool kept()                           { return false; }
       #endif
    }
}
