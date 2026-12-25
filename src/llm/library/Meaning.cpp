#include "Meaning.h"
#include "PlainText.h"
#include <cmath>

namespace tonkori::llm
{
    // a file of numbers: this line, the model's SHA-256, the index's own name for itself, the last passage gone through; then
    // for each passage its number, its document's, and 256 signed bytes
    static constexpr int headBytes = 8 + 64 + 40 + 4, rowBytes = 4 + 4 + Meaning::size;
    static const char mark[] = "TKNUM001";

    static const Model* searchModel (const Service& s) { for (auto& m : s.list()) if (m.role == Role::search) return &m; return nullptr; }

    bool Meaning::isThere() const
    {
        if (service == nullptr || service->isClosing()) return false;
        const auto* m = searchModel (*service);
        return m != nullptr && service->look (*m).usable();
    }
    juce::String Meaning::stamp() const { const auto* m = service != nullptr ? searchModel (*service) : nullptr; return m != nullptr ? m->sha256.paddedRight (' ', 64) : juce::String::repeatedString (" ", 64); }

    std::vector<Meaning::Numbers> Meaning::of (const juce::StringArray& texts, const Cancelled& cancelled, juce::String* problem)
    {
        std::vector<Numbers> out;
        auto fail = [&] (const juce::String& why) { if (problem != nullptr) *problem = why; return std::vector<Numbers>(); };
        if (! isThere()) return fail ("The search model is not there.");
        const auto& m = *searchModel (*service);
        Service::Answering hold (*service);
        if (const auto why = service->load (m, cancelled, {}); why.isNotEmpty()) return fail (why);
        for (int at = 0; at < texts.size(); at += 16)
        {
            juce::Array<juce::var> some;
            for (int i = at; i < juce::jmin (texts.size(), at + 16); ++i) some.add (texts[i].isEmpty() ? juce::String (" ") : texts[i]);
            const int asked = some.size();
            auto body = std::make_unique<juce::DynamicObject>();
            body->setProperty ("model", "tonkori-search"); body->setProperty ("input", some); body->setProperty ("encoding_format", "base64");
            ExchangeOptions o;
            o.cancelled = cancelled;
            o.silentMs = 60000;
            const auto x = exchange (service->helper().socketFile(), "POST", "/v1/embeddings", juce::JSON::toString (juce::var (body.release()), true), o);
            service->touch();
            if (x.cancelled) return fail ("cancelled");
            if (x.status != 200) { if (! service->helper().isRunning() || x.silent) service->unload(); return fail ("The search model did not answer."); }
            const auto json = juce::JSON::parse (x.text());
            auto* list = json["data"].getArray();
            if (list == nullptr || list->size() != asked) return fail ("The search model did not answer.");
            std::vector<Numbers> got ((size_t) asked);
            for (auto& d : *list)
            {
                const int i = (int) d["index"];
                if (i < 0 || i >= asked) return fail ("The search model did not answer.");
                auto& n = got[(size_t) i];
                if (d["embedding"].isString())
                {
                    juce::MemoryOutputStream raw;
                    if (! juce::Base64::convertFromBase64 (raw, d["embedding"].toString())) return fail ("The search model did not answer.");
                    const auto have = juce::jmin ((size_t) size, raw.getDataSize() / 4);
                    n.resize (have);
                    std::memcpy (n.data(), raw.getData(), have * 4);  // the engine's own order, and this Mac's
                }
                else if (auto* a = d["embedding"].getArray()) for (int k = 0; k < juce::jmin (size, a->size()); ++k) n.push_back ((float) (double) (*a)[k]);
                // the first numbers of this model stand on their own: they are made so
                n.resize ((size_t) size, 0.0f);
                double sum = 0;
                for (auto v : n) sum += (double) v * v;
                if (! std::isfinite (sum) || sum <= 0) return fail ("The search model did not answer.");
                for (auto& v : n) v = (float) (v / std::sqrt (sum));
            }
            for (auto& n : got) out.push_back (std::move (n));
        }
        return out;
    }

