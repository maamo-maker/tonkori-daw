#pragma once

#include "stems/LayerModel.h"
#include "stems/SeparateStems.h"
#include "notes/AnalysisFile.h"
#include "notes/NoteRender.h"

/*  Finding a clip's layers: the separation of Separate Stems, in the background, kept beside the session.

    What is found is named after the sound of the recording and how it was taken apart, in a "Layers" folder beside the session. Another
    clip of the same recording, and the same clip the next day, finds it there: nothing is separated twice. While it is looked for you go
    on working: only when it is there does the clip get its layers, and until then it plays as it did. */
namespace tonkori::layers
{
    constexpr double wholeUpTo = 600.0;                              // s: a recording of up to ten minutes is taken apart as a whole, of a longer one the clip's part

    inline juce::File folderFor (te::Edit& e)
    {
        const auto f = e.editFileRetriever ? e.editFileRetriever() : juce::File();
        return (f != juce::File() ? f.getParentDirectory() : juce::File::getSpecialLocation (juce::File::tempDirectory)).getChildFile ("Layers");
    }

    /** What is to be taken apart, and how. */
    struct Ask
    {
        juce::File recording, folder;                                // folder: of the session's layers
        double start = 0, length = 0;                                // of the recording (s)
        stems::SeparateOptions options;
        juce::File models;
    };

    /** Of a clip: its recording, or its part of a long one with ten seconds to both sides. */
    inline bool askFor (te::AudioClipBase& c, const stems::SeparateOptions& o, Ask& a)
    {
        a.recording = spectral::originalOf (c);
        a.folder = folderFor (c.edit);
        a.options = o;
        a.options.residual = true;                                   // (what no layer took: they always add up)
        a.options.toMidi = false;
        a.models = stems::modelFolder();
        std::unique_ptr<juce::AudioFormatReader> r (c.edit.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (a.recording));
        if (r == nullptr || r->lengthInSamples <= 0 || r->sampleRate <= 0) return false;
        const double all = (double) r->lengthInSamples / r->sampleRate;
        a.start = 0; a.length = all;
        if (all <= wholeUpTo) return true;
        const spectral::TimeMap m (c);
        const auto pos = c.getPosition();
        const double x = m.toRecording (pos.getStart().inSeconds()), y = m.toRecording (pos.getEnd().inSeconds());
        a.start = juce::jlimit (0.0, all, std::floor (juce::jmin (x, y) - 10.0));
        a.length = juce::jmin (all, std::ceil (juce::jmax (x, y) + 10.0)) - a.start;
        return a.length > 0;
    }

    /** The stretch of the recording, as the separator reads it. */
    inline bool streamOf (const Ask& a, juce::AudioFormatManager& fm, a2m::ClipStream& out)
    {
        if (! a2m::ClipStream::ofFile (fm, a.recording, out)) return false;
        const auto first = (juce::int64) std::llround (a.start * out.sampleRate), many = juce::jmin (out.length - first, (juce::int64) std::llround (a.length * out.sampleRate));
        if (first == 0 && many == out.length) return true;
        if (many <= 0) return false;
        out.length = many;
        out.open = [open = out.open, first]() -> a2m::ClipStream::Read
        {
            auto read = open();
            if (! read) return {};
            return [read, first] (juce::int64 at, int n, float* const* to) { return read (first + at, n, to); };
        };
        return true;
    }

    /** The name of what comes out: the same sound taken apart the same way has the same one. Empty if stopped, or if it cannot be read. */
    inline juce::String nameFor (const Ask& a, juce::AudioFormatManager& fm, const notes::KeepGoing& go = {})
    {
        const auto audio = notes::audioOf (a.recording, fm);
        juce::String mark;
        if (audio == nullptr || ! notes::AnalysisStore::markOf (notes::monoOf (audio), audio->getRate(), mark, go)) return {};
        juce::String s = mark.upToFirstOccurrenceOf ("-", false, false);
        s << (a.options.quality == stems::Quality::best ? " best" : " fast") << " " << juce::roundToInt (a.options.purity * 100.0);
        if (a.start > 0 || a.length > wholeUpTo) s << " " << juce::roundToInt (a.start) << "-" << juce::roundToInt (a.start + a.length);
        return s;
    }

    inline juce::String fileNameOf (const juce::String& stem) { return stem == "Residual" ? juce::String ("Rest") : stem.substring (0, 1).toUpperCase() + stem.substring (1); }

    /** The layers under that name, when they are all there. */
    inline bool kept (const Ask& a, const juce::String& name, Layers& l)
    {
        const auto dir = a.folder.getChildFile (name);
        l = {};
        l.start = a.start; l.mark = name;
        auto names = stems::stemNames (a.options.quality);
        names.add ("Residual");
        for (auto& n : names)
        {
            const auto f = dir.getChildFile (fileNameOf (n) + ".wav");
            if (! f.existsAsFile()) return false;
            Layer x; x.name = fileNameOf (n); x.file = f;
            l.all.push_back (x);
        }
        return true;
    }

    struct Outcome { Layers layers; juce::String error; bool cancelled = false, wasKept = false; double modelSeconds = 0, modelAudio = 0; int workers = 1; };

