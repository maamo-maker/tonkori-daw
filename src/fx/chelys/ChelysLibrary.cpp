#include "ChelysLibrary.h"
#include "../../net/Fetch.h"
#include "../../net/Sha256.h"
#include "TonkoriChelys.h"

namespace tonkori::chelys
{
    //==============================================================================
    namespace
    {
        // printed by scripts/chelys/pack.py as it makes the files of the release chelys-v1
        Recordings recordings[kinds] {
            { "violin.chelys",     47224390,  64600552, "2e08c4305ca0ea3b6bd9178c21b47b23853c01d6fa7b631b2e40ee1fac4dea8b" },
            { "viola.chelys",      55752512,  81178272, "15e497900e0cdbdf97dea4b149e9be22ed6138342d6c7221c87cd0fb92a4f5c0" },
            { "cello.chelys",      66980968, 104982408, "ad452f1ea2686561d1038af854989c05be7c0b4aa60d867620a20ef91bccd793" },
            { "contrabass.chelys", 65006716, 128049608, "204cd73d72b60dded3d514515628351e002ea510c35527a3d06ef5a5578e43a3" } };
    }
    const Recordings& recordingsOf (Kind k) { return recordings[k]; }
    void setRecordingsForTest (Kind k, const Recordings& r) { recordings[k] = r; }

    namespace { juce::File testFolder; std::mutex testFolderLock; }
    void setLibraryFolderForTest (const juce::File& f) { const std::lock_guard<std::mutex> hold (testFolderLock); testFolder = f; }
    juce::File libraryFolder()
    {
        { const std::lock_guard<std::mutex> hold (testFolderLock); if (testFolder != juce::File()) return testFolder; }
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               #if JUCE_MAC
                .getChildFile ("Application Support")
               #endif
                .getChildFile ("Tonkori DAW").getChildFile ("Instruments").getChildFile ("Chelys");
    }
    juce::File fullBank (Kind k) { return libraryFolder().getChildFile (juce::String (recordingsOf (k).file)).withFileExtension ("bank"); }
    bool hasFull (Kind k)        { const auto& r = recordingsOf (k); return r.unpacked > 0 && fullBank (k).getSize() == r.unpacked; }

    //==============================================================================
    std::vector<std::uint8_t> unpack (juce::InputStream& in, juce::String& why)
    {
        why = "the recordings are not whole";
        char mark[8]; if (in.read (mark, 8) != 8 || std::memcmp (mark, "CHELYSPK", 8) != 0) return {};
        if (in.readInt() != 1) { why = "the recordings are of another version"; return {}; }
        const auto size = (juce::uint32) in.readInt(); const int keeps = in.readInt(), sounds = in.readInt(); const int zipped = in.readInt(), rest = in.readInt(), short16 = in.readInt(), long24 = in.readInt();
        juce::uint8 sum[32]; if (in.read (sum, 32) != 32) return {};
        constexpr int most = 1 << 30; if (size == 0 || size > (juce::uint32) most || keeps < 1 || keeps > 100000 || sounds < 1 || sounds > 100000) return {};
        for (int n : { zipped, rest, short16, long24 }) if (n < 1 || n > most) return {};
        struct Piece { juce::uint32 at = 0, bytes = 0; int bits = 0; }; std::vector<Piece> kept ((size_t) keeps), sound ((size_t) sounds);
        auto fits = [size] (const Piece& p) { return p.at <= size && p.bytes <= size - p.at; };
        juce::int64 all = 0, n16 = 0, n24 = 0, others = 0;
        for (auto& p : kept) { p.at = (juce::uint32) in.readInt(); p.bytes = (juce::uint32) in.readInt(); if (! fits (p)) return {}; others += p.bytes; all += p.bytes; }
        for (auto& p : sound)
        {
            p.at = (juce::uint32) in.readInt(); p.bytes = (juce::uint32) in.readInt(); p.bits = in.readInt(); if (! fits (p) || (p.bits == 16 ? p.bytes % 2 != 0 : p.bits != 24 || p.bytes % 3 != 0)) return {};
            (p.bits == 16 ? n16 : n24) += p.bytes / (p.bits == 16 ? 2 : 3); all += p.bytes;
        }
        if (all != (juce::int64) size || others != rest) return {};

        std::vector<std::uint8_t> out (size);
        {
            juce::MemoryBlock z; if ((int) in.readIntoMemoryBlock (z, zipped) != zipped) return {};
            juce::MemoryInputStream from (z, false); juce::GZIPDecompressorInputStream open (from); std::vector<std::uint8_t> r ((size_t) rest); int got = 0;
            while (got < rest) { const int n = open.read (r.data() + got, rest - got); if (n <= 0) return {}; got += n; }
            size_t at = 0; for (auto& p : kept) { std::copy (r.begin() + (std::ptrdiff_t) at, r.begin() + (std::ptrdiff_t) (at + p.bytes), out.begin() + (std::ptrdiff_t) p.at); at += p.bytes; }
        }
        // the sound, each of the two kinds one FLAC from end to end
        juce::FlacAudioFormat flac;
        for (const int bits : { 16, 24 })
        {
            juce::MemoryBlock packed; const int bytes = bits == 16 ? short16 : long24; if ((int) in.readIntoMemoryBlock (packed, bytes) != bytes) return {};
            std::unique_ptr<juce::AudioFormatReader> reader (flac.createReaderFor (new juce::MemoryInputStream (packed, false), true));
            if (reader == nullptr || reader->numChannels != 1 || reader->usesFloatingPointData || reader->lengthInSamples != (bits == 16 ? n16 : n24)) return {};
            constexpr int block = 65536; std::vector<int> x ((size_t) block); juce::int64 read = 0; int have = 0, at = 0;
            for (auto& p : sound)
            {
                if (p.bits != bits) continue;
                auto* to = out.data() + p.at; const auto samples = p.bytes / (juce::uint32) (bits / 8);
                for (juce::uint32 i = 0; i < samples; ++i)
                {
                    if (at == have)
                    {
                        have = (int) std::min<juce::int64> (block, reader->lengthInSamples - read); at = 0; int* ch[1] { x.data() };
                        if (have <= 0 || ! reader->read (ch, 1, read, have, false)) return {};
                        read += have;
                    }
                    const auto v = (std::uint32_t) x[(size_t) at++];       // (as 32 bits, the sample at the top)
                    if (bits == 16) { *to++ = (std::uint8_t) (v >> 16); *to++ = (std::uint8_t) (v >> 24); }
                    else { *to++ = (std::uint8_t) (v >> 8); *to++ = (std::uint8_t) (v >> 16); *to++ = (std::uint8_t) (v >> 24); }
                }
            }
        }
        Sha256 whole; whole.add (out.data(), out.size()); constexpr int unspaced = 0; if (whole.finish() != juce::String::toHexString (sum, 32, unspaced)) return {};
        why.clear(); return out;
    }

