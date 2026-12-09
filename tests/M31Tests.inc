// Included by EngineSelfTest.cpp. Build 46: Match EQ (the suite's last).
//   A source and a reference that differ by a known equalizer: the match must find that equalizer. Measured
//   with steady tones through the plug-in, so what is checked is what it does to audio, not what it draws.
//   Then: at rest it is not there; the amount, the range and the limits do what they say; smoothing; no latency
//   and a minimum-phase response; a reference from a file (at the session's rate and at another); the state;
//   a change of filter that does not click; silence is not counted; no key input, nothing heard.

namespace matchfx
{
    using namespace fxt;
    using newfx::make; using newfx::f1; using newfx::f2;

    inline juce::AudioBuffer<float> whiteNoise (double rate, double seconds, int seed, float level = 0.1f)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        juce::Random r (seed);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, level * (r.nextFloat() * 2.0f - 1.0f));
        return b;
    }

    /** A buffer through a chain of filters: the known difference between a source and its reference. */
    inline juce::AudioBuffer<float> shaped (const juce::AudioBuffer<float>& in, const std::vector<fd::Coeffs>& chain)
    {
        auto out = in;
        for (int c = 0; c < out.getNumChannels(); ++c)
        {
            std::vector<fd::Biquad> f (chain.size());
            for (size_t k = 0; k < chain.size(); ++k) f[k].c = chain[k];
            for (int i = 0; i < out.getNumSamples(); ++i)
            {
                double x = out.getSample (c, i);
                for (auto& q : f) x = q.process (x);
                out.setSample (c, i, (float) x);
            }
        }
        return out;
    }

    inline double chainDb (const std::vector<fd::Coeffs>& chain, double hz, double rate)
    {
        double db = 0.0;
        for (auto& c : chain) db += fd::gainToDb (c.magnitude (hz, rate));
        return db;
    }

    /** The plug-in hears a source (through it) and a reference (at its key input), then has its filter ready. */
    inline bool teach (fx::Processor& p, const juce::AudioBuffer<float>& source, const juce::AudioBuffer<float>& reference, double rate)
    {
        fx::matchEqCapture (p, 0);
        run (p, source, rate);
        fx::matchEqCapture (p, 1);
        juce::AudioBuffer<float> quiet (2, reference.getNumSamples());
        quiet.clear();
        run (p, quiet, rate, 256, &reference);
        fx::matchEqCapture (p, -1);
        return fx::matchEqWait (p, 8000);
    }

    inline void tests (const juce::File& dir)
    {
        tonkori::ui::LookAndFeel lnf;
        juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
        const double rate = 48000.0;

        // the known difference: a 6 dB low shelf at 150 Hz and a 5 dB dip at 3 kHz
        const std::vector<fd::Coeffs> eq { fd::design (fd::Shape::lowShelf, 150.0, 0.7071, 6.0, rate), fd::design (fd::Shape::bell, 3000.0, 1.0, -5.0, rate) };
        const auto source = whiteNoise (rate, 8.0, 11);
        const auto reference = shaped (source, eq);
        const std::vector<double> probes { 60.0, 100.0, 400.0, 1000.0, 3000.0, 6000.0, 10000.0 };
        // what a centred match of that difference is: the equalizer, less its mean over the octaves between the limits
        auto centred = [&] (double hz, double lo = 30.0, double hi = 18000.0)
        {
            double mean = 0.0; int n = 0;
            for (double f = lo; f <= hi; f *= std::pow (2.0, 1.0 / 24.0)) { mean += chainDb (eq, f, rate); ++n; }
            return chainDb (eq, hz, rate) - mean / n;
        };

        // ===== at rest
        {
            auto p = make ("eq.match");
            const auto in = whiteNoise (rate, 0.5, 3);
            const auto out = run (*p, in, rate);
            bool same = true;
            for (int c = 0; c < 2 && same; ++c)
                for (int i = 0; i < in.getNumSamples(); ++i) if (in.getSample (c, i) != out.getSample (c, i)) { same = false; break; }
            check (same && p->getLatencySamples() == 0, "Match EQ: with nothing learnt it is the input, bit for bit, with no latency");
        }

        // ===== the match itself
        auto p = make ("eq.match");
        setP (*p, "smooth", 1.0f / 6.0f);
        const bool taught = teach (*p, source, reference, rate);
        {
            double worst = 0.0; juce::String at, list;
            for (double hz : probes)
            {
                const double got = gainAt (*p, hz, rate), want = centred (hz);
                list << juce::String (hz, 0) << " Hz " << f2 (got) << " (" << f2 (want) << ")  ";
                if (std::abs (got - want) > worst) { worst = std::abs (got - want); at = juce::String (hz, 0) + " Hz"; }
            }
            check (taught && worst < 0.5,
                   "Match EQ: a source and a reference a 6 dB low shelf and a 5 dB dip apart: tones through it come out as that equalizer, centred (worst "
                       + f2 (worst) + " dB at " + at + ": " + list.trim() + ")");
            const double heardS = fx::matchEqSeconds (*p, 0), heardR = fx::matchEqSeconds (*p, 1);
            check (std::abs (heardS - 8.0) < 0.6 && std::abs (heardR - 8.0) < 0.6,
                   "Match EQ: it says how long it heard each (" + f1 (heardS) + " s of the source, " + f1 (heardR) + " s of the reference, of 8)");
        }

        // ===== no latency, minimum phase: an impulse comes out at once, its largest sample first
        {
            juce::AudioBuffer<float> click (2, (int) rate / 2);
            click.clear();
            run (*p, click, rate);                                    // (the filter in place before the click)
            click.setSample (0, 1000, 0.5f); click.setSample (1, 1000, 0.5f);
            const auto out = run (*p, click, rate);
            int peakAt = 0; float peak = 0.0f; double before = 0.0, after = 0.0;
            for (int i = 0; i < out.getNumSamples(); ++i)
            {
                const float v = std::abs (out.getSample (0, i));
                if (v > peak) { peak = v; peakAt = i; }
                (i < 1000 ? before : after) += (double) v * v;
            }
            check (p->getLatencySamples() == 0 && peakAt == 1000 && before < 1.0e-12 && after > 0.01,
                   "Match EQ: no latency: an impulse comes out on its own sample, its largest value first, nothing before it (peak at " + juce::String (peakAt - 1000) + ")");
        }

        // ===== amount
        {
            const double full = gainAt (*p, 60.0, rate) - gainAt (*p, 3000.0, rate);
            setP (*p, "amount", 50.0f);
            fx::matchEqWait (*p, 8000);
            const double halfWay = gainAt (*p, 60.0, rate) - gainAt (*p, 3000.0, rate);
            setP (*p, "amount", 0.0f);
            fx::matchEqWait (*p, 8000);
            run (*p, whiteNoise (rate, 0.2, 5), rate);                // the old filter leaves over 30 ms
            const auto in = whiteNoise (rate, 0.5, 6);
            const auto out = run (*p, in, rate);
            bool same = true;
            for (int i = 0; i < in.getNumSamples(); ++i) if (in.getSample (0, i) != out.getSample (0, i)) { same = false; break; }
            check (std::abs (halfWay - 0.5 * full) < 0.3 && full > 9.0 && same,
                   "Match EQ: Amount at 50 % does half of it in dB (" + f2 (halfWay) + " of " + f2 (full) + " between 60 Hz and 3 kHz); at 0 % it is the input again, bit for bit");
            setP (*p, "amount", 100.0f);
        }

        // ===== range
        {
            setP (*p, "range", 3.0f);
            fx::matchEqWait (*p, 8000);
            double most = 0.0;
            for (double hz : probes) most = juce::jmax (most, std::abs (gainAt (*p, hz, rate)));
            const double low = gainAt (*p, 60.0, rate);
            check (most <= 3.05 && low > 2.2, "Match EQ: Range at 3 dB: nothing moves more than that (most " + f2 (most) + " dB; 60 Hz, which asked for "
                                                  + f1 (centred (60.0)) + ", gets " + f2 (low) + ")");
            setP (*p, "range", 12.0f);
        }

        // ===== limits
        {
            setP (*p, "low", 300.0f); setP (*p, "high", 1500.0f);
            fx::matchEqWait (*p, 8000);
            const double below = gainAt (*p, 60.0, rate), above = gainAt (*p, 6000.0, rate), inside = fx::matchEqCorrectionDb (*p, 700.0);
            check (std::abs (below) < 0.15 && std::abs (above) < 0.15,
                   "Match EQ: From 300 Hz to 1.5 kHz: below and above the limits it lets go (60 Hz " + f2 (below) + " dB, 6 kHz " + f2 (above) + " dB; 700 Hz " + f2 (inside) + ")");
            setP (*p, "low", 30.0f); setP (*p, "high", 18000.0f);
            fx::matchEqWait (*p, 8000);
        }

        // ===== the state: saved with the session, the same filter after loading
        {
            juce::MemoryBlock mb;
            p->getStateInformation (mb);
            auto q = make ("eq.match");
            q->setStateInformation (mb.getData(), (int) mb.getSize());
            run (*q, whiteNoise (rate, 0.1, 9), rate);                 // (a rate, so the filter can be made)
            const bool ready = fx::matchEqWait (*q, 8000);
            double worst = 0.0;
            for (double hz : probes) worst = juce::jmax (worst, std::abs (fx::matchEqCorrectionDb (*q, hz) - fx::matchEqCorrectionDb (*p, hz)));
            const double tone = gainAt (*q, 60.0, rate) - gainAt (*p, 60.0, rate);
            check (ready && worst < 1.0e-3 && std::abs (tone) < 0.02 && std::abs (fx::matchEqSeconds (*q, 1) - fx::matchEqSeconds (*p, 1)) < 1.0e-6,
                   "Match EQ: both spectra are saved in the plug-in's state: loaded again it is the same filter (curves within " + juce::String (worst, 5)
                       + " dB, 60 Hz through each within " + f2 (std::abs (tone)) + " dB)");
        }

        // ===== a change of filter does not click
        {
            const auto tone = sine (100.0, 0.25f, rate, 1.0);
            juce::AudioBuffer<float> first (2, (int) rate / 2), second (2, (int) rate / 2);
            for (int c = 0; c < 2; ++c) { first.copyFrom (c, 0, tone, c, 0, first.getNumSamples()); second.copyFrom (c, 0, tone, c, first.getNumSamples(), second.getNumSamples()); }
            const auto a = run (*p, first, rate);
            setP (*p, "amount", 0.0f);                                 // 100 Hz stands about 5 dB up: taken away while it plays
            fx::matchEqWait (*p, 8000);
            const auto b = run (*p, second, rate);
            const double steady = maxStep (a, 0, (int) (0.3 * rate), a.getNumSamples());
            const double join = std::abs ((double) b.getSample (0, 0) - (double) a.getSample (0, a.getNumSamples() - 1));
            const double during = maxStep (b, 0, 1, (int) (0.1 * rate));
            const double before = rmsDb (a, 0, (int) (0.3 * rate), a.getNumSamples()), after = rmsDb (b, 0, (int) (0.3 * rate), b.getNumSamples());
            check (join < steady * 1.3 && during < steady * 1.3 && before - after > 3.0,
                   "Match EQ: a new filter comes in beside the old one: a 100 Hz tone changes level by " + f1 (before - after) + " dB without a step (largest step "
                       + juce::String (during / steady, 2) + " of the tone's own)");
            setP (*p, "amount", 100.0f);
            fx::matchEqWait (*p, 8000);
        }

        // ===== smoothing: a narrow notch in the reference is followed at a twelfth of an octave, smoothed away at one octave
        {
            auto n = make ("eq.match");
            const auto notched = shaped (source, { fd::design (fd::Shape::bell, 1000.0, 12.0, -12.0, rate) });
            setP (*n, "smooth", 1.0f / 12.0f);
            teach (*n, source, notched, rate);
            const double fine = fx::matchEqCorrectionDb (*n, 1000.0);
            setP (*n, "smooth", 1.0f);
            fx::matchEqWait (*n, 8000);
            const double broad = fx::matchEqCorrectionDb (*n, 1000.0);
            check (fine < -6.0 && broad > -2.5, "Match EQ: Smoothing: a 12 dB notch a twelfth of an octave wide is followed at 1/12 oct (" + f1 (fine)
                                                    + " dB) and smoothed away at 1 oct (" + f1 (broad) + " dB)");
        }

        // ===== a reference from a file: the same as through the key input; and from a file at another rate
        {
            auto viaFile = make ("eq.match");
            setP (*viaFile, "smooth", 1.0f / 6.0f);
            const auto f = dir.getChildFile ("match-reference.wav");
            writeWav (f, reference, rate, 32);
            fx::matchEqCapture (*viaFile, 0);
            run (*viaFile, source, rate);
            fx::matchEqCapture (*viaFile, -1);
            fx::matchEqReferenceFile (*viaFile, f);
            const bool ready = fx::matchEqWait (*viaFile, 12000);
            double worst = 0.0;
            for (double hz : probes) worst = juce::jmax (worst, std::abs (fx::matchEqCorrectionDb (*viaFile, hz) - fx::matchEqCorrectionDb (*p, hz)));
            check (ready && worst < 0.05, "Match EQ: the reference read from a file gives the same curve as the same audio at the key input (within " + f2 (worst) + " dB)");

            // another recording of the same balance, at 44.1 kHz: different noise, a different rate
            const double other = 44100.0;
            const std::vector<fd::Coeffs> eqOther { fd::design (fd::Shape::lowShelf, 150.0, 0.7071, 6.0, other), fd::design (fd::Shape::bell, 3000.0, 1.0, -5.0, other) };
            const auto f2file = dir.getChildFile ("match-reference-441.wav");
            writeWav (f2file, shaped (whiteNoise (other, 20.0, 77), eqOther), other, 24);
            setP (*viaFile, "smooth", 1.0f / 3.0f);
            fx::matchEqReferenceFile (*viaFile, f2file);
            const bool ready2 = fx::matchEqWait (*viaFile, 12000);
            setP (*p, "smooth", 1.0f / 3.0f);
            fx::matchEqWait (*p, 8000);
            double worst2 = 0.0; juce::String at;
            for (double hz : { 100.0, 400.0, 1000.0, 3000.0, 6000.0, 10000.0 })
            {
                const double d = std::abs (fx::matchEqCorrectionDb (*viaFile, hz) - fx::matchEqCorrectionDb (*p, hz));
                if (d > worst2) { worst2 = d; at = juce::String (hz, 0) + " Hz"; }
            }
            check (ready2 && worst2 < 1.0, "Match EQ: another recording with the same balance, at 44.1 kHz, in a 48 kHz session: the same curve within "
                                               + f2 (worst2) + " dB (at " + at + ")");
            setP (*p, "smooth", 1.0f / 6.0f);

            fx::matchEqReferenceFile (*viaFile, dir.getChildFile ("not-there.wav"));
            juce::Thread::sleep (300);
            const auto said = fx::matchEqStatus (*viaFile);
            check (said.containsIgnoreCase ("could not read") && std::abs (fx::matchEqCorrectionDb (*viaFile, 60.0)) > 3.0,
                   "Match EQ: a file that cannot be read is said so (\"" + said + "\") and the reference it had stays");
        }

        // ===== a sound as its own reference: nothing to do, and it is not in the path
        {
            auto same = make ("eq.match");
            teach (*same, source, source, rate);
            run (*same, whiteNoise (rate, 0.1, 30), rate);
            const auto in = whiteNoise (rate, 0.5, 31);
            const auto out = run (*same, in, rate);
            bool identical = true;
            for (int i = 0; i < in.getNumSamples(); ++i) if (in.getSample (0, i) != out.getSample (0, i)) { identical = false; break; }
            double most = 0.0;
            for (double hz : probes) most = juce::jmax (most, std::abs (fx::matchEqCorrectionDb (*same, hz)));
            check (identical && most < 0.005, "Match EQ: a sound given as its own reference needs nothing: the curve is flat (" + juce::String (most, 4) + " dB) and the sound passes bit for bit");
        }

        // ===== at 96 and 192 kHz (longer filters): the same match
        for (double r : { 96000.0, 192000.0 })
        {
            const std::vector<fd::Coeffs> eqR { fd::design (fd::Shape::lowShelf, 150.0, 0.7071, 6.0, r), fd::design (fd::Shape::bell, 3000.0, 1.0, -5.0, r) };
            const auto src = whiteNoise (r, 6.0, 41);
            auto q = make ("eq.match");
            setP (*q, "smooth", 1.0f / 6.0f);
            const bool ok = teach (*q, src, shaped (src, eqR), r);
            double mean = 0.0; int n = 0;
            for (double f = 30.0; f <= 18000.0; f *= std::pow (2.0, 1.0 / 24.0)) { mean += chainDb (eqR, f, r); ++n; }
            mean /= n;
            double worst = 0.0; juce::String at;
            for (double hz : { 60.0, 1000.0, 3000.0, 10000.0 })
            {
                const double d = std::abs (gainAt (*q, hz, r) - (chainDb (eqR, hz, r) - mean));
                if (d > worst) { worst = d; at = juce::String (hz, 0) + " Hz"; }
            }
            check (ok && worst < 0.5 && q->getLatencySamples() == 0,
                   "Match EQ: at " + juce::String (r / 1000.0, 0) + " kHz the same difference is found (worst " + f2 (worst) + " dB at " + at + "), still with no latency");
        }

        // ===== knobs turned while it plays: filters come and go under the sound, which stays whole
        {
            const auto in = whiteNoise (rate, 6.0, 51);
            const int block = 256;
            p->setRateAndBufferSizeDetails (rate, block);
            p->prepareToPlay (rate, block);
            juce::AudioBuffer<float> io (juce::jmax (2, p->getTotalNumInputChannels()), block);
            juce::MidiBuffer midi;
            juce::Random rnd (5);
            bool finite = true; float peak = 0.0f; int turns = 0;
            const int takenBefore = fx::matchEqFiltersTaken (*p);
            for (int s = 0; s + block <= in.getNumSamples(); s += block)
            {
                io.clear();
                for (int c = 0; c < 2; ++c) io.copyFrom (c, 0, in, c, s, block);
                p->processBlock (io, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < block; ++i)
                    {
                        const float v = io.getSample (c, i);
                        if (! std::isfinite (v)) finite = false;
                        peak = juce::jmax (peak, std::abs (v));
                    }
                if ((s / block) % 6 == 0)
                {
                    setP (*p, "amount", rnd.nextFloat() * 100.0f);
                    setP (*p, "smooth", 0.1f + rnd.nextFloat() * 1.5f);
                    setP (*p, "range", 3.0f + rnd.nextFloat() * 20.0f);
                    fx::matchEqWait (*p, 1);                           // (the plug-in's own timer's work: old filters taken away, new ones asked for)
                    ++turns;
                }
            }
            const int taken = fx::matchEqFiltersTaken (*p) - takenBefore;
            check (finite && peak > 0.05f && peak < 1.0f && taken >= 20,
                   "Match EQ: " + juce::String (turns) + " turns of its knobs in six seconds of playing, " + juce::String (taken) + " new filters brought in: the sound stays whole (peak "
                       + f2 (juce::Decibels::gainToDecibels (peak)) + " dBFS, every sample finite)");
            setP (*p, "amount", 100.0f); setP (*p, "smooth", 1.0f / 6.0f); setP (*p, "range", 12.0f);
            fx::matchEqWait (*p, 8000);
        }

        // ===== what it costs
        {
            const auto in = whiteNoise (rate, 10.0, 61);
            run (*p, whiteNoise (rate, 0.2, 60), rate);
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            const auto out = run (*p, in, rate);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            check (ms < 3000.0 && std::abs (gainAt (*p, 60.0, rate) - centred (60.0)) < 0.5,
                   "Match EQ: ten seconds of stereo at 48 kHz through its filter take " + juce::String ((int) std::lround (ms)) + " ms here (" + juce::String (ms / 100.0, 1) + " % of real time, on one core)");
        }

        // a picture of the panel, when asked for (TONKORI_PANEL_SHOTS=folder)
        if (auto folder = juce::SystemStats::getEnvironmentVariable ("TONKORI_PANEL_SHOTS", {}); folder.isNotEmpty())
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
            auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 2.0f);
            juce::File f (folder + "/eq.match.png");
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }

        // ===== silence is not counted; and with no key input the reference hears nothing
        {
            auto s = make ("eq.match");
            juce::AudioBuffer<float> partly (2, (int) (rate * 4.0));
            partly.clear();
            const auto two = whiteNoise (rate, 2.0, 21);
            for (int c = 0; c < 2; ++c) partly.copyFrom (c, 0, two, c, 0, two.getNumSamples());
            fx::matchEqCapture (*s, 0);
            run (*s, partly, rate);
            fx::matchEqCapture (*s, 1);
            const auto in = whiteNoise (rate, 1.0, 22);
            const auto out = run (*s, in, rate);                       // nothing at the key input
            fx::matchEqCapture (*s, -1);
            fx::matchEqWait (*s, 8000);
            const double heard = fx::matchEqSeconds (*s, 0), heardRef = fx::matchEqSeconds (*s, 1);
            bool same = true;
            for (int i = 0; i < in.getNumSamples(); ++i) if (in.getSample (0, i) != out.getSample (0, i)) { same = false; break; }
            check (heard > 1.6 && heard < 2.4 && heardRef == 0.0 && same,
                   "Match EQ: two seconds of sound and two of silence count as " + f1 (heard) + " s heard; with nothing at the key input the reference hears nothing and the sound passes untouched");
        }
    }
}
