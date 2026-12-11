// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 6 (Build 54): fold-down, bass management, speaker solo and
// the monitor's speaker-set selection. Written before the code, as docs/DESIGN-IMMERSIVE.md section 4 lists phase 6's
// tests; docs/SPRINT-NEXT-BRANCHES.md adds the solo and the speaker-set selection.

#include "../src/immersive/ImmersivePlugins.h"
#include "AllocationCounter.h"
#include <thread>

namespace immersivefoldtest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace fd = tonkori::immersive::fold;
    namespace bm = tonkori::immersive::bass;

    constexpr double rate = 48000.0;

    inline std::unique_ptr<te::Edit> makeEdit (te::Engine& engine, const juce::String& name, const juce::String& layout)
    {
        ie::registerTypes (engine);
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk-fold-" + name + ".tracktionedit");
        f.deleteFile();
        auto e = te::createEmptyEdit (engine, f);
        im::scene::setOutputLayout (*e, im::preset (layout), nullptr);
        return e;
    }

    /** The bus's Monitor, initialised at 48 kHz. */
    inline ie::MonitorPlugin* monitorOf (te::Edit& e)
    {
        auto* bus = ie::ensureSpeakerBus (e, nullptr);
        auto* mon = bus != nullptr ? ie::rendererOn<ie::MonitorPlugin> (*bus) : nullptr;
        if (mon != nullptr) mon->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 512 });
        return mon;
    }

    inline void run (ie::MonitorPlugin& mon, juce::AudioBuffer<float>& buf, int block = 64)
    {
        for (int s = 0; s < buf.getNumSamples(); s += block)
        {
            const int n = std::min (block, buf.getNumSamples() - s);
            te::PluginRenderContext rc (&buf, s, n, nullptr, 0.0, { te::TimePosition::fromSamples (s, rate), te::TimePosition::fromSamples (s + n, rate) }, true, false, false, false);
            mon.applyToBuffer (rc);
        }
    }

    inline juce::AudioBuffer<float> noise (int channels, int samples, int seed)
    {
        juce::AudioBuffer<float> b (channels, samples);
        juce::Random r (seed);
        for (int c = 0; c < channels; ++c) for (int i = 0; i < samples; ++i) b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * 0.2f);
        return b;
    }

    //==============================================================================
    inline void foldTests (te::Engine& engine)
    {
        // the documented tables: BS.775's 5.1 to 2.0 exactly, and 7.1.4 to 5.1 as documented
        const auto& tables = fd::documented();
        const fd::Table* t51 = nullptr;
        const fd::Table* t714 = nullptr;
        for (auto& t : tables) { if (t.from == "5.1" && t.to == "2.0") t51 = &t; if (t.from == "7.1.4" && t.to == "5.1") t714 = &t; }
        const double k = std::sqrt (0.5);
        const bool bs775 = t51 != nullptr && t51->get ("M+030", "M+030") == 1.0 && std::abs (t51->get ("M+030", "M+000") - k) < 1e-15 && std::abs (t51->get ("M+030", "M+110") - k) < 1e-15
                           && t51->get ("M+030", "M-110") == 0.0 && t51->get ("M+030", "LFE1") == 0.0 && t51->get ("M-030", "M-030") == 1.0 && std::abs (t51->get ("M-030", "M-110") - k) < 1e-15;
        check (bs775 && t714 != nullptr && std::abs (t714->get ("M+110", "U+135") - k) < 1e-15 && t714->get ("M+000", "M+000") == 1.0,
               "Fold-down: 5.1 to 2.0 is BS.775's table (L + 0.7071 C + 0.7071 Ls, no LFE); 7.1.4 to 5.1 is the documented one");

        // 7.1.4 monitored on 2.0 and on 5.1: the output is the product of the documented tables, played on the room's own speakers
        auto e = makeEdit (engine, "chain", "7.1.4");
        auto* mon = monitorOf (*e);
        if (mon == nullptr) { check (false, "Fold-down: the Monitor is on the speaker bus"); return; }
        const auto host = im::preset ("7.1.4");
        const auto in = noise (12, 4096, 11);
        double worst2 = 0, worst51 = 0;
        juce::String placed51;
        for (auto target : { juce::String ("2.0"), juce::String ("5.1") })
        {
            mon->setSpeakerSet (target);
            auto buf = in;
            run (*mon, buf);
            fd::Matrix expect;
            if (target == "2.0") expect = fd::multiply (t51->gains, t714->gains);
            else expect = t714->gains;
            const auto& tl = im::preset (target);
            double worst = 0;
            for (int t = 0; t < tl.channels(); ++t)
            {
                // the target speaker plays on the room's speaker with its label, or the nearest (5.1's surrounds on the side speakers)
                int h = host.indexOf (tl.speakers[(size_t) t].label);
                if (h < 0) h = host.indexOf (tl.speakers[(size_t) t].label == "M+110" ? "M+090" : "M-090");
                if (target == "5.1") placed51 << tl.speakers[(size_t) t].label << ">" << host.speakers[(size_t) h].label << " ";
                for (int i = 0; i < in.getNumSamples(); ++i)
                {
                    double want = 0;
                    for (int c = 0; c < 12; ++c) want += expect[(size_t) t][(size_t) c] * in.getSample (c, i);
                    worst = std::max (worst, std::abs (want - buf.getSample (h, i)));
                }
            }
            // every other speaker silent
            juce::StringArray quiet;
            for (int h = 0; h < 12; ++h)
            {
                bool used = false;
                for (int t = 0; t < tl.channels(); ++t)
                {
                    int x = host.indexOf (tl.speakers[(size_t) t].label);
                    if (x < 0) x = host.indexOf (tl.speakers[(size_t) t].label == "M+110" ? "M+090" : "M-090");
                    used = used || x == h;
                }
                if (! used && buf.getMagnitude (h, 0, buf.getNumSamples()) != 0.0f) quiet.add (host.speakers[(size_t) h].label);
            }
            if (! quiet.isEmpty()) worst = 1.0;
            (target == "2.0" ? worst2 : worst51) = worst;
        }
        check (worst2 <= 1e-6 && worst51 <= 1e-6,
               "Fold-down: 7.1.4 monitored on 2.0 equals BS.775 x the 7.1.4 to 5.1 table, and on 5.1 the 7.1.4 table, within 1e-6 ("
                   + juce::String (worst2, 9) + ", " + juce::String (worst51, 9) + "; 5.1 on " + placed51.trim() + "), the other speakers silent");

        // the speaker sets the monitor offers, and back to the full layout (bit for bit)
        const auto sets = mon->speakerSets();
        mon->setSpeakerSet ({});
        auto buf = in;
        run (*mon, buf);
        bool same = true;
        for (int c = 0; c < 12; ++c) for (int i = 0; i < in.getNumSamples(); ++i) same = same && buf.getSample (c, i) == in.getSample (c, i);
        check (sets.joinIntoString (" ") == "7.1.4 5.1 2.0" && same,
               "Monitor speaker sets: 7.1.4 offers itself, 5.1 and 2.0 (" + sets.joinIntoString (", ") + "); the full set plays the bus bit for bit");

        // an edited table: the monitor follows it, Undo puts the documented gain back, the edit is kept with the session
        e->getUndoManager().beginNewTransaction ("fold gain");
        mon->setTableGain ("5.1", "2.0", "M+030", "M+110", 0.5);
        mon->setSpeakerSet ("2.0");
        buf = in;
        run (*mon, buf);
        auto edited = mon->tables();
        fd::Matrix product;
        fd::chain (edited, "7.1.4", "2.0", product);
        double worstEdited = 0;
        for (int i = 0; i < in.getNumSamples(); ++i)
        {
            double want = 0;
            for (int c = 0; c < 12; ++c) want += product[0][(size_t) c] * in.getSample (c, i);
            worstEdited = std::max (worstEdited, std::abs (want - buf.getSample (0, i)));
        }
        const bool editedOk = std::abs (fd::fromState (mon->state)[0].get ("M+030", "M+110") - 0.5) < 1e-15 && worstEdited <= 1e-6;
        e->getUndoManager().undo();
        const bool undone = std::abs (mon->tables()[0].get ("M+030", "M+110") - k) < 1e-15;
        check (editedOk && undone, "Fold-down: a gain edited in a table changes what is heard (within 1e-6), is kept with the session's monitor, and Undo restores BS.775's");

        // per-speaker delay stays exact to the sample after a fold-down; solo picks speakers of the set monitored
        {
            auto layout = im::preset ("7.1.4");
            layout.speakers[1].delayMs = 1000.0 * 7.0 / rate;      // M-030: 7 samples
            im::scene::setOutputLayout (*e, layout, nullptr);
            mon->refresh();
            mon->setSpeakerSet ("2.0");
            auto b2 = in;
            run (*mon, b2);
            auto b0 = in;
            layout.speakers[1].delayMs = 0;
            im::scene::setOutputLayout (*e, layout, nullptr);
            mon->refresh();
            run (*mon, b0);
            bool exact = true;
            for (int i = 0; i < in.getNumSamples(); ++i) exact = exact && b2.getSample (1, i) == (i < 7 ? 0.0f : b0.getSample (1, i - 7)) && b2.getSample (0, i) == b0.getSample (0, i);
            mon->setSolo ({ 1 });
            auto b3 = in;
            run (*mon, b3);
            const bool solo = b3.getMagnitude (0, 0, b3.getNumSamples()) == 0.0f && b3.getMagnitude (1, 0, b3.getNumSamples()) > 0.0f;
            mon->setSolo ({});
            check (exact && solo, "Monitor: on the 2.0 fold-down a speaker's delay is exact to the sample (7), and soloing the right speaker leaves it alone playing");
        }
        mon->setSpeakerSet ({});
        mon->baseClassDeinitialise();
    }

    //==============================================================================
    inline double sineLevel (const float* x, int from, int n, double freq)
    {
        // the amplitude of `freq` in x[from, from + n) (n a whole number of cycles), by correlation
        double c = 0, s = 0;
        for (int i = 0; i < n; ++i) { const double ph = 2.0 * juce::MathConstants<double>::pi * freq * (from + i) / rate; c += x[from + i] * std::cos (ph); s += x[from + i] * std::sin (ph); }
        return 2.0 * std::sqrt (c * c + s * s) / n;
    }

    inline void bassTests (te::Engine& engine)
    {
        auto e = makeEdit (engine, "bass", "5.1");
        auto* mon = monitorOf (*e);
        if (mon == nullptr) { check (false, "Bass management: the Monitor is on the speaker bus"); return; }
        mon->setBassManagement (true, 80.0, 0.0);

        // 40 Hz on the five mains: the sub carries their low bands' sum (an LR4 low-pass at 80 Hz: 1 / (1 + (40/80)^4) each)
        const int n = (int) rate * 4;
        juce::AudioBuffer<float> buf (6, n);
        buf.clear();
        const double amp = 0.1;
        const int mains[] { 0, 1, 2, 4, 5 };
        for (int c : mains) for (int i = 0; i < n; ++i) buf.setSample (c, i, (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 40.0 * i / rate)));
        run (*mon, buf, 64);
        const int from = (int) rate * 2, len = (int) rate;          // settled; 40 whole cycles
        const double sub = sineLevel (buf.getReadPointer (3), from, len, 40.0);
        const double expected = 5.0 * amp / (1.0 + std::pow (40.0 / 80.0, 4.0));
        const double errDb = std::abs (juce::Decibels::gainToDecibels (sub / expected));
        check (errDb <= 0.1, "Bass management: 40 Hz on the five mains reaches the sub as the sum of their low bands (4th-order Linkwitz-Riley at 80 Hz), within 0.1 dB ("
                                 + juce::String (errDb, 4) + " dB)");

        // an impulse on one speaker: that speaker plus the sub is flat from 20 Hz to 20 kHz within 0.1 dB
        mon->setBassManagement (false, 80.0, 0.0);
        mon->setBassManagement (true, 80.0, 0.0);                    // fresh filters
        const int size = 1 << 16;
        juce::AudioBuffer<float> imp (6, size);
        imp.clear();
        imp.setSample (0, 0, 1.0f);
        run (*mon, imp, 64);
        std::vector<float> sum ((size_t) size * 2, 0.0f);
        for (int i = 0; i < size; ++i) sum[(size_t) i] = imp.getSample (0, i) + imp.getSample (3, i);
        juce::dsp::FFT fft (16);
        fft.performFrequencyOnlyForwardTransform (sum.data());
        double lo = 1e9, hi = -1e9;
        for (int b = 1; b < size / 2; ++b)
        {
            const double f = b * rate / size;
            if (f < 20.0 || f > 20000.0) continue;
            const double db = juce::Decibels::gainToDecibels ((double) sum[(size_t) b], -300.0);
            lo = std::min (lo, db); hi = std::max (hi, db);
        }
        check (lo > -0.1 && hi < 0.1, "Bass management: a speaker and the sub together are flat from 20 Hz to 20 kHz within 0.1 dB (" + juce::String (lo, 4) + " to " + juce::String (hi, 4) + " dB)");

        // the crossover follows its setting, and the speaker keeps only the highs
        mon->setBassManagement (true, 120.0, 0.0);
        juce::AudioBuffer<float> b120 (6, n);
        b120.clear();
        for (int i = 0; i < n; ++i) b120.setSample (0, i, (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 40.0 * i / rate)));
        run (*mon, b120, 64);
        const double sub120 = sineLevel (b120.getReadPointer (3), from, len, 40.0), left120 = sineLevel (b120.getReadPointer (0), from, len, 40.0);
        const double want120 = amp / (1.0 + std::pow (40.0 / 120.0, 4.0)), wantLeft = amp * std::pow (40.0 / 120.0, 4.0) / (1.0 + std::pow (40.0 / 120.0, 4.0));
        check (std::abs (juce::Decibels::gainToDecibels (sub120 / want120)) <= 0.1 && std::abs (juce::Decibels::gainToDecibels (left120 / wantLeft)) <= 0.2,
               "Bass management: at a 120 Hz crossover 40 Hz goes to the sub as the low band, and the speaker keeps the high band (" + juce::String (juce::Decibels::gainToDecibels (left120 / amp), 1) + " dB)");

        // the LFE channel's own content joins the sub at its gain (+10 dB here)
        mon->setBassManagement (true, 80.0, 10.0);
        juce::AudioBuffer<float> lfe (6, n);
        lfe.clear();
        for (int i = 0; i < n; ++i) lfe.setSample (3, i, (float) (0.01 * std::sin (2.0 * juce::MathConstants<double>::pi * 50.0 * i / rate)));
        run (*mon, lfe, 64);
        const double lfeOut = sineLevel (lfe.getReadPointer (3), from, len, 50.0);
        check (std::abs (juce::Decibels::gainToDecibels (lfeOut / 0.01) - 10.0) <= 0.05, "Bass management: the LFE channel's own content reaches the sub at its gain (+10 dB set: "
                                                                                             + juce::String (juce::Decibels::gainToDecibels (lfeOut / 0.01), 2) + " dB)");

        // 22.2: each side's lows to its own sub, the centre's to both
        {
            auto e2 = makeEdit (engine, "bass222", "22.2");
            auto* m2 = monitorOf (*e2);
            const auto l = im::preset ("22.2");
            if (m2 != nullptr)
            {
                m2->setBassManagement (true, 80.0, 0.0);
                juce::AudioBuffer<float> b (24, n);
                b.clear();
                const int left = l.indexOf ("M+060"), centre = l.indexOf ("M+000");
                for (int i = 0; i < n; ++i) b.setSample (left, i, (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 40.0 * i / rate)));
                run (*m2, b, 64);
                const double s1 = sineLevel (b.getReadPointer (l.indexOf ("LFE1")), from, len, 40.0), s2 = sineLevel (b.getReadPointer (l.indexOf ("LFE2")), from, len, 40.0);
                b.clear();
                m2->setBassManagement (false, 80.0, 0.0); m2->setBassManagement (true, 80.0, 0.0);
                for (int i = 0; i < n; ++i) b.setSample (centre, i, (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 40.0 * i / rate)));
                run (*m2, b, 64);
                const double c1 = sineLevel (b.getReadPointer (l.indexOf ("LFE1")), from, len, 40.0), c2 = sineLevel (b.getReadPointer (l.indexOf ("LFE2")), from, len, 40.0);
                const double low = amp / (1.0 + std::pow (0.5, 4.0));
                check (std::abs (s1 - low) / low < 0.012 && s2 < low * 1e-3 && std::abs (c1 - low / 2) / low < 0.012 && std::abs (c2 - low / 2) / low < 0.012,
                       "Bass management on 22.2: a left speaker's lows go to LFE1 alone, the centre's half to each sub");
                m2->baseClassDeinitialise();
            }
            else check (false, "Bass management on 22.2: no Monitor");
        }

        // the monitor on the audio thread: fold-down, bass management, delay and solo for a minute at 64 samples, no allocation
        {
            auto e3 = makeEdit (engine, "alloc", "7.1.4");
            auto* m3 = monitorOf (*e3);
            if (m3 == nullptr) { check (false, "Monitor: no Monitor for the allocation test"); return; }
            m3->setSpeakerSet ("5.1");
            m3->setBassManagement (true, 80.0, 10.0);
            m3->setSolo ({ 0, 1, 2, 3, 4, 5 });
            juce::AudioBuffer<float> b (12, 64);
            long allocations = -1;
            bool finite = true;
            std::thread audio ([&]
            {
                const long before = tonkori::testalloc::count.load();
                {
                    tonkori::testalloc::Scope counting;
                    juce::Random r (5);
                    for (int blk = 0; blk < 45000; ++blk)
                    {
                        for (int c = 0; c < 12; ++c) for (int i = 0; i < 64; ++i) b.setSample (c, i, r.nextFloat() * 0.2f - 0.1f);
                        te::PluginRenderContext rc (&b, 0, 64, nullptr, 0.0, { te::TimePosition::fromSamples (blk * 64, rate), te::TimePosition::fromSamples (blk * 64 + 64, rate) }, true, false, false, false);
                        m3->applyToBuffer (rc);
                        for (int c = 0; c < 12; ++c) finite = finite && std::isfinite (b.getMagnitude (c, 0, 64));
                    }
                }
                allocations = tonkori::testalloc::count.load() - before;
            });
            audio.join();
            check (allocations == 0 && finite, "Monitor: a minute of 7.1.4 folded to 5.1 with bass management, delay and solo at 64 samples, zero allocations on the audio thread ("
                                                   + juce::String (allocations) + ")");
            m3->baseClassDeinitialise();
        }
        mon->baseClassDeinitialise();
    }

    inline void tests (te::Engine& engine)
    {
        foldTests (engine);
        bassTests (engine);
    }
}
