#include "SpectralEdit.h"
#include "../notes/NoteRender.h"
#include "../stems/LayerModel.h"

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
    Keeper::Keeper (te::Edit& e) : edit (e), root (e.state), found (std::make_unique<notes::Finder> (e.engine.getAudioFileFormatManager().readFormatManager))
    {
        root.addListener (this);
        // a session closed while a file was being made, or whose files were thrown away: they are made again
        for (auto* t : te::getAudioTracks (edit))
            for (auto* c : t->getClips())
                if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && hasLists (*a)) { changed.insert (a->itemID.toString()); startTimer (50); }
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
        const bool ofNotes = t.hasType (notesType) || t.getParent().hasType (notesType);
        auto list = t;
        for (int up = 0; up < 4 && list.isValid() && ! isOfClip (list); ++up) list = list.getParent();      // (a note of a layer lies four below its clip)
        if (list.isValid() && isOfClip (list)) t = list.getParent();
        else if (! t.getChildWithName (layersType).isValid() && ! t.getChildWithName (treeType).isValid() && ! t.getChildWithName (notesType).isValid()) return;
        if (! t.isValid()) return;
        changed.insert (te::EditItemID::fromID (t).toString());
        startTimer (ofNotes ? 15 : 60);                              // (a drag of a level is many changes: the file is made when it rests; a note changes when it is let go of)
    }

    void Keeper::note (juce::ValueTree parent, juce::ValueTree removed)
    {
        if (! isList (removed) || ! te::Clip::isClipState (parent)) { note (parent); return; }
        // a list itself went (Undo of the first region, or of the first edit of a note): the clip plays what the other asks for, or its recording
        if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForState (edit, parent)))
        {
            const auto f = te::SourceFileReference::findFileFromString (edit, removed[originalProp].toString()), made = te::SourceFileReference::findFileFromString (edit, removed[offsetProp].toString());
            // (given another file since, it plays on: the list was of the past)
            const bool other = hasLists (*c);
            if (f == juce::File() || (beforeWarp (*c) != made && ! (other && isCurrent (*c)))) return;
            auto j = jobFor (*c, f);
            if (isWarped (*c)) j.warp = tempo::planWarp (*c, {}, j.last());
            if (isThere (j)) play (*c, j);
            else if (hasLists (*c)) { changed.insert (c->itemID.toString()); startTimer (60); }
            else { undone[c->itemID.toString()] = f; startTimer (60); }
        }
    }

    /** A mark of what the notes ask for: of those that are edited, where they are and how. */
    static juce::String markOfNotes (const juce::File& from, const juce::ValueTree& list)
    {
        juce::MemoryOutputStream s;
        s << from.getFullPathName() << "|" << juce::String (from.getSize()) << "|" << notes::markOf (list);
        return juce::SHA256 (s.getData(), s.getDataSize()).toHexString().substring (0, 16);
    }

    /** What the clip asks for, made of its recording: the regions first, then the notes. */
    Keeper::Job Keeper::jobFor (te::AudioClipBase& c, const juce::File& original)
    {
        Job j;
        j.clip = c.itemID; j.original = original;
        const auto called = original.getFileNameWithoutExtension().substring (0, 60) + " ";
        if (const auto list = layers::listOf (c); list.isValid())
            if (const auto l = layers::layersIn (edit, list); l.changed())
            {
                const auto own = std::make_shared<layers::Layers> (l);
                j.layers = own;
                for (auto& x : own->all)
                    if (x.notes.isValid())
                    {
                        x.sung = own->heard (x) ? folderFor (edit).getChildFile (called + x.name + " notes " + markOfNotes (x.file, x.notes) + ".wav") : juce::File();
                        x.notes = x.notes.createCopy();
                    }
                j.mixed = folderFor (edit).getChildFile (called + "layers " + layers::markOf (original, l) + ".wav");
            }
        if (const auto list = listOf (c); list.isValid())
        {
            j.window = juce::jlimit (0, 2, (int) list.getProperty (windowProp, 1));
            for (auto& r : regions (c)) if (r.on) j.list.push_back (r);
        }
        j.to = j.list.empty() ? j.base() : folderFor (edit).getChildFile (called + markOf (j.base(), j.list, j.window) + ".wav");
        if (const auto list = notes::listOf (c); list.isValid() && notes::anyEdited (notes::notesIn (list)))
        {
            j.notes = list.createCopy();
            j.sung = folderFor (edit).getChildFile (called + "notes " + markOfNotes (j.to, list) + ".wav");
        }
        return j;
    }

    /** Everything this job makes is there already. */
    bool Keeper::isThere (const Job& j) { return j.last().existsAsFile() && (j.warp.identity || j.warp.dest.existsAsFile()); }

    /** What the clip asks for now: its regions, and its warp. */
    juce::String Keeper::markOfNow (te::AudioClipBase& c, const juce::File& original)
    {
        std::vector<Region> now;
        for (auto& r : regions (c)) if (r.on) now.push_back (r);
        const auto sung = notes::listOf (c);
        const auto parts = layers::listOf (c);
        const auto mixed = parts.isValid() ? layers::layersIn (c.edit, parts) : layers::Layers();
        return (mixed.changed() ? layers::markOf (original, mixed) : juce::String()) + markOf (original, now, juce::jlimit (0, 2, (int) listOf (c).getProperty (windowProp, 1))) + (sung.isValid() && notes::anyEdited (notes::notesIn (sung)) ? markOfNotes (original, sung) : juce::String())
             + (isWarped (c) ? tempo::textOf (tempo::markers (c)) : juce::String());
    }

    void Keeper::want (te::AudioClipBase& c, Job j)
    {
        waiting.erase (std::remove_if (waiting.begin(), waiting.end(), [&] (auto& w) { return w.clip == j.clip; }), waiting.end());
        if (isWarped (c)) j.warp = tempo::planWarp (c, {}, j.last());
        if (working && making == c.itemID) over = true;             // (what is being made for it now was asked for before)
        if (isThere (j)) play (c, j); else waiting.push_back (std::move (j));
    }

    void Keeper::timerCallback()
    {
        stopTimer();
        for (auto& [id, original] : std::exchange (undone, {}))
            if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, te::EditItemID::fromString (id))); c != nullptr && ! hasLists (*c))
                want (*c, jobFor (*c, original));
        for (auto& id : std::exchange (changed, {}))
        {
            auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, te::EditItemID::fromString (id)));
            if (c == nullptr) continue;
            if (! hasLists (*c)) continue;
            // (given another file since, by a process say: the lists are part of the past, and say nothing about that file)
            if (! isCurrent (*c)) continue;
            auto j = jobFor (*c, originalOf (*c));
            want (*c, std::move (j));
        }
        next();
    }

    void Keeper::next()
    {
        if (working || waiting.empty()) return;
        if (worker.joinable()) worker.join();
        working = true; done = 0.0; over = false;
        auto job = std::make_shared<Job> (std::move (waiting.front()));
        waiting.pop_front();
        making = job->clip;
        auto& fm = edit.engine.getAudioFileFormatManager().readFormatManager;
        std::weak_ptr<bool> here (alive);
        // (compared with what the clip asks for when it is made: by then it may be something else)
        juce::String asked;
        if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, job->clip))) asked = markOfNow (*c, job->original);
        auto before = sungBefore[job->clip.toString()];
        auto made = std::make_shared<notes::MadeFile>();
        // and each layer whose notes are edited: from what it was made to before, what it is made to now
        struct Sung { std::shared_ptr<notes::MadeFile> before, made; };
        auto ofLayers = std::make_shared<std::vector<Sung>>();
        if (job->layers != nullptr) for (size_t i = 0; i < job->layers->all.size(); ++i) ofLayers->push_back ({ sungBefore[job->clip.toString() + " " + juce::String ((int) i)], std::make_shared<notes::MadeFile>() });
        worker = std::thread ([this, here, job, asked, before, made, ofLayers, &fm]
        {
            // up to four steps: the layers, the regions, the notes, the warp. What has no edit is not made, and nothing is made for what is there
            const bool step[] = { ! job->to.existsAsFile() && ! job->list.empty(), job->notes.isValid() && ! job->sung.existsAsFile(), ! job->warp.identity };
            const bool first = job->layers != nullptr && ! job->mixed.existsAsFile();
            std::vector<size_t> singing;
            if (first) for (size_t i = 0; i < job->layers->all.size(); ++i) if (auto& f = job->layers->all[i].sung; f != juce::File() && ! f.existsAsFile()) singing.push_back (i);
            const int steps = juce::jmax (1, (int) singing.size() + (int) first + (int) step[0] + (int) step[1] + (int) step[2]);
            int past = 0;
            const auto go = [this, steps, &past] (double p) { done = (past + p) / steps; return ! stop.load() && ! over.load(); };
            juce::String wrong;
            const auto sing = [&] (const juce::File& from, const juce::ValueTree& list, const notes::MadeFile* last, const juce::File& to, notes::MadeFile& what)
            {
                const auto heard = found->find (from, [&go] { return go (0.0); });
                if (heard == nullptr) return stop.load() || over.load() ? juce::String ("cancelled") : from.getFileName() + " could not be read.";
                return notes::makeFile (from, heard->all.analysis, notes::notesIn (list), last, to, fm, go, what, notes::engineIn (list));
            };
            for (auto i : singing) if (wrong.isEmpty()) { auto& x = job->layers->all[i]; wrong = sing (x.file, x.notes, (*ofLayers)[i].before.get(), x.sung, *(*ofLayers)[i].made); ++past; }
            if (wrong.isEmpty() && first) { wrong = layers::render (job->original, *job->layers, job->mixed, fm, go); ++past; }
            if (wrong.isEmpty() && step[0]) { wrong = render (job->base(), job->list, job->window, job->to, fm, go); ++past; }
            if (wrong.isEmpty() && step[1]) { wrong = sing (job->to, job->notes, before.get(), job->sung, *made); ++past; }
            if (wrong.isEmpty() && step[2])
            {
                const auto r = tempo::renderWarpFile (job->warp, fm, go);
                if (! r) wrong = r.cancelled || stop.load() || over.load() ? juce::String ("cancelled") : r.why.isNotEmpty() ? r.why : juce::String ("The warp could not be made again");
            }
            juce::MessageManager::callAsync ([this, here, job, asked, wrong, made, ofLayers, first]
            {
                if (const auto a = here.lock(); a == nullptr || ! *a) return;
                working = false;
                if (first && wrong.isEmpty()) sungFiles.push_back (job->mixed);
                for (size_t i = 0; i < ofLayers->size(); ++i)
                    if (auto& m = (*ofLayers)[i].made; m->file.existsAsFile()) { sungBefore[job->clip.toString() + " " + juce::String ((int) i)] = m; sungFiles.push_back (m->file); }
                if (made->file.existsAsFile() && wrong.isEmpty()) { sungBefore[job->clip.toString()] = made; sungFiles.push_back (made->file); }
                if (wrong.isNotEmpty() && wrong != "cancelled" && onTrouble) onTrouble (wrong);
                // (only if it is still what the clip asks for: a newer one is waiting otherwise)
                if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, job->clip)); c != nullptr && wrong.isEmpty())
                {
                    if (markOfNow (*c, job->original) == asked) play (*c, *job);
                    else if (hasLists (*c)) { changed.insert (c->itemID.toString()); startTimer (60); }        // warped in the meantime
                }
                tidy();
                next();
            });
        });
    }

    void Keeper::play (te::AudioClipBase& c, const Job& j)
    {
        const auto pathOf = [this] (const juce::File& f) { return te::SourceFileReference::findPathFromFile (edit, f, true); };
        const auto f = j.warp.identity ? j.last() : j.warp.dest;
        // (not a step of Undo: it follows the list, which is)
        root.removeListener (this);
        if (auto list = layers::listOf (c); list.isValid()) list.setProperty (offsetProp, pathOf (j.base()), nullptr);
        if (auto list = listOf (c); list.isValid()) list.setProperty (offsetProp, pathOf (j.to), nullptr);
        if (auto list = notes::listOf (c); list.isValid()) list.setProperty (offsetProp, pathOf (j.last()), nullptr);
        if (! j.warp.identity) c.state.setProperty (tempo::warpSourceProp, j.last().getFullPathName(), nullptr);
        else if (! isWarped (c) && c.state.hasProperty (tempo::warpSourceProp)) c.state.removeProperty (tempo::warpSourceProp, nullptr);      // (its warp is gone: what it plays is what was under it)
        if (c.getOriginalFile() != f) c.state.setProperty (te::IDs::source, pathOf (f), nullptr);
        root.addListener (this);
        if (onChanged) onChanged (c);
    }

    /** Every edit of a note leaves a file behind. On a disk that shares what files have in common they take next to nothing; on another
        each is as large as the recording. So the last three are kept, more while they are under 2 GB together, and any that a clip plays:
        an older state that is gone back to is made again. */
    void Keeper::tidy()
    {
        juce::int64 sum = 0;
        int kept = 0;
        std::set<juce::String> inUse;
        for (auto* t : te::getAudioTracks (edit))
        {
            const auto uses = [&] (te::Clip* c)
            {
                if (auto* a = dynamic_cast<te::AudioClipBase*> (c)) { inUse.insert (a->getOriginalFile().getFullPathName()); inUse.insert (beforeWarp (*a).getFullPathName()); 
                    for (auto& type : { layersType, treeType, notesType }) if (const auto l = a->state.getChildWithName (type); l.isValid()) inUse.insert (te::SourceFileReference::findFileFromString (edit, l[offsetProp].toString()).getFullPathName()); }
            };
            for (auto* c : t->getClips()) uses (c);
            for (auto* s : t->getClipSlotList().getClipSlots()) uses (s->getClip());
        }
        for (int i = (int) sungFiles.size(); --i >= 0;)
        {
            const auto f = sungFiles[(size_t) i];
            sum += f.getSize();
            if (++kept <= 3 || sum < (juce::int64) 2 << 30 || inUse.count (f.getFullPathName()) > 0) continue;
            f.deleteFile();
            sungFiles.erase (sungFiles.begin() + i);
        }
    }

    bool Keeper::finish (int timeoutMs)
    {
        const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
        while (isWorking() && juce::Time::getMillisecondCounter() < until) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        return ! isWorking();
    }
}
