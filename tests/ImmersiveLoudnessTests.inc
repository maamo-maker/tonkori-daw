// Tonkori Immersive, phase 8 (Build 55): immersive loudness. Group 77. docs/DESIGN-IMMERSIVE.md, section 4:
//   - a -23 LUFS stereo signal reads -23.0 within 0.1 LU on 2.0 (EBU Tech 3341, case 1);
//   - on 5.1 the weights equal BS.1770's;
//   - height channels take BS.1770's weight for their position: 1.41 between 60 and 120 degrees of azimuth below
//     30 degrees of elevation, else 1.0; LFE channels are left out (ITU-R BS.1770-5's table for advanced sound
//     systems).
// Also: the loudness core measures up to 24 channels (it measured 8 before), 22.2 included; the Loudness Check
// processor measures any layout, chosen or taken from its channel count; file analysis follows the channel count.

#include "../src/immersive/LoudnessWeights.h"
#include "../src/engine/Loudness.h"
#include "../src/fx/FxProcessors.h"

namespace immersiveloudnesstest
{
    namespace im = tonkori::immersive;
    namespace ld = tonkori::loudness;

    /** A 997 Hz sine at a peak level, on the given channels of an n-channel buffer. */
    inline juce::AudioBuffer<float> tone (int channels, std::initializer_list<int> on, double dbfs, double seconds, double rate = 48000.0)
    {
        juce::AudioBuffer<float> b (channels, (int) (seconds * rate));
        b.clear();
        const float a = (float) juce::Decibels::decibelsToGain (dbfs);
        for (int c : on)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (c, i, a * (float) std::sin (juce::MathConstants<double>::twoPi * 997.0 * i / rate));
        return b;
    }

    inline double measure (const juce::AudioBuffer<float>& b, const std::vector<double>& weights, double rate = 48000.0)
    {
        ld::LoudnessCore core;
        core.prepare (rate, b.getNumChannels());
        if (! weights.empty()) core.setWeights (weights);
        ld::LoudnessStats stats;
        core.process (b.getArrayOfReadPointers(), b.getNumChannels(), b.getNumSamples(), [&] (double ms, float tp) { stats.addSubBlock (ms, tp); });
        return stats.integrated();
    }

    inline juce::String list (const std::vector<double>& w)
    {
        juce::StringArray s;
        for (auto v : w) s.add (juce::String (v, 2));
        return s.joinIntoString (" ");
    }

    inline void weightTests()
    {
        const std::vector<double> five { 1, 1, 1, 0, 1.41, 1.41 };
        check (im::loudnessWeights (im::preset ("5.1")) == five, "Immersive loudness: 5.1's weights are BS.1770's: L R C 1.0, LFE left out, Ls Rs 1.41 (" + list (im::loudnessWeights (im::preset ("5.1"))) + ")");
        check (im::loudnessWeights (im::preset ("2.0")) == std::vector<double> { 1, 1 }, "Immersive loudness: 2.0's weights are 1.0 and 1.0");
        const std::vector<double> seven { 1, 1, 1, 0, 1.41, 1.41, 1, 1 };
        check (im::loudnessWeights (im::preset ("7.1")) == seven, "Immersive loudness: 7.1: the sides (90 degrees) 1.41, the rears (135 degrees) 1.0 (" + list (im::loudnessWeights (im::preset ("7.1"))) + ")");

        // the rule for any position
        auto w = [] (double az, double el) { im::Speaker s; s.azimuth = az; s.elevation = el; return im::loudnessWeight (s); };
        const bool rule = w (0, 0) == 1.0 && w (30, 0) == 1.0 && w (59.9, 0) == 1.0 && w (60, 0) == 1.41 && w (-90, 0) == 1.41 && w (120, 0) == 1.41
                          && w (-120, 0) == 1.41 && w (120.1, 0) == 1.0 && w (180, 0) == 1.0 && w (90, 29.9) == 1.41 && w (90, 30) == 1.0 && w (90, -30) == 1.0
                          && w (110, 30) == 1.0 && w (0, 90) == 1.0;
        check (rule, "Immersive loudness: the weight for a position: 1.41 from 60 to 120 degrees of azimuth (either side) when below 30 degrees of elevation, else 1.0");
        im::Speaker lfe; lfe.lfe = true; lfe.azimuth = 90;
        check (im::loudnessWeight (lfe) == 0.0, "Immersive loudness: an LFE channel is left out wherever it is");

        // every preset: one weight per channel, the heights 1.0
        bool all = true;
        juce::StringArray shown;
        for (auto& l : im::presets())
        {
            auto ws = im::loudnessWeights (l);
            all = all && (int) ws.size() == l.channels();
            for (size_t i = 0; i < ws.size(); ++i)
            {
                const auto& s = l.speakers[i];
                const double expect = s.lfe ? 0.0 : (std::abs (s.elevation) < 30.0 && std::abs (s.azimuth) >= 60.0 && std::abs (s.azimuth) <= 120.0 ? 1.41 : 1.0);
                all = all && ws[i] == expect;
                if (s.elevation >= 30.0) all = all && ws[i] == 1.0;
            }
            shown.add (l.id + ": " + list (ws));
        }
        check (all, "Immersive loudness: the eight presets' weights, channel by channel (" + shown.joinIntoString ("; ") + ")");

        // by channel count, as the core takes them when it isn't told
        check (im::loudnessWeightsForChannels (6) == five && im::loudnessWeightsForChannels (12) == im::loudnessWeights (im::preset ("7.1.4"))
               && im::loudnessWeightsForChannels (24) == im::loudnessWeights (im::preset ("22.2")) && im::loudnessWeightsForChannels (3) == std::vector<double> { 1, 1, 1 },
               "Immersive loudness: with no layout given, the channel count picks the preset (6 is 5.1, 12 is 7.1.4, 24 is 22.2); other counts weigh every channel 1.0");
    }

