#include "SpectralEdit.h"

namespace tonkori::spectral
{
    juce::String render (const juce::File& original, const std::vector<Region>& list, int choice, const juce::File& to, juce::AudioFormatManager& fm, const std::function<bool (double)>& go)
    {
        std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (original));
        if (in == nullptr || in->lengthInSamples <= 0) return original.getFileName() + " could not be read.";
        const int channels = (int) in->numChannels;
        const auto length = in->lengthInSamples;
        constexpr int block = 1 << 16;
        // (the regions look back and ahead of where the writing is: pieces of the recording, the last few kept)
        struct Piece { juce::int64 at = -1; juce::AudioBuffer<float> data; };
        std::array<Piece, 6> kept;
        size_t oldest = 0;
        auto piece = [&] (juce::int64 index) -> const juce::AudioBuffer<float>&
        {
            for (auto& p : kept) if (p.at == index) return p.data;
            auto& p = kept[oldest];
            oldest = (oldest + 1) % kept.size();
            p.data.setSize (channels, block, false, false, true);
            p.data.clear();
            in->read (&p.data, 0, block, index * block, true, true);
            p.at = index;
            return p.data;
        };
        auto reading = [&] (int ch, juce::int64 start, int n, double* into)
        {
            for (int i = 0; i < n;)
            {
                const auto at = start + i;
                if (at < 0 || at >= length) { into[i++] = 0.0; continue; }
                const auto& p = piece (at / block);
                const int from = (int) (at % block), k = (int) std::min ({ (juce::int64) (block - from), (juce::int64) (n - i), length - at });
                const float* s = p.getReadPointer (ch, from);
                for (int j = 0; j < k; ++j) into[i + j] = (double) s[j];
                i += k;
            }
        };
        Difference d (in->sampleRate, channels, length, list, windowFor (in->sampleRate, choice), reading);
        to.getParentDirectory().createDirectory();
        const auto part = to.getSiblingFile (to.getFileName() + ".part");
        part.deleteFile();
        {
            std::unique_ptr<juce::OutputStream> os = part.createOutputStream();
            if (os == nullptr) return to.getParentDirectory().getFullPathName() + " could not be written to.";
            juce::WavAudioFormat wav;
            // (its time of day goes with it, so a picture's or a field recorder's timecode is not lost)
            std::unordered_map<juce::String, juce::String> about;
            for (auto& k : in->metadataValues.getAllKeys()) if (k.startsWith ("bwav")) about[k] = in->metadataValues[k];
            auto out = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (in->sampleRate).withNumChannels (channels).withBitsPerSample (32)
                                                     .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint).withMetadataValues (about));
            if (out == nullptr) return to.getFileName() + " could not be written.";
            juce::AudioBuffer<float> b (channels, block);
            std::vector<double> x ((size_t) block);
            for (juce::int64 at = 0; at < length; at += block)
            {
                const int n = (int) std::min ((juce::int64) block, length - at);
                b.setSize (channels, n, false, false, true);
                b.clear();
                in->read (&b, 0, n, at, true, true);
                for (auto& w : d.where())
                {
                    const auto r = w.getIntersectionWith ({ at, at + n });
                    if (r.isEmpty()) continue;
                    for (int ch = 0; ch < channels; ++ch)
                    {
                        float* s = b.getWritePointer (ch, (int) (r.getStart() - at));
                        const int k = (int) r.getLength();
                        for (int i = 0; i < k; ++i) x[(size_t) i] = 0.0;
                        d.addTo (ch, r.getStart(), x.data(), k);
                        for (int i = 0; i < k; ++i) if (x[(size_t) i] != 0.0) s[i] = (float) ((double) s[i] + x[(size_t) i]);
                    }
                }
                if (! out->writeFromAudioSampleBuffer (b, 0, n)) { out = nullptr; part.deleteFile(); return to.getFileName() + " could not be written: is the disk full?"; }
                if (go && ! go ((double) (at + n) / (double) length)) { out = nullptr; part.deleteFile(); return "cancelled"; }
            }
        }
        to.deleteFile();
        return part.moveFileTo (to) ? juce::String() : to.getFileName() + " could not be written.";
    }

    //==============================================================================
    Keeper::Keeper (te::Edit& e) : edit (e), root (e.state)
    {
        root.addListener (this);
        // a session closed while a file was being made, or whose files were thrown away: they are made again
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && listOf (*a).isValid()) { changed.insert (a->itemID.toString()); startTimer (50); }
    }

    Keeper::~Keeper()
    {
        *alive = false;
        root.removeListener (this);
        stopTimer();
        stop = true;
        if (worker.joinable()) worker.join();
    }

    void Keeper::note (juce::ValueTree t)
    {
        // up to the list, and from there to its clip; anything else in the session is no concern of ours
        if (t.hasType (regionType)) t = t.getParent();
        if (! t.hasType (treeType)) { if (! t.getChildWithName (treeType).isValid()) return; } else t = t.getParent();
        if (! t.isValid()) return;
        changed.insert (te::EditItemID::fromID (t).toString());
        startTimer (60);                                             // (a drag of a level is many changes: the file is made when it rests)
    }

    void Keeper::note (juce::ValueTree parent, juce::ValueTree removed)
    {
        if (! removed.hasType (treeType)) { note (parent); return; }
        // the list itself went (Undo of the first region): the clip plays its recording again
        if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForState (edit, parent)))
            if (const auto f = te::SourceFileReference::findFileFromString (edit, removed[originalProp].toString()), made = te::SourceFileReference::findFileFromString (edit, removed[offsetProp].toString());
                c->getOriginalFile() == made && f != juce::File()) play (*c, f);
    }

    void Keeper::timerCallback()
    {
        stopTimer();
        for (auto& id : std::exchange (changed, {}))
        {
            auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, te::EditItemID::fromString (id)));
            if (c == nullptr) continue;
            const auto list = listOf (*c);
            if (! list.isValid()) continue;
            // (given another file since, by a process say: the list is part of the past, and says nothing about that file)
            const auto original = originalOf (*c), made = te::SourceFileReference::findFileFromString (edit, list[offsetProp].toString()), playing = c->getOriginalFile();
            if (playing != original && playing != made) continue;
            Job j;
            j.clip = c->itemID; j.original = original; j.window = juce::jlimit (0, 2, (int) list.getProperty (windowProp, 1));
            for (auto& r : regions (*c)) if (r.on) j.list.push_back (r);
            waiting.erase (std::remove_if (waiting.begin(), waiting.end(), [&] (auto& w) { return w.clip == j.clip; }), waiting.end());
            if (j.list.empty()) { play (*c, original); continue; }
            j.to = folderFor (edit).getChildFile (original.getFileNameWithoutExtension().substring (0, 60) + " " + markOf (original, j.list, j.window) + ".wav");
            if (j.to.existsAsFile()) { play (*c, j.to); continue; }
            waiting.push_back (std::move (j));
        }
        next();
    }

    void Keeper::next()
    {
        if (working || waiting.empty()) return;
        if (worker.joinable()) worker.join();
        working = true; done = 0.0;
        auto job = std::make_shared<Job> (std::move (waiting.front()));
        waiting.pop_front();
        auto& fm = edit.engine.getAudioFileFormatManager().readFormatManager;
        std::weak_ptr<bool> here (alive);
        worker = std::thread ([this, here, job, &fm]
        {
            const auto wrong = render (job->original, job->list, job->window, job->to, fm, [this] (double p) { done = p; return ! stop.load(); });
            juce::MessageManager::callAsync ([this, here, job, wrong]
            {
                if (const auto a = here.lock(); a == nullptr || ! *a) return;
                working = false;
                if (wrong.isNotEmpty() && wrong != "cancelled" && onTrouble) onTrouble (wrong);
                // (only if it is still what the list says: a newer one is waiting otherwise)
                if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, job->clip)); c != nullptr && wrong.isEmpty() && listOf (*c).isValid())
                {
                    std::vector<Region> now;
                    for (auto& r : regions (*c)) if (r.on) now.push_back (r);
                    if (markOf (job->original, now, juce::jlimit (0, 2, (int) listOf (*c).getProperty (windowProp, 1))) == markOf (job->original, job->list, job->window)) play (*c, job->to);
                }
                next();
            });
        });
    }

    void Keeper::play (te::AudioClipBase& c, const juce::File& f)
    {
        const auto path = te::SourceFileReference::findPathFromFile (edit, f, true);
        // (not a step of Undo: it follows the list, which is)
        root.removeListener (this);
        if (auto list = listOf (c); list.isValid()) list.setProperty (offsetProp, path, nullptr);
        if (c.getOriginalFile() != f) c.state.setProperty (te::IDs::source, path, nullptr);
        root.addListener (this);
        if (onChanged) onChanged (c);
    }

    bool Keeper::finish (int timeoutMs)
    {
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (isWorking() && juce::Time::getMillisecondCounter() < until) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        return ! isWorking();
    }
}
