// Included by EngineSelfTest.cpp. Build 57 (main line): File > Convert to Ambisonics (group 121). Written before the code.
// A mono or stereo file becomes ambiX or FuMa of order 1 to 3: a mono source sits where it is put (decoded loudest
// toward it, in azimuth and in height); a stereo pair keeps left on the left and right on the right, at the width
// chosen; the file reads back with the order and format it was written in; a session gets each file as an ambisonic
// bed; and what cannot be converted says why.

namespace ambiconverttest
{
    namespace ic = tonkori::immersive::convert;
    namespace ambi = tonkori::immersive::ambi;

    /** A sampling decoder's response toward a direction (azimuth left-positive, degrees). */
    inline double toward (const juce::AudioBuffer<float>& acn, int sample, double az, double el)
    {
        const int order = ambi::orderForChannels (acn.getNumChannels());
        std::vector<double> y ((size_t) ambi::channelsForOrder (order));
        ambi::encode (az, el, order, y.data());
        double s = 0;
        for (int c = 0; c < acn.getNumChannels(); ++c) s += y[(size_t) c] * acn.getSample (c, sample);
        return s;
    }

    /** The loudest of 72 directions around the horizon (every 5 degrees), as an azimuth in -180..180. */
    inline double loudestAzimuth (const juce::AudioBuffer<float>& acn, int sample, double el = 0.0)
    {
        double best = -1e9, at = 0;
        for (int k = 0; k < 72; ++k)
        {
            const double az = -180.0 + 5.0 * k;
            const double v = toward (acn, sample, az, el);
            if (v > best) { best = v; at = az; }
        }
        return at;
    }

