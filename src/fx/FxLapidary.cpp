#include "Fx64.h"
#include "FxProcessors.h"
#include "FxUI.h"
#include "SpaceDsp.h"
#include "mics/MicDsp.h"
#include "../ui/desk/AzureDisplay.h"
#if __has_include (<TonkoriMics.h>)
 #include <TonkoriMics.h>
 #define TONKORI_HAS_MIC_PORTRAITS 1
#endif

/*  Lapidary (Build 65): the microphone simulator. One plug-in for the collection: each microphone rebuilt from what
    its maker published (src/fx/mics/MicData.h), under a Tonkori name, with its own body drawn for the window.

    The DSP is src/fx/mics/MicDsp.h, 64-bit throughout. This file is the processor around it (the parameters, the
    response filters designed off the audio thread and crossfaded in, the latency it reports) and its window: the
    microphone, its polar pattern with the source on it (drag the source to set the angle and the distance), the
    response as set, and the backlit display with what it is doing. */

namespace tonkori::fx
{
    namespace
    {
        namespace mc = mics;

        juce::String degText (float v, int) { return tonkori::numbers::fixed (v, v < 10.0f ? 1 : 0) + juce::String::fromUTF8 ("\xc2\xb0"); }
        juce::String cmText (float v, int) { return v >= 100.0f ? juce::String (v / 100.0f, 2) + " m" : tonkori::numbers::fixed (v, v < 10.0f ? 1 : 0) + " cm"; }
        juce::String splText (float v, int) { return tonkori::numbers::upTo (v, 1) + " dB SPL"; }

        constexpr int maxCh = maxChannels;

        /** A response filter for every channel, built off the audio thread. */
        struct FilterSet
        {
            mc::Target target;
            bool flat = true;
            std::vector<std::unique_ptr<space::Convolver>> conv;
        };

        //==============================================================================
        class Lapidary : public Wide64, private juce::Thread
        {
        public:
            Lapidary() : Wide64 (info(), layout()), juce::Thread ("Lapidary filters")
            {
                micP = rawPtr ("mic"); patP = rawPtr ("pattern"); angleP = rawPtr ("angle"); distP = rawPtr ("dist");
                withP = rawPtr ("with"); splP = rawPtr ("spl"); elecP = rawPtr ("elec"); noiseP = rawPtr ("noise");
                voicingP = rawPtr ("voicing");
            }

            ~Lapidary() override
            {
                stopThread (2000);
                delete pending.exchange (nullptr);
                for (auto& r : retired) delete r.exchange (nullptr);
            }

            static Info info()
            {
                Info i { "fx.lapidary", "Lapidary", "Saturation & Colour", "Tonkori original",
                         "Microphones rebuilt from their published data: response, pattern, proximity and electronics, 64-bit" };
                i.width = 980; i.height = 560;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("mic", "Microphone", mc::modelNames(), mc::indexOf ("moonstone")));
                l.add (choiceParam ("pattern", "Pattern", mc::patternNames(), (int) mc::Pattern::cardioid));
                l.add (floatParam ("angle", "Angle", { 0.0f, 180.0f, 0.1f }, 0.0f, degText, juce::String::fromUTF8 ("\xc2\xb0")));
                l.add (floatParam ("dist", "Distance", logRange (2.0f, 300.0f, 30.0f), 100.0f, cmText, "cm"));
                l.add (choiceParam ("with", "Recorded with", mc::modelNames(), 0));
                l.add (floatParam ("spl", "Level at the capsule", { 94.0f, 150.0f, 0.5f }, 120.0f, splText, "dB SPL"));
                l.add (boolParam ("elec", "Electronics", true));
                l.add (boolParam ("noise", "Self-noise", false));
                // Build 68: the microphone's own switch (a low cut, a presence boost), where its sheet prints the settings;
                // the window names them for the microphone chosen
                l.add (choiceParam ("voicing", "Switch", { "Main setting", "Second setting", "Third setting", "Fourth setting" }, 0));
                return l;
            }

            //==============================================================================
            int currentLatency() const override { return mc::latency; }

            void prepare (double rate, int maxBlock, int numChannels) override
            {
                stopThread (2000);
                numCh = juce::jlimit (1, maxCh, numChannels);
                fs = rate;
                block = maxBlock;
                tmp.assign ((size_t) maxBlock, 0.0);
                fo.assign ((size_t) numCh, {});
                for (auto& f : fo) f.prepare (rate);
                os.assign ((size_t) numCh, {});
                for (auto& o : os) o.prepare (maxBlock);
                delay.assign ((size_t) numCh, {});
                elec.assign ((size_t) numCh, {});
                for (auto& e : elec) e.prepare (rate);
                noise.assign ((size_t) numCh, juce::Random (0x6c617069 + 7919));
                for (int c = 0; c < numCh; ++c) noise[(size_t) c].setSeed (0x6c617069 + 7919 * (c + 1));
                aWeightWhite = aWeightedPowerOfWhite (rate);
                delete pending.exchange (nullptr);
                current.reset (build (targetNow()));
                next.reset();
                fresh = true;
                usingOs = false;
                requested.store (packedKey (current->target));
                startThread (juce::Thread::Priority::low);
            }