    /** The work (a thread of its own). `progress` returns false to stop it. */
    inline Outcome find (const Ask& a, juce::AudioFormatManager& fm, const std::function<bool (double, const juce::String&)>& progress, const stems::ModelMaker& model = {})
    {
        Outcome o;
        const auto fail = [&o] (const juce::String& why) { o.error = why; return o; };
        const auto name = nameFor (a, fm, [&] { return ! progress || progress (0.0, "Reading the recording"); });
        if (name.isEmpty()) { if (progress && ! progress (0.0, {})) { o.cancelled = true; return o; } return fail (a.recording.getFileName() + " could not be read."); }
        if (kept (a, name, o.layers)) { o.wasKept = true; return o; }
        if (! a.folder.createDirectory()) return fail (a.folder.getFullPathName() + " could not be made.");
        a2m::ClipStream s;
        if (! streamOf (a, fm, s)) return fail (a.recording.getFileName() + " could not be read.");
        auto made = stems::separateClip (s, a.options, a.models, a.folder, progress, model);
        o.modelSeconds = made.modelSeconds; o.modelAudio = made.modelAudio; o.workers = made.workers;
        if (made.cancelled) { o.cancelled = true; return o; }
        if (made.error.isNotEmpty()) return fail (made.error);
        // all of them are there, or none
        const auto dir = a.folder.getChildFile (name), part = a.folder.getChildFile (name + ".part");
        part.deleteRecursively();
        if (! part.createDirectory()) return fail (part.getFullPathName() + " could not be made.");
        for (size_t i = 0; i < made.files.size(); ++i)
            if (! made.files[i].moveFileTo (part.getChildFile (fileNameOf (made.names[(int) i]) + ".wav"))) { part.deleteRecursively(); return fail ("The layers could not be kept in " + a.folder.getFullPathName() + "."); }
        dir.deleteRecursively();
        if (! part.moveFileTo (dir) || ! kept (a, name, o.layers)) { part.deleteRecursively(); return fail ("The layers could not be kept in " + a.folder.getFullPathName() + "."); }
        return o;
    }

    /** Looks for the layers of clips one after the other, while the session is worked in. The message thread's. */
    class Finder
    {
    public:
        explicit Finder (te::Edit& e) : edit (e) {}
        ~Finder() { *alive = false; stop = true; if (worker.joinable()) worker.join(); }

        std::function<void (te::AudioClipBase&, const Outcome&)> onFound;                                    // the clip has its layers now: a step of Undo
        std::function<void (const juce::String&)> onTrouble;
        stems::ModelMaker model;                                                                                 // (the self-tests' own)

        void look (te::AudioClipBase& c, const stems::SeparateOptions& o)
        {
            Ask a;
            if (! askFor (c, o, a)) { if (onTrouble) onTrouble ("Find Layers: " + c.getName() + " could not be read"); return; }
            for (auto& w : waiting) if (w.first == c.itemID) return;
            if (busy && now == c.itemID) return;
            waiting.push_back ({ c.itemID, a });
            next();
        }

        bool isWorking() const { return busy || ! waiting.empty(); }
        bool isLooking (te::EditItemID id) const { return (busy && now == id) || std::any_of (waiting.begin(), waiting.end(), [id] (auto& w) { return w.first == id; }); }
        /** How far it is with that clip: 0 when it waits. */
        double progress (te::EditItemID id) const { return busy && now == id ? done.load() : 0.0; }
        double progress() const { return done.load(); }
        juce::String doing() const { const juce::ScopedLock l (lock); return what; }
        void cancel() { waiting.clear(); stop = true; }
        /** Stops looking for one clip's layers; the others that wait are looked for. */
        void cancel (te::EditItemID id)
        {
            waiting.erase (std::remove_if (waiting.begin(), waiting.end(), [id] (auto& w) { return w.first == id; }), waiting.end());
            if (busy && now == id) stop = true;
        }

        bool finish (int timeoutMs)
        {
            const auto until = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;
            while (isWorking() && juce::Time::getMillisecondCounter() < until) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
            return ! isWorking();
        }

    private:
        void next()
        {
            if (busy || waiting.empty()) return;
            if (worker.joinable()) worker.join();
            const auto [id, ask] = waiting.front();
            waiting.pop_front();
            busy = true; now = id; done = 0.0; stop = false;
            std::weak_ptr<bool> here (alive);
            auto* fm = &edit.engine.getAudioFileFormatManager().readFormatManager;
            worker = std::thread ([this, here, id = id, ask = ask, fm, maker = model]
            {
                const auto r = std::make_shared<Outcome> (find (ask, *fm, [this] (double p, const juce::String& s) { done = p; if (s.isNotEmpty()) { const juce::ScopedLock l (lock); what = s; } return ! stop.load(); }, maker));
                juce::MessageManager::callAsync ([this, here, r, id, ask]
                {
                    if (const auto a = here.lock(); a == nullptr || ! *a) return;
                    busy = false;
                    if (! r->cancelled && r->error.isNotEmpty() && onTrouble) onTrouble ("Find Layers: " + r->error);
                    // (the clip may be gone, or play another recording by now)
                    if (auto* c = dynamic_cast<te::AudioClipBase*> (te::findClipForID (edit, id)); c != nullptr && ! r->cancelled && r->error.isEmpty() && spectral::originalOf (*c) == ask.recording)
                    {
                        auto& um = edit.getUndoManager();
                        um.beginNewTransaction ("Find Layers");
                        give (*c, r->layers, &um);
                        um.beginNewTransaction();
                        if (onFound) onFound (*c, *r);
                    }
                    next();
                });
            });
        }

        te::Edit& edit;
        std::deque<std::pair<te::EditItemID, Ask>> waiting;
        te::EditItemID now;
        bool busy = false;
        std::atomic<bool> stop { false };
        std::atomic<double> done { 0.0 };
        juce::CriticalSection lock;
        juce::String what;
        std::thread worker;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    };
}
