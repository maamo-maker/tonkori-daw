/*  Tonkori Notes: a note-based pitch and timing editor for audio, as an ARA 2 plug-in (AU, VST3).

    In an ARA host (Tonkori DAW is one) it opens on a clip: every sung or played note appears as a blob on a piano roll; drag it up or down (pitch),
    sideways (timing), by its edge (length); straighten drift and vibrato, shift formants, change its
    level, split and merge, snap to a scale, quantise time. Untouched audio plays back bit for bit.

    Inserted without ARA it works as a live pitch corrector toward a key and scale.

    The DSP lives in NotesCore.h (tested in the Tonkori self-test). */

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "NotesCore.h"
#include "notes/NotesWork.h"
#include "notes/AnalysisFile.h"
#include "notes/PolyEdits.h"
#include "stems/Separator.h"
#include "stems/StemFiles.h"
#include "util/MemoryGuard.h"
#include "ui/Logo.h"
#include "util/NumberText.h"

using namespace juce;
namespace tn = tonkori::notes;
namespace pl = tonkori::notes::poly;

//==============================================================================
namespace theme
{
    const Colour bg { 0xff15181d }, panel { 0xff1d2128 }, grid { 0xff262b33 }, gridStrong { 0xff323843 }, black { 0xff1a1e24 },
                 text { 0xffe6e8eb }, dim { 0xff9aa3ad }, faint { 0xff5f6874 }, note { 0xffd9a441 }, noteEdited { 0xff5fb3d9 },
                 selected { 0xfff2f0e6 }, curve { 0xffffffff }, playhead { 0xffe5484d }, scaleRow { 0xff1f2a24 };
    inline Font font (float h, bool bold = false) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }
}

//==============================================================================
/** Every voice's notes: in the clip's layers (the stems) when they were found, else in the mix as one. Made once, then only read. */
struct Voices
{
    std::vector<pl::Analysis> poly;                  // a layer each
    StringArray names;
    std::vector<std::shared_ptr<tonkori::DiskAudio>> layers;
    bool inLayers = false;
};

/** Analysis of one audio source: done once, on a background thread, when the host lets us read it. What there is of audio (the
    source, its stems) lies in working files, however long the clip is: only the notes are held in memory. */
struct SourceAnalysis
{
    std::atomic<bool> ready { false }, failed { false };
    std::atomic<float> progress { 0.0f };
    tn::Analysis analysis;
    std::vector<tn::Note> detected;
    std::shared_ptr<tonkori::DiskAudio> audio;       // the source, all channels
    String why;                                      // why there is none, when there should be
    double sampleRate = 48000;

    /** Every voice, on request: [1] was asked for in layers, [0] in the mix as one (two clips of one recording may each want
        the other). */
    struct Asked { std::atomic<bool> running { false }; std::atomic<float> progress { 0.0f }; std::shared_ptr<const Voices> voices; };
    std::array<Asked, 2> every;

    std::shared_ptr<const Voices> getVoices (bool inLayers) const { const SpinLock::ScopedLockType sl (lock); return every[inLayers ? 1 : 0].voices; }
    void setVoices (bool inLayers, std::shared_ptr<const Voices> v) { { const SpinLock::ScopedLockType sl (lock); std::swap (every[inLayers ? 1 : 0].voices, v); } }

    /** The source at another rate, made when first asked for. */
    std::shared_ptr<const tonkori::DiskAudio> atRate (double rate, const tn::KeepGoing& goingOn, String& reason)
    {
        const int key = (int) std::lround (rate);
        for (;;)
        {
            {
                const ScopedLock sl (ratesLock);
                auto& r = rates[key];
                if (r.audio != nullptr) return r.audio;
                if (! r.busy) { r.busy = true; break; }
            }
            if (! goingOn()) return {};
            Thread::sleep (5);
        }
        auto made = tn::AtRate::whole (*audio, rate, goingOn, &reason);
        const ScopedLock sl (ratesLock);
        rates[key] = { made, false };
        return made;
    }

private:
    struct Rate { std::shared_ptr<const tonkori::DiskAudio> audio; bool busy = false; };
    mutable SpinLock lock;
    CriticalSection ratesLock;
    std::map<int, Rate> rates;
};

using Worker = tn::Worker;

class NotesModification;

//==============================================================================
/** An audio source with its note analysis, shared by every modification (clip) made from it. */
class NotesAudioSource final : public ARAAudioSource, private ARAAudioSource::Listener
{
public:
    NotesAudioSource (ARADocument* doc, ARA::ARAAudioSourceHostRef hostRef) : ARAAudioSource (doc, hostRef)
    {
        me = this;
        addListener (this);
    }

    ~NotesAudioSource() override
    {
        stopReading();
        removeListener (this);
    }

    /** Any thread. */
    std::shared_ptr<SourceAnalysis> getAnalysis() const { const SpinLock::ScopedLockType sl (analysisLock); return analysis; }
    bool isAnalysed() const { const auto a = getAnalysis(); return a != nullptr && a->ready; }
    /** Whether there is no analysis and none to come. Any thread. */
    bool hasGivenUp() const { return givenUp; }

    /** Starts the analysis if it has not run; needs sample access. Message thread. */
    void startAnalysis()
    {
        if (getAnalysis() != nullptr || ! isSampleAccessEnabled()) return;
        auto a = std::make_shared<SourceAnalysis>();
        givenUp = false;
        setAnalysis (a);
        reading = std::make_unique<ARAAudioSourceReader> (this);
        WeakReference<NotesAudioSource> self (this);
        notifyAnalysisProgressStarted();
        worker->add (this, [a, reader = reading.get(), self]
        {
            const auto n = jmax ((int64) 0, (int64) reader->lengthInSamples);
            const int nch = jmax (1, (int) reader->numChannels);
            a->sampleRate = reader->sampleRate;
            a->audio = tonkori::DiskAudio::create (nch, n, a->sampleRate, &a->why);
            if (a->audio == nullptr) a->failed = true;
            const int chunk = 1 << 16;
            AudioBuffer<float> piece (nch, chunk);
            for (int64 pos = 0; pos < n && ! a->failed; pos += chunk)
            {
                const int count = (int) jmin ((int64) chunk, n - pos);
                if (! Worker::goingOn() || ! reader->read (&piece, 0, count, pos, true, true)) a->failed = true;
                else if (! a->audio->write (pos, piece, 0, count)) { a->failed = true; a->why = "The Mac's own disk is full"; }
                a->progress = 0.3f * (float) ((double) pos / (double) jmax ((int64) 1, n));
            }
            if (! a->failed)
            {
                const tn::MonoSource mono { n, [source = a->audio, nch, all = AudioBuffer<float>(), one = AudioBuffer<float>()] (int64 start, int count, float* to) mutable
                {
                    all.setSize (nch, count, false, false, true);
                    source->read (start, count, all);
                    std::fill (to, to + count, 0.0f);
                    float* p[] = { to };
                    one.setDataToReferTo (p, 1, count);
                    for (int c = 0; c < nch; ++c) one.addFrom (0, 0, all, c, 0, count, 1.0f / (float) nch);
                } };
                // what was found in this very sound before is read, not looked for again
                const auto kept = tn::AnalysisStore::usual();
                tn::Detected found;
                juce::String mark;
                if (! tn::AnalysisStore::markOf (mono, a->sampleRate, mark, Worker::goingOn)) a->failed = true;
                else if (! kept.load (mark, found, a->detected))
                {
                    tonkori::Crew crew (jlimit (1, 6, SystemStats::getNumPhysicalCpus() - 1));
                    const auto frames = jmax ((int64) 1, n / (tn::hop * tn::spread (a->sampleRate)));
                    if (tn::findNotes (mono, a->sampleRate, found, a->detected, Worker::goingOn, &crew, [&] (int done) { a->progress = 0.3f + 0.6f * (float) ((double) done / (double) frames); }))
                        kept.save (mark, found, a->detected);
                    else a->failed = true;
                }
                a->analysis = std::move (found.analysis);
                if (! Worker::goingOn()) a->failed = true;
            }
            a->progress = 1.0f;
            a->ready = ! a->failed;
            MessageManager::callAsync ([self, a] { if (self != nullptr) self->analysisFinished (a); });
        });
    }

    std::function<void()> onAnalysed;   // set by the modifications' owner (document controller)
    String problem;                     // why the source could not be analysed (the disk full), or empty; message thread

    /** Finds every note of every voice (after the first analysis), in layers when `inLayers` (the stems, when the stem models are
        on this Mac; else the mix is the one layer). Any thread. `again`: also when they were found, in the mix for want of the models. */
    void findVoices (bool inLayers, bool again = false)
    {
        namespace st = tonkori::stems;
        auto a = getAnalysis();
        if (a == nullptr || ! a->ready) return;
        auto& asked = a->every[inLayers ? 1 : 0];
        if (const auto v = a->getVoices (inLayers); v != nullptr && ! (again && inLayers && ! v->inLayers && st::modelsPresent (st::Quality::fast))) return;
        if (asked.running.exchange (true)) return;
        asked.progress = 0.0f;
        worker->add (this, [a, inLayers, &asked, self = me]
        {
            // a source closed (or the plug-in unloaded) while this runs stops it at once: the pool's threads are ended after a
            // short wait when it goes, and a thread ended by force ends the host
            const auto stopped = [&] { asked.running = false; };
            auto v = std::make_shared<Voices>();
            if (inLayers && st::modelsPresent (st::Quality::fast))
            {
                const auto r = separate (*a, asked.progress, v->layers);
                if (r.cancelled) { stopped(); return; }
                if (r.error.isEmpty()) v->names = st::stemNames (st::Quality::fast);
                else v->layers.clear();
            }
            v->inLayers = ! v->layers.empty();
            if (! v->inLayers)
            {
                v->poly.emplace_back();
                if (! pl::analyse (pl::monoOf (a->audio), a->sampleRate, v->poly.back(), Worker::goingOn)) { stopped(); return; }
                v->names = { "Mix" };
            }
            else
                for (size_t l = 0; l < v->layers.size(); ++l)
                {
                    asked.progress = 0.8f + 0.2f * (float) l / (float) v->layers.size();
                    pl::Analysis an;
                    if (! pl::analyse (pl::monoOf (v->layers[l]), a->sampleRate, an, Worker::goingOn)) { stopped(); return; }
                    for (auto& n : an.notes) n.layer = (int) l;
                    v->poly.push_back (std::move (an));
                }
            a->setVoices (inLayers, v);
            asked.progress = 1.0f;
            asked.running = false;
            MessageManager::callAsync ([self, a] { if (self != nullptr && self->getAnalysis() == a) self->voicesFound(); });
        });
    }

private:
    /** The source's stems, each in a working file: as many chunks in the models at once as the Mac has room for beside the host
        (it was as many as it has cores, up to eight: up to 18 GB). */
    static tonkori::stems::StreamResult separate (SourceAnalysis& a, std::atomic<float>& progress, std::vector<std::shared_ptr<tonkori::DiskAudio>>& layers)
    {
        namespace st = tonkori::stems;
        st::StreamResult failed;
        const auto n = a.audio->getNumSamples();
        const int stems = st::stemNames (st::Quality::fast).size();
        for (int s = 0; s < stems; ++s)
        {
            layers.push_back (tonkori::DiskAudio::create (2, n, a.sampleRate, &failed.error));
            if (layers.back() == nullptr) return failed;
        }
        const auto work = st::WorkFolder::make (File::getSpecialLocation (File::tempDirectory));
        if (work == nullptr) { failed.error = "The working folder could not be made"; return failed; }
        std::vector<int64> at ((size_t) stems, 0);
        AudioBuffer<float> in;
        st::StreamJob job;
        job.length = n;
        job.sampleRate = a.sampleRate;
        job.work = work->get();
        const auto all = tonkori::memory::total()(), held = (int64) tonkori::perf::memoryBytes();
        const auto room = tonkori::memory::limitFor (all, held) - held - st::bytesPerModel - 600LL * 1024 * 1024;
        job.threads = (int) jlimit ((int64) 1, (int64) jlimit (1, 8, SystemStats::getNumPhysicalCpus()), room / st::bytesPerWorker);
        // cut the same way every time, however much room there was: the notes found in the layers are found again at the next opening
        job.cutFor = 8;
        auto* mine = ThreadPoolJob::getCurrentThreadPoolJob();
        job.progress = [&progress, mine] (double p) { progress = (float) (0.8 * p); return mine == nullptr || ! mine->shouldExit(); };
        job.read = [&] (int64 start, int count, float* l, float* r)
        {
            in.setSize (jmax (2, a.audio->getNumChannels()), count, false, false, true);
            if (! a.audio->read (start, count, in)) return false;
            const int right = jmin (1, a.audio->getNumChannels() - 1);
            std::copy (in.getReadPointer (0), in.getReadPointer (0) + count, l);
            std::copy (in.getReadPointer (right), in.getReadPointer (right) + count, r);
            return true;
        };
        job.write = [&] (int stem, const float* l, const float* r, int count)
        {
            float* both[] = { const_cast<float*> (l), const_cast<float*> (r) };
            const AudioBuffer<float> b (both, 2, count);
            if (! layers[(size_t) stem]->write (at[(size_t) stem], b, 0, count)) return false;
            at[(size_t) stem] += count;
            return true;
        };
        auto r = st::separate (job, st::Quality::fast, st::modelFolder());
        tonkori::memory::handBack();
        return r;
    }

    SharedResourcePointer<Worker> worker;
    mutable SpinLock analysisLock;
    std::shared_ptr<SourceAnalysis> analysis;
    std::atomic<bool> givenUp { false };
    WeakReference<NotesAudioSource> me;                      // (set when all of this is made: what it leans on is the last member)

    /** What the analysis reads the sound with. The source tells it when the host takes the samples away, and waits until it has
        finished a piece: so it is made and ended on the message thread, never by the job that reads with it. (It was the job's, and
        ended on its thread: a clip deleted at the moment its notes had been found waited for a reader that was gone, and that ended
        the app.) */
    std::unique_ptr<ARAAudioSourceReader> reading;

    /** Stops what this source asked for, and then ends the reader. Message thread. (A job that does not stop keeps its reader: the
        source's end takes the sound away from it.) */
    void stopReading() { if (worker->stop (this)) reading.reset(); else (void) reading.release(); }

    void setAnalysis (std::shared_ptr<SourceAnalysis> a) { const SpinLock::ScopedLockType sl (analysisLock); std::swap (analysis, a); }
    void analysisFinished (std::shared_ptr<SourceAnalysis> a);
    void voicesFound();

    void didEnableAudioSourceSamplesAccess (ARAAudioSource*, bool enable) override
    {
        if (enable) startAnalysis();
        else if (const auto a = getAnalysis(); a != nullptr && ! a->ready)
        {
            // access withdrawn mid-way: try again when it comes back
            stopReading();
            setAnalysis ({});
        }
    }

    JUCE_DECLARE_WEAK_REFERENCEABLE (NotesAudioSource)
};

//==============================================================================
/** The notes and edits of one audio modification, plus its rendered audio. */
class NotesModification final : public ARAAudioModification
{
public:
    NotesModification (ARAAudioSource* source, ARA::ARAAudioModificationHostRef hostRef, const NotesModification* clone)
        : ARAAudioModification (source, hostRef, clone)
    {
        me = this;
        if (clone != nullptr)
        {
            const ScopedLock sl (clone->editLock);
            notes = clone->notes;
            scale = clone->scale;
            notesInitialised = clone->notesInitialised;
            storedVersion = clone->storedVersion;
            polyMode = clone->polyMode.load();
            polyLayers = clone->polyLayers.load();
            poly = clone->poly;
            edited = clone->edited.load();
        }
        if (auto* s = getSource(); s->isAnalysed()) sourceAnalysed();
        else s->startAnalysis();
    }