            void resetState() override
            {
                for (auto& f : fo) f.reset();
                for (auto& o : os) o.reset();
                for (auto& d : delay) d.reset();
                for (auto& e : elec) e.reset();
                if (current != nullptr) for (auto& cv : current->conv) cv->reset();
                fresh = true;
            }

            std::unique_ptr<juce::Component> createPanel() override;

            //==============================================================================
            /** What the parameters ask for now. */
            mc::Target targetNow() const
            {
                mc::Target t;
                t.model = juce::jlimit (0, (int) mc::models().size() - 1, (int) micP->load());
                t.withModel = juce::jlimit (0, (int) mc::models().size() - 1, (int) withP->load());
                const auto& m = mc::models()[(size_t) t.model];
                t.pattern = m.patternOr ((mc::Pattern) juce::jlimit (0, 5, (int) patP->load())).pattern;
                t.withPattern = mc::models()[(size_t) t.withModel].patterns.front().pattern;
                t.angleDeg = std::round (juce::jlimit (0.0, 180.0, (double) angleP->load()) * 2.0) * 0.5;
                t.voicing = m.voicings.empty() ? 0 : juce::jlimit (0, (int) m.voicings.size() - 1, (int) voicingP->load());
                t.rate = fs;
                return t;
            }

            const mc::Model& model() const { return mc::models()[(size_t) juce::jlimit (0, (int) mc::models().size() - 1, (int) micP->load())]; }
            mc::Pattern patternNow() const { return model().patternOr ((mc::Pattern) juce::jlimit (0, 5, (int) patP->load())).pattern; }
            bool publishedAnglesNow() const { return model().patternOr ((mc::Pattern) juce::jlimit (0, 5, (int) patP->load())).publishedAngles(); }

            /** THD (%) a 1 kHz tone would have at full scale now, from the electronics' setting (for the display). */
            double thdAtFullScale() const
            {
                const auto& m = model();
                if (elecP->load() < 0.5f || (m.circuit != mc::Circuit::tube && m.circuit != mc::Circuit::fet)) return 0.0;
                const double u = std::pow (10.0, (m.maxSplDb - splP->load()) / 20.0);
                const double hd2 = m.circuit == mc::Circuit::tube ? 0.004 : 0.0045, hd3 = m.circuit == mc::Circuit::tube ? 0.003 : 0.0015;
                const double x = 1.0 / u;                                   // full scale against the maximum SPL
                return 100.0 * std::sqrt (std::pow (hd2 * x, 2.0) + std::pow (hd3 * x * x, 2.0));
            }

            std::atomic<float> shownIn { 0.0f }, shownOut { 0.0f };

