// Included by EngineSelfTest.cpp. Group 251: the note editor's detector: the pitch of a single voice from 27.5 Hz to 4.2 kHz at any
// sample rate, octaves held along a whole note, notes that start on their attack and are named by the pitch they hold, sibilants
// and breaths told apart, the key and the tuning of a take, and all of it kept for the next time.

#include "notes/AnalysisFile.h"
#include <cstdlib>

namespace notesdetect
{
    namespace tn = tonkori::notes;

    struct Sung { double start, end, midi, vibrato = 0, rate = 5.5, scoop = 0, attack = 0.02; };                  // vibrato and scoop in cents
    struct Sound { double first = 1, odd = 1, noise = 0, tilt = 1; int most = 30; bool vowel = true; double decay = 0; };   // `odd`: of harmonics 1, 3, 5 ...

    struct Take { juce::AudioBuffer<float> audio; std::vector<float> pitch; };                                    // the pitch at every sample (0: none)

    inline Take sing (double fs, const std::vector<Sung>& notes, double total, Sound v = {})
    {
        Take t;
        t.audio.setSize (1, (int) (total * fs));
        t.audio.clear();
        t.pitch.assign ((size_t) t.audio.getNumSamples(), 0.0f);
        const auto formant = [] (double hz)
        {
            const auto peak = [hz] (double f, double bw, double g) { const double d = (hz - f) / bw; return g / (1.0 + d * d); };
            return 0.05 + peak (700, 130, 1.0) + peak (1220, 150, 0.6) + peak (2600, 250, 0.25);
        };
        for (auto& n : notes)
        {
            double phase = 0;
            const int s0 = (int) std::lround (n.start * fs), s1 = juce::jmin (t.audio.getNumSamples(), (int) std::lround (n.end * fs));
            for (int i = s0; i < s1; ++i)
            {
                const double at = (i - s0) / fs, long_ = n.end - n.start;
                const double midi = n.midi + 0.01 * (n.vibrato * std::sin (juce::MathConstants<double>::twoPi * n.rate * at) + n.scoop * juce::jmax (0.0, 1.0 - at / 0.08));
                const double f0 = tn::midiToHz (midi);
                phase += juce::MathConstants<double>::twoPi * f0 / fs;
                double y = 0;
                for (int h = 1; h <= v.most && h * f0 < fs * 0.45 && h * f0 < 20000.0; ++h)
                    y += (h == 1 ? v.first : 1.0) * (h % 2 ? v.odd : 1.0) * (v.vowel ? formant (h * f0) : 1.0) * std::sin (h * phase) / std::pow (h, v.tilt);
                const double shape = juce::jmin (1.0, at / n.attack, (long_ - at) / 0.02) * (v.decay > 0 ? std::exp (-at / v.decay) : 1.0);
                t.audio.setSample (0, i, (float) (0.3 * y * shape));
                t.pitch[(size_t) i] = (float) midi;
            }
        }
        if (v.noise > 0) { juce::Random r (5); for (int i = 0; i < t.audio.getNumSamples(); ++i) t.audio.addSample (0, i, (float) (v.noise * (2.0 * r.nextDouble() - 1.0))); }
        return t;
    }

    inline void hiss (juce::AudioBuffer<float>& b, double fs, double start, double end, float level, double under)                // noise over `under` Hz
    {
        juce::Random r (7);
        double last = 0, out = 0;
        const double k = std::exp (-juce::MathConstants<double>::twoPi * under / fs);
        for (int i = (int) (start * fs); i < (int) (end * fs); ++i)
        {
            const double x = 2.0 * r.nextDouble() - 1.0;
            out = under > 0 ? k * (out + x - last) : x; last = x;
            const double at = i / fs, shape = juce::jmin (1.0, (at - start) / 0.01, (end - at) / 0.01);
            b.addSample (0, i, (float) (level * out * shape));
        }
    }