    ~NotesModification() override { worker->stop (this); }

    NotesAudioSource* getSource() const { return getAudioSource<NotesAudioSource>(); }
    std::shared_ptr<SourceAnalysis> getAnalysis() const { return getSource()->getAnalysis(); }

    std::vector<tn::Note> notes;
    tn::Scale scale;
    bool notesInitialised = false;
    CriticalSection editLock;

    // every voice: the notes (each with its layer) and their edits; a level per layer
    std::atomic<bool> polyMode { false }, polyLayers { false };
    pl::PolyEdits getPoly() const { const ScopedLock sl (editLock); return poly; }
    std::shared_ptr<const Voices> getVoices() const { const auto a = getAnalysis(); return a != nullptr ? a->getVoices (polyLayers) : nullptr; }

    /** One voice (drift, vibrato, formants, timing) or every note of every voice. */
    void setPolyMode (bool on, bool withLayers)
    {
        { const ScopedLock sl (editLock); polyMode = on; polyLayers = withLayers; noteEdits(); }
        if (on) getSource()->findVoices (withLayers, true);
        if (auto a = getAnalysis(); a != nullptr && a->ready) takeUp (a);
        scheduleRender();
        notifyHostSamplesChanged();
        if (onChange) onChange();
    }

    void setPoly (pl::PolyEdits e)
    {
        { const ScopedLock sl (editLock); poly = std::move (e); noteEdits(); }
        scheduleRender();
        if (onChange) onChange();
    }

    std::function<void()> onChange;          // message thread: editor refresh

    //==============================================================================
    /** What the edits make of the source, at the rate it is to be played at. Any thread but the audio thread; whoever plays it
        holds it, and it is kept up with the edits as long as he does. */
    std::shared_ptr<tn::SoundOfEdits> soundAt (double rate)
    {
        if (std::abs (getAudioSource()->getSampleRate() - rate) < 0.5) return sound;
        std::shared_ptr<tn::SoundOfEdits> s;
        {
            const ScopedLock sl (soundsLock);
            auto& w = elsewhere[(int) std::lround (rate)];
            s = w.lock();
            if (s != nullptr) return s;
            w = s = std::make_shared<tn::SoundOfEdits>();
        }
        if (auto a = getAnalysis(); a != nullptr && a->ready) askElsewhere (a, s, rate);
        return s;
    }

    /** An export asks before it plays: true while this is not as it is to be heard (the edits of a session just opened want its
        notes first, and the sound of an edit takes a moment). `progress` moves for as long as it gets on. Not the audio thread. */
    bool isStillToCome (const tn::SoundOfEdits& s, double& progress)
    {
        const bool own = &s == sound.get();
        if (! edited && own && ! s.behind()) return false;
        const auto a = getAnalysis();
        if (a == nullptr || a->failed) return a != nullptr || getSource()->hasGivenUp() ? false : (edited || ! own);
        if (! a->ready) { progress = a->progress; return edited || ! own; }
        if (takeUp (a) || ! s.wasAsked()) scheduleRender();
        if (edited && polyMode && getVoices() == nullptr)
        {
            progress = 1.0 + a->every[polyLayers ? 1 : 0].progress;
            return true;
        }
        progress = 2.0 + s.getBeats() + sound->getBeats();
        return s.behind();
    }

    bool isRendering() const
    {
        if (sound->behind()) return true;
        const ScopedLock sl (soundsLock);
        for (auto& [rate, w] : elsewhere) if (const auto s = w.lock(); s != nullptr && s->behind()) return true;
        return false;
    }

    /** Why the edits are not heard (the disk full), or empty. */
    String getProblem() const
    {
        if (const auto p = sound->problem(); p.isNotEmpty()) return p;
        const ScopedLock sl (soundsLock);
        for (auto& [rate, w] : elsewhere) if (const auto s = w.lock(); s != nullptr && s->problem().isNotEmpty()) return s->problem();
        return {};
    }

    std::vector<tn::Note> getNotes() const { const ScopedLock sl (editLock); return notes; }

    bool anyEdits() const { return edited; }

    /** Replace the edits (message thread); re-renders in the background. */
    void setNotes (std::vector<tn::Note> n, bool notifyHost = true)
    {
        { const ScopedLock sl (editLock); notes = std::move (n); noteEdits(); }
        scheduleRender();
        if (notifyHost) notifyHostNotesChanged();
        if (onChange) onChange();
    }

    /** The source finished analysing, or every voice was found (message thread). */
    void sourceAnalysed()
    {
        auto a = getAnalysis();
        if (a == nullptr || ! a->ready) return;
        testHook();
        if (takeUp (a) || ! sound->wasAsked()) scheduleRender();
        if (onChange) onChange();
    }

    /** For the self-test (TONKORI_NOTES_TEST_POLY_MUTE=pitch): polyphonic mode, and every note of that pitch muted. */
    void testHook()
    {
        const int pitch = SystemStats::getEnvironmentVariable ("TONKORI_NOTES_TEST_POLY_MUTE", "0").getIntValue();
        if (pitch <= 0 || testMutePitch == pitch) return;
        const ScopedLock sl (editLock);
        polyMode = true;
        testMutePitch = pitch;
    }

    void scheduleRender()
    {
        auto a = getAnalysis();
        if (a == nullptr || ! a->ready) return;
        {
            const ScopedLock sl (editLock);
            if (polyMode)
                sound->ask ([a, v = taken.voices, n = poly.notes, g = poly.gains] (const tn::KeepGoing& goingOn, String& why)
                {
                    return v != nullptr ? renderPoly (*a, *v, n, g, goingOn, why) : nullptr;
                });
            else
                sound->ask ([a, n = notes] (const tn::KeepGoing& goingOn, String& why)
                {
                    bool any = false;
                    for (auto& x : n) any = any || x.edited();
                    return any ? tn::render (a->audio, a->analysis, n, goingOn, &why) : nullptr;
                });
        }
        make (sound);
        std::vector<std::pair<double, std::shared_ptr<tn::SoundOfEdits>>> others;
        {
            const ScopedLock sl (soundsLock);
            for (auto it = elsewhere.begin(); it != elsewhere.end();)
            {
                if (auto s = it->second.lock()) { others.push_back ({ (double) it->first, s }); ++it; }
                else it = elsewhere.erase (it);
            }
        }
        for (auto& [rate, s] : others) askElsewhere (a, s, rate);
    }

    /** The polyphonic edits played: the source, plus what each edited layer's notes change (only where they
        sound: elsewhere the source bit for bit), plus each layer's level change. Null when nothing is edited, when it was
        stopped, or, with `why`, when the disk is full. */
    static std::shared_ptr<const tn::EditedAudio> renderPoly (const SourceAnalysis& a, const Voices& v, const std::vector<pl::PolyNote>& notes, const std::vector<float>& gains,
                                                              const tn::KeepGoing& keepGoing, String& why)
    {
        const int layers = jmax (1, (int) v.poly.size());
        std::vector<bool> edited ((size_t) layers, false);
        for (auto& x : notes) if (x.edited() && x.layer < layers) edited[(size_t) x.layer] = true;
        bool any = false;
        for (int l = 0; l < layers; ++l)
            any = any || edited[(size_t) l] || (l < (int) gains.size() && std::abs (gains[(size_t) l]) > 1.0e-4f);
        if (! any) return {};
        tn::Editing out (a.audio, &why);
        if (! out.ok()) return {};
        const auto full = [&] { why = "The Mac's own disk is full"; return std::shared_ptr<const tn::EditedAudio>(); };
        const auto len = a.audio->getNumSamples();
        const int chans = a.audio->getNumChannels(), piece = 32768;
        const auto ownDisk = [] (const std::shared_ptr<tonkori::DiskAudio>& d) { return [d] (int64 start, int n, AudioBuffer<float>& to) { return d->read (start, n, to); }; };
        for (int l = 0; l < layers; ++l)
        {
            const float g = l < (int) gains.size() ? gains[(size_t) l] : 0.0f;
            const bool level = std::abs (g) > 1.0e-4f;
            if (! edited[(size_t) l] && ! level) continue;
            const float gg = g <= -99.0f ? 0.0f : Decibels::decibelsToGain (g);
            pl::Analysis an;
            an.fs = v.poly[(size_t) l].fs;
            an.size = v.poly[(size_t) l].size;
            an.frames = v.poly[(size_t) l].frames;
            for (auto& x : notes) if (x.layer == l) an.notes.push_back (x);
            if (v.layers.empty())
            {
                // the mix is the layer: the edits act on it directly
                if (! pl::render (an, chans, len, ownDisk (a.audio), [&] (int64 start, AudioBuffer<float>& b, int n) { return out.write (start, b, 0, n); }, keepGoing))
                    return out.ok() ? std::shared_ptr<const tn::EditedAudio>() : full();
                AudioBuffer<float> b (chans, piece);
                for (int64 at = 0; level && at < len; at += piece)
                {
                    const int n = (int) jmin ((int64) piece, len - at);
                    if (! keepGoing()) return {};
                    if (! out.read (at, n, b)) return full();
                    b.applyGain (0, n, gg);
                    if (! out.write (at, b, 0, n)) return full();
                }
                continue;
            }
            // the layer as edited takes the stem's place in the sound: over all of it when its level changed, else where its
            // edited notes sound
            const auto stem = v.layers[(size_t) l];
            const int stemChans = stem->getNumChannels();
            tn::Editing layer (stem, &why);
            if (! layer.ok()) return {};
            if (! pl::render (an, stemChans, stem->getNumSamples(), ownDisk (stem), [&] (int64 start, AudioBuffer<float>& b, int n) { return layer.write (start, b, 0, n); }, keepGoing))
                return layer.ok() ? std::shared_ptr<const tn::EditedAudio>() : full();
            const auto changed = layer.finish();
            if (changed == nullptr) return full();
            auto where = changed->where();
            if (level) where = { { 0, jmin (len, stem->getNumSamples()) } };
            AudioBuffer<float> b (chans, piece), was (stemChans, piece), is (stemChans, piece);
            for (auto& r : where)
                for (auto at = r.getStart(); at < jmin (len, r.getEnd()); at += piece)
                {
                    const int n = (int) jmin ((int64) piece, jmin (len, r.getEnd()) - at);
                    if (! keepGoing()) return {};
                    if (! out.read (at, n, b) || ! stem->read (at, n, was) || ! changed->read (at, n, is)) return full();
                    for (int ch = 0; ch < chans; ++ch)
                    {
                        const int sc = jmin (ch, stemChans - 1);
                        b.addFrom (ch, 0, is, sc, 0, n, gg);
                        b.addFrom (ch, 0, was, sc, 0, n, -1.0f);
                    }
                    if (! out.write (at, b, 0, n)) return full();
                }
        }
        return out.finish();
    }

    // persistence
    String toArchiveString() const
    {
        const ScopedLock sl (editLock);
        auto x = tn::toXml (notes, scale);
        if (storedVersion < 2 && taken.source == nullptr) x->setAttribute ("version", storedVersion);     // as it was read: its notes have not been placed yet
        x->setAttribute ("initialised", notesInitialised);
        x->setAttribute ("poly", polyMode.load());
        x->setAttribute ("polyLayers", polyLayers.load());
        if (poly.any()) x->addChildElement (poly.toXml().release());
        return x->toString (XmlElement::TextFormat().singleLine());
    }

    void fromArchiveString (const String& s)
    {
        if (auto x = parseXML (s))
        {
            const ScopedLock sl (editLock);
            notes = tn::fromXml (*x, scale, &storedVersion);
            notesInitialised = x->getBoolAttribute ("initialised", ! notes.empty());
            polyMode = x->getBoolAttribute ("poly", false);
            polyLayers = x->getBoolAttribute ("polyLayers", false);
            poly = {};
            if (auto* pe = x->getChildByName ("PolyEdits")) poly.fromXml (*pe, polyLayers);
            taken = {};
            noteEdits();
        }
        if (auto a = getAnalysis(); a != nullptr && a->ready) { takeUp (a); scheduleRender(); }
    }

private:
    SharedResourcePointer<Worker> worker;
    WeakReference<NotesModification> me;                     // (as the source's)
    pl::PolyEdits poly;
    std::atomic<bool> edited { false };
    int storedVersion = 2, testMutePitch = 0;
    struct { std::shared_ptr<const SourceAnalysis> source; std::shared_ptr<const Voices> voices; } taken;     // what the notes and edits have been placed in

    std::shared_ptr<tn::SoundOfEdits> sound = std::make_shared<tn::SoundOfEdits>();                     // at the source's rate
    mutable CriticalSection soundsLock;
    std::map<int, std::weak_ptr<tn::SoundOfEdits>> elsewhere;                                          // at other rates, while they are played

    /** With the edits' lock held. */
    void noteEdits()
    {
        bool any = false;
        if (polyMode) any = poly.any();
        else for (auto& n : notes) if (n.edited()) { any = true; break; }
        edited = any;
    }

    /** Places the notes and edits there are in what was found. True when that changed what is to be heard. Any thread but the audio
        thread: an export does this itself, for it may be holding up the message thread. */
    bool takeUp (const std::shared_ptr<SourceAnalysis>& found)
    {
        const auto& a = *found;
        const ScopedLock sl (editLock);
        bool news = false;
        if (taken.source != found)
        {
            if (! notesInitialised) { notes = a.detected; notesInitialised = true; }
            else
            {
                // stored with frames of another length, or for a recording that has got shorter
                bool wrong = storedVersion < 2 && a.analysis.hop != tn::hop;
                for (auto& n : notes) wrong = wrong || n.lastFrame >= (int) a.analysis.frames.size();
                if (wrong) tn::placeFrames (notes, a.analysis);
            }
            storedVersion = 2;
            taken.source = found;
            taken.voices = {};
            news = true;
        }
        if (polyMode)
        {
            if (const auto v = a.getVoices (polyLayers); v == nullptr) getSource()->findVoices (polyLayers);
            else if (v != taken.voices)
            {
                poly.found (v->poly, v->inLayers);
                if (testMutePitch > 0) for (auto& n : poly.notes) if (n.pitch == testMutePitch) n.muted = true;
                taken.voices = v;
                news = true;
            }
        }
        noteEdits();
        return news;
    }

    void make (std::shared_ptr<tn::SoundOfEdits> s)
    {
        worker->add (this, [s, self = me]
        {
            if (s->make (Worker::goingOn)) MessageManager::callAsync ([self] { if (self != nullptr) self->soundThere(); });
        });
    }

    void soundThere()
    {
        sound->tidy();
        notifyHostSamplesChanged();
        if (onChange) onChange();
    }

    /** The same at the rate it is played at: from the edits' sound at the source's own. */
    void askElsewhere (std::shared_ptr<SourceAnalysis> a, std::shared_ptr<tn::SoundOfEdits> s, double rate)
    {
        s->ask ([a, own = sound, rate] (const tn::KeepGoing& goingOn, String& why) -> std::shared_ptr<const tn::EditedAudio>
        {
            while (own->behind())
                if (! own->make (goingOn)) { if (! goingOn()) return {}; Thread::sleep (2); }
            const auto source = a->atRate (rate, goingOn, why);
            return source != nullptr ? tn::AtRate::edited (own->get().get(), source, goingOn, &why) : nullptr;
        });
        make (s);
    }

    void notifyHostNotesChanged()
    {
        notifyContentChanged (ARAContentUpdateScopes::notesAreAffected(), true);
        for (auto* r : getPlaybackRegions())
            r->notifyContentChanged (ARAContentUpdateScopes::notesAreAffected(), true);
    }