        protected:
            void render (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override
            {
                const int n = io.getNumSamples();
                const int chans = juce::jmin (numCh, io.getNumChannels());
                if (n <= 0 || current == nullptr) return;

                // the response filter: ask for a new one if the target moved; take one that is ready
                const auto want = targetNow();
                const auto key = packedKey (want);
                if (key != packedKey (next != nullptr ? next->target : current->target))
                {
                    if (isNonRealtime())                                   // offline: design here, deterministic
                    {
                        delete pending.exchange (nullptr);
                        pending.store (build (want));
                    }
                    else requested.store (key);
                }
                if (next == nullptr)
                    if (auto* ready = pending.exchange (nullptr))
                    {
                        if (packedKey (ready->target) == key || isNonRealtime())
                        {
                            if (fresh) { retire (current.release()); current.reset (ready); }
                            else { next.reset (ready); fadePos = 0; }
                        }
                        else retire (ready);
                    }

                const auto& m = model();
                const double a = mc::firstOrderA (want.pattern);
                const bool published = m.patternOr (want.pattern).publishedAngles();
                const double theta = juce::jlimit (0.0, 180.0, (double) angleP->load()) * mc::pi / 180.0;
                const double dist = juce::jlimit (0.02, 3.0, (double) distP->load() / 100.0);
                const bool hasElectronics = m.circuit == mc::Circuit::tube || m.circuit == mc::Circuit::fet || m.transformer;
                const bool elecOn = elecP->load() >= 0.5f && hasElectronics;
                const bool wantOs = ! m.isReference();
                const double splNow = splP->load();
                const double u = m.maxSplDb > 0.0 ? std::pow (10.0, (m.maxSplDb - splNow) / 20.0) : 1.0;
                const bool noiseOn = noiseP->load() >= 0.5f && m.selfNoiseDbA > 0.0;
                const double noiseRms = noiseOn ? std::pow (10.0, (m.selfNoiseDbA - splNow) / 20.0) / std::sqrt (2.0) / std::sqrt (aWeightWhite) : 0.0;
                const double noiseAmp = noiseRms * std::sqrt (3.0);         // uniform noise: rms = amplitude / sqrt (3)

                float peakIn = 0.0f, peakOut = 0.0f;
                for (int c = 0; c < chans; ++c)
                {
                    double* d = io.getWritePointer (c);
                    for (int i = 0; i < n; ++i) peakIn = std::max (peakIn, (float) std::abs (d[i]));

                    // 1. the response filter (and a crossfade to the next)
                    if (next != nullptr)
                    {
                        std::copy (d, d + n, tmp.data());
                        runFilter (*current, c, d, n);
                        runFilter (*next, c, tmp.data(), n);
                        for (int i = 0; i < n; ++i)
                        {
                            const double t = std::min (1.0, (fadePos + i) / (double) mc::crossfadeLength);
                            d[i] = d[i] * (1.0 - t) + tmp[(size_t) i] * t;
                        }
                    }
                    else runFilter (*current, c, d, n);

                    // 2. the first-order acoustics
                    auto& f = fo[(size_t) c];
                    f.set (a, theta, dist, published);
                    if (! f.isIdentity()) f.process (d, n);
                    else { f.x1 = f.y1 = d[n - 1]; }                       // as an identity would leave its state

                    // 3. self-noise
                    if (noiseAmp > 0.0)
                        for (int i = 0; i < n; ++i) d[i] += noiseAmp * (noise[(size_t) c].nextDouble() * 2.0 - 1.0);

                    // 4. the electronics at 4x, or the same delay and nothing else
                    auto& e = elec[(size_t) c];
                    if (wantOs)
                    {
                        if (! usingOs) primeOversampler (c);
                        // the delay line keeps the recent signal too, so a later switch to the reference starts in step
                        std::copy (d, d + n, tmp.data());
                        delay[(size_t) c].process (tmp.data(), n);
                        if (elecOn) e.set (m.circuit, m.transformer, u); else e.set (mc::Circuit::none, false, u);
                        if (e.active) { os[(size_t) c].process (d, n, [&e] (double x) { return e (x); }); e.dcBlock (d, n); }
                        else os[(size_t) c].process (d, n, [] (double x) { return x; });
                    }
                    else
                    {
                        delay[(size_t) c].process (d, n);
                    }
                    for (int i = 0; i < n; ++i) peakOut = std::max (peakOut, (float) std::abs (d[i]));
                }
                usingOs = wantOs;
                if (next != nullptr)
                {
                    fadePos += n;
                    if (fadePos >= mc::crossfadeLength) { retire (current.release()); current = std::move (next); }
                }
                fresh = false;
                shownIn.store (std::max (peakIn, shownIn.load() * 0.9f));
                shownOut.store (std::max (peakOut, shownOut.load() * 0.9f));
            }

        private:
            std::atomic<float>* micP {}; std::atomic<float>* patP {}; std::atomic<float>* angleP {}; std::atomic<float>* distP {};
            std::atomic<float>* withP {}; std::atomic<float>* splP {}; std::atomic<float>* elecP {}; std::atomic<float>* noiseP {};
            std::atomic<float>* voicingP {};
            double fs = 48000.0, aWeightWhite = 1.0;
            int block = 512;
            std::vector<double> tmp;
            std::vector<mc::FirstOrder> fo;
            std::vector<mc::Oversampler> os;
            std::vector<mc::Delay> delay;
            std::vector<mc::Electronics> elec;
            std::vector<juce::Random> noise;
            std::unique_ptr<FilterSet> current, next;
            std::atomic<FilterSet*> pending { nullptr };
            std::array<std::atomic<FilterSet*>, 8> retired {};
            std::atomic<juce::uint32> requested { 0 };
            int fadePos = 0;
            bool fresh = true, usingOs = false;

            static juce::uint32 packedKey (const mc::Target& t)
            {
                return (juce::uint32) t.model | ((juce::uint32) t.withModel << 7) | ((juce::uint32) t.pattern << 14) | ((juce::uint32) t.withPattern << 17)
                     | ((juce::uint32) juce::roundToInt (t.angleDeg * 2.0) << 20) | ((juce::uint32) t.voicing << 29);
            }

            FilterSet* build (const mc::Target& t) const
            {
                auto* s = new FilterSet();
                s->target = t;
                s->flat = t.isFlat();
                if (! s->flat)
                {
                    const auto h = mc::designFilter (t);
                    for (int c = 0; c < numCh; ++c)
                    {
                        auto cv = std::make_unique<space::Convolver>();
                        cv->prepare (h);
                        s->conv.push_back (std::move (cv));
                    }
                }
                return s;
            }

            static void runFilter (FilterSet& s, int c, double* d, int n)
            {
                if (s.flat || c >= (int) s.conv.size()) return;
                s.conv[(size_t) c]->process (d, d, n);
            }

            /** Hands a filter set to the design thread to delete (never freed on the audio thread). */
            void retire (FilterSet* s)
            {
                if (s == nullptr) return;
                for (auto& r : retired)
                {
                    FilterSet* expected = nullptr;
                    if (r.compare_exchange_strong (expected, s)) return;
                }
                // all slots full (the thread is behind): keep it in the last slot's place next time; never free here
                for (auto& r : retired) { auto* old = r.exchange (s); s = old; if (s == nullptr) return; }
            }

            /** When the oversampled path starts, it is primed with the last `latency` inputs so it starts in step. */
            void primeOversampler (int c)
            {
                auto& o = os[(size_t) c];
                o.reset();
                std::array<double, (size_t) mc::latency> hist {};
                auto& dl = delay[(size_t) c];
                for (int i = 0; i < mc::latency; ++i) hist[(size_t) i] = dl.buf[(size_t) ((dl.pos + i) % mc::latency)];
                o.process (hist.data(), mc::latency, [] (double x) { return x; });
            }

            static double aWeightedPowerOfWhite (double rate)
            {
                // the mean of A(f)^2 over 0 to rate / 2, A normalised to 0 dB at 1 kHz
                double s = 0.0;
                const int steps = 8192;
                for (int k = 1; k <= steps; ++k)
                {
                    const double f = (k - 0.5) * rate * 0.5 / steps, f2 = f * f;
                    const double ra = (12194.0 * 12194.0 * f2 * f2) / ((f2 + 20.6 * 20.6) * std::sqrt ((f2 + 107.7 * 107.7) * (f2 + 737.9 * 737.9)) * (f2 + 12194.0 * 12194.0));
                    s += ra * ra * 1.584893;
                }
                return s / steps;
            }

            void run() override
            {
                juce::uint32 built = packedKey (current != nullptr ? current->target : mc::Target());
                while (! threadShouldExit())
                {
                    for (auto& r : retired) delete r.exchange (nullptr);
                    const auto want = requested.load();
                    if (want != built)
                    {
                        auto t = targetNow();
                        if (packedKey (t) != want) { wait (2); continue; }      // the parameters moved again: catch up
                        auto* s = build (t);
                        delete pending.exchange (s);                             // an unused older one goes
                        built = want;
                    }
                    wait (5);
                }
            }
        };
    }
}

