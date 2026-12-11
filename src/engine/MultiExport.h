#pragma once

#include <JuceHeader.h>
#include "AudioCodec.h"
#include "Resample.h"
#include "Dither.h"

/*  Build 51, row 7: several formats from one render.

    The mix is rendered once, through the master bus, in 32-bit float at the session rate. Every file is made from
    that one render: converted to its rate (one conversion per rate, shared by the formats that use it), dithered to
    its word length (16 and 24-bit, with the chosen dither), then written with its metadata: the title, the session as
    its description (the BWF chunk in a WAV, a comment tag elsewhere), and for a WAV the time reference at its own
    rate. Each file is read back as a player would, and a log beside them says what was done, once. */

namespace tonkori::multiexport
{
    namespace cd = tonkori::codec;

    struct Target
    {
        cd::Kind kind = cd::Kind::wav;
        int bits = 24;        // lossless word length (16, 24, 32; -32 float)
        int kbps = 0;         // lossy bit rate (0: the format's default)
        int rate = 0;         // 0: the session rate
    };

    inline juce::String rateName (int rate)
    {
        return rate % 1000 == 0 ? juce::String (rate / 1000) + " kHz" : juce::String (rate / 1000.0, 1) + " kHz";
    }

    /** The rate a target is written at, for a mix rendered at `renderRate`. */
    inline int rateOf (const Target& t, int renderRate)
    {
        const int want = t.rate > 0 ? t.rate : renderRate;
        return cd::formatFor (t.kind).lossy ? cd::rateFor (t.kind, want) : want;
    }

    /** "WAV 24-bit 96 kHz", "MP3 320 kb/s 44.1 kHz" */
    inline juce::String describe (const Target& t, int renderRate)
    {
        const auto& f = cd::formatFor (t.kind);
        const juce::String q = f.lossy ? juce::String (t.kbps > 0 ? t.kbps : f.bitRates.front()) + " kb/s" : cd::resolutionName (t.bits);
        return f.name.upToFirstOccurrenceOf (" (", false, false) + " " + q + " " + rateName (rateOf (t, renderRate));
    }

    /** The file for a target: the export's name, then what makes it different from the others ("Mix 24-96.wav"). */
    inline juce::File fileFor (const juce::File& folder, const juce::String& base, const Target& t, int renderRate)
    {
        const auto& f = cd::formatFor (t.kind);
        const int r = rateOf (t, renderRate);
        const juce::String rk = r % 1000 == 0 ? juce::String (r / 1000) : juce::String (r / 1000.0, 1);
        const juce::String q = f.lossy ? juce::String (t.kbps > 0 ? t.kbps : f.bitRates.front()) : juce::String (std::abs (t.bits)) + (t.bits < 0 ? "f" : "");
        return folder.getChildFile (base + " " + q + "-" + rk + "." + f.extension);
    }

    /** The targets, as kept between launches: "wav:24:96000;wav:16:44100;mp3:320:44100" (a lossy target's number is its bit rate). */
    inline juce::String toString (const std::vector<Target>& ts)
    {
        juce::StringArray s;
        for (auto& t : ts)
            s.add (cd::formatFor (t.kind).extension + ":" + juce::String (cd::formatFor (t.kind).lossy ? t.kbps : t.bits) + ":" + juce::String (t.rate));
        return s.joinIntoString (";");
    }

    inline std::vector<Target> fromString (const juce::String& text)
    {
        std::vector<Target> out;
        for (auto& item : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto p = juce::StringArray::fromTokens (item, ":", {});
            if (p.size() != 3) continue;
            for (auto& f : cd::formats())
                if (f.extension == p[0] && cd::available (f.kind))
                {
                    Target t;
                    t.kind = f.kind;
                    if (f.lossy) t.kbps = p[1].getIntValue(); else t.bits = p[1].getIntValue();
                    t.rate = p[2].getIntValue();
                    out.push_back (t);
                    break;
                }
        }
        return out;
    }

    inline std::vector<Target> defaults()
    {
        std::vector<Target> d { { cd::Kind::wav, 24, 0, 96000 }, { cd::Kind::wav, 16, 0, 44100 } };
        if (cd::available (cd::Kind::mp3)) d.push_back ({ cd::Kind::mp3, 0, 320, 44100 });
        return d;
    }

    struct Report
    {
        juce::Array<juce::File> files;
        juce::StringArray log;
        int renderPasses = 0;
        juce::String error;            // empty when every file was written and read back
        juce::File logFile;
    };

    /** One step with its own progress (the app shows a window with Cancel; a test just runs it). */
    using Step = std::function<bool (const juce::String& title, std::function<bool (std::function<bool (double)>)>)>;

