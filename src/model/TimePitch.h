#pragma once

#include <JuceHeader.h>
#include "StretchFile.h"

namespace te = tracktion;

/*  Offline time and pitch processing of a clip (Pyramix ZTX Pro).

    The clip's whole source file is processed once, a stretch at a time (StretchFile.h), with Rubber Band in offline mode (a study pass
    over the whole file, then processing), written next to the session in "Processed Audio", and
    the clip is pointed at it with its offset and length scaled; the original is remembered, so
    Restore puts it back. Real-time stretch on clips stays available; this is the best-quality
    render for a finished edit.

    Quality: Good (Rubber Band R2, faster), Better (R2 with phase locking and smoothing), Best (R3).
    Localisation 1..5 chooses between time and frequency resolution, as on ZTX: 1 keeps attacks
    sharp (short windows, crisp transients), 5 keeps sustained tones smooth (long windows); 3 is
    the general setting. Formants: keep the voice's character when the pitch moves. */

namespace tonkori::timepitch
{
    struct Settings
    {
        double stretch = 1.0;        // output length / input length
        double semitones = 0.0;      // pitch shift (cents included as a fraction)
        bool formants = true;
        int quality = 2;             // 0 good, 1 better, 2 best
        int localisation = 3;        // 1 (time) .. 5 (frequency)

        juce::String key() const
        {
            return juce::String (stretch, 6) + "|" + juce::String (semitones, 4) + "|" + juce::String ((int) formants) + "|" + juce::String (quality) + "|" + juce::String (localisation);
        }
    };

    using RB = RubberBand::RubberBandStretcher;

    inline RB::Options optionsFor (const Settings& s)
    {
        RB::Options o = RB::OptionProcessOffline | RB::OptionChannelsTogether | RB::OptionPitchHighQuality;
        if (s.formants) o |= RB::OptionFormantPreserved;
        const int L = juce::jlimit (1, 5, s.localisation);
        if (s.quality >= 2)
        {
            o |= RB::OptionEngineFiner;
            if (L <= 2) o |= RB::OptionWindowShort;
        }
        else
        {
            o |= RB::OptionEngineFaster;
            o |= L == 1 ? RB::OptionTransientsCrisp : (L <= 3 ? RB::OptionTransientsMixed : RB::OptionTransientsSmooth);
            o |= L == 1 ? RB::OptionWindowShort : (L == 5 ? RB::OptionWindowLong : RB::OptionWindowStandard);
            o |= L <= 2 ? RB::OptionDetectorPercussive : (L >= 4 ? RB::OptionDetectorSoft : RB::OptionDetectorCompound);
            if (s.quality == 1) o |= RB::OptionPhaseLaminar | RB::OptionSmoothingOn;
            else o |= RB::OptionPhaseIndependent;
        }
        return o;
    }

    /** The stretcher for audio of this rate and length, and how long what it makes is. */
    inline stretch::Setup setupFor (const Settings& s, double fs, int channels, juce::int64 length)
    {
        stretch::Setup u;
        u.rb = std::make_unique<RB> ((size_t) fs, (size_t) channels, optionsFor (s));
        u.rb->setExpectedInputDuration ((size_t) length);
        u.rb->setTimeRatio (s.stretch);
        u.rb->setPitchScale (std::pow (2.0, s.semitones / 12.0));
        u.outLength = (juce::int64) std::llround ((double) length * s.stretch);
        u.feed = 4096;
        u.studyShare = 0.3;
        return u;
    }