//==============================================================================
// The window
namespace tonkori::fx
{
    namespace
    {
        namespace mc = mics;
        namespace az = tonkori::ui::desk;

        /** The microphone's portrait: its rendered body (resources/mics/portraits/<id>.jpg), or, without one, a drawn
            outline to its published size. */
        class Portrait : public juce::Component
        {
        public:
            void show (const mc::Model& m)
            {
                if (m.id == shownId) return;
                shownId = m.id;
                image = {};
               #ifdef TONKORI_HAS_MIC_PORTRAITS
                int size = 0;
                const auto res = (m.id + "_jpg").toStdString();
                if (auto* data = TonkoriMics::getNamedResource (res.c_str(), size))
                    image = juce::ImageCache::getFromMemory (data, size);
               #endif
                model = &m;
                repaint();
            }
            bool hasImage() const { return image.isValid(); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::lane);
                g.fillRoundedRectangle (r, 6.0f);
                if (image.isValid())
                {
                    const auto fit = juce::RectanglePlacement (juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
                    g.drawImage (image, r.reduced (2.0f), fit);
                }
                else if (model != nullptr) drawOutline (g, r.reduced (24.0f, 18.0f), *model);
                g.setColour (col::line);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
            }

        private:
            juce::Image image;
            juce::String shownId;
            const mc::Model* model = nullptr;

            /** A hairline drawing to scale from the published length and diameter. */
            static void drawOutline (juce::Graphics& g, juce::Rectangle<float> area, const mc::Model& m)
            {
                const double len = m.lengthMm > 0 ? m.lengthMm : 120.0, dia = m.bodyMm > 0 ? m.bodyMm : 20.0;
                const float scale = (float) std::min (area.getHeight() / len, area.getWidth() / dia * 0.35);
                const float h = (float) len * scale, w = (float) dia * scale;
                auto body = juce::Rectangle<float> (w, h).withCentre (area.getCentre());
                g.setColour (col::textFaint);
                g.drawRoundedRectangle (body, std::min (w * 0.5f, 8.0f), 1.0f);
                const float head = m.sideAddress ? w * 1.05f : w * 0.6f;
                auto grille = body.removeFromTop (head);
                for (float y = grille.getY() + 2.0f; y < grille.getBottom(); y += 3.0f) g.drawHorizontalLine ((int) y, grille.getX() + 2.0f, grille.getRight() - 2.0f);
                g.setFont (tonkori::ui::font (11.0f));
                g.drawText (tonkori::numbers::upTo (len, 1) + " mm", area.removeFromBottom (14.0f), juce::Justification::centred);
            }
        };

        //==============================================================================
        /** The polar pattern at 250 Hz, 1, 4, 8 and 16 kHz (rings every 10 dB to -30), the source on it. Drag the
            source around the capsule to set the angle; the pattern is symmetric, so either side is the same. */
        class PolarView : public juce::Component, private juce::Timer
        {
        public:
            explicit PolarView (Lapidary& p) : lap (p) { startTimerHz (20); setTitle ("Polar pattern"); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::lane);
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (col::line);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                const auto c = centre();
                const float R = radius();
                // rings and spokes
                g.setFont (tonkori::ui::mono (10.5f));
                for (int db : { 0, -10, -20, -30 })
                {
                    const float rr = R * (1.0f + db / 40.0f);
                    g.setColour (db == 0 ? col::lineStrong : col::line);
                    g.drawEllipse (juce::Rectangle<float> (2 * rr, 2 * rr).withCentre (c), 1.0f);
                    g.setColour (col::textFaint);
                    g.drawText (juce::String (db), juce::Rectangle<float> (c.x + (db == 0 ? 10.0f : 3.0f), c.y - rr + (db == 0 ? 4.0f : -1.0f), 30.0f, 12.0f), juce::Justification::topLeft);     // (0 clear of the sound's mark)
                }
                for (int deg = 0; deg < 360; deg += 30)
                {
                    const float a = juce::degreesToRadians ((float) deg);
                    g.setColour (col::line);
                    g.drawLine (c.x, c.y, c.x + R * std::sin (a), c.y - R * std::cos (a), 0.6f);
                }
                g.setColour (col::textDim);
                g.setFont (tonkori::ui::font (11.0f));
                g.drawText ("0" + juce::String::fromUTF8 ("\xc2\xb0"), juce::Rectangle<float> (c.x + 9, c.y - R - 15, 40, 13), juce::Justification::centredLeft);      // (beside the sound's own mark, which stood on it)
                g.drawText ("90" + juce::String::fromUTF8 ("\xc2\xb0"), juce::Rectangle<float> (c.x + R + 3, c.y - 7, 30, 13), juce::Justification::centredLeft);
                g.drawText ("180" + juce::String::fromUTF8 ("\xc2\xb0"), juce::Rectangle<float> (c.x - 20, c.y + R + 3, 40, 13), juce::Justification::centred);

