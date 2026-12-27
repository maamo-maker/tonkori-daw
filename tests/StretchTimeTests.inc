// Included by EngineSelfTest.cpp. Stretched audio keeps its time (group 233): a click in the file is heard where it belongs, with
// every stretching method, at every speed, from the file's start and from the middle of it. Written before the fix: at 96 kHz
// one method was 10 ms late from the start on, another up to 13 ms early, in stretched clips and in every launched one.

#include "model/Stretch.h"

namespace stretchtimetest
{
    constexpr double rate = 96000.0;

    /** A struck note: 2 ms of rise, 60 ms of fall, three partials. */
    inline void addStrike (juce::AudioBuffer<float>& b, double at)
    {
        for (int i = 0; i < (int) (0.12 * rate); ++i)
        {
            const double t = i / rate, env = juce::jmin (1.0, t / 0.002) * std::exp (-t / 0.02);
            b.addSample (0, (int) (at * rate) + i, (float) (0.3 * env * (std::sin (6.2832 * 440 * t) + std::sin (6.2832 * 1370 * t) + std::sin (6.2832 * 3100 * t))));
        }
    }

    /** A minute and a bit with a struck note at every half second from 0.5 s on. */
    inline juce::File strikes (const juce::File& dir)
    {
        const double seconds = 80.0;
        const auto f = dir.getChildFile ("strikes.wav");
        juce::AudioBuffer<float> b (1, (int) (seconds * rate));
        b.clear();
        for (double at = 0.5; at < seconds - 0.4; at += 0.5) addStrike (b, at);
        writeWav (f, b, rate, 32);
        return f;
    }

    /** The energy of each quarter of a millisecond, summed over one. */
    inline std::vector<double> energy (const juce::AudioBuffer<float>& b)
    {
        const int hop = (int) (rate / 4000.0);
        std::vector<double> e;
        for (int i = 0; i + hop * 4 <= b.getNumSamples(); i += hop)
        {
            double s = 0;
            for (int k = 0; k < hop * 4; ++k) s += (double) b.getSample (0, i + k) * b.getSample (0, i + k);
            e.push_back (s);
        }
        return e;
    }

    /** Where, within `around` seconds of `at`, the sound is most like a strike played at this speed (the two energies laid over
        each other: an attack made softer to both sides alike is where it was). Nothing where there is hardly a sound. */
    inline std::optional<double> strikeNear (const std::vector<double>& e, const std::vector<double>& strike, double speed, double at, double around)
    {
        const int before = 80, length = before + (int) (4000 * 0.10 / speed);
        std::vector<double> t;
        for (int i = 0; i < length; ++i)
        {
            const double x = 400.0 + (i - before) * speed;                      // the strike begins at 0.1 s of its own audio
            const int k = (int) x;
            t.push_back (k >= 0 && k + 1 < (int) strike.size() ? strike[(size_t) k] + (x - k) * (strike[(size_t) k + 1] - strike[(size_t) k]) : 0.0);
        }
        double best = -1; int where = -1;
        for (int i = (int) std::lround ((at - around) * 4000); i < (at + around) * 4000; ++i)
        {
            double sum = 0;
            for (int k = 0; k < length; ++k) if (const int n = i - before + k; n >= 0 && n < (int) e.size()) sum += e[(size_t) n] * t[(size_t) k];
            if (sum > best) { best = sum; where = i; }
        }
        double own = 0;
        for (double x : t) own += x * x;
        if (where < 0 || best < own * 0.1) return {};
        return where / 4000.0;
    }

    struct Said { double mean = 0, worst = 0, where = 0; int count = 0, asked = 0; };

    /** What is heard from the clip's start on. */
    inline juce::AudioBuffer<float> rendered (te::Edit& edit, te::AudioClipBase& clip, double length, const juce::File& out)
    {
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (edit));
        p.destFile = out;
        p.audioFormat = edit.engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = rate;
        p.blockSizeForAudio = 512;
        p.time = { clip.getPosition().getStart(), te::TimeDuration::fromSeconds (length) };
        p.usePlugins = true; p.useMasterPlugins = false; p.canRenderInMono = false; p.checkNodesForAudio = false;
        out.deleteFile();
        juce::File f;
        for (int attempt = 0; attempt < 12 && ! f.existsAsFile(); ++attempt)        // (the engine has to have looked at a new file first)
        {
            if (attempt > 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            f = te::Renderer::renderToFile ("stretch", p);
        }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        return b;
    }