    /** Renders once with `render` (it writes a 32-bit float WAV at the session rate to the file it is given and
        returns it, or an empty File when cancelled or failed), then writes every target from it. */
    inline Report run (std::function<juce::File (const juce::File&)> render, const std::vector<Target>& targets,
                       const juce::File& folder, const juce::String& base, cd::Options meta, double startSeconds,
                       tonkori::dither::Shape shape, juce::AudioFormatManager& fm, Step step)
    {
        Report rep;
        if (targets.empty()) { rep.error = "No formats chosen"; return rep; }
        folder.createDirectory();
        const auto temp = folder.getChildFile (base + ".export-render.wav");
        const auto began = juce::Time::getMillisecondCounterHiRes();
        auto rendered = render (temp);
        ++rep.renderPasses;
        if (! rendered.existsAsFile()) { rep.error = "The render did not finish"; temp.deleteFile(); return rep; }
        int renderRate = 0;
        double seconds = 0;
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (rendered));
            if (r != nullptr) { renderRate = juce::roundToInt (r->sampleRate); seconds = (double) r->lengthInSamples / r->sampleRate; }
        }
        if (renderRate <= 0) { rep.error = "The render could not be read"; rendered.deleteFile(); return rep; }
        rep.log.add ("Tonkori DAW export, " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H:%M:%S"));
        rep.log.add ("Render pass 1, the only one: the mix through the master bus, 32-bit float at " + rateName (renderRate) + ", "
                     + juce::String (seconds, 2) + " s of audio in " + juce::String ((juce::Time::getMillisecondCounterHiRes() - began) / 1000.0, 2) + " s");

        // one conversion per rate, shared by every format written at that rate
        std::map<int, juce::File> atRate { { renderRate, rendered } };
        std::vector<juce::File> scratch;
        for (auto& t : targets)
        {
            const int r = rateOf (t, renderRate);
            if (atRate.count (r)) continue;
            const auto f = folder.getChildFile (base + ".export-" + juce::String (r) + ".wav");
            juce::StringArray users;
            for (auto& u : targets) if (rateOf (u, renderRate) == r) users.add (describe (u, renderRate));
            const bool ok = step ("Converting to " + rateName (r) + "...", [&] (std::function<bool (double)> p) { return tonkori::src::resampleFile (rendered, f, r, fm, p); });
            scratch.push_back (f);
            if (! ok) { rep.error = "Conversion to " + rateName (r) + " stopped"; break; }
            atRate[r] = f;
            rep.log.add ("Converted once to " + rateName (r) + " from the render (140 dB SRC), for " + users.joinIntoString (", "));
        }

        for (auto& t : targets)
        {
            if (rep.error.isNotEmpty()) break;
            const auto& fmt = cd::formatFor (t.kind);
            const int r = rateOf (t, renderRate);
            const auto out = fileFor (folder, base, t, renderRate);
            auto source = atRate[r];
            juce::String how;
            if (! fmt.lossy && (t.bits == 16 || t.bits == 24))
            {
                const auto q = folder.getChildFile (base + ".export-" + juce::String (r) + "-" + juce::String (t.bits) + ".wav");
                const bool ok = step ("Dithering to " + juce::String (t.bits) + "-bit...", [&] (std::function<bool (double)> p)
                                      { return tonkori::dither::requantiseFile (source, q, t.bits, shape, fm, p); });
                scratch.push_back (q);
                if (! ok) { rep.error = "Dithering stopped"; break; }
                source = q;
                how = "dithered to " + juce::String (t.bits) + "-bit (" + tonkori::dither::shapeNames()[(int) shape] + "), ";
            }
            auto o = meta;
            if (fmt.lossy) o.kbps = t.kbps > 0 ? t.kbps : fmt.bitRates.front(); else o.bits = t.bits;
            o.timeReference = (juce::int64) std::llround (startSeconds * r);
            juce::Result written = juce::Result::ok();
            step ("Writing " + out.getFileName() + "...", [&] (std::function<bool (double)> p) { written = cd::encode (source, out, t.kind, o, p); return written.wasOk(); });
            if (! written.wasOk()) { rep.error = out.getFileName() + ": " + written.getErrorMessage(); out.deleteFile(); break; }

            // read back as a player would: it opens, at its rate, and carries its metadata
            const auto pr = cd::probe (out);
            juce::StringArray tags;
            if (pr.tags["title"] == o.title) tags.add ("title"); else rep.error = out.getFileName() + " lost its title";
            const bool hasDescription = pr.tags["description"] == o.description || pr.tags["comment"] == o.description;
            if (hasDescription) tags.add (t.kind == cd::Kind::wav ? "BWF description" : "comment");
            else if (rep.error.isEmpty()) rep.error = out.getFileName() + " lost its description";
            if (t.kind == cd::Kind::wav)
            {
                if (pr.tags["time_reference"].getLargeIntValue() == o.timeReference) tags.add ("time reference " + juce::String (o.timeReference));
                else if (rep.error.isEmpty()) rep.error = out.getFileName() + " has the wrong time reference";
            }
            if (! pr.opened || pr.rate != r) rep.error = out.getFileName() + " did not open at " + rateName (r);
            rep.files.add (out);
            rep.log.add (describe (t, renderRate) + ": " + out.getFileName() + ", " + how + "written from the render; read back: "
                         + juce::String (pr.rate) + " Hz, " + juce::String (pr.channels) + " ch, " + pr.codec + "; " + tags.joinIntoString (", "));
        }
        for (auto& f : scratch) f.deleteFile();
        rendered.deleteFile();
        if (rep.error.isNotEmpty()) { rep.log.add ("Stopped: " + rep.error); for (auto& f : rep.files) f.deleteFile(); rep.files.clear(); }
        else rep.log.add (juce::String (rep.files.size()) + " files from one render pass");
        rep.logFile = folder.getChildFile (base + " export log.txt");
        rep.logFile.replaceWithText (rep.log.joinIntoString ("\n") + "\n");
        return rep;
    }
}
