#include "WindLibrary.h"
#include "../../net/Fetch.h"
#include "TonkoriDonax.h"
#include "TonkoriCharonia.h"

namespace tonkori::winds
{
    //==============================================================================
    namespace
    {
        // printed by scripts/donax/pack.py as it makes the files of the release donax-v1
        Recordings recordings[bores] {
            { "flute.donax",       33068256,  41305872, "08cf787d6ceb4128afa2848648487cf7dc869e6ae676424aa53024ce2549109d" },
            { "oboe.donax",        28629987,  38879416, "06ad8acc99af4f98de4c080383af4bb34232567ccf95b8afab389d406d7bc3d6" },
            { "clarinet.donax",    36463695,  45413024, "c019851c346d5b5870f32a32c093628668b67b376f89e30de3911a2a17b26978" },
            { "bassoon.donax",     27161917,  44352520, "ed545593879ee0f5cb6edca3424f598ddfd3bd23a753a858cb68ed698eaf71f7" },
            // and by the same script for charonia-v1
            { "horn.charonia",    32740964,  52648416, "2b506c0572c64b0f8cfeeed604f40f02867c01cefc4efe482617957f95f51cc1" },
            { "trumpet.charonia",  28171261,  41148888, "8bc47e531ccc00f3659399ca30a4113f06693da073aaeb0f590eadf4f0be859e" },
            { "trombone.charonia",  25697628,  42801448, "e64eb6e371136f26a60a70f03e12aa86896b6b7318f714249e71f68f5734e356" },
            { "tuba.charonia",    15263470,  25639440, "cbfe095824aa9da5d50f0f5ee5a5dcb15f6a6684b3b0b997a172b8d7c8f16c87" } };
    }
    const Recordings& recordingsOf (Bore k) { return recordings[k]; }
    void setRecordingsForTest (Bore k, const Recordings& r) { recordings[k] = r; }

    namespace { juce::File testFolder; std::mutex testFolderLock; }
    void setLibraryFolderForTest (const juce::File& f) { const std::lock_guard<std::mutex> hold (testFolderLock); testFolder = f; }
    juce::File libraryFolder (bool brass)
    {
        { const std::lock_guard<std::mutex> hold (testFolderLock); if (testFolder != juce::File()) return testFolder; }
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               #if JUCE_MAC
                .getChildFile ("Application Support")
               #endif
                .getChildFile ("Tonkori DAW").getChildFile ("Instruments").getChildFile (brass ? "Charonia" : "Donax");
    }
    juce::File fullBank (Bore k) { return libraryFolder (isBrass (k)).getChildFile (juce::String (recordingsOf (k).file)).withFileExtension ("bank"); }
    bool hasFull (Bore k)        { const auto& r = recordingsOf (k); return r.unpacked > 0 && fullBank (k).getSize() == r.unpacked; }

    std::shared_ptr<const Bank> smallBank (Bore k)
    {
        const bool brass = isBrass (k); const auto wanted = juce::String (boreNames[k]).toLowerCase() + (brass ? "-small.charonia" : "-small.donax");
        for (int i = 0; i < (brass ? TonkoriCharonia::namedResourceListSize : TonkoriDonax::namedResourceListSize); ++i)
            if (wanted == (brass ? TonkoriCharonia::originalFilenames[i] : TonkoriDonax::originalFilenames[i]))
            {
                int bytes = 0; const auto* data = brass ? TonkoriCharonia::getNamedResource (TonkoriCharonia::namedResourceList[i], bytes) : TonkoriDonax::getNamedResource (TonkoriDonax::namedResourceList[i], bytes);
                juce::MemoryInputStream in (data, (size_t) bytes, false); juce::String why; auto file = chelys::unpack (in, why); if (why.isNotEmpty()) return nullptr;
                std::string w; auto b = Bank::read (std::move (file), w); if (b != nullptr) std::const_pointer_cast<Bank> (b)->small = true;
                return b;
            }
        return nullptr;
    }