                const auto& m = lap.model();
                const auto pat = lap.patternNow();
                const std::array<double, 5> fs { 250.0, 1000.0, 4000.0, 8000.0, 16000.0 };
                const std::array<float, 5> alpha { 0.35f, 1.0f, 0.7f, 0.5f, 0.32f };
                for (size_t k = 0; k < fs.size(); ++k)
                {
                    juce::Path p;
                    for (int deg = 0; deg <= 360; deg += 2)
                    {
                        const double th = juce::degreesToRadians ((double) deg);
                        const double gain = mc::angleGain (m, pat, fs[k], th <= mc::pi ? th : 2.0 * mc::pi - th);
                        const double db = juce::jlimit (-40.0, 0.0, 20.0 * std::log10 (gain + 1.0e-9));
                        const float rr = R * (float) (1.0 + db / 40.0);
                        const float x = c.x + rr * (float) std::sin (th), y = c.y - rr * (float) std::cos (th);
                        if (deg == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
                    }
                    p.closeSubPath();
                    g.setColour (col::text.withAlpha (alpha[k]));
                    g.strokePath (p, juce::PathStrokeType (k == 1 ? 1.6f : 1.0f));
                }
                // the source
                const float th = juce::degreesToRadians (lap.raw ("angle"));
                const auto s = juce::Point<float> (c.x + R * std::sin (th), c.y - R * std::cos (th));
                g.setColour (az::azure::panel());
                g.drawLine (c.x, c.y, s.x, s.y, 1.0f);
                g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (s));
                g.setColour (az::azure::ink());
                g.drawEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre (s), 1.0f);
                // the key
                g.setFont (tonkori::ui::font (11.0f));
                auto key = r.reduced (10.0f, 8.0f).removeFromBottom (14.0f);
                g.setColour (col::textDim);
                g.drawText (juce::String ("250 Hz  1 kHz (bold)  4  8  16 kHz")
                                + (m.isReference() ? "" : (lap.publishedAnglesNow() ? "   off axis: as published" : "   off axis: calculated")), key, juce::Justification::centredLeft);
            }

            void mouseDown (const juce::MouseEvent& e) override
            {
                if (auto* rp = lap.apvts.getParameter ("angle")) rp->beginChangeGesture();
                setFrom (e.position);
            }
            void mouseDrag (const juce::MouseEvent& e) override { setFrom (e.position); }
            void mouseUp (const juce::MouseEvent&) override { if (auto* rp = lap.apvts.getParameter ("angle")) rp->endChangeGesture(); }
            void mouseDoubleClick (const juce::MouseEvent&) override { set (0.0f); }

        private:
            Lapidary& lap;
            float last = -1.0f;
            juce::String lastId;

            juce::Point<float> centre() const { auto r = getLocalBounds().toFloat().withTrimmedBottom (18.0f); return r.getCentre(); }
            float radius() const { auto r = getLocalBounds().toFloat().withTrimmedBottom (18.0f); return std::min (r.getWidth(), r.getHeight()) * 0.5f - 22.0f; }