    Meaning::Numbers Meaning::ofQuestion (const juce::String& q, const Cancelled& cancelled)
    {
        const auto n = of (juce::StringArray { "Instruct: Given a question, retrieve the passages that answer it\nQuery: " + q.substring (0, 1500) }, cancelled);
        return n.empty() ? Numbers() : n[0];
    }

    //==============================================================================
    std::shared_ptr<const Meaning::Shelf> Meaning::shelf (const juce::String& index) const
    {
        const auto f = dir.getChildFile (index + ".numbers");
        const juce::ScopedLock sl (lock);
        auto& h = held[index];
        const auto when = f.getLastModificationTime();
        if (h != nullptr && h->read == when && h->bytes == f.getSize()) return h;
        h = nullptr;
        juce::FileInputStream in (f);
        if (in.failedToOpen() || f.getSize() < headBytes) return nullptr;
        char head[headBytes];
        if (in.read (head, headBytes) != headBytes || std::memcmp (head, mark, 8) != 0 || juce::String (head + 8, 64) != stamp()) return nullptr;
        auto s = std::make_shared<Shelf>();
        s->read = when; s->bytes = f.getSize();
        s->uuid = juce::String (head + 72, 40).trim();
        s->last = juce::ByteOrder::littleEndianInt (head + 112);
        const auto rows = (size_t) ((f.getSize() - headBytes) / rowBytes);        // a last one cut off is not counted
        std::vector<char> row ((size_t) rowBytes);
        s->ids.reserve (rows); s->docs.reserve (rows); s->lengths.reserve (rows); s->numbers.reserve (rows * (size_t) size);
        for (size_t r = 0; r < rows; ++r)
        {
            if (in.read (row.data(), rowBytes) != rowBytes) break;
            const auto id = juce::ByteOrder::littleEndianInt (row.data());
            if (id > s->last) break;                                 // written after the head was last brought up to date: done again
            s->ids.push_back (id);
            s->docs.push_back (juce::ByteOrder::littleEndianInt (row.data() + 4));
            double sum = 0;
            for (int k = 0; k < size; ++k) { const auto v = (juce::int8) row[(size_t) (8 + k)]; s->numbers.push_back (v); sum += (double) v * v; }
            s->lengths.push_back ((float) std::sqrt (juce::jmax (1.0, sum)));
        }
        h = s;
        return h;
    }

    int Meaning::known (const juce::String& index) const { const auto s = shelf (index); return s != nullptr ? (int) s->ids.size() : 0; }

    /** A line of notes, or of chords, has no meaning the model could know: only words are worth turning into numbers. */
    static bool isWords (const juce::String& text)
    {
        int words = 0, all = 0;
        for (auto& w : text::words (text.substring (0, 1200).toStdString()))
        { ++all; bool letters = w.folded.size() >= 3; for (char c : w.folded) letters = letters && ! std::isdigit ((unsigned char) c); words += letters ? 1 : 0; }
        return all > 0 && words * 100 >= all * 40;
    }

