// Included by EngineSelfTest.cpp. Group 278: Mesonych, a colossal squid: a sub bass played from the keys.
//
//   What is held, on the 64-bit path:
//     the sub         a pure sine on its note; the same level whatever the filter, its resonance and the drive do
//     the hooks       harmonics 2 to 7 of it and nothing else, and the sub under them unchanged
//     the voices      two of them, as far apart as asked; nothing folds back into what is heard
//     the filter      24 dB an octave where it is set; whistling by itself it is in tune with the keys
//     the times       attack, release, draw back and glide take what they say
//     the keys        one note at a time at its exact sample; back to the key still held; pedal, bend, wheel, touch
//     no click        a new note, a stolen one and a sudden stop bend no more sharply than the tone itself
//     the same        64-bit as 32-bit, in blocks of any size, after a reset, at every rate

#include "../src/fx/MesonychDsp.h"

namespace mesonychtest
{
    using namespace fxt;
    using milnesiumtest::tone; using milnesiumtest::db; using milnesiumtest::rmsOf; using milnesiumtest::peakOf;
    namespace me = tonkori::fx::mesonych;
    using M = juce::MidiMessage; using Notes = std::vector<std::pair<double, M>>;

    inline std::unique_ptr<fx::Processor> make() { return fx::create ("inst.mesonych"); }
    inline me::State state (fx::Processor& p) { me::State s; fx::mesonychStateForTest (p, s); return s; }
    inline M on (int key, float vel = 1.0f) { return M::noteOn (1, key, vel); }
    inline M off (int key) { return M::noteOff (1, key); }
    /** Plays these messages, each at its time in seconds. */
    template <typename T = double>
    juce::AudioBuffer<double> play (fx::Processor& p, double seconds, const Notes& notes, int block = 256, double r = 48000.0, std::vector<std::pair<double, std::function<void()>>> acts = {}, bool fresh = true)
    {
        const int n = (int) (seconds * r);
        if (fresh) { p.setProcessingPrecision (sizeof (T) == 8 ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision); p.setRateAndBufferSizeDetails (r, block); p.prepareToPlay (r, block); }
        juce::AudioBuffer<double> out (2, n); juce::AudioBuffer<T> io (2, block); size_t next = 0;
        for (int s = 0; s < n; s += block)
        {
            while (next < acts.size() && acts[next].first * r <= s) acts[next++].second();
            const int len = juce::jmin (block, n - s); juce::AudioBuffer<T> view (io.getArrayOfWritePointers(), 2, len); view.clear(); juce::MidiBuffer midi;
            for (auto& [t, m] : notes) if (const int at = juce::roundToInt (t * r); at >= s && at < s + len) midi.addEvent (m, at - s);
            p.processBlock (view, midi); for (int c = 0; c < 2; ++c) for (int i = 0; i < len; ++i) out.setSample (c, s + i, (double) view.getSample (c, i));
        }
        return out;
    }
    inline double hzOf (double key) { return 440.0 * std::exp2 ((key - 69.0) / 12.0); }
    /** The pitch of the strongest tone near one, by how far it turns between two looks. */
    inline double pitchNear (const juce::AudioBuffer<double>& b, double from, double hz, double r = 48000.0, double apart = 0.05)
    {
        auto look = [&] (double t) { std::complex<double> s; const int n = (int) (juce::jmax (0.25, 12.0 / hz) * r), at = (int) (t * r); for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2.0 * me::pi * i / n); s += b.getSample (0, at + i) * w * std::polar (1.0, -2.0 * me::pi * std::fmod (hz * (at + i) / r, 1.0)); } return s; };
        return hz + std::arg (look (from + apart) * std::conj (look (from))) / (2.0 * me::pi * apart);
    }
    inline double cents (double a, double b) { return 1200.0 * std::log2 (a / b); }
    /** Only its sub, or only what is named after. */
    inline void bare (fx::Processor& p) { setP (p, "voices", 0.0f); setP (p, "hooks", 0.0f); setP (p, "sub", 100.0f); setP (p, "drift", 0.0f); setP (p, "sustain", 100.0f); setP (p, "resonance", 0.0f); }
    inline void voicesOnly (fx::Processor& p) { setP (p, "sub", 0.0f); setP (p, "hooks", 0.0f); setP (p, "drift", 0.0f); setP (p, "second", 0.0f); setP (p, "sustain", 100.0f); setP (p, "resonance", 0.0f); setP (p, "reach", 0.0f); setP (p, "track", 0.0f); }

    inline void tests()
    {
        {
            auto p = make(); if (p == nullptr) { check (false, "Mesonych: in the catalogue (inst.mesonych)"); return; }
            int controls = 0; for (auto* id : { "octave", "sub", "under", "hooks", "voices", "wave", "second", "interval", "detune", "drift", "drive", "cutoff", "resonance", "track", "reach", "fall", "attack", "decay", "sustain", "release", "glide", "strikes", "touch" }) if (p->apvts.getParameter (id) != nullptr) ++controls;
            juce::PluginDescription d; p->fillInPluginDescription (d);
            check (controls == 23 && p->info.kind == fx::Info::Kind::instrument && d.isInstrument && d.category == "Synth" && p->acceptsMidi() && p->supportsDoublePrecisionProcessing(), "Mesonych: an instrument, listed with the synths, 64-bit, with its " + juce::String (controls) + " controls");
        }
        // ===== the sub
        {
            juce::StringArray wrong; double worst = 0.0, dirt = -300.0;
            for (int octave = 0; octave < 3; ++octave) for (int under = 0; under < 3; ++under) for (int key : { 57, 64, 76 })
            {
                auto p = make(); bare (*p); setP (*p, "octave", (float) octave); setP (*p, "under", (float) under); auto out = play (*p, 2.6, { { 0.0, on (key) } }); const double want = hzOf (key - 12 * (octave + under)), got = pitchNear (out, 0.8, want);
                worst = juce::jmax (worst, std::abs (cents (got, want))); if (std::abs (cents (got, want)) > 0.02) wrong.add (juce::String (key) + "/" + juce::String (octave) + juce::String (under));
                // what is left when its sine is taken away
                if (want > 25.0) { const int n = (int) (std::floor (0.8 * want) / want * 48000.0), at = 48000; double a = 0, b = 0, e = 0, all = 0; for (int i = 0; i < n; ++i) { const double w = 2.0 * me::pi * want * i / 48000.0, x = out.getSample (0, at + i); a += x * std::cos (w) * 2.0 / n; b += x * std::sin (w) * 2.0 / n; } for (int i = 0; i < n; ++i) { const double w = 2.0 * me::pi * want * i / 48000.0, x = out.getSample (0, at + i), y = x - a * std::cos (w) - b * std::sin (w); e += y * y; all += x * x; } dirt = juce::jmax (dirt, 10.0 * std::log10 (e / all)); }
            }
            check (wrong.isEmpty() && dirt < -55.0, "Mesonych: the sub is on its note at every octave (within " + juce::String (worst, 4) + " cents), and is nothing but a sine (what is left without it: " + juce::String (dirt, 1) + " dB, the envelope's own movement in it)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString (", ") + ")"));
        }
        {
            // it goes round the filter
            double low = 1.0e9, high = 0.0;
            for (float cutoff : { 30.0f, 120.0f, 900.0f, 12000.0f }) for (float res : { 0.0f, 60.0f, 90.0f }) for (float drive : { 0.0f, 100.0f }) { auto p = make(); setP (*p, "hooks", 0.0f); setP (*p, "drift", 0.0f); setP (*p, "sustain", 100.0f); setP (*p, "cutoff", cutoff); setP (*p, "resonance", res); setP (*p, "drive", drive); auto out = play (*p, 2.0, { { 0.0, on (48) } }); const double a = tone (out, 0, 1.0, 1.9, hzOf (24)); low = juce::jmin (low, a); high = juce::jmax (high, a); }
            check (db (high / low) < 0.15, "Mesonych: the sub stays at its level whatever the filter does: within " + juce::String (db (high / low), 2) + " dB from a cutoff of 30 Hz to 12 kHz, a resonance of 0 to 90 % and a bite of 0 to 100 %");
        }
        // ===== the hooks
        {
            auto p = make(); bare (*p); auto plain = play (*p, 2.0, { { 0.0, on (48) } }); setP (*p, "hooks", 80.0f); auto hooked = play (*p, 2.0, { { 0.0, on (48) } }); const double f = hzOf (24); juce::StringArray said; bool there = true;
            for (int k = 2; k <= 7; ++k) { const double a = db (tone (hooked, 0, 0.9, 1.9, f * k) / tone (hooked, 0, 0.9, 1.9, f)); said.add (juce::String (a, 1)); there = there && a > -14.0 && a < 0.0; }
            const double above = db (tone (hooked, 0, 0.9, 1.9, f * 8) / tone (hooked, 0, 0.9, 1.9, f)), moved = db (tone (hooked, 0, 0.9, 1.9, f) / tone (plain, 0, 0.9, 1.9, f)), plainSecond = db (tone (plain, 0, 0.9, 1.9, f * 2) / tone (plain, 0, 0.9, 1.9, f));
            check (there && above < -60.0 && std::abs (moved) < 0.02 && plainSecond < -60.0, "Mesonych: the hooks are harmonics 2 to 7 of the sub (" + said.joinIntoString (", ") + " dB under it), nothing above them (" + juce::String (above, 0) + " dB), and the sub itself is unchanged (" + juce::String (moved, 3) + " dB)");
            // high up they are left out rather than folded back
            auto q = make(); bare (*q); setP (*q, "hooks", 100.0f); setP (*q, "octave", 0.0f); setP (*q, "under", 0.0f); auto up = play (*q, 1.2, { { 0.0, on (108) } }); const double g = hzOf (108); double fold = 0.0; for (int k = 6; k <= 7; ++k) fold = juce::jmax (fold, tone (up, 0, 0.4, 1.1, std::abs (48000.0 - g * k)));
            check (db (fold / tone (up, 0, 0.4, 1.1, g)) < -70.0, "Mesonych: on the highest key the hooks that would fold back are left out (" + juce::String (db (fold / tone (up, 0, 0.4, 1.1, g)), 0) + " dB)");
        }
        // ===== the voices
        {
            juce::StringArray wrong, said; static constexpr double steps[4] { 0.0, 7.0, 12.0, -12.0 };
            for (int k = 0; k < 4; ++k) { auto p = make(); voicesOnly (*p); setP (*p, "wave", 0.0f); setP (*p, "cutoff", 18000.0f); setP (*p, "drive", 0.0f); setP (*p, "second", 100.0f); setP (*p, "interval", (float) k); setP (*p, "detune", 20.0f); setP (*p, "octave", 0.0f); auto out = play (*p, 3.5, { { 0.0, on (57) } });
                const double want = hzOf (57 + steps[k] + 0.20); double best = 0.0, at = 0.0; for (double c = -60.0; c <= 60.0; c += 1.0) { const double hz = want * std::exp2 (c / 1200.0); if (std::abs (cents (hz, hzOf (57))) < 10.0) continue; const double a = tone (out, 0, 0.4, 3.4, hz); if (a > best) { best = a; at = c; } } said.add (juce::String (at, 0)); if (std::abs (at) > 2.0) wrong.add (juce::String (k)); }
            check (wrong.isEmpty(), "Mesonych: the second voice is where it is asked to be, 20 cents beside a unison, a fifth, an octave up and an octave down (off by " + said.joinIntoString (", ") + " cents)");
        }
        {
            // nothing folds back: the hardest wave, high up, driven hard
            double worst = -300.0;
            for (int key : { 60, 72, 84 }) for (float wave : { 50.0f, 75.0f, 100.0f }) { auto p = make(); voicesOnly (*p); setP (*p, "octave", 0.0f); setP (*p, "wave", wave); setP (*p, "drive", 100.0f); setP (*p, "cutoff", 18000.0f); auto out = play (*p, 1.6, { { 0.0, on (key) } }); const double f = hzOf (key), top = tone (out, 0, 0.5, 1.5, f);
                for (int k = 1; k <= 40; ++k) { const double hz = f * (k + 0.5) + 7.0; if (hz > 16000.0) break; worst = juce::jmax (worst, db (tone (out, 0, 0.5, 1.5, hz) / top)); }
                // and where a partial above the rate would land
                for (int k = (int) (24000.0 / f) + 1; k < (int) (72000.0 / f); ++k) { const double hz = std::abs (std::remainder (f * k, 48000.0)); if (hz < 16000.0 && hz > 60.0 && std::abs (std::remainder (hz, f)) > 12.0) worst = juce::jmax (worst, db (tone (out, 0, 0.5, 1.5, hz) / top)); } }
            check (worst < -66.0, "Mesonych: a pulse three octaves over middle C, driven hard, folds nothing back into what is heard (the loudest tone that is not its own: " + juce::String (worst, 1) + " dB)");
        }
        // ===== the filter
        {
            auto at = [&] (float cutoff, double hz) { auto p = make(); voicesOnly (*p); setP (*p, "voices", 2.0f); setP (*p, "drive", 0.0f); setP (*p, "octave", 0.0f); setP (*p, "cutoff", cutoff); auto out = play (*p, 1.6, { { 0.0, on (33) } }); return tone (out, 0, 0.5, 1.5, hz); };
            juce::StringArray wrong; double most = 0.0; const double f = hzOf (33);
            for (int k : { 2, 8, 16, 32 }) { const double hz = f * k, got = db (at (440.0f, hz) / at (18000.0f, hz)), x = hz / 440.0, want = -40.0 * std::log10 (1.0 + x * x), open = -40.0 * std::log10 (1.0 + (hz / 18000.0) * (hz / 18000.0)); most = juce::jmax (most, std::abs (got - (want - open))); if (std::abs (got - (want - open)) > 0.6) wrong.add (juce::String (hz, 0) + " Hz: " + juce::String (got, 1) + ", not " + juce::String (want - open, 1)); }
            check (wrong.isEmpty(), "Mesonych: at a cutoff of 440 Hz the filter falls as four low-passes in a row do, from 110 Hz to 1.8 kHz (within " + juce::String (most, 2) + " dB)" + (wrong.isEmpty() ? juce::String() : " (not: " + wrong.joinIntoString ("; ") + ")"));

            juce::StringArray said; double off_ = 0.0;
            for (int key : { 36, 48, 60, 72, 84 }) { auto p = make(); voicesOnly (*p); setP (*p, "voices", 0.3f); setP (*p, "wave", 0.0f); setP (*p, "octave", 0.0f); setP (*p, "resonance", 100.0f); setP (*p, "track", 100.0f); setP (*p, "cutoff", (float) (hzOf (36) * 4.0)); auto out = play (*p, 2.5, { { 0.0, on (key) } }); const double want = hzOf (key + 24); double best = 0.0, c0 = 0.0; for (double c = -80.0; c <= 80.0; c += 1.0) { const double a = tone (out, 0, 1.2, 2.4, want * std::exp2 (c / 1200.0)); if (a > best) { best = a; c0 = c; } } said.add (juce::String (c0, 0)); off_ = juce::jmax (off_, std::abs (c0)); if (best < 0.01) off_ = 999.0; }
            check (off_ < 8.0, "Mesonych: at full resonance the filter whistles by itself, and with Track at 100 % in tune with the keys over four octaves (" + said.joinIntoString (", ") + " cents)");
        }
        // ===== the times
        {
            auto level = [&] (const juce::AudioBuffer<double>& b, double t) { return rmsOf (b, 0, t, t + 1.0 / hzOf (60) * 2.0); };
            auto p = make(); bare (*p); setP (*p, "octave", 0.0f); setP (*p, "under", 0.0f); setP (*p, "attack", 400.0f); setP (*p, "release", 600.0f); setP (*p, "sustain", 50.0f); setP (*p, "decay", 500.0f); auto out = play (*p, 4.0, { { 0.0, on (60) }, { 2.5, off (60) } }); const double full = level (out, 0.40);
            const double half = db (level (out, 0.15) / full), held = db (level (out, 2.3) / full), gone = db (level (out, 3.1) / level (out, 2.49));
            const double t = 0.4 / 1.61, want = db (1.25 * (1.0 - std::exp (-0.1538 / t)));
            check (std::abs (half - want) < 0.5 && std::abs (held + 6.02) < 0.3 && std::abs (gone + 60.0) < 2.5, "Mesonych: an attack of 400 ms is full at 400 ms, charged as a capacitor is; it settles at Sustain (" + juce::String (held, 2) + " dB at 50 %), and is " + juce::String (gone, 1) + " dB down a release after the key is up");

            // the arms: the filter opens by as many octaves as asked, and draws back
            auto q = make(); voicesOnly (*q); setP (*q, "cutoff", 100.0f); setP (*q, "reach", 50.0f); setP (*q, "fall", 1000.0f); setP (*q, "attack", 1.0f); double most = 0.0, later = 0.0, end = 0.0; play (*q, 1.6, { { 0.0, on (48) } }, 32, 48000.0, [&] { std::vector<std::pair<double, std::function<void()>>> a; for (int k = 1; k < 159; ++k) a.push_back ({ 0.01 * k, [&, k] { const double c = std::log2 (state (*q).cutoff / 100.0); most = juce::jmax (most, c); if (k == 50) later = c; if (k == 158) end = c; } }); return a; }());
            check (most > 2.85 && most < 3.01 && std::abs (later - 3.0 * std::exp (-0.5 * 4.6)) < 0.05 && end < 0.01, "Mesonych: at a Reach of 50 % each note opens the filter by three octaves (" + juce::String (most, 2) + "), and it has drawn back in the time asked");
        }
        {
            // glide and legato: no new strike, and back to the key still held
            auto p = make(); bare (*p); setP (*p, "octave", 0.0f); setP (*p, "under", 0.0f); setP (*p, "glide", 300.0f); std::vector<double> seen; std::vector<int> struck; std::vector<std::pair<double, std::function<void()>>> a; for (double t : { 0.9, 1.15, 1.35, 1.9, 2.9 }) a.push_back ({ t, [&] { seen.push_back (state (*p).note); struck.push_back (state (*p).strikes); } });
            play (*p, 3.0, { { 0.0, on (48) }, { 1.0, on (60) }, { 2.0, off (60) } }, 32, 48000.0, a);
            check (seen.size() == 5 && seen[0] == 48.0 && std::abs (seen[1] - (60.0 - 12.0 * std::exp (-0.5 * 4.6))) < 0.1 && seen[2] > 59.85 && seen[3] > 59.99 && std::abs (seen[4] - 48.0) < 0.01 && struck[4] == 1, "Mesonych: a second key glides there in the time asked without a new strike (at half of it, " + juce::String (seen.size() > 1 ? seen[1] : 0.0, 2) + "), and back to the key still held");
            setP (*p, "strikes", 1.0f); play (*p, 2.0, { { 0.0, on (48) }, { 1.0, on (60) } }); check (state (*p).strikes == 2, "Mesonych: told to strike every time, it does");
        }
        // ===== the keys
        {
            auto p = make(); bare (*p); setP (*p, "octave", 0.0f); setP (*p, "attack", 0.5f); auto out = play (*p, 0.5, { { 0.1234, on (60) } }); int first = -1; for (int i = 0; i < out.getNumSamples() && first < 0; ++i) if (std::abs (out.getSample (0, i)) > 1.0e-9) first = i; const int due = juce::roundToInt (0.1234 * 48000.0);
            bool stereo = true; for (int i = 0; i < out.getNumSamples(); ++i) stereo = stereo && out.getSample (0, i) == out.getSample (1, i);
            check (first >= due && first <= due + 2 && stereo, "Mesonych: a note begins at its own sample inside the block (" + juce::String (first - due) + " after it), the same in both speakers");

            // pedal, all notes off, all sound off
            bool held = false, after = true, quiet = false; std::vector<std::pair<double, std::function<void()>>> a { { 0.5, [&] { held = state (*p).held; } }, { 0.8, [&] { after = state (*p).held; } } };
            auto ped = play (*p, 1.6, { { 0.0, M::controllerEvent (1, 64, 127) }, { 0.1, on (60) }, { 0.3, off (60) }, { 0.7, M::controllerEvent (1, 64, 0) } }, 32, 48000.0, a);
            setP (*p, "release", 5000.0f); auto stop = play (*p, 1.0, { { 0.0, on (60) }, { 0.5, M::allSoundOff (1) } }); quiet = peakOf (stop, 0, 0.52, 1.0) < 1.0e-3 && peakOf (stop, 0, 0.4, 0.49) > 0.1;
            check (held && ! after && quiet, "Mesonych: the pedal holds a note after its key is up, and lets it go; All Sound Off stops it in 20 ms whatever the release");

            // bend, wheel, touch
            setP (*p, "release", 100.0f); auto bent = play (*p, 2.0, { { 0.0, on (60) }, { 0.3, M::pitchWheel (1, 16383) } }); const double c = cents (pitchNear (bent, 1.0, hzOf (50)), hzOf (48));
            auto q = make(); voicesOnly (*q); setP (*q, "cutoff", 100.0f); play (*q, 0.5, { { 0.0, on (48) }, { 0.1, M::controllerEvent (1, 1, 127) } }); const double opened = std::log2 (state (*q).cutoff / 100.0);
            setP (*p, "touch", 100.0f); auto soft = play (*p, 1.0, { { 0.0, on (60, 0.5f) } }); auto loud = play (*p, 1.0, { { 0.0, on (60, 1.0f) } }); setP (*p, "touch", 0.0f); auto same = play (*p, 1.0, { { 0.0, on (60, 0.5f) } }); const double less = db (rmsOf (soft, 0, 0.5, 0.9) / rmsOf (loud, 0, 0.5, 0.9)), none = db (rmsOf (same, 0, 0.5, 0.9) / rmsOf (loud, 0, 0.5, 0.9));
            check (std::abs (c - 200.0) < 0.1 && std::abs (opened - 4.0) < 0.02 && std::abs (less + 12.0) < 0.3 && std::abs (none) < 0.01, "Mesonych: the pitch wheel bends it two semitones (" + juce::String (c, 2) + " cents), the mod wheel opens the filter four octaves, and a half-hard key is " + juce::String (less, 1) + " dB softer at full Touch and " + juce::String (std::abs (none), 2) + " dB at none");
        }
        // ===== no click
        {
            auto bend = [] (const juce::AudioBuffer<double>& b, double from, double to) { double m = 0.0; for (int i = juce::jmax (3, (int) (from * 48000.0)); i < (int) (to * 48000.0); ++i) m = juce::jmax (m, std::abs (b.getSample (0, i) - 3.0 * b.getSample (0, i - 1) + 3.0 * b.getSample (0, i - 2) - b.getSample (0, i - 3))); return m; };
            auto p = make(); bare (*p); setP (*p, "octave", 0.0f); setP (*p, "attack", 8.0f); setP (*p, "strikes", 1.0f); setP (*p, "release", 30.0f);
            auto out = play (*p, 3.0, { { 0.0, on (48) }, { 1.0, on (55) }, { 1.3, on (55) }, { 1.6, off (55) }, { 2.0, M::allSoundOff (1) } }); const double own = bend (out, 0.5, 0.9), most = bend (out, 0.99, 2.9); const double step = peakOf (out, 0, 0.5, 0.9) * 0.1;
            check (most < step * 0.03, "Mesonych: struck again, moved to another key, let go and cut off, it has no click in it (its sharpest bend is " + juce::String (most / juce::jmax (1.0e-15, step), 5) + " of a step of a tenth of its height; the steady tone's own is " + juce::String (own / step, 5) + ")");
        }
        // ===== the same
        {
            Notes tune; for (int k = 0; k < 12; ++k) { tune.push_back ({ 0.21 * k, on (40 + (k * 5) % 13, 0.4f + 0.05f * k) }); tune.push_back ({ 0.21 * k + (k % 3 == 0 ? 0.3 : 0.15), off (40 + (k * 5) % 13) }); } auto busy = [] { auto p = make(); setP (*p, "glide", 40.0f); setP (*p, "resonance", 70.0f); setP (*p, "drive", 80.0f); setP (*p, "hooks", 60.0f); setP (*p, "drift", 60.0f); return p; };
            auto far = [] (const juce::AudioBuffer<double>& a, const juce::AudioBuffer<double>& b) { double m = 0.0; for (int i = 0; i < a.getNumSamples(); ++i) m = juce::jmax (m, std::abs (a.getSample (0, i) - b.getSample (0, i))); return m; };
            auto a = play (*busy(), 3.0, tune, 64), b = play (*busy(), 3.0, tune, 1024), f = play<float> (*busy(), 3.0, tune, 64); const double e = far (a, b), d = far (a, f);
            check (e < 1.0e-12 && d > 0.0 && d < 1.2e-7, "Mesonych: blocks of 64 and of 1,024 samples give the same output (the largest difference: " + juce::String (e, 15) + "), and a 32-bit block the same, rounded once at the way out (" + juce::String (d, 10) + ")");
            auto p = busy(); play (*p, 2.0, tune); p->reset(); auto again = play (*p, 3.0, tune, 64, 48000.0, {}, false); auto first_ = play (*busy(), 3.0, tune, 64);
            p->prepareToPlay (48000.0, 64); auto after = play (*p, 3.0, tune, 64, 48000.0, {}, false); check (far (after, first_) == 0.0 && far (again, first_) == 0.0, "Mesonych: after a reset it plays as a fresh one, to the bit");

            juce::StringArray said, wrong; double ref[6] {}; for (double r : { 48000.0, 44100.0, 88200.0, 96000.0, 192000.0 }) { auto q = make(); setP (*q, "drift", 0.0f); setP (*q, "second", 0.0f); setP (*q, "sustain", 100.0f); setP (*q, "reach", 0.0f); setP (*q, "cutoff", 1200.0f); setP (*q, "drive", 80.0f); auto o = play (*q, 1.6, { { 0.0, on (48) } }, 256, r); double off_ = 0.0; for (int k = 0; k < 6; ++k) { const double hz = hzOf (24) * (k == 0 ? 1.0 : 2.0 * k * k), w = [&] { std::complex<double> s; const int n = (int) (0.8 * r), at = (int) (0.7 * r); double u = 0; for (int i = 0; i < n; ++i) { const double h = 0.5 - 0.5 * std::cos (2.0 * me::pi * i / n); s += o.getSample (0, at + i) * h * std::polar (1.0, -2.0 * me::pi * hz * i / r); u += h; } return 2.0 * std::abs (s) / u; }(); if (r == 48000.0) ref[k] = w; else off_ = juce::jmax (off_, std::abs (db (w / ref[k]))); } if (r != 48000.0) { said.add (juce::String (off_, 2)); if (off_ > 0.35) wrong.add (juce::String (r, 1)); } }
            check (wrong.isEmpty(), "Mesonych: at 44.1, 88.2, 96 and 192 kHz it sounds as at 48 (the partials up to 1.6 kHz within " + said.joinIntoString (", ") + " dB)");
        }
        {
            auto p = make(); auto z = play (*p, 1.0, {}); auto o = play (*p, 2.0, { { 0.0, on (48) }, { 0.5, off (48) } }); check (peakOf (z, 0, 0.0, 1.0) == 0.0 && peakOf (o, 0, 1.2, 2.0) == 0.0 && peakOf (o, 0, 0.1, 0.4) > 0.1, "Mesonych: silent until a key is pressed, and truly silent again after its release");
        }
        {
            juce::StringArray bad; double most = 0.0; int moved = 0; Notes tune; for (int k = 0; k < 20; ++k) { tune.push_back ({ 0.2 * k, on (36 + (k * 7) % 25, 1.0f) }); tune.push_back ({ 0.2 * k + 0.17, off (36 + (k * 7) % 25) }); }
            for (auto* id : { "octave", "sub", "under", "hooks", "voices", "wave", "second", "interval", "detune", "drift", "drive", "cutoff", "resonance", "track", "reach", "fall", "attack", "decay", "sustain", "release", "glide", "strikes", "touch" })
            {
                auto p = make(); setP (*p, "hooks", 100.0f); setP (*p, "sub", 100.0f); setP (*p, "second", 100.0f); setP (*p, "drive", 90.0f); setP (*p, "resonance", 80.0f); auto* rp = p->apvts.getParameter (id); ++moved;
                std::vector<std::pair<double, std::function<void()>>> acts; for (int k = 1; k < 40; ++k) acts.push_back ({ 0.1 * k, [rp, k] { rp->setValueNotifyingHost (k % 2 ? 1.0f : 0.0f); } }); auto out = play (*p, 4.0, tune, 256, 48000.0, acts); bool finite = true; for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (0, i));
                const double peak = finite ? peakOf (out, 0, 0.0, 4.0) : 99.0; most = juce::jmax (most, peak); if (peak > 2.0) bad.add (juce::String (id) + " (" + juce::String (peak, 2) + ")");
            }
            check (bad.isEmpty() && moved == 23, "Mesonych: each of " + juce::String (moved) + " controls thrown end to end, again and again, while it plays with everything up: finite, and never over " + juce::String (db (most), 1) + " dBFS" + (bad.isEmpty() ? juce::String() : " (not: " + bad.joinIntoString (", ") + ")"));
        }
    }
}

#include "MesonychWindowTests.inc"