            void setFrom (juce::Point<float> p)
            {
                const auto c = centre();
                const float deg = std::abs (juce::radiansToDegrees (std::atan2 (p.x - c.x, -(p.y - c.y))));
                set (std::round (deg * 2.0f) * 0.5f);
            }
            void set (float deg)
            {
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (lap.apvts.getParameter ("angle"))) rp->setValueNotifyingHost (rp->convertTo0to1 (deg));
            }
            void timerCallback() override
            {
                const float v = lap.raw ("angle") + 1000.0f * lap.raw ("pattern");
                if (v != last || lap.model().id != lastId) { last = v; lastId = lap.model().id; repaint(); }
            }
        };

        //==============================================================================
        /** The response as set: the published on-axis curve (faint; dotted where it is extended beyond what was
            published), the response at this angle and distance (bright), and, recorded with a microphone, the inverse
            of its curve (dashed). 20 Hz to 20 kHz, 5 dB a line. */
        class ResponseView : public juce::Component, private juce::Timer
        {
        public:
            explicit ResponseView (Lapidary& p) : lap (p) { startTimerHz (20); setTitle ("Frequency response"); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::lane);
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (col::line);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                auto plot = r.reduced (40.0f, 14.0f).withTrimmedBottom (14.0f).withTrimmedRight (-24.0f);
                auto xOf = [&] (double f) { return plot.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * plot.getWidth(); };
                auto yOf = [&] (double db) { return plot.getCentreY() - (float) (juce::jlimit (-20.0, 20.0, db) / 20.0) * plot.getHeight() * 0.5f; };
                g.setFont (tonkori::ui::mono (10.5f));
                for (int db = -20; db <= 20; db += 5)
                {
                    g.setColour (db == 0 ? col::lineStrong : col::line);
                    g.drawHorizontalLine ((int) yOf (db), plot.getX(), plot.getRight());
                    g.setColour (col::textFaint);
                    if (db % 10 == 0) g.drawText ((db > 0 ? "+" : "") + juce::String (db), juce::Rectangle<float> (r.getX() + 4.0f, yOf (db) - 6.0f, 32.0f, 12.0f), juce::Justification::centredRight);
                }
                for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
                {
                    g.setColour (col::line);
                    g.drawVerticalLine ((int) xOf (f), plot.getY(), plot.getBottom());
                    g.setColour (col::textFaint);
                    const auto t = f >= 1000.0 ? tonkori::numbers::upTo (f / 1000.0, 1) + "k" : tonkori::numbers::upTo (f, 1);
                    g.drawText (t, juce::Rectangle<float> (xOf (f) - 18.0f, plot.getBottom() + 2.0f, 36.0f, 12.0f), juce::Justification::centred);
                }
                const auto& m = lap.model();
                const auto t = lap.targetNow();
                const auto& curve = *m.patternOr (t.pattern).curve;
                mc::FirstOrder fo;
                fo.prepare (48000.0);
                fo.set (mc::firstOrderA (t.pattern), juce::degreesToRadians ((double) lap.raw ("angle")), lap.raw ("dist") / 100.0, lap.publishedAnglesNow());
                juce::Path on, now, inv;
                bool hasInv = ! mc::models()[(size_t) t.withModel].isReference();
                for (int k = 0; k < mc::gridPoints; ++k)
                {
                    const double f = mc::gridFrequency (k);
                    if (f > 20000.0) break;
                    const float x = xOf (f);
                    const double base = curve.db[(size_t) k];
                    const double total = mc::targetDb (t, f) + 20.0 * std::log10 (fo.gainAt (f) + 1.0e-12);
                    const double iv = std::min (mc::maxInverseBoostDb, -mc::curveDb (*mc::models()[(size_t) t.withModel].patterns.front().curve, f));
                    if (k == 0) { on.startNewSubPath (x, yOf (base)); now.startNewSubPath (x, yOf (total)); inv.startNewSubPath (x, yOf (iv)); }
                    else { on.lineTo (x, yOf (base)); now.lineTo (x, yOf (total)); inv.lineTo (x, yOf (iv)); }
                }
                // the published range, marked under the plot
                g.setColour (col::textFaint.withAlpha (0.6f));
                g.drawHorizontalLine ((int) plot.getBottom() - 1, xOf (std::max (20.0, (double) curve.publishedLowHz)), xOf (std::min (20000.0, (double) curve.publishedHighHz)));
                g.setColour (col::textDim);
                g.strokePath (on, juce::PathStrokeType (1.0f));
                if (hasInv)
                {
                    juce::Path dashed;
                    const float dashes[] { 4.0f, 4.0f };
                    juce::PathStrokeType (1.0f).createDashedStroke (dashed, inv, dashes, 2);
                    g.setColour (col::textFaint);
                    g.fillPath (dashed);
                }
                if (spectral::inSpectra())
                {
                    // what is lifted and what is taken away, in the colours of the pitches
                    auto fill = now; const float end = fill.getCurrentPosition().x;
                    fill.lineTo (end, yOf (0.0)); fill.lineTo (xOf (mc::gridFrequency (0)), yOf (0.0)); fill.closeSubPath();
                    g.setGradientFill (spectral::octaves (plot.getX(), plot.getRight(), 20.0, 20000.0, col::lane, 0.45f)); g.fillPath (fill);
                }
                g.setColour (col::text);
                g.strokePath (now, juce::PathStrokeType (1.8f));
                g.setFont (tonkori::ui::font (11.0f));
                g.setColour (col::textDim);
                g.drawText (m.isReference() ? juce::String ("Flat") : juce::String ("Faint: as published, on axis at 1 m   Bright: as set") + (hasInv ? "   Dashed: the recorded-with microphone taken out" : ""),
                            r.reduced (44.0f, 4.0f).removeFromTop (14.0f), juce::Justification::centredLeft);
            }

        private:
            Lapidary& lap;
            juce::String lastState;
            void timerCallback() override
            {
                const auto s = juce::String (lap.raw ("mic")) + "/" + juce::String (lap.raw ("pattern")) + "/" + juce::String (lap.raw ("angle")) + "/"
                             + juce::String (lap.raw ("dist")) + "/" + juce::String (lap.raw ("with")) + "/" + juce::String (lap.raw ("voicing"));
                if (s != lastState) { lastState = s; repaint(); }
            }
        };

        //==============================================================================
        /** A button that opens the microphones grouped as the browser groups them. */
        class MicButton : public juce::TextButton, private juce::Timer
        {
        public:
            MicButton (Lapidary& p, const char* paramId, juce::String prefix) : lap (p), id (paramId), pre (std::move (prefix))
            {
                setColour (juce::TextButton::buttonColourId, col::panelHi);
                setColour (juce::TextButton::textColourOffId, col::text);
                onClick = [this] { open(); };
                startTimerHz (10);
                timerCallback();
            }

        private:
            Lapidary& lap;
            const char* id;
            juce::String pre;
            int shown = -1;

            void open()
            {
                juce::PopupMenu menu;
                const int now = (int) lap.raw (id);
                for (auto& grp : mc::groups())
                {
                    juce::PopupMenu sub;
                    for (int i = 0; i < (int) mc::models().size(); ++i)
                        if (mc::models()[(size_t) i].groups.contains (grp))
                            sub.addItem (i + 1, mc::models()[(size_t) i].name + "   " + mc::models()[(size_t) i].character, true, i == now);
                    if (sub.getNumItems() > 0) menu.addSubMenu (grp, sub);
                }
                menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
                {
                    if (r <= 0) return;
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (lap.apvts.getParameter (id)))
                    {
                        rp->beginChangeGesture();
                        rp->setValueNotifyingHost (rp->convertTo0to1 ((float) (r - 1)));
                        rp->endChangeGesture();
                    }
                });
            }

            void timerCallback() override
            {
                const int now = (int) lap.raw (id);
                if (now == shown) return;
                shown = now;
                const auto& m = mc::models()[(size_t) juce::jlimit (0, (int) mc::models().size() - 1, now)];
                setButtonText (pre + m.name);
            }
        };

        //==============================================================================
        class LapidaryPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit LapidaryPanel (Lapidary& p)
                : lap (p), polar (p), response (p), mic (p, "mic", {}), with (p, "with", "Recorded with: "),
                  placing ("Placing"), circuit ("Electronics"), display ("Lapidary")
            {
                for (auto* c : { (juce::Component*) &portrait, (juce::Component*) &polar, (juce::Component*) &response, (juce::Component*) &mic,
                                 (juce::Component*) &with, (juce::Component*) &placing, (juce::Component*) &circuit, (juce::Component*) &display,
                                 (juce::Component*) &character, (juce::Component*) &body })
                    addAndMakeVisible (c);
                mic.setTitle ("Microphone");
                with.setTitle ("Recorded with");
                angle = std::make_unique<Knob> (p, "angle", "Angle");
                dist = std::make_unique<Knob> (p, "dist", "Distance");
                spl = std::make_unique<Knob> (p, "spl", "Level at capsule");
                elec = std::make_unique<Toggle> (p, "elec", "Electronics");
                noise = std::make_unique<Toggle> (p, "noise", "Self-noise");
                for (auto* c : { (juce::Component*) angle.get(), (juce::Component*) dist.get(), (juce::Component*) spl.get(), (juce::Component*) elec.get(), (juce::Component*) noise.get() })
                    addAndMakeVisible (c);
                for (int i = 0; i < mc::patternNames().size(); ++i)
                {
                    auto* b = patterns.add (new juce::TextButton (mc::patternNames()[i]));
                    b->setColour (juce::TextButton::buttonColourId, col::panelHi);
                    b->setColour (juce::TextButton::buttonOnColourId, col::accent);
                    b->setColour (juce::TextButton::textColourOffId, col::textDim);
                    b->setColour (juce::TextButton::textColourOnId, col::bg);
                    b->onClick = [this, i]
                    {
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (lap.apvts.getParameter ("pattern")))
                        {
                            rp->beginChangeGesture();
                            rp->setValueNotifyingHost (rp->convertTo0to1 ((float) i));
                            rp->endChangeGesture();
                        }
                    };
                    addAndMakeVisible (b);
                }
                // the microphone's own switch: its printed settings, shown only for a microphone that has one
                for (int i = 0; i < 4; ++i)
                {
                    auto* b = switches.add (new juce::TextButton());
                    b->setColour (juce::TextButton::buttonColourId, col::panelHi);
                    b->setColour (juce::TextButton::buttonOnColourId, col::accent);
                    b->setColour (juce::TextButton::textColourOffId, col::textDim);
                    b->setColour (juce::TextButton::textColourOnId, col::bg);
                    b->setTooltip ("The microphone's switch, as its sheet prints it");
                    b->onClick = [this, i]
                    {
                        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (lap.apvts.getParameter ("voicing")))
                        {
                            rp->beginChangeGesture();
                            rp->setValueNotifyingHost (rp->convertTo0to1 ((float) i));
                            rp->endChangeGesture();
                        }
                    };
                    addChildComponent (b);
                }
                character.setFont (tonkori::ui::font (13.0f));
                character.setColour (juce::Label::textColourId, col::text);
                character.setJustificationType (juce::Justification::topLeft);
                body.setFont (tonkori::ui::font (12.0f));
                body.setColour (juce::Label::textColourId, col::textDim);
                body.setJustificationType (juce::Justification::topLeft);
                timerCallback();
                startTimerHz (12);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto left = r.removeFromLeft (250);
                mic.setBounds (left.removeFromTop (30));
                left.removeFromTop (6);
                display.setBounds (left.removeFromTop (display.idealHeight()));
                left.removeFromTop (6);
                body.setBounds (left.removeFromBottom (34));
                character.setBounds (left.removeFromBottom (36));
                left.removeFromBottom (4);
                portrait.setBounds (left);
                r.removeFromLeft (10);
                auto bottom = r.removeFromBottom (124);
                r.removeFromBottom (8);
                auto top = r;
                auto pat = top.removeFromTop (26);
                int shownPatterns = 0;
                for (auto* b : patterns) if (b->isVisible()) ++shownPatterns;
                const int w = shownPatterns > 0 ? std::min (120, pat.getWidth() / shownPatterns) : 0;
                for (auto* b : patterns) if (b->isVisible()) b->setBounds (pat.removeFromLeft (w).reduced (2, 0));
                int shownSwitches = 0;
                for (auto* b : switches) if (b->isVisible()) ++shownSwitches;
                if (shownSwitches > 0)
                {
                    top.removeFromTop (4);
                    auto row = top.removeFromTop (26);
                    const int sw = row.getWidth() / shownSwitches;
                    for (auto* b : switches) if (b->isVisible()) b->setBounds (row.removeFromLeft (sw).reduced (2, 0));
                }
                top.removeFromTop (6);
                polar.setBounds (top.removeFromLeft (std::min (top.getHeight() + 10, top.getWidth() / 2)));
                top.removeFromLeft (8);
                response.setBounds (top);
                layoutSection (placing, bottom.removeFromLeft (bottom.getWidth() / 2 - 4), { angle.get(), dist.get() });
                bottom.removeFromLeft (8);
                auto right = bottom;
                with.setBounds (right.removeFromBottom (28));
                right.removeFromBottom (6);
                layoutSection (circuit, right, { spl.get(), elec.get(), noise.get() });
            }

        private:
            Lapidary& lap;
            Portrait portrait;
            PolarView polar;
            ResponseView response;
            MicButton mic, with;
            Section placing, circuit;
            az::AzureDisplay display;
            juce::Label character, body;
            juce::OwnedArray<juce::TextButton> patterns, switches;
            std::unique_ptr<Knob> angle, dist, spl;
            std::unique_ptr<Toggle> elec, noise;
            int lastModel = -1;

            static juce::String circuitWord (const mc::Model& m)
            {
                switch (m.circuit)
                {
                    case mc::Circuit::tube:       return "TUBE";
                    case mc::Circuit::fet:        return "FET";
                    case mc::Circuit::movingCoil: return "MOVING COIL";
                    case mc::Circuit::ribbon:     return "RIBBON";
                    case mc::Circuit::none:       break;
                }
                return "FLAT";
            }

            void timerCallback() override
            {
                const auto& m = lap.model();
                const int idx = (int) lap.raw ("mic");
                if (idx != lastModel)
                {
                    lastModel = idx;
                    portrait.show (m);
                    character.setText (m.character, juce::dontSendNotification);
                    body.setText (m.body, juce::dontSendNotification);
                    for (int i = 0; i < patterns.size(); ++i) patterns[i]->setVisible (m.hasPattern ((mc::Pattern) i));
                    for (int i = 0; i < switches.size(); ++i)
                    {
                        const bool has = i < (int) m.voicings.size();
                        switches[i]->setVisible (has);
                        if (has) switches[i]->setButtonText (m.voicings[(size_t) i].name);
                    }
                    resized();
                }
                const int pat = (int) lap.patternNow();
                for (int i = 0; i < patterns.size(); ++i) patterns[i]->setToggleState (i == pat, juce::dontSendNotification);
                // Build 71: dim what does nothing with this model and pattern
                {
                    const auto pn = lap.patternNow();
                    auto dim = [&m, pn] (juce::Component* c, const char* id)
                    {
                        const bool live = mc::controlLive (m, pn, id);
                        if (c->isEnabled() != live) { c->setEnabled (live); c->setAlpha (live ? 1.0f : 0.32f); }
                    };
                    dim (angle.get(), "angle"); dim (dist.get(), "dist"); dim (spl.get(), "spl"); dim (elec.get(), "elec"); dim (noise.get(), "noise");
                }
                const int setting = lap.targetNow().voicing;
                for (int i = 0; i < switches.size(); ++i) switches[i]->setToggleState (i == setting, juce::dontSendNotification);
                // the backlit display: what it is, where it is, how hard it is driven
                const auto deg = tonkori::numbers::upTo (lap.raw ("angle"), 1) + juce::String::fromUTF8 ("\xc2\xb0");
                const float cm = lap.raw ("dist");
                const auto distance = cm >= 100.0f ? juce::String (cm / 100.0f, 2) + " M" : tonkori::numbers::whole (cm) + " CM";
                const double thd = lap.thdAtFullScale();
                std::vector<az::AzureDisplay::Line> lines;
                lines.push_back ({ { { m.name.toUpperCase() + (setting > 0 ? "  " + m.voicings[(size_t) setting].name.toUpperCase() : juce::String()) } }, true });
                lines.push_back ({ { { circuitWord (m) + "  " + mc::patternNames()[pat].toUpperCase() + "  " + deg + "  " + distance } } });
                const bool hot = thd > 1.0;
                lines.push_back ({ { { tonkori::numbers::upTo (lap.raw ("spl"), 1) + " DB SPL AT 0 DBFS" }, { thd > 0.0 ? "  THD " + juce::String (thd, thd < 0.1 ? 3 : 2) + " %" : juce::String(), hot } } });
                display.setLines (std::move (lines));
            }
        };

        std::unique_ptr<juce::Component> Lapidary::createPanel() { return std::make_unique<LapidaryPanel> (*this); }
    }

    std::unique_ptr<Processor> makeLapidary() { return std::make_unique<Lapidary>(); }
    Info lapidaryInfo()                       { return Lapidary::info(); }
}