    inline void measureTests()
    {
        const double ebu = measure (tone (2, { 0, 1 }, -23.0, 20.0), {});
        check (std::abs (ebu + 23.0) < 0.1, "Immersive loudness: EBU Tech 3341 case 1 (997 Hz, -23 dBFS, both channels) reads " + juce::String (ebu, 2) + " LUFS on 2.0 (-23.0 +/- 0.1)");

        const auto w51 = im::loudnessWeights (im::preset ("5.1"));
        const double front = measure (tone (6, { 0 }, -23.0, 10.0), w51), surround = measure (tone (6, { 4 }, -23.0, 10.0), w51);
        const double lfeOnly = measure (tone (6, { 3 }, -10.0, 10.0), w51);
        check (std::abs ((surround - front) - 10.0 * std::log10 (1.41)) < 0.02 && ! std::isfinite (lfeOnly),
               "Immersive loudness: on 5.1 a surround reads " + juce::String (surround - front, 2) + " dB above the same tone in front (10 log 1.41 = 1.49); the LFE alone reads nothing");

        const auto& l714 = im::preset ("7.1.4");
        const auto w714 = im::loudnessWeights (l714);
        const double m030 = measure (tone (12, { l714.indexOf ("M+030") }, -30.0, 10.0), w714);
        const double m090 = measure (tone (12, { l714.indexOf ("M+090") }, -30.0, 10.0), w714);
        const double u045 = measure (tone (12, { l714.indexOf ("U+045") }, -30.0, 10.0), w714);
        const double u135 = measure (tone (12, { l714.indexOf ("U-135") }, -30.0, 10.0), w714);
        check (std::abs ((m090 - m030) - 1.49) < 0.02 && std::abs (u045 - m030) < 0.02 && std::abs (u135 - m030) < 0.02,
               "Immersive loudness: on 7.1.4 the side (M+090) reads 1.49 dB up; the heights (U+045, U-135) read as the front (weight 1.0)");

        // 24 channels: 22.2 with every channel playing; the last one counts (the core stopped at 8 before)
        const auto& l222 = im::preset ("22.2");
        const auto w222 = im::loudnessWeights (l222);
        juce::AudioBuffer<float> all (24, 48000 * 10);
        all.clear();
        double expectMs = 0;
        for (int c = 0; c < 24; ++c)
        {
            const float a = (float) juce::Decibels::decibelsToGain (-40.0 + c * 0.5);
            for (int i = 0; i < all.getNumSamples(); ++i)
                all.setSample (c, i, a * (float) std::sin (juce::MathConstants<double>::twoPi * (200.0 + 37.0 * c) * i / 48000.0));
        }
        // the reference: the same K-weighting, one channel at a time, weighted and summed here
        for (int c = 0; c < 24; ++c)
        {
            juce::AudioBuffer<float> one (1, all.getNumSamples());
            one.copyFrom (0, 0, all, c, 0, all.getNumSamples());
            const double lufs = measure (one, { 1.0 });
            expectMs += w222[(size_t) c] * std::pow (10.0, (lufs + 0.691) / 10.0);
        }
        const double expect = -0.691 + 10.0 * std::log10 (expectMs);
        const double got = measure (all, {});
        juce::AudioBuffer<float> last (24, 48000 * 5);
        last.clear();
        last.copyFrom (23, 0, all, 23, 0, last.getNumSamples());
        check (std::abs (got - expect) < 0.01 && std::isfinite (measure (last, {})),
               "Immersive loudness: 22.2, all 24 channels playing: " + juce::String (got, 2) + " LUFS, the channels' own weighted sum " + juce::String (expect, 2)
               + "; the 24th channel (B-045) alone is measured too");

        // file analysis follows the channel count (12 channels: 7.1.4)
        juce::AudioBuffer<float> side = tone (12, { l714.indexOf ("M-090") }, -30.0, 6.0);
        const auto r = ld::analyse (side, 48000.0);
        check (std::abs (r.integrated - m090) < 0.05, "Immersive loudness: a 12-channel file is analysed as 7.1.4 (" + juce::String (r.integrated, 2) + " LUFS)");
    }

