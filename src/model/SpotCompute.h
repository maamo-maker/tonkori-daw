#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"
#include "../fx/FxProcessors.h"
#include "../util/AudioPull.h"

namespace te = tracktion;

/*  Build 51, row 9: PanNoir's Compute Mic Position, for every Spot Aligner in the session.

    Record a test signal first: a clap or click made at each spot mic in turn, heard on the main pair. Select its
    time range and choose Track > Compute Spot Mic Positions. For each track with a Spot Aligner whose key input is
    the main pair, the spot track and the main pair's track are rendered as recorded (no plug-ins, no fader) over the
    selection; the test signal's delay from the spot mic to each of the pair's capsules gives the spot's distance to
    each capsule, and from the two distances, the pair's spacing and the height difference, its position. Each result
    is listed, to apply or not.

    A selection of any length can be measured. Up to 5 s it is compared whole; in a longer one the test signal is looked for
    first: the loudest moments of the spot mic are each compared with the main pair, 2.5 s around them, and the clearest match
    counts. (The clap reaches the main pair within 0.2 s. A comparison takes memory by its length, and on a Mac Apple's
    transform several times what is given to it.) (Before, the whole selection was held in memory and transformed at once: about 50 GB for two hours.) */

namespace tonkori::spotcompute
{
    struct Spot
    {
        te::AudioTrack* track = nullptr;          // the spot mic
        te::AudioTrack* main = nullptr;           // the main pair (the Spot Aligner's key input)
        te::Plugin::Ptr plugin;
        fx::Processor* proc = nullptr;
        fx::SpotPlacement placement;
    };