    inline juce::File writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream());
        auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
        if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        const int n = 4800;
        juce::AudioBuffer<float> mono (1, n);
        for (int i = 0; i < n; ++i) mono.setSample (0, i, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / rate)));
        const int probe = n / 2 + 27;   // a sample well away from zero

        // 1. mono: placed where asked, at each order; the omni channel carries the source at unity (SN3D)
        {
            bool placed = true, omni = true;
            juce::String detail;
            for (int order = 1; order <= 3; ++order)
            {
                ic::Options o;
                o.order = order;
                o.azimuth = 60.0;
                o.elevation = 0.0;
                juce::String err;
                auto acn = ic::encode (mono, o, err);
                if (acn.getNumChannels() != ambi::channelsForOrder (order) || err.isNotEmpty()) { placed = false; detail << " order " << order << ": " << err; continue; }
                // the sampled signal changes sign; use the probe's sign so "loudest" means toward the source
                juce::AudioBuffer<float> pos (acn);
                if (mono.getSample (0, probe) < 0) pos.applyGain (-1.0f);
                const double az = loudestAzimuth (pos, probe);
                if (std::abs (az - 60.0) > 5.0) { placed = false; detail << " order " << order << " loudest at " << az; }
                if (std::abs (acn.getSample (0, probe) - mono.getSample (0, probe)) > 1e-5f) omni = false;
            }
            check (placed, "Convert to Ambisonics: a mono file at 60 degrees left decodes loudest toward 60 degrees, orders 1, 2 and 3" + detail);
            check (omni, "Convert to Ambisonics: the omni channel (W, ACN 0, SN3D) carries the mono source at unity");

            ic::Options up;
            up.order = 3; up.azimuth = -30.0; up.elevation = 45.0;
            juce::String err;
            auto acn = ic::encode (mono, up, err);
            if (mono.getSample (0, probe) < 0) acn.applyGain (-1.0f);
            const double high = toward (acn, probe, -30.0, 45.0), level = toward (acn, probe, -30.0, 0.0), below = toward (acn, probe, -30.0, -45.0);
            check (high > level && level > below && loudestAzimuth (acn, probe, 45.0) == -30.0,
                   "Convert to Ambisonics: a mono file at 30 degrees right and 45 up decodes loudest up and to the right");
        }

        // 2. stereo: left stays left, right stays right, at the width chosen
        {
            bool sides = true;
            juce::String detail;
            for (double width : { 30.0, 45.0, 90.0 })
            {
                ic::Options o;
                o.order = 3;
                o.spread = width;
                juce::AudioBuffer<float> left (2, n), right (2, n);
                left.clear(); right.clear();
                left.copyFrom (0, 0, mono, 0, 0, n);
                right.copyFrom (1, 0, mono, 0, 0, n);
                juce::String err;
                auto l = ic::encode (left, o, err), r = ic::encode (right, o, err);
                if (mono.getSample (0, probe) < 0) { l.applyGain (-1.0f); r.applyGain (-1.0f); }
                const double la = loudestAzimuth (l, probe), ra = loudestAzimuth (r, probe);
                if (std::abs (la - width) > 5.0 || std::abs (ra + width) > 5.0) { sides = false; detail << " width " << width << ": left at " << la << ", right at " << ra; }
            }
            check (sides, "Convert to Ambisonics: a stereo file keeps left on the left and right on the right, at 30, 45 and 90 degrees" + detail);
        }

        // 3. files: each order as ambiX and FuMa reads back with its order and format; more than two channels refused
        {
            auto folder = dir.getChildFile ("ambi-convert");
            folder.deleteRecursively();
            folder.createDirectory();
            juce::AudioBuffer<float> st (2, n);
            st.copyFrom (0, 0, mono, 0, 0, n);
            st.copyFrom (1, 0, mono, 0, 0, n);
            st.applyGain (1, 0, n, 0.5f);
            const auto src = writeWav (folder.getChildFile ("pair.wav"), st, rate);
            bool readBack = true;
            juce::String detail;
            for (int order = 1; order <= 3; ++order)
                for (auto fmt : { tonkori::immersive::bformat::Format::ambiX, tonkori::immersive::bformat::Format::fuma })
                {
                    ic::Options o;
                    o.order = order;
                    o.format = fmt;
                    const auto r = ic::convertFile (src, folder, o);
                    tonkori::immersive::bformat::File back;
                    juce::String err;
                    const bool fuma = fmt == tonkori::immersive::bformat::Format::fuma;
                    if (r.error.isNotEmpty() || ! r.file.existsAsFile() || ! tonkori::immersive::bformat::read (r.file, back, err))
                    { readBack = false; detail << " order " << order << (fuma ? " FuMa: " : " ambiX: ") << r.error << err; continue; }
                    if (back.order != order || back.source != (fuma ? "FuMa" : "ambiX") || back.audio.getNumSamples() != n
                        || ! r.file.hasFileExtension (fuma ? "amb" : "wav") || r.file.getParentDirectory() != folder)
                    { readBack = false; detail << " order " << order << " read back as order " << back.order << " " << back.source; }
                    // read back to ambiX, W is the two channels' sum, whatever the format
                    const float w = st.getSample (0, probe) + st.getSample (1, probe);
                    if (std::abs (back.audio.getSample (0, probe) - w) > 2e-4f) { readBack = false; detail << " order " << order << " W " << back.audio.getSample (0, probe) << " not " << w; }
                }
            check (readBack, "Convert to Ambisonics: ambiX and FuMa files of orders 1 to 3 are written next to the original and read back with their order, format and W" + detail);

            juce::AudioBuffer<float> three (3, 480);
            three.clear();
            const auto many = writeWav (folder.getChildFile ("three.wav"), three, rate);
            const auto refused = ic::convertFile (many, folder, ic::Options {});
            check (refused.error.contains ("3 channels") && ! refused.file.existsAsFile(), "Convert to Ambisonics: a file of 3 channels is refused, saying why (" + refused.error + ")");
            const auto none = ic::convertFile (folder.getChildFile ("missing.wav"), folder, ic::Options {});
            check (none.error.isNotEmpty(), "Convert to Ambisonics: a file that cannot be read says so (" + none.error + ")");
            const auto again = ic::convertFile (src, folder, ic::Options {});
            check (again.error.isEmpty() && again.file.existsAsFile() && again.file.getFileName() != "pair ambiX O3.wav",
                   "Convert to Ambisonics: converting again never overwrites the last one (" + again.file.getFileName() + ")");
        }

        // 4. into the session: each file as an ambisonic bed of the order chosen, undone in one step
        {
            tonkori::immersive::engine::registerAmbisonicType (engine);
            auto folder = dir.getChildFile ("ambi-convert-session");
            folder.deleteRecursively();
            folder.createDirectory();
            auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Convert.tracktionedit"));
            tonkori::EngineProfile::applyToEdit (*edit);
            tonkori::immersive::scene::setOutputLayout (*edit, tonkori::immersive::preset ("7.1.4"), nullptr);
            edit->ensureNumberOfAudioTracks (1);
            const auto src = writeWav (folder.getChildFile ("voice.wav"), mono, rate);
            // the session's own tracks, leaving out the speaker bus a first bed brings with it
            auto own = [&edit]
            {
                int k = 0;
                auto* bus = tonkori::immersive::engine::speakerBus (*edit);
                for (auto* t : te::getAudioTracks (*edit)) if (t != bus) ++k;
                return k;
            };
            const int before = own();
            edit->getUndoManager().beginNewTransaction ("Convert to Ambisonics");
            ic::Options o;
            o.order = 2;
            o.azimuth = 90.0;
            const auto r = ic::addToSession (*edit, src, folder.getChildFile ("Audio"), o, te::TimePosition(), &edit->getUndoManager());
            bool bed = false;
            if (r.track != nullptr)
                if (auto* b = tonkori::immersive::engine::rendererOn<tonkori::immersive::engine::AmbisonicBedPlugin> (*r.track))
                    bed = b->order.get() == 2;
            const int after = own();
            edit->getUndoManager().undo();
            const int undone = own();
            check (r.error.isEmpty() && bed && after == before + 1 && undone == before,
                   "Convert to Ambisonics: into the session, a mono file becomes an ambisonic bed of order 2 on a track of its own, undone in one step"
                       + (r.error.isEmpty() ? juce::String() : ": " + r.error)
                       + (bed ? juce::String() : juce::String (" (no bed of order 2)"))
                       + " (tracks " + juce::String (before) + ", " + juce::String (after) + ", after Undo " + juce::String (undone) + ")");
        }
    }
}
