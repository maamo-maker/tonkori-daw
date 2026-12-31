#pragma once

#include "FxUI.h"
#include "dsp/Filters.h"

/*  The EQ engine shared by the Parametric, Graphic and Precision EQs and the Channel and Bus
    strips: bands described by parameters (on, type, frequency, gain, Q, slope), designed with the
    matched filters in Filters.h, smoothed while they move (frequency and Q glide in log steps,
    gain in dB, every 32 samples) and cross-faded when a band is switched or changes type, so
    nothing clicks. The curve view draws the response with the band nodes and a spectrum. */

namespace tonkori::fx
{
    using dsp::Shape;

    inline const juce::StringArray& shapeNames()
    {
        static const juce::StringArray n { "Bell", "Low shelf", "High shelf", "High-pass", "Low-pass", "Notch", "Band-pass" };
        return n;
    }

    inline const juce::StringArray& slopeNames()
    {
        static const juce::StringArray n { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" };
        return n;
    }

    inline int slopeDb (int index) { static const int s[] { 6, 12, 18, 24, 36, 48 }; return s[juce::jlimit (0, 5, index)]; }

    struct BandSpec
    {
        juce::String prefix;            // "b1."
        std::vector<Shape> shapes;      // the types this band offers (first = default unless defType)
        int defType = 0;
        float freq = 1000, gain = 0, q = 0.707f;
        float qMin = 0.1f, qMax = 40.0f;
        bool defOn = true;
        int defSlope = 1;
        juce::Colour colour;
        bool fixedFreq = false;         // graphic EQ: frequency and type are not parameters
    };

    inline bool hasGain (Shape s)  { return s == Shape::bell || s == Shape::lowShelf || s == Shape::highShelf; }
    inline bool hasSlope (Shape s) { return s == Shape::highPass || s == Shape::lowPass; }

    inline void addBandParams (Layout& l, const BandSpec& b, const juce::String& label)
    {
        l.add (boolParam (b.prefix + "on", label + " on", b.defOn));
        if (! b.fixedFreq)
        {
            if (b.shapes.size() > 1)
            {
                juce::StringArray names;
                for (auto s : b.shapes) names.add (shapeNames()[(int) s]);
                l.add (choiceParam (b.prefix + "type", label + " type", names, b.defType));
            }
            l.add (floatParam (b.prefix + "freq", label + " frequency", logRange (10.0f, 40000.0f, 1000.0f), b.freq, hzText, "Hz"));
        }
        l.add (dbParam (b.prefix + "gain", label + " gain", -24.0f, 24.0f, b.gain));
        if (! b.fixedFreq)
        {
            l.add (floatParam (b.prefix + "q", label + " Q", logRange (b.qMin, b.qMax, 1.0f), b.q, qText));
            bool anySlope = false;
            for (auto s : b.shapes) anySlope = anySlope || hasSlope (s);
            if (anySlope) l.add (choiceParam (b.prefix + "slope", label + " slope", slopeNames(), b.defSlope));
        }
    }

    /** Current parameter values of a band (message or audio thread). */
    struct BandValues
    {
        bool on = true; Shape shape = Shape::bell; double freq = 1000, gain = 0, q = 0.707; int slope = 12;
    };

    struct BandParamRefs
    {
        std::atomic<float>* on = nullptr, * type = nullptr, * freq = nullptr, * gain = nullptr, * q = nullptr, * slope = nullptr;
        BandSpec spec;

        void bind (juce::AudioProcessorValueTreeState& s, const BandSpec& b)
        {
            spec = b;
            on = liveValue (s, b.prefix + "on");
            type = liveValue (s, b.prefix + "type");
            freq = liveValue (s, b.prefix + "freq");
            gain = liveValue (s, b.prefix + "gain");
            q = liveValue (s, b.prefix + "q");
            slope = liveValue (s, b.prefix + "slope");
        }

        BandValues read() const
        {
            BandValues v;
            v.on = on == nullptr || on->load() > 0.5f;
            v.shape = type != nullptr ? spec.shapes[(size_t) juce::jlimit (0, (int) spec.shapes.size() - 1, (int) type->load())] : spec.shapes.front();
            v.freq = freq != nullptr ? freq->load() : spec.freq;
            v.gain = gain != nullptr ? gain->load() : 0.0;
            v.q = q != nullptr ? q->load() : spec.q;
            v.slope = slope != nullptr ? slopeDb ((int) slope->load()) : 12;
            return v;
        }
    };

    //==============================================================================
    class EqEngine
    {
    public:
        static constexpr int maxBands = 10;

        void bind (juce::AudioProcessorValueTreeState& s, const std::vector<BandSpec>& specs)
        {
            bands.clear();
            for (auto& sp : specs)
            {
                bands.emplace_back();
                bands.back().refs.bind (s, sp);
            }
        }

        size_t numBands() const { return bands.size(); }
        const BandParamRefs& refs (size_t i) const { return bands[i].refs; }

        void prepare (double r, int channels)
        {
            rate = r;
            numCh = juce::jlimit (1, maxChannels, channels);
            glide = 1.0 - std::exp (-32.0 / (0.025 * rate));
            fade = 1.0 / (0.015 * rate);
            for (auto& b : bands)
            {
                const auto v = b.refs.read();
                b.cur = v;
                b.mix = v.on ? 1.0 : 0.0;
                b.pendingShape = v.shape; b.pendingSlope = v.slope;
                b.runner.set (dsp::designBand (v.shape, v.freq, v.q, v.gain, v.slope, rate));
                b.runner.reset();
            }
        }

        void reset() { for (auto& b : bands) b.runner.reset(); }

        template<typename SampleType>   // the filters run in 64-bit; the block may be 64-bit (main line, 16 Dec) or 32-bit
        void process (juce::AudioBuffer<SampleType>& io)
        {
            const int n = io.getNumSamples(), ch = juce::jmin (numCh, io.getNumChannels());
            for (int start = 0; start < n; start += 32)
            {
                const int len = juce::jmin (32, n - start);
                for (auto& b : bands) update (b);

                for (auto& b : bands)
                {
                    if (b.mix <= 0.0 && b.mixTarget <= 0.0) continue;
                    if (b.identity) { b.mix = b.mixTarget; continue; }   // a 0 dB bell or shelf: nothing to do (bit-exact)
                    for (int c = 0; c < ch; ++c)
                    {
                        auto* d = io.getWritePointer (c, start);
                        double m = b.mix;
                        for (int i = 0; i < len; ++i)
                        {
                            const double x = (double) d[i];
                            const double y = b.runner.process (c, x);
                            if (m >= 1.0 && b.mixTarget >= 1.0) d[i] = (SampleType) y;
                            else
                            {
                                m = juce::jlimit (0.0, 1.0, m + (b.mixTarget > m ? fade : -fade));
                                d[i] = (SampleType) (x + m * (y - x));
                            }
                        }
                        if (c == ch - 1) b.mix = m;
                    }
                    if (b.mix <= 0.0 && b.mixTarget <= 0.0) b.runner.reset();
                }
            }
        }

        /** The same, of the values as they stand (the window's figure). */
        double responseNow (double hz, double rate) const
        {
            double m = 1.0; for (auto& b : bands) if (const auto v = b.params.read(); v.on) m *= dsp::designBand (v.shape, v.freq, v.q, v.gain, v.slope, rate).magnitude (hz, rate);
            return dsp::gainToDb (m);
        }
        /** Response (dB) of the parameter values at a frequency (for displays). */
        static double responseDb (const std::vector<BandValues>& vals, double hz, double rate)
        {
            double m = 1.0;
            for (auto& v : vals)
                if (v.on) m *= dsp::designBand (v.shape, v.freq, v.q, v.gain, v.slope, rate).magnitude (hz, rate);
            return dsp::gainToDb (m);
        }

    private:
        struct Band
        {
            BandParamRefs refs;
            BandValues cur;
            dsp::BandRunner<maxChannels> runner;
            double mix = 1.0, mixTarget = 1.0;
            bool identity = false;
            Shape pendingShape = Shape::bell; int pendingSlope = 12;
        };

        std::vector<Band> bands;
        double rate = 48000, glide = 0.01, fade = 0.001;
        int numCh = 2;

        void update (Band& b)
        {
            const auto t = b.refs.read();
            // type or slope change: fade out, switch, fade back in
            const bool structural = t.shape != b.cur.shape || t.slope != b.cur.slope;
            b.mixTarget = t.on && ! structural ? 1.0 : 0.0;
            if (structural && b.mix <= 0.0)
            {
                b.cur = t;
                b.runner.set (dsp::designBand (t.shape, t.freq, t.q, t.gain, t.slope, rate));
                b.runner.reset();
                b.mixTarget = t.on ? 1.0 : 0.0;
                return;
            }

            const double f = b.cur.freq * std::pow (t.freq / b.cur.freq, glide);
            const double q = b.cur.q * std::pow (t.q / b.cur.q, glide);
            const double g = b.cur.gain + (t.gain - b.cur.gain) * glide;
            const bool moved = std::abs (std::log (t.freq / b.cur.freq)) > 1e-5 || std::abs (std::log (t.q / b.cur.q)) > 1e-5 || std::abs (t.gain - b.cur.gain) > 1e-4;
            if (moved)
            {
                const bool close = std::abs (std::log (t.freq / f)) < 1e-4 && std::abs (std::log (t.q / q)) < 1e-4 && std::abs (t.gain - g) < 1e-3;
                b.cur.freq = close ? t.freq : f;
                b.cur.q = close ? t.q : q;
                b.cur.gain = close ? t.gain : g;
                b.runner.set (dsp::designBand (b.cur.shape, b.cur.freq, b.cur.q, b.cur.gain, b.cur.slope, rate));
            }
            b.cur.on = t.on;
            const bool wasIdentity = b.identity;
            b.identity = hasGain (b.cur.shape) && std::abs (b.cur.gain) < 1e-9 && std::abs (t.gain) < 1e-9;
            if (b.identity && ! wasIdentity) b.runner.reset();
        }
    };

    //==============================================================================
    /** Response curve with draggable band nodes and a spectrum behind it.
        Drag a node: frequency and gain (for pass filters and notches: frequency and Q).
        Right-drag or the wheel: Q. Double-click a node: band on / off. */
    class EqCurve : public juce::Component, private juce::Timer
    {
    public:
        EqCurve (Processor& p, std::vector<BandSpec> s, SpectrumTap* tap = nullptr, float range = 24.0f)
            : proc (p), specs (std::move (s)), spectrum (tap), dbRange (range)
        {
            for (auto& sp : specs) { refs.emplace_back(); refs.back().bind (p.apvts, sp); }
            startTimerHz (30);
        }

        std::function<void (int)> onBandSelected;

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::bg.darker (0.15f));
            g.fillRoundedRectangle (r, 5.0f);

            // grid
            g.setFont (mono (9.5f));
            for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
            {
                const float x = xForFreq (f);
                g.setColour (col::line.withAlpha (0.6f));
                g.drawVerticalLine (juce::roundToInt (x), r.getY(), r.getBottom());
            }
            const float step = dbRange > 12.0f ? 6.0f : 3.0f;
            for (float db = -dbRange; db <= dbRange + 0.01f; db += step)
            {
                const float y = yForDb (db);
                g.setColour (std::abs (db) < 0.01f ? col::lineStrong : col::line.withAlpha (0.5f));
                g.drawHorizontalLine (juce::roundToInt (y), r.getX(), r.getRight());
            }

            // spectrum
            if (spectrum != nullptr && ! specDb.empty())
            {
                juce::Path sp;
                for (size_t i = 0; i < specDb.size(); ++i)
                {
                    const float x = xForFreq (freqs[i]);
                    const float y = juce::jmap (juce::jlimit (-90.0f, 0.0f, specDb[i]), -90.0f, 0.0f, r.getBottom(), r.getY() + r.getHeight() * 0.15f);
                    if (i == 0) sp.startNewSubPath (x, r.getBottom());
                    sp.lineTo (x, y);
                }
                sp.lineTo (r.getRight(), r.getBottom());
                sp.closeSubPath();
                const auto hues = spectral::octaves (r.getX(), r.getRight(), 20.0, topFreq(), col::bg.darker (0.15f), 0.5f);
                spectral::fillUnder (g, sp, hues, col::textDim.withAlpha (0.12f));
            }
            spectral::key (g, r.withTop (r.getBottom() - 2.5f).reduced (4.0f, 0.0f), spectral::octaves (r.getX(), r.getRight(), 20.0, topFreq(), col::bg.darker (0.15f), 1.0f));

            const double rate = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
            std::vector<BandValues> vals;
            for (auto& rf : refs) vals.push_back (rf.read());

            // per band (selected one stronger)
            for (size_t b = 0; b < vals.size(); ++b)
            {
                if (! vals[b].on) continue;
                juce::Path bp;
                for (size_t i = 0; i < freqs.size(); ++i)
                {
                    const double db = EqEngine::responseDb ({ vals[b] }, freqs[i], rate);
                    const float y = yForDb ((float) db);
                    if (i == 0) bp.startNewSubPath (xForFreq (freqs[i]), y); else bp.lineTo (xForFreq (freqs[i]), y);
                }
                g.setColour (specs[b].colour.withAlpha ((int) b == selected ? 0.55f : 0.22f));
                g.strokePath (bp, juce::PathStrokeType ((int) b == selected ? 1.5f : 1.0f));
            }

            // total
            juce::Path tot;
            for (size_t i = 0; i < freqs.size(); ++i)
            {
                const float y = yForDb ((float) EqEngine::responseDb (vals, freqs[i], rate));
                if (i == 0) tot.startNewSubPath (xForFreq (freqs[i]), y); else tot.lineTo (xForFreq (freqs[i]), y);
            }
            g.setColour (col::text);
            g.strokePath (tot, juce::PathStrokeType (2.0f));

            // the scales' words, over the curves: decibels down the left, where no band's node begins, pitches along the foot
            {
                g.setFont (mono (9.5f));
                const auto ground = col::bg.darker (0.15f);
                for (float db = -dbRange; db <= dbRange + 0.01f; db += step)
                    if (const float y = yForDb (db); y > r.getY() + 7.0f && y < r.getBottom() - 21.0f)
                        plated (g, (db > 0 ? "+" : "") + tonkori::numbers::upTo (db, 1), { r.getX() + 4.0f, y - 6.0f, 27.0f, 12.0f }, juce::Justification::centredRight, col::textFaint, ground);
                for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
                {
                    const float x = xForFreq (f);
                    const bool last = x + 26.0f > r.getRight();                 // the last one stands on its line's other side
                    plated (g, f >= 1000 ? tonkori::numbers::upTo (f / 1000.0, 1) + "k" : tonkori::numbers::upTo (f, 1), { last ? x - 34.0f : x + 4.0f, r.getBottom() - 14.0f, 30.0f, 12.0f },
                            last ? juce::Justification::centredRight : juce::Justification::centredLeft, col::textFaint, ground);
                }
            }

            // nodes
            for (size_t b = 0; b < vals.size(); ++b)
            {
                auto pt = nodePos (vals[b]);
                const float rad = (int) b == selected ? 7.0f : 6.0f;
                const auto body = vals[b].on ? specs[b].colour : col::textFaint;
                g.setColour (body);
                g.fillEllipse (pt.x - rad, pt.y - rad, rad * 2, rad * 2);
                g.setColour (col::onFill (body));
                g.setFont (font (9.0f, true));
                g.drawText (juce::String ((int) b + 1), juce::Rectangle<float> (pt.x - rad, pt.y - rad, rad * 2, rad * 2), juce::Justification::centred);
            }

            if (hoverText.isNotEmpty())
            {
                g.setColour (col::text);
                g.setFont (mono (11.0f));
                g.drawText (hoverText, r.reduced (8, 6).removeFromTop (14), juce::Justification::topLeft);
            }
        }

