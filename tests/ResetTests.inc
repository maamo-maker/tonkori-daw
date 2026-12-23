// Included by EngineSelfTest.cpp. Group 224: a processor after the engine's reset plays as one just prepared.

#include "../src/fx/FxCore.h"
#include "../src/fx/Miniature.h"

namespace resettest
{
    /*  Every export depends on it. Before a render the engine flushes every plug-in (Renderer::flushAllPlugins: reset,
        then silence until it is quiet), and prepares one again only if the rate or the block changed. A Tonkori
        processor ignored reset, so whatever silence does not clear (an envelope, an LFO's phase, a filter's state, a
        noise or random state, a frozen loop) went from the session's playback into the export, and the longer the
        session had played, the more it had seen: the owner's "exports getting worse the longer a session is open".

        Each processor in the catalogue, at its defaults: two fresh ones must play the same (or its output is not
        repeatable at all), and one that has played 3 s of loud noise, tones and notes and is then reset must play
        exactly as a fresh one. A miniature is given the same serial for each run (its own, kept with the session). */
    inline void fill (juce::AudioBuffer<float>& b, juce::Random& r, double& phase, double hz, float level, int start)
    {
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float tone = (float) std::sin (phase) * 0.5f;
            phase += juce::MathConstants<double>::twoPi * hz / 48000.0;
            if (phase > juce::MathConstants<double>::twoPi) phase -= juce::MathConstants<double>::twoPi;
            for (int c = 0; c < b.getNumChannels(); ++c)
                b.setSample (c, i, level * (tone + 0.5f * (r.nextFloat() * 2.0f - 1.0f)) * (c % 2 == 0 ? 1.0f : 0.8f));
        }
        juce::ignoreUnused (start);
    }

    /** One processor's output for the reference second; with a history first, then the engine's reset. */
    inline std::vector<float> play (const tonkori::fx::Entry& e, bool history)
    {
        constexpr double rate = 48000.0;
        constexpr int block = 512;
        auto p = e.create();
        if (p == nullptr) return {};
        // a miniature has a serial of its own, drawn when it is made and kept with the session, as a hardware unit has:
        // two fresh ones differ by design. One serial for both runs, as a session's one instance always has
        if (auto* m = dynamic_cast<tonkori::fx::Miniature*> (p.get())) m->setSerial (0x5E55104A11B0B5ull);
        p->prepareToPlay (rate, block);
        const int chans = juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels(), 2);
        juce::AudioBuffer<float> b (chans, block);
        juce::MidiBuffer midi;
        auto notes = [&] (int k)
        {
            midi.clear();
            if (! p->acceptsMidi()) return;
            if (k % 40 == 0)  midi.addEvent (juce::MidiMessage::noteOn (1, 48 + (k / 40) % 24, (juce::uint8) 100), 0);
            if (k % 40 == 30) midi.addEvent (juce::MidiMessage::noteOff (1, 48 + (k / 40) % 24), 0);
        };
        if (history)
        {
            juce::Random r (99);
            double phase = 0.3;
            for (int k = 0; k < (int) (3.0 * rate / block); ++k)
            {
                fill (b, r, phase, 220.0 + 40.0 * (k % 7), 0.9f, k * block);
                notes (k + 7);
                p->processBlock (b, midi);
            }
            p->reset();
        }
        std::vector<float> out;
        juce::Random r (7);
        double phase = 0.0;
        for (int k = 0; k < (int) (1.0 * rate / block); ++k)
        {
            fill (b, r, phase, 330.0, 0.3f, k * block);
            notes (k);
            p->processBlock (b, midi);
            for (int c = 0; c < juce::jmin (2, b.getNumChannels()); ++c)
                out.insert (out.end(), b.getReadPointer (c), b.getReadPointer (c) + block);
        }
        return out;
    }

    /** An export, as the app makes one: 48 kHz, 32-bit, blocks of 512, the master's plug-ins too. */
    inline juce::File exportRange (te::Engine& engine, te::Edit& edit, const juce::File& out, double from, double to)
    {
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition::fromSeconds (from), te::TimePosition::fromSeconds (to) };
        p.canRenderInMono = false;
        p.mustRenderInMono = false;
        p.checkNodesForAudio = false;
        p.useMasterPlugins = true;
        juce::File f;
        for (int attempt = 0; attempt < 6 && ! f.existsAsFile(); ++attempt)
        {
            if (attempt > 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            f = te::Renderer::renderToFile ("Reset export", p);
        }
        return f;
    }

    inline std::vector<float> samplesOf (te::Engine& engine, const juce::File& f)
    {
        std::vector<float> v;
        std::unique_ptr<juce::AudioFormatReader> r (engine.getAudioFileFormatManager().readFormatManager.createReaderFor (f));
        if (r == nullptr) return v;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        for (int c = 0; c < b.getNumChannels(); ++c) v.insert (v.end(), b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
        return v;
    }

    /** The same through the engine's export: one range exported, another (the same plug-ins play it, as the session's
        playback would), then the first again, at the same rate and block (so nothing is prepared again). The two
        exports of the first range must be the same, bit for bit, through five processors that carried their state
        before: Flanger, Compressor, Delay, Exciter, Propylaea. */
    inline void exportTests (te::Engine& engine, const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("reset-export");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto src = folder.getChildFile ("Signal.wav");
        {
            juce::AudioBuffer<float> b (2, 48000 * 12);
            juce::Random r (5);
            double ph = 0.0;
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double hz = 110.0 * std::pow (2.0, (double) ((i / 24000) % 12) / 12.0);       // a note every half second
                ph += juce::MathConstants<double>::twoPi * hz / 48000.0;
                const float x = 0.4f * (float) std::sin (ph) + 0.15f * (r.nextFloat() * 2.0f - 1.0f);
                b.setSample (0, i, x); b.setSample (1, i, 0.8f * x);
            }
            std::unique_ptr<juce::AudioFormatWriter> w (juce::WavAudioFormat().createWriterFor (new juce::FileOutputStream (src), 48000.0, 2, 32, {}, 0));
            if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Reset Export.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* track = te::getAudioTracks (*edit)[0];
        engine.getAudioFileManager().forceFileUpdate (te::AudioFile (engine, src));
        track->insertWaveClip ("Signal", src, { { 0_tp, te::TimePosition::fromSeconds (12.0) }, 0_td }, false);
        int added = 0;
        for (auto* id : { "fx.flanger", "dyn.compressor", "fx.delay", "master.exciter", "fx.preamps" })
        {
            auto proc = tonkori::fx::create (id);
            if (proc == nullptr) continue;
            juce::PluginDescription d;
            proc->fillInPluginDescription (d);
            if (auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d))
            {
                track->pluginList.insertPlugin (plug, -1, nullptr);
                ++added;
            }
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
        const auto a1 = samplesOf (engine, exportRange (engine, *edit, folder.getChildFile ("A first.wav"), 1.0, 3.0));
        const auto b = samplesOf (engine, exportRange (engine, *edit, folder.getChildFile ("B.wav"), 5.0, 11.0));
        const auto a2 = samplesOf (engine, exportRange (engine, *edit, folder.getChildFile ("A again.wav"), 1.0, 3.0));
        size_t first = 0;
        while (first < a1.size() && first < a2.size() && a1[first] == a2[first]) ++first;
        double peak = 0.0;
        for (auto v : a1) peak = std::max (peak, (double) std::abs (v));
        check (added == 5 && ! a1.empty() && ! b.empty() && peak > 0.01 && a1 == a2,
               "Reset: a range exported, another, then the first again: the two exports the same, bit for bit, through Flanger, Compressor, Delay, Exciter and Propylaea ("
               + juce::String (added) + " processors; " + (a1 == a2 ? juce::String ("the same") : "they part at sample " + juce::String ((int) first) + " of " + juce::String ((int) a1.size())) + ")");
    }

    inline double resetSlowestMs = 0.0;

    inline void tests()
    {
        juce::StringArray carried, unrepeatable;
        int tested = 0;
        for (auto& e : tonkori::fx::catalogue())
        {
            const auto fresh = play (e, false), again = play (e, false), reset = play (e, true);
            if (fresh.empty()) continue;
            ++tested;
            // where two runs part, and by how much at most
            auto parting = [] (const std::vector<float>& a, const std::vector<float>& b)
            {
                size_t first = 0;
                while (first < a.size() && first < b.size() && a[first] == b[first]) ++first;
                double worst = 0.0;
                for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) worst = std::max (worst, (double) std::abs (a[i] - b[i]));
                return " (from sample " + juce::String ((int) (first % 48000)) + (first >= 48000 ? " of the right channel" : "") + ", up to "
                       + juce::String (20.0 * std::log10 (std::max (1.0e-30, worst)), 1) + " dBFS)";
            };
            if (fresh != again) { unrepeatable.add (e.info.name + parting (fresh, again)); continue; }
            if (fresh != reset) carried.add (e.info.name + parting (fresh, reset));
        }
        // how long the engine's reset takes now (it prepares again; the engine holds the processing lock meanwhile, and
        // switches an effect in or out with it): the slowest, each the longest of five, on a prepared processor
        {
            double slowestMs = 0.0;
            juce::String slowest;
            juce::StringArray over;
            for (auto& e : tonkori::fx::catalogue())
            {
                auto p = e.create();
                if (p == nullptr) continue;
                if (auto* m = dynamic_cast<tonkori::fx::Miniature*> (p.get())) m->setSerial (0x5E55104A11B0B5ull);
                p->prepareToPlay (48000.0, 512);
                double best = 1.0e9;                // its cost: the quickest of five (a pause of the machine's does not decide)
                for (int k = 0; k < 5; ++k)
                {
                    const double t0 = juce::Time::getMillisecondCounterHiRes();
                    p->reset();
                    best = std::min (best, juce::Time::getMillisecondCounterHiRes() - t0);
                }
                if (best > 0.5) over.add (e.info.name + " " + juce::String (best, 2));
                if (best > slowestMs) { slowestMs = best; slowest = e.info.name; }
            }
            std::cout << "        the engine's reset, over 0.5 ms (the quickest of five): " << (over.isEmpty() ? juce::String ("none") : over.joinIntoString (", ")) << std::endl;
            resetSlowestMs = slowestMs;
            // the audio thread may wait on it as an effect is switched in or out: well under a block (2.7 ms at 128 samples)
            check (slowestMs < 2.0, "Reset: quick enough to hold the audio thread for no more than a fraction of a block (the slowest, "
                                    + slowest + ", " + juce::String (slowestMs, 2) + " ms, the quickest of five; preparing again took up to 121 ms)");
        }
        check (tested == (int) tonkori::fx::catalogue().size() && tested > 40,
               "Reset: every processor in the catalogue made and played (" + juce::String (tested) + " of " + juce::String ((int) tonkori::fx::catalogue().size()) + ")");
        check (unrepeatable.isEmpty(),
               "Reset: two fresh processors play the same, bit for bit (" + (unrepeatable.isEmpty() ? juce::String ("all") : "not: " + unrepeatable.joinIntoString (", ")) + ")");
        check (carried.isEmpty(),
               "Reset: after 3 s of other audio and the engine's reset, a processor plays as one just prepared, bit for bit, as an export needs ("
               + (carried.isEmpty() ? juce::String ("all ") + juce::String (tested) : juce::String (carried.size()) + " carry what they played: " + carried.joinIntoString ("; ")) + ")");
    }
}
