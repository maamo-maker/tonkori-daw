// Included by EngineSelfTest.cpp. Group 144: Dry/Wet on every effect (the owner, 14 Dec: "an effects modeler identical
// to that of Ableton where I can control the mix intensity of the effect in the timeline ... I want to be able to
// automate it"). Engine patch 0023: every hosted effect has a Dry/Wet parameter, 0 to 100%. The unprocessed signal is
// delayed by the effect's own latency so the two line up; moves are ramped across each block. At 100% the output is
// the effect's alone; at 0% the input exactly; in between, the blend; automated, it follows the curve.

namespace drywettest
{
    namespace fx = tonkori::fx;

    inline juce::File signalFile (const juce::File& f, double fs, double seconds)
    {
        // a tone that swells and falls, with a little noise: the compressor has work to do, and the blend shows
        juce::AudioBuffer<float> b (2, (int) (fs * seconds));
        juce::Random rnd (144);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / fs;
            const double env = 0.15 + 0.75 * (0.5 + 0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1.3 * t));
            const double x = env * std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * t) + 0.05 * (rnd.nextDouble() * 2.0 - 1.0);
            b.setSample (0, i, (float) (0.7 * x));
            b.setSample (1, i, (float) (0.7 * x * 0.8 + 0.02 * (rnd.nextDouble() * 2.0 - 1.0)));
        }
        juce::WavAudioFormat fmt;
        f.deleteFile();
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), fs, 2, 32, {}, 0)); w != nullptr)
            { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        return f;
    }

    inline juce::AudioBuffer<float> render (te::Engine& engine, te::Edit& edit, const juce::File& out, double seconds)
    {
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { 0_tp, te::TimePosition::fromSeconds (seconds) };
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        // a clip just written is read once the engine has looked at its file: until then a render is silent, and the
        // engine writes no file. Give it a moment, then render again.
        juce::File f;
        for (int attempt = 0; attempt < 12 && ! f.existsAsFile(); ++attempt)
        {
            if (attempt > 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
            f = te::Renderer::renderToFile ("render", p);
        }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        return b;
    }

    inline void setPlain (te::Plugin& plug, const char* id, float v)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&plug))
            if (auto* pr = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
                if (auto* rp = pr->apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
    }

    /** The largest difference between two renders, over the samples both have. */
    inline double worst (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from = 0)
    {
        double w = a.getNumSamples() == 0 || b.getNumSamples() == 0 ? 1.0e9 : 0.0;
        const int n = juce::jmin (a.getNumSamples(), b.getNumSamples()), ch = juce::jmin (a.getNumChannels(), b.getNumChannels());
        for (int c = 0; c < ch; ++c)
            for (int i = from; i < n; ++i) w = juce::jmax (w, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return w;
    }

    inline juce::String db (double v) { return v <= 0.0 ? juce::String ("exact") : juce::String (juce::Decibels::gainToDecibels (v, -400.0), 1) + " dB"; }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double fs = 48000.0, seconds = 2.0;
        const auto folder = dir.getChildFile ("dry-wet");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto src = signalFile (folder.getChildFile ("Signal.wav"), fs, seconds);
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Dry Wet.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);           // the session has a home before its clip, as a person's does
        auto* track = te::getAudioTracks (*edit)[0];
        engine.getAudioFileManager().forceFileUpdate (te::AudioFile (engine, src));
        track->insertWaveClip ("Signal", src, { { 0_tp, te::TimePosition::fromSeconds (seconds) }, 0_td }, false);

        // the dry reference: no effect on the track
        const auto dryRender = render (engine, *edit, folder.getChildFile ("dry wet D.wav"), seconds);

        auto proc = fx::create ("dyn.dynamics");
        juce::PluginDescription d;
        if (proc != nullptr) proc->fillInPluginDescription (d);
        auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        track->pluginList.insertPlugin (plug, 0, nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        setPlain (*plug, "delay", 5.0f);              // 5 ms look-ahead: 240 samples of latency, so the blend must line up
        setPlain (*plug, "c1.thr", -40.0f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());

        // ===== the parameter: on an effect, called Dry/Wet, 100% by default, among the automatable ones
        {
            bool listed = false;
            for (auto* ap : plug->getAutomatableParameters()) listed = listed || ap->paramID == "tkDryWet";
            check (ext != nullptr && ext->dryWetMix != nullptr && listed && ext->dryWetMix->getParameterName() == "Dry/Wet"
                       && std::abs (ext->dryWetMix->getCurrentValue() - 1.0f) < 1.0e-6f && ext->dryWetMix->getCurrentValueAsString() == "100%"
                       && ext->dryWetMix->stringToValue ("35%") == 0.35f,
                   "Dry/Wet: every effect has it, 0 to 100%, at 100% to start, automatable like any parameter");

            // an instrument has none (it has nothing dry to blend)
            juce::PluginDescription inst;
            inst.name = "Some Instrument"; inst.pluginFormatName = "VST3"; inst.isInstrument = true;
            inst.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/Some Instrument.vst3";
            auto synth = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, inst);
            bool synthListed = false;
            if (synth != nullptr)
                for (auto* ap : synth->getAutomatableParameters()) synthListed = synthListed || ap->paramID == "tkDryWet";
            check (synth != nullptr && ! synthListed, "Dry/Wet: an instrument has none");
        }

        if (ext == nullptr || ext->dryWetMix == nullptr) return;
        // as the knob does it; the value reaches the audio at once, and the session's copy follows on the message thread
        auto setMix = [&] (float v)
        {
            ext->dryWetMix->setParameter (v, juce::sendNotificationSync);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        };

        const auto wetRender = render (engine, *edit, folder.getChildFile ("dry wet A.wav"), seconds);
        setMix (0.0f);
        const auto zeroRender = render (engine, *edit, folder.getChildFile ("dry wet Z.wav"), seconds);
        setMix (0.5f);
        const auto halfRender = render (engine, *edit, folder.getChildFile ("dry wet H.wav"), seconds);
        setMix (1.0f);
        const auto fullAgain = render (engine, *edit, folder.getChildFile ("dry wet A2.wav"), seconds);

        // The renders here are not shifted back by the effect's delay (with one track there is nothing to line up
        // with), so the effect's output, and the dry signal with it, arrive `lat` samples late. A render's first
        // moments also carry the compressor's state from the render before; equality is checked past them.
        const int lat = juce::roundToInt (ext->getLatencySeconds() * fs), settled = (int) (0.2 * fs);
        const double effectSize = worst (wetRender, dryRender);
        check (lat == 240 && effectSize > 0.05,
               "Dry/Wet: the test effect has a 240-sample delay (" + juce::String (lat) + ") and changes the sound (" + juce::String (effectSize, 3) + " at most)");
        check (fullAgain.getNumSamples() > 0 && worst (fullAgain, wetRender, settled) == 0.0,
               "Dry/Wet at 100%: the effect's output, bit for bit, the same before and after other settings");
        {
            // the renderer lines the effect's output up with the timeline (it drops the effect's delay once it knows it);
            // the dry signal at 0% must be lined up exactly as the effect's output is: the input, sample for sample
            auto exactLag = [&] (const juce::AudioBuffer<float>& x) -> int
            {
                for (int lag : { 0, lat })
                {
                    double w = 0.0;
                    for (int c = 0; c < x.getNumChannels(); ++c)
                        for (int i = settled; i < x.getNumSamples(); ++i)
                            w = juce::jmax (w, (double) std::abs (x.getSample (c, i) - dryRender.getSample (c, i - lag)));
                    if (w == 0.0) return lag;
                }
                return -1;
            };
            auto correlatedLag = [&] (const juce::AudioBuffer<float>& x)
            {
                int best = 0; double top = -1.0e300;
                for (int lag = 0; lag <= 2 * lat; ++lag)
                {
                    double acc = 0.0;
                    for (int i = settled; i < x.getNumSamples(); ++i) acc += (double) x.getSample (0, i) * dryRender.getSample (0, i - lag);
                    if (acc > top) { top = acc; best = lag; }
                }
                return best;
            };
            const int dryLag = exactLag (zeroRender), wetLag = correlatedLag (wetRender);
            check (zeroRender.getNumSamples() > 0 && dryLag >= 0 && dryLag == wetLag,
                   "Dry/Wet at 0%: the input exactly, lined up with the effect's own output (both "
                       + juce::String (wetLag) + " samples from the input as rendered; dry " + (dryLag < 0 ? juce::String ("not the input") : juce::String (dryLag)) + ")");
        }
        {
            juce::AudioBuffer<float> expect (wetRender.getNumChannels(), wetRender.getNumSamples());
            for (int c = 0; c < expect.getNumChannels(); ++c)
                for (int i = 0; i < expect.getNumSamples(); ++i)
                    expect.setSample (c, i, wetRender.getSample (c, i) * 0.5f + zeroRender.getSample (c, i) * 0.5f);
            const double w = worst (halfRender, expect, settled);
            check (halfRender.getNumSamples() > 0 && w < 1.0e-6 && worst (halfRender, wetRender, settled) > 0.01,
                   "Dry/Wet at 50%: half the effect and half the dry, sample for sample, nothing out of phase (" + db (w) + " from the ideal)");
        }

        // ===== automated: a line from 0% at the start to 100% at the end; the output follows it
        {
            auto& curve = ext->dryWetMix->getCurve();
            curve.clear (nullptr);
            curve.addPoint (0_tp, 0.0f, 0.0f, nullptr);
            curve.addPoint (te::TimePosition::fromSeconds (seconds), 1.0f, 0.0f, nullptr);
            ext->dryWetMix->updateStream();
            const auto ramp = render (engine, *edit, folder.getChildFile ("dry wet R.wav"), seconds);
            double w = 0.0, early = 0.0, late = 0.0;
            const int n = juce::jmin (ramp.getNumSamples(), wetRender.getNumSamples());
            for (int c = 0; c < ramp.getNumChannels(); ++c)
                for (int i = settled; i < n; ++i)
                {
                    // the effect's output at sample i was made lat samples earlier, from the automation's value then
                    const double g = juce::jlimit (0.0, 1.0, (double) (i - lat) / (fs * seconds));
                    const double e = g * wetRender.getSample (c, i) + (1.0 - g) * zeroRender.getSample (c, i);
                    w = juce::jmax (w, std::abs (ramp.getSample (c, i) - e));
                    if (i < settled + 2400) early = juce::jmax (early, (double) std::abs (ramp.getSample (c, i) - zeroRender.getSample (c, i)));
                    if (i > n - 2400) late = juce::jmax (late, (double) std::abs (ramp.getSample (c, i) - wetRender.getSample (c, i)));
                }
            check (n > 0 && w < 0.01 * effectSize && early < 0.15 * effectSize && late < 0.03 * effectSize,
                   "Dry/Wet automated from 0% to 100% over the clip: the output follows the line (within " + juce::String (100.0 * w / effectSize, 2)
                       + "% of the effect's size), mostly dry at the start, the effect at the end");

            // a jump from 100% to 0% in the middle: ramped across a block, no click
            curve.clear (nullptr);
            curve.addPoint (0_tp, 1.0f, 0.0f, nullptr);
            curve.addPoint (te::TimePosition::fromSeconds (1.0), 1.0f, 0.0f, nullptr);
            curve.addPoint (te::TimePosition::fromSeconds (1.0), 0.0f, 0.0f, nullptr);
            ext->dryWetMix->updateStream();
            const auto jump = render (engine, *edit, folder.getChildFile ("dry wet J.wav"), seconds);
            auto steepest = [settled] (const juce::AudioBuffer<float>& b)
            {
                double s = 0.0;
                for (int c = 0; c < b.getNumChannels(); ++c)
                    for (int i = settled + 1; i < b.getNumSamples(); ++i) s = juce::jmax (s, (double) std::abs (b.getSample (c, i) - b.getSample (c, i - 1)));
                return s;
            };
            const double s = steepest (jump), base = juce::jmax (steepest (wetRender), steepest (zeroRender));
            check (jump.getNumSamples() > 0 && base > 0.0 && s <= base * 1.05,
                   "Dry/Wet jumping from 100% to 0%: ramped, no step steeper than the signals' own (" + juce::String (s, 4) + " against " + juce::String (base, 4) + ")");
            curve.clear (nullptr);
            ext->dryWetMix->updateStream();
        }

        // ===== kept with the session, and undone like any setting
        {
            const auto file = folder.getChildFile ("dry wet saved.tracktionedit");
            edit->editFileRetriever = [file] { return file; };
            auto reopen = [&]() -> std::pair<std::unique_ptr<te::Edit>, te::ExternalPlugin*>
            {
                te::EditFileOperations (*edit).save (true, true, false);
                auto again = te::loadEditFromFile (engine, file);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                te::ExternalPlugin* found = nullptr;
                if (again != nullptr)
                    for (auto* t : te::getAudioTracks (*again))
                        for (auto* pl : t->pluginList)
                            if (auto* e = dynamic_cast<te::ExternalPlugin*> (pl); e != nullptr && e->desc.fileOrIdentifier == "tonkori:dyn.dynamics") found = e;
                return { std::move (again), found };
            };
            edit->getUndoManager().beginNewTransaction ("Dry/Wet");
            ext->dryWetValue.setValue (0.3f, &edit->getUndoManager());
            auto [first, setting] = reopen();
            const bool keptSetting = setting != nullptr && std::abs (setting->dryWetValue.get() - 0.3f) < 1.0e-6f;
            auto& curve = ext->dryWetMix->getCurve();
            curve.addPoint (te::TimePosition::fromSeconds (0.5), 0.25f, 0.0f, nullptr);
            curve.addPoint (te::TimePosition::fromSeconds (1.5), 0.75f, 0.0f, nullptr);
            auto [second, automated] = reopen();
            const bool keptCurve = automated != nullptr && automated->dryWetMix->getCurve().getNumPoints() == 2
                                   && std::abs (automated->dryWetMix->getCurve().getValueAt (te::TimePosition::fromSeconds (1.0), 0.0f) - 0.5f) < 1.0e-3f;
            curve.clear (nullptr);
            ext->dryWetMix->updateStream();
            edit->getUndoManager().undo();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            check (keptSetting && keptCurve && std::abs (ext->dryWetValue.get() - 1.0f) < 1.0e-6f,
                   "Dry/Wet: its setting and its automation are saved with the session, and Edit > Undo takes a change back ("
                       + (setting == nullptr ? juce::String ("not reopened") : "reopened at " + juce::String (setting->dryWetValue.get(), 2))
                       + (keptCurve ? ", the curve kept" : ", the curve lost") + ", " + juce::String (ext->dryWetValue.get(), 2) + " after Undo)");
        }
    }
}
