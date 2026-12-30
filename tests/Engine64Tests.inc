// Included by EngineSelfTest.cpp. 64-bit audio through the whole engine (group 193): the owner, 15 Dec, "all 64 bit
// processing", and asked how far: "Whole engine, end to end". Written before the code.
//
//   Between processors the engine's buffers are 64-bit: from a clip, through every plug-in that takes 64-bit
//   (Tonkori's own processors, a VST3 or AU that supports it, the engine's fader, sends, returns and meter), the sends,
//   the buses and the mix bus, up to the master. 32-bit only where the session meets the outside: the audio device,
//   and a file written as 32-bit. A plug-in that cannot take 64-bit gets a 32-bit copy of its block and gives it back,
//   and everything around it stays 64-bit.
//
//   How it is measured: a source plug-in plays an exact 64-bit sine; a probe at the end compares what reaches it with
//   the same sine, scaled by whatever constant gain the path applies (read once from a loud sample, so a fader's or a
//   pan law's gain needs no knowing). A 32-bit buffer anywhere between leaves about -150 dBFS of rounding; 64-bit all
//   the way leaves below -250 dBFS.

namespace engine64test
{
    namespace fx = tonkori::fx;

    static constexpr double rate = 48000.0, hz = 997.123456789, amp = 0.5;
    static constexpr int warmUp = 4096;                       // samples the probe ignores (graph start, smoothing)

    inline double reference (juce::int64 n, int ch)
    {
        return amp * std::sin (2.0 * juce::MathConstants<double>::pi * hz * (double) n / rate + 0.7 * ch);
    }

    /** What a test plug-in was given: 64-bit blocks or 32-bit ones. */
    struct Seen { std::atomic<int> doubles { 0 }, floats { 0 }; };

    /** The common part of the test plug-ins: a stereo pass-through that says whether it takes 64-bit. */
    template <typename Derived, bool wide>
    class TestPlugin : public te::Plugin
    {
    public:
        TestPlugin (te::PluginCreationInfo info) : te::Plugin (info) {}
        ~TestPlugin() override { notifyListenersOfDeletion(); }

        juce::String getName() const override                     { return Derived::getPluginName(); }
        juce::String getPluginType() override                     { return Derived::xmlTypeName; }
        juce::String getSelectableDescription() override          { return getName(); }
        BusLayout getBusses() const override                      { return BusLayout::singlePassThrough(); }
        int getNumOutputChannelsGivenInputs (int n) override      { return juce::jmax (2, n); }
        void initialise (const te::PluginInitialisationInfo&) override {}
        void deinitialise() override {}
        bool takesDoubleBuffers() const override                  { return wide; }

        void applyToBuffer (const te::PluginRenderContext& rc) override
        {
            const auto n0 = (juce::int64) std::llround (rc.editTime.getStart().inSeconds() * rate);
            if (rc.destBufferDouble != nullptr)  { ++seen.doubles; static_cast<Derived*> (this)->run (*rc.destBufferDouble, rc.bufferStartSample, rc.bufferNumSamples, n0); }
            else if (rc.destBuffer != nullptr)   { ++seen.floats;  static_cast<Derived*> (this)->run (*rc.destBuffer, rc.bufferStartSample, rc.bufferNumSamples, n0); }
        }

        double property (const char* id, double def) const { return (double) state.getProperty (id, def); }
        Seen seen;
    };

    /** Plays the exact sine on both channels (replacing what comes in). */
    class SourcePlugin : public TestPlugin<SourcePlugin, true>
    {
    public:
        using TestPlugin::TestPlugin;
        static const char* getPluginName() { return "Precision Source"; }
        static inline const char* xmlTypeName = "tk64Source";
        template <typename T> void run (juce::AudioBuffer<T>& b, int start, int num, juce::int64 n0)
        {
            const bool asFloat = property ("tkFloatSamples", 0.0) > 0.5;      // the sine as a 32-bit file would hold it
            for (int c = 0; c < b.getNumChannels(); ++c)
                for (int i = 0; i < num; ++i)
                {
                    const double r = reference (n0 + i, c);
                    b.setSample (c, start + i, (T) (asFloat ? (double) (float) r : r));
                }
        }
    };

