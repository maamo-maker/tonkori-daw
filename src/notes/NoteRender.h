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
    struct Found { Detected all; std::vector<Note> notes; KeyFound key; juce::String mark; };
    inline std::shared_ptr<const Found> findIn (const juce::File& f, juce::AudioFormatManager& fm, const AnalysisStore& store, const KeepGoing& go = {}, Crew* crew = nullptr, const std::function<void (int)>& heard = {})
    {
        const auto a = audioOf (f, fm);
        if (a == nullptr) return {};
        auto r = std::make_shared<Found>();
        const auto mono = monoOf (a);
        if (! AnalysisStore::markOf (mono, a->getRate(), r->mark, go)) return {};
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

    /** What was found in the recordings of a session, held as long as it is of use: the dock draws from it and the keeper renders with it. Any
        thread. */
    class Finder
    {
    public:
        explicit Finder (juce::AudioFormatManager& f) : fm (f) {}

        /** What is known already, or nothing. */
        std::shared_ptr<const Found> get (const juce::File& f) const
        {
            const std::lock_guard<std::mutex> l (lock);
            for (auto& [name, found] : all) if (name == nameOf (f)) return found;
            return {};
        }

        /** Looks through it when it has to; one recording at a time. Not the message thread. */
        std::shared_ptr<const Found> find (const juce::File& f, const KeepGoing& go = {}, const std::function<void (int)>& heard = {})
        {
            if (auto r = get (f)) return r;
            const std::lock_guard<std::mutex> one (work);
            if (auto r = get (f)) return r;
            Crew crew (juce::jlimit (1, 6, juce::SystemStats::getNumPhysicalCpus() - 1));
            auto r = findIn (f, fm, AnalysisStore::usual(), go, &crew, heard);
            if (r != nullptr)
            {
                const std::lock_guard<std::mutex> l (lock);
                all.push_back ({ nameOf (f), r });
                if (all.size() > 12) all.pop_front();
            }
            return r;
        }

    private:
        static juce::String nameOf (const juce::File& f) { return f.getFullPathName() + "|" + juce::String (f.getSize()) + "|" + juce::String (f.getLastModificationTime().toMilliseconds()); }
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
}