    void notifyHostSamplesChanged()
    {
        notifyContentChanged (ARAContentUpdateScopes::samplesAreAffected(), true);
        for (auto* r : getPlaybackRegions())
            r->notifyContentChanged (ARAContentUpdateScopes::samplesAreAffected(), true);
    }

    JUCE_DECLARE_WEAK_REFERENCEABLE (NotesModification)
};

void NotesAudioSource::voicesFound()
{
    for (auto* m : getAudioModifications<NotesModification>()) m->sourceAnalysed();
}

void NotesAudioSource::analysisFinished (std::shared_ptr<SourceAnalysis> a)
{
    if (a != getAnalysis()) return;   // superseded
    reading.reset();                  // (the job has read all it will)
    notifyAnalysisProgressCompleted();
    if (! a->ready)
    {
        problem = a->why;
        givenUp = true;
        setAnalysis ({});
        for (auto* m : getAudioModifications<NotesModification>()) if (m->onChange) m->onChange();
        return;
    }
    problem.clear();
    notifyContentChanged (ARAContentUpdateScopes::notesAreAffected(), true);
    for (auto* m : getAudioModifications<NotesModification>()) m->sourceAnalysed();
}

//==============================================================================
/** Notes as ARA content, so hosts can read them (e.g. to make MIDI from audio). */
class NotesContentReader final : public ARA::PlugIn::ContentReader
{
public:
    NotesContentReader (std::vector<ARA::ARAContentNote> n) : notes (std::move (n)) {}
    ARA::ARAInt32 getEventCount() noexcept override { return (ARA::ARAInt32) notes.size(); }
    const void* getDataForEvent (ARA::ARAInt32 i) noexcept override { return &notes[(size_t) i]; }

    /** Notes in the given time base (offset added to the note times), clipped to a range. */
    static std::vector<ARA::ARAContentNote> convert (const std::vector<tn::Note>& in, const tn::Analysis& an, bool useEdits,
                                                    double timeOffset, Range<double> keep, const ARA::ARAContentTimeRange* range)
    {
        std::vector<ARA::ARAContentNote> out;
        const auto at = tn::placed (in, (double) an.numSamples / an.sampleRate);
        for (size_t i = 0; i < in.size(); ++i)
        {
            const auto& n = in[i];
            const double s = useEdits ? at[i].first : n.start, e = useEdits ? at[i].second : n.end;
            if (e <= keep.getStart() || s >= keep.getEnd()) continue;
            const double pitch = useEdits ? n.editedCentre() : n.centre;
            ARA::ARAContentNote c {};
            c.frequency = (float) tn::midiToHz (pitch);
            c.pitchNumber = (ARA::ARAPitchNumber) std::lround (pitch);
            float peak = -100.0f;
            for (int f = n.firstFrame; f <= n.lastFrame && f < (int) an.frames.size(); ++f) peak = jmax (peak, an.frames[(size_t) f].levelDb);
            c.volume = jlimit (0.0f, 1.0f, Decibels::decibelsToGain (peak + (useEdits ? (float) n.gainDb : 0.0f)));
            c.startPosition = s + timeOffset;
            c.attackDuration = jmin (0.02, (e - s) * 0.25);
            c.noteDuration = e - s;
            c.signalDuration = e - s;
            if (range != nullptr && (c.startPosition + c.noteDuration <= range->start || c.startPosition >= range->start + range->duration)) continue;
            out.push_back (c);
        }
        return out;
    }

private:
    std::vector<ARA::ARAContentNote> notes;
};

//==============================================================================
struct SharedReadThread final : public TimeSliceThread
{
    SharedReadThread() : TimeSliceThread ("Tonkori Notes source reading") { startThread (Priority::high); }
};

/** Lets the renderer skip blocks while the host is editing the ARA document. */
struct ProcessingLock
{
    virtual ~ProcessingLock() = default;
    virtual ScopedTryReadLock getProcessingLock() = 0;
};

/** Plays the regions: the rendered (edited) audio when there is any, else the source itself, bit for bit. A source at another rate
    than the one that is played at is played from a copy of it at that rate, edits and all. */
class NotesPlaybackRenderer final : public ARAPlaybackRenderer
{
public:
    NotesPlaybackRenderer (ARA::PlugIn::DocumentController* dc, ProcessingLock& l) : ARAPlaybackRenderer (dc), lock (l) {}

    void prepareToPlay (double rate, int maxBlock, int channels, AudioProcessor::ProcessingPrecision, AlwaysNonRealtime nonRealtime) override
    {
        sampleRate = rate;
        numChannels = channels;
        maxSamples = maxBlock;
        temp.setSize (channels, maxBlock);
        buffered = nonRealtime == AlwaysNonRealtime::no;
        gaveUp = false;
        readers.clear();
        sounds.clear();
        for (auto* region : getPlaybackRegions())
        {
            auto* mod = region->getAudioModification<NotesModification>();
            auto& sound = sounds[mod];
            if (sound == nullptr) sound = mod->soundAt (rate);
            if (const auto rendered = sound->get()) rendered->ready (samplesAt (region->getStartInAudioModificationTime()));
            auto* source = mod->getAudioSource();
            if (readers.count (source)) continue;
            Reader entry;
            entry.direct = std::make_unique<ARAAudioSourceReader> (source);
            if (buffered)
                entry.buffering = std::make_unique<BufferingAudioReader> (new ARAAudioSourceReader (source), *readThread,
                                                                          jmax (4 * maxBlock, roundToInt (2.0 * rate)));
            readers.emplace (source, std::move (entry));
        }
    }

    void releaseResources() override { readers.clear(); sounds.clear(); }

    bool processBlock (AudioBuffer<float>& buffer, AudioProcessor::Realtime realtime, const AudioPlayHead::PositionInfo& pos) noexcept override
    {
        const auto t0 = pos.getTimeInSamples().orFallback (0);
        const int n = buffer.getNumSamples();
        const auto block = Range<int64>::withStartAndLength (t0, n);
        const bool offline = realtime == AudioProcessor::Realtime::no;
        if (offline && pos.getIsPlaying()) waitFor (block);
        // (an export waits while the host is editing the document; what plays in time skips the block)
        for (int tries = 0;; ++tries)
        {
            const auto l = lock.getProcessingLock();
            if (l.isLocked()) return pos.getIsPlaying() ? play (buffer, block, realtime) : (buffer.clear(), true);
            if (! offline || tries >= 5000) { buffer.clear(); return true; }
            Thread::sleep (2);
        }
    }

    using ARAPlaybackRenderer::processBlock;

private:
    struct Reader
    {
        std::unique_ptr<ARAAudioSourceReader> direct;
        std::unique_ptr<BufferingAudioReader> buffering;
    };

    int64 samplesAt (double seconds) const { return (int64) std::llround (seconds * sampleRate); }

    /** An export: comes back when everything that sounds in the block is as it is to be heard. It gives up when nothing gets on for
        a minute (the disk gone), and then for good: what there is is played, and the note editor says what is wrong. */
    void waitFor (Range<int64> block)
    {
        double last = -1.0;
        auto moved = Time::getMillisecondCounterHiRes();
        while (! gaveUp)
        {
            double progress = 0.0;
            bool more = false;
            {
                const auto l = lock.getProcessingLock();
                more = ! l.isLocked();
                if (! more)
                    for (auto* region : getPlaybackRegions())
                    {
                        if (block.getIntersectionWith (region->getSampleRange (sampleRate, ARAPlaybackRegion::IncludeHeadAndTail::no)).isEmpty()) continue;
                        auto* mod = region->getAudioModification<NotesModification>();
                        const auto it = sounds.find (mod);
                        double p = 0.0;
                        if (it == sounds.end() || ! mod->isStillToCome (*it->second, p)) continue;
                        more = true;
                        progress += p;
                    }
            }
            if (! more) return;
            const auto now = Time::getMillisecondCounterHiRes();
            if (progress != last) { last = progress; moved = now; }
            if (now - moved > 60000.0) gaveUp = true;
            Thread::sleep (5);
        }
    }

    bool play (AudioBuffer<float>& buffer, Range<int64> block, AudioProcessor::Realtime realtime) noexcept
    {
        buffer.clear();
        bool ok = true;
        for (auto* region : getPlaybackRegions())
        {
            const auto playRange = region->getSampleRange (sampleRate, ARAPlaybackRegion::IncludeHeadAndTail::no);
            auto r = block.getIntersectionWith (playRange);
            if (r.isEmpty()) continue;
            // (in samples at the rate it is played at: the source's own, or the copy's)
            const Range<int64> modRange { samplesAt (region->getStartInAudioModificationTime()), samplesAt (region->getEndInAudioModificationTime()) };
            const auto offset = modRange.getStart() - playRange.getStart();
            r = r.getIntersectionWith (modRange.movedToStartAt (playRange.getStart()));
            if (r.isEmpty()) continue;

            auto* mod = region->getAudioModification<NotesModification>();
            auto* source = mod->getAudioSource();
            const int startInBuffer = (int) (r.getStart() - block.getStart());
            const auto startInSource = r.getStart() + offset;
            const int len = (int) r.getLength();

            const auto its = sounds.find (mod);
            if (its == sounds.end()) { ok = false; continue; }
            its->second->lastPlayed.store ((double) startInSource / sampleRate, std::memory_order_relaxed);
            if (const auto rendered = its->second->get())
            {
                for (int c = 0; c < numChannels; ++c)
                {
                    const int sc = jmin (c, rendered->getNumChannels() - 1);
                    rendered->add (buffer.getWritePointer (c, startInBuffer), sc, startInSource, len);
                }
                rendered->playing (startInSource);
                continue;
            }
            if (std::abs (source->getSampleRate() - sampleRate) > 0.5) { ok = false; continue; }     // its copy is not there yet

            auto it = readers.find (source);
            if (it == readers.end()) { ok = false; continue; }
            // realtime: the read-ahead buffer (never waits); offline: read the host's audio directly
            AudioFormatReader* reader = it->second.direct.get();
            if (realtime == AudioProcessor::Realtime::yes && it->second.buffering != nullptr)
            {
                it->second.buffering->setReadTimeout (0);
                reader = it->second.buffering.get();
            }
            temp.setSize (jmax (numChannels, (int) source->getChannelCount()), maxSamples, false, false, true);
            temp.clear();
            if (! reader->read (&temp, 0, len, startInSource, true, true)) { ok = false; continue; }
            for (int c = 0; c < numChannels; ++c)
                buffer.addFrom (c, startInBuffer, temp, jmin (c, (int) source->getChannelCount() - 1), 0, len);
        }
        return ok;
    }

    ProcessingLock& lock;
    SharedResourcePointer<SharedReadThread> readThread;
    std::map<ARAAudioSource*, Reader> readers;
    std::map<NotesModification*, std::shared_ptr<tn::SoundOfEdits>> sounds;
    double sampleRate = 48000;
    int numChannels = 2, maxSamples = 512;
    bool buffered = true, gaveUp = false;
    AudioBuffer<float> temp;
};

//==============================================================================
class NotesDocumentController final : public ARADocumentControllerSpecialisation, private ProcessingLock
{
public:
    using ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;

protected:
    ARAAudioSource* doCreateAudioSource (ARADocument* doc, ARA::ARAAudioSourceHostRef hostRef) noexcept override
    {
        return new NotesAudioSource (doc, hostRef);
    }

    // --- notes as ARA content ---
    static NotesModification* firstMod (const ARA::PlugIn::AudioSource* s)
    {
        auto* src = static_cast<const NotesAudioSource*> (s);
        auto mods = src->getAudioModifications<NotesModification>();
        return mods.empty() ? nullptr : mods.front();
    }

    bool doIsAudioSourceContentAvailable (const ARA::PlugIn::AudioSource* s, ARA::ARAContentType t) noexcept override
    {
        return t == ARA::kARAContentTypeNotes && static_cast<const NotesAudioSource*> (s)->isAnalysed();
    }
    ARA::ARAContentGrade doGetAudioSourceContentGrade (const ARA::PlugIn::AudioSource*, ARA::ARAContentType) noexcept override
    {
        return ARA::kARAContentGradeDetected;
    }
    ARA::PlugIn::ContentReader* doCreateAudioSourceContentReader (ARA::PlugIn::AudioSource* s, ARA::ARAContentType t,
                                                                  const ARA::ARAContentTimeRange* range) noexcept override
    {
        auto a = static_cast<NotesAudioSource*> (s)->getAnalysis();
        if (t != ARA::kARAContentTypeNotes || a == nullptr || ! a->ready) return nullptr;
        return new NotesContentReader (NotesContentReader::convert (a->detected, a->analysis, false, 0.0, { -1e9, 1e9 }, range));
    }

    bool doIsAudioModificationContentAvailable (const ARA::PlugIn::AudioModification* m, ARA::ARAContentType t) noexcept override
    {
        auto* mod = static_cast<const NotesModification*> (m);
        return t == ARA::kARAContentTypeNotes && mod->getSource()->isAnalysed() && mod->notesInitialised;
    }
    ARA::ARAContentGrade doGetAudioModificationContentGrade (const ARA::PlugIn::AudioModification* m, ARA::ARAContentType) noexcept override
    {
        return static_cast<const NotesModification*> (m)->anyEdits() ? ARA::kARAContentGradeAdjusted : ARA::kARAContentGradeDetected;
    }
    ARA::PlugIn::ContentReader* doCreateAudioModificationContentReader (ARA::PlugIn::AudioModification* m, ARA::ARAContentType t,
                                                                        const ARA::ARAContentTimeRange* range) noexcept override
    {
        auto* mod = static_cast<NotesModification*> (m);
        auto a = mod->getAnalysis();
        if (t != ARA::kARAContentTypeNotes || a == nullptr || ! a->ready) return nullptr;
        return new NotesContentReader (NotesContentReader::convert (mod->getNotes(), a->analysis, true, 0.0, { -1e9, 1e9 }, range));
    }

    bool doIsPlaybackRegionContentAvailable (const ARA::PlugIn::PlaybackRegion* r, ARA::ARAContentType t) noexcept override
    {
        return doIsAudioModificationContentAvailable (r->getAudioModification(), t);
    }
    ARA::ARAContentGrade doGetPlaybackRegionContentGrade (const ARA::PlugIn::PlaybackRegion* r, ARA::ARAContentType t) noexcept override
    {
        return doGetAudioModificationContentGrade (r->getAudioModification(), t);
    }
    ARA::PlugIn::ContentReader* doCreatePlaybackRegionContentReader (ARA::PlugIn::PlaybackRegion* r, ARA::ARAContentType t,
                                                                     const ARA::ARAContentTimeRange* range) noexcept override
    {
        auto* region = static_cast<ARAPlaybackRegion*> (r);
        auto* mod = region->getAudioModification<NotesModification>();
        auto a = mod->getAnalysis();
        if (t != ARA::kARAContentTypeNotes || a == nullptr || ! a->ready) return nullptr;
        // modification time -> song time (no stretching: Tonkori Notes keeps the region's duration)
        const double off = region->getStartInPlaybackTime() - region->getStartInAudioModificationTime();
        const Range<double> keep { region->getStartInAudioModificationTime(), region->getEndInAudioModificationTime() };
        return new NotesContentReader (NotesContentReader::convert (mod->getNotes(), a->analysis, true, off, keep, range));
    }

