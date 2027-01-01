#include "Fx64.h"
#include "FxProcessors.h"
#include "FxUI.h"
#include "KelvinDsp.h"
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <limits>

/*  Triple Point of specially prepared ocean water, "Triple Point" for short; formerly Kelvin, and still fx.kelvin
    underneath (the id, the state keys, the preset file), so sessions saved with Kelvin load unchanged.
    A Tonkori original: one temperature, from absolute zero to a million kelvin, applied to a mix. The DSP is
    src/fx/KelvinDsp.h, in 64-bit float throughout; this file is the processor around it (parameters, the
    temperature kept exactly as a double in the session, the latency it reports), its emblem, and its window: the
    temperature on a blackbody scale, the spectrum with a blackbody curve scaled into the audio band, the landmarks. */

namespace tonkori::fx
{
    namespace
    {
        namespace kv = kelvin;

        /** Up to two decimals, trailing zeros dropped; thousands grouped. */
        juce::String number (double v)
        {
            const double r = std::round (v * 100.0) / 100.0;
            juce::String s;
            if (std::abs (r) >= 1000.0 || r == std::round (r)) s = juce::String ((juce::int64) std::llround (r));
            else s = juce::String (r, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
            const bool neg = s.startsWithChar ('-');
            auto digits = neg ? s.substring (1) : s;
            const int dot = digits.indexOfChar ('.');
            auto whole = dot < 0 ? digits : digits.substring (0, dot), frac = dot < 0 ? juce::String() : digits.substring (dot);
            for (int i = whole.length() - 3; i > 0; i -= 3) whole = whole.substring (0, i) + "," + whole.substring (i);
            return (neg ? "-" : "") + whole + frac;
        }
        juce::String kelvinText (double T) { return T <= 0.0 ? juce::String ("0 K") : number (T) + " K"; }

        /** The colour of a body at T: ice below the melting point, grey at room temperature, unlit to about 700 K,
            then the blackbody's own colour (Tanner Helland's fit, 1,000 to 40,000 K), toward violet beyond. */
        juce::Colour colourAt (double T)
        {
            auto mix = [] (std::array<double, 3> a, std::array<double, 3> b, double t) { return std::array<double, 3> { a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t }; };
            auto bb = [] (double t)
            {
                t /= 100.0;
                double r, g, b;
                if (t <= 66.0) { r = 255; g = 99.4708 * std::log (t) - 161.1196; b = t <= 19.0 ? 0 : 138.5177 * std::log (t - 10.0) - 305.0448; }
                else { r = 329.6987 * std::pow (t - 60.0, -0.1332); g = 288.1222 * std::pow (t - 60.0, -0.0755); b = 255; }
                return std::array<double, 3> { juce::jlimit (0.0, 255.0, r), juce::jlimit (0.0, 255.0, g), juce::jlimit (0.0, 255.0, b) };
            };
            const std::array<double, 3> ice { 226, 248, 255 }, grey { 124, 133, 144 }, ember { 58, 24, 16 }, vio { 150, 160, 255 };
            std::array<double, 3> c;
            if (T <= kv::room) c = mix (ice, grey, kv::seg (T, 0.01, kv::room));
            else if (T <= 700.0) c = mix (grey, ember, kv::seg (T, kv::room, 700.0));
            else if (T <= 1000.0) c = mix (ember, bb (1000.0), kv::seg (T, 700.0, 1000.0));
            else if (T <= 4.0e4) c = bb (T);
            else c = mix (bb (4.0e4), vio, kv::seg (T, 4.0e4, kv::maxK));
            return juce::Colour ((juce::uint8) juce::roundToInt (c[0]), (juce::uint8) juce::roundToInt (c[1]), (juce::uint8) juce::roundToInt (c[2]));
        }

        juce::String exactText (double v) { char b[40]; std::snprintf (b, sizeof b, "%.17g", v); return b; }

        /** The emblem: where water's three phase lines meet, at the triple point. The melting line rises almost
            straight up, leaning a little left (ice is lighter than water, so pressure melts it); the boiling curve
            rises to the right; the sublimation curve falls to the left, steeper at the junction than the boiling
            curve (sublimation takes more heat). One colour, hairlines and a dot, drawn square in the area's middle. */
        void drawEmblem (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour colour)
        {
            const float s = std::min (area.getWidth(), area.getHeight());
            if (s <= 0.0f) return;
            const auto box = juce::Rectangle<float> (s, s).withCentre (area.getCentre());
            auto at = [&box] (float x, float y) { return juce::Point<float> (box.getX() + x * box.getWidth(), box.getY() + y * box.getHeight()); };
            const auto junction = at (0.45f, 0.60f);
            juce::Path lines;
            lines.startNewSubPath (junction); lines.lineTo (at (0.405f, 0.075f));                               // ice | water
            lines.startNewSubPath (junction); lines.quadraticTo (at (0.725f, 0.53f), at (0.925f, 0.175f));      // water | vapor
            lines.startNewSubPath (junction); lines.quadraticTo (at (0.25f, 0.83f), at (0.05f, 0.87f));         // ice | vapor
            g.setColour (colour);
            g.strokePath (lines, juce::PathStrokeType (std::max (1.0f, s / 14.0f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float r = std::max (1.4f, s * 0.11f);
            g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (junction));
        }
        double exactValue (const juce::String& s) { return std::strtod (s.toRawUTF8(), nullptr); }

        //==============================================================================
        class Kelvin : public Processor
        {
        public:
            static constexpr int scopeSize = 4096;

            Kelvin() : Processor (info(), layout())
            {
                for (auto id : { "temp", "noise", "mix", "auto" }) p[id] = rawPtr (id);
                // held as pointers: a lookup by name builds a string, which allocates, and the audio thread must not
                tempP = p.at ("temp"); noiseP = p.at ("noise"); mixP = p.at ("mix"); autoP = p.at ("auto");
                stamp = tempP->load();
            }

            static Info info()
            {
                Info i { "fx.kelvin", "Triple Point", "Creative & Multi-FX", "Tonkori original",
                         "One temperature from absolute zero to a million kelvin: frozen, crystalline, transparent at room temperature, then hotter, wider, saturated, ionized" };
                i.titleTail = "of specially prepared ocean water";
                i.formerly = { "Kelvin" };
                i.emblem = drawEmblem;
                i.width = 900; i.height = 500;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                juce::NormalisableRange<float> range (0.0f, 1.0e6f,
                    [] (float, float, float v) { return (float) kv::kelvinAt ((double) v); },
                    [] (float, float, float T) { return (float) kv::positionOf ((double) T); });
                l.add (floatParam ("temp", "Temperature", range, (float) kv::room, [] (float v, int) { return kelvinText ((double) v); }, "K"));
                l.add (floatParam ("noise", "Thermal noise", { 0.0f, 100.0f, 0.1f }, 0.0f, pctText, "%"));
                l.add (floatParam ("mix", "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctText, "%"));
                l.add (boolParam ("auto", "Auto-gain", true));
                return l;
            }

            //==============================================================================
            /** Sets the temperature exactly (a double): the parameter carries it as far as a float can, and the
                exact value rides beside it while the parameter stays where this put it. */
            void setKelvin (double T)
            {
                T = juce::jlimit (0.0, kv::maxK, T);
                auto* rp = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter ("temp"));
                if (rp == nullptr) return;
                exactK.store (T);
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (rp->convertTo0to1 ((float) T));
                rp->endChangeGesture();
                stamp.store (rp->convertFrom0to1 (rp->getValue()));
            }
            /** The temperature as set: exact when it was set exactly, else the parameter's. */
            double kelvinSet() const
            {
                const float pv = tempP->load();
                return pv == stamp.load() ? exactK.load() : (double) pv;
            }

            void prepare (double r, int maxBlock, int ch) override
            {
                numCh = juce::jmin (ch, maxChannels);
                widen.prepare (numCh, 1, maxBlock);
                engine.prepare (r);
                extra.prepare (maxChannels, kv::latency + 2);
                for (auto& v : scope) v.store (0.0);
                scopePos.store (0);
            }

            void resetState() override { engine.reset(); extra.clear(); }
            bool processesInDouble() const override { return true; }
            int currentLatency() const override { return kv::latency; }
            double getTailLengthSeconds() const override { return tail.load(); }

            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override
            {
                widen.run (io, nullptr, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>*) { render (d); });
            }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { render (io); }

            void render (juce::AudioBuffer<double>& io)
            {
                const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
                if (ch <= 0 || n <= 0) return;

                kv::Engine::Controls c;
                const float pv = tempP->load();
                c.exactKelvin = pv == stamp.load() ? exactK.load() : -1.0;
                c.position = kv::positionOf ((double) pv);
                c.noise = (double) noiseP->load() * 0.01;
                c.mix = (double) mixP->load() * 0.01;
                c.autoGain = autoP->load() > 0.5f;
                engine.setControls (c);
                engine.process (io.getWritePointer (0), ch > 1 ? io.getWritePointer (1) : nullptr, n);

                // channels past the pair pass through, 32 samples late like the rest (exact)
                if (ch > 2)
                    for (int i = 0; i < n; ++i)
                    {
                        for (int k = 2; k < ch; ++k)
                        {
                            auto* d = io.getWritePointer (k);
                            extra.write (k, d[i]);
                            d[i] = extra.tap (k, kv::latency);
                        }
                        extra.advance();
                    }

                // what the window shows
                int sp = scopePos.load (std::memory_order_relaxed);
                const auto* l = io.getReadPointer (0);
                const auto* r = ch > 1 ? io.getReadPointer (1) : l;
                for (int i = 0; i < n; ++i) { scope[(size_t) sp].store (0.5 * (l[i] + r[i]), std::memory_order_relaxed); sp = (sp + 1) & (scopeSize - 1); }
                scopePos.store (sp, std::memory_order_release);
                shownK.store (engine.kelvinNow(), std::memory_order_relaxed); tell (0, engine.kelvinNow() + 1.0);      // (one more, so that absolute zero is not "nothing said yet")
                shownGain.store (engine.autoGainDb(), std::memory_order_relaxed);
                tail.store (engine.tailSeconds(), std::memory_order_relaxed);
            }

            void writeExtraState (juce::ValueTree& t) const override
            {
                t.setProperty ("kelvinExact", exactText (exactK.load()), nullptr);
                t.setProperty ("kelvinStamp", exactText ((double) stamp.load()), nullptr);
            }
            void readExtraState (const juce::ValueTree& t) override
            {
                if (! t.hasProperty ("kelvinExact")) { exactK.store ((double) tempP->load()); stamp.store (tempP->load()); return; }
                const double T = exactValue (t["kelvinExact"].toString());
                const float savedStamp = (float) exactValue (t["kelvinStamp"].toString());
                const float now = tempP->load();
                // the parameter comes back through its normalised value, which can move it by a float's last bit
                const bool same = std::abs (now - savedStamp) <= 4.0f * std::numeric_limits<float>::epsilon() * juce::jmax (1.0f, std::abs (savedStamp));
                exactK.store (same ? T : (double) now);
                stamp.store (now);
            }

            std::unique_ptr<juce::Component> createPanel() override;

            std::map<juce::String, std::atomic<float>*> p;
            std::array<std::atomic<double>, scopeSize> scope {};
            std::atomic<int> scopePos { 0 };
            std::atomic<double> shownK { kv::room }, shownGain { 0.0 }, tail { 0.0 };

        private:
            std::atomic<float>* tempP = nullptr, * noiseP = nullptr, * mixP = nullptr, * autoP = nullptr;
            int numCh = 2;
            Widen widen;
            kv::Engine engine;
            Ring extra;
            std::atomic<double> exactK { kv::room };
            std::atomic<float> stamp { 0.0f };
        };

        //==============================================================================
        /** The temperature on a blackbody scale: drag, wheel or arrow keys; near a landmark it lands on it exactly;
            double-click for room temperature. */
        class Scale : public juce::Component, private juce::Timer
        {
        public:
            explicit Scale (Kelvin& k) : kel (k)
            {
                setWantsKeyboardFocus (true);
                setTitle ("Temperature");
                setDescription ("From 0 K to 1,000,000 K on a log scale; transparent from 273.15 K to 293.15 K; the triple point of water marked at 273.16 K");
                startTimerHz (30);
            }

            void paint (juce::Graphics& g) override
            {
                auto r = bar();
                juce::ColourGradient grad (colourAt (0.0), r.getX(), 0, colourAt (kv::maxK), r.getRight(), 0, false);
                for (int i = 1; i < 64; ++i) grad.addColour (i / 64.0, colourAt (kv::kelvinAt (i / 64.0)));
                g.setGradientFill (grad);
                g.fillRoundedRectangle (r, 8.0f);
                // the transparent band
                const float x0 = xOf (kv::melt), x1 = xOf (kv::room);
                g.setColour (juce::Colours::black.withAlpha (0.35f));
                g.drawRect (juce::Rectangle<float> (x0, r.getY(), juce::jmax (2.0f, x1 - x0), r.getHeight()), 1.0f);
                // landmarks
                g.setColour (juce::Colours::black.withAlpha (0.55f));
                for (auto& lm : kv::landmarks()) g.fillRect (juce::Rectangle<float> (xOf (lm.kelvin) - 0.5f, r.getBottom() - 9.0f, 1.0f, 9.0f));
                // the pointer
                const float x = xOf (kel.kelvinSet());
                const auto glow = colourAt (kel.kelvinSet());
                g.setColour (glow.withAlpha (0.45f));
                g.fillRoundedRectangle (juce::Rectangle<float> (x - 8.0f, r.getY() - 8.0f, 16.0f, r.getHeight() + 16.0f), 8.0f);
                g.setColour (col::bg);
                g.fillRoundedRectangle (juce::Rectangle<float> (x - 5.0f, r.getY() - 6.0f, 10.0f, r.getHeight() + 12.0f), 5.0f);
                g.setColour (juce::Colours::white);
                g.fillRoundedRectangle (juce::Rectangle<float> (x - 3.0f, r.getY() - 4.0f, 6.0f, r.getHeight() + 8.0f), 3.0f);
                if (hasKeyboardFocus (false)) { g.setColour (col::text.withAlpha (0.6f)); g.drawRoundedRectangle (r.expanded (3.0f), 9.0f, 1.0f); }
                // decades
                g.setFont (tonkori::ui::font (12.0f));
                g.setColour (col::textDim);
                const std::pair<double, const char*> dec[] { { 0.0, "0 K" }, { 1.0, "1 K" }, { 100.0, "100 K" }, { 1.0e4, "10,000 K" }, { 1.0e6, "1,000,000 K" } };
                for (auto& d : dec)
                {
                    const float dx = xOf (d.first);
                    auto just = d.first <= 0.0 ? juce::Justification::centredLeft : (d.first >= kv::maxK ? juce::Justification::centredRight : juce::Justification::centred);
                    auto box = juce::Rectangle<float> (dx - 80.0f, r.getBottom() + 6.0f, 160.0f, 16.0f);
                    if (d.first <= 0.0) box.setX (dx);
                    if (d.first >= kv::maxK) box.setRight (dx);
                    g.drawText (d.second, box, just);
                }
                // the triple point (273.16 K): the emblem's dot under its tick, filled only when the temperature is
                // exactly there (the Room tick is a few pixels away, so the dot sits below the bar, clear of the pointer)
                const auto dot = tripleDot();
                if (kv::atTriplePoint (kel.kelvinSet())) { g.setColour (col::text); g.fillEllipse (dot); }
                else { g.setColour (col::textDim); g.drawEllipse (dot.reduced (0.5f), 1.0f); }
            }

            /** Where the triple point's dot is drawn (for the window's check). */
            juce::Rectangle<float> tripleDot() const { return juce::Rectangle<float> (5.0f, 5.0f).withCentre ({ xOf (kv::triple), bar().getBottom() + 11.0f }); }

            void mouseDown (const juce::MouseEvent& e) override
            {
                if (auto* rp = kel.apvts.getParameter ("temp")) rp->beginChangeGesture();
                dragging = true;
                setFromX ((float) e.position.x);
            }
            void mouseDrag (const juce::MouseEvent& e) override { setFromX ((float) e.position.x); }
            void mouseUp (const juce::MouseEvent&) override { if (auto* rp = kel.apvts.getParameter ("temp")) rp->endChangeGesture(); dragging = false; }
            void mouseDoubleClick (const juce::MouseEvent&) override { kel.setKelvin (kv::room); }
            void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { nudge ((w.deltaY - w.deltaX) * 0.01); }
            bool keyPressed (const juce::KeyPress& k) override
            {
                const double step = k.getModifiers().isShiftDown() ? 0.0005 : 0.005;
                if (k.isKeyCode (juce::KeyPress::rightKey) || k.isKeyCode (juce::KeyPress::upKey)) { nudge (step); return true; }
                if (k.isKeyCode (juce::KeyPress::leftKey) || k.isKeyCode (juce::KeyPress::downKey)) { nudge (-step); return true; }
                if (k.isKeyCode (juce::KeyPress::homeKey)) { kel.setKelvin (0.0); return true; }
                if (k.isKeyCode (juce::KeyPress::endKey)) { kel.setKelvin (kv::maxK); return true; }
                return false;
            }

        private:
            Kelvin& kel;
            bool dragging = false;
            double last = -1;

            juce::Rectangle<float> bar() const { return getLocalBounds().toFloat().reduced (10.0f, 0).withTrimmedTop (10.0f).withTrimmedBottom (26.0f); }
            float xOf (double T) const { auto r = bar(); return r.getX() + (float) kv::positionOf (T) * r.getWidth(); }

            void setFromX (float x)
            {
                auto r = bar();
                const double pos = juce::jlimit (0.0, 1.0, (double) ((x - r.getX()) / r.getWidth()));
                double T = kv::kelvinAt (pos);
                for (auto& lm : kv::landmarks()) if (std::abs (xOf (lm.kelvin) - x) < 6.0f) T = lm.kelvin;     // lands on a landmark exactly
                kel.setKelvin (T);
            }
            void nudge (double dp)
            {
                const double now = kv::positionOf (kel.kelvinSet());
                kel.setKelvin (now <= 0.0 && dp > 0.0 ? 0.01 : (now + dp <= 0.0 ? 0.0 : kv::kelvinAt (now + dp)));
            }
            void timerCallback() override { const double k = kel.kelvinSet(); if (k != last) { last = k; repaint(); } }
        };

        //==============================================================================
        /** The output's spectrum (Hann window, 4096-point FFT, in double), coloured by the temperature, under a
            blackbody curve at that temperature scaled so 293.15 K peaks at 1 kHz (Wien's law: the peak moves with T). */
        class Spectrum : public juce::Component, private juce::Timer
        {
        public:
            explicit Spectrum (Kelvin& k) : kel (k)
            {
                buf.resize (fftN);
                spec.assign (fftN / 2, -140.0);
                win.resize (fftN);
                for (int i = 0; i < fftN; ++i) win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * kv::pi * i / (fftN - 1));
                startTimerHz (24);
            }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::lane);
                g.fillRoundedRectangle (r, 6.0f);
                g.setColour (col::line);
                g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                const double T = kel.shownK.load();
                const auto c = col::inkOn (colourAt (T).withAlpha (1.0f), col::lane, 3.0f);      // (a hot colour is near white: it was not seen on paper)
                auto xOf = [&] (double f) { return r.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * r.getWidth(); };
                g.setFont (tonkori::ui::font (11.0f));
                for (auto& [f, t] : { std::pair<double, const char*> { 100.0, "100 Hz" }, { 1000.0, "1 kHz" }, { 10000.0, "10 kHz" } })
                {
                    g.setColour (col::line);
                    g.drawVerticalLine ((int) xOf (f), r.getY(), r.getBottom());
                    g.setColour (col::textFaint);
                    g.drawText (t, juce::Rectangle<float> (xOf (f) + 4.0f, r.getBottom() - 16.0f, 60.0f, 14.0f), juce::Justification::centredLeft);
                }
                // the spectrum
                juce::Path p;
                const double rate = kel.getSampleRate() > 0 ? kel.getSampleRate() : 48000.0;
                bool started = false;
                const int points = 240;
                for (int k = 0; k < points; ++k)
                {
                    // each point the loudest bin in its 1/24 octave (the low end interpolates between bins)
                    const double f = 20.0 * std::pow (1000.0, k / (double) (points - 1));
                    const double lo = f * std::pow (2.0, -1.0 / 48.0), hi = f * std::pow (2.0, 1.0 / 48.0);
                    const int b0 = juce::jlimit (1, fftN / 2 - 1, (int) std::floor (lo * fftN / rate)), b1 = juce::jlimit (b0, fftN / 2 - 1, (int) std::ceil (hi * fftN / rate));
                    double db = -140.0;
                    for (int b = b0; b <= b1; ++b) db = std::max (db, spec[(size_t) b]);
                    const float x = xOf (f), y = r.getBottom() - (float) juce::jlimit (0.0, 1.0, (db + 100.0) / 90.0) * r.getHeight() * 0.9f;
                    if (! started) { p.startNewSubPath (x, y); started = true; } else p.lineTo (x, y);
                }
                if (started)
                {
                    juce::Path fill (p);
                    fill.lineTo (r.getRight(), r.getBottom()); fill.lineTo (r.getX(), r.getBottom()); fill.closeSubPath();
                    g.setGradientFill (juce::ColourGradient (c.withAlpha (0.45f), 0, r.getY(), c.withAlpha (0.0f), 0, r.getBottom(), false));
                    g.fillPath (fill);
                    g.setColour (c);
                    g.strokePath (p, juce::PathStrokeType (1.5f));
                }
                // the blackbody, scaled into the audio band
                if (T > 0.0)
                {
                    std::array<double, 160> v {};
                    double mx = 0;
                    for (int i = 0; i < 160; ++i)
                    {
                        const double f = 20.0 * std::pow (1000.0, i / 159.0), x = 0.8267 * f / T;
                        v[(size_t) i] = x > 700.0 ? 0.0 : f * f * f / std::expm1 (x);
                        mx = std::max (mx, v[(size_t) i]);
                    }
                    if (mx > 0)
                    {
                        juce::Path bb;
                        for (int i = 0; i < 160; ++i)
                        {
                            const float x = r.getX() + r.getWidth() * (float) i / 159.0f, y = r.getBottom() - (float) (v[(size_t) i] / mx) * r.getHeight() * 0.82f - r.getHeight() * 0.06f;
                            if (i == 0) bb.startNewSubPath (x, y); else bb.lineTo (x, y);
                        }
                        juce::Path dashed;
                        const float dashes[] { 6.0f, 5.0f };
                        juce::PathStrokeType (1.2f).createDashedStroke (dashed, bb, dashes, 2);
                        g.setColour (c.withAlpha (0.6f));
                        g.fillPath (dashed);
                    }
                }
                g.setColour (col::textDim);
                g.drawText ("Output spectrum; dashed: a blackbody at this temperature, scaled so 293.15 K peaks at 1 kHz",
                            r.reduced (10.0f, 6.0f).removeFromTop (14.0f), juce::Justification::centredLeft);
            }

        private:
            static constexpr int fftN = 4096;
            Kelvin& kel;
            std::vector<std::complex<double>> buf;
            std::vector<double> spec, win;

            void fft()
            {
                const int n = fftN;
                for (int i = 1, j = 0; i < n; ++i)
                {
                    int bit = n >> 1;
                    for (; j & bit; bit >>= 1) j ^= bit;
                    j ^= bit;
                    if (i < j) std::swap (buf[(size_t) i], buf[(size_t) j]);
                }
                for (int len = 2; len <= n; len <<= 1)
                {
                    const std::complex<double> w (std::cos (-2.0 * kv::pi / len), std::sin (-2.0 * kv::pi / len));
                    for (int i = 0; i < n; i += len)
                    {
                        std::complex<double> wk (1.0, 0.0);
                        for (int k = 0; k < len / 2; ++k)
                        {
                            const auto a = buf[(size_t) (i + k)], b = buf[(size_t) (i + k + len / 2)] * wk;
                            buf[(size_t) (i + k)] = a + b;
                            buf[(size_t) (i + k + len / 2)] = a - b;
                            wk *= w;
                        }
                    }
                }
            }

            void timerCallback() override
            {
                const int end = kel.scopePos.load (std::memory_order_acquire);
                for (int i = 0; i < fftN; ++i)
                    buf[(size_t) i] = { kel.scope[(size_t) ((end - fftN + i) & (Kelvin::scopeSize - 1))].load (std::memory_order_relaxed) * win[(size_t) i], 0.0 };
                fft();
                for (int b = 1; b < fftN / 2; ++b)
                {
                    const double db = 20.0 * std::log10 (std::abs (buf[(size_t) b]) * 4.0 / fftN + 1.0e-12);
                    spec[(size_t) b] = db > spec[(size_t) b] ? db : spec[(size_t) b] * 0.85 + db * 0.15;
                }
                repaint();
            }
        };

