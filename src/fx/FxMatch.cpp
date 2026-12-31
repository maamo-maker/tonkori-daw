#include "Fx64.h"
#include "FxPanels.h"
#include "FxProcessors.h"
#include "SpaceDsp.h"

/*  Match EQ (the suite's last), in 64-bit float.

    It gives one sound the tonal balance of another. Two long-term spectra are taken: the reference (from an
    audio file, or from what arrives at the key input while it plays) and the source (what passes through the
    plug-in). The correction is the reference minus the source in decibels: centred, so it changes the colour
    and not the level; smoothed over a fraction of an octave; scaled by Amount; kept within a range; and let go
    below and above two limits.

    The correction is applied by a minimum-phase filter (made from the curve by the cepstral method), convolved
    with no latency in double precision. A new filter comes in over 30 ms beside the old one, so turning a knob
    never clicks. With nothing to correct the plug-in is not in the path at all. */

namespace tonkori::fx
{
    namespace match
    {
        using acoustics::cd;
        constexpr double pi = 3.14159265358979323846;

        //==============================================================================
        // The spectra are kept on one grid whatever the sample rate: 24 points to the octave, 10 Hz to 40 kHz.
        constexpr int perOctave = 24, gridSize = 288;
        constexpr double gridLow = 10.0;
        inline double gridHz (int i) noexcept          { return gridLow * std::pow (2.0, (double) i / perOctave); }
        inline double gridPos (double hz) noexcept     { return std::log2 (juce::jmax (1.0e-3, hz) / gridLow) * perOctave; }

        /** A long-term spectrum: mean power in dB at each grid point, for how long it was heard, and up to where it says anything. */
        struct Spectrum
        {
            std::vector<float> db;
            double seconds = 0.0, topHz = 0.0;
            juce::String name;
            bool valid() const noexcept { return (int) db.size() == gridSize && seconds > 0.0; }
        };

        /** A curve on the grid, read at any frequency. */
        template <typename V>
        inline double valueAt (const V& curve, double hz) noexcept
        {
            const double x = gridPos (hz);
            if (x <= 0.0) return (double) curve.front();
            if (x >= (double) (gridSize - 1)) return (double) curve.back();
            const int i = (int) x;
            const double t = x - (double) i;
            return (double) curve[(size_t) i] + t * ((double) curve[(size_t) i + 1] - (double) curve[(size_t) i]);
        }

        //==============================================================================
        /** Adds up the power spectrum of what it is fed: Hann frames, half overlapped, about 3 Hz to a bin.
            push() is for the audio thread (no allocation, never waits); snapshot() is for any other. */
        class Averager
        {
        public:
            void prepare (double rate)
            {
                size = 16384;
                while ((double) size < 16384.0 * rate / 50000.0) size *= 2;
                fft = std::make_unique<acoustics::Fft> (size);
                window.resize ((size_t) size);
                for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * pi * (double) i / (double) size);
                for (auto& r : ring) r.assign ((size_t) size, 0.0);
                work.assign ((size_t) size, 0.0);
                bins.assign ((size_t) size / 2 + 1, cd());
                framePower.assign ((size_t) size / 2 + 1, 0.0);
                power.assign ((size_t) size / 2 + 1, 0.0);
                {
                    const juce::SpinLock::ScopedLockType sl (lock);
                    shared = power;
                }
                clear();
            }

            bool prepared() const noexcept { return fft != nullptr; }
            int fftSize() const noexcept   { return size; }

            /** Forgets what it heard (audio thread, or with no audio running). */
            void clear() noexcept
            {
                std::fill (power.begin(), power.end(), 0.0);
                for (auto& r : ring) std::fill (r.begin(), r.end(), 0.0);
                frames = 0; pos = 0; sinceFrame = 0; halves = 0;
                sharedFrames.store (0);
            }

            void push (const double* l, const double* r, int n) noexcept
            {
                if (fft == nullptr) return;
                for (int i = 0; i < n; ++i)
                {
                    ring[0][(size_t) pos] = l[i];
                    ring[1][(size_t) pos] = r != nullptr ? r[i] : 0.0;
                    pos = (pos + 1) & (size - 1);
                    if (++sinceFrame >= size / 2)
                    {
                        sinceFrame = 0;
                        if (++halves >= 2) frame (r != nullptr);          // the ring is full from the second half on
                    }
                }
            }

            /** What it has heard so far: the summed power per bin, and of how many frames. */
            int snapshot (std::vector<double>& into) const
            {
                const juce::SpinLock::ScopedLockType sl (lock);
                into = shared;
                return sharedFrames.load();
            }

        private:
            int size = 0, pos = 0, sinceFrame = 0, halves = 0, frames = 0;
            std::unique_ptr<acoustics::Fft> fft;
            std::vector<double> window, work, framePower, power, shared;
            std::array<std::vector<double>, 2> ring;
            std::vector<cd> bins;
            mutable juce::SpinLock lock;
            std::atomic<int> sharedFrames { 0 };

            void frame (bool stereo) noexcept
            {
                const int K = size / 2;
                double total = 0.0;
                for (int c = 0; c < (stereo ? 2 : 1); ++c)
                {
                    const auto& r = ring[(size_t) c];
                    for (int i = 0; i < size; ++i) work[(size_t) i] = r[(size_t) ((pos + i) & (size - 1))] * window[(size_t) i];
                    fft->forward (work.data(), bins.data());
                    for (int k = 0; k <= K; ++k)
                    {
                        const double p = std::norm (bins[(size_t) k]);
                        if (c == 0) framePower[(size_t) k] = p; else framePower[(size_t) k] += p;
                        total += p;
                    }
                }
                if (total < (double) size * (double) size * 1.0e-13) return;       // silence (under about -120 dB) says nothing and is not counted
                for (int k = 0; k <= K; ++k) power[(size_t) k] += framePower[(size_t) k];
                ++frames;
                if (lock.tryEnter())
                {
                    std::copy (power.begin(), power.end(), shared.begin());
                    sharedFrames.store (frames);
                    lock.exit();
                }
            }
        };