    bool doIsAudioSourceContentAnalysisIncomplete (const ARA::PlugIn::AudioSource* s, ARA::ARAContentType) noexcept override
    {
        return ! static_cast<const NotesAudioSource*> (s)->isAnalysed();
    }
    void doRequestAudioSourceContentAnalysis (ARA::PlugIn::AudioSource* s, std::vector<ARA::ARAContentType> const&) noexcept override
    {
        static_cast<NotesAudioSource*> (s)->startAnalysis();
    }

    void willBeginEditing (ARADocument*) override  { renderLock.enterWrite(); }
    void didEndEditing (ARADocument*) override     { renderLock.exitWrite(); }
    ScopedTryReadLock getProcessingLock() override { return ScopedTryReadLock { renderLock }; }

    ARAAudioModification* doCreateAudioModification (ARAAudioSource* source, ARA::ARAAudioModificationHostRef hostRef,
                                                     const ARAAudioModification* clone) noexcept override
    {
        return new NotesModification (source, hostRef, static_cast<const NotesModification*> (clone));
    }

    ARAPlaybackRenderer* doCreatePlaybackRenderer() noexcept override
    {
        return new NotesPlaybackRenderer (getDocumentController(), *this);
    }

    bool doRestoreObjectsFromStream (ARAInputStream& input, const ARARestoreObjectsFilter* filter) noexcept override
    {
        const auto count = input.readInt64();
        for (int64 i = 0; i < count && ! input.failed(); ++i)
        {
            const auto id = input.readString();
            const auto state = input.readString();
            if (auto* mod = filter->getAudioModificationToRestoreStateWithID<NotesModification> (id.getCharPointer()))
                mod->fromArchiveString (state);
        }
        return ! input.failed();
    }

    bool doStoreObjectsToStream (ARAOutputStream& output, const ARAStoreObjectsFilter* filter) noexcept override
    {
        const auto& mods = filter->getAudioModificationsToStore<NotesModification>();
        if (! output.writeInt64 ((int64) mods.size())) return false;
        for (auto* m : mods)
            if (! output.writeString (m->getPersistentID()) || ! output.writeString (m->toArchiveString()))
                return false;
        return true;
    }

private:
    ReadWriteLock renderLock;
};

const ARA::ARAFactory* JUCE_CALLTYPE createARAFactory()
{
    return ARADocumentControllerSpecialisation::createARAFactory<NotesDocumentController>();
}

//==============================================================================
/** Live mode (no ARA): pitch correction toward a key and scale, with a retune speed.
    Allocation-free on the audio thread. Latency = Rubber Band's start delay + one block of slack. */
class LiveCorrector
{
public:
    void prepare (double rate, int channels, int maxBlock)
    {
        fs = rate;
        nch = jlimit (1, 2, channels);
        using RB = RubberBand::RubberBandStretcher;
        rb = std::make_unique<RB> ((size_t) rate, (size_t) nch,
                                   RB::OptionProcessRealTime | RB::OptionEngineFiner | RB::OptionFormantPreserved
                                   | RB::OptionPitchHighConsistency | RB::OptionChannelsTogether);
        rb->setMaxProcessSize ((size_t) jmax (1, maxBlock));
        pitch = std::make_unique<tn::FramePitch> (rate);
        window = pitch->size();
        hop = tn::hop * tn::spread (rate);
        history.assign ((size_t) window, 0.0f);
        frame.assign ((size_t) window, 0.0f);
        histPos = 0; sinceAnalysis = 0;
        currentShift = targetShift = 0;
        slack = jmax (256, maxBlock);
        fifoSize = 1 << 16;
        for (auto& f : fifo) f.assign ((size_t) fifoSize, 0.0f);
        fifoRead = 0; fifoCount = slack;            // the slack starts as silence
        fifoWrite = slack;
        scratch.setSize (nch, 1 << 14);

        // prime with the preferred pad; the start delay then becomes our (reported) latency
        const int pad = (int) rb->getPreferredStartPad();
        if (pad > 0)
        {
            AudioBuffer<float> z (nch, pad);
            z.clear();
            const float* p[2] = { z.getReadPointer (0), z.getReadPointer (jmin (1, nch - 1)) };
            rb->process (p, (size_t) pad, false);
        }
        latency = (int) rb->getStartDelay() + slack;
    }

    int getLatency() const { return latency; }

    void process (AudioBuffer<float>& b, const tn::Scale& scale, float amount, float speedMs) noexcept
    {
        if (rb == nullptr) return;
        const int n = b.getNumSamples();
        const int bch = b.getNumChannels();

        // track the pitch of the newest window every hop
        for (int i = 0; i < n; ++i)
        {
            float v = 0;
            for (int c = 0; c < bch; ++c) v += b.getSample (c, i);
            history[(size_t) histPos] = v / (float) jmax (1, bch);
            histPos = (histPos + 1) % window;
            if (++sinceAnalysis >= hop)
            {
                sinceAnalysis = 0;
                for (int k = 0; k < window; ++k) frame[(size_t) k] = history[(size_t) ((histPos + k) % window)];
                float level, midi, conf;
                pitch->analyse (frame.data(), level, midi, conf);
                targetShift = midi > 0 ? (float) ((scale.snap (midi) - midi) * amount) : targetShift * 0.5f;
            }
        }
        const float coeff = 1.0f - std::exp (-(float) n / (jmax (1.0f, speedMs) * 0.001f * (float) fs));
        currentShift += (targetShift - currentShift) * coeff;
        rb->setPitchScale (std::pow (2.0, (double) currentShift / 12.0));

        const float* in[2] = { b.getReadPointer (0), b.getReadPointer (jmin (1, bch - 1)) };
        rb->process (in, (size_t) n, false);

        // collect everything available into the FIFO
        for (int av = (int) rb->available(); av > 0; av = (int) rb->available())
        {
            const int take = jmin (av, scratch.getNumSamples(), fifoSize - fifoCount);
            if (take <= 0) break;
            float* out[2] = { scratch.getWritePointer (0), scratch.getWritePointer (jmin (1, nch - 1)) };
            const int got = (int) rb->retrieve (out, (size_t) take);
            for (int i = 0; i < got; ++i)
            {
                for (int c = 0; c < nch; ++c) fifo[(size_t) c][(size_t) fifoWrite] = scratch.getSample (c, i);
                fifoWrite = (fifoWrite + 1) % fifoSize;
            }
            fifoCount += got;
            if (got < take) break;
        }

        // play n samples from the FIFO
        const int play = jmin (n, fifoCount);
        for (int c = 0; c < bch; ++c)
        {
            auto& f = fifo[(size_t) jmin (c, nch - 1)];
            auto* dst = b.getWritePointer (c);
            for (int i = 0; i < play; ++i) dst[i] = f[(size_t) ((fifoRead + i) % fifoSize)];
            for (int i = play; i < n; ++i) dst[i] = 0.0f;
        }
        fifoRead = (fifoRead + play) % fifoSize;
        fifoCount -= play;
    }

private:
    std::unique_ptr<RubberBand::RubberBandStretcher> rb;
    std::unique_ptr<tn::FramePitch> pitch;
    double fs = 48000;
    int nch = 2, latency = 0, histPos = 0, sinceAnalysis = 0, slack = 512, window = tn::window, hop = tn::hop;
    std::vector<float> history, frame;
    float targetShift = 0, currentShift = 0;
    std::array<std::vector<float>, 2> fifo;
    int fifoSize = 0, fifoRead = 0, fifoWrite = 0, fifoCount = 0;
    AudioBuffer<float> scratch;
};

//==============================================================================
class NotesProcessor final : public AudioProcessor, private AudioProcessorARAExtension
{
public:
    NotesProcessor()
        : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", AudioChannelSet::stereo(), true)),
          params (*this, nullptr, "TonkoriNotes",
                  { std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key",
                        StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0),
                    std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", tn::Scale::types(), 1),
                    std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Amount", 0.0f, 100.0f, 100.0f),
                    std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Retune speed (ms)", NormalisableRange<float> (1.0f, 400.0f, 0.0f, 0.4f), 40.0f) })
    {}

    void prepareToPlay (double rate, int block) override
    {
        playing = false;
        if (isBoundToARA())
        {
            prepareToPlayForARA (rate, block, getMainBusNumOutputChannels(), getProcessingPrecision());
            setLatencySamples (0);
        }
        else
        {
            live.prepare (rate, jmax (1, getMainBusNumOutputChannels()), block);
            setLatencySamples (live.getLatency());
        }
    }

    void releaseResources() override { playing = false; if (isBoundToARA()) releaseResourcesForARA(); }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto o = l.getMainOutputChannelSet();
        return (o == AudioChannelSet::mono() || o == AudioChannelSet::stereo()) && l.getMainInputChannelSet() == o;
    }

    void processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi) override
    {
        ScopedNoDenormals nd;
        if (auto* ph = getPlayHead())
            if (auto p = ph->getPosition())
            {
                playing = p->getIsPlaying();
                songTime = p->getTimeInSeconds().orFallback (0.0);
                if (auto bpm = p->getBpm()) tempo = *bpm;
            }
        if (isBoundToARA())
        {
            if (! processBlockForARA (buffer, isRealtime(), getPlayHead())) processBlockBypassed (buffer, midi);
            return;
        }
        tn::Scale s;
        s.root = (int) params.getRawParameterValue ("key")->load();
        s.type = (int) params.getRawParameterValue ("scale")->load();
        live.process (buffer, s, params.getRawParameterValue ("amount")->load() / 100.0f, params.getRawParameterValue ("speed")->load());
    }

    using AudioProcessor::processBlock;

    const String getName() const override            { return "Tonkori Notes"; }
    bool acceptsMidi() const override                { return false; }
    bool producesMidi() const override               { return false; }
    double getTailLengthSeconds() const override     { double t; return getTailLengthSecondsForARA (t) ? t : 0.0; }
    int getNumPrograms() override                    { return 1; }
    int getCurrentProgram() override                 { return 0; }
    void setCurrentProgram (int) override            {}
    const String getProgramName (int) override       { return {}; }
    void changeProgramName (int, const String&) override {}

    void getStateInformation (MemoryBlock& d) override
    {
        if (auto x = params.copyState().createXml()) copyXmlToBinary (*x, d);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size)) params.replaceState (ValueTree::fromXml (*x));
    }

    bool hasEditor() const override                  { return true; }
    AudioProcessorEditor* createEditor() override;

    AudioProcessorARAExtension* getARAClientExtensions() override { return this; }

    AudioProcessorValueTreeState params;
    std::atomic<bool> playing { false };
    std::atomic<double> songTime { 0.0 }, tempo { 120.0 };

private:
    LiveCorrector live;
};

//==============================================================================
/** Over a view, when the edits it shows are not heard: why. */
static void paintProblem (Graphics& g, Rectangle<int> area, const String& problem)
{
    if (problem.isEmpty()) return;
    const auto strip = area.removeFromBottom (26);
    g.setColour (theme::panel);
    g.fillRect (strip);
    g.setColour (theme::text);
    g.setFont (theme::font (13.0f));
    g.drawFittedText ("The edits are not heard yet. " + problem + ". Free some space, then change a note.", strip.reduced (10, 0), Justification::centredLeft, 1);
}

/** The note view: piano roll with the notes of one audio modification. */
class NoteView final : public Component, private Timer
{
public:
    enum class Tool { pitchTime, drift, modulation, formant, gain, split };

    NoteView (NotesProcessor& p) : proc (p) { setWantsKeyboardFocus (true); startTimerHz (30); }

    void setTarget (NotesModification* m, ARAPlaybackRegion* r)
    {
        if (mod != nullptr) mod->onChange = nullptr;
        mod = m; region = r;
        selection.clear();
        undoStack.clear(); redoStack.clear();
        if (mod != nullptr)
        {
            mod->onChange = [this] { repaint(); };
            mod->getSource()->startAnalysis();          // (looked for in vain before, the disk full: once more)
            fitPitchRange();
        }
        repaint();
    }

    NotesModification* getTarget() const { return mod.get(); }

    Tool tool = Tool::pitchTime;
    bool snapToScale = true;
    std::function<void()> onSelectionChanged;

    // --- editing API used by the toolbar ---
    std::vector<int> selectedOrAll() const
    {
        if (! selection.empty()) return { selection.begin(), selection.end() };
        std::vector<int> all;
        if (mod != nullptr) for (int i = 0; i < (int) mod->getNotes().size(); ++i) all.push_back (i);
        return all;
    }

    void apply (const String& name, std::function<void (std::vector<tn::Note>&)> f)
    {
        if (mod == nullptr) return;
        auto n = mod->getNotes();
        undoStack.push_back ({ n, selection });
        redoStack.clear();
        f (n);
        mod->setNotes (std::move (n));
        lastAction = name;
    }

    void undo() { step (undoStack, redoStack); }
    void redo() { step (redoStack, undoStack); }

    /** Splits note i where it is drawn at `shown` seconds. The selection stays on its notes. */
    void split (int i, double shown)
    {
        if (mod == nullptr) return;
        auto a = mod->getAnalysis();
        const auto n = mod->getNotes();
        if (a == nullptr || i < 0 || i >= (int) n.size()) return;
        const auto [s, e] = shownAt (n)[(size_t) i];
        const auto& x = n[(size_t) i];
        const double t = x.start + (shown - s) * (x.end - x.start) / jmax (1.0e-6, e - s);
        if (auto tried = n; ! tn::splitNote (tried, a->analysis, (size_t) i, t)) return;
        apply ("Split", [a, i, t] (auto& v) { tn::splitNote (v, a->analysis, (size_t) i, t); });
        tn::followSplit (selection, i);
        if (onSelectionChanged) onSelectionChanged();
    }

    /** Merges note i with the next one. */
    void merge (int i)
    {
        if (mod == nullptr || i < 0 || i + 1 >= (int) mod->getNotes().size()) return;
        auto a = mod->getAnalysis();
        apply ("Merge", [a, i] (auto& v) { tn::mergeWithNext (v, a->analysis, (size_t) i); });
        tn::followMerge (selection, i);
        if (onSelectionChanged) onSelectionChanged();
    }

    /** Correct pitch, leaving alone the notes that are right already. */
    void correct (const std::vector<int>& which, double centre, double drift)
    {
        if (mod == nullptr) return;
        auto a = mod->getAnalysis();
        apply ("Correct pitch", [this, a, which, centre, drift] (auto& v) { tn::correctPitch (v, mod->scale, centre, drift, which, a != nullptr ? &a->analysis : nullptr); });
    }

    //==============================================================================
    void paintOverChildren (Graphics& g) override { if (mod != nullptr) paintProblem (g, getLocalBounds(), mod->getProblem()); }