    /** Multiplies by its "tkGain". */
    class GainPlugin : public TestPlugin<GainPlugin, true>
    {
    public:
        using TestPlugin::TestPlugin;
        static const char* getPluginName() { return "Precision Gain"; }
        static inline const char* xmlTypeName = "tk64Gain";
        template <typename T> void run (juce::AudioBuffer<T>& b, int start, int num, juce::int64)
        {
            const double g = property ("tkGain", 1.0);
            for (int c = 0; c < b.getNumChannels(); ++c)
            {
                auto* p = b.getWritePointer (c, start);
                for (int i = 0; i < num; ++i) p[i] = (T) ((double) p[i] * g);
            }
        }
    };

    /** A plug-in that takes only 32-bit (as many third-party plug-ins do): passes the sound through. */
    class NarrowPlugin : public TestPlugin<NarrowPlugin, false>
    {
    public:
        using TestPlugin::TestPlugin;
        static const char* getPluginName() { return "Precision 32-bit Only"; }
        static inline const char* xmlTypeName = "tk64Narrow";
        template <typename T> void run (juce::AudioBuffer<T>&, int, int, juce::int64) {}
    };

    /** Measures the largest difference from the sine (times the path's constant gain, per channel), in dBFS. With
        "tkFloatSamples" the sine as a 32-bit file holds it. */
    class ProbePlugin : public TestPlugin<ProbePlugin, true>
    {
    public:
        using TestPlugin::TestPlugin;
        static const char* getPluginName() { return "Precision Probe"; }
        static inline const char* xmlTypeName = "tk64Probe";

        template <typename T> void run (juce::AudioBuffer<T>& b, int start, int num, juce::int64 n0)
        {
            const bool asFloat = property ("tkFloatSamples", 0.0) > 0.5;
            for (int c = 0; c < juce::jmin (2, b.getNumChannels()); ++c)
                for (int i = 0; i < num; ++i)
                {
                    const juce::int64 n = n0 + i;
                    if (n < warmUp) continue;
                    const double r = asFloat ? (double) (float) reference (n, c) : reference (n, c);
                    const double x = (double) b.getSample (c, start + i);
                    if (scale[c] == 0.0) { if (std::abs (r) > 0.45 * amp) scale[c] = x / r; continue; }
                    worst = std::max (worst, std::abs (x - scale[c] * r));
                    ++measured;
                }
        }

        double residueDb() const { return measured == 0 ? 0.0 : 20.0 * std::log10 (std::max (1.0e-30, worst)); }
        double scale[2] { 0.0, 0.0 }, worst = 0.0;
        juce::int64 measured = 0;
    };

    //==============================================================================
    static constexpr double seconds = 1.0;

    template <typename P>
    static P* add (te::Edit& edit, te::Plugin::Ptr& keep, te::PluginList& list, std::initializer_list<std::pair<const char*, double>> props = {})
    {
        keep = edit.getPluginCache().createNewPlugin (P::xmlTypeName, {});
        if (keep == nullptr) return nullptr;
        for (auto& [id, v] : props) keep->state.setProperty (id, v, nullptr);
        list.insertPlugin (keep, -1, nullptr);
        return dynamic_cast<P*> (keep.get());
    }