    inline float param (fx::Processor& p, const char* id)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) return rp->convertFrom0to1 (rp->getValue());
        return 0.0f;
    }

    inline void setParam (fx::Processor& p, const char* id, float v)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
    }

    /** Every Spot Aligner in the session with a main pair on its key input. */
    inline std::vector<Spot> spots (te::Edit& e)
    {
        std::vector<Spot> out;
        for (auto* t : te::getAudioTracks (e))
            for (auto* pl : t->pluginList)
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl))
                    if (auto* proc = fx::asTonkori (ext->getAudioPluginInstance()); proc != nullptr && proc->info.id == "spatial.spot")
                    {
                        Spot s;
                        s.track = t;
                        s.plugin = pl;
                        s.proc = proc;
                        s.main = dynamic_cast<te::AudioTrack*> (te::findTrackForID (e, pl->getSidechainSourceID()));
                        out.push_back (s);
                    }
        return out;
    }

    /** A track as recorded over the range: its clips only, no plug-ins and no fader. The file goes with the last that reads it. */
    inline AudioPull recorded (te::Edit& e, te::AudioTrack& t, te::TimeRange range, const juce::File& scratch, double rate)
    {
        te::Renderer::Parameters p (e);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &t });
        p.tracksByThemselves.add (t.itemID);           // muted or not (engine patch 0041)
        p.destFile = scratch;
        p.audioFormat = e.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = range;
        p.usePlugins = false;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        scratch.deleteFile();
        auto f = te::Renderer::renderToFile ("Reading " + t.getName(), p);
        std::shared_ptr<juce::AudioFormatReader> r (e.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
        if (r == nullptr || r->numChannels < 1) { f.deleteFile(); return {}; }
        auto pull = AudioPull::of (r);
        pull.read = [read = pull.read, gone = std::shared_ptr<void> (nullptr, [f] (void*) { f.deleteFile(); })] (juce::int64 start, int n, juce::AudioBuffer<float>& to) { return read (start, n, to); };
        return pull;
    }

    inline constexpr double wholeSeconds = 5.0, aroundSeconds = 2.5;

    /** Where in a long recording the test signal may be: its loudest moments, at least two seconds apart, loudest first. */
    inline std::vector<juce::int64> loudest (const AudioPull& a, int count = 8)
    {
        const int hop = juce::jmax (1, (int) (a.rate * 0.01)), apart = 200;       // 10 ms steps
        std::vector<float> peaks ((size_t) (a.length / hop + 1), 0.0f);
        a.each ([&] (const juce::AudioBuffer<float>& b, juce::int64 at, int n)
        {
            for (int c = 0; c < a.channels; ++c)
                for (int i = 0; i < n; ++i) { auto& p = peaks[(size_t) ((at + i) / hop)]; p = juce::jmax (p, std::abs (b.getSample (c, i))); }
            return true;
        });
        std::vector<juce::int64> out;
        while ((int) out.size() < count)
        {
            const auto best = std::max_element (peaks.begin(), peaks.end());
            if (*best <= 0.0f) break;
            const auto k = (juce::int64) (best - peaks.begin());
            out.push_back (k * hop);
            for (auto j = juce::jmax ((juce::int64) 0, k - apart); j <= k + apart && j < (juce::int64) peaks.size(); ++j) peaks[(size_t) j] = 0.0f;
        }
        return out;
    }

    /** Measures one spot against the main pair, both as recorded over the selection. */
    inline fx::SpotPlacement measure (const AudioPull& spot, const AudioPull& main, double spacing, double height, double temperature)
    {
        const auto n = std::min (main.length, spot.length);
        fx::SpotPlacement best;
        if (n < 1024 || main.channels < 1 || spot.channels < 1) { best.why = "nothing recorded in the time selection"; return best; }
        fx::SpotWork work;                                      // the same memory for every stretch that is compared
        juce::AudioBuffer<float> s, m, mono;
        const auto over = [&] (juce::int64 from, int count)
        {
            s.setSize (spot.channels, count, false, false, true);
            m.setSize (main.channels, count, false, false, true);
            mono.setSize (1, count, false, false, true);
            fx::SpotPlacement p;
            if (! spot.read (from, count, s) || ! main.read (from, count, m)) { p.why = "what was recorded could not be read"; return p; }
            mono.clear();
            for (int c = 0; c < spot.channels; ++c) mono.addFrom (0, 0, s, c, 0, count, 1.0f / (float) spot.channels);
            return fx::computeSpotPosition (mono.getReadPointer (0), m.getReadPointer (0), m.getReadPointer (std::min (1, main.channels - 1)), count, spot.rate, spacing, height, temperature, &work);
        };
        if ((double) n / spot.rate <= wholeSeconds) return over (0, (int) n);
        const int around = (int) (aroundSeconds * spot.rate);
        bool any = false;
        for (const auto at : loudest (spot))
        {
            const auto p = over (juce::jlimit ((juce::int64) 0, n - around, at - around / 4), around);
            if (! any || (p.ok && ! best.ok) || (p.ok == best.ok && p.confidence > best.confidence)) best = p;
            any = true;
        }
        if (! any) best.why = "nothing recorded in the time selection";
        return best;
    }

    /** Measures every spot over the range (the test signal's time selection). */
    inline std::vector<Spot> compute (te::Edit& e, te::TimeRange range, const juce::File& scratchFolder, double rate)
    {
        auto list = spots (e);
        scratchFolder.createDirectory();
        std::map<te::AudioTrack*, AudioPull> mains;
        for (auto& s : list)
        {
            if (s.main == nullptr) { s.placement.why = "its key input is not set to the main pair's track"; continue; }
            if (! mains.count (s.main)) mains[s.main] = recorded (e, *s.main, range, scratchFolder.getChildFile ("spot-main-" + juce::String ((int) mains.size()) + ".wav"), rate);
            const auto spot = recorded (e, *s.track, range, scratchFolder.getChildFile ("spot-spot.wav"), rate);
            s.placement = measure (spot, mains[s.main], param (*s.proc, "spacing"), param (*s.proc, "z"), param (*s.proc, "temp"));
        }
        return list;
    }

    /** Places the spot where it was measured (the test signal was made at the mic: no distance to its source). */
    inline void apply (const Spot& s)
    {
        if (s.proc == nullptr || ! s.placement.ok) return;
        setParam (*s.proc, "x", (float) s.placement.x);
        setParam (*s.proc, "y", (float) s.placement.y);
    }

    inline juce::String describe (const Spot& s)
    {
        if (! s.placement.ok) return s.track->getName() + ": " + s.placement.why;
        return s.track->getName() + ": " + juce::String (s.placement.dL, 2) + " m from the left capsule, " + juce::String (s.placement.dR, 2)
             + " m from the right; placed " + juce::String (s.placement.x, 2) + " m across, " + juce::String (s.placement.y, 2) + " m out";
    }
}
