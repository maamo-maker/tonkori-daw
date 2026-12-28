#pragma once

#include <JuceHeader.h>
#include "util/ReadWhole.h"
#include <rubberband/rubberband/RubberBandStretcher.h>

namespace te = tracktion;

/*  Offline time and pitch processing of a clip (Pyramix ZTX Pro).

    The clip's whole source file is processed once with Rubber Band in offline mode (a study pass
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

    /** Processes a whole buffer. progress (0..1) may return false to cancel. */
    inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& in, double fs, const Settings& s,
                                            std::function<bool (double)> progress = {})
    {
        const int len = in.getNumSamples(), nch = juce::jmax (1, in.getNumChannels());
        const int outLen = (int) std::round (len * s.stretch);
        RB rb ((size_t) fs, (size_t) nch, optionsFor (s));
        rb.setExpectedInputDuration ((size_t) len);
        rb.setTimeRatio (s.stretch);
        rb.setPitchScale (std::pow (2.0, s.semitones / 12.0));
        std::vector<const float*> ip ((size_t) nch);
        const int chunk = 16384;
        for (int fed = 0; fed < len; fed += chunk)
        {
            const int n = juce::jmin (chunk, len - fed);
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            rb.study (ip.data(), (size_t) n, fed + n >= len);
            if (progress && ! progress (0.3 * (fed + n) / juce::jmax (1, len))) return {};
        }
        juce::AudioBuffer<float> out (nch, outLen + 65536);
        out.clear();
        int pos = 0;
        std::vector<float*> op ((size_t) nch);
        auto drain = [&]
        {
            for (int av = (int) rb.available(); av > 0; av = (int) rb.available())
            {
                const int k = juce::jmin (av, out.getNumSamples() - pos);
                if (k <= 0)
                {
                    juce::AudioBuffer<float> sink (nch, av);
                    std::vector<float*> sp ((size_t) nch);
                    for (int c = 0; c < nch; ++c) sp[(size_t) c] = sink.getWritePointer (c);
                    rb.retrieve (sp.data(), (size_t) av);
                    continue;
                }
                for (int c = 0; c < nch; ++c) op[(size_t) c] = out.getWritePointer (c, pos);
                rb.retrieve (op.data(), (size_t) k);
                pos += k;
            }
        };
        for (int fed = 0; fed < len;)
        {
            const int want = juce::jlimit (1, len - fed, (int) std::max ((size_t) 4096, rb.getSamplesRequired()));
            for (int c = 0; c < nch; ++c) ip[(size_t) c] = in.getReadPointer (juce::jmin (c, in.getNumChannels() - 1), fed);
            fed += want;
            rb.process (ip.data(), (size_t) want, fed >= len);
            drain();
            if (progress && ! progress (0.3 + 0.7 * fed / juce::jmax (1, len))) return {};
        }
        for (int guard = 0; guard < 4000; ++guard)
        {
            drain();
            if (rb.available() < 0) break;
            juce::Thread::sleep (1);
        }
        out.setSize (nch, outLen, true);
        return out;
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

    /** Renders the file (background thread safe: files only). */
    inline bool renderFile (const Plan& p, juce::AudioFormatManager& fm, std::function<bool (double)> progress = {})
    {
        if (p.dest.existsAsFile()) return true;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (p.original));
        if (r == nullptr) return false;
        auto in = tonkori::readWhole (*r, [&] (double) { return ! progress || progress (0.0); });
        if (in.getNumSamples() == 0) return false;
        auto out = render (in, r->sampleRate, p.settings, progress);
        in.setSize (0, 0);
        if (out.getNumSamples() == 0) return false;
        p.dest.getParentDirectory().createDirectory();
        auto tmp = p.dest.getSiblingFile (p.dest.getFileNameWithoutExtension() + ".partial");
        {
            juce::WavAudioFormat wav;
            auto os = tmp.createOutputStream();
            if (os == nullptr) return false;
            std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), r->sampleRate, (unsigned int) out.getNumChannels(), 32, {}, 0));
            if (w == nullptr) return false;
            os.release();
            w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
        }
        return tmp.moveFileTo (p.dest);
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