        //==============================================================================
        class KelvinPanel : public juce::Component, private juce::Timer
        {
        public:
            explicit KelvinPanel (Kelvin& k) : kel (k), scale (k), spectrum (k), blend ("Blend")
            {
                for (auto* l : { &bigT, &phase, &physics, &what })
                {
                    l->setColour (juce::Label::textColourId, col::text);
                    addAndMakeVisible (*l);
                }
                bigT.setFont (tonkori::ui::fontMedium (34.0f));
                phase.setFont (tonkori::ui::font (14.0f));
                phase.setColour (juce::Label::textColourId, col::textDim);
                physics.setFont (tonkori::ui::font (13.0f));
                physics.setColour (juce::Label::textColourId, col::textDim);
                physics.setJustificationType (juce::Justification::centredRight);
                what.setFont (tonkori::ui::font (13.0f));
                what.setColour (juce::Label::textColourId, col::textDim);
                what.setJustificationType (juce::Justification::topLeft);
                addAndMakeVisible (spectrum);
                addAndMakeVisible (scale);
                for (auto& lm : kv::landmarks())
                {
                    auto* b = marks.add (new juce::TextButton (lm.name));
                    b->setTooltip (juce::String (lm.name) + ": " + kelvinText (lm.kelvin));
                    b->setColour (juce::TextButton::buttonColourId, col::panelHi);
                    b->setColour (juce::TextButton::textColourOffId, col::textDim);
                    const double T = lm.kelvin;
                    b->onClick = [this, T] { kel.setKelvin (T); };
                    addAndMakeVisible (b);
                }
                addAndMakeVisible (blend);
                mix = std::make_unique<Knob> (k, "mix", "Mix");
                noise = std::make_unique<Knob> (k, "noise", "Thermal noise");
                autoGain = std::make_unique<Toggle> (k, "auto", "Auto-gain");
                for (auto* c : { (juce::Component*) mix.get(), (juce::Component*) noise.get(), (juce::Component*) autoGain.get() }) addAndMakeVisible (c);
                timerCallback();
                startTimerHz (12);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                auto top = r.removeFromTop (44);
                bigT.setBounds (top.removeFromLeft (220));
                physics.setBounds (top.removeFromRight (360));
                phase.setBounds (top);
                r.removeFromTop (4);
                spectrum.setBounds (r.removeFromTop (juce::jmax (90, r.getHeight() - 250)));
                r.removeFromTop (4);
                scale.setBounds (r.removeFromTop (78));
                auto row = r.removeFromTop (30);
                // each as wide as its name asks for
                float needs = 0.0f, at = (float) row.getX();
                for (auto* b : marks) needs += cellNeeds (b);
                for (auto* b : marks)
                {
                    const float next = at + (float) row.getWidth() * cellNeeds (b) / juce::jmax (1.0f, needs);
                    b->setBounds (juce::Rectangle<int>::leftTopRightBottom (juce::roundToInt (at) + 2, row.getY() + 2, juce::roundToInt (next) - 2, row.getBottom() - 2));
                    at = next;
                }
                r.removeFromTop (8);
                auto bottom = r;
                layoutSection (blend, bottom.removeFromLeft (330), { mix.get(), noise.get(), autoGain.get() });
                bottom.removeFromLeft (12);
                what.setBounds (bottom.reduced (4, 6));
            }