    struct Heard { tn::Detected all; std::vector<tn::Note> notes; };
    inline Heard hear (const juce::AudioBuffer<float>& b, double fs)
    {
        Heard h;
        tn::findNotes (tn::MonoSource::of (b.getReadPointer (0), b.getNumSamples()), fs, h.all, h.notes);
        return h;
    }

    /** Of the frames 30 ms or more inside a note: the middle error and the 95th in a hundred (cents), and those an octave or so out, or without a pitch (%). */
    struct Error { double middle = 0, most = 0, octave = 0, missed = 0, extra = 0; };
    inline Error against (const Take& t, const tn::Analysis& a)
    {
        std::vector<double> e;
        int voiced = 0, octave = 0, missed = 0, extra = 0, quiet = 0;
        const auto g = (juce::int64) (0.03 * a.sampleRate), all = (juce::int64) t.pitch.size();
        for (size_t i = 0; i < a.frames.size(); ++i)
        {
            const auto c = (juce::int64) i * a.hop + a.window / 2;
            const auto at = [&] (juce::int64 k) { return k >= 0 && k < all ? t.pitch[(size_t) k] : 0.0f; };
            const float f = at (c), l = at (c - g), r = at (c + g), m = a.frames[i].midi;
            if (f > 0 && l > 0 && r > 0 && std::abs (l - r) < 3)
            {
                ++voiced;
                if (m <= 0) ++missed; else if (std::abs (m - f) > 6) ++octave; else e.push_back (100.0 * std::abs (m - f));
            }
            else if (f == 0 && l == 0 && r == 0) { ++quiet; if (m > 0) ++extra; }
        }
        std::sort (e.begin(), e.end());
        Error x;
        if (! e.empty()) { x.middle = e[e.size() / 2]; x.most = e[e.size() * 95 / 100]; }
        x.octave = 100.0 * octave / juce::jmax (1, voiced); x.missed = 100.0 * missed / juce::jmax (1, voiced); x.extra = 100.0 * extra / juce::jmax (1, quiet);
        return x;
    }

    inline juce::String said (const Error& e) { return juce::String (e.middle, 2) + " cents in the middle, " + juce::String (e.most, 1) + " at most in 95 of 100; " + juce::String (e.octave, 1) + " % an octave out, " + juce::String (e.missed, 1) + " % missed"; }