    //==============================================================================
    Workshop& Workshop::get()
    {
        static std::mutex once; static std::atomic<Workshop*> it { nullptr };
        if (auto* w = it.load()) return *w;
        const std::lock_guard<std::mutex> hold (once);
        if (it.load() == nullptr) it.store (new Workshop());
        return *it.load();
    }
    Workshop::Workshop() : juce::Thread ("Wind workshop") { chelys::Workshop::get(); }         // (whose rooms these are: it is made before this one, and goes after it)
    Workshop::~Workshop()
    {
        for (auto& s : stop) s = true;
        fetcher.stopThread (20000); stopThread (20000);
    }

    void Workshop::join (Client* c)
    {
        { const std::lock_guard<std::mutex> hold (joining); clients.push_back (c); }
        if (! isThreadRunning()) startThread (juce::Thread::Priority::normal);
    }
    void Workshop::leave (Client* c)
    {
        const std::lock_guard<std::mutex> hold (joining);            // (and not while it is being served)
        clients.erase (std::remove (clients.begin(), clients.end(), c), clients.end());
    }

    void Workshop::run()
    {
        while (! threadShouldExit())
        {
            { const std::lock_guard<std::mutex> hold (joining); for (auto* c : clients) c->serve(); }
            tidy (false); chelys::Workshop::get().tidyUp(); wait (20);
        }
    }

    /** What nobody plays with any more is let go of: recordings at once, since they are large; the rest when it has lain for a while. */
    void Workshop::tidy (bool all)
    {
        const std::unique_lock<std::mutex> hold (making, std::try_to_lock); if (! hold.owns_lock()) return;
        const auto now = juce::Time::getMillisecondCounter();
        auto sweep = [&] (auto& shelf, juce::uint32 patience)
        {
            for (auto& k : shelf) if (k.what.use_count() > 1) k.used = now;
            shelf.erase (std::remove_if (shelf.begin(), shelf.end(), [&] (const auto& k) { return k.what.use_count() == 1 && (all || now - k.used > patience); }), shelf.end());
        };
        sweep (banks, 10000); sweep (voices, 30000);
    }

    template <typename T, typename Make> std::shared_ptr<const T> Workshop::find (std::vector<Kept<T>>& shelf, const juce::String& key, Make&& makeIt)
    {
        for (auto& k : shelf) if (k.key == key) { k.used = juce::Time::getMillisecondCounter(); return k.what; }
        auto made = makeIt(); if (made != nullptr) shelf.push_back ({ key, made, juce::Time::getMillisecondCounter() });
        return made;
    }

    std::shared_ptr<const Sounds> Workshop::make (const Wanted& w)
    {
        auto s = std::make_shared<Sounds>(); s->instrument = std::clamp (w.instrument, 0, numInstruments - 1); const auto& what = instrumentAt (s->instrument); const Bore k = what.bore;
        {
            const std::lock_guard<std::mutex> hold (making);
            if (hasFull (k))
                s->bank = find (banks, juce::String (boreNames[k]) + " full", [&]() -> std::shared_ptr<const Bank>
                {
                    juce::FileInputStream in (fullBank (k)); if (! in.openedOk()) return nullptr;
                    std::vector<std::uint8_t> file ((size_t) in.getTotalLength()); if (in.read (file.data(), file.size()) != (std::ptrdiff_t) file.size()) return nullptr;
                    std::string why; return Bank::read (std::move (file), why);
                });
            if (s->bank == nullptr) s->bank = find (banks, juce::String (boreNames[k]) + " small", [&] { return smallBank (k); });
            if (s->bank == nullptr) return nullptr;
            s->voices = find (voices, juce::String (what.name) + " " + juce::String (w.rate, 1) + " " + juce::String (w.width, 4), [&] { return std::make_shared<const Voices> (what, w.rate, w.width); });
            // (a knob being turned leaves some behind it: only the last few are kept)
            while (voices.size() > 12) { const auto oldest = std::min_element (voices.begin(), voices.end(), [] (const auto& a, const auto& b) { return a.used < b.used; }); voices.erase (oldest); }
        }
        if (w.room >= 0) s->room = chelys::Workshop::get().room (w.room, w.rate);
        return s;
    }

