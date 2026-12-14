// Included by EngineSelfTest.cpp. Group 118, lane D (Build 57): the rooms family's factory presets (resources/presets:
// fx.reverb, fx.space, fx.halo, immersive.binaural; docs/presets/RESEARCH-time-space.md). Every number a description
// states is measured on the processor with that preset loaded, within 10 %: "Decay X s" (mid-frequency T30 of the wet
// sound, ISO 3382), "pre-delay Y ms" (its onset), "Cut off Z ms" (where a gated response ends), "Swells for X s" (a
// reversed response's peak), "Rings for X s" (Parhelion's strings), "Room decay X s" (the Binaural room alone); the
// Binaural LFE level and a frozen tail too. Nothing reaches 0 dBFS on the reference loops (each at -1 dBFS); each
// processor has its count. The Binaural processor's new Room and LFE controls change nothing at their defaults.

#include "fx/SpaceDsp.h"
#include <regex>

namespace presetspacetest
{
    namespace fx = tonkori::fx;
    using TimeSpacePreset = fx::Preset;
    using Stereo = std::vector<std::vector<double>>;
    constexpr double rate = 48000.0;
    inline bool measuring = false;          // measureAll(): every quantity taken, targets or not

    inline float valueOf (const TimeSpacePreset& p, const char* id, float def)
    {
        auto it = p.values.find (id);
        return it != p.values.end() ? it->second : def;
    }

    /** The numbers a description states, by what they are (empty: not stated). */
    struct Stated { double rt60 = 0, onsetMs = -1, endMs = 0, swellMs = 0, sustain = 0, roomRt60 = 0; };
    inline Stated stated (const juce::String& description)
    {
        Stated s;
        const std::string d = description.toStdString();
        auto grab = [&] (const char* pattern) -> double
        {
            std::smatch m;
            return std::regex_search (d, m, std::regex (pattern)) ? std::stod (m[1].str()) : -1.0;
        };
        if (const double v = grab ("(?:^|[^m] )Decay ([0-9.]+) s"); v > 0) s.rt60 = v;
        if (const double v = grab ("pre-delay ([0-9.]+) ms"); v >= 0) s.onsetMs = v;
        if (const double v = grab ("Cut off ([0-9.]+) ms"); v > 0) s.endMs = v;
        if (const double v = grab ("Swells for ([0-9.]+) s"); v > 0) s.swellMs = v * 1000.0;
        if (const double v = grab ("Rings for ([0-9.]+) s"); v > 0) s.sustain = v;
        if (const double v = grab ("Room decay ([0-9.]+) s"); v > 0) s.roomRt60 = v;
        return s;
    }

    struct Entry { juce::String processor; TimeSpacePreset preset; };
    inline const char* const familyIds[] { "fx.reverb", "fx.space", "fx.halo", "immersive.binaural" };

    /** The family's factory presets, as the processors serve them (from resources/presets). */
    inline std::vector<Entry> family()
    {
        std::vector<Entry> all;
        for (auto* id : familyIds)
            if (auto p = fx::create (id))
                for (auto& pr : p->factoryPresets()) all.push_back ({ id, pr });
        return all;
    }