    /** In the plug-in: what was found is read the next time, not looked for again. */
    inline void inTheEngine (te::Engine& engine, const juce::File& folder)
    {
        const auto file = findNotesPlugin();
        if (! file.exists()) { std::cout << "        (plug-in not built here)" << std::endl; return; }
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> types;
        vst3.findAllTypesForFile (types, file.getFullPathName());
        if (types.isEmpty()) { check (false, "Notes plug-in: loads"); return; }
        const auto desc = *types[0];
        engine.getPluginManager().knownPluginList.addType (desc);
        const auto dir = folder.getChildFile ("notes-detect"), kept = dir.getChildFile ("kept");
        dir.createDirectory();
        kept.deleteRecursively();
        setenv ("TONKORI_NOTES_KEPT", kept.getFullPathName().toRawUTF8(), 1);
        const double fs = 48000.0;
        const auto t = sing (fs, { { 0.2, 1.0, 57 }, { 1.1, 1.9, 60, 40 }, { 2.0, 2.8, 64 } }, 3.0);
        const auto wav = dir.getChildFile ("three notes.wav");
        writeWav (wav, t.audio, fs, 32);
        const auto open = [&] (const juce::String& name)
        {
            auto edit = newEdit (engine, dir, name, 1);
            auto clip = te::getAudioTracks (*edit)[0]->insertWaveClip ("three notes", wav, { { te::TimePosition(), te::TimePosition::fromSeconds (3.0) } }, false);
            clip->araPluginDescription = desc;
            clip->setTimeStretchMode (te::TimeStretcher::ara);
            clip->setupARA (true);
            std::vector<double> centres;
            for (int i = 0; i < 200 && centres.empty(); ++i)
            {
                notesfaults::wait (50);
                if (i % 4 == 3) for (auto& [id, s] : notesfaults::stored (*edit)) if (auto x = juce::parseXML (s)) for (auto* e : x->getChildWithTagNameIterator ("N")) centres.push_back (e->getDoubleAttribute ("c"));
            }
            return centres;
        };
        const auto first = open ("found");
        const auto files = kept.findChildFiles (juce::File::findFiles, false, "*.tknotes");
        const bool right = first.size() == 3 && std::abs (first[0] - 57.0) < 0.03 && std::abs (first[1] - 60.0) < 0.03 && std::abs (first[2] - 64.0) < 0.03;
        check (right && files.size() == 1, "In the note editor: three notes, each within 3 cents, and what was found is kept (" + juce::String (files.size()) + " file)");
        if (files.size() == 1)
        {
            // (to see that it is read: the file is told another pitch)
            tn::AnalysisStore store (kept);
            tn::Detected d; std::vector<tn::Note> n;
            const auto mark = files[0].getFileNameWithoutExtension();
            const bool read = store.load (mark, d, n) && n.size() == 3;
            if (read) { n[1].centre = 61.5; store.save (mark, d, n); }
            const auto again = open ("found again");
            check (read && again.size() == 3 && std::abs (again[1] - 61.5) < 1.0e-9, "And opened again, in another session, it is read from there, not looked for (" + juce::String (again.size() == 3 ? again[1] : 0.0, 2) + ")");
        }
        unsetenv ("TONKORI_NOTES_KEPT");
        kept.deleteRecursively();
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double fs = 48000.0;
        const std::vector<Sung> tune { { 0.10, 0.70, 57 }, { 0.85, 1.45, 60 }, { 1.60, 2.40, 64, 40 }, { 2.55, 3.05, 62.3 }, { 3.20, 4.20, 55, 80, 6.0, -300 }, { 4.20, 4.90, 67 }, { 4.90, 5.60, 60, 50, 5.0 } };

        // the pitch, at every rate
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            const auto t = sing (rate, tune, 5.8);
            const auto e = against (t, hear (t.audio, rate).all.analysis);
            check (e.middle < 0.3 && e.most < 3.0 && e.octave == 0 && e.missed == 0 && e.extra == 0, "Detector at " + juce::String (rate / 1000.0, 1) + " kHz: a voice with vibrato and a scoop, " + said (e));
        }
        for (double rate : { 44100.0, 192000.0 })
            for (bool pure : { false, true })
            {
                std::vector<Sung> up;
                for (int i = 0; i < 30; ++i) up.push_back ({ 0.1 + i * 0.4, 0.42 + i * 0.4, 21.0 + i * 3.0 });                 // A0 (27.5 Hz) to C8 (4186 Hz)
                const auto t = sing (rate, up, 12.2, { 1, 1, 0.0005, 1, pure ? 1 : 40, false });
                const auto e = against (t, hear (t.audio, rate).all.analysis);
                check (e.middle < 0.3 && e.most < 3.0 && e.octave == 0 && e.missed < 1.5, juce::String ("Detector: every pitch from 27.5 Hz to 4.2 kHz at ") + juce::String (rate / 1000.0, 1) + (pure ? " kHz, pure tones: " : " kHz, rich tones: ") + said (e));
            }

