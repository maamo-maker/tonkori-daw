// Included by EngineSelfTest.cpp. Build 46: the mastering Assistant (Local mode).
//   What it proposes from figures (level, peaks, tone, the notes), and then the proposal carried out on a real
//   mix with the processors it names: the loudness lands on the target after its trim, the true peak stays
//   under the ceiling, and the octaves it meant to move have moved.

#include "engine/MasterAssistant.h"

namespace masterassist
{
    using namespace fxt;
    using newfx::make; using newfx::f1; using newfx::f2;
    namespace ms = tonkori::master;
    namespace mx = tonkori::mix;

    /** Figures of a mix that sits exactly on the reference line. */
    inline mx::Figures onTheLine (double lufs, double truePeak)
    {
        mx::Figures f;
        f.complete = true; f.seconds = 60.0; f.sampleRate = 48000.0;
        f.loud.integrated = lufs; f.loud.shortTermMax = lufs + 4.0; f.loud.momentaryMax = lufs + 6.0; f.loud.lra = 6.0; f.loud.truePeakDb = truePeak;
        f.samplePeakDb = truePeak - 0.3; f.rmsDb = lufs - 2.0; f.crestDb = f.samplePeakDb - f.rmsDb; f.correlation = 0.6;
        for (size_t i = 0; i < 10; ++i) f.octaveDb[i] = -30.0 + ms::referenceDb()[i];
        return f;
    }

