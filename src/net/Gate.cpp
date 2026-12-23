#include "Gate.h"

namespace tonkori::net
{
    namespace
    {
        std::atomic<bool> closed { false };
        std::atomic<int> askedFor { 0 }, letThrough { 0 };
        juce::CriticalSection standInLock;
        StandIns standIns;

        bool pass (What w, juce::String& refused)
        {
            ++askedFor;
            refused = whyNot (w);
            if (refused.isNotEmpty()) return false;
            ++letThrough;
            return true;
        }

        /** A stream that ends when the gate closes. */
        struct Guarded : juce::InputStream
        {
            explicit Guarded (std::unique_ptr<juce::InputStream> s) : in (std::move (s)) {}
            juce::int64 getTotalLength() override           { return in->getTotalLength(); }
            bool isExhausted() override                     { return closed.load() || in->isExhausted(); }
            int read (void* d, int n) override              { return closed.load() ? 0 : in->read (d, n); }
            juce::int64 getPosition() override              { return in->getPosition(); }
            bool setPosition (juce::int64 p) override       { return in->setPosition (p); }
            std::unique_ptr<juce::InputStream> in;
        };
    }

    bool isThisMac (const juce::String& address)
    {
        const auto a = address.trim().toLowerCase();
        return a == "localhost" || a == "::1" || (a.startsWith ("127.") && a.containsOnly ("0123456789."));
    }

    bool unplugged() { return closed.load(); }
    void setUnplugged (bool on, juce::PropertiesFile* keepIn)
    {
        closed = on;
        if (keepIn != nullptr) { keepIn->setValue ("tkUnplugged", on); keepIn->saveIfNeeded(); }
    }
    void loadSwitch (juce::PropertiesFile& p) { closed = p.getBoolValue ("tkUnplugged", false); }

    juce::String whyNot (What w)
    {
        if (! closed.load()) return {};
        const char* what = w == What::claude ? "Claude is not contacted" : w == What::webPage ? "no web page is opened" : w == What::link ? "Ableton Link stays off (it speaks to other Macs on the network)"
                         : w == What::mixer ? "the interface's mixer is not reached on another machine"
                         : w == What::speechModel ? "the speech model is not downloaded" : w == What::stemModel ? "the stem model is not downloaded" : w == What::library ? "the library's shelves are not looked for or downloaded" : "Tonkori LLM's model is not downloaded";
        return juce::String ("Unplugged is on: ") + what + ". Turn it off in Settings > AI.";
    }

    std::unique_ptr<juce::InputStream> open (What w, const juce::URL& url, const juce::URL::InputStreamOptions& o, juce::String& refused)
    {
        if (! pass (w, refused)) return nullptr;
        decltype (StandIns::open) standIn;
        { const juce::ScopedLock sl (standInLock); standIn = standIns.open; }
        auto in = standIn ? standIn (url, o) : url.createInputStream (o);
        return in != nullptr ? std::make_unique<Guarded> (std::move (in)) : nullptr;
    }

    bool browse (const juce::String& address, juce::String& refused)
    {
        if (! pass (What::webPage, refused)) return false;
        decltype (StandIns::browse) standIn;
        { const juce::ScopedLock sl (standInLock); standIn = standIns.browse; }
        const juce::URL url (address);
        return standIn ? standIn (url) : url.launchInDefaultBrowser();
    }

    bool mayUse (What w, juce::String& refused) { return pass (w, refused); }

    Counts counts() { return { askedFor.load(), letThrough.load() }; }
    void setStandIns (StandIns s) { const juce::ScopedLock sl (standInLock); standIns = std::move (s); }
}
