// Tonkori Immersive, phase 5 (Build 54): the binaural monitor. Group 74. docs/DESIGN-IMMERSIVE.md, section 4:
//   - an object at 90 degrees azimuth: the interaural time difference at the output equals the HRTF's own within
//     one sample;
//   - straight ahead: left and right within 0.5 dB;
//   - the convolution's latency is reported to delay compensation, and the null with its compensation is exact;
//   - an invalid SOFA file is refused with a message, and nothing else changes.
// Also: the shipped HRTF set (its own licence read from the file), loading at other rates, a personal HRTF
// imported, a set with its delays in a separate field, block sizes, silence. The renderer's maths come first; the
// processor (Tonkori Immersive Binaural) and its place in the engine's delay compensation last.
//
// An object exactly on a speaker drives that speaker alone (BS.2127; phase 2 checks it against EAR), so "an
// object at 90 degrees" here is the speaker bus with M+090 of 7.1.4 carrying it.

#include "../src/immersive/Binaural.h"
#include "../src/immersive/BinauralProcessor.h"

namespace binauraltest
{
    namespace im = tonkori::immersive;
    namespace bi = tonkori::immersive::binaural;

    inline double energy (const std::vector<float>& x) { double e = 0; for (auto v : x) e += (double) v * v; return e; }

    /** Runs the renderer over the whole input in blocks of 'block' samples. */
    inline void render (bi::Renderer& r, const std::vector<std::vector<float>>& in, std::vector<float>& left, std::vector<float>& right, int block)
    {
        const int n = in.empty() ? 0 : (int) in[0].size();
        left.assign ((size_t) n, 0.0f);
        right.assign ((size_t) n, 0.0f);
        std::vector<const float*> ptrs (in.size());
        for (int pos = 0; pos < n; pos += block)
        {
            const int len = std::min (block, n - pos);
            for (size_t c = 0; c < in.size(); ++c) ptrs[c] = in[c].data() + pos;
            r.process (ptrs.data(), (int) ptrs.size(), left.data() + pos, right.data() + pos, len);
        }
    }

    inline std::vector<std::vector<float>> impulseOn (int channels, int channel, int n, int at, float level = 1.0f)
    {
        std::vector<std::vector<float>> in ((size_t) channels, std::vector<float> ((size_t) n, 0.0f));
        in[(size_t) channel][(size_t) at] = level;
        return in;
    }

