// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 3 (Build 53): beds, the speaker bus, output and the basic
// monitor. Written before the code, as docs/DESIGN-IMMERSIVE.md section 4 lists them. EAR's direct-speakers gains are
// in tests/immersive/direct.txt (tools/ear-oracle/gen_direct_vectors.py); the self-test never runs Python.

#include "../src/immersive/ImmersivePlugins.h"

namespace immersiveoutputtest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;

    inline void writeFloatWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
    {
        f.deleteFile();
        juce::WavAudioFormat w;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), 32, {}, 0)); wr != nullptr)
            { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    }

    inline juce::AudioBuffer<float> renderTrack (te::Engine& engine, te::Edit& edit, te::Track& t, double from, double to, int block, int channels, const juce::File& out)
    {
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { &t });
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = block;
        p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) };
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.channelConfig = te::ChannelConfiguration::discreteChannels (channels);
        p.ditheringEnabled = false;
        out.deleteFile();
        double r = 0;
        return readAll (te::Renderer::renderToFile ("immersive", p), r);
    }

    inline juce::AudioBuffer<float> noise (int channels, int samples, int seed, float amp = 0.25f)
    {
        juce::AudioBuffer<float> b (channels, samples);
        juce::Random r (seed);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * amp);
        return b;
    }

    /** Peak level (dBFS) of the spectrum above `fromHz`, Kaiser-windowed (beta 20: sidelobes far below -150 dB). */
    inline double peakAboveDb (const float* x, int n, double rate, double fromHz)
    {
        int order = 0;
        while ((1 << (order + 1)) <= n) ++order;
        const int size = 1 << order;
        auto i0 = [] (double v) { double s = 1, t = 1; for (int k = 1; k < 60; ++k) { t *= (v / (2 * k)) * (v / (2 * k)); s += t; } return s; };
        const double beta = 20.0, norm = i0 (beta);
        std::vector<float> data ((size_t) size * 2, 0.0f);
        double wsum = 0;
        for (int i = 0; i < size; ++i)
        {
            const double r = 2.0 * i / (size - 1) - 1.0;
            const double w = i0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / norm;
            data[(size_t) i] = (float) (x[i] * w);
            wsum += w;
        }
        juce::dsp::FFT fft (order);
        fft.performFrequencyOnlyForwardTransform (data.data());
        double peak = 0;
        for (int k = (int) std::ceil (fromHz / rate * size); k < size / 2; ++k) peak = std::max (peak, (double) data[(size_t) k]);
        return juce::Decibels::gainToDecibels (2.0 * peak / wsum, -300.0);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        const double rate = 48000.0;
        const auto folder = dir.getChildFile ("immersive-output");
        folder.deleteRecursively(); folder.createDirectory();

        // 1. BS.2127's direct-speakers path against EAR, every preset bed to every BS.2051 output
        {
            juce::StringArray lines;
            lines.addLines (juce::File (TONKORI_SOURCE_DIR).getChildFile ("tests/immersive/direct.txt").loadFileAsString());
            int cases = 0, bad = 0;
            double worst = 0;
            juce::String first;
            std::map<juce::String, std::unique_ptr<im::render::DirectSpeakersMatrix>> matrices;
            for (auto& l : lines)
            {
                if (l.startsWith ("#") || l.trim().isEmpty()) continue;
                juce::StringArray head, gains;
                head.addTokens (l.upToFirstOccurrenceOf (":", false, false), " ", {});
                head.removeEmptyStrings();
                gains.addTokens (l.fromFirstOccurrenceOf (":", false, false), " ", {});
                gains.removeEmptyStrings();
                if (head.size() != 3) continue;
                const auto key = head[0] + ">" + head[1];
                auto& m = matrices[key];
                if (m == nullptr) m = std::make_unique<im::render::DirectSpeakersMatrix> (im::preset (head[0]), im::preset (head[1]));
                const int row = head[2].getIntValue();
                ++cases;
                double rowWorst = gains.size() == m->outputs() ? 0.0 : 1.0;
                for (int c = 0; c < std::min (gains.size(), m->outputs()); ++c) rowWorst = std::max (rowWorst, std::abs (m->gain (row, c) - gains[c].getDoubleValue()));
                worst = std::max (worst, rowWorst);
                if (rowWorst > 1e-4) { ++bad; if (first.isEmpty()) first = head[0] + " to " + head[1] + ", channel " + juce::String (row + 1) + " (" + im::preset (head[0]).speakers[(size_t) row].label + ")"; }
            }
            check (cases > 600 && bad == 0, "Immersive beds: " + juce::String (cases) + " bed channels, every preset bed to every BS.2051 output, match EAR's direct-speakers gains within 1e-4 (worst "
                                             + juce::String (worst, 9) + ")" + (first.isEmpty() ? juce::String() : "; first off: " + first));
        }

        // 2. a 7.1.4 bed played to 7.1.4 is bit for bit its input
        const auto bedAudio = noise (12, (int) rate * 3, 53);
        const auto bedFile = folder.getChildFile ("bed-7.1.4.wav");
        writeFloatWav (bedFile, bedAudio, rate);
        auto makeEdit = [&] (const juce::String& name, const juce::String& output)
        {
            auto e = te::createEmptyEdit (engine, folder.getChildFile (name + ".tracktionedit"));
            tonkori::EngineProfile::applyToEdit (*e);
            im::scene::setOutputLayout (*e, im::preset (output), nullptr);
            e->ensureNumberOfAudioTracks (1);
            te::EditFileOperations (*e).save (true, true, false);
            return e;
        };
        {
            auto e = makeEdit ("Bed", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            t->insertWaveClip ("bed", bedFile, { { {}, te::TimePosition::fromSeconds (3.0) }, {} }, false);
            ie::makeBed (*e, *t, "7.1.4", nullptr);
            auto* bus = ie::speakerBus (*e);
            const auto out = bus != nullptr ? renderTrack (engine, *e, *bus, 0.0, 3.0, 512, 12, folder.getChildFile ("bed-out.wav")) : juce::AudioBuffer<float>();
            bool same = out.getNumChannels() == 12 && out.getNumSamples() >= bedAudio.getNumSamples();
            int firstDiff = -1;
            for (int c = 0; same && c < 12; ++c)
                for (int i = 0; i < bedAudio.getNumSamples(); ++i)
                    if (out.getSample (c, i) != bedAudio.getSample (c, i)) { same = false; firstDiff = c; break; }
            check (same, "Immersive beds: a 7.1.4 bed through the speaker bus to 7.1.4 is bit for bit its input (" + juce::String (out.getNumChannels()) + " channels"
                         + (firstDiff >= 0 ? ", channel " + juce::String (firstDiff + 1) + " differs" : juce::String()) + ")");
        }

        // 3. the same bed to 5.1.4: the direct-speakers matrix applied, through the session
        {
            auto e = makeEdit ("Bed514", "5.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            t->insertWaveClip ("bed", bedFile, { { {}, te::TimePosition::fromSeconds (3.0) }, {} }, false);
            ie::makeBed (*e, *t, "7.1.4", nullptr);
            const im::render::DirectSpeakersMatrix m (im::preset ("7.1.4"), im::preset ("5.1.4"));
            auto* bus = ie::speakerBus (*e);
            const auto out = bus != nullptr ? renderTrack (engine, *e, *bus, 0.0, 3.0, 512, 10, folder.getChildFile ("bed514-out.wav")) : juce::AudioBuffer<float>();
            double worst = out.getNumChannels() == 10 ? 0.0 : 1.0;
            for (int c = 0; c < std::min (10, out.getNumChannels()); ++c)
                for (int i = 0; i < bedAudio.getNumSamples(); ++i)
                {
                    double want = 0;
                    for (int r = 0; r < 12; ++r) want += m.gain (r, c) * bedAudio.getSample (r, i);
                    worst = std::max (worst, std::abs (want - out.getSample (c, i)));
                }
            check (worst < 1e-6, "Immersive beds: the 7.1.4 bed on 5.1.4 plays EAR's direct-speakers mix of it (worst " + juce::String (worst, 9) + ")");
        }

        // an object track with a tone and an orbit (X and Y lanes): one turn every 4 s
        auto orbit = [&] (te::Edit& e, te::AudioTrack& t, const juce::File& audio, double seconds, double phase, double z)
        {
            t.insertWaveClip ("object", audio, { { {}, te::TimePosition::fromSeconds (seconds) }, {} }, false);
            im::ObjectMeta m;
            m.position.cartesian = true;
            auto* obj = ie::makeObject (e, t, m, nullptr);
            if (obj == nullptr) return (ie::ObjectPlugin*) nullptr;
            for (double s = 0; s <= seconds + 0.01; s += 0.25)
            {
                const double a = phase + 2.0 * juce::MathConstants<double>::pi * s / 4.0;
                obj->xParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) std::sin (a), 0.0f, nullptr);
                obj->yParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) std::cos (a), 0.0f, nullptr);
            }
            obj->zParam->setParameter ((float) z, juce::dontSendNotification);
            return obj;
        };
        juce::AudioBuffer<float> tone (1, (int) rate * 6);
        for (int i = 0; i < tone.getNumSamples(); ++i) tone.setSample (0, i, 0.5f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / rate));
        const auto toneFile = folder.getChildFile ("tone.wav");
        writeFloatWav (toneFile, tone, rate);

        // 4. a moving object leaves no click: above 5 kHz every speaker stays below -100 dBFS (64-sample blocks)
        {
            auto e = makeEdit ("Orbit", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            auto* obj = orbit (*e, *t, toneFile, 6.0, 0.0, 0.3);
            auto* bus = ie::speakerBus (*e);
            const auto out = bus != nullptr && obj != nullptr ? renderTrack (engine, *e, *bus, 0.0, 6.0, 64, 12, folder.getChildFile ("orbit-out.wav")) : juce::AudioBuffer<float>();
            double worst = -300, loudest = -300;
            for (int c = 0; c < out.getNumChannels(); ++c)
            {
                if (c == 3) continue;                                            // LFE1: silent for objects
                worst = std::max (worst, peakAboveDb (out.getReadPointer (c, (int) rate / 2), (int) rate * 5, rate, 5000.0));
                loudest = std::max (loudest, juce::Decibels::gainToDecibels ((double) out.getMagnitude (c, 0, out.getNumSamples()), -300.0));
            }
            // and it moves: over the turn, each of the four corner speakers of the middle layer is loudest at some time
            std::set<int> loudestAt;
            for (int w = 0; w + 4800 <= out.getNumSamples(); w += 4800)
            {
                int best = -1; float bestRms = 0;
                for (int c = 0; c < out.getNumChannels(); ++c) if (const float r = out.getRMSLevel (c, w, 4800); r > bestRms) { bestRms = r; best = c; }
                loudestAt.insert (best);
            }
            check (loudestAt.size() >= 4, "Immersive objects: the orbiting object moves round the speakers (" + juce::String ((int) loudestAt.size()) + " different speakers loudest over the turn)");
            check (out.getNumChannels() == 12 && loudest > -12.0 && worst < -100.0,
                   "Immersive objects: an object orbiting at 1 kHz leaves no click: above 5 kHz every speaker stays at " + juce::String (worst, 1) + " dBFS (below -100), its loudest " + juce::String (loudest, 1) + " dBFS");
        }

        // 5. offline equals real time: 512-sample blocks (a bounce) and 64 (the device) null below -120 dBFS
        {
            auto e = makeEdit ("Scene", "7.1.4");
            e->ensureNumberOfAudioTracks (9);
            auto tracks = te::getAudioTracks (*e);
            tracks[0]->insertWaveClip ("bed", bedFile, { { {}, te::TimePosition::fromSeconds (3.0) }, {} }, false);
            ie::makeBed (*e, *tracks[0], "7.1.4", nullptr);
            for (int i = 0; i < 8; ++i) orbit (*e, *tracks[1 + i], toneFile, 3.0, i * 0.7, -0.5 + i * 0.15);
            auto* bus = ie::speakerBus (*e);
            const auto offline = renderTrack (engine, *e, *bus, 0.0, 3.0, 512, 12, folder.getChildFile ("scene-512.wav"));
            const auto live = renderTrack (engine, *e, *bus, 0.0, 3.0, 64, 12, folder.getChildFile ("scene-64.wav"));
            double worst = offline.getNumChannels() == 12 && live.getNumChannels() == 12 ? 0.0 : 1.0;
            int wc = -1, wi = -1;
            for (int c = 0; c < std::min (offline.getNumChannels(), live.getNumChannels()); ++c)
                for (int i = 0; i < std::min (offline.getNumSamples(), live.getNumSamples()); ++i)
                    if (const double d = std::abs (offline.getSample (c, i) - live.getSample (c, i)); d > worst) { worst = d; wc = c; wi = i; }
            if (wc >= 0)
                std::cout << "    worst at channel " << wc + 1 << " sample " << wi << ": " << offline.getSample (wc, wi) << " vs " << live.getSample (wc, wi)
                          << " (" << offline.getNumSamples() << " / " << live.getNumSamples() << " samples)" << std::endl;

            check (juce::Decibels::gainToDecibels (worst, -300.0) < -120.0,
                   "Immersive: a bed and 8 moving objects bounced (512-sample blocks) and played (64) null at " + juce::String (juce::Decibels::gainToDecibels (worst, -300.0), 1) + " dBFS (below -120)");
        }

        // 6. the object on the audio thread: no allocation in a minute at 64 samples, and nothing but finite samples
        //    for silent, denormal and NaN inputs and NaN positions, on a one-speaker layout too
        {
            auto e = makeEdit ("Alloc", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            auto* obj = orbit (*e, *t, toneFile, 60.0, 0.3, 0.2);
            if (obj != nullptr)
            {
                te::PluginInitialisationInfo info { te::TimePosition(), rate, 64 };
                obj->baseClassInitialise (info);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);     // its lanes copied
                juce::AudioBuffer<float> buf (12, 64);
                long allocations = 0;
                bool finite = true;
                {
                    tonkori::testalloc::Scope counting;
                    const long before = tonkori::testalloc::count.load();
                    for (juce::int64 pos = 0; pos < (juce::int64) (rate * 60); pos += 64)
                    {
                        for (int i = 0; i < 64; ++i) buf.setSample (0, i, 0.3f * (float) std::sin (0.13 * (double) (pos + i)));
                        te::PluginRenderContext rc (&buf, 0, 64, nullptr, 0.0, { te::TimePosition::fromSamples (pos, rate), te::TimePosition::fromSamples (pos + 64, rate) }, true, false, false, false);
                        obj->applyToBuffer (rc);
                    }
                    allocations = tonkori::testalloc::count.load() - before;
                }
                for (int c = 0; c < 12; ++c) for (int i = 0; i < 64; ++i) finite = finite && std::isfinite (buf.getSample (c, i));
                check (allocations == 0 && finite, "Immersive objects: a minute of an orbiting object at 64 samples allocates " + juce::String (allocations) + " times on the audio thread (none allowed)");

                // edges
                obj->xParam->getCurve().clear (nullptr);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                bool allFinite = true;
                auto run = [&] (float value, float x)
                {
                    obj->xParam->setParameter (x, juce::dontSendNotification);
                    for (int b = 0; b < 4; ++b)
                    {
                        for (int i = 0; i < 64; ++i) buf.setSample (0, i, value);
                        te::PluginRenderContext rc (&buf, 0, 64, nullptr, 0.0, { te::TimePosition::fromSamples (b * 64, rate), te::TimePosition::fromSamples (b * 64 + 64, rate) }, true, false, false, false);
                        obj->applyToBuffer (rc);
                        for (int c = 0; c < 12; ++c) for (int i = 0; i < 64; ++i) allFinite = allFinite && std::isfinite (buf.getSample (c, i));
                    }
                };
                run (0.0f, 0.5f);
                run (1.0e-40f, 0.5f);
                run (std::numeric_limits<float>::quiet_NaN(), 0.5f);
                run (0.3f, std::numeric_limits<float>::quiet_NaN());
                obj->baseClassDeinitialise();
                im::Layout one; one.id = "one"; one.name = "One";
                im::Speaker s; s.label = "M+000"; one.speakers.push_back (s);
                im::scene::setOutputLayout (*e, one, nullptr);
                obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
                run (0.3f, 0.2f);
                obj->baseClassDeinitialise();
                check (allFinite, "Immersive objects: silent, denormal and NaN input, a NaN position and a one-speaker layout give finite samples only");
            }
            else check (false, "Immersive objects: the Object plug-in was not made");
        }

        // 7. the monitor: each speaker's trim, delay (exact to the sample), mute, and a solo
        {
            auto e = makeEdit ("Monitor", "5.1");
            auto layout = im::preset ("5.1");
            layout.speakers[0].trimDb = -6.0f;
            layout.speakers[1].delayMs = 1000.0 * 10.0 / rate;      // 10 samples
            layout.speakers[2].muted = true;
            im::scene::setOutputLayout (*e, layout, nullptr);
            auto* bus = ie::ensureSpeakerBus (*e, nullptr);
            auto* mon = bus != nullptr ? ie::rendererOn<ie::MonitorPlugin> (*bus) : nullptr;
            if (mon == nullptr) { check (false, "Immersive monitor: the Monitor is on the speaker bus"); return; }
            mon->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
            auto in = noise (6, 256, 7);
            auto buf = in;
            for (int b = 0; b < 4; ++b)
            {
                te::PluginRenderContext rc (&buf, b * 64, 64, nullptr, 0.0, { te::TimePosition::fromSamples (b * 64, rate), te::TimePosition::fromSamples (b * 64 + 64, rate) }, true, false, false, false);
                mon->applyToBuffer (rc);
            }
            // the trim in 64-bit, rounded once (main line, 16 Dec; it was a 32-bit multiply)
            const double trim = juce::Decibels::decibelsToGain (-6.0);
            bool trimOk = true, delayOk = true, muteOk = true, restOk = true;
            for (int i = 0; i < 256; ++i)
            {
                trimOk = trimOk && buf.getSample (0, i) == (float) ((double) in.getSample (0, i) * trim);
                delayOk = delayOk && buf.getSample (1, i) == (i < 10 ? 0.0f : in.getSample (1, i - 10));
                muteOk = muteOk && buf.getSample (2, i) == 0.0f;
                for (int c = 3; c < 6; ++c) restOk = restOk && buf.getSample (c, i) == in.getSample (c, i);
            }
            check (trimOk && delayOk && muteOk && restOk, "Immersive monitor: speaker 1 trimmed -6 dB, speaker 2 delayed exactly 10 samples, speaker 3 muted, the rest untouched");

            // the same on the engine's 64-bit block
            {
                mon->baseClassDeinitialise();
                mon->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
                juce::AudioBuffer<double> in64 (6, 256), buf64 (6, 256);
                for (int c = 0; c < 6; ++c) for (int i = 0; i < 256; ++i) in64.setSample (c, i, (double) in.getSample (c, i) * (1.0 + 1.0e-9 * (i + 1)));
                buf64.makeCopyOf (in64);
                for (int b = 0; b < 4; ++b)
                {
                    te::PluginRenderContext rc (nullptr, b * 64, 64, nullptr, 0.0, { te::TimePosition::fromSamples (b * 64, rate), te::TimePosition::fromSamples (b * 64 + 64, rate) }, true, false, false, false);
                    rc.destBufferDouble = &buf64;
                    mon->applyToBuffer (rc);
                }
                bool ok64 = true;
                for (int i = 0; i < 256; ++i)
                {
                    ok64 = ok64 && buf64.getSample (0, i) == in64.getSample (0, i) * trim;
                    // the delay line still holds the run before's last 10 samples (32-bit ones): they come out first
                    ok64 = ok64 && buf64.getSample (1, i) == (i < 10 ? (double) in.getSample (1, 246 + i) : in64.getSample (1, i - 10));
                    ok64 = ok64 && buf64.getSample (2, i) == 0.0;
                    for (int c = 3; c < 6; ++c) ok64 = ok64 && buf64.getSample (c, i) == in64.getSample (c, i);
                }
                check (ok64, "Immersive monitor, 64-bit: the same trim, exact delay, mute and untouched speakers on a 64-bit block, at full precision");
            }
            mon->setSolo ({ 4 });
            buf = in;
            te::PluginRenderContext rc (&buf, 0, 256, nullptr, 0.0, { te::TimePosition(), te::TimePosition::fromSamples (256, rate) }, true, false, false, false);
            mon->applyToBuffer (rc);
            bool soloOk = true;
            for (int c = 0; c < 6; ++c) if (c != 4) soloOk = soloOk && buf.getMagnitude (c, 0, 256) == 0.0f;
            check (soloOk && buf.getMagnitude (4, 0, 256) > 0.0f, "Immersive monitor: a solo leaves only that speaker playing");
            mon->baseClassDeinitialise();
        }
    }
}