    inline void processorTests()
    {
        namespace fx = tonkori::fx;
        {
            auto p = fx::create ("meter.loudness");
            auto* layout = p != nullptr ? dynamic_cast<juce::RangedAudioParameter*> (p->apvts.getParameter ("layout")) : nullptr;
            check (layout != nullptr && layout->getNumSteps() == 10, "Immersive loudness: Loudness Check has a Layout choice: Auto, the eight presets, and Unweighted");
            if (layout == nullptr) return;
        }

        // each measurement on a Loudness Check of its own
        auto run = [&] (int channels, int layoutIndex, const juce::AudioBuffer<float>& b)
        {
            auto p = fx::create ("meter.loudness");
            auto* layout = dynamic_cast<juce::RangedAudioParameter*> (p->apvts.getParameter ("layout"));
            auto* playing = dynamic_cast<juce::RangedAudioParameter*> (p->apvts.getParameter ("playing"));
            playing->setValueNotifyingHost (0.0f);
            layout->setValueNotifyingHost (layout->convertTo0to1 ((float) layoutIndex));
            p->setPlayConfigDetails (channels, channels, 48000.0, 512);
            p->prepareToPlay (48000.0, 512);
            juce::MidiBuffer midi;
            for (int pos = 0; pos + 512 <= b.getNumSamples(); pos += 512)
            {
                juce::AudioBuffer<float> blk (channels, 512);
                for (int c = 0; c < channels; ++c) blk.copyFrom (c, 0, b, c, pos, 512);
                p->processBlock (blk, midi);
                if ((pos / 512) % 16 == 0) fx::loudnessPumpForTest (*p);
            }
            fx::loudnessPumpForTest (*p);
            const auto rep = fx::loudnessReportForTest (*p);
            return rep.fromFirstOccurrenceOf ("Integrated loudness: ", false, false).upToFirstOccurrenceOf (" LUFS", false, false).getDoubleValue();
        };
        const auto& l714 = im::preset ("7.1.4");
        const auto side = tone (12, { l714.indexOf ("M+090") }, -30.0, 6.0);
        const auto front = tone (12, { l714.indexOf ("M+030") }, -30.0, 6.0);
        const double autoSide = run (12, 0, side), autoFront = run (12, 0, front);
        const double chosen = run (12, 5, side);                           // 7.1.4 chosen outright
        const double flat = run (12, 9, side);                             // Unweighted
        check (std::abs ((autoSide - autoFront) - 1.5) < 0.11 && std::abs (chosen - autoSide) < 0.11 && std::abs (flat - autoFront) < 0.11,
               "Immersive loudness: Loudness Check on 12 channels weighs them as 7.1.4 (the side " + juce::String (autoSide - autoFront, 1)
               + " LU up), as when 7.1.4 is chosen; Unweighted weighs it 1.0");
        const auto everything = tone (24, { 0, 1, 2, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23 }, -40.0, 6.0);
        const double big = run (24, 0, everything);
        check (std::isfinite (big) && big > -40.0, "Immersive loudness: Loudness Check measures 24 channels (22.2: " + juce::String (big, 1) + " LUFS)");
    }

    inline void tests()
    {
        weightTests();
        measureTests();
        processorTests();
    }
}