    //==============================================================================
    Workshop::Seen Workshop::seen (Bore k) const
    {
        const std::lock_guard<std::mutex> hold (asking); auto s = states[(size_t) k];
        // (what is on the disk has the last word: a folder may be emptied, or brought over from another Mac)
        if (s.state == State::none || s.state == State::here) s.state = hasFull (k) ? State::here : State::none;
        return s;
    }
    void Workshop::fetch (Bore k)
    {
        {
            const std::lock_guard<std::mutex> hold (asking); auto& s = states[(size_t) k];
            if (s.state == State::waiting || s.state == State::fetching || s.state == State::checking || hasFull (k)) return;
            s = {}; s.state = State::waiting; stop[(size_t) k] = false; queue.push_back (k);
        }
        fetcher.startThread();
    }
    void Workshop::cancel (Bore k)
    {
        const std::lock_guard<std::mutex> hold (asking); stop[(size_t) k] = true;
        if (auto& s = states[(size_t) k]; s.state == State::waiting || s.state == State::failed) { s = {}; queue.erase (std::remove (queue.begin(), queue.end(), k), queue.end()); }
    }
    bool Workshop::remove (Bore k)
    {
        const bool gone = fullBank (k).deleteFile();
        { const std::lock_guard<std::mutex> hold (asking); if (gone) states[(size_t) k] = {}; }
        if (gone) { { const std::lock_guard<std::mutex> hold (making); banks.erase (std::remove_if (banks.begin(), banks.end(), [&] (const auto& b) { return b.key == juce::String (boreNames[k]) + " full"; }), banks.end()); } ++changes; }
        return gone;
    }

    void Workshop::Fetcher::run()
    {
        while (! threadShouldExit())
        {
            Bore k = flute;
            { const std::lock_guard<std::mutex> hold (shop.asking); if (shop.queue.empty()) return; k = shop.queue.front(); shop.queue.erase (shop.queue.begin()); shop.states[(size_t) k].state = State::fetching; }
            shop.fetchOne (k);
        }
    }

    void Workshop::fetchOne (Bore k)
    {
        auto say = [&] (State s, double part, double left, const juce::String& why) { const std::lock_guard<std::mutex> hold (asking); states[(size_t) k] = { s, part, left, why }; };
        const auto& r = recordingsOf (k); const auto folder = libraryFolder (isBrass (k)); const auto pack = folder.getChildFile (r.file), bank = fullBank (k);
        if (r.bytes <= 0) { say (State::failed, 0.0, -1.0, "These recordings have not been published yet"); return; }
        if (folder.createDirectory().failed()) { say (State::failed, 0.0, -1.0, "The folder for them could not be made: " + folder.getFullPathName()); return; }
        net::Wanted w; w.what = net::What::sounds; w.to = pack; w.bytes = r.bytes; w.sha256 = r.sha256;
        w.addresses = { juce::String ("https://github.com/maamo-maker/tonkori-daw/releases/download/") + (isBrass (k) ? "charonia-v1/" : "donax-v1/") + juce::String (r.file) };
        auto why = net::fetch (w, [&] (const net::Progress& p) { say (p.checking ? State::checking : State::fetching, p.total > 0 ? (double) p.done / (double) p.total : 0.0, p.secondsLeft, {}); return ! stop[(size_t) k].load(); });
        if (why == "cancelled") { say (State::none, 0.0, -1.0, {}); return; }
        if (why.isNotEmpty()) { say (State::failed, 0.0, -1.0, why); return; }
        say (State::checking, 1.0, -1.0, {});
        std::vector<std::uint8_t> file; { juce::FileInputStream in (pack); if (in.openedOk()) file = chelys::unpack (in, why); else why = "it could not be read back"; }
        const auto part = bank.getSiblingFile (bank.getFileName() + ".part");
        if (why.isEmpty())
        {
            part.deleteFile(); juce::FileOutputStream out (part);
            if (! out.openedOk() || ! out.write (file.data(), file.size())) why = "it could not be written (is the disk full?)"; else { out.flush(); if (out.getStatus().failed()) why = out.getStatus().getErrorMessage(); }
        }
        if (why.isEmpty() && ! part.moveFileTo (bank)) why = "it could not be put in its place";
        pack.deleteFile();
        if (why.isNotEmpty()) { part.deleteFile(); say (State::failed, 0.0, -1.0, why); return; }
        say (State::here, 1.0, -1.0, {}); ++changes;
    }
}