    //==============================================================================
    inline void sofaTests (const juce::File& dir)
    {
        auto shipped = bi::loadShipped (48000.0);
        check (shipped.ok() && shipped.set->directions == 2354 && shipped.set->length() == 128 && shipped.set->rate() == 48000.0
               && shipped.set->name.contains ("KU100") && shipped.set->licence == "CC 3.0 BY-SA",
               "Binaural: the shipped HRTF set (TH Koeln, Neumann KU100, 2354 directions, 128 taps at 48 kHz) loads through libmysofa; "
               "its licence, read from the file itself: " + (shipped.ok() ? shipped.set->licence : shipped.error));

        auto at44 = bi::loadShipped (44100.0), at96 = bi::loadShipped (96000.0);
        check (at44.ok() && at96.ok() && at44.set->rate() == 44100.0 && at96.set->rate() == 96000.0 && at96.set->length() >= 250,
               "Binaural: the shipped set is resampled to 44.1 and 96 kHz when the session runs there");

        auto folder = dir.getChildFile ("HRTFs");
        folder.deleteRecursively();
        bi::Library lib (folder);
        const auto namesBefore = lib.names();
        check (namesBefore.size() == 1 && namesBefore[0] == bi::Library::shippedName(), "Binaural: a fresh library holds the shipped set alone");

        // refused, with a message, and nothing else changes
        auto text = dir.getChildFile ("not a sofa.sofa");
        text.replaceWithText ("This is not an HRTF.");
        auto empty = dir.getChildFile ("empty.sofa");
        empty.replaceWithText ({});
        auto cut = dir.getChildFile ("cut short.sofa");
        {
            juce::MemoryBlock all;
            bi::shippedData (all);
            cut.replaceWithData (all.getData(), 100000);
        }
        juce::StringArray messages;
        bool refused = true;
        for (auto& f : { text, empty, cut })
        {
            const auto r = lib.import (f);
            refused = refused && r.failed() && r.getErrorMessage().isNotEmpty();
            messages.add (f.getFileName() + ": " + r.getErrorMessage());
        }
        check (refused && lib.names() == namesBefore && ! folder.getChildFile ("not a sofa.sofa").exists() && folder.findChildFiles (juce::File::findFiles, false).isEmpty(),
               "Binaural: invalid SOFA files are refused with a message, and the library is as it was (" + messages.joinIntoString ("; ") + ")");

        // a personal HRTF
        auto mine = dir.getChildFile ("My Ears.sofa");
        {
            juce::MemoryBlock all;
            bi::shippedData (all);
            mine.replaceWithData (all.getData(), all.getSize());
        }
        const auto imported = lib.import (mine);
        auto loaded = lib.load ("My Ears", 48000.0);
        check (imported.wasOk() && lib.names().contains ("My Ears") && loaded.ok() && loaded.set->directions == 2354,
               "Binaural: a personal HRTF (a SOFA file) is imported into the library and loads by its name");
        bi::Library again (folder);
        check (again.names().contains ("My Ears"), "Binaural: the personal HRTF is still there when the library is opened again (after a restart)");
        // a set that keeps its interaural delays in a field of its own (libmysofa's CIPIC subject 3, both ways)
        {
            auto tests = juce::File (TONKORI_SOURCE_DIR).getChildFile ("libs/libmysofa/tests");
            auto plain = bi::loadSofa (tests.getChildFile ("CIPIC_subject_003_hrir_final.sofa"), 48000.0);
            auto split = bi::loadSofa (tests.getChildFile ("CIPIC_subject_003_hrir_final_itdInDelayField.sofa"), 48000.0);
            if (plain.ok() && split.ok())
            {
                std::vector<float> pl, pr, sl, sr;
                plain.set->filter (80.0, 0.0, pl, pr);
                split.set->filter (80.0, 0.0, sl, sr);
                const int a = bi::onsetSample (pr.data(), (int) pr.size()) - bi::onsetSample (pl.data(), (int) pl.size());
                const int b = bi::onsetSample (sr.data(), (int) sr.size()) - bi::onsetSample (sl.data(), (int) sl.size());
                check (std::abs (a - b) <= 1 && a > 10, "Binaural: a set with its delays in a separate field (Data.Delay) gives the same interaural time difference as the "
                                                        "same set with them in the responses (" + juce::String (b) + " and " + juce::String (a) + " samples at 80 degrees)");
            }
            else check (false, "Binaural: the CIPIC pair from libmysofa's tests did not load: " + plain.error + " / " + split.error);
        }
        auto missing = lib.load ("Nobody's Ears", 48000.0);
        check (! missing.ok() && missing.error.isNotEmpty(), "Binaural: asking for a set that isn't there says so");
    }

