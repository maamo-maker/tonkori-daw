// Included by EngineSelfTest.cpp. Build 42: audio formats (brief 3.1), each one written and read back.
//   - lossless (WAV, AIFF, CAF at 16, 24, 32-bit and 32, 64-bit float; FLAC and ALAC at 16 and 24):
//     the samples come back exactly (32-bit integer: to 2^-31)
//   - lossy (AAC, MP3, Ogg Vorbis, Opus): the right length, in time, and close to the source
//   - BWF: description and time reference survive; high rates (352.8 and 384 kHz) are exact
//   - files the engine can't open (Opus, 64-bit float WAV, ...) are converted on import

#include "engine/AudioCodec.h"

namespace formattest
{
    namespace cd = tonkori::codec;

    inline void writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate, int bits, const juce::StringPairArray& meta = {})
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, (unsigned) b.getNumChannels(), bits, meta, 0));
        os.release();
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }

    struct Read { juce::AudioBuffer<float> b; double rate = 0; juce::String path; juce::StringPairArray meta; };

    /** Reads a file the way import does: the engine's formats first, FFmpeg's conversion when they can't. */
    inline Read readBack (te::Engine& engine, const juce::File& f, const juce::File& dir)
    {
        Read r;
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;
        std::unique_ptr<juce::AudioFormatReader> reader (cd::preferDecoding (f) ? nullptr : fm.createReaderFor (f));
        juce::File converted;
        if (reader == nullptr || reader->lengthInSamples <= 0)
        {
            reader.reset();
            converted = dir.getChildFile ("readback-" + f.getFileName() + ".wav");
            if (! cd::decodeToWav (f, converted).wasOk()) return r;
            reader.reset (fm.createReaderFor (converted));
            r.path = "converted";
        }
        else r.path = reader->getFormatName();
        if (reader == nullptr) return r;
        r.rate = reader->sampleRate;
        r.meta = reader->metadataValues;
        r.b.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
        reader->read (&r.b, 0, r.b.getNumSamples(), 0, true, true);
        reader.reset();
        converted.deleteFile();
        return r;
    }

    inline juce::AudioBuffer<float> program (double rate, double seconds)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            // tones, and a sweep under them on each side (a sweep has one best alignment; tones have many)
            const double t = i / rate, fade = juce::jmin (1.0, t * 20.0, (seconds - t) * 20.0), pi2 = 2 * juce::MathConstants<double>::pi;
            const double k = std::log (8000.0 / 100.0) / seconds, sweep = std::sin (pi2 * 100.0 * (std::exp (k * t) - 1.0) / k);
            b.setSample (0, i, (float) (fade * (0.3 * std::sin (pi2 * 440 * t) + 0.15 * std::sin (pi2 * 5000 * t) + 0.2 * sweep)));
            b.setSample (1, i, (float) (fade * (0.25 * std::sin (pi2 * 660 * t) + 0.1 * std::sin (pi2 * 9000 * t) - 0.2 * sweep)));
        }
        return b;
    }

    inline double maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1.0e9;
        double m = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i) m = juce::jmax (m, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return m;
    }

    /** The lag (decoded later than source: positive) that lines them up best, and the SNR there. */
    inline std::pair<int, double> align (const juce::AudioBuffer<float>& src, const juce::AudioBuffer<float>& dec)
    {
        const int n = juce::jmin (src.getNumSamples(), dec.getNumSamples()) - 4200, from = 2400;
        int best = 0; double bestC = -1e30;
        for (int lag = -2048; lag <= 2048; ++lag)
        {
            double c = 0;
            for (int i = from; i < n; i += 3) if (i + lag >= 0 && i + lag < dec.getNumSamples()) c += (double) src.getSample (0, i) * dec.getSample (0, i + lag);
            if (c > bestC) { bestC = c; best = lag; }
        }
        double sig = 0, err = 0;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = from; i < n; ++i)
            {
                const double s = src.getSample (ch, i), d = i + best >= 0 && i + best < dec.getNumSamples() ? dec.getSample (ch, i + best) : 0.0;
                sig += s * s; err += (s - d) * (s - d);
            }
        return { best, 10.0 * std::log10 (sig / juce::jmax (1.0e-30, err)) };
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        const auto source = program (rate, 2.0);
        auto src32 = dir.getChildFile ("fmt-source-32f.wav");
        writeWav (src32, source, rate, 32);

        juce::StringArray missing;
        for (auto& f : cd::formats()) if (! cd::available (f.kind)) missing.add (f.name);
       #if JUCE_MAC
        check (missing.isEmpty(), "Formats: this build writes all nine (" + (missing.isEmpty() ? juce::String ("WAV, AIFF, CAF, FLAC, ALAC, AAC, MP3, Ogg Vorbis, Opus") : "missing: " + missing.joinIntoString (", ")) + ")");
       #else
        check (missing.isEmpty() || missing.joinIntoString (",") == "MP3", "Formats: this build writes " + juce::String ((int) cd::formats().size() - missing.size()) + " of 9"
                                                                          + (missing.isEmpty() ? juce::String() : " (missing: " + missing.joinIntoString (", ") + ")"));
       #endif

        // lossless: every word length, exact
        {
            juce::StringArray bad, done;
            for (auto& f : cd::formats())
            {
                if (f.lossy || ! cd::available (f.kind)) continue;
                for (int bits : f.resolutions)
                {
                    // the render the encoder gets: 16 and 24-bit already quantized (dithered in the app); everything else float
                    auto in = src32;
                    juce::AudioBuffer<float> expect (source);
                    if (bits == 16 || bits == 24)
                    {
                        in = dir.getChildFile ("fmt-source-" + juce::String (bits) + ".wav");
                        writeWav (in, source, rate, bits);
                        juce::AudioFormatManager fm; fm.registerBasicFormats();
                        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (in));
                        expect.setSize (2, (int) r->lengthInSamples);
                        r->read (&expect, 0, expect.getNumSamples(), 0, true, true);
                    }
                    auto out = dir.getChildFile ("fmt-" + juce::String (f.extension) + "-" + juce::String (bits) + "." + f.extension);
                    cd::Options o; o.bits = bits;
                    const auto res = cd::encode (in, out, f.kind, o);
                    const auto back = readBack (engine, out, dir);
                    const double d = res.wasOk() ? maxDiff (expect, back.b) : 1e9;
                    const double allowed = bits == 32 ? 1.0e-8 : 0.0;
                    const auto label = f.name + " " + cd::resolutionName (bits);
                    if (! res.wasOk() || d > allowed || back.rate != rate) bad.add (label + " (" + (res.wasOk() ? "off by " + juce::String (d) + ", " + back.path : res.getErrorMessage()) + ")");
                    else done.add (label);
                    out.deleteFile();
                }
            }
            check (bad.isEmpty() && done.size() == 19, "Formats: " + juce::String (done.size()) + " lossless kinds come back exactly (WAV, AIFF and CAF at 16, 24, 32-bit and 32, 64-bit float; FLAC and ALAC at 16 and 24)"
                                                        + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
        }

        // lossy: in time, the right length, close to the source
        {
            juce::StringArray bad, done;
            for (auto& f : cd::formats())
            {
                if (! f.lossy || ! cd::available (f.kind)) continue;
                auto out = dir.getChildFile ("fmt-lossy." + f.extension);
                const auto res = cd::encode (src32, out, f.kind, {});
                const auto back = readBack (engine, out, dir);
                if (! res.wasOk() || back.b.getNumSamples() == 0) { bad.add (f.name + ": " + (res.wasOk() ? juce::String ("nothing read back") : res.getErrorMessage())); continue; }
                const auto [lag, snr] = align (source, back.b);
                if (snr < 25.0) std::cout << "        " << f.name << ": " << back.b.getNumChannels() << " ch, " << back.b.getNumSamples() << " samples at " << back.rate << ", peak " << back.b.getMagnitude (0, back.b.getNumSamples())
                                          << ", file " << out.getSize() << " bytes" << std::endl;
                const int extra = back.b.getNumSamples() - source.getNumSamples();
                const auto text = f.name + " " + juce::String (snr, 1) + " dB, " + juce::String (lag) + " samples late, " + juce::String (extra) + " extra (" + back.path + ")";
                if (snr < 25.0 || lag != 0 || std::abs (extra) > 2048 || back.rate != 48000.0) bad.add (text); else done.add (text);
                out.deleteFile();
            }
            check (bad.isEmpty() && done.size() >= 3, "Formats: lossy kinds read back in time to the sample and close to the source: " + done.joinIntoString ("; ") + (bad.isEmpty() ? juce::String() : "  FAILED: " + bad.joinIntoString ("; ")));
        }

        // BWF: description and time reference
        {
            auto out = dir.getChildFile ("fmt-bwf.wav");
            cd::Options o; o.bits = 24; o.description = "Tonkori test mix"; o.timeReference = 1728000000;      // 10:00:00 at 48 kHz
            cd::encode (src32, out, cd::Kind::wav, o);
            const auto back = readBack (engine, out, dir);
            const auto tr = back.meta[juce::WavAudioFormat::bwavTimeReference], desc = back.meta[juce::WavAudioFormat::bwavDescription];
            check (tr == "1728000000" && desc == "Tonkori test mix" && back.meta[juce::WavAudioFormat::bwavOriginator] == "Tonkori DAW",
                   "Formats: a BWF export carries its description, originator and time reference (10:00:00 at 48 kHz reads back as " + tr + ")");
            out.deleteFile();
        }

        // high rates, exact
        {
            juce::StringArray bad;
            for (double r : { 352800.0, 384000.0 })
            {
                const auto hi = program (r, 0.25);
                auto in = dir.getChildFile ("fmt-hi-source.wav");
                writeWav (in, hi, r, 24);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                juce::AudioBuffer<float> expect;
                { std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (in)); expect.setSize (2, (int) rd->lengthInSamples); rd->read (&expect, 0, expect.getNumSamples(), 0, true, true); }
                for (auto k : { cd::Kind::wav, cd::Kind::flac, cd::Kind::aiff })
                {
                    auto out = dir.getChildFile ("fmt-hi." + cd::formatFor (k).extension);
                    cd::Options o; o.bits = 24;
                    const auto res = cd::encode (in, out, k, o);
                    const auto back = readBack (engine, out, dir);
                    if (! res.wasOk() || back.rate != r || maxDiff (expect, back.b) > 0.0)
                        bad.add (cd::formatFor (k).name + " at " + juce::String (r / 1000.0, 1) + " kHz (" + (res.wasOk() ? back.path + ", read at " + juce::String (back.rate) + ", " + juce::String (back.b.getNumSamples())
                                                                                                                    + " of " + juce::String (expect.getNumSamples()) + " samples, off by " + juce::String (maxDiff (expect, back.b)) : res.getErrorMessage()) + ")");
                    out.deleteFile();
                }
            }
            check (bad.isEmpty(), "Formats: WAV, FLAC and AIFF at 352.8 kHz (DXD) and 384 kHz come back exactly" + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (", ")));
        }

        // import of what the engine can't open itself
        {
            juce::StringArray converted;
            bool ok = true;
            auto f64 = dir.getChildFile ("fmt-import.wav");
            cd::Options o; o.bits = -64;
            cd::encode (src32, f64, cd::Kind::wav, o);
            const auto a = readBack (engine, f64, dir);
            const double d64 = maxDiff (source, a.b);
            ok = ok && d64 == 0.0;
            juce::String detail = "64-bit float WAV read by " + a.path + ", off by " + juce::String (d64, 9);
            if (a.path == "converted") converted.add ("64-bit float WAV");
            if (cd::available (cd::Kind::opus))
            {
                auto opus = dir.getChildFile ("fmt-import.opus");
                cd::encode (src32, opus, cd::Kind::opus, {});
                const auto b = readBack (engine, opus, dir);
                // macOS reads Ogg Opus itself (in time, as the lossy check shows); elsewhere it is converted
                ok = ok && b.b.getNumSamples() > 90000 && b.path.isNotEmpty();
                detail << "; Opus read by " << b.path << ", " << b.b.getNumSamples() << " samples";
                if (b.path == "converted") converted.add ("Opus");
            }
            check (ok, "Formats: what the engine can't open is converted on import (here: " + (converted.isEmpty() ? juce::String ("nothing needed it") : converted.joinIntoString (", "))
                           + "), Opus comes in whole, and a 64-bit float WAV comes in exactly (" + detail + ")");
        }
    }
}
