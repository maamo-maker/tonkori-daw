#include "AiCore.h"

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
            auto stream = juce::URL (rq.url).withPOSTData (rq.body)
                              .createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inPostData)
                                                      .withExtraHeaders (headers).withConnectionTimeoutMs (30000).withStatusCode (&status).withHttpRequestCmd ("POST"));
            if (stream == nullptr) { rs.networkError = "no connection"; return rs; }
            juce::MemoryOutputStream out;
            char buffer[8192];
            while (! stream->isExhausted())
            {
                if (cancelled && cancelled()) { rs.networkError = "stopped"; return rs; }
                const auto n = stream->read (buffer, (int) sizeof (buffer));
                if (n <= 0) break;
                out.write (buffer, (size_t) n);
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