        // octaves
        {
            const auto weak = sing (fs, tune, 5.8, { 0.03, 1, 0.002 }), even = sing (fs, tune, 5.8, { 1, 0.2, 0.002 }), noisy = sing (fs, tune, 5.8, { 1, 1, 0.04 });
            const auto a = against (weak, hear (weak.audio, fs).all.analysis), b = against (even, hear (even.audio, fs).all.analysis), c = against (noisy, hear (noisy.audio, fs).all.analysis);
            check (a.octave == 0 && a.most < 3.0, "Detector: the fundamental 30 dB down, each note keeps its octave (" + said (a) + ")");
            check (b.octave == 0 && b.most < 3.0, "Detector: the even harmonics five times the odd ones, each note keeps its octave (" + said (b) + ")");
            check (c.octave == 0 && c.missed == 0 && c.most < 6.0 && c.extra < 1.0, "Detector: in noise 25 dB under it, " + said (c) + "; the noise is given no pitch (" + juce::String (c.extra, 1) + " %)");
            // every second beat of the voice a little different, for a third of a second: half the rate, and no new note
            auto rough = sing (fs, { { 0.1, 1.6, 57 } }, 1.7);
            const double f0 = tn::midiToHz (57.0);
            for (int i = (int) (0.6 * fs); i < (int) (0.93 * fs); ++i)
                rough.audio.applyGain (0, i, 1, (int) std::floor ((i / fs - 0.1) * f0) % 2 ? 0.55f : 1.0f);
            const auto h = hear (rough.audio, fs);
            const auto r = against (rough, h.all.analysis);
            check (h.notes.size() == 1 && r.octave == 0, "Detector: a voice that slips into half its rate for a moment is still one note (" + juce::String ((int) h.notes.size()) + ", " + said (r) + ")");
            // and leaps of an octave that are meant are kept
            const auto leap = sing (fs, { { 0.1, 0.5, 57 }, { 0.5, 0.9, 69 }, { 0.9, 1.3, 57 }, { 1.3, 1.6, 45 }, { 1.6, 2.0, 57 } }, 2.1);
            const auto l = hear (leap.audio, fs);
            bool right = l.notes.size() == 5;
            for (size_t i = 0; right && i < 5; ++i) right = std::abs (l.notes[i].centre - (double) std::array<int, 5> { 57, 69, 57, 45, 57 }[i]) < 0.05;
            check (right, "Detector: octaves that are sung are kept (" + juce::String ((int) l.notes.size()) + " notes)");
        }

        // notes: where they start, and what they are
        {
            const auto t = sing (fs, tune, 5.8);
            const auto h = hear (t.audio, fs);
            double late = 0, off = 0;
            for (size_t i = 0; i < juce::jmin (tune.size(), h.notes.size()); ++i) { late = juce::jmax (late, std::abs (h.notes[i].start - tune[i].start)); off = juce::jmax (off, std::abs (h.notes[i].centre - tune[i].midi)); }
            check (h.notes.size() == tune.size() && late < 0.010 && off < 0.025, "Notes of a voice: " + juce::String ((int) h.notes.size()) + " of " + juce::String ((int) tune.size()) + ", each start within "
                       + juce::String (late * 1000.0, 1) + " ms, each pitch within " + juce::String (off * 100.0, 1) + " cents (vibrato, a scoop of three semitones, two that touch)");
            // plucked: a sharp attack, over what still rings of the one before
            std::vector<Sung> plucked;
            for (int i = 0; i < 16; ++i) plucked.push_back ({ 0.10 + i * 0.23, 0.10 + i * 0.23 + 0.6, 45.0 + std::array<int, 8> { 0, 0, 3, 5, 7, 7, 10, 12 }[(size_t) i % 8], 0, 5.5, 0, 0.002 });
            for (auto& p : plucked) p.end = p.start + 0.23;
            const auto g = sing (fs, plucked, 4.2, { 1, 1, 0.0003, 1, 30, false, 0.25 });
            const auto q = hear (g.audio, fs);
            double worst = 0;
            for (size_t i = 0; i < juce::jmin (plucked.size(), q.notes.size()); ++i) worst = juce::jmax (worst, std::abs (q.notes[i].start - plucked[i].start));
            check (q.notes.size() == plucked.size() && worst < 0.005, "Notes of a plucked string, two of them the same pitch again: " + juce::String ((int) q.notes.size()) + " of 16, each start within " + juce::String (worst * 1000.0, 1) + " ms");
            // a slow glide up to a note, held: the note is what is held
            const auto s = sing (fs, { { 0.1, 1.1, 62.0, 0, 5.5, -400 } }, 1.2);
            const auto n = hear (s.audio, fs).notes;
            check (n.size() == 1 && std::abs (n[0].centre - 62.0) < 0.03, "A note scooped into from four semitones below is named by the pitch it holds (" + juce::String (n.empty() ? 0.0 : (n[0].centre - 62.0) * 100.0, 1) + " cents off)");
        }