    void paint (Graphics& g) override
    {
        g.fillAll (theme::bg);
        auto keys = getLocalBounds().removeFromLeft (keyWidth);
        if (mod == nullptr)
        {
            g.setColour (theme::dim);
            g.setFont (theme::font (15.0f));
            g.drawFittedText ("Select a clip edited with Tonkori Notes in your DAW.\nIts notes appear here once it has been analysed.",
                              getLocalBounds().reduced (20), Justification::centred, 3);
            return;
        }
        auto a = mod->getAnalysis();
        if (a == nullptr || ! a->ready)
        {
            g.setColour (theme::dim);
            g.setFont (theme::font (15.0f));
            const auto problem = a == nullptr ? mod->getSource()->problem : String();
            g.drawFittedText (problem.isNotEmpty() ? "The notes were not looked for. " + problem + ". Free some space, then open the clip in Tonkori Notes again."
                                                   : "Analysing notes... " + String ((int) ((a ? a->progress.load() : 0.0f) * 100.0f)) + " %",
                              getLocalBounds().reduced (20), Justification::centred, problem.isNotEmpty() ? 3 : 1);
            return;
        }

        const auto scaleSteps = mod->scale.steps();
        // rows
        for (int m = (int) std::floor (lowPitch); m <= (int) std::ceil (highPitch); ++m)
        {
            const float y0 = pitchToY (m + 0.5), y1 = pitchToY (m - 0.5);
            const int pc = ((m - mod->scale.root) % 12 + 12) % 12;
            const bool inScale = std::find (scaleSteps.begin(), scaleSteps.end(), pc) != scaleSteps.end();
            g.setColour (inScale && mod->scale.type != 0 ? theme::scaleRow : theme::bg);
            g.fillRect ((float) keyWidth, y0, (float) getWidth() - keyWidth, y1 - y0);
            g.setColour (m % 12 == 0 ? theme::gridStrong : theme::grid);
            g.drawHorizontalLine ((int) y1, (float) keyWidth, (float) getWidth());
            // keyboard
            const bool black = (pc + mod->scale.root) % 12 == 1 || (m % 12 == 1 || m % 12 == 3 || m % 12 == 6 || m % 12 == 8 || m % 12 == 10);
            juce::ignoreUnused (black);
            const int k = ((m % 12) + 12) % 12;
            const bool isBlack = k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
            g.setColour (isBlack ? theme::black : Colour (0xffd9dde2));
            g.fillRect (Rectangle<float> ((float) keys.getX(), y0, (float) keys.getWidth() - 1, y1 - y0).reduced (0, 0.5f));
            if (k == 0 && y1 - y0 > 7)
            {
                g.setColour (Colour (0xff15181d));
                g.setFont (theme::font (jmin (11.0f, y1 - y0)));
                g.drawText (tn::noteName (m), keys.withY ((int) y0).withHeight ((int) (y1 - y0)).reduced (3, 0), Justification::centredRight);
            }
        }
        // time grid: seconds
        g.setColour (theme::grid);
        const double step = timeStep();
        for (double t = std::ceil (viewStart / step) * step; t < viewStart + viewLength; t += step)
        {
            const float x = timeToX (t);
            g.drawVerticalLine ((int) x, 0.0f, (float) getHeight());
            g.setColour (theme::faint);
            g.setFont (theme::font (10.0f));
            g.drawText (tonkori::numbers::fixed (t, step < 0.5 ? 2 : (step < 1 ? 1 : 0)) + " s", (int) x + 3, 2, 50, 12, Justification::centredLeft);
            g.setColour (theme::grid);
        }

        // notes
        const auto notes = mod->getNotes();
        const auto at = shownAt (notes);
        const auto& an = a->analysis;
        std::vector<float> drift, modc;
        for (int i = 0; i < (int) notes.size(); ++i)
        {
            const auto& n = notes[(size_t) i];
            const bool sel = selection.count (i) > 0;
            const auto [from, to] = at[(size_t) i];
            const float x0 = timeToX (from), x1 = timeToX (to);
            if (x1 < keyWidth || x0 > getWidth()) continue;
            const float yc = pitchToY (n.editedCentre());
            const float rowH = pitchToY (0) - pitchToY (1);
            // blob: height follows the level
            Path blob;
            const int f0 = n.firstFrame, f1 = n.lastFrame;
            const double stretch = (to - from) / jmax (1e-6, n.end - n.start);
            blob.startNewSubPath (x0, yc);
            for (int f = f0; f <= f1; ++f)
            {
                const double t = from + (an.frameTime (f) - n.start) * stretch;
                const float lv = jlimit (0.15f, 1.0f, (an.frames[(size_t) f].levelDb + 60.0f) / 50.0f);
                blob.lineTo (timeToX (t), yc - lv * rowH * 0.5f);
            }
            for (int f = f1; f >= f0; --f)
            {
                const double t = from + (an.frameTime (f) - n.start) * stretch;
                const float lv = jlimit (0.15f, 1.0f, (an.frames[(size_t) f].levelDb + 60.0f) / 50.0f);
                blob.lineTo (timeToX (t), yc + lv * rowH * 0.5f);
            }
            blob.closeSubPath();
            const auto col = sel ? theme::selected : (n.edited() ? theme::noteEdited : theme::note);
            g.setColour (col.withAlpha (sel ? 0.85f : 0.65f));
            g.fillPath (blob);
            g.setColour (col);
            g.strokePath (blob, PathStrokeType (1.0f));

            // pitch curve, as it will sound
            tn::decompose (an, n, drift, modc);
            Path curve;
            bool started = false;
            for (int f = f0; f <= f1; ++f)
            {
                if (an.frames[(size_t) f].midi <= 0) { started = false; continue; }
                const auto k = (size_t) (f - f0);
                const double p = n.editedCentre() + n.driftAmount * drift[k] + n.modulationAmount * modc[k];
                const double t = from + (an.frameTime (f) - n.start) * stretch;
                if (! started) { curve.startNewSubPath (timeToX (t), pitchToY (p)); started = true; }
                else curve.lineTo (timeToX (t), pitchToY (p));
            }
            g.setColour (theme::curve.withAlpha (0.8f));
            g.strokePath (curve, PathStrokeType (1.2f));

            // label
            if (x1 - x0 > 28 && rowH > 9)
            {
                g.setColour (Colour (0xff15181d));
                g.setFont (theme::font (jmin (11.0f, rowH * 0.8f), true));
                const double cents = (n.editedCentre() - std::round (n.editedCentre())) * 100.0;
                g.drawText (tn::noteName (n.editedCentre()) + (std::abs (cents) >= 5 ? (cents > 0 ? " +" : " ") + String ((int) std::round (cents)) : String()),
                            Rectangle<float> (x0 + 3, yc - rowH * 0.5f, x1 - x0 - 4, rowH), Justification::centredLeft, false);
            }
        }

        // marquee
        if (! marquee.isEmpty())
        {
            g.setColour (theme::selected.withAlpha (0.12f));
            g.fillRect (marquee);
            g.setColour (theme::selected.withAlpha (0.6f));
            g.drawRect (marquee, 1.0f);
        }

        // playhead (song time -> source time through the region)
        if (region != nullptr && proc.playing)
        {
            const double t = proc.songTime.load() - region->getStartInPlaybackTime() + region->getStartInAudioModificationTime();
            g.setColour (theme::playhead);
            g.drawVerticalLine ((int) timeToX (t), 0.0f, (float) getHeight());
        }
        if (mod->isRendering())
        {
            g.setColour (theme::dim);
            g.setFont (theme::font (11.0f));
            g.drawText ("rendering...", getWidth() - 100, getHeight() - 18, 94, 14, Justification::centredRight);
        }
    }