    //==============================================================================
    inline void rendererTests()
    {
        const double rate = 48000.0;
        auto shipped = bi::loadShipped (rate);
        if (! shipped.ok()) { check (false, "Binaural renderer: no shipped set: " + shipped.error); return; }
        const auto& layout = im::preset ("7.1.4");
        bi::Renderer r;
        const auto prepared = r.prepare (layout, *shipped.set, rate);
        check (prepared.wasOk() && r.latency() == bi::Renderer::partition && bi::Renderer::partition == 128,
               "Binaural renderer: 7.1.4's twelve speakers prepared; its latency is one partition, 128 samples (2.7 ms at 48 kHz)");

        // 90 degrees: the interaural time difference is the HRTF's own
        {
            std::vector<float> hl, hr;
            shipped.set->filter (90.0, 0.0, hl, hr);
            const int ownL = bi::onsetSample (hl.data(), (int) hl.size()), ownR = bi::onsetSample (hr.data(), (int) hr.size());
            const int own = ownR - ownL;
            const int at = 1000, n = 4096;
            auto in = impulseOn (layout.channels(), layout.indexOf ("M+090"), n, at);
            std::vector<float> L, R;
            render (r, in, L, R, 256);
            const int outL = bi::onsetSample (L.data(), n), outR = bi::onsetSample (R.data(), n);
            const int itd = outR - outL;
            check (std::abs (itd - own) <= 1 && own >= 25 && own <= 40 && outL == at + r.latency() + ownL,
                   "Binaural renderer: an object at 90 degrees (M+090): interaural time difference " + juce::String (itd) + " samples, the HRTF's own "
                   + juce::String (own) + " (" + juce::String (own / rate * 1000.0, 3) + " ms, left ear first); the left ear's onset at the input's plus the latency");
        }
        // straight ahead
        {
            const int n = 4096;
            r.reset();
            auto in = impulseOn (layout.channels(), layout.indexOf ("M+000"), n, 500);
            std::vector<float> L, R;
            render (r, in, L, R, 512);
            const double diff = 10.0 * std::log10 (energy (L) / std::max (1e-30, energy (R)));
            check (std::abs (diff) < 0.5, "Binaural renderer: straight ahead (M+000), left and right within 0.5 dB (" + juce::String (diff, 3)
                                          + " dB; the shipped KU100's mirror levels evened out, its raw measurement being 1.0 dB apart here)");
        }
        // the null against a direct convolution, with the latency taken off
        {
            const int n = 6000;
            juce::Random rnd (74);
            r.reset();
            auto in = impulseOn (layout.channels(), 0, n, 0, 0.0f);
            const int ch = layout.indexOf ("U-135");
            for (int i = 0; i < n; ++i) in[(size_t) ch][(size_t) i] = rnd.nextFloat() - 0.5f;
            std::vector<float> L, R;
            render (r, in, L, R, 333);
            std::vector<float> hl, hr;
            shipped.set->filter (-135.0, 30.0, hl, hr);
            double err = 0, sig = 0;
            const int lat = r.latency();
            for (int i = 0; i + lat < n; ++i)
            {
                double yl = 0, yr = 0;
                for (int k = 0; k < (int) hl.size() && k <= i; ++k) { yl += (double) hl[(size_t) k] * in[(size_t) ch][(size_t) (i - k)]; yr += (double) hr[(size_t) k] * in[(size_t) ch][(size_t) (i - k)]; }
                err += std::pow (L[(size_t) (i + lat)] - yl, 2) + std::pow (R[(size_t) (i + lat)] - yr, 2);
                sig += yl * yl + yr * yr;
            }
            const double nullDb = 10.0 * std::log10 (std::max (1e-30, err) / sig);
            check (nullDb < -110.0, "Binaural renderer: against a direct convolution with the latency taken off, the null is "
                                    + juce::String (nullDb, 1) + " dB (float rounding alone)");
        }
        // exact with a Dirac set: the output is the input, one latency later
        {
            im::Layout one;
            one.id = "custom"; one.name = "one";
            im::Speaker s; s.label = "M+000";
            one.speakers.push_back (s);
            bi::Renderer d;
            auto dirac = bi::diracSet (rate);
            d.prepare (one, *dirac, rate);
            const int n = 5000;
            juce::Random rnd (7);
            std::vector<std::vector<float>> in (1, std::vector<float> ((size_t) n));
            for (auto& v : in[0]) v = 0.5f * (rnd.nextFloat() * 2.0f - 1.0f);
            std::vector<float> L, R;
            render (d, in, L, R, 100);
            double peak = 0;
            for (int i = 0; i + d.latency() < n; ++i)
                peak = std::max ({ peak, (double) std::abs (L[(size_t) (i + d.latency())] - in[0][(size_t) i]), (double) std::abs (R[(size_t) (i + d.latency())] - in[0][(size_t) i]) });
            check (juce::Decibels::gainToDecibels (peak, -300.0) < -120.0, "Binaural renderer: with a Dirac HRTF the output is the input exactly one latency (128 samples) later; residual "
                                                                          + juce::String (juce::Decibels::gainToDecibels (peak, -300.0), 1) + " dBFS");
        }
        // block sizes and silence
        {
            const int n = 3000;
            auto in = impulseOn (layout.channels(), layout.indexOf ("M+030"), n, 77);
            in[(size_t) layout.indexOf ("U+045")][900] = -0.7f;
            std::vector<float> a, b, c, a2, b2, c2;
            r.reset(); render (r, in, a, a2, 64);
            r.reset(); render (r, in, b, b2, 333);
            r.reset(); render (r, in, c, c2, 1);
            check (a == b && b == c && a2 == b2 && b2 == c2, "Binaural renderer: blocks of 64, 333 and 1 sample give the same output, sample for sample");
            r.reset();
            auto quiet = impulseOn (layout.channels(), 0, n, 0, 0.0f);
            std::vector<float> q, q2;
            render (r, quiet, q, q2, 512);
            check (energy (q) == 0.0 && energy (q2) == 0.0, "Binaural renderer: silence in, silence out (no noise, no denormals)");
        }
        // what it costs: 22.2 (the largest layout) at a 64-sample buffer, timed (for the release notes)
        {
            const auto& big = im::preset ("22.2");
            bi::Renderer b;
            b.prepare (big, *shipped.set, rate);
            const int n = (int) rate * 10;
            std::vector<std::vector<float>> in ((size_t) big.channels(), std::vector<float> ((size_t) n));
            juce::Random rnd (22);
            for (auto& ch : in) for (auto& v : ch) v = 0.1f * (rnd.nextFloat() - 0.5f);
            std::vector<float> L, R;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            render (b, in, L, R, 64);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            const double share = ms / 10000.0 * 100.0;
            check (share < 25.0, "Binaural renderer: 22.2 (24 speakers) for 10 s at a 64-sample buffer took " + juce::String (ms, 0) + " ms: "
                                 + juce::String (share, 2) + " % of one core");
        }
        // delayed responses
        {
            auto delayed = bi::diracSet (rate, 0, 20);
            bi::Renderer d;
            im::Layout one;
            one.id = "custom";
            im::Speaker s; s.label = "M+090"; s.azimuth = 90;
            one.speakers.push_back (s);
            d.prepare (one, *delayed, rate);
            auto in = impulseOn (1, 0, 2048, 300);
            std::vector<float> L, R;
            render (d, in, L, R, 256);
            check (bi::onsetSample (R.data(), 2048) - bi::onsetSample (L.data(), 2048) == 20, "Binaural renderer: responses delayed in the set (20 samples on the right ear) come out delayed by as much");
        }
    }

