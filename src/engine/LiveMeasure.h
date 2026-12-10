#pragma once

#include <JuceHeader.h>
#include "Loudness.h"
#include "../model/SoloModes.h"

namespace te = tracktion;

/*  Build 50, row 10: the live re-render for loudness (Pyramix's Final Check "live re-render").

    Definition used here, since Pyramix's manual says no more than "live re-render": the master is rendered offline
    exactly as an export renders it (every track, its plug-ins and the master's), but the rendered blocks go only to
    Loudness Check's own BS.1770 measurement as they come out, and no file is written anywhere. The result is what
    Loudness Check would read on the exported file, within 0.1 LU (tested), without writing one. */

namespace tonkori::livemeasure
{
    /** Takes the render's blocks as they come and measures them (on the render's thread). */
    struct Meter : public juce::AudioFormatWriter::ThreadedWriter::IncomingDataReceiver
    {
        void reset (int numChannels, double sampleRate, juce::int64) override
        {
            const juce::ScopedLock sl (lock);
            channels = juce::jlimit (1, loudness::LoudnessCore::maxChannels, numChannels);
            core.prepare (sampleRate, channels);
            stats.reset();
            samples = 0;
        }
        void addBlock (juce::int64, const juce::AudioBuffer<float>& b, int start, int n) override
        {
            const juce::ScopedLock sl (lock);
            const float* ptrs[loudness::LoudnessCore::maxChannels] {};
            const int nch = juce::jmin (channels, b.getNumChannels());
            for (int c = 0; c < nch; ++c) ptrs[c] = b.getReadPointer (c, start);
            core.process (ptrs, nch, n, [this] (double ms, float tp) { stats.addSubBlock (ms, tp); });
            samples += n;
        }
        loudness::Result result()
        {
            const juce::ScopedLock sl (lock);
            return { stats.integrated(), stats.maxShortTerm(), stats.maxMomentary(), stats.loudnessRange(), stats.truePeakDb() };
        }
        juce::int64 samplesMeasured() { const juce::ScopedLock sl (lock); return samples; }

    private:
        juce::CriticalSection lock;
        loudness::LoudnessCore core;
        loudness::LoudnessStats stats;
        int channels = 2;
        juce::int64 samples = 0;
    };

    struct Outcome { loudness::Result loudness {}; bool ok = false, cancelled = false; juce::String error; double seconds = 0; };

    /** Renders `range` of the whole mix through the master (no file) and measures it. `keepGoing` is asked about
        every 50 ms with the progress (0..1); returning false cancels. Blocks the calling thread until done. */
    inline Outcome measure (te::Edit& edit, te::TimeRange range, double sampleRate, std::function<bool (double)> keepGoing = {})
    {
        Outcome out;
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (solo::withoutListenBus (te::getAllTracks (edit)));
        p.destFile = juce::File();                 // no file: the blocks go to the meter alone
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = sampleRate;
        p.blockSizeForAudio = 512;
        p.time = range;
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        auto meter = std::make_shared<Meter>();
        std::atomic<bool> finished { false };
        juce::String error;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto handle = te::EditRenderer::render (p, [&] (tl::expected<juce::File, std::string> r)
        {
            if (! r.has_value()) error = r.error();
            finished = true;
        }, meter);
        while (! finished)
        {
            if (keepGoing && ! keepGoing ((double) handle->getProgress())) { handle->cancel(); out.cancelled = true; }
            // the render needs the message thread now and then (plug-ins, the graph): keep it running when this is it
            if (auto* mm = juce::MessageManager::getInstanceWithoutCreating(); mm != nullptr && mm->isThisTheMessageThread())
                mm->runDispatchLoopUntil (20);
            else
                juce::Thread::sleep (20);
        }
        handle.reset();                            // joins the render's thread
        out.seconds = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
        if (out.cancelled) return out;
        if (error.isNotEmpty() && meter->samplesMeasured() == 0) { out.error = error; return out; }
        out.loudness = meter->result();
        out.ok = meter->samplesMeasured() > 0;
        return out;
    }
}