    /** Renders the session offline at 48 kHz into a 32-bit file (the plug-ins see every block on the way). */
    static bool renderIt (te::Engine& engine, te::Edit& edit, const juce::File& out, double length = seconds)
    {
        out.deleteFile();
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { 0_tp, te::TimePosition::fromSeconds (length) };
        p.canRenderInMono = false;
        p.checkNodesForAudio = false;
        p.mustRenderInMono = false;
        p.useMasterPlugins = true;                  // the master's plug-ins too (the mix check's probe is there)
        juce::File f;
        for (int attempt = 0; attempt < 6 && ! f.existsAsFile(); ++attempt)
        {
            if (attempt > 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            f = te::Renderer::renderToFile ("64-bit", p);
        }
        return f.existsAsFile();
    }

    /** A session as the app makes one (Tonkori's engine profile applied), saved in the group's folder. */
    static std::unique_ptr<te::Edit> newSession (te::Engine& engine, const juce::File& folder, const juce::String& name, int tracks)
    {
        auto edit = newEdit (engine, folder, name, tracks);
        edit->getTransport().ensureContextAllocated (true);
        return edit;
    }

    static juce::String db (double v) { return juce::String (v, 1) + " dBFS"; }

    //==============================================================================
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("engine64");
        folder.createDirectory();

        // ===== a track's chain: the sine, 10 gain stages that cancel in pairs, the probe; every block 64-bit. (A track
        // holds 16 plug-ins: the source, 10 stages and the probe, with its fader and meter. A 32-bit buffer at any one of
        // the 11 hand-offs would leave about -150 dBFS.)
        {
            auto edit = newSession (engine, folder, "chain", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            std::vector<te::Plugin::Ptr> keep (16);
            size_t k = 0;
            auto* src = add<SourcePlugin> (*edit, keep[k++], t->pluginList);
            std::vector<GainPlugin*> gains;
            for (int i = 0; i < 5; ++i)
            {
                const double g = 1.0 + 0.0137 * std::sin (1.0 + i) + 0.00191 * i;      // none of them exact in binary
                gains.push_back (add<GainPlugin> (*edit, keep[k++], t->pluginList, { { "tkGain", g } }));
                gains.push_back (add<GainPlugin> (*edit, keep[k++], t->pluginList, { { "tkGain", 1.0 / g } }));
            }
            auto* probe = add<ProbePlugin> (*edit, keep[k++], t->pluginList);
            const bool inserted = probe != nullptr && t->pluginList.indexOf (probe) >= 0 && gains.size() == 10
                                   && std::all_of (gains.begin(), gains.end(), [t] (GainPlugin* g) { return g != nullptr && t->pluginList.indexOf (g) >= 0; });
            const bool ok = src != nullptr && inserted && renderIt (engine, *edit, folder.getChildFile ("chain.wav"));
            int narrowCalls = 0;
            for (auto* g : gains) if (g != nullptr) narrowCalls += g->seen.floats;
            check (ok && probe->measured > 20000 && probe->residueDb() < -250.0 && probe->seen.floats == 0 && narrowCalls == 0 && src->seen.floats == 0,
                   "64-bit: a sine through 10 gain stages on one track reaches the end within "
                       + (probe != nullptr ? db (probe->residueDb()) : juce::String ("?"))
                       + " of exact (below -250 dBFS: 64-bit between every stage; 32-bit leaves about -150), every block 64-bit");
        }

        // ===== the mix: two tracks at half level summed on the master, through their faders and pans, and a send to a
        // bus; each meets its exact sum
        {
            auto edit = newSession (engine, folder, "mix", 3);
            auto tracks = te::getAudioTracks (*edit);
            std::vector<te::Plugin::Ptr> keep (16);
            size_t k = 0;
            for (int i = 0; i < 2; ++i)
            {
                add<SourcePlugin> (*edit, keep[k++], tracks[i]->pluginList);
                add<GainPlugin> (*edit, keep[k++], tracks[i]->pluginList, { { "tkGain", 0.5 } });
                tracks[i]->getVolumePlugin()->setVolumeDb (-3.21f);                  // a fader off unity
            }
            // the third track also sends to bus 0, heard on the second track's return (every path carries the same sine,
            // so the master holds it times one constant; a muted track's send would be muted too)
            add<SourcePlugin> (*edit, keep[k++], tracks[2]->pluginList);
            if (auto send = edit->getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {}))
            {
                keep[k++] = send;
                tracks[2]->pluginList.insertPlugin (send, -1, nullptr);
                if (auto* s = dynamic_cast<te::AuxSendPlugin*> (send.get())) { s->busNumber = 0; s->setGainDb (-4.73f); }
            }
            if (auto ret = edit->getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
            {
                keep[k++] = ret;
                tracks[1]->pluginList.insertPlugin (ret, -1, nullptr);
                if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (ret.get())) r->busNumber = 0;
            }
            auto* master = add<ProbePlugin> (*edit, keep[k++], edit->getMasterPluginList());
            const bool ok = master != nullptr && edit->getMasterPluginList().indexOf (master) >= 0 && renderIt (engine, *edit, folder.getChildFile ("mix.wav"));
            check (ok && master->measured > 20000 && master->residueDb() < -250.0 && master->seen.floats == 0,
                   "64-bit: two tracks through their faders and a send through its bus and return, summed on the master, within "
                       + (master != nullptr ? db (master->residueDb()) : juce::String ("?")) + " of exact (below -250 dBFS), every block 64-bit");
        }

        // ===== a plug-in that takes only 32-bit gets a 32-bit copy; the rest stays 64-bit
        {
            auto edit = newSession (engine, folder, "narrow", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            std::vector<te::Plugin::Ptr> keep (6);
            add<SourcePlugin> (*edit, keep[0], t->pluginList);
            auto* before = add<GainPlugin> (*edit, keep[1], t->pluginList, { { "tkGain", 0.731 } });
            auto* narrow = add<NarrowPlugin> (*edit, keep[2], t->pluginList);
            auto* after = add<GainPlugin> (*edit, keep[3], t->pluginList, { { "tkGain", 1.0 / 0.731 } });
            auto* probe = add<ProbePlugin> (*edit, keep[4], t->pluginList);
            const bool ok = probe != nullptr && narrow != nullptr && renderIt (engine, *edit, folder.getChildFile ("narrow.wav"));
            const double r = probe != nullptr ? probe->residueDb() : 0.0;
            check (ok && narrow->seen.doubles == 0 && narrow->seen.floats > 0 && before->seen.floats == 0 && after->seen.floats == 0
                       && probe->seen.floats == 0 && r < -140.0 && r > -170.0,
                   "64-bit: a plug-in that takes only 32-bit gets a 32-bit copy and gives it back; the stages around it stay 64-bit (one 32-bit rounding: "
                       + db (r) + ")");
        }

        // ===== a clip plays in 64-bit: a 32-bit file's samples, its gain applied in 64-bit
        {
            auto edit = newSession (engine, folder, "clip", 1);
            auto* t = te::getAudioTracks (*edit)[0];
            const auto file = folder.getChildFile ("sine32.wav");
            {
                juce::AudioBuffer<float> b (2, (int) (rate * seconds) + 4800);
                for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, (float) reference (i, c));
                file.deleteFile();
                juce::WavAudioFormat fmt;
                if (auto os = file.createOutputStream())
                    if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), rate, 2, 32, {}, 0)); w != nullptr)
                    { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            }
            engine.getAudioFileManager().forceFileUpdate (te::AudioFile (engine, file));
            auto clip = t->insertWaveClip ("Sine", file, { { 0_tp, te::TimePosition::fromSeconds (seconds + 0.05) }, 0_td }, false);
            if (clip != nullptr) clip->setGainDB (-7.3f);
            std::vector<te::Plugin::Ptr> keep (2);
            auto* probe = add<ProbePlugin> (*edit, keep[0], t->pluginList, { { "tkFloatSamples", 1.0 } });
            bool ok = false;
            for (int attempt = 0; attempt < 4 && ! ok; ++attempt)                     // a clip just written is read once the engine has seen its file
            {
                if (probe != nullptr) { probe->scale[0] = probe->scale[1] = 0.0; probe->worst = 0.0; probe->measured = 0; }
                ok = probe != nullptr && renderIt (engine, *edit, folder.getChildFile ("clip.wav")) && probe->measured > 20000;
                if (! ok) juce::MessageManager::getInstance()->runDispatchLoopUntil (500);
            }
            check (ok && clip != nullptr && probe->residueDb() < -250.0 && probe->seen.floats == 0,
                   "64-bit: a clip of a 32-bit file plays its samples exactly, its gain applied in 64-bit (within "
                       + (probe != nullptr ? db (probe->residueDb()) : juce::String ("?")) + " of exact)");
        }

        // ===== every Tonkori processor renders in 64-bit, given 64-bit by the engine
        {
            juce::StringArray narrow, notWide, unseen;
            int checked = 0;
            auto edit = newSession (engine, folder, "every", 1);
            auto& cat = fx::catalogue();
            edit->ensureNumberOfAudioTracks ((int) cat.size());
            auto tracks = te::getAudioTracks (*edit);
            std::vector<te::Plugin::Ptr> keep;
            std::vector<std::pair<juce::String, te::ExternalPlugin*>> hosted;
            for (size_t i = 0; i < cat.size() && i < (size_t) tracks.size(); ++i)
            {
                auto proc = cat[i].create();
                if (proc == nullptr) continue;
                if (! proc->supportsDoublePrecisionProcessing()) notWide.add (cat[i].info.id);
                juce::PluginDescription d;
                proc->fillInPluginDescription (d);
                auto p = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                if (p == nullptr) continue;
                keep.push_back (p);
                tracks[(int) i]->pluginList.insertPlugin (p, 0, nullptr);
                hosted.push_back ({ cat[i].info.id, dynamic_cast<te::ExternalPlugin*> (p.get()) });
            }
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            const bool ok = renderIt (engine, *edit, folder.getChildFile ("every.wav"));
            for (auto& [id, ext] : hosted)
            {
                auto* proc = ext != nullptr ? dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()) : nullptr;
                if (proc == nullptr) { unseen.add (id); continue; }
                ++checked;
                if (proc->blocks32.load() > 0 || proc->blocks64.load() == 0)
                    narrow.add (id + " (" + juce::String (proc->blocks64.load()) + " 64-bit blocks, " + juce::String (proc->blocks32.load()) + " 32-bit)");
            }
            check (ok && notWide.isEmpty() && narrow.isEmpty() && unseen.isEmpty() && checked == (int) cat.size(),
                   "64-bit: every Tonkori processor (" + juce::String (checked) + " of " + juce::String ((int) cat.size()) + ") renders in 64-bit and is given 64-bit blocks"
                       + (notWide.isEmpty() ? juce::String() : "; not 64-bit: " + notWide.joinIntoString (", "))
                       + (narrow.isEmpty() ? juce::String() : "; given 32-bit: " + narrow.joinIntoString (", "))
                       + (unseen.isEmpty() ? juce::String() : "; not hosted: " + unseen.joinIntoString (", ")));
        }

        // ===== the spot aligner kept every sample in full: before 16 Dec it rounded each one to 32-bit on its way into
        // its (64-bit) delay line. With the delay and the distance level off, a centred mono source comes out as it went
        // in, times one constant (its level at 0 dB reads back as -5.36e-7 dB on the Mac: a level, not rounding), so
        // what is measured is what is left after that constant.
        {
            juce::String why;
            double worst = 1.0, scale = 0.0;
            const fx::Entry* e = nullptr;
            for (auto& c : fx::catalogue()) if (c.info.id == "spatial.spot") e = &c;
            if (e != nullptr)
            {
                auto proc = e->create();
                auto set = [&] (const char* id, float v)
                {
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (proc->apvts.getParameter (id)))
                        rp->setValueNotifyingHost (rp->convertTo0to1 (v));
                    else why << " no parameter " << id;
                };
                set ("delayOn", 0.0f); set ("levelOn", 0.0f);      // level 0 dB, polarity normal, mono-sum input: the defaults
                proc->setRateAndBufferSizeDetails (48000.0, 512);
                proc->prepareToPlay (48000.0, 512);
                juce::AudioBuffer<double> b (juce::jmax (2, proc->getTotalNumInputChannels()), 512);
                juce::MidiBuffer m;
                worst = 0.0;
                for (int block = 0; block < 8; ++block)
                {
                    b.clear();
                    for (int i = 0; i < 512; ++i)
                    {
                        const double r = engine64test::reference (block * 512 + i, 0);
                        b.setSample (0, i, r); b.setSample (1, i, r);
                    }
                    proc->processBlock (b, m);
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < 512; ++i)
                        {
                            const double r = engine64test::reference (block * 512 + i, 0);
                            if (scale == 0.0 && std::abs (r) > 0.45 * 0.5) scale = b.getSample (c, i) / r;
                            if (scale != 0.0) worst = juce::jmax (worst, std::abs (b.getSample (c, i) - scale * r));
                        }
                }
            }
            else why = " not in the catalogue";
            const double wdb = worst > 0 ? 20.0 * std::log10 (worst) : -400.0;
            check (why.isEmpty() && wdb < -250.0 && std::abs (scale - 1.0) < 1e-6,
                   "64-bit: the spot aligner passes a centred source without rounding it to 32-bit (within " + juce::String (wdb, 1)
                       + " dB of exact, at a gain of 1 " + (scale >= 1.0 ? "+ " : "- ") + juce::String (std::abs (scale - 1.0), 10) + ")" + why);
        }

        // ===== a trim at 0 dB is no gain at all. On the Mac the parameter's 0.01 dB snap reads 0 dB back as -5.36e-7 dB
        // (a fused multiply-add); Build 68 treated a trim within 1e-6 of unity as unity, and the 64-bit trims of
        // 16 Dec at first did not, which put every "bit for bit" check on the Mac one 32-bit step off. A processor that
        // only measures, its trims read as the Mac reads them, passes 32-bit and 64-bit blocks untouched.
        {
            const fx::Entry* e = nullptr;
            for (auto& c : fx::catalogue()) if (c.info.id == "meter.level") e = &c;
            bool same32 = false, same64 = false;
            juce::String why;
            if (e != nullptr)
            {
                auto proc = e->create();
                for (auto* id : { "in", "out" })
                    if (auto* m = dynamic_cast<fx::Mirrored*> (proc->apvts.getParameter (id))) m->live.store (-5.36e-7f);
                    else why << " no live " << id;
                proc->setRateAndBufferSizeDetails (48000.0, 512);
                proc->prepareToPlay (48000.0, 512);
                const int nch = juce::jmax (2, proc->getTotalNumInputChannels());
                juce::AudioBuffer<float> f (nch, 512), f0;
                juce::AudioBuffer<double> d (nch, 512), d0;
                for (int c = 0; c < nch; ++c)
                    for (int i = 0; i < 512; ++i)
                    {
                        f.setSample (c, i, (float) engine64test::reference (i, c));
                        d.setSample (c, i, engine64test::reference (i, c));
                    }
                f0.makeCopyOf (f); d0.makeCopyOf (d);
                juce::MidiBuffer m;
                proc->processBlock (f, m);
                proc->processBlock (d, m);
                same32 = same64 = true;
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 512; ++i)
                    {
                        same32 = same32 && f.getSample (c, i) == f0.getSample (c, i);
                        same64 = same64 && d.getSample (c, i) == d0.getSample (c, i);
                    }
            }
            else why = " no level meter";
            check (why.isEmpty() && same32 && same64,
                   "64-bit: trims at 0 dB as the Mac reads them (-5.36e-7 dB) leave the audio untouched, 32-bit ("
                       + juce::String (same32 ? "bit for bit" : "changed") + ") and 64-bit (" + juce::String (same64 ? "bit for bit" : "changed") + ")" + why);
        }

        // ===== the ambisonic near-field filter runs in 64-bit with no added latency (before 16 Dec: JUCE's convolution,
        // 32-bit only). An impulse on one component of each order comes out as that order's filter, exactly, 512 late,
        // at any block size, and a minute of it allocates nothing.
        {
            namespace am = tonkori::immersive::ambi;
            const double r = 48000.0;
            const auto f = am::nfc::filters (3, 1.0, 2.0, r);
            double worst = 0.0;
            for (int block : { 64, 37, 512 })
            {
                am::nfc::NearField nf;
                std::vector<int> acn;
                for (int c = 0; c < 16; ++c) acn.push_back (c);
                nf.prepare (acn, 1.0, 2.0, r, 512);
                const int total = 4096;
                juce::AudioBuffer<double> buf (16, total);
                buf.clear();
                for (int c : { 0, 1, 4, 9 }) buf.setSample (c, 100, 1.0);
                for (int s = 0; s < total; s += block)
                {
                    const int len = juce::jmin (block, total - s);
                    double* ch[16];
                    for (int c = 0; c < 16; ++c) ch[c] = buf.getWritePointer (c, s);
                    nf.process (ch, 16, len);
                }
                for (int c : { 0, 1, 4, 9 })
                {
                    int n, m;
                    am::acnToDegree (c, n, m);
                    const int first = 100 + nf.latency() - am::nfc::taps / 2;
                    for (int t = 0; t < am::nfc::taps; ++t)
                        worst = juce::jmax (worst, std::abs (buf.getSample (c, first + t) - f[(size_t) n][(size_t) t]));
                    for (int t = 0; t < first; ++t) worst = juce::jmax (worst, std::abs (buf.getSample (c, t)));       // nothing early
                }
            }
            long allocations = 0;
            {
                am::nfc::NearField nf;
                std::vector<int> acn;
                for (int c = 0; c < 16; ++c) acn.push_back (c);
                nf.prepare (acn, 1.0, 2.0, r, 64);
                juce::AudioBuffer<double> b (16, 64);
                tonkori::testalloc::Scope counting;
                const long before = tonkori::testalloc::count.load();
                for (int s = 0; s < (int) r * 60; s += 64)
                {
                    for (int c = 0; c < 16; ++c) b.setSample (c, 0, 0.1);
                    double* ch[16];
                    for (int c = 0; c < 16; ++c) ch[c] = b.getWritePointer (c);
                    nf.process (ch, 16, 64);
                }
                allocations = tonkori::testalloc::count.load() - before;
            }
            const double wdb = worst > 0 ? 20.0 * std::log10 (worst) : -400.0;
            check (wdb < -250.0 && allocations == 0,
                   "64-bit: the ambisonic near-field filter gives each order's 1024 taps back from an impulse within " + juce::String (wdb, 1)
                       + " dB, at blocks of 64, 37 and 512, 512 samples late, and allocates nothing in a minute (" + juce::String (allocations) + ")");
        }

        // ===== the wordlength meter reads a 64-bit sample at its own precision: 24-bit content carried in 64-bit still
        // shows 24 bits; a value finer than 24 bits shows as floating point (it showed 24 after rounding to 32-bit)
        {
            const int b24 = fx::wordlengthBitsForTest64 (3.0 / 8388608.0), b16 = fx::wordlengthBitsForTest64 (1.0 / 32768.0);
            const int fine = fx::wordlengthBitsForTest64 (1.0 / 8388608.0 + 1.0 / 68719476736.0);   // 2^-23 + 2^-36: 37 bits
            const int third = fx::wordlengthBitsForTest64 (1.0 / 3.0);
            check (b24 == 24 && b16 == 16 && fine == 99 && third == 99,
                   "64-bit: the wordlength meter reads 64-bit samples in full (24-bit: " + juce::String (b24) + ", 16-bit: " + juce::String (b16)
                       + ", 37-bit: " + juce::String (fine) + ", one third: " + juce::String (third) + ")");
        }
    }
}