    //==============================================================================
    inline void processorTests (te::Engine& engine, const juce::File& dir)
    {
        namespace fx = tonkori::fx;
        const double rate = 48000.0;
        bi::Library::defaultFolder() = dir.getChildFile ("HRTFs");

        auto proc = fx::create ("immersive.binaural");
        check (proc != nullptr && proc->info.name == "Tonkori Immersive Binaural", "Binaural: Tonkori Immersive Binaural is in Tonkori's processors");
        if (proc == nullptr) return;
        proc->setPlayConfigDetails (2, 2, rate, 512);
        proc->prepareToPlay (rate, 512);
        check (proc->getLatencySamples() == 128, "Binaural: the processor reports its latency, 128 samples, to the host");

        // in an Edit: the engine's delay compensation lines its output up with the timeline
        auto file = dir.getChildFile ("binaural.tracktionedit");
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);  // source paths resolve relative to the saved edit
        auto* t = te::getAudioTracks (*edit)[0];
        const int at = 24000;                                       // 0.5 s
        juce::AudioBuffer<float> b (2, 48000);
        b.clear();
        b.setSample (0, at, 0.5f);                                   // the left channel: M+030 of 2.0
        auto wav = dir.getChildFile ("binaural impulse.wav");
        writeWav (wav, b, rate, 32);
        const bool haveClip = t->insertWaveClip ("impulse", wav, { { 0_tp, te::TimePosition::fromSeconds (1.0) }, {} }, false) != nullptr;   // (the track holds it)
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        t->pluginList.insertPlugin (plug, 0, nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        auto out = renderEdit (engine, *edit, dir.getChildFile ("binaural render.wav"), rate, 1.0);

        auto shipped = bi::loadShipped (rate);
        std::vector<float> hl, hr;
        if (shipped.ok()) shipped.set->filter (30.0, 0.0, hl, hr);
        const int expectL = at + bi::onsetSample (hl.data(), (int) hl.size()), expectR = at + bi::onsetSample (hr.data(), (int) hr.size());
        const int gotL = out.getNumSamples() > 0 ? bi::onsetSample (out.getReadPointer (0), out.getNumSamples()) : -1;
        const int gotR = out.getNumChannels() > 1 ? bi::onsetSample (out.getReadPointer (1), out.getNumSamples()) : -1;
        check (haveClip && gotL == expectL && gotR == expectR && std::abs (plug->getLatencySeconds() - 128.0 / rate) < 1.0e-9,
               "Binaural: in a session the engine compensates the 128 samples: the ears' onsets fall at the timeline's own ("
               + juce::String (gotL) + " and " + juce::String (gotR) + ", expected " + juce::String (expectL) + " and " + juce::String (expectR) + ")");

        // the HRTF set is part of the processor's state
        bi::Library lib (bi::Library::defaultFolder());
        if (auto* p = dynamic_cast<im::BinauralProcessor*> (proc.get()))
        {
            const bool chose = p->chooseHrtf ("My Ears");
            juce::MemoryBlock state;
            p->getStateInformation (state);
            auto again = fx::create ("immersive.binaural");
            again->setStateInformation (state.getData(), (int) state.getSize());
            auto* q = dynamic_cast<im::BinauralProcessor*> (again.get());
            const bool refused = ! p->chooseHrtf ("Nobody's Ears");
            check (chose && q != nullptr && q->hrtfName() == "My Ears" && refused && p->hrtfName() == "My Ears",
                   "Binaural: the chosen HRTF set is saved with the processor; choosing one that isn't there leaves the choice as it was");
        }
        plug = nullptr;
        edit.reset();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        sofaTests (dir);
        rendererTests();
        processorTests (engine, dir);
    }
}