        // what lies between
        {
            auto t = sing (fs, { { 0.2, 0.7, 57 }, { 0.9, 1.4, 60 }, { 2.0, 2.6, 62 } }, 3.2);
            hiss (t.audio, fs, 0.72, 0.88, 0.12f, 9000.0);                                       // an "s"
            hiss (t.audio, fs, 1.55, 1.85, 0.006f, 0.0);                                          // a breath
            const auto h = hear (t.audio, fs);
            const auto at = [&] (double time) { for (auto& s : h.all.spans) if (time >= s.start && time < s.end) return (int) s.kind; return -1; };
            using K = tn::Span::Kind;
            double from = 0, to = 0;
            for (auto& s : h.all.spans) if (s.kind == K::sibilant) { from = s.start; to = s.end; }
            check (at (0.8) == (int) K::sibilant && at (1.7) == (int) K::breath && at (2.9) == (int) K::silence && at (0.4) == (int) K::tone && at (2.3) == (int) K::tone && std::abs (from - 0.72) < 0.02 && std::abs (to - 0.88) < 0.03,
                   "What lies between the notes: an \"s\" (" + juce::String (from, 3) + " to " + juce::String (to, 3) + " s, sung from 0.720 to 0.880), a breath, silence");
            check (h.notes.size() == 3, "And none of it is a note (" + juce::String ((int) h.notes.size()) + " notes of 3)");
        }

        // the key, and what it is tuned to
        {
            struct Song { const char* name; int root; bool minor; std::vector<int> notes; };
            const std::vector<Song> songs { { "C major", 0, false, { 60, 62, 64, 65, 67, 69, 67, 64, 60, 67, 71, 72 } }, { "D minor", 2, true, { 62, 65, 69, 67, 65, 64, 62, 61, 62, 69, 70, 69, 62 } },
                                            { "E flat major", 3, false, { 63, 67, 70, 68, 67, 65, 63, 62, 63, 70, 72, 70, 63 } }, { "A minor", 9, true, { 57, 60, 64, 62, 60, 59, 57, 64, 65, 64, 60, 57 } },
                                            { "F sharp minor", 6, true, { 54, 57, 61, 59, 57, 56, 54, 61, 62, 61, 57, 54 } } };
            juce::StringArray wrong;
            for (auto& s : songs)
            {
                std::vector<Sung> n;
                for (size_t i = 0; i < s.notes.size(); ++i) n.push_back ({ 0.1 + 0.35 * (double) i, 0.42 + 0.35 * (double) i, (double) s.notes[i], 15 });
                const auto t = sing (fs, n, 0.6 + 0.35 * (double) n.size());
                const auto k = tn::findKey (hear (t.audio, fs).notes);
                if (k.root != s.root || k.minor != s.minor || std::abs (k.reference - 440.0) > 1.0) wrong.add (juce::String (s.name) + " heard as " + tn::noteName (60 + k.root) + (k.minor ? " minor" : " major") + " at " + juce::String (k.reference, 1));
            }
            check (wrong.isEmpty(), "Key: five tunes, each in its own (" + (wrong.isEmpty() ? juce::String ("all right") : wrong.joinIntoString ("; ")) + ")");
            std::vector<Sung> low;
            const double down = 12.0 * std::log2 (432.0 / 440.0);
            for (int i = 0; i < 9; ++i) low.push_back ({ 0.1 + 0.4 * i, 0.45 + 0.4 * i, down + std::array<int, 9> { 57, 59, 61, 62, 64, 66, 68, 69, 57 }[(size_t) i] });
            const auto t = sing (fs, low, 3.9);
            const auto k = tn::findKey (hear (t.audio, fs).notes);
            check (std::abs (k.reference - 432.0) < 1.0 && k.root == 9 && ! k.minor, "Tuning: a take tuned to 432 Hz reads " + juce::String (k.reference, 1) + ", in A major all the same");
        }