        private:
            Kelvin& kel;
            Scale scale;
            Spectrum spectrum;
            Section blend;
            juce::Label bigT, phase, physics, what;
            juce::OwnedArray<juce::TextButton> marks;
            std::unique_ptr<Knob> mix, noise;
            std::unique_ptr<Toggle> autoGain;

            void timerCallback() override
            {
                const double T = kel.kelvinSet();
                const auto& ph = kv::phaseOf (T);
                const auto a = kv::amountsAt (T, kel.raw ("noise") * 0.01);
                bigT.setText (kelvinText (T), juce::dontSendNotification);
                bigT.setColour (juce::Label::textColourId, kelvinWordColour (T));
                const auto celsius = T < 1.0e4 ? "   " + number (T - 273.15) + " " + juce::String::fromUTF8 ("\xc2\xb0") + "C" : juce::String();
                if (kv::atTriplePoint (T))   // ice, water and vapor in equilibrium (and transparent, as the line below says)
                    phase.setText ("Ice, water and vapor, all at once" + celsius, juce::dontSendNotification);
                else
                    phase.setText (juce::String (ph.name) + celsius + (a.neutral() ? "   transparent" : ""), juce::dontSendNotification);
                const double noiseDb = a.noise > 0.0 ? 20.0 * std::log10 (a.noise * 0.57735) : -999.0;
                physics.setText ("Sound " + juce::String (juce::roundToInt (a.soundMs)) + " m/s   Echo " + (a.freeze ? juce::String ("frozen 2.5 s") : juce::String (juce::roundToInt (a.echoS * 1000.0)) + " ms")
                                     + "   Noise " + (noiseDb > -900.0 ? juce::String (juce::roundToInt (noiseDb)) + " dBFS" : juce::String ("off"))
                                     + "   Auto-gain " + (kel.raw ("auto") > 0.5f ? juce::String (kel.shownGain.load(), 1) + " dB" : juce::String ("off")),
                                 juce::dontSendNotification);
                what.setText (ph.what, juce::dontSendNotification);
                for (int i = 0; i < marks.size(); ++i)
                    marks[i]->setColour (juce::TextButton::textColourOffId, std::abs (kv::landmarks()[(size_t) i].kelvin - T) < 1.0e-9 ? col::text : col::textDim);
            }
        };

        std::unique_ptr<juce::Component> Kelvin::createPanel() { return std::make_unique<KelvinPanel> (*this); }
    }

    std::unique_ptr<Processor> makeKelvin() { return std::make_unique<Kelvin>(); }
    Info kelvinInfo()                       { return Kelvin::info(); }

    juce::Colour kelvinWordColour (double T)
    {
        // the colour of the heat, moved until it can be read on this scheme (ice was white on paper)
        return T > kv::room && T < 900.0 ? col::text : col::inkOn (colourAt (T).withAlpha (1.0f), col::bg, 3.2f);
    }

    void kelvinSetForTest (Processor& p, double kelvin) { if (auto* k = dynamic_cast<Kelvin*> (&p)) k->setKelvin (kelvin); }
    double kelvinExactForTest (Processor& p)          { if (auto* k = dynamic_cast<Kelvin*> (&p)) return k->kelvinSet(); return -1.0; }
}
