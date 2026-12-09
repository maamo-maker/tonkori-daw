/*  Tonkori Notes: a note-based pitch and timing editor for audio, as an ARA 2 plug-in (AU, VST3).

    In an ARA host (Tonkori DAW, Pro Tools, Logic, Cubase, Studio One, Reaper, Pyramix) it opens on a
    clip: every sung or played note appears as a blob on a piano roll; drag it up or down (pitch),
    sideways (timing), by its edge (length); straighten drift and vibrato, shift formants, change its
    level, split and merge, snap to a scale, quantise time. Untouched audio plays back bit for bit.

    Inserted without ARA it works as a live pitch corrector toward a key and scale.

    The DSP lives in NotesCore.h (tested in the Tonkori self-test). */

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include "NotesCore.h"
#include "ui/Logo.h"

using namespace juce;
namespace tn = tonkori::notes;

//==============================================================================
namespace theme
{
    const Colour bg { 0xff15181d }, panel { 0xff1d2128 }, grid { 0xff262b33 }, gridStrong { 0xff323843 }, black { 0xff1a1e24 },
                 text { 0xffe6e8eb }, dim { 0xff9aa3ad }, faint { 0xff5f6874 }, note { 0xffd9a441 }, noteEdited { 0xff5fb3d9 },
                 selected { 0xfff2f0e6 }, curve { 0xffffffff }, playhead { 0xffe5484d }, scaleRow { 0xff1f2a24 };
    inline Font font (float h, bool bold = false) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }
}

//==============================================================================
/** Analysis of one audio source: done once, on a background thread, when the host lets us read it. */
struct SourceAnalysis
{
    std::atomic<bool> ready { false }, failed { false };
    std::atomic<float> progress { 0.0f };
    tn::Analysis analysis;
    std::vector<tn::Note> detected;
    AudioBuffer<float> audio;        // the source, all channels
    double sampleRate = 48000;
};

/** Background work: analysis and rendering. */
struct Worker : public ThreadPool
{
    Worker() : ThreadPool (ThreadPoolOptions{}.withNumberOfThreads (2).withThreadName ("Tonkori Notes")) {}
};

class NotesModification;

//==============================================================================
/** An audio source with its note analysis, shared by every modification (clip) made from it. */
class NotesAudioSource final : public ARAAudioSource, private ARAAudioSource::Listener
{
public:
    NotesAudioSource (ARADocument* doc, ARA::ARAAudioSourceHostRef hostRef) : ARAAudioSource (doc, hostRef)
    {
        addListener (this);
    }

    ~NotesAudioSource() override
    {
        worker->removeAllJobs (true, 10000);
        removeListener (this);
    }

    std::shared_ptr<SourceAnalysis> getAnalysis() const { return analysis; }
    bool isAnalysed() const { return analysis != nullptr && analysis->ready; }

    /** Starts the analysis if it has not run; needs sample access. */
    void startAnalysis()
    {
        if (analysis != nullptr || ! isSampleAccessEnabled()) return;
        auto a = std::make_shared<SourceAnalysis>();
        analysis = a;
        auto reader = std::make_shared<ARAAudioSourceReader> (this);
        WeakReference<NotesAudioSource> self (this);
        notifyAnalysisProgressStarted();
        worker->addJob ([a, reader, self]
        {
            const auto n = (int) reader->lengthInSamples;
            const int nch = jmax (1, (int) reader->numChannels);
            a->sampleRate = reader->sampleRate;
            a->audio.setSize (nch, jmax (1, n));
            a->audio.clear();
            const int chunk = 1 << 16;
            for (int pos = 0; pos < n && ! a->failed; pos += chunk)
            {
                if (! reader->read (&a->audio, pos, jmin (chunk, n - pos), pos, true, true)) a->failed = true;
                a->progress = 0.3f * (float) pos / (float) jmax (1, n);
            }
            if (! a->failed)
            {
                AudioBuffer<float> mono (1, jmax (1, n));
                mono.clear();
                for (int c = 0; c < nch; ++c) mono.addFrom (0, 0, a->audio, c, 0, n, 1.0f / (float) nch);
                a->analysis = tn::trackPitch (mono.getReadPointer (0), n, a->sampleRate);
                a->detected = tn::segment (a->analysis);
            }
            a->progress = 1.0f;
            a->ready = ! a->failed;
            MessageManager::callAsync ([self, a] { if (self != nullptr) self->analysisFinished (a); });
        });
    }