    juce::String Meaning::learn (const juce::String& index, const Cancelled& cancelled, const std::function<bool()>& mayWork, const Say& say)
    {
        auto stopped = [&] { return cancelled && cancelled(); };
        juce::String why;
        auto s = shelf (index);
        juce::uint32 last = s != nullptr ? s->last : 0;
        auto first = reader.every (index, last, 1, why);
        if (why.isNotEmpty()) return why;
        const auto f = dir.getChildFile (index + ".numbers");
        if (s == nullptr || s->uuid != first.uuid || first.last < last) { f.deleteFile(); last = 0; s = nullptr; }
        if (last >= first.last && s != nullptr) return {};
        dir.createDirectory();
        const auto total = juce::jmax (1, first.passages);
        int done = s != nullptr ? (int) s->ids.size() : 0;
        s = nullptr;
        juce::FileOutputStream out (f);
        if (out.failedToOpen()) return "This Mac's disk would not take it.";
        auto writeHead = [&]
        {
            char head[headBytes];
            std::memset (head, ' ', sizeof (head));
            std::memcpy (head, mark, 8);
            std::memcpy (head + 8, stamp().toRawUTF8(), 64);
            std::memcpy (head + 72, first.uuid.toRawUTF8(), juce::jmin ((size_t) 40, first.uuid.getNumBytesAsUTF8()));
            const auto l = juce::ByteOrder::swapIfBigEndian (last);
            std::memcpy (head + 112, &l, 4);
            const auto end = juce::jmax ((juce::int64) headBytes, out.getPosition());
            out.setPosition (0); out.write (head, headBytes); out.flush(); out.setPosition (end);
        };
        if (last == 0) { out.setPosition (0); out.truncate(); writeHead(); out.setPosition (headBytes); }
        else out.setPosition (headBytes + (juce::int64) done * rowBytes);
        while (! stopped())
        {
            while (mayWork && ! mayWork()) { if (stopped()) return "cancelled"; if (say) say ("Waiting: the session is playing.", -1.0); juce::Thread::sleep (300); }
            const auto run = reader.every (index, last, 64, why);
            if (why.isNotEmpty()) return why;
            if (run.found.empty()) break;
            if (run.uuid != first.uuid) return "The shelf changed meanwhile.";
            juce::StringArray texts;
            std::vector<const Found*> which;
            for (auto& x : run.found) if (isWords (x.text)) { texts.add (textOf (x)); which.push_back (&x); }
            const auto n = texts.isEmpty() ? std::vector<Numbers>() : of (texts, cancelled, &why);
            if (n.size() != which.size()) return stopped() ? "cancelled" : why;
            for (size_t i = 0; i < n.size(); ++i)
            {
                char row[rowBytes];
                const auto id = juce::ByteOrder::swapIfBigEndian (which[i]->id), doc = juce::ByteOrder::swapIfBigEndian (nameOf (which[i]->doc));
                std::memcpy (row, &id, 4); std::memcpy (row + 4, &doc, 4);
                float most = 1.0e-6f;
                for (auto v : n[i]) most = juce::jmax (most, std::abs (v));
                for (int k = 0; k < size; ++k) row[8 + k] = (char) (juce::int8) juce::roundToInt (n[i][(size_t) k] / most * 127.0f);
                out.write (row, rowBytes);
            }
            last = run.found.back().id;
            done += (int) run.found.size();
            writeHead();
            if (say) say ("Learning " + index, juce::jmin (1.0, (double) done / total));
        }
        return stopped() ? "cancelled" : juce::String();
    }

    std::vector<Meaning::Near> Meaning::nearest (const juce::String& index, const Numbers& q, int count, const juce::StringArray& onlyDocs) const
    {
        std::vector<Near> best;
        const auto s = shelf (index);
        if (s == nullptr || q.size() != (size_t) size) return best;
        std::vector<juce::uint32> only;
        for (auto& d : onlyDocs) only.push_back (nameOf (d));
        for (size_t r = 0; r < s->ids.size(); ++r)
        {
            if (! only.empty() && std::find (only.begin(), only.end(), s->docs[r]) == only.end()) continue;
            const auto* n = s->numbers.data() + r * (size_t) size;
            float sum = 0;
            for (int k = 0; k < size; ++k) sum += q[(size_t) k] * n[k];
            const double a = sum / s->lengths[r];
            if ((int) best.size() < count || a > best.back().alike)
            {
                const Near x { s->ids[r], a };
                best.insert (std::upper_bound (best.begin(), best.end(), x, [] (const Near& l, const Near& m) { return l.alike > m.alike; }), x);
                if ((int) best.size() > count) best.pop_back();
            }
        }
        return best;
    }
}
