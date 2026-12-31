#pragma once

#include "notes/NoteModel.h"
#include "notes/AnalysisFile.h"

/*  The file a clip plays for its notes: the recording (as its spectral regions left it) with the edited notes in it, as 32-bit floats.

    A new edit does not make it anew. The file of the state before is copied, which on a Mac's own disk takes no time and no room, and
    in the copy only the stretches that differ are written: put back as they were recorded, or rendered. So an edit costs what the note
    costs, in a clip of an hour as in one of a minute. */
namespace tonkori::notes
{
    /** A file that was made, and what is in it. */
    struct MadeFile
    {
        juce::File file, from;                                       // `from`: what it was made of
        std::vector<Touched> touched;
    };

    /** Reads any recording the app can read, a piece at a time. */
    inline std::shared_ptr<DiskAudio> audioOf (const juce::File& f, juce::AudioFormatManager& fm)
    {
        if (auto a = DiskAudio::onFile (f, false)) return a;
        std::shared_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr || r->lengthInSamples <= 0) return {};
        return DiskAudio::from ((int) r->numChannels, r->lengthInSamples, r->sampleRate, [r] (juce::int64 start, int n, juce::AudioBuffer<float>& to, int into)
        {
            juce::AudioBuffer<float> part (to.getArrayOfWritePointers(), juce::jmin (to.getNumChannels(), (int) r->numChannels), into, n);
            return r->read (&part, 0, n, start, true, true);
        });
    }

    inline MonoSource monoOf (std::shared_ptr<const DiskAudio> a)
    {
        auto all = std::make_shared<juce::AudioBuffer<float>>();
        return { a->getNumSamples(), [a, all] (juce::int64 start, int n, float* to)
        {
            const int channels = a->getNumChannels();
            all->setSize (channels, n, false, false, true);
            a->read (start, n, *all);
            std::fill (to, to + n, 0.0f);
            for (int c = 0; c < channels; ++c) juce::FloatVectorOperations::addWithMultiply (to, all->getReadPointer (c), 1.0f / (float) channels, n);
        } };
    }

    /** What is in a recording: read when it was looked through before, or looked through now. Null when stopped, or when it cannot be read. */
    struct Found
    {
        Detected all; std::vector<Note> notes; KeyFound key; juce::String mark;
        std::shared_ptr<const Voices> chords;                        // every voice: then `all` holds their lines, one after another
    };
    inline std::shared_ptr<const Found> findIn (const juce::File& f, juce::AudioFormatManager& fm, const AnalysisStore& store, const KeepGoing& go = {}, Crew* crew = nullptr, const std::function<void (int)>& heard = {}, Kind kind = Kind::one)
    {
        const auto a = audioOf (f, fm);
        if (a == nullptr) return {};
        auto r = std::make_shared<Found>();
        const auto mono = monoOf (a);
        if (! AnalysisStore::markOf (mono, a->getRate(), r->mark, go)) return {};
        if (kind == Kind::every)
        {
            auto v = std::make_shared<Voices>();
            if (! store.loadVoices (r->mark, *v))
            {
                // (it is gone through twice: for the notes, and then for what each is made of)
                auto told = mono;
                const double frame = hop * spread (a->getRate());
                told.read = [&mono, &heard, frame, past = 0.0, last = (juce::int64) 0] (juce::int64 start, int n, float* to) mutable
                {
                    if (start + n < last - mono.length / 2) past = 0.5 * (double) mono.length / frame;
                    last = juce::jmax ((juce::int64) 0, start + n);
                    if (heard) heard ((int) (past + 0.5 * (double) last / frame));
                    mono.read (start, n, to);
                };
                if (! findVoices (told, a->getRate(), *v, go)) return {};
                store.saveVoices (r->mark, *v);
            }
            r->all.analysis = v->lines; r->notes = v->notes; r->chords = v;
            r->key = findKey (r->notes);
            return r;
        }
        if (! store.load (r->mark, r->all, r->notes))
        {
            if (! findNotes (mono, a->getRate(), r->all, r->notes, go, crew, heard)) return {};
            store.save (r->mark, r->all, r->notes);
        }
        for (auto& s : r->all.spans) if (s.kind == Span::Kind::sibilant) r->all.analysis.hisses.push_back ({ s.start, s.end });
        number (r->notes);
        r->key = findKey (r->notes);
        return r;
    }

    /** The pitch of a note as it sounds, along it: when (between the two ends of `to`), and which. Every 5 ms. */
    inline std::vector<std::pair<double, double>> lineOf (const Analysis& a, const Note& n, const std::pair<double, double>& to)
    {
        std::vector<std::pair<double, double>> line;
        std::vector<float> slow, fast;
        decompose (a, n, slow, fast);
        const auto pins = pinsOf (n, to);
        size_t pen = 0;
        for (int f = juce::jmax (0, n.firstFrame); f <= n.lastFrame && f < (int) a.frames.size(); ++f)
        {
            const auto k = (size_t) (f - n.firstFrame);
            if (a.frames[(size_t) f].midi <= 0 || k >= slow.size()) continue;
            const double sung = juce::jlimit (n.start, n.end, a.frameTime (f)), u = (sung - n.start) / juce::jmax (1.0e-6, n.end - n.start);
            double over = n.driftAmount * slow[k] + n.modulationAmount * fast[k];
            if (! n.drawn.empty() && u >= n.drawn.front().first && u <= n.drawn.back().first)
            {
                while (pen + 1 < n.drawn.size() && n.drawn[pen + 1].first < u) ++pen;
                const auto [u0, y0] = n.drawn[pen]; const auto [u1, y1] = n.drawn[juce::jmin (pen + 1, n.drawn.size() - 1)];
                over = u1 > u0 ? y0 + (y1 - y0) * (u - u0) / (u1 - u0) : y0;
            }
            const double at = along (pins, sung);
            if (line.empty() || at > line.back().first) line.push_back ({ at, n.editedCentre() + over });
        }
        return line;
    }

    /** What was found in the recordings of a session, held as long as it is of use: the dock draws from it and the keeper renders with it. Any
        thread. */
    class Finder
    {
    public:
        explicit Finder (juce::AudioFormatManager& f) : fm (f) {}

        /** What is known already, or nothing. */
        std::shared_ptr<const Found> get (const juce::File& f, Kind kind = Kind::one) const
        {
            const std::lock_guard<std::mutex> l (lock);
            for (auto& [name, found] : all) if (name == nameOf (f, kind)) return found;
            return {};
        }

        /** Looks through it when it has to; one recording at a time. Not the message thread. */
        std::shared_ptr<const Found> find (const juce::File& f, const KeepGoing& go = {}, const std::function<void (int)>& heard = {}, Kind kind = Kind::one)
        {
            if (auto r = get (f, kind)) return r;
            const std::lock_guard<std::mutex> one (work);
            if (auto r = get (f, kind)) return r;
            Crew crew (juce::jlimit (1, 6, juce::SystemStats::getNumPhysicalCpus() - 1));
            auto r = findIn (f, fm, AnalysisStore::usual(), go, &crew, heard, kind);
            if (r != nullptr)
            {
                const std::lock_guard<std::mutex> l (lock);
                all.push_back ({ nameOf (f, kind), r });
                if (all.size() > 12) all.pop_front();
            }
            return r;
        }

        /** What the edits of voices change, as it was made: the next edit needs only its own. */
        Changes changes;

    private:
        static juce::String nameOf (const juce::File& f, Kind kind) { return juce::String (kind == Kind::every ? "every " : "") + f.getFullPathName() + "|" + juce::String (f.getSize()) + "|" + juce::String (f.getLastModificationTime().toMilliseconds()); }
        juce::AudioFormatManager& fm;
        mutable std::mutex lock, work;
        std::deque<std::pair<juce::String, std::shared_ptr<const Found>>> all;
    };

    /** Makes `to`. `last`: a file made before of the same recording, or nothing. Empty when it went well, else why not ("cancelled"). `made` is
        told what is in it. */
    inline juce::String makeFile (const juce::File& from, const Analysis& a, const std::vector<Note>& notes, const MadeFile* last, const juce::File& to, juce::AudioFormatManager& fm,
                                  const std::function<bool (double)>& go, MadeFile& made, Engine engine = Engine::stretcher)
    {
        made = { to, from, touched (a, notes, engine) };
        const auto cannot = [&to] { return to.getFileName() + " could not be written: is the disk full?"; };
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        to.getParentDirectory().createDirectory();
        part.deleteFile();
        std::vector<Touched> back, anew = made.touched;                      // what is to be as it was recorded again, and what is to be made
        const bool copied = last != nullptr && last->from == from && last->file.existsAsFile() && last->file.copyFileTo (part);
        if (copied)
        {
            const auto in = [] (const std::vector<Touched>& v, const Touched& t) { return std::find (v.begin(), v.end(), t) != v.end(); };
            for (auto& t : last->touched) if (! in (made.touched, t)) back.push_back (t);
            anew.erase (std::remove_if (anew.begin(), anew.end(), [&] (const Touched& t) { return in (last->touched, t); }), anew.end());
        }
        else if (const auto wrong = spectral::render (from, {}, 1, part, fm, [&go] (double p) { return ! go || go (0.5 * p); }); wrong.isNotEmpty()) { part.deleteFile(); return wrong; }

        const auto source = audioOf (from, fm);
        const auto file = DiskAudio::onFile (part, true);
        if (source == nullptr || file == nullptr || file->getNumSamples() != source->getNumSamples()) { part.deleteFile(); return from.getFileName() + " could not be read."; }
        const double rate = source->getRate();
        juce::AudioBuffer<float> b (source->getNumChannels(), 1 << 15);
        // a sample more on both sides: a stretch that ends within a sample ends after it
        for (auto& t : back)
            for (auto at = juce::jmax ((juce::int64) 0, (juce::int64) std::floor (t.start * rate) - 1), end = juce::jmin (source->getNumSamples(), (juce::int64) std::ceil (t.end * rate) + 1); at < end; at += b.getNumSamples())
            {
                const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), end - at);
                if (! source->read (at, n, b) || ! file->write (at, b, 0, n)) { part.deleteFile(); return cannot(); }
            }
        // what was put back may have reached into a neighbour that stays: those are made again too
        if (! back.empty())
            for (auto& t : made.touched)
                if (std::find (anew.begin(), anew.end(), t) == anew.end() && std::any_of (back.begin(), back.end(), [&] (const Touched& x) { return x.start - 0.001 < t.end && x.end + 0.001 > t.start; })) anew.push_back (t);
        for (size_t done = 0; done < anew.size();)
        {
            juce::String why;
            const auto next = juce::jmin (anew.size(), done + 32);
            const std::vector<Touched> some (anew.begin() + (std::ptrdiff_t) done, anew.begin() + (std::ptrdiff_t) next);
            const auto progress = 0.5 + 0.5 * (double) done / (double) anew.size();
            const auto sound = render (source, a, notes, [&go, progress] { return ! go || go (progress); }, &why, &some, engine);
            if (sound == nullptr) { part.deleteFile(); return why.isNotEmpty() ? why : juce::String ("cancelled"); }
            for (auto& r : sound->where())
                for (auto at = r.getStart(); at < r.getEnd(); at += b.getNumSamples())
                {
                    const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), r.getEnd() - at);
                    if (! sound->read (at, n, b) || ! file->write (at, b, 0, n)) { part.deleteFile(); return cannot(); }
                }
            done = next;
        }
        to.deleteFile();
        return part.moveFileTo (to) ? juce::String() : cannot();
    }

    /** The same for the voices of a chord: the recording, and what each edited voice is to be less what it was. `changes`: those that were made
        before, and are made now. */
    inline juce::String makeVoicesFile (const juce::File& from, const Voices& v, const std::vector<Note>& notes, const MadeFile* last, const juce::File& to, juce::AudioFormatManager& fm,
                                        const std::function<bool (double)>& go, MadeFile& made, Changes& changes, Engine engine = Engine::stretcher)
    {
        made = { to, from, {} };
        const auto cannot = [&to] { return to.getFileName() + " could not be written: is the disk full?"; };
        const auto source = audioOf (from, fm);
        if (source == nullptr) return from.getFileName() + " could not be read.";
        const int channels = source->getNumChannels();
        const auto length = source->getNumSamples();
        std::mutex disk;
        const auto read = [&] (juce::int64 start, int n, juce::AudioBuffer<float>& b)
        {
            const std::lock_guard<std::mutex> l (disk);
            return readAround (*source, start, n, b);
        };

        // each edited voice: made before, or made now, several at a time
        // (what was found and is not on the list is not a note: its harmonics are given back to those it was heard in)
        std::set<int> gone;
        for (int i = 0; i < (int) v.found.notes.size(); ++i) gone.insert (i);
        for (auto& n : notes) gone.erase (n.voice - 1);
        struct Want { int voice; std::vector<Note> parts; juce::uint64 mark; std::shared_ptr<const Stretch> change; };
        std::vector<Want> all;
        for (auto& [voice, parts] : editedVoices (notes))
        {
            juce::MemoryOutputStream s;
            s << from.getFullPathName() << "|" << juce::String (from.getSize()) << "|" << juce::String (from.getLastModificationTime().toMilliseconds()) << "|" << voicesVersion << "|" << renderVersion << "|" << (int) engine << "|" << voice;
            for (auto& n : parts) { const auto t = toState (n); for (int i = 0; i < t.getNumProperties(); ++i) if (const auto name = t.getPropertyName (i).toString(); name != "n") s << "|" << name << t[t.getPropertyName (i)].toString(); }
            if (const auto own = (size_t) voice; own < v.found.notes.size())
                for (int i : gone) if (auto &a = v.found.notes[(size_t) i], &b = v.found.notes[own]; a.firstFrame <= b.lastFrame() && a.lastFrame() >= b.firstFrame) s << "|not " << i;
            const auto mark = (juce::uint64) s.toString().hashCode64();
            all.push_back ({ voice, parts, mark, changes.get (mark) });
        }
        std::vector<size_t> make;
        for (size_t i = 0; i < all.size(); ++i) if (all[i].change == nullptr) make.push_back (i);
        std::atomic<size_t> next { 0 }, done { 0 };
        std::atomic<bool> stopped { false };
        juce::String why;
        const auto keepOn = [&] { return ! stopped.load(); };
        const auto work = [&]
        {
            for (size_t k = next++; k < make.size() && ! stopped; k = next++)
            {
                auto& w = all[make[k]];
                auto c = std::make_shared<Stretch>();
                juce::String wrong;
                if (! changeOf (read, channels, length, v, w.voice, w.parts, engine, *c, keepOn, &wrong, gone)) { const std::lock_guard<std::mutex> l (disk); if (! stopped.exchange (true)) why = wrong.isNotEmpty() ? wrong : from.getFileName() + " could not be read."; return; }
                w.change = c;
                changes.put (w.mark, c);
                ++done;
            }
        };
        {
            std::vector<std::thread> crew;
            const int many = juce::jmin ((int) make.size(), juce::jlimit (1, 6, juce::SystemStats::getNumPhysicalCpus() - 1));
            for (int i = 0; i < many; ++i) crew.emplace_back (work);
            bool asked = false;
            while (done < make.size() && ! stopped) { if (go && ! go (0.8 * (double) done.load() / (double) make.size())) { asked = true; stopped = true; } else std::this_thread::sleep_for (std::chrono::milliseconds (4)); }
            for (auto& t : crew) t.join();
            if (asked) return "cancelled";
            if (stopped) return why;
        }

        const double rate = source->getRate();
        for (auto& w : all) if (w.change->audio.getNumSamples() > 0) made.touched.push_back ({ (double) w.change->at / rate, (double) w.change->end() / rate, w.mark });
        // where it is other than in the file of the state before: what went, and what is new
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        to.getParentDirectory().createDirectory();
        part.deleteFile();
        std::vector<Touched> other = made.touched;
        if (last != nullptr && last->from == from && last->file.existsAsFile() && last->file.copyFileTo (part))
        {
            const auto in = [] (const std::vector<Touched>& x, const Touched& t) { return std::find (x.begin(), x.end(), t) != x.end(); };
            other.erase (std::remove_if (other.begin(), other.end(), [&] (const Touched& t) { return in (last->touched, t); }), other.end());
            for (auto& t : last->touched) if (! in (made.touched, t)) other.push_back (t);
        }
        else if (const auto wrong = spectral::render (from, {}, 1, part, fm, [&go] (double p) { return ! go || go (0.8 + 0.1 * p); }); wrong.isNotEmpty()) { part.deleteFile(); return wrong; }
        const auto file = DiskAudio::onFile (part, true);
        if (file == nullptr || file->getNumSamples() != length) { part.deleteFile(); return from.getFileName() + " could not be read."; }
        std::sort (other.begin(), other.end(), [] (const Touched& x, const Touched& y) { return x.start < y.start; });
        std::vector<juce::Range<juce::int64>> where;
        for (auto& t : other)
        {
            const juce::Range<juce::int64> r (juce::jmax ((juce::int64) 0, (juce::int64) std::llround (t.start * rate)), juce::jmin (length, (juce::int64) std::llround (t.end * rate)));
            if (! where.empty() && r.getStart() <= where.back().getEnd()) where.back() = where.back().getUnionWith (r); else where.push_back (r);
        }
        juce::AudioBuffer<float> b (channels, 1 << 15);
        for (auto& r : where)
            for (auto at = r.getStart(); at < r.getEnd(); at += b.getNumSamples())
            {
                const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), r.getEnd() - at);
                bool ok = read (at, n, b);
                for (auto& w : all)
                    if (const auto p = juce::jmax (at, w.change->at), q = juce::jmin (at + n, w.change->end()); q > p)
                        for (int c = 0; c < channels; ++c) b.addFrom (c, (int) (p - at), w.change->audio, c, (int) (p - w.change->at), (int) (q - p));
                ok = ok && file->write (at, b, 0, n);
                if (! ok) { part.deleteFile(); return cannot(); }
            }
        to.deleteFile();
        return part.moveFileTo (to) ? juce::String() : cannot();
    }

    /** A list's notes, as they are of what is found now: those of every voice may have been written down from another finding (`voicesIn`), whose
        numbers are not these. `lost`: how many edited voices are not found any more. */
    inline std::vector<Note> notesFor (const juce::ValueTree& list, const Found* what, int* lost = nullptr)
    {
        if (lost != nullptr) *lost = 0;
        auto notes = notesIn (list);
        return what != nullptr && what->chords != nullptr && ofOtherVoices (list) ? carried (notes, *what->chords, lost) : notes;
    }

    /** The file for a list of notes, whatever they are of. */
    inline juce::String makeFileFor (const juce::File& from, const Found& what, const juce::ValueTree& list, const MadeFile* last, const juce::File& to, juce::AudioFormatManager& fm,
                                     const std::function<bool (double)>& go, MadeFile& made, Changes& changes)
    {
        if (kindIn (list) == Kind::every && what.chords != nullptr) return makeVoicesFile (from, *what.chords, notesFor (list, &what), last, to, fm, go, made, changes, engineIn (list));
        return makeFile (from, what.all.analysis, notesIn (list), last, to, fm, go, made, engineIn (list));
    }
}