    std::shared_ptr<const Bank> smallBank (Kind k)
    {
        const auto wanted = juce::String (kindNames[k]).toLowerCase() + "-small.chelys";
        for (int i = 0; i < TonkoriChelys::namedResourceListSize; ++i)
            if (wanted == TonkoriChelys::originalFilenames[i])
            {
                int bytes = 0; const auto* data = TonkoriChelys::getNamedResource (TonkoriChelys::namedResourceList[i], bytes);
                juce::MemoryInputStream in (data, (size_t) bytes, false); juce::String why; auto file = unpack (in, why); if (why.isNotEmpty()) return nullptr;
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
    Workshop::Workshop() : juce::Thread ("Chelys workshop") {}
    Workshop::~Workshop()
    {
        for (auto& s : stop) s = true;
        fetcher.stopThread (20000); stopThread (20000);
    }

    void Workshop::join (Client* c)
    {
        { const std::lock_guard<std::mutex> hold (joining); clients.push_back (c); lastClient = juce::Time::getMillisecondCounter(); }
        if (! isThreadRunning()) startThread (juce::Thread::Priority::normal);
    }
    void Workshop::leave (Client* c)
    {
        const std::lock_guard<std::mutex> hold (joining);            // (and not while it is being served)
        clients.erase (std::remove (clients.begin(), clients.end(), c), clients.end()); lastClient = juce::Time::getMillisecondCounter();
    }

    void Workshop::run()
    {
        while (! threadShouldExit())
        {
            { const std::lock_guard<std::mutex> hold (joining); for (auto* c : clients) c->serve(); }
            tidy (false); wait (20);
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
        sweep (banks, 10000); sweep (bodies, 30000); sweep (rooms, 30000);
    }

    template <typename T, typename Make> std::shared_ptr<const T> Workshop::find (std::vector<Kept<T>>& shelf, const juce::String& key, Make&& makeIt)
    {
        for (auto& k : shelf) if (k.key == key) { k.used = juce::Time::getMillisecondCounter(); return k.what; }
        auto made = makeIt(); if (made != nullptr) shelf.push_back ({ key, made, juce::Time::getMillisecondCounter() });
        return made;
    }

    std::shared_ptr<const HallTaps> Workshop::roomHere (int which, double rate) { return find (rooms, juce::String (which) + " " + juce::String (rate, 1), [&] { return RoomMaker::make (which, rate, Bodies::blockFor (rate)); }); }
    std::shared_ptr<const HallTaps> Workshop::room (int which, double rate)     { const std::lock_guard<std::mutex> hold (making); return roomHere (which, rate); }

    std::shared_ptr<const Sounds> Workshop::make (const Wanted& w)
    {
        const std::lock_guard<std::mutex> hold (making); auto s = std::make_shared<Sounds>(); const juce::String rate (w.rate, 1);
        if (hasFull (w.kind))
            s->bank = find (banks, juce::String (kindNames[w.kind]) + " full", [&]() -> std::shared_ptr<const Bank>
            {
                juce::FileInputStream in (fullBank (w.kind)); if (! in.openedOk()) return nullptr;
                std::vector<std::uint8_t> file ((size_t) in.getTotalLength()); if (in.read (file.data(), file.size()) != (std::ptrdiff_t) file.size()) return nullptr;
                std::string why; return Bank::read (std::move (file), why);
            });
        if (s->bank == nullptr) s->bank = find (banks, juce::String (kindNames[w.kind]) + " small", [&] { return smallBank (w.kind); });
        if (s->bank == nullptr) return nullptr;
        const auto like = juce::String (kindNames[w.kind]) + (s->bank->small ? " small " : " full ") + rate + " " + juce::String (w.size, 4) + " " + juce::String (w.width, 4);
        s->bodies = find (bodies, like, [&] { return std::make_shared<const Bodies> (*s->bank, w.rate, w.size, w.width); });
        if (w.room >= 0) s->room = roomHere (w.room, w.rate);
        // (a knob being turned leaves bodies behind it: only the last few are kept)
        while (bodies.size() > 12) { const auto oldest = std::min_element (bodies.begin(), bodies.end(), [] (const auto& a, const auto& b) { return a.used < b.used; }); bodies.erase (oldest); }
        return s;
    }

    //==============================================================================
    Workshop::Seen Workshop::seen (Kind k) const
    {
        const std::lock_guard<std::mutex> hold (asking); auto s = states[(size_t) k];
        // (what is on the disk has the last word: a folder may be emptied, or brought over from another Mac)
        if (s.state == State::none || s.state == State::here) s.state = hasFull (k) ? State::here : State::none;
        return s;
    }
    void Workshop::fetch (Kind k)
    {
        {
            const std::lock_guard<std::mutex> hold (asking); auto& s = states[(size_t) k];
            if (s.state == State::waiting || s.state == State::fetching || s.state == State::checking || hasFull (k)) return;
            s = {}; s.state = State::waiting; stop[(size_t) k] = false; queue.push_back (k);
        }
        fetcher.startThread();
    }
    void Workshop::cancel (Kind k)
    {
        const std::lock_guard<std::mutex> hold (asking); stop[(size_t) k] = true;
        if (auto& s = states[(size_t) k]; s.state == State::waiting || s.state == State::failed) { s = {}; queue.erase (std::remove (queue.begin(), queue.end(), k), queue.end()); }
    }
    bool Workshop::remove (Kind k)
    {
        const bool gone = fullBank (k).deleteFile();
        { const std::lock_guard<std::mutex> hold (asking); if (gone) states[(size_t) k] = {}; }
        if (gone) { { const std::lock_guard<std::mutex> hold (making); banks.erase (std::remove_if (banks.begin(), banks.end(), [&] (const auto& b) { return b.key == juce::String (kindNames[k]) + " full"; }), banks.end()); } ++changes; }
        return gone;
    }

    void Workshop::Fetcher::run()
    {
        while (! threadShouldExit())
        {
            Kind k = cello;
            { const std::lock_guard<std::mutex> hold (shop.asking); if (shop.queue.empty()) return; k = shop.queue.front(); shop.queue.erase (shop.queue.begin()); shop.states[(size_t) k].state = State::fetching; }
            shop.fetchOne (k);
        }
    }

    void Workshop::fetchOne (Kind k)
    {
        auto say = [&] (State s, double part, double left, const juce::String& why) { const std::lock_guard<std::mutex> hold (asking); states[(size_t) k] = { s, part, left, why }; };
        const auto& r = recordingsOf (k); const auto folder = libraryFolder(); const auto pack = folder.getChildFile (r.file), bank = fullBank (k);
        if (r.bytes <= 0) { say (State::failed, 0.0, -1.0, "These recordings have not been published yet"); return; }
        if (folder.createDirectory().failed()) { say (State::failed, 0.0, -1.0, "The folder for them could not be made: " + folder.getFullPathName()); return; }
        net::Wanted w; w.what = net::What::sounds; w.to = pack; w.bytes = r.bytes; w.sha256 = r.sha256;
        w.addresses = { "https://github.com/maamo-maker/tonkori-daw/releases/download/chelys-v1/" + juce::String (r.file) };
        auto why = net::fetch (w, [&] (const net::Progress& p) { say (p.checking ? State::checking : State::fetching, p.total > 0 ? (double) p.done / (double) p.total : 0.0, p.secondsLeft, {}); return ! stop[(size_t) k].load(); });
        if (why == "cancelled") { say (State::none, 0.0, -1.0, {}); return; }
        if (why.isNotEmpty()) { say (State::failed, 0.0, -1.0, why); return; }
        say (State::checking, 1.0, -1.0, {});
        std::vector<std::uint8_t> file; { juce::FileInputStream in (pack); if (in.openedOk()) file = unpack (in, why); else why = "it could not be read back"; }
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