    std::function<void()> onAnalysed;   // set by the modifications' owner (document controller)

private:
    SharedResourcePointer<Worker> worker;
    std::shared_ptr<SourceAnalysis> analysis;

    void analysisFinished (std::shared_ptr<SourceAnalysis> a);

    void didEnableAudioSourceSamplesAccess (ARAAudioSource*, bool enable) override
    {
        if (enable) startAnalysis();
        else if (analysis != nullptr && ! analysis->ready)
        {
            // access withdrawn mid-way: try again when it comes back
            worker->removeAllJobs (true, 10000);
            analysis.reset();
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
        if (clone != nullptr)
        {
            const ScopedLock sl (clone->editLock);
            notes = clone->notes;
            scale = clone->scale;
            notesInitialised = clone->notesInitialised;
        }
        if (auto* s = getSource(); s->isAnalysed()) sourceAnalysed();
        else s->startAnalysis();
    }

    ~NotesModification() override { worker->removeAllJobs (true, 10000); }

    NotesAudioSource* getSource() const { return getAudioSource<NotesAudioSource>(); }
    std::shared_ptr<SourceAnalysis> getAnalysis() const { return getSource()->getAnalysis(); }

    std::vector<tn::Note> notes;
    tn::Scale scale;
    bool notesInitialised = false;
    CriticalSection editLock;
    std::function<void()> onChange;          // message thread: editor refresh

    /** Rendered audio (null while nothing is edited); read by the audio thread. */
    std::shared_ptr<const AudioBuffer<float>> getRendered() const
    {
        const SpinLock::ScopedLockType sl (renderedLock);
        return rendered;
    }

    std::atomic<bool> rendering { false };

    std::vector<tn::Note> getNotes() const { const ScopedLock sl (editLock); return notes; }

    bool anyEdits() const
    {
        const ScopedLock sl (editLock);
        for (auto& n : notes) if (n.edited()) return true;
        return false;
    }

    /** Replace the edits (message thread); re-renders in the background. */
    void setNotes (std::vector<tn::Note> n, bool notifyHost = true)
    {
        { const ScopedLock sl (editLock); notes = std::move (n); }
        scheduleRender();
        if (notifyHost) notifyHostNotesChanged();
        if (onChange) onChange();
    }

    /** The source finished analysing (message thread). */
    void sourceAnalysed()
    {
        auto a = getAnalysis();
        if (a == nullptr || ! a->ready) return;
        {
            const ScopedLock sl (editLock);
            if (! notesInitialised) { notes = a->detected; notesInitialised = true; }
        }
        scheduleRender();
        if (onChange) onChange();
    }

    void scheduleRender()
    {
        auto a = getAnalysis();
        if (a == nullptr || ! a->ready) return;
        const auto n = getNotes();
        const int version = ++renderVersion;
        rendering = true;
        WeakReference<NotesModification> self (this);
        worker->addJob ([a, n, version, self]
        {
            bool anyEdit = false;
            for (auto& x : n) anyEdit = anyEdit || x.edited();
            std::shared_ptr<AudioBuffer<float>> out;
            if (anyEdit) out = std::make_shared<AudioBuffer<float>> (tn::render (a->audio, a->sampleRate, a->analysis, n));
            MessageManager::callAsync ([self, out, version]
            {
                if (self == nullptr || version != self->renderVersion.load()) return;
                {
                    const SpinLock::ScopedLockType sl (self->renderedLock);
                    self->rendered = out;
                }
                self->rendering = false;
                self->notifyHostSamplesChanged();
                if (self->onChange) self->onChange();
            });
        });
    }

    // persistence
    String toArchiveString() const
    {
        const ScopedLock sl (editLock);
        auto x = tn::toXml (notes, scale);
        x->setAttribute ("initialised", notesInitialised);
        return x->toString (XmlElement::TextFormat().singleLine());
    }

    void fromArchiveString (const String& s)
    {
        if (auto x = parseXML (s))
        {
            const ScopedLock sl (editLock);
            notes = tn::fromXml (*x, scale);
            notesInitialised = x->getBoolAttribute ("initialised", ! notes.empty());
        }
        scheduleRender();
    }

private:
    SharedResourcePointer<Worker> worker;
    mutable SpinLock renderedLock;
    std::shared_ptr<const AudioBuffer<float>> rendered;
    std::atomic<int> renderVersion { 0 };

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

void NotesAudioSource::analysisFinished (std::shared_ptr<SourceAnalysis> a)
{
    if (a != analysis) return;   // superseded
    notifyAnalysisProgressCompleted();
    if (! a->ready) { analysis.reset(); return; }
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
        for (auto& n : in)
        {
            const double s = useEdits ? n.editedStart() : n.start, e = useEdits ? n.editedEnd() : n.end;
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

/** Plays the regions: the rendered (edited) audio when there is any, else the source itself, bit for bit. */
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
        readers.clear();
        for (auto* region : getPlaybackRegions())
        {
            auto* source = region->getAudioModification()->getAudioSource();
            if (readers.count (source)) continue;
            Reader entry;
            entry.direct = std::make_unique<ARAAudioSourceReader> (source);
            if (buffered)
                entry.buffering = std::make_unique<BufferingAudioReader> (new ARAAudioSourceReader (source), *readThread,
                                                                          jmax (4 * maxBlock, roundToInt (2.0 * rate)));
            readers.emplace (source, std::move (entry));
        }
    }

    void releaseResources() override { readers.clear(); }

    bool processBlock (AudioBuffer<float>& buffer, AudioProcessor::Realtime realtime, const AudioPlayHead::PositionInfo& pos) noexcept override
    {
        const auto l = lock.getProcessingLock();
        buffer.clear();
        if (! l.isLocked() || ! pos.getIsPlaying()) return true;

        const auto t0 = pos.getTimeInSamples().orFallback (0);
        const int n = buffer.getNumSamples();
        const auto block = Range<int64>::withStartAndLength (t0, n);
        bool ok = true;

        for (auto* region : getPlaybackRegions())
        {
            const auto playRange = region->getSampleRange (sampleRate, ARAPlaybackRegion::IncludeHeadAndTail::no);
            auto r = block.getIntersectionWith (playRange);
            if (r.isEmpty()) continue;
            const Range<int64> modRange { region->getStartInAudioModificationSamples(), region->getEndInAudioModificationSamples() };
            const auto offset = modRange.getStart() - playRange.getStart();
            r = r.getIntersectionWith (modRange.movedToStartAt (playRange.getStart()));
            if (r.isEmpty()) continue;

            auto* mod = region->getAudioModification<NotesModification>();
            auto* source = mod->getAudioSource();
            const int startInBuffer = (int) (r.getStart() - t0);
            const auto startInSource = r.getStart() + offset;
            const int len = (int) r.getLength();

            if (std::abs (source->getSampleRate() - sampleRate) > 0.5) { ok = false; continue; }

            if (const auto rendered = mod->getRendered())
            {
                for (int c = 0; c < numChannels; ++c)
                {
                    const int sc = jmin (c, rendered->getNumChannels() - 1);
                    const auto from = jlimit<int64> (0, rendered->getNumSamples(), startInSource);
                    const auto to = jlimit<int64> (0, rendered->getNumSamples(), startInSource + len);
                    if (to > from)
                        buffer.addFrom (c, startInBuffer + (int) (from - startInSource), *rendered, sc, (int) from, (int) (to - from));
                }
                continue;
            }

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

    using ARAPlaybackRenderer::processBlock;

private:
    struct Reader
    {
        std::unique_ptr<ARAAudioSourceReader> direct;
        std::unique_ptr<BufferingAudioReader> buffering;
    };

    ProcessingLock& lock;
    SharedResourcePointer<SharedReadThread> readThread;
    std::map<ARAAudioSource*, Reader> readers;
    double sampleRate = 48000;
    int numChannels = 2, maxSamples = 512;
    bool buffered = true;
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
        history.assign ((size_t) tn::window, 0.0f);
        frame.assign ((size_t) tn::window, 0.0f);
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
            histPos = (histPos + 1) % tn::window;
            if (++sinceAnalysis >= tn::hop)
            {
                sinceAnalysis = 0;
                for (int k = 0; k < tn::window; ++k) frame[(size_t) k] = history[(size_t) ((histPos + k) % tn::window)];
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
    int nch = 2, latency = 0, histPos = 0, sinceAnalysis = 0, slack = 512;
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
        undoStack.push_back (n);
        redoStack.clear();
        f (n);
        mod->setNotes (std::move (n));
        lastAction = name;
    }

    void undo() { if (mod == nullptr || undoStack.empty()) return; redoStack.push_back (mod->getNotes()); mod->setNotes (undoStack.back()); undoStack.pop_back(); }
    void redo() { if (mod == nullptr || redoStack.empty()) return; undoStack.push_back (mod->getNotes()); mod->setNotes (redoStack.back()); redoStack.pop_back(); }

    //==============================================================================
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
            g.drawFittedText ("Analysing notes... " + String ((int) ((a ? a->progress.load() : 0.0f) * 100.0f)) + " %",
                              getLocalBounds(), Justification::centred, 1);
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
            g.drawText (String (t, step < 0.5 ? 2 : (step < 1 ? 1 : 0)) + " s", (int) x + 3, 2, 50, 12, Justification::centredLeft);
            g.setColour (theme::grid);
        }

        // notes
        const auto notes = mod->getNotes();
        const auto& an = a->analysis;
        std::vector<float> drift, modc;
        for (int i = 0; i < (int) notes.size(); ++i)
        {
            const auto& n = notes[(size_t) i];
            const bool sel = selection.count (i) > 0;
            const float x0 = timeToX (n.editedStart()), x1 = timeToX (n.editedEnd());
            if (x1 < keyWidth || x0 > getWidth()) continue;
            const float yc = pitchToY (n.editedCentre());
            const float rowH = pitchToY (0) - pitchToY (1);
            // blob: height follows the level
            Path blob;
            const int f0 = n.firstFrame, f1 = n.lastFrame;
            const double stretch = (n.editedEnd() - n.editedStart()) / jmax (1e-6, n.end - n.start);
            blob.startNewSubPath (x0, yc);
            for (int f = f0; f <= f1; ++f)
            {
                const double t = n.editedStart() + (an.frameTime (f) - n.start) * stretch;
                const float lv = jlimit (0.15f, 1.0f, (an.frames[(size_t) f].levelDb + 60.0f) / 50.0f);
                blob.lineTo (timeToX (t), yc - lv * rowH * 0.5f);
            }
            for (int f = f1; f >= f0; --f)
            {
                const double t = n.editedStart() + (an.frameTime (f) - n.start) * stretch;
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
                const double t = n.editedStart() + (an.frameTime (f) - n.start) * stretch;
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
        if (mod->rendering)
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
        const auto& n = dragStartNotes[(size_t) hit];
        if (std::abs (e.position.x - timeToX (n.editedEnd())) < 6) dragEdge = 2;
        else if (std::abs (e.position.x - timeToX (n.editedStart())) < 6) dragEdge = 1;
        if (tool == Tool::split)
        {
            const double t = xToTime (e.position.x);
            auto a = mod->getAnalysis();
            apply ("Split", [a, hit, t] (auto& v) { tn::splitNote (v, a->analysis, (size_t) hit, t); });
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
            for (int i = 0; i < (int) notes.size(); ++i)
            {
                const auto& n = notes[(size_t) i];
                Rectangle<float> r (timeToX (n.editedStart()), pitchToY (n.editedCentre() + 0.5), timeToX (n.editedEnd()) - timeToX (n.editedStart()),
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
            auto& x = n[(size_t) i];
            switch (tool)
            {
                case Tool::pitchTime:
                    if (dragEdge == 2)      { x.newStart = x.editedStart(); x.newEnd = jmax (x.editedStart() + 0.03, x.editedEnd() + dt); }
                    else if (dragEdge == 1) { x.newEnd = x.editedEnd(); x.newStart = jmin (x.editedEnd() - 0.03, x.editedStart() + dt); }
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
                            const double len = x.editedEnd() - x.editedStart();
                            x.newStart = jmax (0.0, x.editedStart() + dt);
                            x.newEnd = x.newStart + len;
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
            undoStack.push_back (dragStartNotes);
            redoStack.clear();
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
        const double t = xToTime (e.position.x);
        auto a = mod->getAnalysis();
        apply ("Split", [a, hit, t] (auto& v) { tn::splitNote (v, a->analysis, (size_t) hit, t); });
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
            auto a = mod->getAnalysis();
            const int first = sel.front();
            apply ("Merge", [a, first] (auto& v) { tn::mergeWithNext (v, a->analysis, (size_t) first); });
            selection.clear();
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
        m.addItem ("Correct pitch to the scale", [this, sel] { apply ("Correct", [this, sel] (auto& v) { tn::correctPitch (v, mod->scale, 1.0, 0.5, sel); }); });
        m.addItem ("Straighten drift", [this, sel] { apply ("Straighten", [sel] (auto& v) { for (int i : sel) v[(size_t) i].driftAmount = 0; }); });
        m.addItem ("Remove vibrato", [this, sel] { apply ("Vibrato", [sel] (auto& v) { for (int i : sel) v[(size_t) i].modulationAmount = 0; }); });
        m.addItem ("Up an octave", [this, sel] { apply ("Octave", [sel] (auto& v) { for (int i : sel) v[(size_t) i].pitchOffset += 12; }); });
        m.addItem ("Down an octave", [this, sel] { apply ("Octave", [sel] (auto& v) { for (int i : sel) v[(size_t) i].pitchOffset -= 12; }); });
        m.addSeparator();
        if (hit >= 0)
            m.addItem ("Merge with next note", [this, hit, a] { apply ("Merge", [a, hit] (auto& v) { tn::mergeWithNext (v, a->analysis, (size_t) hit); }); selection.clear(); });
        m.addItem ("Reset edits", [this, sel] { apply ("Reset", [sel] (auto& v) { for (int i : sel) v[(size_t) i].resetEdits(); }); });
        m.addItem ("Detect notes again (discards edits)", [this, a] { apply ("Detect", [a] (auto& v) { v = a->detected; }); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    void fitPitchRange()
    {
        if (mod == nullptr) return;
        const auto n = mod->getNotes();
        if (n.empty()) { lowPitch = 48; highPitch = 72; return; }
        double lo = 127, hi = 0, end = 0;
        for (auto& x : n) { lo = jmin (lo, x.editedCentre()); hi = jmax (hi, x.editedCentre()); end = jmax (end, x.editedEnd()); }
        lowPitch = lo - 4; highPitch = hi + 4;
        viewStart = 0; viewLength = jmax (2.0, end + 0.5);
    }

private:
    NotesProcessor& proc;
    WeakReference<NotesModification> mod;
    ARAPlaybackRegion* region = nullptr;
    std::set<int> selection;
    std::vector<std::vector<tn::Note>> undoStack, redoStack;
    std::vector<tn::Note> dragStartNotes, dragPreview;
    String lastAction;
    int dragNote = -1, dragEdge = 0;
    Point<float> dragStart, marqueeStart;
    Rectangle<float> marquee;
    static constexpr int keyWidth = 44;
    double viewStart = 0, viewLength = 10, lowPitch = 48, highPitch = 72;

    void timerCallback() override { if (proc.playing || (mod != nullptr && (mod->rendering || (mod->getAnalysis() == nullptr || ! mod->getAnalysis()->ready)))) repaint(); }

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
        for (int i = (int) n.size() - 1; i >= 0; --i)
        {
            const auto& x = n[(size_t) i];
            const float x0 = timeToX (x.editedStart()), x1 = timeToX (x.editedEnd());
            const float y0 = pitchToY (x.editedCentre() + 0.6), y1 = pitchToY (x.editedCentre() - 0.6);
            if (p.x >= x0 - 3 && p.x <= x1 + 3 && p.y >= y0 && p.y <= y1) return i;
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
        : AudioProcessorEditor (&p), AudioProcessorEditorARAExtension (&p), proc (p), view (p)
    {
        setResizable (true, false);
        setResizeLimits (640, 360, 4000, 3000);
        if (isARAEditorView())
        {
            addAndMakeVisible (view);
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
                if (auto* m = view.getTarget())
                {
                    const auto sel = view.selectedOrAll();
                    const double c = centreAmt.getValue() / 100.0, d = driftAmt.getValue() / 100.0;
                    view.apply ("Correct pitch", [m, sel, c, d] (auto& v) { tn::correctPitch (v, m->scale, c, d, sel); });
                }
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
            undoB.onClick = [this] { view.undo(); };
            redoB.onClick = [this] { view.redo(); };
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
