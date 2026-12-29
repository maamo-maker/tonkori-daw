#pragma once

#include "BFormatSession.h"

/*  File > Convert to Ambisonics (Build 57, main line): mono or stereo files become B-format.

    - A mono file is encoded as one source at the azimuth and elevation chosen (azimuth in degrees, positive to the left,
      as in ambiX and ADM; elevation positive up).
    - A stereo file is two sources: left at +width, right at -width, both at the height chosen. Width 30 is a
      standard stereo pair; 90 puts the channels hard left and right.
    - Orders 1 to 3 (4, 9 or 16 channels), written as ambiX (.wav: ACN, SN3D, tagged, 32-bit float) or FuMa (.amb).
      The omni channel W carries the source at unity (SN3D), so the file plays at the level it had.
    - Next to the originals, never over an earlier conversion; or into the session, each file on a track of its own as
      an ambisonic bed of the order chosen, at the insertion point, undone in one step.
    - A file with more than two channels, or one that cannot be read, is refused with the reason. */

namespace tonkori::immersive::convert
{
    struct Options
    {
        int order = 3;
        bformat::Format format = bformat::Format::ambiX;
        double azimuth = 0.0;       // mono: degrees, positive to the left
        double elevation = 0.0;     // mono: degrees, positive up
        double spread = 30.0;       // stereo: each channel this far from the front
        double height = 0.0;        // stereo: both channels at this elevation
    };

    struct Result
    {
        juce::File file;
        juce::String error;
    };

    /** The ambiX (ACN, SN3D) encoding of a mono or stereo buffer; empty with a reason otherwise. */
    inline juce::AudioBuffer<float> encode (const juce::AudioBuffer<float>& in, const Options& o, juce::String& error)
    {
        error.clear();
        const int ch = in.getNumChannels();
        if (ch < 1 || ch > 2) { error = juce::String (ch) + " channels: Convert to Ambisonics takes mono or stereo files"; return {}; }
        const int order = juce::jlimit (1, ambi::maxOrder, o.order);
        const int outs = ambi::channelsForOrder (order);
        std::vector<std::vector<double>> gains;
        auto gainsFor = [&] (double az, double el)
        {
            std::vector<double> g ((size_t) outs);
            ambi::encode (az, el, order, g.data());
            return g;
        };
        if (ch == 1) gains.push_back (gainsFor (o.azimuth, o.elevation));
        else { gains.push_back (gainsFor (o.spread, o.height)); gains.push_back (gainsFor (-o.spread, o.height)); }

        juce::AudioBuffer<float> out (outs, in.getNumSamples());
        out.clear();
        for (int c = 0; c < outs; ++c)
            for (int s = 0; s < ch; ++s)
                out.addFrom (c, 0, in, s, 0, in.getNumSamples(), (float) gains[(size_t) s][(size_t) c]);
        return out;
    }

    /** "voice ambiX O3", "pair FuMa O1": the converted file's name, before any number that keeps it new. */
    inline juce::String stem (const juce::File& src, const Options& o)
    {
        return src.getFileNameWithoutExtension() + (o.format == bformat::Format::fuma ? " FuMa O" : " ambiX O") + juce::String (juce::jlimit (1, ambi::maxOrder, o.order));
    }

    /** Opens an audio file Tonkori can read; false with the reason. */
    inline bool openAudio (const juce::File& src, AudioPull& in, juce::String& error)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::shared_ptr<juce::AudioFormatReader> r (src.existsAsFile() ? formats.createReaderFor (src) : nullptr);
        if (r == nullptr) { error = src.getFileName() + " is not an audio file Tonkori can read"; return false; }
        if (r->numChannels < 1 || r->numChannels > 2) { error = src.getFileName() + " has " + juce::String ((int) r->numChannels) + " channels: Convert to Ambisonics takes mono or stereo files"; return false; }
        in = AudioPull::of (r);
        return true;
    }

    /** Converts `src` into `folder` (a new file each time), a stretch at a time. Any thread. */
    inline Result convertFile (const juce::File& src, const juce::File& folder, const Options& o, const std::function<bool (double)>& progress = {})
    {
        Result r;
        AudioPull in;
        if (! openAudio (src, in, r.error)) return r;
        if (! folder.isDirectory() && ! folder.createDirectory()) { r.error = "Cannot make the folder " + folder.getFullPathName(); return r; }
        const auto dest = folder.getNonexistentChildFile (stem (src, o), o.format == bformat::Format::fuma ? ".amb" : ".wav", true);
        const AudioPull acn { ambi::channelsForOrder (juce::jlimit (1, ambi::maxOrder, o.order)), in.length, in.rate, [&in, &o] (juce::int64 start, int n, juce::AudioBuffer<float>& to)
        {
            juce::AudioBuffer<float> own (in.channels, n);
            if (! in.read (start, n, own)) return false;
            juce::String error;
            const auto out = encode (own, o, error);
            for (int c = 0; c < out.getNumChannels(); ++c) to.copyFrom (c, 0, out, c, 0, n);
            return error.isEmpty();
        } };
        r.error = bformat::writeAll (dest, acn, o.format, progress);
        if (r.error.isEmpty()) r.file = dest;
        else if (r.error != "cancelled") r.error = src.getFileName() + ": " + r.error;
        return r;
    }

    /** Message thread: a converted file on a new track, made an ambisonic bed of its order, at `at`. */
    inline bformat::ImportResult placeInSession (te::Edit& e, const Result& c, const juce::File& src, te::TimePosition at, juce::UndoManager* um)
    {
        bformat::ImportResult r;
        if (c.error.isNotEmpty()) { r.error = c.error; return r; }
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (c.file));
        if (reader == nullptr) { r.error = "Cannot read " + c.file.getFileName(); return r; }
        const auto length = te::TimeDuration::fromSeconds ((double) reader->lengthInSamples / reader->sampleRate);
        const int channels = (int) reader->numChannels;
        reader.reset();

        auto t = e.insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (e).getLast()), nullptr);
        if (t == nullptr) { c.file.deleteFile(); r.error = "No track could be added."; return r; }
        t->setName (src.getFileNameWithoutExtension());
        t->insertWaveClip (src.getFileNameWithoutExtension(), c.file, { { at, at + length }, {} }, false);
        juce::String bedError;
        if (engine::makeAmbisonicBed (e, *t, channels, um, bedError) == nullptr) { r.error = bedError; return r; }
        r.track = t.get();
        return r;
    }

    /** Converts `src` into the session's audio folder as ambiX and places it on a new track, made an ambisonic bed of the
        order chosen, at `at`. */
    inline bformat::ImportResult addToSession (te::Edit& e, const juce::File& src, const juce::File& audioFolder, Options o, te::TimePosition at, juce::UndoManager* um)
    {
        o.format = bformat::Format::ambiX;
        return placeInSession (e, convertFile (src, audioFolder, o), src, at, um);
    }
}
