#pragma once

#include <JuceHeader.h>
#include "../fx/FxCore.h"
#include "../fx/FxProcessors.h"

namespace te = tracktion;

/*  Build 51, row 9: PanNoir's Compute Mic Position, for every Spot Aligner in the session.

    Record a test signal first: a clap or click made at each spot mic in turn, heard on the main pair. Select its
    time range and choose Track > Compute Spot Mic Positions. For each track with a Spot Aligner whose key input is
    the main pair, the spot track and the main pair's track are rendered as recorded (no plug-ins, no fader) over the
    selection; the test signal's delay from the spot mic to each of the pair's capsules gives the spot's distance to
    each capsule, and from the two distances, the pair's spacing and the height difference, its position. Each result
    is listed, to apply or not. */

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

    /** A track as recorded over the range: its clips only, no plug-ins and no fader. */
    inline juce::AudioBuffer<float> recorded (te::Edit& e, te::AudioTrack& t, te::TimeRange range, const juce::File& scratch, double rate)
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
        juce::AudioBuffer<float> b;
        std::unique_ptr<juce::AudioFormatReader> r (e.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
        if (r != nullptr)
        {
            b.setSize ((int) r->numChannels, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
        }
        r.reset();
        f.deleteFile();
        return b;
    }

    /** Measures every spot over the range (the test signal's time selection). */
    inline std::vector<Spot> compute (te::Edit& e, te::TimeRange range, const juce::File& scratchFolder, double rate)
    {
        auto list = spots (e);
        scratchFolder.createDirectory();
        std::map<te::AudioTrack*, juce::AudioBuffer<float>> mains;
        for (auto& s : list)
        {
            if (s.main == nullptr) { s.placement.why = "its key input is not set to the main pair's track"; continue; }
            if (! mains.count (s.main)) mains[s.main] = recorded (e, *s.main, range, scratchFolder.getChildFile ("spot-main.wav"), rate);
            const auto& m = mains[s.main];
            const auto spot = recorded (e, *s.track, range, scratchFolder.getChildFile ("spot-spot.wav"), rate);
            const int n = std::min (m.getNumSamples(), spot.getNumSamples());
            if (n < 1024 || m.getNumChannels() < 1 || spot.getNumChannels() < 1) { s.placement.why = "nothing recorded in the time selection"; continue; }
            juce::AudioBuffer<float> mono (1, n);
            mono.clear();
            for (int c = 0; c < spot.getNumChannels(); ++c) mono.addFrom (0, 0, spot, c, 0, n, 1.0f / (float) spot.getNumChannels());
            s.placement = fx::computeSpotPosition (mono.getReadPointer (0), m.getReadPointer (0), m.getReadPointer (std::min (1, m.getNumChannels() - 1)), n, rate,
                                                   param (*s.proc, "spacing"), param (*s.proc, "z"), param (*s.proc, "temp"));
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