        void resized() override
        {
            freqs.clear();
            const int n = juce::jmax (2, getWidth() / 2);
            for (int i = 0; i < n; ++i) freqs.push_back ((float) freqForX ((float) i * (float) getWidth() / (float) (n - 1)));
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragBand = nearestBand (e.position);
            if (dragBand >= 0)
            {
                selected = dragBand;
                if (onBandSelected) onBandSelected (dragBand);
                auto v = refs[(size_t) dragBand].read();
                startQ = (float) v.q;
                begin (dragBand);
            }
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragBand < 0) return;
            auto& rf = refs[(size_t) dragBand];
            auto v = rf.read();
            const auto pre = specs[(size_t) dragBand].prefix;
            if (e.mods.isPopupMenu())
            {
                const float q = startQ * std::pow (2.0f, (float) e.getDistanceFromDragStartX() / 80.0f);
                set (pre + "q", q);
            }
            else
            {
                if (! specs[(size_t) dragBand].fixedFreq) set (pre + "freq", (float) freqForX (e.position.x));
                if (hasGain (v.shape)) set (pre + "gain", dbForY (e.position.y));
                else if (! specs[(size_t) dragBand].fixedFreq)
                    set (pre + "q", startQ * std::pow (2.0f, (float) -e.getDistanceFromDragStartY() / 60.0f));
            }
            updateHover (dragBand);
        }

        void mouseUp (const juce::MouseEvent&) override { end(); dragBand = -1; }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const int b = nearestBand (e.position);
            if (b < 0) return;
            if (auto* p = proc.apvts.getParameter (specs[(size_t) b].prefix + "on"))
                p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const int b = nearestBand (e.position);
            if (b < 0 || specs[(size_t) b].fixedFreq) return;
            auto v = refs[(size_t) b].read();
            set (specs[(size_t) b].prefix + "q", (float) v.q * std::pow (2.0f, w.deltaY * 1.5f));
            updateHover (b);
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const int b = nearestBand (e.position);
            if (b >= 0) updateHover (b);
            else hoverText = hzText ((float) freqForX (e.position.x), 0) + "   " + dbText (dbForY (e.position.y), 0);
            repaint();
        }

        void mouseExit (const juce::MouseEvent&) override { hoverText.clear(); repaint(); }

        int selected = 0;

    private:
        Processor& proc;
        std::vector<BandSpec> specs;
        std::vector<BandParamRefs> refs;
        SpectrumTap* spectrum;
        float dbRange;
        std::vector<float> freqs, specDb;
        int dragBand = -1;
        float startQ = 1.0f;
        juce::String hoverText;

        double topFreq() const { return juce::jmin (22000.0, (proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0) * 0.5); }
        float xForFreq (double f) const { return (float) (std::log (f / 20.0) / std::log (topFreq() / 20.0)) * (float) getWidth(); }
        double freqForX (float x) const { return 20.0 * std::pow (topFreq() / 20.0, (double) x / juce::jmax (1, getWidth())); }
        float yForDb (float db) const { return juce::jmap (db, -dbRange * 1.1f, dbRange * 1.1f, (float) getHeight(), 0.0f); }
        float dbForY (float y) const { return juce::jlimit (-24.0f, 24.0f, juce::jmap (y, (float) getHeight(), 0.0f, -dbRange * 1.1f, dbRange * 1.1f)); }

        juce::Point<float> nodePos (const BandValues& v) const
        {
            const double rate = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
            float y = hasGain (v.shape) ? yForDb ((float) v.gain) : yForDb ((float) EqEngine::responseDb ({ v }, v.freq, rate));
            if (! hasGain (v.shape)) y = juce::jlimit (8.0f, (float) getHeight() - 8.0f, y);
            return { xForFreq (juce::jmin (v.freq, topFreq())), y };
        }

        int nearestBand (juce::Point<float> p) const
        {
            int best = -1;
            float bd = 14.0f;
            for (size_t b = 0; b < refs.size(); ++b)
            {
                const float d = nodePos (refs[b].read()).getDistanceFrom (p);
                if (d < bd) { bd = d; best = (int) b; }
            }
            return best;
        }

        void set (const juce::String& id, float plain)
        {
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (proc.apvts.getParameter (id)))
                p->setValueNotifyingHost (p->convertTo0to1 (plain));
        }

        void begin (int b)
        {
            for (auto id : { "freq", "gain", "q" })
                if (auto* p = proc.apvts.getParameter (specs[(size_t) b].prefix + id)) p->beginChangeGesture();
        }

        void end()
        {
            if (dragBand < 0) return;
            for (auto id : { "freq", "gain", "q" })
                if (auto* p = proc.apvts.getParameter (specs[(size_t) dragBand].prefix + id)) p->endChangeGesture();
        }

        void updateHover (int b)
        {
            auto v = refs[(size_t) b].read();
            hoverText = juce::String (b + 1) + "  " + shapeNames()[(int) v.shape] + "   " + hzText ((float) v.freq, 0)
                      + (hasGain (v.shape) ? "   " + dbText ((float) v.gain, 0) : juce::String())
                      + "   Q " + qText ((float) v.q, 0);
            repaint();
        }

        void timerCallback() override
        {
            if (spectrum != nullptr && ! freqs.empty())
                spectrum->spectrum (proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0, freqs, specDb);
            repaint();
        }
    };

    //==============================================================================
    /** Controls for one band: on, type, frequency, gain, Q (and slope for pass filters). */
    class BandStrip : public juce::Component, private juce::Timer
    {
    public:
        BandStrip (Processor& p, const BandSpec& s, const juce::String& title)
            : spec (s), section (title, s.colour)
        {
            addAndMakeVisible (section);
            on = std::make_unique<Toggle> (p, s.prefix + "on", "On", s.colour.withAlpha (0.8f));
            addAndMakeVisible (*on);
            if (s.shapes.size() > 1) { type = std::make_unique<Choice> (p, s.prefix + "type"); addAndMakeVisible (*type); }
            if (! s.fixedFreq)
            {
                freq = std::make_unique<Knob> (p, s.prefix + "freq", "Freq", s.colour);
                q = std::make_unique<Knob> (p, s.prefix + "q", "Q", s.colour);
                addAndMakeVisible (*freq); addAndMakeVisible (*q);
                if (p.apvts.getParameter (s.prefix + "slope") != nullptr) { slope = std::make_unique<Choice> (p, s.prefix + "slope"); addChildComponent (*slope); }
            }
            bool anyGain = false;
            for (auto sh : s.shapes) anyGain = anyGain || hasGain (sh);
            gain = std::make_unique<Knob> (p, s.prefix + "gain", "Gain", s.colour);
            if (anyGain) addAndMakeVisible (*gain); else addChildComponent (*gain);
            refs.bind (p.apvts, s);
            timerCallback();
            startTimerHz (8);
        }

        void resized() override
        {
            section.setBounds (getLocalBounds());
            auto r = section.content().withTrimmedTop (-16).reduced (2);
            auto top = r.removeFromTop (20);
            on->setBounds (top.removeFromRight (36));
            r.removeFromTop (4);
            if (type) { type->setBounds (r.removeFromTop (22)); r.removeFromTop (4); }
            if (slope && slope->isVisible()) slope->setBounds (r.removeFromBottom (22));
            const int cells = (freq ? 2 : 0) + (gain->isVisible() || ! freq ? 1 : 0);
            const int w = r.getWidth() / juce::jmax (1, cells);
            if (freq) freq->setBounds (r.removeFromLeft (w));
            if (gain->isVisible() || ! freq) gain->setBounds (r.removeFromLeft (w));
            if (q) q->setBounds (r);
        }

    private:
        BandSpec spec;
        Section section;
        BandParamRefs refs;
        std::unique_ptr<Toggle> on;
        std::unique_ptr<Choice> type, slope;
        std::unique_ptr<Knob> freq, gain, q;

        void timerCallback() override
        {
            const auto v = refs.read();
            gain->setEnabled (hasGain (v.shape));
            gain->setAlpha (hasGain (v.shape) ? 1.0f : 0.35f);
            if (slope != nullptr && slope->isVisible() != hasSlope (v.shape)) { slope->setVisible (hasSlope (v.shape)); resized(); }
            if (slope)
            {
                const bool s = hasSlope (v.shape);
                if (slope->isVisible() != s) slope->setVisible (s);
                if (q) q->setAlpha (s && v.slope != 12 && v.slope != 6 ? 0.75f : 1.0f);
            }
        }
    };
}