    /** Processes a whole buffer (short pieces, and the tests). progress (0..1) may return false to cancel. */
    inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, double fs, const Settings& s,
                                            std::function<bool (double)> progress = {})
    {
        auto u = setupFor (s, fs, juce::jmax (1, in.getNumChannels()), in.getNumSamples());
        return stretch::inMemory (*u.rb, in, (int) u.outLength, u.feed, u.studyShare, progress);
    }

    inline const juce::Identifier sourceProp { "tkTpSource" }, settingsProp { "tkTpSettings" };

    struct Plan
    {
        juce::File original, dest;
        Settings settings;
    };

    inline juce::File originalOf (te::AudioClipBase& clip)
    {
        const auto o = clip.state[sourceProp].toString();
        return o.isNotEmpty() ? juce::File (o) : clip.getOriginalFile();
    }

    inline Plan plan (te::AudioClipBase& clip, const Settings& s)
    {
        Plan p;
        p.original = originalOf (clip);
        p.settings = s;
        auto folder = te::EditFileOperations (clip.edit).getEditFile().getParentDirectory().getChildFile ("Processed Audio");
        p.dest = folder.getChildFile (p.original.getFileNameWithoutExtension() + " tp " + juce::String::toHexString (s.key().hashCode64()) + ".wav");
        return p;
    }

    /** Renders the file, a stretch at a time (background thread safe: files only). */
    inline stretch::Result renderFile (const Plan& p, juce::AudioFormatManager& fm, std::function<bool (double)> progress = {})
    {
        if (p.dest.existsAsFile()) { stretch::Result there; there.done = true; return there; }
        return stretch::file (fm, p.original, p.dest, [&p] (double fs, int channels, juce::int64 length) { return setupFor (p.settings, fs, channels, length); }, progress);
    }

    /** Points the clip at the processed file, scaling its offset and length (message thread, one undo step). */
    inline void finish (te::AudioClipBase& clip, const Plan& p, double previousStretch)
    {
        if (! p.dest.existsAsFile()) return;
        auto& um = clip.edit.getUndoManager();
        um.beginNewTransaction ("Time and pitch");
        const double k = p.settings.stretch / juce::jmax (1e-9, previousStretch);
        const auto pos = clip.getPosition();
        if (! clip.state.hasProperty (sourceProp)) clip.state.setProperty (sourceProp, p.original.getFullPathName(), &um);
        clip.state.setProperty (settingsProp, p.settings.key(), &um);
        clip.getSourceFileReference().setToFile (p.dest, te::SourceFileReference::PathStyle::chooseBest, false);
        clip.setOffset (te::TimeDuration::fromSeconds (pos.getOffset().inSeconds() * k));
        clip.setLength (te::TimeDuration::fromSeconds (pos.getLength().inSeconds() * k), true);
    }

    /** The stretch already applied to a clip (1 if none). */
    inline double currentStretch (te::AudioClipBase& clip)
    {
        const auto k = juce::StringArray::fromTokens (clip.state[settingsProp].toString(), "|", {});
        return k.size() >= 1 && k[0].getDoubleValue() > 0 ? k[0].getDoubleValue() : 1.0;
    }

    inline Settings currentSettings (te::AudioClipBase& clip)
    {
        Settings s;
        const auto k = juce::StringArray::fromTokens (clip.state[settingsProp].toString(), "|", {});
        if (k.size() >= 5) { s.stretch = k[0].getDoubleValue(); s.semitones = k[1].getDoubleValue(); s.formants = k[2].getIntValue() != 0; s.quality = k[3].getIntValue(); s.localisation = k[4].getIntValue(); }
        return s;
    }

    /** Back to the original file (undoable). */
    inline void restore (te::AudioClipBase& clip)
    {
        if (! clip.state.hasProperty (sourceProp)) return;
        auto& um = clip.edit.getUndoManager();
        um.beginNewTransaction ("Restore original audio");
        const double k = 1.0 / currentStretch (clip);
        const auto pos = clip.getPosition();
        clip.getSourceFileReference().setToFile (juce::File (clip.state[sourceProp].toString()), te::SourceFileReference::PathStyle::chooseBest, false);
        clip.state.removeProperty (sourceProp, &um);
        clip.state.removeProperty (settingsProp, &um);
        clip.setOffset (te::TimeDuration::fromSeconds (pos.getOffset().inSeconds() * k));
        clip.setLength (te::TimeDuration::fromSeconds (pos.getLength().inSeconds() * k), true);
    }
}