        // what is made of it: a note moved is where it was put, one without its vibrato is still, and a drift is told from a vibrato
        {
            const auto level = [&] (const juce::AudioBuffer<float>& b, double t0, double t1, double midi)              // the middle error, and nine in ten (cents)
            {
                tn::Detected d;
                tn::detect (tn::MonoSource::of (b.getReadPointer (0), b.getNumSamples()), fs, d);
                std::vector<double> e;
                for (size_t i = 0; i < d.analysis.frames.size(); ++i)
                    if (const double t = d.analysis.frameTime ((int) i); t > t0 && t < t1 && d.analysis.frames[i].midi > 0) e.push_back (100.0 * std::abs (d.analysis.frames[i].midi - midi));
                std::sort (e.begin(), e.end());
                return e.empty() ? std::pair<double, double> { 1000.0, 1000.0 } : std::pair<double, double> { e[e.size() / 2], e[e.size() * 9 / 10] };
            };
            const auto t = sing (fs, { { 0.2, 2.2, 57, 50 } }, 2.4);
            auto h = hear (t.audio, fs);
            if (h.notes.size() != 1) check (false, "The note to be moved is one note");
            else
            {
                h.notes[0].modulationAmount = 0;
                const auto still = level (tn::render (t.audio, fs, h.all.analysis, h.notes), 0.4, 2.0, 57.0);
                check (still.first < 3.0 && still.second < 6.0, "A vibrato of 50 cents taken out leaves " + juce::String (still.first, 1) + " cents (nine in ten under " + juce::String (still.second, 1) + ")");
                h.notes[0].pitchOffset = 3.0;
                const auto up = level (tn::render (t.audio, fs, h.all.analysis, h.notes), 0.4, 2.0, 60.0);
                check (up.first < 3.0, "And moved up three semitones it is there within " + juce::String (up.first, 1) + " cents");
            }
            // a note that rises a semitone and a half over its length, with a vibrato: the slow line is the rise, whole, to its ends
            tn::Analysis a;
            a.fine = true;
            tn::Note n;
            n.firstFrame = 0; n.lastFrame = 299; n.centre = 60.75;
            for (int i = 0; i < 300; ++i) { tn::PitchFrame f; f.midi = (float) (60.0 + 1.5 * i / 299.0 + 0.5 * std::sin (juce::MathConstants<double>::twoPi * 5.7 * a.frameTime (i) + 1.0)); f.confidence = 1; a.frames.push_back (f); }
            std::vector<float> drift, vibrato;
            tn::decompose (a, n, drift, vibrato);
            double worst = 0, most = 0;
            for (int i = 0; i < 300; ++i) { worst = juce::jmax (worst, std::abs (n.centre + drift[(size_t) i] - (60.0 + 1.5 * i / 299.0))); most = juce::jmax (most, (double) std::abs (vibrato[(size_t) i])); }
            check (worst < 0.04 && std::abs (most - 0.5) < 0.05, "A rise with a vibrato on it: the rise is found within " + juce::String (worst * 100.0, 1) + " cents from end to end, the vibrato is " + juce::String (most * 100.0, 0) + " of 50");
        }