    //==============================================================================
    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (mod == nullptr || e.x < keyWidth) return;
        const int hit = noteAt (e.position);
        dragNote = hit;
        dragStart = e.position;
        dragStartNotes = mod->getNotes();
        dragStartAt = shownAt (dragStartNotes);
        dragEdge = 0;
        if (e.mods.isPopupMenu()) { showContextMenu (hit); return; }
        if (hit < 0)
        {
            if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) selection.clear();
            marqueeStart = e.position;
            if (onSelectionChanged) onSelectionChanged();
            repaint();
            return;
        }
        if (e.mods.isShiftDown() || e.mods.isCommandDown())
        {
            if (selection.count (hit)) selection.erase (hit); else selection.insert (hit);
        }
        else if (! selection.count (hit)) { selection.clear(); selection.insert (hit); }
        const auto [from, to] = dragStartAt[(size_t) hit];
        if (std::abs (e.position.x - timeToX (to)) < 6) dragEdge = 2;
        else if (std::abs (e.position.x - timeToX (from)) < 6) dragEdge = 1;
        if (tool == Tool::split)
        {
            split (hit, xToTime (e.position.x));
            dragNote = -1;
        }
        if (onSelectionChanged) onSelectionChanged();
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (mod == nullptr) return;
        if (dragNote < 0)
        {
            marquee = Rectangle<float> (marqueeStart, e.position);
            selection.clear();
            const auto notes = mod->getNotes();
            const auto at = shownAt (notes);
            for (int i = 0; i < (int) notes.size(); ++i)
            {
                const auto& n = notes[(size_t) i];
                const auto [from, to] = at[(size_t) i];
                Rectangle<float> r (timeToX (from), pitchToY (n.editedCentre() + 0.5), timeToX (to) - timeToX (from),
                                    pitchToY (n.editedCentre() - 0.5) - pitchToY (n.editedCentre() + 0.5));
                if (r.intersects (marquee)) selection.insert (i);
            }
            if (onSelectionChanged) onSelectionChanged();
            repaint();
            return;
        }
        const float dx = e.position.x - dragStart.x, dy = e.position.y - dragStart.y;
        auto n = dragStartNotes;
        const double dt = dx / pxPerSecond();
        const double dp = -dy / rowHeight();
        for (int i : selection)
        {
            if (i >= (int) n.size()) continue;
            auto& x = n[(size_t) i];
            const auto [from, to] = dragStartAt[(size_t) i];                // it is moved from where it sounds
            switch (tool)
            {
                case Tool::pitchTime:
                    if (dragEdge == 2)      { x.newStart = from; x.newEnd = jmax (from + 0.03, to + dt); }
                    else if (dragEdge == 1) { x.newEnd = to; x.newStart = jmax (0.0, jmin (to - 0.03, from + dt)); }
                    else
                    {
                        // vertical: pitch (semitone or scale steps; Opt = free cents); horizontal: timing (Shift locks pitch)
                        if (! e.mods.isShiftDown())
                        {
                            double target = x.editedCentre() + dp;
                            if (! e.mods.isAltDown()) target = snapToScale ? mod->scale.snap (target) : std::round (target);
                            if (std::abs (dp) > 0.25 || e.mods.isAltDown()) x.pitchOffset = target - x.centre;
                        }
                        if (std::abs (dx) > 4 && ! e.mods.isCommandDown())
                        {
                            x.newStart = jmax (0.0, from + dt);
                            x.newEnd = x.newStart + (to - from);
                        }
                    }
                    break;
                case Tool::drift:      x.driftAmount = jlimit (0.0, 2.0, x.driftAmount - dy / 100.0); break;
                case Tool::modulation: x.modulationAmount = jlimit (0.0, 2.0, x.modulationAmount - dy / 100.0); break;
                case Tool::formant:    x.formantShift = jlimit (-12.0, 12.0, x.formantShift - dy / 20.0); break;
                case Tool::gain:       x.gainDb = jlimit (-36.0, 12.0, x.gainDb - dy / 6.0); break;
                case Tool::split:      break;
            }
        }
        dragPreview = n;
        { const ScopedLock sl (mod->editLock); mod->notes = n; }   // live preview, rendered on release
        repaint();
    }

    void mouseUp (const MouseEvent&) override
    {
        marquee = {};
        if (mod != nullptr && dragNote >= 0 && ! dragPreview.empty())
        {
            undoStack.push_back ({ dragStartNotes, selection });
            redoStack.clear();
            // what is kept is where they came to be, not where the mouse went
            const auto at = shownAt (dragPreview);
            for (int i : selection)
                if (i < (int) dragPreview.size() && dragPreview[(size_t) i].timeEdited())
                {
                    dragPreview[(size_t) i].newStart = at[(size_t) i].first;
                    dragPreview[(size_t) i].newEnd = at[(size_t) i].second;
                }
            mod->setNotes (dragPreview);
        }
        dragPreview.clear();
        dragNote = -1;
        repaint();
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (mod == nullptr) return;
        const int hit = noteAt (e.position);
        if (hit < 0) return;
        split (hit, xToTime (e.position.x));
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown())
        {
            const double anchor = xToTime (e.position.x);
            const double f = w.deltaY > 0 ? 0.8 : 1.25;
            viewLength = jlimit (0.2, 3600.0, viewLength * f);
            viewStart = jmax (0.0, anchor - (e.position.x - keyWidth) / (getWidth() - keyWidth) * viewLength);
        }
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            viewStart = jmax (0.0, viewStart - (w.deltaX != 0 ? w.deltaX : w.deltaY) * viewLength * 0.5);
        else
        {
            const double d = w.deltaY * (highPitch - lowPitch) * 0.3;
            lowPitch += d; highPitch += d;
        }
        repaint();
    }

    void mouseMagnify (const MouseEvent& e, float scale) override
    {
        const double anchor = xToTime (e.position.x);
        viewLength = jlimit (0.2, 3600.0, viewLength / scale);
        viewStart = jmax (0.0, anchor - (e.position.x - keyWidth) / (getWidth() - keyWidth) * viewLength);
        repaint();
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (mod == nullptr) return false;
        const auto sel = selectedOrAll();
        if (k == KeyPress::upKey || k == KeyPress::downKey)
        {
            const double d = (k == KeyPress::upKey ? 1.0 : -1.0) * (k.getModifiers().isShiftDown() ? 12.0 : 1.0);
            apply ("Transpose", [sel, d] (auto& v) { for (int i : sel) v[(size_t) i].pitchOffset += d; });
            return true;
        }
        if (k == KeyPress ('a', ModifierKeys::commandModifier, 0)) { selection.clear(); for (int i = 0; i < (int) mod->getNotes().size(); ++i) selection.insert (i); repaint(); return true; }
        if (k == KeyPress ('z', ModifierKeys::commandModifier, 0)) { undo(); return true; }
        if (k == KeyPress ('z', ModifierKeys::commandModifier | ModifierKeys::shiftModifier, 0)) { redo(); return true; }
        if (k == KeyPress::backspaceKey || k == KeyPress::deleteKey)
        {
            apply ("Reset", [sel] (auto& v) { for (int i : sel) v[(size_t) i].resetEdits(); });
            return true;
        }
        if (k == KeyPress ('m') && sel.size() >= 1)
        {
            merge (sel.front());
            return true;
        }
        return false;
    }

    void showContextMenu (int hit)
    {
        if (hit >= 0 && ! selection.count (hit)) { selection.clear(); selection.insert (hit); }
        const auto sel = selectedOrAll();
        auto a = mod->getAnalysis();
        PopupMenu m;
        m.addSectionHeader (selection.empty() ? "All notes" : String ((int) selection.size()) + " note(s)");
        m.addItem ("Correct pitch to the scale", [this, sel] { correct (sel, 1.0, 0.5); });
        m.addItem ("Straighten drift", [this, sel] { apply ("Straighten", [sel] (auto& v) { for (int i : sel) v[(size_t) i].driftAmount = 0; }); });
        m.addItem ("Remove vibrato", [this, sel] { apply ("Vibrato", [sel] (auto& v) { for (int i : sel) v[(size_t) i].modulationAmount = 0; }); });
        m.addItem ("Up an octave", [this, sel] { apply ("Octave", [sel] (auto& v) { for (int i : sel) v[(size_t) i].pitchOffset += 12; }); });
        m.addItem ("Down an octave", [this, sel] { apply ("Octave", [sel] (auto& v) { for (int i : sel) v[(size_t) i].pitchOffset -= 12; }); });
        m.addSeparator();
        if (hit >= 0)
            m.addItem ("Merge with next note", [this, hit] { merge (hit); });
        m.addItem ("Reset edits", [this, sel] { apply ("Reset", [sel] (auto& v) { for (int i : sel) v[(size_t) i].resetEdits(); }); });
        m.addItem ("Detect notes again (discards edits)", [this, a] { apply ("Detect", [a] (auto& v) { v = a->detected; }); selection.clear(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    void fitPitchRange()
    {
        if (mod == nullptr) return;
        const auto n = mod->getNotes();
        if (n.empty()) { lowPitch = 48; highPitch = 72; return; }
        double lo = 127, hi = 0, end = 0;
        for (auto& x : n) { lo = jmin (lo, x.editedCentre()); hi = jmax (hi, x.editedCentre()); end = jmax (end, x.end); }
        for (auto& [from, to] : shownAt (n)) end = jmax (end, to);
        lowPitch = lo - 4; highPitch = hi + 4;
        viewStart = 0; viewLength = jmax (2.0, end + 0.5);
    }

private:
    NotesProcessor& proc;
    WeakReference<NotesModification> mod;
    ARAPlaybackRegion* region = nullptr;
    std::set<int> selection;
    using Step = std::pair<std::vector<tn::Note>, std::set<int>>;          // the notes, and which were selected
    std::vector<Step> undoStack, redoStack;
    std::vector<tn::Note> dragStartNotes, dragPreview;
    std::vector<std::pair<double, double>> dragStartAt;
    String lastAction;
    int dragNote = -1, dragEdge = 0;
    Point<float> dragStart, marqueeStart;
    Rectangle<float> marquee;
    static constexpr int keyWidth = 44;
    double viewStart = 0, viewLength = 10, lowPitch = 48, highPitch = 72;

    void step (std::vector<Step>& from, std::vector<Step>& to)
    {
        if (mod == nullptr || from.empty()) return;
        to.push_back ({ mod->getNotes(), selection });
        auto s = std::move (from.back());
        from.pop_back();
        selection = std::move (s.second);
        mod->setNotes (std::move (s.first));
        if (onSelectionChanged) onSelectionChanged();
    }

    /** Where each note sounds: where it is drawn, and where the mouse finds it. */
    std::vector<std::pair<double, double>> shownAt (const std::vector<tn::Note>& n) const
    {
        const auto a = mod != nullptr ? mod->getAnalysis() : nullptr;
        return tn::placed (n, a != nullptr && a->ready ? (double) a->analysis.numSamples / a->analysis.sampleRate : 0.0);
    }

    void timerCallback() override { if (proc.playing || (mod != nullptr && (mod->isRendering() || (mod->getAnalysis() == nullptr || ! mod->getAnalysis()->ready)))) repaint(); }

    double pxPerSecond() const   { return (getWidth() - keyWidth) / viewLength; }
    float rowHeight() const      { return (float) getHeight() / (float) (highPitch - lowPitch); }
    float timeToX (double t) const   { return (float) (keyWidth + (t - viewStart) * pxPerSecond()); }
    double xToTime (float x) const   { return viewStart + (x - keyWidth) / pxPerSecond(); }
    float pitchToY (double p) const  { return (float) ((highPitch - p) * rowHeight()); }
    double timeStep() const
    {
        for (double s : { 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0 }) if (s * pxPerSecond() > 70) return s;
        return 120.0;
    }

    int noteAt (Point<float> p) const
    {
        if (mod == nullptr) return -1;
        const auto n = mod->getNotes();
        const auto at = shownAt (n);
        for (int i = (int) n.size() - 1; i >= 0; --i)
        {
            const auto& x = n[(size_t) i];
            const float x0 = timeToX (at[(size_t) i].first), x1 = timeToX (at[(size_t) i].second);
            const float y0 = pitchToY (x.editedCentre() + 0.6), y1 = pitchToY (x.editedCentre() - 0.6);
            if (p.x >= x0 - 3 && p.x <= x1 + 3 && p.y >= y0 && p.y <= y1) return i;
        }
        return -1;
    }
};

//==============================================================================
/** The polyphonic view: every note of every voice (in the stems' layers when found), each movable, mutable and
    recolourable inside the sound it sits in; its harmonics drawn above it. */
namespace layerColours
{
    inline Colour forName (const String& n)
    {
        const auto s = n.toLowerCase();
        if (s.contains ("drum"))   return Colour (0xffc9774f);   // terracotta
        if (s.contains ("bass"))   return Colour (0xff5f8fd9);   // deep blue
        if (s.contains ("vocal"))  return Colour (0xffd96a7a);   // rose
        if (s.contains ("guitar")) return Colour (0xff8fbf6a);   // moss
        if (s.contains ("piano"))  return Colour (0xffb69be0);   // lavender
        if (s.contains ("other"))  return Colour (0xff6fc1b8);   // teal
        return theme::note;                                       // the mix: Tonkori ochre
    }
}

/** The harmonics of one note: their measured levels, and a level change per harmonic (its colour). */
class HarmonicPanel final : public Component
{
public:
    std::function<void (std::array<float, pl::maxHarm>, float, bool)> onEdit;    // harmonics dB, note gain, final (for undo)

    HarmonicPanel()
    {
        gain.setSliderStyle (Slider::LinearBar);
        gain.setRange (-24.0, 12.0, 0.1);
        gain.setTextValueSuffix (" dB");
        gain.setDoubleClickReturnValue (true, 0.0);
        gain.setTooltip ("The note's level, inside the sound (double-click: back to 0)");
        gain.onValueChange = [this] { if (! loading && onEdit) onEdit (harm, (float) gain.getValue(), false); };
        gain.onDragEnd = [this] { if (onEdit) onEdit (harm, (float) gain.getValue(), true); };
        addAndMakeVisible (gain);
        reset.onClick = [this] { harm = {}; if (onEdit) onEdit (harm, (float) gain.getValue(), true); repaint(); };
        reset.setTooltip ("Every harmonic back to its own level");
        addAndMakeVisible (reset);
    }

    void show (const pl::PolyNote& n, const String& layerName)
    {
        loading = true;
        title = tn::noteName (n.pitch + n.shift) + (std::abs (n.shift - std::round (n.shift)) > 0.01 ? " (" + tonkori::numbers::whole (n.shift * 100.0) + " ct)" : String())
                + "  " + layerName;
        harm = n.harmDb;
        gain.setValue (n.gainDb, dontSendNotification);
        measured.fill (-90.0f);
        for (int h = 0; h < pl::maxHarm; ++h)
        {
            double e = 0;
            for (auto& a : n.amp) e += (double) a[(size_t) h] * a[(size_t) h];
            measured[(size_t) h] = (float) (10.0 * std::log10 (e / (double) std::max<size_t> (1, n.amp.size()) + 1e-20));
        }
        const float top = *std::max_element (measured.begin(), measured.end());
        for (auto& m : measured) m -= top;
        colour = layerColours::forName (layerName);
        loading = false;
        repaint();
    }

    void paint (Graphics& g) override
    {
        g.fillAll (theme::panel);
        g.setColour (theme::gridStrong);
        g.drawVerticalLine (0, 0.0f, (float) getHeight());
        g.setColour (theme::text);
        g.setFont (theme::font (14.0f, true));
        g.drawText (title, 12, 8, getWidth() - 24, 20, Justification::centredLeft);
        g.setColour (theme::dim);
        g.setFont (theme::font (11.0f));
        g.drawText ("Harmonics: drag a bar to change it (its colour); double-click: back", 12, 28, getWidth() - 24, 14, Justification::centredLeft);
        const auto area = bars();
        const float w = area.getWidth() / (float) pl::maxHarm;
        // 0 dB line of the edits
        g.setColour (theme::grid);
        g.drawHorizontalLine ((int) yOfEdit (0.0f), area.getX(), area.getRight());
        for (int h = 0; h < pl::maxHarm; ++h)
        {
            const float x = area.getX() + h * w;
            // what the harmonic measures (faint), and where the edit takes it
            const float lvl = jlimit (-60.0f, 0.0f, measured[(size_t) h]);
            const float hMeasured = (lvl + 60.0f) / 60.0f * area.getHeight() * 0.9f;
            g.setColour (colour.withAlpha (0.28f));
            g.fillRect (x + 1.0f, area.getBottom() - hMeasured, w - 2.0f, hMeasured);
            const float lvlEdited = jlimit (-60.0f, 12.0f, measured[(size_t) h] + harm[(size_t) h]);
            const float hEdited = (lvlEdited + 60.0f) / 60.0f * area.getHeight() * 0.9f;
            g.setColour (std::abs (harm[(size_t) h]) > 0.05f ? theme::noteEdited : colour);
            g.fillRect (x + 1.0f, area.getBottom() - hEdited, w - 2.0f, 2.0f);
            if (h % 4 == 0 || h == 0)
            {
                g.setColour (theme::faint);
                g.setFont (theme::font (9.5f));
                g.drawText (String (h + 1), (int) x, (int) area.getBottom() + 2, (int) w * 2, 12, Justification::centredLeft);
            }
        }
    }

    void resized() override
    {
        gain.setBounds (12, getHeight() - 64, getWidth() - 24, 22);
        reset.setBounds (12, getHeight() - 34, 140, 24);
    }

    void mouseDown (const MouseEvent& e) override { editAt (e, false); }
    void mouseDrag (const MouseEvent& e) override { editAt (e, false); }
    void mouseUp (const MouseEvent& e) override   { if (bars().contains (e.position)) { if (onEdit) onEdit (harm, (float) gain.getValue(), true); } }
    void mouseDoubleClick (const MouseEvent& e) override
    {
        if (const int h = barAt (e.position.x); h >= 0) { harm[(size_t) h] = 0.0f; if (onEdit) onEdit (harm, (float) gain.getValue(), true); repaint(); }
    }

private:
    Slider gain;
    TextButton reset { "Reset harmonics" };
    String title;
    std::array<float, pl::maxHarm> harm {}, measured {};
    Colour colour = theme::note;
    bool loading = false;

    Rectangle<float> bars() const { return { 12.0f, 54.0f, (float) getWidth() - 24.0f, (float) getHeight() - 140.0f }; }
    float yOfEdit (float db) const { const auto a = bars(); return a.getBottom() - (db + 60.0f) / 60.0f * a.getHeight() * 0.9f; }
    int barAt (float x) const
    {
        const auto a = bars();
        if (x < a.getX() || x >= a.getRight()) return -1;
        return jlimit (0, pl::maxHarm - 1, (int) ((x - a.getX()) / (a.getWidth() / (float) pl::maxHarm)));
    }
    void editAt (const MouseEvent& e, bool)
    {
        const auto a = bars();
        if (! a.contains (e.position) && ! e.mouseWasDraggedSinceMouseDown()) return;
        const int h = barAt (e.position.x);
        if (h < 0) return;
        // the bar's top goes where the mouse is: the edit is that level minus what the harmonic measures
        const float want = jlimit (-60.0f, 12.0f, (a.getBottom() - e.position.y) / (a.getHeight() * 0.9f) * 60.0f - 60.0f);
        harm[(size_t) h] = jlimit (-24.0f, 12.0f, want - measured[(size_t) h]);
        if (onEdit) onEdit (harm, (float) gain.getValue(), false);
        repaint();
    }
};

class PolyView final : public Component, private Timer
{
public:
    explicit PolyView (NotesProcessor& p) : proc (p)
    {
        setWantsKeyboardFocus (true);
        startTimerHz (20);
        panel.onEdit = [this] (std::array<float, pl::maxHarm> h, float gain, bool final)
        {
            if (mod == nullptr || selection.size() != 1) return;
            auto p = mod->getPoly();
            const int i = *selection.begin();
            if (i >= (int) p.notes.size()) return;
            if (! editing) { pushUndo(); editing = true; }
            p.notes[(size_t) i].harmDb = h;
            p.notes[(size_t) i].gainDb = gain;
            mod->setPoly (std::move (p));
            if (final) editing = false;
        };
        addChildComponent (panel);
    }

    void setTarget (NotesModification* m)
    {
        mod = m;
        selection.clear();
        undoStack.clear(); redoStack.clear();
        fitted = false;
        updatePanel();
        repaint();
    }

    bool showHarmonics = true;
    std::function<void (const String&)> onStatus;

    void undo() { step (undoStack, redoStack); }
    void redo() { step (redoStack, undoStack); }
    void resetAll()
    {
        if (mod == nullptr) return;
        pushUndo();
        auto p = mod->getPoly();
        p.reset();
        mod->setPoly (std::move (p));
        updatePanel();
    }

    void paintOverChildren (Graphics& g) override { if (mod != nullptr) paintProblem (g, getLocalBounds(), mod->getProblem()); }

    void paint (Graphics& g) override
    {
        g.fillAll (theme::bg);
        if (mod == nullptr)
        {
            g.setColour (theme::dim);
            g.setFont (theme::font (15.0f));
            g.drawFittedText ("Select a clip edited with Tonkori Notes in your DAW.", getLocalBounds().reduced (20), Justification::centred, 2);
            return;
        }
        const auto a = mod->getAnalysis();
        const auto v = mod->getVoices();
        if (a == nullptr || v == nullptr)
        {
            g.setColour (theme::dim);
            g.setFont (theme::font (15.0f));
            const auto* asked = a != nullptr ? &a->every[mod->polyLayers ? 1 : 0] : nullptr;
            const float p = asked != nullptr ? asked->progress.load() : 0.0f;
            g.drawFittedText (String (asked != nullptr && asked->running && p < 0.8f && mod->polyLayers ? "Separating the layers (stems)... " : "Finding every note... ")
                              + String ((int) (p * 100.0f)) + " %", getLocalBounds(), Justification::centred, 1);
            return;
        }
        if (! fitted) fit();
        const auto edits = mod->getPoly();
        const auto& notes = edits.notes;
        const auto& gains = edits.gains;
        const auto area = noteArea();

        // rows and keys
        for (int m = (int) std::floor (lowPitch); m <= (int) std::ceil (highPitch); ++m)
        {
            const float y0 = pitchToY (m + 0.5), y1 = pitchToY (m - 0.5);
            if (y1 < area.getY() || y0 > area.getBottom()) continue;
            const int k = ((m % 12) + 12) % 12;
            const bool isBlack = k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
            g.setColour (isBlack ? theme::bg.darker (0.15f) : theme::bg);
            g.fillRect ((float) area.getX(), y0, (float) area.getWidth(), y1 - y0);
            g.setColour (k == 0 ? theme::gridStrong : theme::grid);
            g.drawHorizontalLine ((int) y1, (float) area.getX(), (float) area.getRight());
            g.setColour (isBlack ? theme::black : Colour (0xffd9dde2));
            g.fillRect (Rectangle<float> (0.0f, y0, (float) keyWidth - 1.0f, y1 - y0).reduced (0, 0.5f));
            if (k == 0 && y1 - y0 > 7)
            {
                g.setColour (Colour (0xff15181d));
                g.setFont (theme::font (jmin (11.0f, y1 - y0)));
                g.drawText (tn::noteName (m), Rectangle<float> (0.0f, y0, (float) keyWidth - 4.0f, y1 - y0), Justification::centredRight);
            }
        }
        // time grid
        for (double t = std::ceil (viewStart / timeStep()) * timeStep(); t < viewStart + viewLength; t += timeStep())
        {
            const float x = timeToX (t);
            g.setColour (theme::grid);
            g.drawVerticalLine ((int) x, (float) area.getY(), (float) area.getBottom());
            g.setColour (theme::faint);
            g.setFont (theme::font (10.0f));
            g.drawText (String (t, timeStep() < 0.5 ? 2 : 1) + " s", (int) x + 3, area.getY() + 2, 50, 12, Justification::centredLeft);
        }

        // the notes: quiet ones faint, loud ones full; harmonics above them as thin lines (their timbre at a glance)
        double loudest = -120.0;
        for (auto& n : notes) loudest = jmax (loudest, n.meanLevelDb());
        const float rowH = rowHeight();
        g.saveState();
        g.reduceClipRegion (area);
        for (int i = 0; i < (int) notes.size(); ++i)
        {
            const auto& n = notes[(size_t) i];
            if (n.layer < (int) hidden.size() && hidden[(size_t) n.layer]) continue;
            const float x0 = timeToX (n.start), x1 = timeToX (n.end);
            if (x1 < area.getX() || x0 > area.getRight()) continue;
            const bool sel = selection.count (i) > 0;
            const double shown = n.pitch + n.shift + (sel && dragging ? dragShift : 0.0);
            const auto col = layerColours::forName (n.layer < v->names.size() ? v->names[n.layer] : String());
            const float level = (float) jlimit (0.0, 1.0, 1.0 + (n.meanLevelDb() - loudest) / 48.0);
            const bool layerMuted = n.layer < (int) gains.size() && gains[(size_t) n.layer] <= -99.0f;
            if ((showHarmonics || sel) && ! n.muted)
            {
                // harmonics 2..12, each a hairline at its own pitch, as strong as it is
                for (int h = 2; h <= 12; ++h)
                {
                    double e1 = 0, eh = 0;
                    for (auto& am : n.amp) { e1 += (double) am[0] * am[0]; eh += (double) am[(size_t) h - 1] * am[(size_t) h - 1]; }
                    const float rel = (float) jlimit (0.0, 1.0, std::sqrt (eh / (e1 + 1e-20)));
                    if (rel < 0.03f) continue;
                    const float y = pitchToY (shown + 12.0 * std::log2 ((double) h));
                    g.setColour (col.withAlpha ((sel ? 0.9f : 0.6f) * std::sqrt (rel) * (layerMuted ? 0.3f : 1.0f)));
                    g.drawLine (x0, y, x1, y, sel ? 1.6f : 1.2f);
                }
            }
            if (sel && dragging && std::abs (dragShift) > 0.01)
            {
                // where it was
                g.setColour (col.withAlpha (0.35f));
                g.drawRoundedRectangle (Rectangle<float> (x0, pitchToY (n.pitch + n.shift + 0.4), jmax (3.0f, x1 - x0), rowH * 0.8f), 3.0f, 1.0f);
            }
            const auto r = Rectangle<float> (x0, pitchToY (shown + 0.4), jmax (3.0f, x1 - x0), rowH * 0.8f);
            if (n.muted || layerMuted)
            {
                g.setColour (col.withAlpha (0.6f));
                g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.0f);
            }
            else
            {
                g.setColour (col.withAlpha (0.25f + 0.7f * level));
                g.fillRoundedRectangle (r, 3.0f);
                // the fundamental's own movement (vibrato, slides), as a line through the note
                if (r.getHeight() > 6 && n.f0.size() > 1)
                {
                    Path p;
                    const auto& an = v->poly[(size_t) jmin ((int) v->poly.size() - 1, n.layer)];
                    for (size_t f = 0; f < n.f0.size(); ++f)
                    {
                        const float x = timeToX (an.frameTime (n.firstFrame + (int) f));
                        const double cents = 1200.0 * std::log2 (n.f0[f] / tn::midiToHz (n.pitch));
                        const float y = pitchToY (shown + jlimit (-0.5, 0.5, cents / 100.0));
                        if (f == 0) p.startNewSubPath (jlimit (x0, x1, x), y); else p.lineTo (jlimit (x0, x1, x), y);
                    }
                    g.setColour (Colours::black.withAlpha (0.35f));
                    g.strokePath (p, PathStrokeType (1.0f));
                }
            }
            if (n.edited())
            {
                g.setColour (theme::noteEdited);
                g.drawRoundedRectangle (r.expanded (0.5f), 3.0f, 1.2f);
            }
            if (sel)
            {
                g.setColour (theme::selected);
                g.drawRoundedRectangle (r.expanded (1.5f), 3.5f, 1.6f);
            }
        }
        if (! marquee.isEmpty())
        {
            g.setColour (theme::selected.withAlpha (0.12f));
            g.fillRect (marquee);
            g.setColour (theme::selected.withAlpha (0.5f));
            g.drawRect (marquee, 1.0f);
        }
        g.restoreState();

        // the layers: a chip each (click: show / hide; the M: mute it in the clip)
        g.setColour (theme::panel);
        g.fillRect (layerRow());
        for (int l = 0; l < v->names.size(); ++l)
        {
            const auto chip = chipBounds (l);
            const auto col = layerColours::forName (v->names[l]);
            const bool off = l < (int) hidden.size() && hidden[(size_t) l];
            const bool muted = l < (int) gains.size() && gains[(size_t) l] <= -99.0f;
            g.setColour (off ? theme::bg : col.withAlpha (0.22f));
            g.fillRoundedRectangle (chip, 4.0f);
            g.setColour (col.withAlpha (off ? 0.4f : 1.0f));
            g.fillEllipse (chip.getX() + 8.0f, chip.getCentreY() - 4.0f, 8.0f, 8.0f);
            g.setColour (off ? theme::faint : theme::text);
            g.setFont (theme::font (12.0f));
            int count = 0;
            for (auto& n : notes) count += n.layer == l;
            g.drawText (v->names[l] + "  " + String (count), chip.withTrimmedLeft (22.0f).withTrimmedRight (22.0f), Justification::centredLeft);
            const auto m = muteBounds (l);
            g.setColour (muted ? theme::playhead : theme::faint);
            g.drawRoundedRectangle (m, 2.0f, 1.0f);
            g.drawText ("M", m, Justification::centred);
        }
        if (! v->inLayers && mod->polyLayers)
        {
            g.setColour (theme::faint);
            g.setFont (theme::font (11.0f));
            g.drawText ("No stem models on this Mac: in Tonkori DAW, Separate Stems fetches them once. Showing the mix as one layer.",
                        layerRow().withTrimmedLeft ((int) chipBounds (v->names.size()).getX()).reduced (6, 0), Justification::centredLeft);
        }
    }

    void resized() override
    {
        panel.setBounds (getLocalBounds().removeFromRight (panelWidth).withTrimmedTop (layerRowHeight));
        updatePanel();
    }

    void mouseDown (const MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto v = mod != nullptr ? mod->getVoices() : nullptr;
        if (v == nullptr) return;
        if (layerRow().toFloat().contains (e.position))
        {
            for (int l = 0; l < v->names.size(); ++l)
            {
                if (muteBounds (l).contains (e.position))
                {
                    pushUndo();
                    auto p = mod->getPoly();
                    if ((int) p.gains.size() <= l) p.gains.resize ((size_t) l + 1, 0.0f);
                    p.gains[(size_t) l] = p.gains[(size_t) l] <= -99.0f ? 0.0f : -100.0f;
                    mod->setPoly (std::move (p));
                    return;
                }
                if (chipBounds (l).contains (e.position))
                {
                    if ((int) hidden.size() <= l) hidden.resize ((size_t) l + 1, false);
                    hidden[(size_t) l] = ! hidden[(size_t) l];
                    repaint();
                    return;
                }
            }
            return;
        }
        if (! noteArea().toFloat().contains (e.position)) return;
        const int i = noteAt (e.position);
        if (i < 0)
        {
            if (! e.mods.isShiftDown()) selection.clear();
            marqueeStart = e.position;
            updatePanel();
            repaint();
            return;
        }
        if (e.mods.isShiftDown()) { if (selection.count (i)) selection.erase (i); else selection.insert (i); }
        else if (! selection.count (i)) { selection.clear(); selection.insert (i); }
        dragStart = e.position;
        dragging = true;
        dragShift = 0.0;
        updatePanel();
        repaint();
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragging)
        {
            // up and down: semitones (Opt: free, in cents)
            const double raw = (dragStart.y - e.position.y) / rowHeight();
            dragShift = e.mods.isAltDown() ? std::round (raw * 100.0) / 100.0 : std::round (raw);
            repaint();
            return;
        }
        if (marqueeStart.x >= 0)
        {
            marquee = Rectangle<float> (marqueeStart, e.position);
            const auto n = mod->getPoly().notes;
            selection.clear();
            for (int i = 0; i < (int) n.size(); ++i)
            {
                const auto& x = n[(size_t) i];
                if (x.layer < (int) hidden.size() && hidden[(size_t) x.layer]) continue;
                const auto r = Rectangle<float> (timeToX (x.start), pitchToY (x.pitch + x.shift + 0.4), jmax (3.0f, timeToX (x.end) - timeToX (x.start)), rowHeight() * 0.8f);
                if (r.intersects (marquee)) selection.insert (i);
            }
            updatePanel();
            repaint();
        }
    }

    void mouseUp (const MouseEvent&) override
    {
        if (dragging && std::abs (dragShift) > 0.001 && mod != nullptr)
        {
            pushUndo();
            auto p = mod->getPoly();
            for (int i : selection) if (i < (int) p.notes.size()) p.notes[(size_t) i].shift += dragShift;
            mod->setPoly (std::move (p));
        }
        dragging = false;
        dragShift = 0.0;
        marquee = {};
        marqueeStart = { -1.0f, -1.0f };
        updatePanel();
        repaint();
    }

    void mouseDoubleClick (const MouseEvent& e) override
    {
        const int i = noteAt (e.position);
        if (i < 0 || mod == nullptr) return;
        pushUndo();
        auto p = mod->getPoly();
        auto& x = p.notes[(size_t) i];
        x.shift = 0; x.gainDb = 0; x.harmDb = {}; x.muted = false;
        mod->setPoly (std::move (p));
        updatePanel();
    }

    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            const double anchor = xToTime (e.position.x);
            viewLength = jlimit (0.2, 3600.0, viewLength * std::exp (-w.deltaY * 2.0));
            viewStart = jmax (0.0, anchor - (e.position.x - noteArea().getX()) / pxPerSecond());
        }
        else if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
            viewStart = jmax (0.0, viewStart - (w.deltaX != 0 ? w.deltaX : w.deltaY) * viewLength * 0.5);
        else
        {
            const double d = w.deltaY * 12.0;
            lowPitch = jlimit (0.0, 115.0, lowPitch + d);
            highPitch = jlimit (lowPitch + 12.0, 127.0, highPitch + d);
        }
        repaint();
    }

    bool keyPressed (const KeyPress& k) override
    {
        if (mod == nullptr) return false;
        const auto mods = k.getModifiers();
        if (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z')
        {
            if (mods.isCommandDown() && mods.isShiftDown()) { redo(); return true; }
            if (mods.isCommandDown()) { undo(); return true; }
        }
        if (mods.isCommandDown() && (k.getKeyCode() == 'A' || k.getKeyCode() == 'a'))
        {
            selection.clear();
            const auto n = mod->getPoly().notes;
            for (int i = 0; i < (int) n.size(); ++i) if (! (n[(size_t) i].layer < (int) hidden.size() && hidden[(size_t) n[(size_t) i].layer])) selection.insert (i);
            updatePanel(); repaint();
            return true;
        }
        if (selection.empty()) return false;
        if (k.getKeyCode() == KeyPress::deleteKey || k.getKeyCode() == KeyPress::backspaceKey)
        {
            pushUndo();
            auto p = mod->getPoly();
            bool allMuted = true;
            for (int i : selection) if (i < (int) p.notes.size()) allMuted = allMuted && p.notes[(size_t) i].muted;
            for (int i : selection) if (i < (int) p.notes.size()) p.notes[(size_t) i].muted = ! allMuted;
            mod->setPoly (std::move (p));
            return true;
        }
        if (k.getKeyCode() == KeyPress::upKey || k.getKeyCode() == KeyPress::downKey)
        {
            pushUndo();
            auto p = mod->getPoly();
            const double d = (k.getKeyCode() == KeyPress::upKey ? 1.0 : -1.0) * (mods.isShiftDown() ? 12.0 : 1.0);
            for (int i : selection) if (i < (int) p.notes.size()) p.notes[(size_t) i].shift += d;
            mod->setPoly (std::move (p));
            updatePanel();
            return true;
        }
        if (k.getKeyCode() == KeyPress::escapeKey) { selection.clear(); updatePanel(); repaint(); return true; }
        return false;
    }

private:
    NotesProcessor& proc;
    WeakReference<NotesModification> mod;
    HarmonicPanel panel;
    std::set<int> selection;
    std::vector<bool> hidden;
    std::vector<pl::PolyEdits> undoStack, redoStack;
    bool dragging = false, editing = false, fitted = false;
    double dragShift = 0.0;
    Point<float> dragStart, marqueeStart { -1.0f, -1.0f };
    Rectangle<float> marquee;
    static constexpr int keyWidth = 44, layerRowHeight = 30, panelWidth = 280;
    double viewStart = 0, viewLength = 10, lowPitch = 36, highPitch = 84;

    void pushUndo()
    {
        if (mod == nullptr) return;
        undoStack.push_back (mod->getPoly());
        if (undoStack.size() > 200) undoStack.erase (undoStack.begin());
        redoStack.clear();
    }

    void step (std::vector<pl::PolyEdits>& from, std::vector<pl::PolyEdits>& to)
    {
        if (mod == nullptr || from.empty()) return;
        to.push_back (mod->getPoly());
        auto p = std::move (from.back());
        from.pop_back();
        mod->setPoly (std::move (p));
        updatePanel();
    }

    void updatePanel()
    {
        const auto v = mod != nullptr ? mod->getVoices() : nullptr;
        const bool one = v != nullptr && selection.size() == 1;
        panel.setVisible (one);
        if (one)
        {
            const auto n = mod->getPoly().notes;
            const int i = *selection.begin();
            if (i < (int) n.size())
                panel.show (n[(size_t) i], n[(size_t) i].layer < v->names.size() ? v->names[n[(size_t) i].layer] : String());
        }
        if (onStatus && v != nullptr)
        {
            const auto p = mod->getPoly();
            const auto& n = p.notes;
            int edited = 0;
            for (auto& x : n) edited += x.edited();
            onStatus (String ((int) n.size()) + " notes in " + String (v->names.size()) + (v->names.size() == 1 ? " layer" : " layers")
                      + (edited > 0 ? ", " + String (edited) + " edited" : String()) + (selection.empty() ? String() : ", " + String ((int) selection.size()) + " selected")
                      + (p.unheard() > 0 ? ".  " + String (p.unheard()) + (p.unheard() == 1 ? " edit waits" : " edits wait") + " for notes not found here (kept with the session)" : String()));
        }
    }

    void fit()
    {
        auto a = mod->getAnalysis();
        const auto n = mod->getPoly().notes;
        if (n.empty() || a == nullptr) return;
        int lo = 127, hi = 0;
        for (auto& x : n) { lo = jmin (lo, x.pitch); hi = jmax (hi, x.pitch); }
        lowPitch = jmax (0, lo - 4);
        highPitch = jmin (127, jmax (hi + 6, lo + 24));
        viewStart = 0;
        viewLength = jmax (1.0, a->audio->seconds());
        fitted = true;
    }

    void timerCallback() override
    {
        const auto a = mod != nullptr ? mod->getAnalysis() : nullptr;
        const auto v = mod != nullptr ? mod->getVoices() : nullptr;
        if (a != nullptr && (a->every[mod->polyLayers ? 1 : 0].running || mod->isRendering())) repaint();
        if (v == shown) return;
        // other notes than before: what was selected, and the steps back, were of those
        shown = v;
        selection.clear();
        undoStack.clear(); redoStack.clear();
        fitted = false;
        updatePanel();
        repaint();
    }
    std::shared_ptr<const Voices> shown;

    Rectangle<int> layerRow() const        { return getLocalBounds().removeFromTop (layerRowHeight); }
    Rectangle<int> noteArea() const
    {
        auto r = getLocalBounds().withTrimmedTop (layerRowHeight).withTrimmedLeft (keyWidth);
        if (panel.isVisible()) r.removeFromRight (panelWidth);
        return r;
    }
    Rectangle<float> chipBounds (int l) const { return { (float) keyWidth + 4.0f + l * 136.0f, 4.0f, 130.0f, (float) layerRowHeight - 8.0f }; }
    Rectangle<float> muteBounds (int l) const { const auto c = chipBounds (l); return { c.getRight() - 20.0f, c.getY() + 3.0f, 16.0f, c.getHeight() - 6.0f }; }
    double pxPerSecond() const     { return noteArea().getWidth() / viewLength; }
    float rowHeight() const        { return (float) noteArea().getHeight() / (float) (highPitch - lowPitch); }
    float timeToX (double t) const { return (float) (noteArea().getX() + (t - viewStart) * pxPerSecond()); }
    double xToTime (float x) const { return viewStart + (x - noteArea().getX()) / pxPerSecond(); }
    float pitchToY (double p) const { return (float) (noteArea().getY() + (highPitch - p) * rowHeight()); }
    double timeStep() const
    {
        for (double s : { 0.1, 0.25, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0 }) if (s * pxPerSecond() > 70) return s;
        return 120.0;
    }
    int noteAt (Point<float> p) const
    {
        if (mod == nullptr) return -1;
        const auto n = mod->getPoly().notes;
        for (int i = (int) n.size() - 1; i >= 0; --i)
        {
            const auto& x = n[(size_t) i];
            if (x.layer < (int) hidden.size() && hidden[(size_t) x.layer]) continue;
            const float x0 = timeToX (x.start), x1 = timeToX (x.end);
            const float y0 = pitchToY (x.pitch + x.shift + 0.5), y1 = pitchToY (x.pitch + x.shift - 0.5);
            if (p.x >= x0 - 2 && p.x <= x1 + 2 && p.y >= y0 && p.y <= y1) return i;
        }
        return -1;
    }
};