    /** A steady "mix": noise shaped like music's long-term spectrum, moving in level like music, with what is asked added per octave. */
    inline juce::AudioBuffer<float> mixLike (double rate, double seconds, const std::array<double, 10>& extraDb, float level)
    {
        juce::AudioBuffer<float> b (2, (int) (rate * seconds));
        juce::Random r (2024);
        for (int c = 0; c < 2; ++c)
        {
            // pink noise (Paul Kellet's filter), then a first-order low-pass for the 2 dB per octave of the reference in octave bands
            double b0 = 0, b1 = 0, b2 = 0, lp = 0;
            std::vector<fd::Biquad> eq;
            for (size_t i = 0; i < 10; ++i)
                if (extraDb[i] != 0.0) { fd::Biquad q; q.c = fd::design (fd::Shape::bell, mx::octaveCentres()[i], 1.414, extraDb[i], rate); eq.push_back (q); }
            fd::Biquad low; low.c = fd::design (fd::Shape::highPass, 45.0, 0.7071, 0.0, rate);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double w = r.nextDouble() * 2.0 - 1.0;
                b0 = 0.99765 * b0 + w * 0.0990460; b1 = 0.96300 * b1 + w * 0.2965164; b2 = 0.57000 * b2 + w * 1.0526913;
                double x = b0 + b1 + b2 + w * 0.1848;
                lp += 0.12 * (x - lp);                                   // tilts the top down
                x = 0.6 * x + 0.9 * lp;
                x = low.process (x);
                for (auto& q : eq) x = q.process (x);
                // level that moves: phrases of two seconds, a few dB up and down, with accents
                const double t = i / rate;
                const double env = 0.55 + 0.3 * std::sin (2.0 * fd::pi * t / 2.0) + (std::fmod (t, 0.5) < 0.03 ? 0.6 : 0.0);
                b.setSample (c, i, (float) (level * env * x));
            }
        }
        return b;
    }

    inline mx::Figures measure (te::Engine& engine, const juce::File& file, const juce::AudioBuffer<float>& audio, double rate)
    {
        writeWav (file, audio, rate, 32);
        return mx::analyse (file, engine.getAudioFileFormatManager().readFormatManager);
    }

    /** The proposal carried out: each processor it names, with the settings it gives, in its order. */
    inline juce::AudioBuffer<float> carryOut (const ms::Proposal& p, const juce::AudioBuffer<float>& in, double rate)
    {
        auto audio = in;
        for (auto& step : p.steps)
        {
            auto proc = make (step.processor.toRawUTF8());
            if (proc == nullptr) continue;
            for (auto& [id, value] : step.set) setP (*proc, id, value);
            audio = run (*proc, audio, rate);
        }
        return audio;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto& streaming = ms::targets()[0];
        const auto& loud = ms::targets()[1];
        const auto& broadcast = ms::targets()[2];
        const auto& toneOnly = ms::targets()[3];

        // ===== level and peaks, from figures
        {
            auto p = ms::propose (onTheLine (-20.0, -6.0), streaming);
            auto* l = p.find ("dyn.limiter");
            check (p.steps.size() == 1 && l != nullptr && std::abs (l->value ("gain") - 6.0f) < 0.05f && std::abs (l->value ("ceiling") + 1.0f) < 1.0e-6f && l->value ("tp") > 0.5f
                       && std::abs (p.peakReductionDb - 1.0) < 1.0e-6,
                   "Master: a balanced mix at -20 LUFS with peaks at -6 dBTP, for streaming: a limiter alone, gain +6.0 dB, ceiling -1 dBTP, 1.0 dB off the peaks (\"" + (l != nullptr ? l->line : juce::String()) + "\")");
        }
        {
            auto p = ms::propose (onTheLine (-18.0, -3.0), loud);      // +9 dB wanted: the peaks must come down 7 dB
            auto* c = p.find ("dyn.compressor"); auto* l = p.find ("dyn.limiter");
            const bool order = p.steps.size() == 2 && p.steps[0].processor == "dyn.compressor" && p.steps[1].processor == "dyn.limiter";
            // share 3.5 dB at 2:1 on passages at the short-term maximum (-14 LUFS, read as -16.3 dB RMS): from 7 dB under them
            check (order && c != nullptr && l != nullptr && std::abs (c->value ("thr") - (-16.3f - 7.0f)) < 0.06f && std::abs (c->value ("ratio") - 2.0f) < 1.0e-6f
                       && c->value ("autoMakeup") < 0.5f && std::abs (l->value ("gain") - 9.0f) < 0.05f && std::abs (p.peakReductionDb - 7.0) < 1.0e-6,
                   "Master: 7 dB to take off the peaks: a 2:1 compressor first for 3.5 of them, then the limiter (\"" + (c != nullptr ? c->line : juce::String()) + "\")");
        }
        {
            auto p = ms::propose (onTheLine (-8.0, -0.2), streaming);  // louder than the target
            auto* l = p.find ("dyn.limiter");
            check (p.steps.size() == 1 && l != nullptr && std::abs (l->value ("in") + 6.0f) < 0.05f && l->value ("gain") == 0.0f && l->value ("inOn") > 0.5f && p.peakReductionDb == 0.0,
                   "Master: a mix 6 dB over the target comes down by the limiter's input, and nothing is limited (\"" + (l != nullptr ? l->line : juce::String()) + "\")");
        }
        {
            auto p = ms::propose (onTheLine (-20.0, -2.0), broadcast);
            auto* l = p.find ("dyn.limiter");
            check (p.steps.size() == 1 && l != nullptr && std::abs (l->value ("in") + 3.0f) < 0.05f && l->line.contains ("stands guard"),
                   "Master: for broadcast (-23 LUFS) a mix at -20 comes down 3 dB; the limiter only stands guard");
        }
        {
            auto quiet = ms::propose (onTheLine (-20.0, -3.0), toneOnly);
            auto over = ms::propose (onTheLine (-20.0, 0.5), toneOnly);
            auto* l = over.find ("dyn.limiter");
            check (quiet.steps.empty() && over.steps.size() == 1 && l != nullptr && l->value ("gain") == 0.0f && l->value ("in") == 0.0f && std::abs (over.peakReductionDb - 1.5) < 1.0e-6,
                   "Master: tone and peaks only: a balanced mix under the ceiling needs nothing; peaks at +0.5 dBTP get the limiter with no gain");
        }
        {
            mx::Figures none;
            auto silent = onTheLine (-80.0, -70.0);
            auto p1 = ms::propose (none, streaming), p2 = ms::propose (silent, streaming);
            auto hard = ms::propose (onTheLine (-24.0, -1.0), loud);   // +15 dB: 15 dB off the peaks
            auto f = onTheLine (-16.0, -3.0); f.correlation = -0.2;
            auto mono = ms::propose (f, streaming);
            check (p1.steps.empty() && p2.steps.empty() && p1.measured.contains ("not enough") && hard.notes.joinIntoString (" ").contains ("more than a master should do")
                       && mono.notes.joinIntoString (" ").contains ("cancel in mono"),
                   "Master: nothing proposed without sound to measure; 15 dB of limiting and a mix that cancels in mono are said plainly");
        }

        // ===== tone, from figures
        {
            auto f = onTheLine (-14.0, -2.0);
            f.octaveDb[3] += 8.0;                                      // 250 Hz
            f.octaveDb[8] -= 10.0;                                     // 8 kHz
            f.octaveDb[6] += 2.0;                                      // 2 kHz, within the tolerance
            const auto d = ms::deviations (f);
            const auto m = ms::toneMoves (d);
            // the two lines are laid over each other across 125 Hz to 4 kHz, so the 8 and 2 dB there lift the line by 10/6
            const double lift = 10.0 / 6.0;
            const bool devs = std::abs (d[3] - (8.0 - lift)) < 1.0e-9 && std::abs (d[8] - (-10.0 - lift)) < 1.0e-9 && std::abs (d[6] - (2.0 - lift)) < 1.0e-9;
            const double want250 = -0.5 * (8.0 - lift - 3.0), want8k = juce::jmin (3.0, 0.5 * (10.0 + lift - 6.0));
            bool othersZero = true;
            for (size_t i = 0; i < 10; ++i) if (i != 3 && i != 8 && m[i] != 0.0) othersZero = false;
            check (devs && std::abs (m[3] - want250) < 1.0e-9 && std::abs (m[8] - want8k) < 1.0e-9 && othersZero,
                   "Master: an octave more than 3 dB off the line (6 dB at the ends) moves back half of the excess, at most 3 dB; the others are left (250 Hz "
                       + f2 (m[3]) + " dB, 8 kHz " + f2 (m[8]) + " dB)");

            // the ten bells that do it, with their neighbours in view
            const auto g = ms::bellGains (m, 48000.0);
            double worst = 0.0;
            for (size_t i = 0; i < 10; ++i)
            {
                // what the ten bells together do to this octave, averaged across it (five points from edge to edge)
                double db = 0.0;
                for (double k : { 0.75, 0.87, 1.0, 1.15, 1.33 })
                    for (size_t b = 0; b < 10; ++b)
                        db += 0.2 * fd::gainToDb (fd::design (fd::Shape::bell, mx::octaveCentres()[b], 1.414, g[b], 48000.0).magnitude (juce::jmin (21000.0, mx::octaveCentres()[i] * k), 48000.0));
                worst = juce::jmax (worst, std::abs (db - m[i]));
            }
            auto p = ms::propose (f, toneOnly);
            auto* eq = p.find ("eq.graphic");
            check (worst < 0.5 && eq != nullptr && std::abs (eq->value ("g4.gain") - (float) g[3]) < 1.0e-6f && eq->line.contains ("250 Hz") && eq->line.contains ("8 kHz") && ! eq->line.contains ("2 kHz"),
                   "Master: the Graphic EQ's ten bells are set so each octave moves by what was asked, their overlap counted (worst " + f2 (worst) + " dB off, averaged across an octave)");
        }

        // ===== a test tone, or one instrument: no balance to judge
        {
            auto f = onTheLine (-20.0, -6.0);
            for (size_t i = 0; i < 10; ++i) f.octaveDb[i] = i == 5 ? -20.0 : (i == 6 ? -45.0 : -110.0);      // all of it around 1 kHz
            auto p = ms::propose (f, streaming);
            auto g = onTheLine (-20.0, -6.0);
            g.octaveDb[0] = -120.0; g.octaveDb[9] = -120.0; g.octaveDb[3] += 8.0;                              // a full mix with nothing at the very ends
            auto q = ms::propose (g, toneOnly);
            check (p.find ("eq.graphic") == nullptr && p.find ("dyn.limiter") != nullptr && p.notes.joinIntoString (" ").contains ("too few to judge the tone")
                       && q.find ("eq.graphic") != nullptr && q.toneDb[0] == 0.0 && q.toneDb[9] == 0.0 && q.toneDb[3] < 0.0,
                   "Master: a mix with sound in only 2 of the ten octaves gets level and peaks but no tone, and says why; an octave with nothing in it is never lifted");
        }

        // ===== trimming to the target
        {
            auto p = ms::propose (onTheLine (-20.0, -6.0), streaming);
            const bool moved = ms::trim (p, -15.2);                    // measured with the chain in place: 1.2 LU short
            const float after = p.find ("dyn.limiter")->value ("gain");
            const bool rests = ! ms::trim (p, -14.2);
            auto down = ms::propose (onTheLine (-13.0, -3.0), streaming);
            ms::trim (down, -15.0);                                    // came out 1 LU low: the input comes back up
            check (moved && std::abs (after - 7.2f) < 0.05f && rests && std::abs (down.find ("dyn.limiter")->value ("in") - 0.0f) < 0.05f && std::abs (down.find ("dyn.limiter")->value ("gain") - 0.0f) < 0.05f,
                   "Master: measured again 1.2 LU short, the limiter's gain goes up 1.2 dB; within 0.3 LU it is left alone");
        }

        // ===== carried out on a mix: quiet, boomy at 250 Hz, dull at 8 kHz
        {
            const double rate = 48000.0;
            std::array<double, 10> fault {};
            fault[3] = 10.0; fault[8] = -14.0;
            const auto mixAudio = mixLike (rate, 24.0, fault, 0.03f);
            const auto file = dir.getChildFile ("master-mix.wav");
            const auto before = measure (engine, file, mixAudio, rate);
            auto p = ms::propose (before, streaming);
            const auto devBefore = ms::deviations (before);

            auto out = carryOut (p, mixAudio, rate);
            auto after = measure (engine, file, out, rate);
            int trims = 0;
            while (trims < 3 && ms::trim (p, after.loud.integrated))
            {
                ++trims;
                out = carryOut (p, mixAudio, rate);
                after = measure (engine, file, out, rate);
            }
            const auto devAfter = ms::deviations (after);
            juce::StringArray chain;
            for (auto& s : p.steps) chain.add (s.processor);
            check (before.complete && p.find ("eq.graphic") != nullptr && p.find ("dyn.limiter") != nullptr && before.loud.integrated < -20.0,
                   "Master, on a mix: quiet (" + f1 (before.loud.integrated) + " LUFS), 250 Hz " + f1 (devBefore[3]) + " dB and 8 kHz " + f1 (devBefore[8])
                       + " dB off the line: it proposes " + chain.joinIntoString (", then "));
            check (std::abs (after.loud.integrated - streaming.lufs) <= 0.5 && after.loud.truePeakDb <= streaming.ceilingDbtp + 0.2,
                   "Master, on a mix: carried out and trimmed " + juce::String (trims) + " time(s), it measures " + f1 (after.loud.integrated) + " LUFS (target -14) with true peaks at "
                       + f1 (after.loud.truePeakDb) + " dBTP (ceiling -1)");
            // every octave it meant to move has moved that way, by about what was asked, and stands nearer the line; the two faults are among them
            bool right = p.toneDb[3] < 0.0 && p.toneDb[8] > 0.0;
            juce::StringArray told;
            for (size_t i = 0; i < 10; ++i)
            {
                const double asked = p.toneDb[i], moved = devAfter[i] - devBefore[i];
                if (asked == 0.0) { if (std::abs (moved) > 1.2) { right = false; told.add (ms::hzName (i) + " moved " + f1 (moved) + " unasked"); } continue; }
                told.add (ms::hzName (i) + " " + f1 (moved) + " (asked " + f1 (asked) + ")");
                if (moved * asked <= 0.0 || std::abs (moved) < 0.4 * std::abs (asked) || std::abs (moved) > std::abs (asked) + 1.0 || std::abs (devAfter[i]) >= std::abs (devBefore[i])) right = false;
            }
            check (right, "Master, on a mix: each octave it meant to move went towards the line by about what was asked, and no other moved: " + told.joinIntoString ("; "));
            file.deleteFile();
        }
    }
}