        // kept for the next time
        {
            const auto t = sing (fs, tune, 5.8);
            const auto src = tn::MonoSource::of (t.audio.getReadPointer (0), t.audio.getNumSamples());
            const auto h = hear (t.audio, fs);
            const auto folder = dir.getChildFile ("kept analyses");
            folder.deleteRecursively();
            tn::AnalysisStore store (folder);
            juce::String mark, again, other, rate;
            tn::AnalysisStore::markOf (src, fs, mark);
            tn::AnalysisStore::markOf (src, fs, again);
            tn::AnalysisStore::markOf (src, 44100.0, rate);
            auto changed = t.audio;
            changed.addSample (0, 100000, 0.001f);
            tn::AnalysisStore::markOf (tn::MonoSource::of (changed.getReadPointer (0), changed.getNumSamples()), fs, other);
            tn::Detected d; std::vector<tn::Note> n;
            const bool none = ! store.load (mark, d, n), saved = store.save (mark, h.all, h.notes), loaded = store.load (mark, d, n);
            bool same = loaded && d.analysis.frames.size() == h.all.analysis.frames.size() && d.attacks.size() == h.all.attacks.size() && d.spans.size() == h.all.spans.size() && n.size() == h.notes.size();
            for (size_t i = 0; same && i < n.size(); ++i) same = n[i].start == h.notes[i].start && n[i].end == h.notes[i].end && n[i].centre == h.notes[i].centre && n[i].firstFrame == h.notes[i].firstFrame && n[i].lastFrame == h.notes[i].lastFrame;
            for (size_t i = 0; same && i < d.analysis.frames.size(); ++i) same = d.analysis.frames[i].midi == h.all.analysis.frames[i].midi && d.analysis.frames[i].levelDb == h.all.analysis.frames[i].levelDb;
            check (none && saved && same && mark == again && mark != other && mark != rate && ! store.load (other, d, n), "Kept: opened again it is read, all the same; a recording changed by one sample, or at another rate, is another");
            // a file cut short is not believed
            const auto file = store.fileOf (mark);
            juce::MemoryBlock all;
            file.loadFileAsData (all);
            file.replaceWithData (all.getData(), all.getSize() / 2);
            check (! store.load (mark, d, n), "Kept: a file cut short is not believed; it is listened to again");
            // an hour's worth opens at once
            tn::Detected hour;
            hour.analysis.sampleRate = fs; hour.analysis.numSamples = (juce::int64) (3600.0 * fs);
            hour.analysis.frames.resize (675000);
            std::vector<tn::Note> many (12000);
            store.save ("hour", hour, many);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const bool open = store.load ("hour", d, n);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            check (open && n.size() == 12000 && ms < 1000.0, "Kept: what was found in an hour is read in " + juce::String (ms, 0) + " ms");
            tn::AnalysisStore small (folder, 1000000);
            small.save (mark, h.all, h.notes);
            check (! small.fileOf ("hour").exists() && small.fileOf (mark).existsAsFile(), "Kept: over its size, the folder lets go of what was not opened for longest");
            folder.deleteRecursively();
        }

        // shared between threads it is the same, and the first notes are there before the rest
        {
            const auto t = sing (fs, tune, 5.8);
            juce::AudioBuffer<float> longer (1, t.audio.getNumSamples() * 6);
            for (int i = 0; i < 6; ++i) longer.copyFrom (0, i * t.audio.getNumSamples(), t.audio, 0, 0, t.audio.getNumSamples());
            const auto src = tn::MonoSource::of (longer.getReadPointer (0), longer.getNumSamples());
            tonkori::Crew crew (4);
            tn::Detected one, four; std::vector<tn::Note> a, b;
            std::vector<int> heard;
            tn::findNotes (src, fs, one, a);
            tn::findNotes (src, fs, four, b, {}, &crew, [&] (int n) { heard.push_back (n); });
            bool same = one.analysis.frames.size() == four.analysis.frames.size() && a.size() == b.size() && one.attacks.size() == four.attacks.size();
            for (size_t i = 0; same && i < one.analysis.frames.size(); ++i) same = one.analysis.frames[i].midi == four.analysis.frames[i].midi;
            for (size_t i = 0; same && i < a.size(); ++i) same = a[i].start == b[i].start && a[i].centre == b[i].centre;
            check (same && a.size() == 42, "Four threads find what one finds, to the bit (" + juce::String ((int) a.size()) + " notes)");
            check (heard.size() > 5 && heard.front() < 700 && std::is_sorted (heard.begin(), heard.end()) && heard.back() == (int) four.analysis.frames.size(), "It says how far it has come: the first " + juce::String (heard.empty() ? 0 : heard.front()) + " of "
                       + juce::String ((int) four.analysis.frames.size()) + " frames, then on to the last");
            int asked = 0;
            tn::Detected none; std::vector<tn::Note> c;
            check (! tn::findNotes (src, fs, none, c, [&] { return ++asked < 4; }) && asked < 12, "And it stops when it is told to");
        }
        inTheEngine (engine, dir);
    }
}
