// Included by EngineSelfTest.cpp. Group 162: Cantoria (Miniatures stage 2): up to six singers who share out the chord
// you hold. The family's rules are group 150's. Here, its own figures, measured (docs/prompts/BUILD64-MINIATURES.md):
// - each vowel's first two formants within 5 % of the table, for the bass and the soprano (whispered, so the tract's
//   peaks stand out of a smooth spectrum; with Exact on, as a serial moves them up to 3 % on purpose);
// - every singer stays in range, through 240 random chords for one to six singers;
// - from one chord to the next, the total movement is the least possible (against every octave of every note);
// - every preset's singer count.

#include "fx/CantoriaDsp.h"

namespace cantoriatest
{
    namespace fx = tonkori::fx;
    namespace ca = tonkori::fx::cantoria;
    using M = juce::MidiMessage;
    constexpr double rate = 48000.0;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("inst.cantoria"); }
    inline void set (fx::Processor& p, const juce::String& id, float plain) { quintiletest::set (p, id, plain); }

    /** The least total movement from `now` to the chord, every octave of every pitch class in range for every singer,
        every pitch class sung when there are singers enough (exhaustive). */
    inline long leastMovement (const int* voices, const int* now, int n, const std::vector<int>& pcs)
    {
        const int count = (int) pcs.size(), need = std::min (n, count);
        std::vector<std::vector<int>> opts ((size_t) n);
        for (int s = 0; s < n; ++s)
        {
            const auto r = ca::range (voices[s]);
            for (int k = r[0]; k <= r[1]; ++k) for (int pc : pcs) if (k % 12 == pc) opts[(size_t) s].push_back (k);
        }
        std::vector<size_t> idx ((size_t) n, 0);
        long best = -1;
        while (true)
        {
            long cost = 0;
            unsigned covered = 0;
            for (int s = 0; s < n; ++s)
            {
                const int k = opts[(size_t) s][idx[(size_t) s]];
                cost += std::abs (k - now[s]);
                for (int c = 0; c < count; ++c) if (k % 12 == pcs[(size_t) c]) covered |= 1u << c;
            }
            int distinct = 0;
            for (int c = 0; c < count; ++c) distinct += (int) ((covered >> c) & 1u);
            if (distinct >= need && (best < 0 || cost < best)) best = cost;
            int s = 0;
            while (s < n && ++idx[(size_t) s] == opts[(size_t) s].size()) { idx[(size_t) s] = 0; ++s; }
            if (s == n) break;
        }
        return best;
    }

    inline void tests (te::Engine&, const juce::File&)
    {
        auto p0 = make();
        check (p0 != nullptr && p0->info.kind == fx::Info::Kind::instrument && p0->acceptsMidi() && p0->supportsDoublePrecisionProcessing(),
               "Cantoria: built in, an instrument, takes MIDI, renders in double precision");
        if (p0 == nullptr) return;

        // ===== each vowel's first two formants within 5 % of the table, for the bass and the soprano
        {
            juce::StringArray off;
            double worst = 0.0;
            juce::dsp::FFT fft (13);
            const int N = 1 << 13;
            for (int voice : { (int) ca::bass, (int) ca::soprano })
                for (int vowel = 0; vowel < ca::vowels; ++vowel)
                {
                    auto p = make();
                    set (*p, "singers", 2.0f); set (*p, "vowel", (float) vowel); set (*p, "air", 100.0f); set (*p, "exact", 1.0f);
                    fx::cantoriaSoloForTest (*p, voice);
                    const auto x = instrumentpathtest::play (*p, (int) (9.0 * rate), { { 0, M::noteOn (1, 48, (juce::uint8) 100) } });
                    // a Welch spectrum from 0.5 s on, Hann windows half overlapped, smoothed over five bins
                    std::vector<double> psd ((size_t) N / 2, 0.0);
                    std::vector<float> buf ((size_t) N * 2);
                    for (int start = (int) (0.5 * rate); start + N <= (int) x.size(); start += N / 2)
                    {
                        for (int i = 0; i < N; ++i) buf[(size_t) i] = (float) (x[(size_t) (start + i)] * (0.5 - 0.5 * std::cos (2.0 * juce::MathConstants<double>::pi * i / (N - 1))));
                        std::fill (buf.begin() + N, buf.end(), 0.0f);
                        fft.performFrequencyOnlyForwardTransform (buf.data());
                        for (int b = 0; b < N / 2; ++b) psd[(size_t) b] += (double) buf[(size_t) b] * buf[(size_t) b];
                    }
                    std::vector<double> smooth (psd.size(), 0.0);
                    for (int b = 2; b + 2 < N / 2; ++b) smooth[(size_t) b] = (psd[(size_t) b - 2] + psd[(size_t) b - 1] + psd[(size_t) b] + psd[(size_t) b + 1] + psd[(size_t) b + 2]) / 5.0;
                    const auto& table = ca::table (voice, vowel);
                    for (int k = 0; k < 2; ++k)
                    {
                        const double want = table[(size_t) k].hz;
                        int best = -1;
                        for (int b = (int) (want * 0.75 / rate * N); b <= (int) (want * 1.25 / rate * N); ++b)
                            if (smooth[(size_t) b] > smooth[(size_t) b - 1] && smooth[(size_t) b] >= smooth[(size_t) b + 1]
                                && (best < 0 || std::abs (b * rate / N - want) < std::abs (best * rate / N - want))) best = b;
                        double got = 0.0;
                        if (best > 0)
                        {
                            const double a = std::log (smooth[(size_t) best - 1]), m = std::log (smooth[(size_t) best]), c = std::log (smooth[(size_t) best + 1]);
                            got = (best + 0.5 * (a - c) / (a - 2.0 * m + c)) * rate / N;
                        }
                        const double err = got > 0.0 ? std::abs (got / want - 1.0) * 100.0 : 100.0;
                        worst = std::max (worst, err);
                        if (err > 5.0) off.add (juce::String (ca::voiceName (voice)) + " '" + ca::vowelName (vowel) + "' F" + juce::String (k + 1) + " " + juce::String (got, 0)
                                                + " Hz for " + juce::String (want, 0));
                    }
                }
            check (off.isEmpty(), "Cantoria: each vowel's first two formants within 5 % of the table, for the bass and the soprano (whispered; worst " + juce::String (worst, 2) + " %"
                                      + (off.isEmpty() ? juce::String() : "; off: " + off.joinIntoString (", ")) + ")");
        }

        // ===== every singer stays in range, and the total movement from chord to chord is the least possible
        {
            juce::Random rnd (162);
            int changes = 0, outOfRange = 0, notLeast = 0;
            juce::String firstBad;
            for (int singers = 1; singers <= ca::singers; ++singers)
            {
                auto p = make();
                set (*p, "singers", (float) singers); set (*p, "glide", 0.0f); set (*p, "exact", 1.0f);
                p->setPlayConfigDetails (2, 2, rate, 256);
                p->prepareToPlay (rate, 256);
                juce::AudioBuffer<double> buf (2, 256);
                juce::MidiBuffer midi;
                std::vector<int> heldNow;
                int voices[ca::singers], last[ca::singers];
                for (int s = 0; s < singers; ++s) { voices[s] = ca::voiceOf (singers, s); const auto r = ca::range (voices[s]); last[s] = (r[0] + r[1]) / 2; }
                for (int step = 0; step < 40; ++step)
                {
                    midi.clear();
                    for (int nn : heldNow) midi.addEvent (M::noteOff (1, nn), 0);
                    heldNow.clear();
                    const int count = 1 + rnd.nextInt (5);
                    std::vector<int> pcs;
                    while ((int) heldNow.size() < count)
                    {
                        const int nn = 24 + rnd.nextInt (72);
                        if (std::find (heldNow.begin(), heldNow.end(), nn) != heldNow.end()) continue;
                        heldNow.push_back (nn);
                        midi.addEvent (M::noteOn (1, nn, (juce::uint8) 90), 0);
                    }
                    std::vector<int> sorted = heldNow;
                    std::sort (sorted.begin(), sorted.end());
                    for (int nn : sorted) if (std::find (pcs.begin(), pcs.end(), nn % 12) == pcs.end()) pcs.push_back (nn % 12);
                    buf.clear();
                    p->processBlock (buf, midi);
                    const auto sung = fx::cantoriaSingingForTest (*p);
                    long moved = 0;
                    int now[ca::singers];
                    for (int s = 0; s < singers; ++s)
                    {
                        const int note = sung[(size_t) voices[s]];
                        const auto r = ca::range (voices[s]);
                        if (note < r[0] || note > r[1]) { ++outOfRange; if (firstBad.isEmpty()) firstBad = juce::String (ca::voiceName (voices[s])) + " on " + juce::String (note); }
                        moved += std::abs (note - last[s]);
                        now[s] = note;
                    }
                    const long least = leastMovement (voices, last, singers, pcs);
                    if (moved != least) ++notLeast;
                    std::copy (now, now + singers, last);
                    ++changes;
                }
            }
            check (outOfRange == 0, "Cantoria: every singer stays in range, through " + juce::String (changes) + " random chords for one to six singers"
                                        + (firstBad.isEmpty() ? juce::String() : " (out: " + firstBad + ")"));
            check (notLeast == 0, "Cantoria: from one chord to the next, the total movement is the least possible, against every octave of every note (" + juce::String (changes)
                                      + " changes, " + juce::String (notLeast) + " not)");
        }

        // ===== the presets: each one's singer count, with a C major triad held
        {
            const auto presets = p0->factoryPresets();
            juce::StringArray bad;
            for (auto& pr : presets)
            {
                const int claimed = pr.description.getIntValue();
                auto p = make();
                p->applyPreset (pr);
                instrumentpathtest::play (*p, 4800, { { 0, M::noteOn (1, 60, (juce::uint8) 90) }, { 0, M::noteOn (1, 64, (juce::uint8) 90) }, { 0, M::noteOn (1, 67, (juce::uint8) 90) } });
                int singing = 0;
                for (int n : fx::cantoriaSingingForTest (*p)) singing += n >= 0 ? 1 : 0;
                if (singing != claimed) bad.add (pr.name + ": " + juce::String (singing) + " for " + juce::String (claimed));
            }
            check (presets.size() >= 12 && bad.isEmpty(), "Cantoria: " + juce::String (presets.size()) + " presets, each with as many singers as it says"
                                                              + (bad.isEmpty() ? juce::String() : " (" + bad.joinIntoString ("; ") + ")"));
        }

        // ===== with Exact on, Ensemble still spreads the singers (one fixed spread, the same in every instance).
        // Regression: under Exact the spread was zero, so the Ensemble control did nothing
        {
            auto sing = [&] (float ensemble)
            {
                auto p = make();
                set (*p, "singers", 4.0f); set (*p, "exact", 1.0f); set (*p, "ensemble", ensemble);
                return instrumentpathtest::play (*p, (int) (1.0 * rate), { { 0, M::noteOn (1, 60, (juce::uint8) 90) }, { 0, M::noteOn (1, 64, (juce::uint8) 90) }, { 0, M::noteOn (1, 67, (juce::uint8) 90) } });
            };
            const auto none = sing (0.0f), full = sing (100.0f);
            double diff = 0.0, level = 0.0;
            for (size_t i = 0; i < none.size(); ++i) { diff = std::max (diff, std::abs (full[i] - none[i])); level = std::max (level, std::abs (none[i])); }
            check (level > 0.0 && diff > 0.05 * level, "Cantoria: with Exact on, Ensemble still spreads the singers (at 100 % against 0 %, the output differs by "
                                                           + juce::String (level > 0.0 ? 100.0 * diff / level : 0.0, 1) + " % of its peak)");
        }
    }
}
