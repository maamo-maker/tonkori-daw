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

    /** The strikes heard of a clip of this file: how far from where they belong (ms; late is positive). */
    inline Said measure (te::Edit& edit, te::AudioClipBase& clip, double length, double fileFrom, double speed, const juce::File& out,
                         std::function<double (double)> placed = nullptr)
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
        Said s;
        if (r == nullptr) return s;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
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
        if (juce::SystemStats::getEnvironmentVariable ("TONKORI_RAMP", {}).isNotEmpty())   // TEMPORARY
        {
            const auto f = dir.getChildFile ("ramp.wav");
            juce::AudioBuffer<float> b (1, (int) (20 * rate));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, (float) (i / rate / 20.0));
            writeWav (f, b, rate, 32);
            auto edit = aaftest::freshEdit (engine, dir.getChildFile ("ramp.tracktionedit"));
            edit->tempoSequence.getTempo (0)->setBpm (120.0);
            edit->tempoSequence.insertTempo (te::BeatPosition::fromBeats (8.0), 132.0, 1.0f);
            for (double t : { 3.99, 4.0, 4.001, 4.0053333, 4.010, 4.02, 4.1, 4.5, 5.0 })
                std::cout << "    t " << t << " beat " << edit->tempoSequence.toBeats (te::TimePosition::fromSeconds (t)).inBeats() << std::endl;
            edit->ensureNumberOfAudioTracks (1);
            auto w = te::getAudioTracks (*edit)[0]->insertWaveClip ("ramp", f, { { te::TimePosition(), te::TimePosition::fromSeconds (4.0) }, {} }, false);
            w->setUsesProxy (false);
            w->setTimeStretchMode (te::TimeStretcher::disabled);
            w->getLoopInfo().setNumBeats (w->getWaveInfo().getLengthInSeconds() * 2.0);
            w->setAutoTempo (true);
            w->setLength (te::TimeDuration::fromSeconds (12.0), true);
            measure (*edit, *w, 8.0, 0.0, 1.0, dir.getChildFile ("ramp out.wav"));
            return;
        }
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
        for (auto& l : lines) std::cout << "    " << l << std::endl;
        check (allOk, "Stretched audio keeps its time: every strike within 6 ms of where it belongs (12 at half speed; 50 with the oldest method), with every method, at five speeds, from the file's start and from its middle");
        check (follows, "A clip that follows the tempo is on every beat through a change from 120 to 132 bpm");
        check (stays, "And it stays there: 70 s at four fifths of the speed, every strike as close at the end as at the start");
    }
}