//==============================================================================
class NotesEditor final : public AudioProcessorEditor, private AudioProcessorEditorARAExtension,
                          private ARAEditorView::Listener
{
public:
    explicit NotesEditor (NotesProcessor& p)
        : AudioProcessorEditor (&p), AudioProcessorEditorARAExtension (&p), proc (p), view (p), polyView (p)
    {
        setResizable (true, false);
        setResizeLimits (640, 360, 4000, 3000);
        if (isARAEditorView())
        {
            addAndMakeVisible (view);
            addChildComponent (polyView);
            // one voice (Tonkori Notes' own: drift, vibrato, formants, timing) or every voice (chords, a mix, its layers)
            for (auto* b : { &monoB, &polyB })
            {
                b->setClickingTogglesState (true);
                b->setRadioGroupId (2);
                addAndMakeVisible (b);
            }
            for (auto* b : { &monoB, &polyB }) b->setColour (TextButton::buttonOnColourId, theme::note.withAlpha (0.5f));
            monoB.setToggleState (true, dontSendNotification);
            monoB.setTooltip ("One voice at a time: pitch, timing, drift, vibrato, formants and level of each note");
            polyB.setTooltip ("Every voice: the notes of chords, a piano or a whole mix, each movable, mutable and recolourable inside the sound");
            monoB.onClick = [this] { setPoly (false); };
            polyB.onClick = [this] { setPoly (true); };
            layersB.setTooltip ("Separate the clip into its instruments (drums, bass, vocals, other) and find the notes in each: a layer each");
            layersB.onClick = [this] { if (auto* m = view.getTarget()) { m->setPolyMode (true, true); polyView.setTarget (m); } };
            harmonicsB.setToggleState (true, dontSendNotification);
            harmonicsB.setTooltip ("Draw every note's harmonics above it (a selected note's always show)");
            harmonicsB.onClick = [this] { polyView.showHarmonics = harmonicsB.getToggleState(); polyView.repaint(); };
            resetPolyB.setTooltip ("Every note back as it was found");
            resetPolyB.onClick = [this] { polyView.resetAll(); };
            polyView.onStatus = [this] (const String& t) { status.setText (t, dontSendNotification); };
            for (auto* c : std::initializer_list<Component*> { &layersB, &harmonicsB, &resetPolyB }) addChildComponent (c);
            const char* toolNames[] = { "Pitch & Time", "Drift", "Vibrato", "Formant", "Level", "Split" };
            for (int i = 0; i < 6; ++i)
            {
                auto* b = tools.add (new TextButton (toolNames[i]));
                b->setClickingTogglesState (true);
                b->setRadioGroupId (1);
                b->onClick = [this, i] { view.tool = (NoteView::Tool) i; };
                addAndMakeVisible (b);
            }
            tools[0]->setToggleState (true, dontSendNotification);
            tools[0]->setTooltip ("Drag a note up/down for pitch (snaps to the scale; Opt = free), sideways for timing, by its edge for length. Double-click splits.");
            tools[1]->setTooltip ("Drag up/down on notes to keep or straighten their slow pitch movement");
            tools[2]->setTooltip ("Drag up/down to keep, deepen or remove vibrato");
            tools[3]->setTooltip ("Drag up/down to move the formants (timbre) without changing pitch");
            tools[4]->setTooltip ("Drag up/down to change the level of the notes");
            tools[5]->setTooltip ("Click a note to split it there");

            key.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
            scaleBox.addItemList (tn::Scale::types(), 1);
            key.onChange = scaleBox.onChange = [this] { pushScale(); };
            snap.setToggleState (true, dontSendNotification);
            snap.onClick = [this] { view.snapToScale = snap.getToggleState(); };
            correct.onClick = [this]
            {
                view.correct (view.selectedOrAll(), centreAmt.getValue() / 100.0, driftAmt.getValue() / 100.0);
            };
            quantise.onClick = [this]
            {
                const auto sel = view.selectedOrAll();
                const double beat = 60.0 / jmax (20.0, proc.tempo.load());
                const double grid = beat / std::pow (2.0, gridBox.getSelectedItemIndex());   // 1/4, 1/8, 1/16, 1/32
                double offset = 0;
                if (auto* r = currentRegion) offset = r->getStartInAudioModificationTime() - r->getStartInPlaybackTime();
                const double amt = quantAmt.getValue() / 100.0;
                view.apply ("Quantise", [sel, grid, offset, amt] (auto& v) { tn::quantiseTime (v, grid, std::fmod (offset, grid), amt, sel); });
            };
            gridBox.addItemList ({ "1/4", "1/8", "1/16", "1/32" }, 1);
            gridBox.setSelectedItemIndex (2, dontSendNotification);
            for (auto* s : { &centreAmt, &driftAmt, &quantAmt })
            {
                s->setSliderStyle (Slider::LinearBar);
                s->setRange (0, 100, 1);
                s->setTextValueSuffix (" %");
            }
            centreAmt.setValue (100); driftAmt.setValue (50); quantAmt.setValue (100);
            centreAmt.setTooltip ("Correct pitch: how far each note's centre moves to the scale");
            driftAmt.setTooltip ("Correct pitch: how much slow pitch drift is straightened");
            undoB.onClick = [this] { if (polyB.getToggleState()) polyView.undo(); else view.undo(); };
            redoB.onClick = [this] { if (polyB.getToggleState()) polyView.redo(); else view.redo(); };
            for (auto* c : std::initializer_list<Component*> { &key, &scaleBox, &snap, &correct, &centreAmt, &driftAmt, &quantise, &gridBox, &quantAmt, &undoB, &redoB, &status })
                addAndMakeVisible (c);
            status.setFont (theme::font (12.0f));
            status.setColour (Label::textColourId, theme::dim);

            if (auto* ev = getARAEditorView())
            {
                ev->addListener (this);
                onNewSelection (ev->getViewSelection());
            }
        }
        else
        {
            liveHint.setText ("Live pitch correction. For note editing, open Tonkori Notes as an ARA extension on a clip (in Tonkori DAW: right-click a clip > Edit with ARA).",
                              dontSendNotification);
            liveHint.setJustificationType (Justification::centred);
            addAndMakeVisible (liveHint);
            for (auto* id : { "key", "scale", "amount", "speed" })
            {
                auto* lbl = liveLabels.add (new Label ({}, proc.params.getParameter (id)->getName (40)));
                addAndMakeVisible (lbl);
                if (String (id) == "key" || String (id) == "scale")
                {
                    auto* cb = liveCombos.add (new ComboBox());
                    cb->addItemList (dynamic_cast<AudioParameterChoice*> (proc.params.getParameter (id))->choices, 1);
                    comboAttach.add (new AudioProcessorValueTreeState::ComboBoxAttachment (proc.params, id, *cb));
                    addAndMakeVisible (cb);
                }
                else
                {
                    auto* sl = liveSliders.add (new Slider (Slider::LinearHorizontal, Slider::TextBoxRight));
                    sliderAttach.add (new AudioProcessorValueTreeState::SliderAttachment (proc.params, id, *sl));
                    addAndMakeVisible (sl);
                }
            }
        }
        setSize (isARAEditorView() ? 1100 : 560, isARAEditorView() ? 560 : 240);
    }

    ~NotesEditor() override
    {
        if (auto* ev = getARAEditorView()) ev->removeListener (this);
    }

    void paint (Graphics& g) override
    {
        g.fillAll (theme::panel);
        // the Tonkori tree: at the left of the toolbar, or above the live controls
        if (isARAEditorView()) tonkori::ui::drawPluginMark (g, { 8.0f, 6.0f, 22.0f, 52.0f }, theme::text.withAlpha (0.82f), 1.0f);
        else                   tonkori::ui::drawPluginMark (g, { 16.0f, 14.0f, 36.0f, 40.0f }, theme::text.withAlpha (0.82f), 1.0f);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        if (! isARAEditorView())
        {
            auto a = r.reduced (16);
            liveHint.setBounds (a.removeFromTop (48).withTrimmedLeft (46));
            for (int i = 0; i < liveLabels.size(); ++i)
            {
                auto row = a.removeFromTop (34);
                liveLabels[i]->setBounds (row.removeFromLeft (150));
                if (i < 2) liveCombos[i]->setBounds (row.reduced (0, 4));
                else liveSliders[i - 2]->setBounds (row.reduced (0, 4));
            }
            return;
        }
        auto bar = r.removeFromTop (34).reduced (6, 4).withTrimmedLeft (30);
        monoB.setBounds (bar.removeFromLeft (84)); bar.removeFromLeft (1);
        polyB.setBounds (bar.removeFromLeft (94)); bar.removeFromLeft (12);
        if (polyB.getToggleState())
        {
            layersB.setBounds (bar.removeFromLeft (150)); bar.removeFromLeft (6);
            harmonicsB.setBounds (bar.removeFromLeft (100)); bar.removeFromLeft (6);
            resetPolyB.setBounds (bar.removeFromLeft (80));
            redoB.setBounds (bar.removeFromRight (50)); bar.removeFromRight (4);
            undoB.setBounds (bar.removeFromRight (50)); bar.removeFromRight (8);
            status.setBounds (bar);
            polyView.setBounds (r);
            return;
        }
        for (auto* b : tools) b->setBounds (bar.removeFromLeft (b->getButtonText().length() * 7 + 20)), bar.removeFromLeft (2);
        bar.removeFromLeft (10);
        key.setBounds (bar.removeFromLeft (56)); bar.removeFromLeft (4);
        scaleBox.setBounds (bar.removeFromLeft (140)); bar.removeFromLeft (4);
        snap.setBounds (bar.removeFromLeft (70));
        redoB.setBounds (bar.removeFromRight (50)); bar.removeFromRight (4);
        undoB.setBounds (bar.removeFromRight (50));
        auto bar2 = r.removeFromTop (30).reduced (6, 3).withTrimmedLeft (30);
        correct.setBounds (bar2.removeFromLeft (110)); bar2.removeFromLeft (4);
        centreAmt.setBounds (bar2.removeFromLeft (90)); bar2.removeFromLeft (4);
        driftAmt.setBounds (bar2.removeFromLeft (90)); bar2.removeFromLeft (16);
        quantise.setBounds (bar2.removeFromLeft (100)); bar2.removeFromLeft (4);
        gridBox.setBounds (bar2.removeFromLeft (64)); bar2.removeFromLeft (4);
        quantAmt.setBounds (bar2.removeFromLeft (90)); bar2.removeFromLeft (12);
        status.setBounds (bar2);
        view.setBounds (r);
    }

private:
    NotesProcessor& proc;
    NoteView view;
    PolyView polyView;
    TextButton monoB { "One voice" }, polyB { "Every voice" }, layersB { "Find layers (stems)" }, resetPolyB { "Reset all" };
    ToggleButton harmonicsB { "Harmonics" };
    OwnedArray<TextButton> tools;
    ComboBox key, scaleBox, gridBox;
    ToggleButton snap { "Snap" };
    TextButton correct { "Correct Pitch" }, quantise { "Quantise Time" }, undoB { "Undo" }, redoB { "Redo" };
    Slider centreAmt, driftAmt, quantAmt;
    Label status, liveHint;
    OwnedArray<Label> liveLabels;
    OwnedArray<ComboBox> liveCombos;
    OwnedArray<Slider> liveSliders;
    OwnedArray<AudioProcessorValueTreeState::ComboBoxAttachment> comboAttach;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> sliderAttach;
    ARAPlaybackRegion* currentRegion = nullptr;
    TooltipWindow tips { this };

    /** One voice or every voice: the views, the toolbar, and the clip's mode (saved with the session). */
    void setPoly (bool on, bool fromClip = false)
    {
        monoB.setToggleState (! on, dontSendNotification);
        polyB.setToggleState (on, dontSendNotification);
        view.setVisible (! on);
        polyView.setVisible (on);
        for (auto* b : tools) b->setVisible (! on);
        for (auto* c : std::initializer_list<Component*> { &key, &scaleBox, &snap, &correct, &centreAmt, &driftAmt, &quantise, &gridBox, &quantAmt })
            c->setVisible (! on);
        for (auto* c : std::initializer_list<Component*> { &layersB, &harmonicsB, &resetPolyB }) c->setVisible (on);
        if (auto* m = view.getTarget(); m != nullptr && ! fromClip && m->polyMode != on) m->setPolyMode (on, m->polyLayers);
        polyView.setTarget (view.getTarget());
        if (on) polyView.grabKeyboardFocus();
        resized();
    }

    void pushScale()
    {
        if (auto* m = view.getTarget())
        {
            m->scale.root = key.getSelectedItemIndex();
            m->scale.type = scaleBox.getSelectedItemIndex();
            view.repaint();
        }
    }

    void onNewSelection (const ARAViewSelection& sel) override
    {
        ARAPlaybackRegion* r = nullptr;
        if (! sel.getPlaybackRegions().empty()) r = sel.getPlaybackRegions<ARAPlaybackRegion>().front();
        if (r == nullptr)
            if (auto* dc = getARAEditorView()->getDocumentController())
                if (auto* doc = dc->getDocument<ARADocument>())
                    for (auto* rs : doc->getRegionSequences<ARARegionSequence>())
                        for (auto* pr : rs->getPlaybackRegions<ARAPlaybackRegion>()) { r = pr; break; }
        currentRegion = r;
        auto* m = r != nullptr ? r->getAudioModification<NotesModification>() : nullptr;
        view.setTarget (m, r);
        setPoly (m != nullptr && m->polyMode, true);
        if (m != nullptr)
        {
            key.setSelectedItemIndex (m->scale.root, dontSendNotification);
            scaleBox.setSelectedItemIndex (m->scale.type, dontSendNotification);
            status.setText (m->getAudioSource()->getName() != nullptr ? String (m->getAudioSource()->getName()) : String(), dontSendNotification);
        }
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NotesEditor)
};

AudioProcessorEditor* NotesProcessor::createEditor() { return new NotesEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NotesProcessor(); }
