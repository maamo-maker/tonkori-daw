// Included by EngineSelfTest.cpp, after NotesDetectTests.inc. The note bench: --note-bench [folder of recordings]. What the note
// editor's detector and its render do to sounds whose every pitch, attack and formant is known, in figures; and how fast it is, and how
// steady, on real recordings (which stay where they are: nothing of them is printed but numbers).

namespace notebench
{
    using namespace notesdetect;
    using polytest::levelAt;

    /** How far the magnitudes of `a` are from those of `b` between two times, after their levels are matched: the energy of what
        differs, in dB of b's. */
    inline double unlike (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double fs, double t0, double t1)
    {
        constexpr int size = 2048;
        tonkori::acoustics::Fft fft (size);
        std::vector<double> x (size), y (size);
        std::vector<tonkori::acoustics::cd> p (size / 2 + 1), q (size / 2 + 1);
        std::vector<double> u, v;
        for (int at = (int) (t0 * fs); at + size < (int) (t1 * fs) && at + size < juce::jmin (a.getNumSamples(), b.getNumSamples()); at += size / 4)
        {
            for (int i = 0; i < size; ++i) { const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * i / size); x[(size_t) i] = w * a.getSample (0, at + i); y[(size_t) i] = w * b.getSample (0, at + i); }
            fft.forward (x.data(), p.data()); fft.forward (y.data(), q.data());
            for (int k = 2; k < size / 2; ++k) { u.push_back (std::abs (p[(size_t) k])); v.push_back (std::abs (q[(size_t) k])); }
        }
        double uv = 0, uu = 0, vv = 0;
        for (size_t i = 0; i < u.size(); ++i) { uv += u[i] * v[i]; uu += u[i] * u[i]; vv += v[i] * v[i]; }
        const double g = uu > 0 ? uv / uu : 0.0;
        double d = 0;
        for (size_t i = 0; i < u.size(); ++i) d += juce::square (g * u[i] - v[i]);
        return 10.0 * std::log10 (d / juce::jmax (1.0e-30, vv) + 1.0e-12);
    }

    /** The harmonics of a held note against those of the same voice sung there: the mean and the most they differ by up to 5 kHz (dB). */
    inline std::pair<double, double> formants (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double fs, double t0, double t1, double hz)
    {
        std::vector<double> d;
        for (int h = 1; h * hz < 5000.0; ++h)
        {
            const auto level = [&] (const juce::AudioBuffer<float>& s)
            {
                // the strongest near it, a few cents either way
                double most = -200;
                for (double c = -12; c <= 12; c += 1.5) most = juce::jmax (most, levelAt (s, fs, h * hz * std::pow (2.0, c / 1200.0), t0, t1));
                return most;
            };
            d.push_back (level (a) - level (b));
        }
        auto s = d;
        std::sort (s.begin(), s.end());
        const double mid = s.empty() ? 0.0 : s[s.size() / 2];
        double sum = 0, worst = 0;
        for (double v : d) { sum += std::abs (v - mid); worst = juce::jmax (worst, std::abs (v - mid)); }
        return { sum / juce::jmax ((size_t) 1, d.size()), worst };
    }

    inline double atRest (const juce::AudioBuffer<float>& b, double fs, double t0, double t1, double midi)         // the middle distance from a pitch (cents)
    {
        tn::Detected d;
        tn::detect (tn::MonoSource::of (b.getReadPointer (0), b.getNumSamples()), fs, d);
        std::vector<double> e;
        for (size_t i = 0; i < d.analysis.frames.size(); ++i)
            if (const double t = d.analysis.frameTime ((int) i); t > t0 && t < t1 && d.analysis.frames[i].midi > 0) e.push_back (100.0 * std::abs (d.analysis.frames[i].midi - midi));
        if (e.empty()) return -1;
        std::sort (e.begin(), e.end());
        return e[e.size() * 9 / 10];
    }

    inline void known()
    {
        const double fs = 48000.0;
        const auto f = [] (double x, int n = 1) { return juce::String (x, n).paddedLeft (' ', 8); };
        const std::vector<Sung> tune { { 0.10, 0.70, 57 }, { 0.85, 1.45, 60 }, { 1.60, 2.40, 64, 40 }, { 2.55, 3.05, 62.3 }, { 3.20, 4.20, 55, 80, 6.0, -300 }, { 4.20, 4.90, 67 }, { 4.90, 5.60, 60, 50, 5.0 } };
        std::cout << "PITCH, frame by frame (cents: the middle error, and what 95 in 100 are under)          before             now\n";
        const auto row = [&] (const juce::String& what, const Take& t, double rate)
        {
            const auto a = against (t, tn::trackPitch (t.audio.getReadPointer (0), t.audio.getNumSamples(), rate)), b = against (t, hear (t.audio, rate).all.analysis);
            std::cout << "  " << what.paddedRight (' ', 56) << f (a.middle, 2) << f (a.most) << "   " << f (b.middle, 2) << f (b.most) << "   octave out " << f (a.octave) << " %" << f (b.octave) << " %   missed " << f (a.missed) << " %" << f (b.missed) << " %" << std::endl;
        };
        for (double rate : { 44100.0, 96000.0, 192000.0 }) row ("a voice, " + juce::String (rate / 1000.0, 1) + " kHz", sing (rate, tune, 5.8), rate);
        row ("its fundamental 30 dB down", sing (fs, tune, 5.8, { 0.03, 1, 0.002 }), fs);
        row ("its even harmonics five times the odd ones", sing (fs, tune, 5.8, { 1, 0.2, 0.002 }), fs);
        row ("in noise 25 dB under it", sing (fs, tune, 5.8, { 1, 1, 0.04 }), fs);
        std::vector<Sung> up;
        for (int i = 0; i < 30; ++i) up.push_back ({ 0.1 + i * 0.4, 0.42 + i * 0.4, 21.0 + i * 3.0 });
        for (double rate : { 48000.0, 192000.0 }) row ("27.5 Hz to 4.2 kHz, " + juce::String (rate / 1000.0, 1) + " kHz", sing (rate, up, 12.2, { 1, 1, 0.0005, 1, 40, false }), rate);

        std::cout << "NOTES                                                                              before             now\n";
        const auto notes = [&] (const juce::String& what, const std::vector<Sung>& sung, const Take& t)
        {
            const auto judge = [&] (const std::vector<tn::Note>& n)
            {
                double late = 0, off = 0;
                for (auto& s : sung)
                {
                    double nearest = 1.0; const tn::Note* it = nullptr;
                    for (auto& x : n) if (std::abs (x.start - s.start) < nearest) { nearest = std::abs (x.start - s.start); it = &x; }
                    late = juce::jmax (late, nearest); if (it != nullptr) off = juce::jmax (off, std::abs (it->centre - s.midi) * 100.0);
                }
                return juce::String ((int) n.size()) + " of " + juce::String ((int) sung.size()) + ", start " + juce::String (late * 1000.0, 1) + " ms, pitch " + juce::String (off, 1) + " ct";
            };
            std::cout << "  " << what.paddedRight (' ', 56) << judge (tn::segment (tn::trackPitch (t.audio.getReadPointer (0), t.audio.getNumSamples(), fs))) << "   |   " << judge (hear (t.audio, fs).notes) << std::endl;
        };
        notes ("a voice (the worst of its notes)", tune, sing (fs, tune, 5.8));
        std::vector<Sung> plucked;
        for (int i = 0; i < 16; ++i) plucked.push_back ({ 0.10 + i * 0.23, 0.33 + i * 0.23, 45.0 + std::array<int, 8> { 0, 0, 3, 5, 7, 7, 10, 12 }[(size_t) i % 8], 0, 5.5, 0, 0.002 });
        notes ("a plucked string", plucked, sing (fs, plucked, 4.2, { 1, 1, 0.0003, 1, 30, false, 0.25 }));

        std::cout << "THE SOUND, against the same voice sung there\n";
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        for (double by : { 3.0, -3.0, 7.0, -7.0 })
            for (double midi : { 48.0, 57.0, 69.0 })
            {
                const Sound rich { 1, 1, 0, 1, 90 };
                const auto t = sing (fs, { { 0.2, 2.2, midi, 25, 5.2 } }, 2.4, rich), want = sing (fs, { { 0.2, 2.2, midi + by, 25, 5.2 } }, 2.4, rich);
                auto h = hear (t.audio, fs);
                if (h.notes.size() != 1) { std::cout << "  (not one note)" << std::endl; continue; }
                h.notes[0].pitchOffset = by;
                const auto out = tn::render (t.audio, fs, h.all.analysis, h.notes);
                const auto e = formants (out, want.audio, fs, 0.5, 1.9, tn::midiToHz (midi + by));
                std::cout << "  " << (tn::noteName (midi) + (by > 0 ? " up " : " down ") + juce::String (std::abs (by), 0) + " semitones").paddedRight (' ', 56) << "what differs " << f (unlike (out, want.audio, fs, 0.4, 2.0)) << " dB   harmonics " << f (e.first) << " dB, at most " << f (e.second) << std::endl;
            }
        for (double midi : { 48.0, 57.0, 69.0 })
        {
            const auto t = sing (fs, { { 0.2, 2.2, midi, 50, 5.5 } }, 2.4);
            const auto left = [&] (const tn::Analysis& a, std::vector<tn::Note> n) { for (auto& x : n) { x.modulationAmount = 0; } return n.size() == 1 ? atRest (tn::render (t.audio, fs, a, n), fs, 0.4, 2.0, midi) : -1.0; };
            const auto old = tn::trackPitch (t.audio.getReadPointer (0), t.audio.getNumSamples(), fs);
            const auto h = hear (t.audio, fs);
            std::cout << "  " << (tn::noteName (midi) + ": vibrato of 50 cents taken out").paddedRight (' ', 56) << "left (nine in ten under) " << f (left (old, tn::segment (old))) << " cents before, " << f (left (h.all.analysis, h.notes)) << " now" << std::endl;
        }
        std::cout << "  (" << juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) * 0.001, 1) << " s for 18 notes of 2 s)" << std::endl;
    }

    inline void recordings (const juce::File& folder)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::cout << "RECORDINGS (a leap: over six semitones from one frame to the next)\n";
        for (auto& file : folder.findChildFiles (juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac"))
        {
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
            if (r == nullptr) continue;
            const double fs = r->sampleRate;
            juce::AudioBuffer<float> all ((int) r->numChannels, (int) r->lengthInSamples), b (1, (int) r->lengthInSamples);
            r->read (&all, 0, all.getNumSamples(), 0, true, true);
            b.clear();
            for (int c = 0; c < all.getNumChannels(); ++c) b.addFrom (0, 0, all, c, 0, all.getNumSamples(), 1.0f / (float) all.getNumChannels());
            const auto src = tn::MonoSource::of (b.getReadPointer (0), b.getNumSamples());
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            const auto old = tn::trackPitch (b.getReadPointer (0), b.getNumSamples(), fs);
            const auto on = tn::segment (old);
            const auto t1 = juce::Time::getMillisecondCounterHiRes();
            tonkori::Crew crew;
            Heard h;
            double first = 0;
            tn::findNotes (src, fs, h.all, h.notes, {}, &crew, [&] (int) { if (first == 0) first = juce::Time::getMillisecondCounterHiRes() - t1; });
            const auto t2 = juce::Time::getMillisecondCounterHiRes();
            const auto leaps = [] (const tn::Analysis& a) { int n = 0; for (size_t i = 1; i < a.frames.size(); ++i) n += a.frames[i].midi > 0 && a.frames[i - 1].midi > 0 && std::abs (a.frames[i].midi - a.frames[i - 1].midi) > 6; return n; };
            const double s = b.getNumSamples() / fs;
            const auto k = tn::findKey (h.notes);
            std::cout << "  " << file.getFileNameWithoutExtension().paddedRight (' ', 24) << juce::String (s, 0).paddedLeft (' ', 5) << " s   leaps " << leaps (old) << " -> " << leaps (h.all.analysis) << "   notes " << (int) on.size() << " -> " << (int) h.notes.size()
                      << "   in " << juce::String ((t1 - t0) * 0.001, 1) << " s -> " << juce::String ((t2 - t1) * 0.001, 1) << " s (the first after " << juce::String (first * 0.001, 2) << ")   " << tn::noteName (60 + juce::jmax (0, k.root)).dropLastCharacters (1) << (k.minor ? " minor" : " major")
                      << ", A at " << juce::String (k.reference, 1) << std::endl;
        }
    }

    inline int run (const juce::StringArray& args, int i)
    {
        known();
        if (i + 1 < args.size() && ! args[i + 1].startsWith ("--")) recordings (juce::File::getCurrentWorkingDirectory().getChildFile (args[i + 1]));
        return 0;
    }
}