    /** A transport at a tempo, playing; the time follows the blocks run. */
    struct Head : juce::AudioPlayHead
    {
        double bpm = 120.0, t = 0.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p;
            p.setBpm (bpm);
            p.setTimeInSeconds (t);
            p.setTimeInSamples ((juce::int64) std::llround (t * rate));
            p.setIsPlaying (true);
            p.setTimeSignature (juce::AudioPlayHead::TimeSignature { 4, 4 });
            return p;
        }
    };

    inline void setParam (fx::Processor& p, const juce::String& id, float plain)
    {
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id))) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    /** A processor with the preset loaded before it is prepared, as a session opens (no gain ramp at the start). */
    inline std::unique_ptr<fx::Processor> make (const Entry& e, Head* head, int channels = 2)
    {
        auto p = fx::create (e.processor);
        if (p == nullptr) return nullptr;
        p->applyFactoryPreset (e.preset);
        p->setPlayConfigDetails (channels, channels, rate, 512);
        if (p->supportsDoublePrecisionProcessing()) p->setProcessingPrecision (juce::AudioProcessor::doublePrecision);
        p->setPlayHead (head);
        p->prepareToPlay (rate, 512);
        return p;
    }

    /** Measurements are of the processing itself: a preset's output trim (gain staging for the loops) set back to 0 dB. */
    inline void untrimmed (fx::Processor& p) { setParam (p, "out", 0.0f); }

    /** Runs a stereo signal through, in blocks, the head's time following. */
    inline Stereo run (fx::Processor& p, const Stereo& in, Head* head, int block = 512)
    {
        auto out = in;
        juce::MidiBuffer midi;
        const int n = (int) in[0].size();
        for (int i = 0; i < n; i += block)
        {
            const int m = juce::jmin (block, n - i);
            if (head != nullptr) head->t = i / rate;
            if (p.isUsingDoublePrecision())
            {
                double* ptr[2] { out[0].data() + i, out[1].data() + i };
                juce::AudioBuffer<double> b (ptr, 2, m);
                p.processBlock (b, midi);
            }
            else
            {
                juce::AudioBuffer<float> b (2, m);
                for (int c = 0; c < 2; ++c) for (int k = 0; k < m; ++k) b.setSample (c, k, (float) out[(size_t) c][(size_t) (i + k)]);
                p.processBlock (b, midi);
                for (int c = 0; c < 2; ++c) for (int k = 0; k < m; ++k) out[(size_t) c][(size_t) (i + k)] = b.getSample (c, k);
            }
        }
        return out;
    }

    inline Stereo silence (double seconds) { return Stereo (2, std::vector<double> ((size_t) (seconds * rate), 0.0)); }
    inline Stereo impulse (double seconds, double l = 1.0, double r = 1.0) { auto s = silence (seconds); s[0][0] = l; s[1][0] = r; return s; }

    /** Space builds its response on a thread: let it. */
    inline bool settleSpace (fx::Processor& p)
    {
        for (int attempt = 0; attempt < 600; ++attempt)
        {
            juce::Thread::sleep (10);
            run (p, silence (512 / rate), nullptr);
            if (fx::spaceWaitForTest (p, 1)) { run (p, silence (512 / rate), nullptr); p.reset(); return true; }
        }
        return false;
    }

    //==============================================================================
    // analysis
    inline std::vector<double> octave (const std::vector<double>& h, double f)
    {
        std::vector<double> y = h;
        for (int pass = 0; pass < 2; ++pass)
        {
            fx::space::Biquad a, b;
            a.set (fx::space::Biquad::Kind::bandPass, f, std::sqrt (2.0), 0, rate);
            b.set (fx::space::Biquad::Kind::bandPass, f, std::sqrt (2.0), 0, rate);
            for (auto& v : y) v = b.process (a.process (v));
            std::reverse (y.begin(), y.end());
        }
        return y;
    }

    /** ISO 3382: the Schroeder curve, a line fitted from -5 to -35 dB (T30), or to -25 (T20) when -35 is not reached. */
    inline double t30 (const std::vector<double>& h)
    {
        std::vector<double> e (h.size() + 1, 0.0);
        for (size_t i = h.size(); i-- > 0;) e[i] = e[i + 1] + h[i] * h[i];
        if (e[0] <= 0) return 0;
        auto fit = [&] (double hi, double lo)
        {
            double sx = 0, sy = 0, sxx = 0, sxy = 0, n = 0;
            for (size_t i = 0; i < h.size(); ++i)
            {
                const double l = 10.0 * std::log10 (juce::jmax (1.0e-300, e[i] / e[0]));
                if (l > hi) continue;
                if (l < lo) break;
                const double x = (double) i / rate;
                sx += x; sy += l; sxx += x * x; sxy += x * l; n += 1;
            }
            if (n < 2) return 0.0;
            const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
            return slope < 0 ? -60.0 / slope : 0.0;
        };
        const double t = fit (-5.0, -35.0);
        return t > 0 ? t : fit (-5.0, -25.0);
    }

    /** Mid-frequency reverberation time: the mean of the 500 Hz and 1 kHz octave T30s. */
    inline double rtMid (const std::vector<double>& h) { return 0.5 * (t30 (octave (h, 500.0)) + t30 (octave (h, 1000.0))); }

    inline std::vector<double> sum (const Stereo& s) { std::vector<double> m (s[0].size()); for (size_t i = 0; i < m.size(); ++i) m[i] = s[0][i] + s[1][i]; return m; }
    inline double peakOf (const std::vector<double>& v) { double p = 0; for (auto x : v) p = juce::jmax (p, std::abs (x)); return p; }

    /** The first sample within 'db' of the response's peak, in ms (from 'from'). */
    inline double onsetMs (const std::vector<double>& v, double db = -40.0, size_t from = 0)
    {
        const double thr = peakOf (v) * std::pow (10.0, db / 20.0);
        for (size_t i = from; i < v.size(); ++i) if (std::abs (v[i]) > thr) return 1000.0 * (double) i / rate;
        return -1;
    }
    /** The last sample within 60 dB of the peak, in ms. */
    inline double endMs (const std::vector<double>& v)
    {
        const double thr = peakOf (v) * 0.001;
        for (size_t i = v.size(); i-- > 0;) if (std::abs (v[i]) > thr) return 1000.0 * (double) i / rate;
        return -1;
    }
    inline double peakMs (const std::vector<double>& v)
    {
        size_t b = 0; for (size_t i = 0; i < v.size(); ++i) if (std::abs (v[i]) > std::abs (v[b])) b = i;
        return 1000.0 * (double) b / rate;
    }
    /** The first repeat after the sound itself: the first local peak at least 0.25 ms in, within 20 dB of the largest
        there, refined between samples. */
    inline double firstRepeatMs (const std::vector<double>& v, double minMs = 0.25)
    {
        const size_t from = (size_t) (minMs * 0.001 * rate);
        double big = 0; for (size_t i = from; i < v.size(); ++i) big = juce::jmax (big, std::abs (v[i]));
        if (big <= 0) return -1;
        for (size_t i = juce::jmax ((size_t) 1, from); i + 1 < v.size(); ++i)
        {
            const double a = std::abs (v[i - 1]), b = std::abs (v[i]), c = std::abs (v[i + 1]);
            if (b >= big * 0.1 && b >= a && b >= c)
            {
                const double d = a - 2 * b + c;
                const double frac = std::abs (d) > 1e-12 ? 0.5 * (a - c) / d : 0.0;
                return 1000.0 * ((double) i + juce::jlimit (-0.5, 0.5, frac)) / rate;
            }
        }
        return -1;
    }

    inline bool within (double measured, double target, double tol = 0.10, double floorAbs = 0.0)
    {
        return std::abs (measured - target) <= juce::jmax (std::abs (target) * tol, floorAbs);
    }

    inline juce::String fmt (double v, int d = 3) { return juce::String (v, d); }

    //==============================================================================
    // the reference loops: four bars at 120 BPM, each peaking at -1 dBFS
    inline std::vector<std::pair<juce::String, Stereo>> referenceLoops()
    {
        const int n = (int) (8.0 * rate);
        juce::Random rng (57);
        auto blank = [&] { return Stereo (2, std::vector<double> ((size_t) n, 0.0)); };
        Stereo drums = blank(), bass = blank(), keys = blank(), vocal = blank();
        const double beat = 0.5, pi2 = juce::MathConstants<double>::twoPi;
        for (int b = 0; b < 16; ++b)
        {
            const int at = (int) (b * beat * rate);
            if (b % 2 == 0)       // kick
            {
                double ph = 0;
                for (int i = 0; i < (int) (0.4 * rate) && at + i < n; ++i)
                {
                    const double t = i / rate, f = 45.0 + 65.0 * std::exp (-t / 0.03);
                    ph += pi2 * f / rate;
                    const double v = std::sin (ph) * std::exp (-t / 0.18);
                    drums[0][(size_t) (at + i)] += v; drums[1][(size_t) (at + i)] += v;
                }
            }
            else                  // snare
            {
                for (int i = 0; i < (int) (0.3 * rate) && at + i < n; ++i)
                {
                    const double t = i / rate;
                    const double v = (rng.nextDouble() * 2 - 1) * std::exp (-t / 0.12) * 0.6 + std::sin (pi2 * 190.0 * t) * std::exp (-t / 0.08) * 0.5;
                    drums[0][(size_t) (at + i)] += v * 0.9; drums[1][(size_t) (at + i)] += v;
                }
            }
            for (int h = 0; h < 2; ++h)  // hats on the eighths
            {
                const int hat = at + (int) (h * beat * 0.5 * rate);
                double last = 0;
                for (int i = 0; i < (int) (0.08 * rate) && hat + i < n; ++i)
                {
                    const double x = rng.nextDouble() * 2 - 1, v = (x - last) * 0.5 * std::exp (-(i / rate) / 0.03);
                    last = x;
                    drums[0][(size_t) (hat + i)] += v * 0.25; drums[1][(size_t) (hat + i)] += v * 0.4;
                }
            }
            // bass: a note a beat
            const double bf[] { 55.0, 55.0, 43.65, 49.0 };
            const double f = bf[(b / 4) % 4];
            for (int i = 0; i < (int) (beat * rate) && at + i < n; ++i)
            {
                const double t = i / rate;
                double v = 0;
                for (int k = 1; k <= 6; ++k) v += std::sin (pi2 * f * k * t) / k;
                v *= std::exp (-t / 0.6) * (1.0 - std::exp (-t / 0.005));
                bass[0][(size_t) (at + i)] += v; bass[1][(size_t) (at + i)] += v;
            }
        }
        // keys: a chord a bar, spread
        const double chords[4][3] { { 220.0, 261.63, 329.63 }, { 220.0, 261.63, 329.63 }, { 174.61, 220.0, 261.63 }, { 196.0, 246.94, 293.66 } };
        for (int bar = 0; bar < 4; ++bar)
            for (int k = 0; k < 3; ++k)
                for (int i = 0; i < (int) (2.0 * rate); ++i)
                {
                    const int at = (int) (bar * 2.0 * rate) + i;
                    const double t = i / rate, env = (1.0 - std::exp (-t / 0.05)) * std::exp (-t / 1.5);
                    const double v = (std::sin (pi2 * chords[bar][k] * t) + 0.3 * std::sin (pi2 * 2 * chords[bar][k] * t)) * env;
                    keys[0][(size_t) at] += v * (k == 0 ? 1.0 : k == 1 ? 0.6 : 0.3);
                    keys[1][(size_t) at] += v * (k == 2 ? 1.0 : k == 1 ? 0.6 : 0.3);
                }
        // vocal: a saw with vibrato through three formants, in phrases
        {
            fx::space::Biquad f1, f2, f3;
            f1.set (fx::space::Biquad::Kind::bandPass, 700, 6, 0, rate);
            f2.set (fx::space::Biquad::Kind::bandPass, 1200, 8, 0, rate);
            f3.set (fx::space::Biquad::Kind::bandPass, 2600, 10, 0, rate);
            double ph = 0;
            for (int i = 0; i < n; ++i)
            {
                const double t = i / rate, inPhrase = std::fmod (t, 2.0);
                const double gate = inPhrase < 1.5 ? juce::jmin (1.0, inPhrase / 0.04) * juce::jmin (1.0, (1.5 - inPhrase) / 0.08) : 0.0;
                const double f = (std::fmod (t, 4.0) < 2.0 ? 220.0 : 330.0) * (1.0 + 0.01 * std::sin (pi2 * 5.5 * t));
                ph += f / rate; ph -= std::floor (ph);
                const double saw = 2.0 * ph - 1.0;
                const double v = (f1.process (saw) + 0.7 * f2.process (saw) + 0.4 * f3.process (saw)) * gate;
                vocal[0][(size_t) i] = vocal[1][(size_t) i] = v;
            }
        }
        Stereo mix = blank();
        auto norm = [] (Stereo& s)
        {
            double p = 0; for (auto& c : s) for (auto v : c) p = juce::jmax (p, std::abs (v));
            const double g = p > 0 ? std::pow (10.0, -1.0 / 20.0) / p : 1.0;
            for (auto& c : s) for (auto& v : c) v *= g;
        };
        for (auto* s : { &drums, &bass, &keys, &vocal }) norm (*s);
        for (int c = 0; c < 2; ++c)
            for (size_t i = 0; i < (size_t) n; ++i)
                mix[(size_t) c][i] = 0.5 * drums[(size_t) c][i] + 0.45 * bass[(size_t) c][i] + 0.35 * keys[(size_t) c][i] + 0.45 * vocal[(size_t) c][i];
        norm (mix);
        return { { "drums", drums }, { "bass", bass }, { "keys", keys }, { "vocal", vocal }, { "mix", mix } };
    }

    //==============================================================================
    // the measurements; each returns what failed (empty: all within 10 %) and fills 'meas'
    using Meas = std::map<juce::String, double>;

    inline juce::String reverbLike (const Entry& e, Meas& meas)
    {
        Head head;
        auto p = make (e, &head);
        untrimmed (*p);
        const bool space = e.processor == "fx.space";
        const auto t = stated (e.preset.description);
        if (valueOf (e.preset, "freeze", 0) > 0.5f)
        {
            // freeze off, fill it with noise, then freeze: the tail holds
            setParam (*p, "freeze", 0); setParam (*p, "mix", 100);
            juce::Random rng (3);
            auto burst = silence (1.0);
            for (auto& c : burst) for (size_t i = 0; i < (size_t) (0.5 * rate); ++i) c[i] = (rng.nextDouble() * 2 - 1) * 0.3;
            run (*p, burst, &head);
            setParam (*p, "freeze", 1);
            auto held = run (*p, silence (4.0), &head);
            auto rms = [] (const std::vector<double>& v, size_t a, size_t b) { double s = 0; for (size_t i = a; i < b; ++i) s += v[i] * v[i]; return 10 * std::log10 (s / (double) (b - a) + 1e-300); };
            const double drop = rms (held[0], (size_t) (0.5 * rate), (size_t) (1.0 * rate)) - rms (held[0], (size_t) (3.5 * rate), (size_t) (4.0 * rate));
            meas["holdDropDb"] = drop;
            return std::abs (drop) < 1.0 ? juce::String() : "the frozen tail fell " + fmt (drop, 2) + " dB in 3 s";
        }
        setParam (*p, "mix", 100);
        if (space && ! settleSpace (*p)) return "the space was not built";
        // Space's longest built-in response is 12 s; the Reverb's run is sized to its decay
        const double secs = space ? 14.0 : juce::jmax (2.0, valueOf (e.preset, "decay", 2.2f) * 2.6 + 0.5);
        auto h = sum (run (*p, impulse (secs), &head));
        meas["rt60"] = rtMid (h);
        meas["onsetMs"] = onsetMs (h);
        meas["endMs"] = endMs (h);
        meas["swellMs"] = peakMs (h);
        juce::StringArray bad;
        if (! measuring && t.rt60 <= 0 && t.endMs <= 0 && t.swellMs <= 0) bad.add ("its description states no decay, cut-off or swell");
        if (t.rt60 > 0 && ! within (meas["rt60"], t.rt60)) bad.add ("decay " + fmt (meas["rt60"]) + " s, described " + fmt (t.rt60, 2));
        if (t.onsetMs >= 0 && ! within (meas["onsetMs"], t.onsetMs, 0.10, 0.05)) bad.add ("pre-delay " + fmt (meas["onsetMs"], 2) + " ms, described " + fmt (t.onsetMs, 2));
        if (t.endMs > 0 && ! within (meas["endMs"], t.endMs)) bad.add ("cut off at " + fmt (meas["endMs"], 1) + " ms, described " + fmt (t.endMs, 1));
        if (t.swellMs > 0 && ! within (meas["swellMs"], t.swellMs)) bad.add ("swell peaks at " + fmt (meas["swellMs"], 0) + " ms, described " + fmt (t.swellMs, 0));
        return bad.joinIntoString ("; ");
    }

    inline juce::String halo (const Entry& e, Meas& meas)
    {
        Head head;
        auto p = make (e, &head);
        untrimmed (*p);
        setParam (*p, "mix", 100);
        setParam (*p, "duck", 0);                                // ducking follows the input; the ring itself is measured
        const double secs = juce::jmin (45.0, valueOf (e.preset, "sustain", 4.0f) * 1.6 + 1.0);
        auto in = silence (secs);
        // a short noise burst excites every string
        juce::Random rng (11);
        for (auto& c : in) for (size_t i = 0; i < (size_t) (0.01 * rate); ++i) c[i] = (rng.nextDouble() * 2 - 1) * 0.5;
        auto h = sum (run (*p, in, &head));
        // the ring above 20 Hz: a string's loop also keeps a mode at 0 Hz, which is not heard (zero-phase high-pass)
        for (int pass = 0; pass < 2; ++pass)
        {
            fx::space::Biquad a, b;
            a.set (fx::space::Biquad::Kind::highPass, 20.0, 0.7071, 0, rate);
            b.set (fx::space::Biquad::Kind::highPass, 20.0, 0.7071, 0, rate);
            for (auto& v : h) v = b.process (a.process (v));
            std::reverse (h.begin(), h.end());
        }
        const double s = t30 (h);
        meas["sustain"] = s;
        const auto t = stated (e.preset.description);
        if (! measuring && t.sustain <= 0) return "its description states no ring time";
        return t.sustain <= 0 || within (s, t.sustain) ? juce::String() : "rings for " + fmt (s, 2) + " s, described " + fmt (t.sustain, 2);
    }

    inline juce::String binaural (const Entry& e, Meas& meas)
    {
        juce::StringArray bad;
        const auto t = stated (e.preset.description);
        if (valueOf (e.preset, "room", -60.0f) > -59.9f)
        {
            // the room alone: the render with it, less the render without it (the direct render is the same in both)
            auto with = make (e, nullptr);
            auto without = make (e, nullptr);
            untrimmed (*with); untrimmed (*without);
            setParam (*without, "room", -60);
            const double secs = valueOf (e.preset, "roomDecay", 0.4f) * 2.6 + 0.5;
            auto a = run (*with, impulse (secs, 1.0, 0.0), nullptr), b = run (*without, impulse (secs, 1.0, 0.0), nullptr);
            std::vector<double> room (a[0].size());
            for (size_t i = 0; i < room.size(); ++i) room[i] = (a[0][i] - b[0][i]) + (a[1][i] - b[1][i]);
            const double rt = rtMid (room);
            meas["roomRt60"] = rt;
            if (! measuring && t.roomRt60 <= 0) bad.add ("its description states no room decay");
            if (t.roomRt60 > 0 && ! within (rt, t.roomRt60)) bad.add ("room decay " + fmt (rt) + " s, described " + fmt (t.roomRt60, 2));
        }
        {
            // the LFE in a 5.1 render: an impulse on the LFE channel (4th) reaches each ear at the LFE level
            auto p = fx::create (e.processor);
            p->applyFactoryPreset (e.preset);
            untrimmed (*p);
            setParam (*p, "room", -60);
            p->setPlayConfigDetails (6, 6, rate, 512);
            p->prepareToPlay (rate, 512);
            juce::AudioBuffer<float> io (6, 4096);
            io.clear();
            io.setSample (3, 0, 1.0f);
            juce::MidiBuffer midi;
            double peakL = 0;
            for (int off = 0; off < 4096; off += 512)
            {
                juce::AudioBuffer<float> b (io.getArrayOfWritePointers(), 6, off, 512);
                p->processBlock (b, midi);
                for (int i = 0; i < 512; ++i) peakL = juce::jmax (peakL, (double) std::abs (io.getSample (0, off + i)));
            }
            const float lfe = valueOf (e.preset, "lfe", 0.0f);
            const double want = lfe <= -59.9f ? 0.0 : std::pow (10.0, lfe / 20.0);
            meas["lfeGain"] = peakL;
            if (std::abs (peakL - want) > juce::jmax (0.01, want * 0.10)) bad.add ("LFE in the ears at " + fmt (peakL) + ", set to " + fmt (want));
        }
        return bad.joinIntoString ("; ");
    }

    inline juce::String measure (const Entry& e, Meas& meas)
    {
        if (e.processor == "fx.reverb" || e.processor == "fx.space") return reverbLike (e, meas);
        if (e.processor == "fx.halo") return halo (e, meas);
        if (e.processor == "immersive.binaural") return binaural (e, meas);
        return "no measurement for " + e.processor;
    }

    /** The loops through the preset as it is (its own mix and trim), with four seconds after: the highest peak. */
    inline double loudest (const Entry& e, const std::vector<std::pair<juce::String, Stereo>>& loops, juce::String& where)
    {
        double worst = 0;
        for (auto& [name, loop] : loops)
        {
            Head head;
            auto p = make (e, &head);
            if (e.processor == "fx.space") settleSpace (*p);
            Stereo in = loop;
            for (auto& c : in) c.resize (c.size() + (size_t) (4.0 * rate), 0.0);
            auto out = run (*p, in, &head);
            for (auto& c : out) { const double pk = peakOf (c); if (pk > worst) { worst = pk; where = name; } }
        }
        return worst;
    }

    //==============================================================================
    inline void tests (te::Engine&, const juce::File&)
    {
        const auto all = family();
        std::map<juce::String, int> count;
        for (auto& e : all) ++count[e.processor];
        const std::pair<const char*, int> wanted[] { { "fx.reverb", 30 }, { "fx.space", 30 }, { "fx.halo", 24 }, { "immersive.binaural", 16 } };
        juce::StringArray short_;
        for (auto& [id, n] : wanted) if (count[id] < n) short_.add (juce::String (id) + " " + juce::String (count[id]) + " of " + juce::String (n));
        check (short_.isEmpty(), "Rooms family presets: Reverb and Space at least 30 each, Parhelion 24, Binaural 16 (" + juce::String (count["fx.reverb"]) + ", "
                                 + juce::String (count["fx.space"]) + ", " + juce::String (count["fx.halo"]) + ", " + juce::String (count["immersive.binaural"]) + ")"
                                 + (short_.isEmpty() ? juce::String() : ": short: " + short_.joinIntoString (", ")));

        // the Binaural processor's new controls change nothing at their defaults: Room off and LFE at 0 dB render as before
        {
            auto plain = fx::create ("immersive.binaural");
            plain->setPlayConfigDetails (2, 2, rate, 512);
            plain->prepareToPlay (rate, 512);
            auto ref = fx::create ("immersive.binaural");
            setParam (*ref, "room", -60); setParam (*ref, "lfe", 0);
            ref->setPlayConfigDetails (2, 2, rate, 512);
            ref->prepareToPlay (rate, 512);
            juce::Random rng (9);
            auto noise = silence (1.0);
            for (auto& c : noise) for (auto& v : c) v = (rng.nextDouble() * 2 - 1) * 0.3;
            auto a = run (*plain, noise, nullptr), b = run (*ref, noise, nullptr);
            check (a == b && std::abs (fx::create ("immersive.binaural")->apvts.getParameter ("room")->getDefaultValue()) < 1e-6f,
                   "Binaural: Room defaults to off and LFE to 0 dB, and at those settings the render is unchanged, sample for sample");
        }

        // every stated number measured, by processor
        for (auto& [id, n] : wanted)
        {
            juce::StringArray bad;
            int measured = 0;
            for (auto& e : all)
            {
                if (e.processor != id) continue;
                Meas m;
                const auto r = measure (e, m);
                ++measured;
                if (r.isNotEmpty()) bad.add (e.preset.name + ": " + r);
            }
            check (bad.isEmpty(), juce::String (id) + ": every preset measures as its description says, within 10 % (" + juce::String (measured) + " presets)"
                                  + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString (" | ").substring (0, 1500)));
        }

        // nothing clips on the reference loops (each peaking at -1 dBFS), the presets as they are
        {
            const auto loops = referenceLoops();
            juce::StringArray bad;
            double worst = 0;
            juce::String worstName;
            for (auto& e : all)
            {
                juce::String where;
                const double pk = loudest (e, loops, where);
                if (pk > worst) { worst = pk; worstName = e.preset.name + " (" + e.processor + ") on the " + where + " loop"; }
                if (pk >= 1.0) bad.add (e.preset.name + " (" + e.processor + ") on " + where + ": " + fmt (20 * std::log10 (pk), 2) + " dBFS");
            }
            check (bad.isEmpty(), "Rooms family presets on the reference loops (drums, bass, keys, vocal, mix at -1 dBFS): nothing reaches 0 dBFS (loudest "
                                  + fmt (20 * std::log10 (worst + 1e-12), 2) + " dBFS, " + worstName + ")"
                                  + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ").substring (0, 1200)));
        }
    }

    /** For the preset data: every preset's loudest peak on the reference loops (PEAK lines, dBFS). */
    inline void peaksAll()
    {
        const auto loops = referenceLoops();
        for (auto& e : family())
        {
            juce::String where;
            const double pk = loudest (e, loops, where);
            std::cout << "PEAK {\"key\": " << juce::JSON::toString (e.processor + "|" + e.preset.name) << ", \"peakDb\": " << juce::String (20 * std::log10 (pk + 1e-12), 3)
                      << ", \"trimDb\": " << juce::String (valueOf (e.preset, "out", 0.0f), 2) << ", \"loop\": \"" << where << "\"}" << std::endl;
        }
    }

    /** For the preset data: what each preset measures (MEASURE lines). */
    inline void measureAll()
    {
        measuring = true;
        for (auto& e : family())
        {
            Meas m;
            measure (e, m);
            juce::String j = "{\"key\": " + juce::JSON::toString (e.processor + "|" + e.preset.name);
            for (auto& [k, v] : m) j << ", \"" << k << "\": " << juce::String (v, 6);
            std::cout << "MEASURE " << j << "}" << std::endl;
        }
        measuring = false;
    }
}