    /** The strikes heard of a clip of this file: how far from where they belong (ms; late is positive). */
    inline Said measure (te::Edit& edit, te::AudioClipBase& clip, double length, double fileFrom, double speed, const juce::File& out,
                         std::function<double (double)> placed = nullptr)
    {
        const auto b = rendered (edit, clip, length, out);
        Said s;
        if (b.getNumSamples() == 0) return s;
        static const auto strike = [&] { juce::AudioBuffer<float> one (1, (int) (0.5 * rate)); one.clear(); addStrike (one, 0.1); return energy (one); }();
        const auto e = energy (b);
        for (double source = std::ceil (fileFrom * 2.0 + 0.2) / 2.0; (placed ? placed (source) : (source - fileFrom) / speed) < length - 0.06; source += 0.5)
        {
            const double at = placed ? placed (source) : (source - fileFrom) / speed;
            ++s.asked;
            if (const auto t = strikeNear (e, strike, speed, at, 0.24 / speed))
            {
                const double off = (*t - at) * 1000.0;
                s.mean += off; ++s.count;
                if (std::abs (off) > std::abs (s.worst)) { s.worst = off; s.where = at; }
            }
        }
        if (s.count > 0) s.mean /= s.count;
        return s;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto file = strikes (dir);
        bool allOk = true;
        juce::StringArray lines;
        auto modes = tonkori::stretch::algorithms();
        for (auto& a : modes)
        {
            juce::String line = juce::String (a.name).paddedRight (' ', 32);
            for (double speed : { 1.0, 0.8, 0.5, 1.25, 1.6 })
                for (double from : { 0.0, 3.25 })
                {
                    auto edit = aaftest::freshEdit (engine, dir.getChildFile ("stretch time.tracktionedit"));
                    edit->ensureNumberOfAudioTracks (1);
                    auto w = te::getAudioTracks (*edit)[0]->insertWaveClip ("strikes", file, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
                    w->setUsesProxy (false);
                    w->setTimeStretchMode (a.mode);
                    w->setSpeedRatio (speed);
                    w->setOffset (te::TimeDuration::fromSeconds (from / speed));
                    w->setLength (te::TimeDuration::fromSeconds (4.0), true);
                    const auto s = measure (*edit, *w, 4.0, from, speed, dir.getChildFile ("stretch out.wav"));
                    // (the oldest method moves pieces of the sound to where they join best, and at low speeds plays a strike twice:
                    // that is how it works. At half speed an attack is softened by all but one)
                    const double limit = a.mode == te::TimeStretcher::soundtouchBetter ? 50.0 : speed < 0.6 ? 12.0 : 6.0;
                    const bool ok = std::abs (s.worst) < limit && s.count == s.asked && s.count > 2;
                    allOk = allOk && ok;
                    line << "  " << juce::String (speed, 2) << "/" << juce::String (from, 1) << ": " << juce::String (s.mean, 1) << " (" << juce::String (s.worst, 1) << ", " << s.count << "/" << s.asked << ")";
                }
            lines.add (line);
        }
        // and it stays there: a minute at four fifths of its speed (the fraction of a sample that a block leaves over adds up)
        bool stays = true;
        for (auto& a : modes)
        {
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("stretch time.tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            auto w = te::getAudioTracks (*edit)[0]->insertWaveClip ("strikes", file, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
            w->setUsesProxy (false);
            w->setTimeStretchMode (a.mode);
            w->setSpeedRatio (0.8);
            w->setLength (te::TimeDuration::fromSeconds (70.0), true);
            const auto s = measure (*edit, *w, 70.0, 0.0, 0.8, dir.getChildFile ("stretch out.wav"));
            stays = stays && std::abs (s.worst) < (a.mode == te::TimeStretcher::soundtouchBetter ? 32.0 : 6.0) && s.count == s.asked;
            lines.add (juce::String (a.name).paddedRight (' ', 32) + "  70 s at 0.80: " + juce::String (s.mean, 1) + " (" + juce::String (s.worst, 1) + ", " + juce::String (s.count) + "/" + juce::String (s.asked) + ")");
        }
        // through a change of tempo: a clip that follows it, 120 bpm for 8 beats, then 132 (a strike on every beat)
        bool follows = true;
        for (auto& a : modes)
        {
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("stretch time.tracktionedit"));
            edit->tempoSequence.getTempo (0)->setBpm (120.0);
            edit->tempoSequence.insertTempo (te::BeatPosition::fromBeats (8.0), 132.0, 1.0f);
            edit->ensureNumberOfAudioTracks (1);
            auto w = te::getAudioTracks (*edit)[0]->insertWaveClip ("strikes", file, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
            w->setUsesProxy (false);
            w->setTimeStretchMode (a.mode);
            w->getLoopInfo().setNumBeats (w->getWaveInfo().getLengthInSeconds() * 2.0);
            w->setAutoTempo (true);
            w->setLength (te::TimeDuration::fromSeconds (12.0), true);
            const auto s = measure (*edit, *w, 12.0, 0.0, 1.0, dir.getChildFile ("stretch out.wav"),
                                    [&] (double source) { return edit->tempoSequence.toTime (te::BeatPosition::fromBeats (source * 2.0)).inSeconds(); });
            follows = follows && std::abs (s.worst) < (a.mode == te::TimeStretcher::soundtouchBetter ? 32.0 : 6.0) && s.count == s.asked && s.count > 20;
            lines.add (juce::String (a.name).paddedRight (' ', 32) + "  120 to 132 bpm: " + juce::String (s.mean, 1) + " (" + juce::String (s.worst, 1) + " at " + juce::String (s.where, 2) + " s, " + juce::String (s.count) + "/" + juce::String (s.asked) + ")");
        }
        // a loop that follows the tempo comes round without a seam: a steady tone, two bars of it at another tempo than its own, over
        // and over. The level never dips, and no sample is far from the one before it
        juce::StringArray loops;
        bool seamless = true, clean = true;
        {
            const auto tone = dir.getChildFile ("tone.wav");
            juce::AudioBuffer<float> t (1, (int) (8.0 * rate));
            for (int i = 0; i < t.getNumSamples(); ++i) t.setSample (0, i, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 375.0 * i / rate)));      // whole cycles to a beat
            writeWav (tone, t, rate, 32);
            for (auto& a : modes)
            {
                if (a.mode == te::TimeStretcher::soundtouchBetter) continue;           // (it joins pieces everywhere: that is how it works)
                auto edit = aaftest::freshEdit (engine, dir.getChildFile ("stretch time.tracktionedit"));
                edit->tempoSequence.getTempo (0)->setBpm (133.0);
                edit->ensureNumberOfAudioTracks (1);
                auto w = te::getAudioTracks (*edit)[0]->insertWaveClip ("tone", tone, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
                w->setUsesProxy (false);
                w->getLoopInfo().setNumBeats (w->getWaveInfo().getLengthInSeconds() * 2.0);          // 120 bpm
                w->setAutoTempo (true);
                w->setTimeStretchMode (a.mode);
                w->setLoopRangeBeats ({ te::BeatPosition::fromBeats (4.0), te::BeatPosition::fromBeats (8.0) });
                w->setLength (te::TimeDuration::fromSeconds (20.0), true);
                const auto b = rendered (*edit, *w, 20.0, dir.getChildFile ("stretch out.wav"));
                float low = 1.0f, step = 0.0f;
                for (int i = (int) (0.2 * rate); i + 960 < b.getNumSamples(); i += 480) low = juce::jmin (low, b.getMagnitude (0, i, 480));
                for (int i = (int) (0.2 * rate); i + 1 < b.getNumSamples(); ++i) step = juce::jmax (step, std::abs (b.getSample (0, i + 1) - b.getSample (0, i)));
                const double usual = 0.5 * juce::MathConstants<double>::twoPi * 375.0 / rate * (a.mode == te::TimeStretcher::disabled ? 1.2 : 1.0);
                const bool ok = low > 0.42f && step < usual * 1.6;
                seamless = seamless && ok;
                loops.add (juce::String (a.name).paddedRight (' ', 32) + "  lowest level " + juce::String (low, 3) + " of 0.5, steepest step " + juce::String (step / usual, 2) + " of a tone's own");
            }
            // tape speed: the tone at four fifths of its speed is a tone, and nothing else; and so is a file at another rate than the session's
            struct Case { const char* name; te::ResamplingQuality quality; double fileRate, speed; };
            // (every clip of a session has the best conversion: BestResampling. The engine's plain one is not used)
            for (auto& k : { Case { "Tape speed, sinc fast", te::ResamplingQuality::sincFast, rate, 0.8 }, Case { "Tape speed, sinc best", te::ResamplingQuality::sincBest, rate, 0.8 },
                             Case { "A 44.1 kHz file, sinc best", te::ResamplingQuality::sincBest, 44100.0, 1.0 }, Case { "44.1 kHz at 1.13, sinc best", te::ResamplingQuality::sincBest, 44100.0, 1.13 } })
            {
                const auto f = dir.getChildFile ("tone at " + juce::String ((int) k.fileRate) + ".wav");
                juce::AudioBuffer<float> t2 (1, (int) (8.0 * k.fileRate));
                for (int i = 0; i < t2.getNumSamples(); ++i) t2.setSample (0, i, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * 375.0 * i / k.fileRate)));
                writeWav (f, t2, k.fileRate, 32);
                auto edit = aaftest::freshEdit (engine, dir.getChildFile ("stretch time.tracktionedit"));
                edit->ensureNumberOfAudioTracks (1);
                auto w = te::getAudioTracks (*edit)[0]->insertWaveClip ("tone", f, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
                w->setUsesProxy (false);
                w->setTimeStretchMode (te::TimeStretcher::disabled);
                w->setResamplingQuality (k.quality);
                w->setSpeedRatio (k.speed);
                w->setLength (te::TimeDuration::fromSeconds (4.0), true);
                const auto b = rendered (*edit, *w, 4.0, dir.getChildFile ("stretch out.wav"));
                // what is left of two seconds when the tone is taken away, and where the tone is (its phase says so, to a fraction of a sample)
                const double hz = 375.0 * k.speed;
                double s1 = 0, c1 = 0, ss = 0, cc = 0, sc = 0;
                const int from = (int) rate, n = juce::jmin ((int) (2.0 * rate), b.getNumSamples() - from);
                for (int i = 0; i < n; ++i)
                {
                    const double x = b.getSample (0, from + i), ph = juce::MathConstants<double>::twoPi * hz * (from + i) / rate;
                    const double sn = std::sin (ph), cs = std::cos (ph);
                    s1 += x * sn; c1 += x * cs; ss += sn * sn; cc += cs * cs; sc += sn * cs;
                }
                const double det = ss * cc - sc * sc, A = (s1 * cc - c1 * sc) / det, B = (c1 * ss - s1 * sc) / det;
                double rest = 0, level = 0;
                for (int i = 0; i < n; ++i)
                {
                    const double ph = juce::MathConstants<double>::twoPi * hz * (from + i) / rate, y = A * std::sin (ph) + B * std::cos (ph);
                    rest += juce::square (b.getSample (0, from + i) - y); level += y * y;
                }
                const double dB = 10.0 * std::log10 (juce::jmax (1.0e-20, rest) / juce::jmax (1.0e-20, level)), out = std::atan2 (B, A) / (juce::MathConstants<double>::twoPi * hz) * rate;
                clean = clean && n > 0 && dB < -100.0 && level > 1000.0 && std::abs (out) < 1.0;
                loops.add (juce::String (k.name).paddedRight (' ', 32) + "  everything but the tone " + juce::String (dB, 1) + " dB; the tone " + juce::String (out, 2) + " samples from its place");
            }
        }
        lines.addArray (loops);
        for (auto& l : lines) std::cout << "    " << l << std::endl;
        check (allOk, "Stretched audio keeps its time: every strike within 6 ms of where it belongs (12 at half speed; 50 with the oldest method), with every method, at five speeds, from the file's start and from its middle");
        check (seamless, "A loop that follows the tempo comes round without a seam (a steady tone, 120 bpm played at 133)");
        check (clean, "At tape speed a tone is a tone: everything else in it is 100 dB under it, and it is in its place to a sample; so is a file at another rate");
        check (follows, "A clip that follows the tempo is on every beat through a change from 120 to 132 bpm");
        check (stays, "And it stays there: 70 s at four fifths of the speed, every strike as close at the end as at the start");
    }
}