        /** Summed bin powers, onto the grid in dB. A grid point takes the mean of the bins in its twenty-fourth of an
            octave; where that is narrower than a bin (the low end), the value between the two bins around it. */
        inline Spectrum toGrid (const std::vector<double>& power, int frames, int fftSize, double rate)
        {
            Spectrum s;
            if (frames <= 0 || fftSize <= 0 || (int) power.size() < fftSize / 2 + 1) return s;
            s.db.resize ((size_t) gridSize);
            const double binHz = rate / (double) fftSize, half = std::pow (2.0, 0.5 / perOctave);
            const int top = fftSize / 2;
            float last = -300.0f;
            for (int i = 0; i < gridSize; ++i)
            {
                const double f = gridHz (i);
                if (f > rate * 0.5) { s.db[(size_t) i] = last; continue; }          // above this rate's top: held
                const int a = (int) std::ceil (f / half / binHz), b = juce::jmin (top, (int) std::floor (f * half / binHz));
                double p = 0.0;
                if (b >= a)
                {
                    for (int k = a; k <= b; ++k) p += power[(size_t) k];
                    p /= (double) (b - a + 1);
                }
                else
                {
                    const double x = f / binHz;
                    const int k = juce::jmin (top - 1, (int) x);
                    p = power[(size_t) k] + (x - (double) k) * (power[(size_t) k + 1] - power[(size_t) k]);
                }
                last = (float) (10.0 * std::log10 (p / (double) frames + 1.0e-30));
                s.db[(size_t) i] = last;
            }
            s.seconds = (double) frames * (double) (fftSize / 2) / rate;
            s.topHz = rate * 0.5;
            return s;
        }

