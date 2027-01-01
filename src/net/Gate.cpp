#include "Gate.h"

namespace tonkori::net
{
    namespace
    {
        std::atomic<bool> closed { false };
        std::atomic<int> askedFor { 0 }, letThrough { 0 };
        juce::CriticalSection standInLock;
        StandIns standIns;

        thread_local int once = -1;                                  // the kind of request let out all the same, once

        bool pass (What w, juce::String& refused, bool* letOutOnce = nullptr)
        {
            ++askedFor;
            refused = whyNot (w);
            if (refused.isNotEmpty() && letOutOnce != nullptr && once == (int) w) { once = -1; *letOutOnce = true; refused = {}; }
            if (refused.isNotEmpty()) return false;
            ++letThrough;
            return true;
        }

        /** A stream that ends when the gate closes. */
        struct Guarded : juce::InputStream
        {
            Guarded (std::unique_ptr<juce::InputStream> s, bool all) : in (std::move (s)), allTheSame (all) {}
            juce::int64 getTotalLength() override           { return in->getTotalLength(); }
            bool isExhausted() override                     { return shut() || in->isExhausted(); }
            int read (void* d, int n) override              { return shut() ? 0 : in->read (d, n); }
            juce::int64 getPosition() override              { return in->getPosition(); }
            bool setPosition (juce::int64 p) override       { return in->setPosition (p); }
            bool shut() const { return closed.load() && ! allTheSame; }
            std::unique_ptr<juce::InputStream> in;
            const bool allTheSame;
        };
    }

    bool isThisMac (const juce::String& address)
    {
        const auto a = address.trim().toLowerCase();
        return a == "localhost" || a == "::1" || (a.startsWith ("127.") && a.containsOnly ("0123456789."));
    }

    LetOutOnce::LetOutOnce (What w) { once = (int) w; }
    LetOutOnce::~LetOutOnce() { once = -1; }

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
                         : w == What::mixer ? "the interface's mixer is not reached on another machine" : w == What::shared ? "the shared project is not reached"
                         : w == What::speechModel ? "the speech model is not downloaded" : w == What::stemModel ? "the stem model is not downloaded" : w == What::sounds ? "the instrument's recordings are not downloaded" : w == What::catalog ? "newer models are not looked for" : w == What::library ? "the library's shelves are not looked for or downloaded" : "Tonkori LLM's model is not downloaded";
        return juce::String ("Unplugged is on: ") + what + ". Turn it off in Settings > AI.";
    }

    std::unique_ptr<juce::InputStream> open (What w, const juce::URL& url, const juce::URL::InputStreamOptions& o, juce::String& refused)
    {
        bool allTheSame = false;
        if (! pass (w, refused, &allTheSame)) return nullptr;
        decltype (StandIns::open) standIn;
        { const juce::ScopedLock sl (standInLock); standIn = standIns.open; }
        auto in = standIn ? standIn (url, o) : url.createInputStream (o);
        return in != nullptr ? std::make_unique<Guarded> (std::move (in), allTheSame) : nullptr;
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
