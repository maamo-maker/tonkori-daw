// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 9 in the session (Build 55, main line): the ambisonic bed
// (a 4, 9 or 16-channel track decoded to the speaker bus by phase 9's decoder) and B-format files in and out through
// the session. Written before the code. Phase 9's own maths (harmonics, decoders against EAR, the files) is group 78.

#include "../src/immersive/AmbisonicBed.h"
#include "../src/immersive/BFormatSession.h"

namespace immersiveambitest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace ambi = tonkori::immersive::ambi;
    namespace bf = tonkori::immersive::bformat;

    inline juce::AudioBuffer<float> noise (int channels, int samples, int seed, float amp = 0.1f)
    {
        juce::AudioBuffer<float> b (channels, samples);
        juce::Random r (seed);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * amp);
        return b;
    }

    /** A mono signal encoded to ambiX (ACN, SN3D) from one direction. */
    inline juce::AudioBuffer<float> planeWave (double az, double el, int order, const juce::AudioBuffer<float>& mono)
    {
        const int n = ambi::channelsForOrder (order);
        std::vector<double> y ((size_t) n);
        ambi::encode (az, el, order, y.data());
        juce::AudioBuffer<float> b (n, mono.getNumSamples());
        for (int c = 0; c < n; ++c) for (int i = 0; i < mono.getNumSamples(); ++i) b.setSample (c, i, (float) (y[(size_t) c] * mono.getSample (0, i)));
        return b;
    }

    /** What phase 9's decoder makes of `in` on `layout`, as float. */
    inline juce::AudioBuffer<float> decoded (const im::Layout& layout, int order, const juce::AudioBuffer<float>& in)
    {
        ambi::Decoder d (layout, order);
        const int n = in.getNumSamples();
        std::vector<std::vector<double>> bus ((size_t) layout.channels(), std::vector<double> ((size_t) n, 0.0));
        std::vector<double*> bp;
        for (auto& v : bus) bp.push_back (v.data());
        d.process (in.getArrayOfReadPointers(), n, bp.data());
        juce::AudioBuffer<float> out (layout.channels(), n);
        for (int c = 0; c < layout.channels(); ++c) for (int i = 0; i < n; ++i) out.setSample (c, i, (float) bus[(size_t) c][(size_t) i]);
        return out;
    }

    inline double worstDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int samples)
    {
        if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() < samples || b.getNumSamples() < samples) return 1e9;
        double w = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < samples; ++i) w = std::max (w, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return w;
    }

    inline int loudest (const juce::AudioBuffer<float>& b, int samples)
    {
        int best = -1;
        double top = -1;
        for (int c = 0; c < b.getNumChannels(); ++c)
        {
            const double r = b.getRMSLevel (c, 0, std::min (samples, b.getNumSamples()));
            if (r > top) { top = r; best = c; }
        }
        return best;
    }

    inline juce::AudioBuffer<float> renderBus (te::Engine& engine, te::Edit& edit, int channels, double seconds, const juce::File& out)
    {
        auto* bus = ie::speakerBus (edit);
        if (bus == nullptr) return {};
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { bus });
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.channelConfig = te::ChannelConfiguration::discreteChannels (channels);
        p.ditheringEnabled = false;
        out.deleteFile();
        double r = 0;
        return readAll (te::Renderer::renderToFile ("immersive ambisonics", p), r);
    }

    inline void writeFloatWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
    {
        f.deleteFile();
        juce::WavAudioFormat w;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), 32, {}, 0)); wr != nullptr)
            { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        ie::registerAmbisonicType (engine);
        const double rate = 48000.0;
        const int seconds = 2, frames = (int) rate * seconds;
        const auto folder = dir.getChildFile ("immersive-ambisonics");
        folder.deleteRecursively(); folder.createDirectory();

        auto makeEdit = [&] (const juce::String& name, const juce::String& output)
        {
            auto e = te::createEmptyEdit (engine, folder.getChildFile (name + ".tracktionedit"));
            tonkori::EngineProfile::applyToEdit (*e);
            im::scene::setOutputLayout (*e, im::preset (output), nullptr);
            e->ensureNumberOfAudioTracks (1);
            te::EditFileOperations (*e).save (true, true, false);
            return e;
        };

        // 1. the order comes from the track's channel count: 4, 9 or 16; anything else is refused in words
        {
            auto e = makeEdit ("Orders", "7.1.4");
            e->ensureNumberOfAudioTracks (4);
            auto tracks = te::getAudioTracks (*e);
            juce::String err1, err2, err3, errBad;
            auto* a = ie::makeAmbisonicBed (*e, *tracks[0], 4, nullptr, err1);
            auto* b = ie::makeAmbisonicBed (*e, *tracks[1], 9, nullptr, err2);
            auto* c = ie::makeAmbisonicBed (*e, *tracks[2], 16, nullptr, err3);
            auto* bad = ie::makeAmbisonicBed (*e, *tracks[3], 6, nullptr, errBad);
            check (a != nullptr && b != nullptr && c != nullptr && a->order.get() == 1 && b->order.get() == 2 && c->order.get() == 3
                       && bad == nullptr && errBad.contains ("4, 9 or 16") && ie::rendererOn<ie::AmbisonicBedPlugin> (*tracks[3]) == nullptr,
                   "Ambisonic bed: 4, 9 and 16 channels make first, second and third order; 6 channels are refused (\"" + errBad + "\") and the track is left as it was");
            check (a != nullptr && tracks[0]->getOutput().getDestinationTrack() == ie::speakerBus (*e),
                   "Ambisonic bed: the track plays to the speaker bus");
        }

        // 2. through the session: a third-order bed of noise, rendered on the speaker bus, is phase 9's decoder's output
        const auto hoa = noise (16, frames, 81);
        const auto hoaFile = folder.getChildFile ("third order.wav");
        writeFloatWav (hoaFile, hoa, rate);
        {
            auto e = makeEdit ("Decode", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            t->insertWaveClip ("hoa", hoaFile, { { {}, te::TimePosition::fromSeconds ((double) seconds) }, {} }, false);
            juce::String err;
            ie::makeAmbisonicBed (*e, *t, 16, nullptr, err);
            const auto out = renderBus (engine, *e, 12, (double) seconds, folder.getChildFile ("decode 7.1.4.wav"));
            const double w = worstDiff (out, decoded (im::preset ("7.1.4"), 3, hoa), frames);
            check (w < 1e-6, "Ambisonic bed: third-order noise through the session to 7.1.4 equals phase 9's decoder within 1e-6 (worst " + juce::String (w, 9) + ", "
                                 + juce::String (out.getNumChannels()) + " channels)");

            // the output layout changed: the bed decodes to the new one
            im::scene::setOutputLayout (*e, im::preset ("5.1.4"), nullptr);
            const auto out2 = renderBus (engine, *e, 10, (double) seconds, folder.getChildFile ("decode 5.1.4.wav"));
            const double w2 = worstDiff (out2, decoded (im::preset ("5.1.4"), 3, hoa), frames);
            check (w2 < 1e-6, "Ambisonic bed: the output layout changed to 5.1.4, the same bed decodes to it within 1e-6 (worst " + juce::String (w2, 9) + ")");
        }

        // 3. a plane wave from -100 degrees on a third-order bed comes out loudest at M-090
        {
            auto e = makeEdit ("Plane", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            const auto wave = planeWave (-100.0, 0.0, 3, noise (1, frames, 7));
            const auto f = folder.getChildFile ("plane -100.wav");
            writeFloatWav (f, wave, rate);
            t->insertWaveClip ("plane", f, { { {}, te::TimePosition::fromSeconds ((double) seconds) }, {} }, false);
            juce::String err;
            ie::makeAmbisonicBed (*e, *t, 16, nullptr, err);
            const auto out = renderBus (engine, *e, 12, (double) seconds, folder.getChildFile ("plane out.wav"));
            const int top = out.getNumChannels() == 12 ? loudest (out, frames) : -1;
            check (top >= 0 && im::preset ("7.1.4").speakers[(size_t) top].label == "M-090",
                   "Ambisonic bed: a third-order plane wave from -100 degrees is loudest at M-090 ("
                       + (top >= 0 ? im::preset ("7.1.4").speakers[(size_t) top].label : juce::String ("nothing")) + ")");
        }

        // 4. import: a first-order FuMa .amb arrives as an ambiX clip on a new ambisonic bed track, one Undo removes it
        {
            auto e = makeEdit ("Import", "7.1.4");
            const auto first = planeWave (40.0, 20.0, 1, noise (1, frames, 9));
            const auto amb = folder.getChildFile ("first order.amb");
            juce::String err;
            const bool wrote = bf::writeFuMa (amb, first, rate, err);
            const int before = te::getAudioTracks (*e).size();
            e->getUndoManager().beginNewTransaction();
            const auto r = bf::importFile (*e, amb, te::TimePosition(), folder.getChildFile ("Audio Files"), &e->getUndoManager());
            auto* plugin = r.track != nullptr ? ie::rendererOn<ie::AmbisonicBedPlugin> (*r.track) : nullptr;
            te::WaveAudioClip* clip = nullptr;
            if (r.track != nullptr && r.track->getClips().size() == 1) clip = dynamic_cast<te::WaveAudioClip*> (r.track->getClips()[0]);
            bf::File back;
            juce::String readErr;
            const bool read = clip != nullptr && bf::read (clip->getOriginalFile(), back, readErr);
            const double w = read ? worstDiff (back.audio, first, frames) : 1e9;
            check (wrote && r.error.isEmpty() && plugin != nullptr && plugin->order.get() == 1 && read && back.source == "ambiX" && w < 1e-6,
                   "B-format import: a first-order FuMa .amb becomes a track with an ambisonic bed of order 1, its clip an ambiX file (ACN, SN3D) equal to the original within 1e-6 (worst "
                       + juce::String (w, 9) + ")" + (r.error.isEmpty() ? juce::String() : ": " + r.error) + (readErr.isEmpty() ? juce::String() : ", " + readErr));
            e->getUndoManager().undo();
            check (te::getAudioTracks (*e).size() == before, "B-format import: one Undo removes the imported track");

            // a 6-channel WAV is refused with its reason, and nothing changes
            const auto six = folder.getChildFile ("six.wav");
            writeFloatWav (six, noise (6, 4800, 3), rate);
            const int tracksBefore = te::getAudioTracks (*e).size();
            const auto bad = bf::importFile (*e, six, te::TimePosition(), folder.getChildFile ("Audio Files"), &e->getUndoManager());
            check (bad.track == nullptr && bad.error.isNotEmpty() && te::getAudioTracks (*e).size() == tracksBefore,
                   "B-format import: a 6-channel WAV is refused (\"" + bad.error + "\") and no track is added");
        }

        // 5. export the track's own audio: ambiX comes back bit for bit, FuMa within 1e-6, order and normalisation tagged
        {
            auto e = makeEdit ("Export track", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            t->insertWaveClip ("hoa", hoaFile, { { {}, te::TimePosition::fromSeconds ((double) seconds) }, {} }, false);
            juce::String err;
            ie::makeAmbisonicBed (*e, *t, 16, nullptr, err);
            const auto ax = folder.getChildFile ("track out.wav");
            const auto fm = folder.getChildFile ("track out.amb");
            const auto e1 = bf::exportTrack (*e, *t, ax, bf::Format::ambiX);
            const auto e2 = bf::exportTrack (*e, *t, fm, bf::Format::fuma);
            bf::File a, b;
            juce::String ra, rb;
            const bool okA = e1.isEmpty() && bf::read (ax, a, ra), okB = e2.isEmpty() && bf::read (fm, b, rb);
            const double wa = okA ? worstDiff (a.audio, hoa, frames) : 1e9, wb = okB ? worstDiff (b.audio, hoa, frames) : 1e9;
            check (okA && a.source == "ambiX" && a.order == 3 && wa == 0.0,
                   "B-format export: a third-order track's own audio written as ambiX reads back as ambiX, order 3, bit for bit" + (e1.isEmpty() ? juce::String() : ": " + e1) + " (worst " + juce::String (wa, 9) + ")");
            check (okB && b.source == "FuMa" && b.order == 3 && wb < 1e-6,
                   "B-format export: the same track written as FuMa .amb reads back as FuMa, order 3, within 1e-6 of the original" + (e2.isEmpty() ? juce::String() : ": " + e2) + " (worst " + juce::String (wb, 9) + ")");
        }

        // 6. export the scene: a 7.1.4 bed with sound only on M-090, encoded to third order, decodes loudest at M-090;
        //    the session's output layout, its monitor and its undo history are as they were
        {
            auto e = makeEdit ("Export scene", "7.1.4");
            auto* t = te::getAudioTracks (*e)[0];
            juce::AudioBuffer<float> bed (12, frames);
            bed.clear();
            const int side = im::preset ("7.1.4").indexOf ("M-090");
            bed.copyFrom (side, 0, noise (1, frames, 11), 0, 0, frames);
            const auto f = folder.getChildFile ("side bed.wav");
            writeFloatWav (f, bed, rate);
            t->insertWaveClip ("bed", f, { { {}, te::TimePosition::fromSeconds ((double) seconds) }, {} }, false);
            ie::makeBed (*e, *t, "7.1.4", nullptr);
            auto* bus = ie::speakerBus (*e);
            const bool monitorOnBefore = bus != nullptr && ie::rendererOn<ie::MonitorPlugin> (*bus) != nullptr && ie::rendererOn<ie::MonitorPlugin> (*bus)->isEnabled();
            e->getUndoManager().clearUndoHistory();
            const auto dest = folder.getChildFile ("scene.wav");
            const auto error = bf::exportScene (*e, dest, 3, bf::Format::ambiX, { te::TimePosition(), te::TimePosition::fromSeconds ((double) seconds) }, rate);
            bf::File back;
            juce::String readErr;
            const bool read = error.isEmpty() && bf::read (dest, back, readErr);
            const auto out = read ? decoded (im::preset ("7.1.4"), 3, back.audio) : juce::AudioBuffer<float>();
            const int top = read ? loudest (out, frames) : -1;
            check (read && back.order == 3 && back.source == "ambiX" && top == side,
                   "B-format export: the scene (a 7.1.4 bed sounding on M-090) encoded to third-order ambiX decodes loudest at M-090 ("
                       + (top >= 0 ? im::preset ("7.1.4").speakers[(size_t) top].label : juce::String ("nothing")) + ")" + (error.isEmpty() ? juce::String() : ": " + error));
            const bool monitorOnAfter = bus != nullptr && ie::rendererOn<ie::MonitorPlugin> (*bus) != nullptr && ie::rendererOn<ie::MonitorPlugin> (*bus)->isEnabled();
            check (im::scene::outputLayout (*e).id == "7.1.4" && monitorOnBefore && monitorOnAfter && ! e->getUndoManager().canUndo(),
                   "B-format export: afterwards the output layout is 7.1.4, the monitor is on, and nothing is in the undo history");

            // no speaker bus: refused in words
            auto empty = makeEdit ("Export nothing", "7.1.4");
            const auto none = bf::exportScene (*empty, folder.getChildFile ("none.wav"), 3, bf::Format::ambiX, { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, rate);
            check (none.contains ("Make Object") && ! folder.getChildFile ("none.wav").exists(), "B-format export: with no speaker bus it says how to make one and writes nothing");
        }
    }
}