        /** The long-term spectrum of an audio file (its first twenty minutes). */
        inline Spectrum analyseFile (const juce::File& file, juce::String& error, const std::function<bool()>& stop = {})
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
            if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
            {
                error = "Could not read " + file.getFileName();
                return {};
            }
            Averager a;
            a.prepare (reader->sampleRate);
            const int block = 16384, chans = juce::jmin (2, (int) reader->numChannels);
            juce::AudioBuffer<float> buf (chans, block);
            std::vector<double> l ((size_t) block), r ((size_t) block);
            const auto total = juce::jmin (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 1200.0));
            for (juce::int64 at = 0; at < total; at += block)
            {
                if (stop && stop()) return {};
                const int n = (int) juce::jmin ((juce::int64) block, total - at);
                reader->read (&buf, 0, n, at, true, chans > 1);
                for (int i = 0; i < n; ++i)
                {
                    l[(size_t) i] = buf.getSample (0, i);
                    if (chans > 1) r[(size_t) i] = buf.getSample (1, i);
                }
                a.push (l.data(), chans > 1 ? r.data() : nullptr, n);
            }
            std::vector<double> p;
            const int frames = a.snapshot (p);
            auto s = toGrid (p, frames, a.fftSize(), reader->sampleRate);
            if (! s.valid()) error = file.getFileName() + " is too short or too quiet to take a spectrum from";
            s.name = file.getFileName();
            return s;
        }

        //==============================================================================
        struct Settings
        {
            double amount = 1.0, smoothOct = 1.0 / 3.0, rangeDb = 12.0, lowHz = 30.0, highHz = 18000.0;
        };

        /** The correction in dB at each grid point: reference minus source, smoothed, centred, scaled by the amount,
            kept within the range, and let go outside the limits. All zero without both spectra. */
        inline std::vector<double> curve (const Spectrum& ref, const Spectrum& src, const Settings& s)
        {
            std::vector<double> out ((size_t) gridSize, 0.0);
            if (! ref.valid() || ! src.valid() || s.amount <= 0.0) return out;
            const double top = juce::jmin (ref.topHz, src.topHz) * 0.9;            // neither spectrum says anything above its own top
            const double lo = juce::jlimit (gridHz (0), 2000.0, s.lowHz);
            const double hi = juce::jlimit (lo * 2.0, gridHz (gridSize - 1), juce::jmin (s.highHz, top));
            const int iLo = juce::jlimit (0, gridSize - 1, (int) std::ceil (gridPos (lo)));
            const int iHi = juce::jlimit (iLo, gridSize - 1, (int) std::floor (gridPos (hi)));

            std::vector<double> d ((size_t) gridSize);
            for (int i = 0; i < gridSize; ++i) d[(size_t) i] = (double) ref.db[(size_t) i] - (double) src.db[(size_t) i];
            // beyond a limit the difference is held at its value there, so the smoothing near a limit is not pulled by what lies past it
            for (int i = 0; i < iLo; ++i) d[(size_t) i] = d[(size_t) iLo];
            for (int i = iHi + 1; i < gridSize; ++i) d[(size_t) i] = d[(size_t) iHi];

            // smoothing: a bell as wide (at half height) as asked, in octaves
            const double sigma = juce::jmax (0.3, s.smoothOct * perOctave / 2.355);
            const int reach = (int) std::ceil (sigma * 3.0);
            std::vector<double> sm ((size_t) gridSize);
            for (int i = 0; i < gridSize; ++i)
            {
                double acc = 0.0, wsum = 0.0;
                for (int k = -reach; k <= reach; ++k)
                {
                    const double w = std::exp (-0.5 * (double) (k * k) / (sigma * sigma));
                    acc += w * d[(size_t) juce::jlimit (0, gridSize - 1, i + k)];
                    wsum += w;
                }
                sm[(size_t) i] = acc / wsum;
            }

            // centred between the limits: a match changes the colour, not the level
            double mean = 0.0;
            for (int i = iLo; i <= iHi; ++i) mean += sm[(size_t) i];
            mean /= (double) (iHi - iLo + 1);

            const double R = juce::jmax (0.5, s.rangeDb), knee = 0.7 * R;
            auto edge = [] (double octavesOut) { return octavesOut >= 0.5 ? 0.0 : 0.5 + 0.5 * std::cos (pi * octavesOut / 0.5); };
            for (int i = 0; i < gridSize; ++i)
            {
                double x = (sm[(size_t) i] - mean) * s.amount;
                const double m = std::abs (x);
                if (m > knee) x = std::copysign (knee + (R - knee) * std::tanh ((m - knee) / (R - knee)), x);   // bends towards the range, never past it
                const double f = gridHz (i);
                if (f < lo)      x *= edge (std::log2 (lo / f));
                else if (f > hi) x *= edge (std::log2 (f / hi));
                out[(size_t) i] = x;
            }
            return out;
        }

        inline int tapsFor (double rate) noexcept
        {
            int t = 8192;
            while ((double) t < 8192.0 * rate / 50000.0 && t < 65536) t *= 2;
            return t;
        }

        /** The minimum-phase impulse response whose magnitude is a curve in dB on the grid (the cepstral method: the
            cepstrum of the log magnitude, its causal half doubled, back through the exponential). */
        inline std::vector<double> minimumPhase (const std::vector<double>& curveDb, double rate, int taps)
        {
            const int M = taps * 4, K = M / 2;
            acoustics::Fft fft (M);
            std::vector<cd> spec ((size_t) K + 1);
            std::vector<double> time ((size_t) M);
            const double toNepers = std::log (10.0) / 20.0;
            for (int k = 0; k <= K; ++k) spec[(size_t) k] = cd (valueAt (curveDb, (double) k * rate / (double) M) * toNepers, 0.0);
            fft.inverse (spec.data(), time.data());                    // the real cepstrum (even in time)
            for (int n = 1; n < K; ++n) time[(size_t) n] *= 2.0;
            for (int n = K + 1; n < M; ++n) time[(size_t) n] = 0.0;
            fft.forward (time.data(), spec.data());                    // the log of the minimum-phase spectrum
            for (int k = 0; k <= K; ++k) spec[(size_t) k] = std::exp (spec[(size_t) k]);
            fft.inverse (spec.data(), time.data());
            std::vector<double> ir (time.begin(), time.begin() + taps);
            const int fadeFrom = taps * 3 / 4;                          // what is left out there is far down; it ends without a step
            for (int n = fadeFrom; n < taps; ++n) ir[(size_t) n] *= 0.5 + 0.5 * std::cos (pi * (double) (n - fadeFrom) / (double) (taps - fadeFrom));
            return ir;
        }

        inline juce::String encode (const std::vector<float>& v)
        {
            return v.empty() ? juce::String() : juce::MemoryBlock (v.data(), v.size() * sizeof (float)).toBase64Encoding();
        }
        inline std::vector<float> decode (const juce::String& s)
        {
            juce::MemoryBlock mb;
            if (s.isEmpty() || ! mb.fromBase64Encoding (s) || mb.getSize() != (size_t) gridSize * sizeof (float)) return {};
            std::vector<float> v ((size_t) gridSize);
            std::memcpy (v.data(), mb.getData(), mb.getSize());
            for (auto x : v) if (! std::isfinite (x)) return {};
            return v;
        }
    }

    namespace
    {
        inline juce::String octText (float v, int)
        {
            for (int d : { 12, 6, 4, 3, 2 }) if (std::abs (v - 1.0f / (float) d) < 0.012f) return "1/" + juce::String (d) + " oct";
            if (std::abs (v - 1.0f) < 0.03f) return "1 oct";
            return juce::String (v, 2) + " oct";
        }

        inline juce::String rangeText (float v, int) { return juce::String (v, 1) + " dB"; }

        struct MatchEngine
        {
            bool flat = true;                                           // nothing to correct: the input passes untouched
            std::vector<std::unique_ptr<space::Convolver>> conv;        // one a channel
        };

        //==============================================================================
        class MatchEq : public Wide64, private juce::Thread, private juce::Timer
        {
        public:
            static constexpr int source = 0, reference = 1, matchChannels = 16;

            MatchEq() : Wide64 (info(), layout()), juce::Thread ("Match EQ")
            {
                for (auto id : { "amount", "smooth", "range", "low", "high" }) p[id] = rawPtr (id);
                startThread (juce::Thread::Priority::low);
                startTimer (120);
            }

            ~MatchEq() override
            {
                stopTimer();
                signalThreadShouldExit();
                wake.signal();
                stopThread (4000);
                delete pending.exchange (nullptr);
                delete retired.exchange (nullptr);
            }

            static Info info()
            {
                Info i { "eq.match", "Match EQ", "EQ", "Tonkori original",
                         "Gives a sound the tonal balance of a reference (a file, or the key input): a minimum-phase filter, no latency" };
                i.sidechain = true;
                i.width = 900; i.height = 560;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (floatParam ("amount", "Amount", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (floatParam ("smooth", "Smoothing", logRange (1.0f / 12.0f, 2.0f, 1.0f / 3.0f), 1.0f / 3.0f, octText, "oct"));
                l.add (floatParam ("range", "Range", { 3.0f, 24.0f, 0.1f }, 12.0f, rangeText, "dB"));
                l.add (floatParam ("low", "From", logRange (20.0f, 1000.0f, 100.0f), 30.0f, hzText, "Hz"));
                l.add (floatParam ("high", "To", logRange (1000.0f, 20000.0f, 6000.0f), 18000.0f, hzText, "Hz"));
                return l;
            }

            //==============================================================================
            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, matchChannels);
                widen.prepare (ch, 2, maxBlock);
                for (auto& w : wetA) w.assign ((size_t) juce::jmax (16, maxBlock), 0.0);
                for (auto& w : wetB) w.assign ((size_t) juce::jmax (16, maxBlock), 0.0);
                if (std::abs (r - preparedRate) > 0.5 || numCh != preparedChannels)
                {
                    preparedRate = r; preparedChannels = numCh;
                    for (auto& a : averagers) a.prepare (r);
                    requestBuild();
                }
            }

            void resetState() override
            {
                for (auto* e : { current.get(), previous.get() })
                    if (e != nullptr) for (auto& c : e->conv) c->reset();
            }

            double getTailLengthSeconds() const override { return preparedRate > 0.0 ? match::tapsFor (preparedRate) / preparedRate : 0.2; }

            void writeExtraState (juce::ValueTree& t) const override
            {
                const juce::ScopedLock sl (dataLock);
                const char* names[] { "source", "reference" };
                for (int s = 0; s < 2; ++s)
                {
                    const juce::String n (names[s]);
                    t.setProperty (n, match::encode (spectra[(size_t) s].db), nullptr);
                    t.setProperty (n + "Seconds", spectra[(size_t) s].seconds, nullptr);
                    t.setProperty (n + "Top", spectra[(size_t) s].topHz, nullptr);
                    t.setProperty (n + "Name", spectra[(size_t) s].name, nullptr);
                }
            }

            void readExtraState (const juce::ValueTree& t) override
            {
                const char* names[] { "source", "reference" };
                {
                    const juce::ScopedLock sl (dataLock);
                    for (int s = 0; s < 2; ++s)
                    {
                        const juce::String n (names[s]);
                        match::Spectrum sp;
                        sp.db = match::decode (t.getProperty (n).toString());
                        sp.seconds = sp.db.empty() ? 0.0 : (double) t.getProperty (n + "Seconds", 0.0);
                        sp.topHz = (double) t.getProperty (n + "Top", 0.0);
                        sp.name = t.getProperty (n + "Name").toString();
                        spectra[(size_t) s] = sp;
                    }
                }
                requestBuild();
            }

            //==============================================================================
            // What the panel, the Assistant and the tests do with it (never from the audio thread)

            /** Starts hearing the source (what passes through) or the reference (what arrives at the key input); a slot
                that starts forgets what it held. Stops with -1. */
            void capture (int slot)
            {
                const int was = capturing.exchange (-1);
                if (was >= 0) takeSnapshot (was);
                if (slot == source || slot == reference)
                {
                    {
                        const juce::ScopedLock sl (dataLock);
                        spectra[(size_t) slot] = {};
                        spectra[(size_t) slot].name = slot == reference ? "key input" : "this track";
                    }
                    keyHeard.store (false);
                    clearRequest[(size_t) slot].store (true);
                    capturing.store (slot);
                }
                requestBuild();
            }

            int capturingSlot() const noexcept { return capturing.load(); }
            int filtersTakenSoFar() const noexcept { return filtersTaken.load(); }
            bool keyInputHeard() const noexcept { return keyHeard.load(); }

            /** The reference taken from an audio file (read on the plug-in's own thread). */
            void referenceFromFile (const juce::File& f)
            {
                if (capturing.load() == reference) capture (-1);
                {
                    const juce::ScopedLock sl (dataLock);
                    fileWanted = f;
                    message = "Reading " + f.getFileName() + "...";
                }
                fileRequested.store (true);
                wake.signal();
            }

            void clear (int slot)
            {
                if (capturing.load() == slot) capturing.store (-1);
                {
                    const juce::ScopedLock sl (dataLock);
                    spectra[(size_t) slot] = {};
                }
                requestBuild();
            }

            void setSpectrum (int slot, const match::Spectrum& s)
            {
                {
                    const juce::ScopedLock sl (dataLock);
                    spectra[(size_t) slot] = s;
                }
                requestBuild();
            }

            match::Spectrum spectrum (int slot) const { const juce::ScopedLock sl (dataLock); return spectra[(size_t) slot]; }
            double curveNowDb (double hz) const override { const juce::ScopedLock sl (dataLock); return shownCurve.empty() ? 0.0 : match::curveAt (shownCurve, hz); }
            std::vector<double> correction() const    { const juce::ScopedLock sl (dataLock); return shownCurve; }
            juce::String status() const               { const juce::ScopedLock sl (dataLock); return message; }

            /** Waits until the filter in use is the one the settings and spectra ask for (tests, offline work). */
            bool waitForEngine (int ms)
            {
                for (int t = 0; t < ms; t += 4)
                {
                    timerCallback();
                    if (! building.load() && ! buildRequested.load() && ! fileRequested.load() && built() == key()) return true;
                    juce::Thread::sleep (4);
                }
                return false;
            }

            std::unique_ptr<juce::Component> createPanel() override;
            std::map<juce::String, std::atomic<float>*> p;

        protected:
            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>* key) override
            {
                const int n = io.getNumSamples(), chans = juce::jmin (io.getNumChannels(), numCh);
                if (n <= 0 || chans <= 0) return;

                // the captures hear the input as it arrives
                for (int s = 0; s < 2; ++s) if (clearRequest[(size_t) s].exchange (false)) averagers[(size_t) s].clear();
                const int cap = capturing.load();
                if (cap == source)
                    averagers[(size_t) source].push (io.getReadPointer (0), io.getNumChannels() > 1 ? io.getReadPointer (1) : nullptr, n);
                else if (cap == reference && key != nullptr && key->getNumChannels() > 0)
                {
                    averagers[(size_t) reference].push (key->getReadPointer (0), key->getNumChannels() > 1 ? key->getReadPointer (1) : nullptr, n);
                    keyHeard.store (true);
                }

                // a filter the audio thread has let go of waits for the timer to take it away
                if (! fading && previous != nullptr && retired.load() == nullptr) retired.store (previous.release());
                if (! fading && previous == nullptr)
                    if (auto* next = pending.exchange (nullptr))
                    {
                        previous = std::move (current);
                        current.reset (next);
                        fade = 0.0;
                        fading = true;
                        ++filtersTaken;
                    }

                for (int c = 0; c < chans; ++c)
                    if ((int) wetB[(size_t) c].size() < n) { wetA[(size_t) c].resize ((size_t) n); wetB[(size_t) c].resize ((size_t) n); }   // (only a block larger than promised)

                const bool curFlat = current == nullptr || current->flat || (int) current->conv.size() < chans;
                const bool prevFlat = previous == nullptr || previous->flat || (int) previous->conv.size() < chans;
                if (fading && curFlat && prevFlat) fading = false;             // nothing to nothing
                if (! fading)
                {
                    if (curFlat) return;                                        // not in the path at all
                    for (int c = 0; c < chans; ++c)
                    {
                        current->conv[(size_t) c]->process (io.getReadPointer (c), wetB[(size_t) c].data(), n);
                        std::copy (wetB[(size_t) c].begin(), wetB[(size_t) c].begin() + n, io.getWritePointer (c));
                    }
                    return;
                }

                // the new filter comes in beside the old one over 30 ms: both hear the input
                const double step = 1.0 / juce::jmax (1.0, preparedRate * 0.03);
                for (int c = 0; c < chans; ++c)
                {
                    const double* in = io.getReadPointer (c);
                    const double* a = in;
                    const double* b = in;
                    if (! prevFlat) { previous->conv[(size_t) c]->process (in, wetA[(size_t) c].data(), n); a = wetA[(size_t) c].data(); }
                    if (! curFlat)  { current->conv[(size_t) c]->process (in, wetB[(size_t) c].data(), n); b = wetB[(size_t) c].data(); }
                    double* out = io.getWritePointer (c);
                    double g = fade;
                    for (int i = 0; i < n; ++i)
                    {
                        g = juce::jmin (1.0, g + step);
                        const double s = g * g * (3.0 - 2.0 * g);
                        out[i] = a[i] + (b[i] - a[i]) * s;
                    }
                }
                fade = juce::jmin (1.0, fade + step * (double) n);
                if (fade >= 1.0) fading = false;
            }

        private:
            std::array<match::Averager, 2> averagers;                         // audio thread's (and prepare's)
            std::array<std::atomic<bool>, 2> clearRequest {};
            std::atomic<int> capturing { -1 };
            std::atomic<bool> keyHeard { false };
            std::atomic<int> filtersTaken { 0 };                              // how many filters have come into use (tests)

            std::unique_ptr<MatchEngine> current, previous;                   // audio thread's
            std::atomic<MatchEngine*> pending { nullptr }, retired { nullptr };
            std::atomic<bool> buildRequested { false }, building { false }, fileRequested { false };
            juce::WaitableEvent wake;
            double preparedRate = 0.0, fade = 1.0;
            int preparedChannels = 0;
            bool fading = false;
            std::array<std::vector<double>, matchChannels> wetA, wetB;

            juce::CriticalSection dataLock;                                   // never taken on the audio thread
            std::array<match::Spectrum, 2> spectra;
            std::vector<double> shownCurve = std::vector<double> ((size_t) match::gridSize, 0.0);
            juce::String message, shapeKey, builtKey;
            juce::File fileWanted;
            int version = 0;

            match::Settings settings() const
            {
                match::Settings s;
                s.amount = p.at ("amount")->load() * 0.01;
                s.smoothOct = p.at ("smooth")->load();
                s.rangeDb = p.at ("range")->load();
                s.lowHz = p.at ("low")->load();
                s.highHz = p.at ("high")->load();
                return s;
            }

            juce::String built() const { const juce::ScopedLock sl (dataLock); return builtKey; }

            juce::String key() const
            {
                juce::String k;
                for (auto id : { "amount", "smooth", "range", "low", "high" }) k << p.at (id)->load() << ";";
                const juce::ScopedLock sl (dataLock);
                return k + juce::String (version) + ";" + juce::String (preparedRate) + ";" + juce::String (preparedChannels);
            }

            void requestBuild()
            {
                {
                    const juce::ScopedLock sl (dataLock);
                    ++version;
                }
                buildRequested = true;
                wake.signal();
            }

            /** What a capture has heard so far, onto the grid. */
            void takeSnapshot (int slot)
            {
                std::vector<double> power;
                auto& a = averagers[(size_t) slot];
                if (! a.prepared() || preparedRate <= 0.0) return;
                if (clearRequest[(size_t) slot].load()) return;                 // the audio thread has not started this capture yet
                const int frames = a.snapshot (power);
                if (frames <= 0) return;
                auto s = match::toGrid (power, frames, a.fftSize(), preparedRate);
                const juce::ScopedLock sl (dataLock);
                s.name = spectra[(size_t) slot].name;
                if (std::abs (s.seconds - spectra[(size_t) slot].seconds) < 1.0e-9) return;      // nothing new heard
                spectra[(size_t) slot] = s;
                ++version;
            }

            void timerCallback() override
            {
                delete retired.exchange (nullptr);
                const int cap = capturing.load();
                if (cap >= 0) takeSnapshot (cap);                              // the curve follows a capture as it goes
                const auto k = key();
                if (k != shapeKey) { shapeKey = k; buildRequested = true; wake.signal(); }
            }

            void run() override
            {
                while (! threadShouldExit())
                {
                    wake.wait (400);
                    if (threadShouldExit()) break;
                    if (fileRequested.load())
                    {
                        building = true;                                        // (busy from here on, for anyone waiting)
                        fileRequested = false;
                        readFile();
                    }
                    if (buildRequested.exchange (false) && preparedRate > 0.0)
                    {
                        building = true;
                        build();
                    }
                    building = false;
                }
            }

            void readFile()
            {
                juce::File f;
                {
                    const juce::ScopedLock sl (dataLock);
                    f = fileWanted;
                }
                juce::String error;
                auto s = match::analyseFile (f, error, [this] { return threadShouldExit(); });
                const juce::ScopedLock sl (dataLock);
                if (s.valid()) { spectra[(size_t) reference] = s; message = {}; ++version; buildRequested = true; }
                else message = error;
            }

            void build()
            {
                const double rate = preparedRate;
                const int chans = preparedChannels;
                const auto k = key();
                match::Spectrum ref, src;
                {
                    const juce::ScopedLock sl (dataLock);
                    ref = spectra[(size_t) reference]; src = spectra[(size_t) source];
                }
                const auto c = match::curve (ref, src, settings());
                double most = 0.0;
                for (auto v : c) most = juce::jmax (most, std::abs (v));
                auto e = std::make_unique<MatchEngine>();
                e->flat = most < 0.005;
                if (! e->flat)
                {
                    const auto ir = match::minimumPhase (c, rate, match::tapsFor (rate));
                    for (int ch = 0; ch < chans && ! threadShouldExit(); ++ch)
                    {
                        auto conv = std::make_unique<space::Convolver>();
                        conv->prepare (ir);
                        e->conv.push_back (std::move (conv));
                    }
                }
                if (threadShouldExit()) return;
                {
                    const juce::ScopedLock sl (dataLock);
                    shownCurve = c;
                }
                delete pending.exchange (e.release());                          // (one made before and never taken is replaced)
                const juce::ScopedLock sl (dataLock);
                builtKey = k;
            }
        };

        //==============================================================================
        /** Above: the two spectra, laid over each other. Below: the correction, around its zero line. */
        class MatchView : public juce::Component, private juce::Timer
        {
        public:
            explicit MatchView (MatchEq& m) : proc (m) { startTimerHz (8); timerCallback(); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (1.0f);
                relief::well (g, r, 4.0f, col::bg.darker (0.18f));
                auto plot = r.reduced (6.0f, 5.0f);
                auto upper = plot.removeFromTop (plot.getHeight() * 0.56f);
                plot.removeFromTop (6.0f);
                auto lower = plot;
                auto xFor = [&] (double hz) { return lower.getX() + lower.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); };

                g.setFont (mono (9.0f));
                for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
                {
                    g.setColour (col::line.withAlpha (hz == 100.0 || hz == 1000.0 || hz == 10000.0 ? 0.55f : 0.28f));
                    g.fillRect (xFor (hz), upper.getY(), 1.0f, upper.getHeight());
                    g.fillRect (xFor (hz), lower.getY(), 1.0f, lower.getHeight());
                }
                for (double hz : { 100.0, 1000.0, 10000.0 })
                {
                    g.setColour (col::textFaint);
                    g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + "k" : juce::String ((int) hz),
                                juce::Rectangle<float> (xFor (hz) + 3.0f, lower.getBottom() - 11.0f, 30.0f, 10.0f), juce::Justification::centredLeft);
                }

                // the spectra: each about its own mean between 100 Hz and 10 kHz, 60 dB from top to bottom
                bool under = false;
                auto drawSpectrum = [&] (const match::Spectrum& s, juce::Colour c, float thickness)
                {
                    if (! s.valid()) return;
                    double mean = 0.0; int count = 0;
                    for (int i = 0; i < match::gridSize; ++i)
                        if (const double f = match::gridHz (i); f >= 100.0 && f <= 10000.0) { mean += (double) s.db[(size_t) i]; ++count; }
                    mean /= juce::jmax (1, count);
                    juce::Path path;
                    bool started = false;
                    for (float x = upper.getX(); x <= upper.getRight(); x += 2.0f)
                    {
                        const double hz = 20.0 * std::pow (1000.0, (double) ((x - upper.getX()) / upper.getWidth()));
                        if (hz > s.topHz) break;
                        const double db = match::valueAt (s.db, hz) - mean;
                        const float y = juce::jlimit (upper.getY(), upper.getBottom(), upper.getCentreY() - (float) (db / 30.0) * upper.getHeight() * 0.5f);
                        if (! started) { path.startNewSubPath (x, y); started = true; } else path.lineTo (x, y);
                    }
                    if (under && started)
                    {
                        auto fill = path; const float end = fill.getCurrentPosition().x;
                        fill.lineTo (end, upper.getBottom()); fill.lineTo (upper.getX(), upper.getBottom()); fill.closeSubPath();
                        g.setGradientFill (spectral::octaves (upper.getX(), upper.getRight(), 20.0, 20000.0, col::bg.darker (0.18f), 0.5f)); g.fillPath (fill);
                    }
                    g.setColour (c);
                    g.strokePath (path, juce::PathStrokeType (thickness, juce::PathStrokeType::curved));
                };
                const auto ground = col::bg.darker (0.18f);
                auto hues = [&] (float alpha) { return spectral::octaves (lower.getX(), lower.getRight(), 20.0, 20000.0, ground, alpha); };
                under = spectral::inSpectra();                          // (what is under the source, in the colours of its pitches; the lines stay two inks, to be told apart)
                drawSpectrum (source, col::textDim.withAlpha (0.85f), 1.2f);
                under = false;
                drawSpectrum (reference, col::accent, 1.6f);

                g.setFont (tonkori::ui::font (10.5f));
                auto legend = upper.reduced (6.0f, 3.0f).removeFromTop (13.0f);
                auto mark = [&] (const juce::String& text, juce::Colour c)
                {
                    const float w = (float) text.length() * 6.0f + 22.0f;
                    auto a = legend.removeFromLeft (w);
                    // (on a plate: a loud spectrum reaches up behind it)
                    g.setColour (ground.withAlpha (0.82f));
                    g.fillRoundedRectangle (a.withWidth (juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 22.0f).expanded (3.0f, 1.0f), 2.0f);
                    g.setColour (c);
                    g.fillRect (a.getX(), a.getCentreY() - 0.5f, 12.0f, 1.6f);
                    g.setColour (col::textDim);
                    g.drawText (text, a.withTrimmedLeft (16.0f), juce::Justification::centredLeft, false);
                };
                mark (reference.valid() ? "Reference: " + describe (reference) : "Reference: none yet", col::accent);
                mark (source.valid() ? "Source: " + describe (source) : "Source: none yet", col::textDim);

                // the correction, +-range around zero
                const float range = juce::jmax (3.0f, shownRange);
                auto yFor = [&] (double db) { return lower.getCentreY() - (float) (db / range) * lower.getHeight() * 0.5f; };
                const float step = range > 13.0f ? 6.0f : 3.0f;
                for (float db = -range + step; db < range; db += step)
                {
                    g.setColour (col::line.withAlpha (std::abs (db) < 0.01f ? 0.8f : 0.28f));
                    g.fillRect (lower.getX(), yFor (db), lower.getWidth(), 1.0f);
                }
                if ((int) curve.size() == match::gridSize)
                {
                    juce::Path path;
                    bool started = false;
                    for (float x = lower.getX(); x <= lower.getRight(); x += 2.0f)
                    {
                        const double hz = 20.0 * std::pow (1000.0, (double) ((x - lower.getX()) / lower.getWidth()));
                        const float y = juce::jlimit (lower.getY(), lower.getBottom(), yFor (match::valueAt (curve, hz)));
                        if (! started) { path.startNewSubPath (x, y); started = true; } else path.lineTo (x, y);
                    }
                    auto fill = path;
                    fill.lineTo (lower.getRight(), yFor (0.0)); fill.lineTo (lower.getX(), yFor (0.0)); fill.closeSubPath();
                    spectral::fillUnder (g, fill, hues (0.55f), col::accent.withAlpha (0.13f));
                    g.setColour (col::accent);
                    g.strokePath (path, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
                }
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::font (10.5f));
                g.drawText ("correction, " + juce::String ((int) range) + " dB each way", lower.reduced (6.0f, 3.0f), juce::Justification::topRight);
            }

            static juce::String describe (const match::Spectrum& s)
            {
                const int secs = (int) std::lround (s.seconds);
                const auto time = secs >= 60 ? juce::String (secs / 60) + " min " + juce::String (secs % 60) + " s" : juce::String (s.seconds, 1) + " s";
                return (s.name.isNotEmpty() ? s.name + ", " : juce::String()) + time;
            }

        private:
            MatchEq& proc;
            match::Spectrum source, reference;
            std::vector<double> curve;
            float shownRange = 12.0f;

            void timerCallback() override
            {
                auto s = proc.spectrum (MatchEq::source), r = proc.spectrum (MatchEq::reference);
                auto c = proc.correction();
                const float range = proc.p.at ("range")->load();
                if (c != curve || s.seconds != source.seconds || r.seconds != reference.seconds || s.name != source.name || r.name != reference.name
                    || s.db != source.db || r.db != reference.db || range != shownRange)
                {
                    source = std::move (s); reference = std::move (r); curve = std::move (c); shownRange = range;
                    repaint();
                }
            }
        };

        class MatchPanel : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer
        {
        public:
            explicit MatchPanel (MatchEq& m) : proc (m), view (m), section ("Match")
            {
                addAndMakeVisible (view);
                addAndMakeVisible (section);
                for (auto [id, label] : std::initializer_list<std::pair<const char*, const char*>> {
                         { "amount", "Amount" }, { "smooth", "Smoothing" }, { "range", "Range" }, { "low", "From" }, { "high", "To" } })
                {
                    auto* k = knobs.add (new Knob (m, id, label));
                    addAndMakeVisible (k);
                    group.push_back (k);
                }
                capSource.setButtonText ("Hear the source");
                capReference.setButtonText ("Hear the reference (key input)");
                fromFile.setButtonText ("Reference from a file...");
                for (auto* b : { &capSource, &capReference })
                {
                    b->setClickingTogglesState (true);
                    addAndMakeVisible (*b);
                }
                addAndMakeVisible (fromFile);
                capSource.setComponentID ("match.hearSource");
                capReference.setComponentID ("match.hearReference");
                fromFile.setComponentID ("match.fromFile");
                capSource.onClick = [this] { proc.capture (capSource.getToggleState() ? MatchEq::source : -1); };
                capReference.onClick = [this] { proc.capture (capReference.getToggleState() ? MatchEq::reference : -1); };
                fromFile.onClick = [this] { chooseFile(); };
                status.setFont (tonkori::ui::font (12.0f));
                status.setColour (juce::Label::textColourId, col::textDim);
                status.setMinimumHorizontalScale (0.8f);
                addAndMakeVisible (status);
                startTimerHz (6);
                timerCallback();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto row = r.removeFromTop (26);
                capSource.setBounds (row.removeFromLeft (132)); row.removeFromLeft (8);
                capReference.setBounds (row.removeFromLeft (214)); row.removeFromLeft (8);
                fromFile.setBounds (row.removeFromLeft (168)); row.removeFromLeft (12);
                status.setBounds (row);
                r.removeFromTop (8);
                auto knobsArea = r.removeFromBottom (132);
                r.removeFromBottom (8);
                view.setBounds (r);
                layoutSection (section, knobsArea, group);
            }

            bool isInterestedInFileDrag (const juce::StringArray& files) override
            {
                for (auto& f : files) if (isAudio (juce::File (f))) return true;
                return false;
            }
            void filesDropped (const juce::StringArray& files, int, int) override
            {
                for (auto& f : files) if (isAudio (juce::File (f))) { proc.referenceFromFile (juce::File (f)); return; }
            }

        private:
            MatchEq& proc;
            MatchView view;
            Section section;
            juce::OwnedArray<Knob> knobs;
            std::vector<juce::Component*> group;
            juce::TextButton capSource, capReference, fromFile;
            juce::Label status;
            std::unique_ptr<juce::FileChooser> chooser;

            static bool isAudio (const juce::File& f)
            {
                return f.hasFileExtension ("wav;aif;aiff;flac;mp3;m4a;aac;caf;ogg;bwf;w64");
            }

            void chooseFile()
            {
                chooser = std::make_unique<juce::FileChooser> ("A reference to match", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.caf;*.ogg");
                juce::Component::SafePointer<MatchPanel> safe (this);
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe] (const juce::FileChooser& fc)
                {
                    if (safe != nullptr && fc.getResult().existsAsFile()) safe->proc.referenceFromFile (fc.getResult());
                });
            }

            void timerCallback() override
            {
                const int cap = proc.capturingSlot();
                capSource.setToggleState (cap == MatchEq::source, juce::dontSendNotification);
                capReference.setToggleState (cap == MatchEq::reference, juce::dontSendNotification);
                juce::String text = proc.status();
                if (text.isEmpty())
                {
                    const bool haveRef = proc.spectrum (MatchEq::reference).valid(), haveSrc = proc.spectrum (MatchEq::source).valid();
                    if (cap == MatchEq::reference && ! proc.keyInputHeard()) text = "Nothing at the key input yet: send the reference to this plug-in's key input and play, or use a file.";
                    else if (cap == MatchEq::reference) text = "Hearing the reference. Play the part you want it to sound like, then press the button again.";
                    else if (cap == MatchEq::source)    text = "Hearing the source. Play the busiest part of the song, then press the button again.";
                    else if (! haveRef && ! haveSrc)    text = "Give it a reference (a file, or the key input), then let it hear the source while it plays.";
                    else if (! haveRef)                 text = "Now a reference: a file (drop one here), or the key input.";
                    else if (! haveSrc)                 text = "Now the source: press Hear the source and play.";
                }
                status.setText (text, juce::dontSendNotification);
            }
        };

        std::unique_ptr<juce::Component> MatchEq::createPanel() { return std::make_unique<MatchPanel> (*this); }
    }

    std::unique_ptr<Processor> makeMatchEq() { return std::make_unique<MatchEq>(); }
    Info matchEqInfo()                       { return MatchEq::info(); }

    //==============================================================================
    // For the Assistant and the self-test: the same things the panel's buttons do
    void matchEqCapture (Processor& p, int slot)                          { if (auto* m = dynamic_cast<MatchEq*> (&p)) m->capture (slot); }
    void matchEqReferenceFile (Processor& p, const juce::File& f)         { if (auto* m = dynamic_cast<MatchEq*> (&p)) m->referenceFromFile (f); }
    bool matchEqWait (Processor& p, int ms)                               { auto* m = dynamic_cast<MatchEq*> (&p); return m != nullptr && m->waitForEngine (ms); }
    double matchEqCorrectionDb (Processor& p, double hz)
    {
        auto* m = dynamic_cast<MatchEq*> (&p);
        if (m == nullptr) return 0.0;
        const auto c = m->correction();
        return (int) c.size() == match::gridSize ? match::valueAt (c, hz) : 0.0;
    }
    double matchEqSeconds (Processor& p, int slot)                        { auto* m = dynamic_cast<MatchEq*> (&p); return m != nullptr ? m->spectrum (slot).seconds : 0.0; }
    juce::String matchEqStatus (Processor& p)                             { auto* m = dynamic_cast<MatchEq*> (&p); return m != nullptr ? m->status() : juce::String(); }
    int matchEqFiltersTaken (Processor& p)                                { auto* m = dynamic_cast<MatchEq*> (&p); return m != nullptr ? m->filtersTakenSoFar() : 0; }
}
