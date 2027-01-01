#pragma once

#include "EqCore.h"
#include "dsp/DynamicsDsp.h"

/*  Shared pieces for the dynamics processors: the sidechain (key) path with its EQ and the
    channel source options, automatic gain compensation that keeps the output at the input's
    loudness, and the displays (transfer curve with the live level dot, scrolling level and
    gain-reduction history). */

namespace tonkori::fx
{
    /** Live values published by the audio thread for the displays. */
    struct DynMeters
    {
        std::atomic<float> inDb { -120 }, outDb { -120 }, grDb { 0 }, gr2Db { 0 }, keyDb { -120 }, autoGainDb { 0 }, nowDb { 0 };

        void publish (float in, float out, float gr, float gr2, float key)
        {
            // peak-hold between display reads
            if (in > inDb.load()) inDb = in;
            if (out > outDb.load()) outDb = out;
            if (gr < grDb.load()) grDb = gr;
            if (gr2 < gr2Db.load()) gr2Db = gr2;
            keyDb = key;
            nowDb = gr + gr2;                       // (as it is, not held: the window's figure)
        }

        struct Snapshot { float in, out, gr, gr2, key, autoGain; };
        Snapshot take()
        {
            Snapshot s { inDb.exchange (-120.0f), outDb.exchange (-120.0f), grDb.exchange (0.0f), gr2Db.exchange (0.0f), keyDb.load(), autoGainDb.load() };
            return s;
        }
    };

    /** Keeps output loudness equal to input loudness (slow, frozen in silence). */
    struct AutoGain
    {
        double inMs = 0, outMs = 0, coef = 0, gainDb = 0;

        void prepare (double rate) { coef = dsp::coefFor (3000.0, rate); inMs = outMs = 0; gainDb = 0; }
        void reset() noexcept { inMs = outMs = 0; gainDb = 0; }      // as just prepared (group 224)

        /** Feed one frame's mean squares (before the makeup is applied); returns the makeup (linear). */
        inline double step (double inSq, double outSq) noexcept
        {
            inMs = inSq + (inMs - inSq) * coef;
            outMs = outSq + (outMs - outSq) * coef;
            if (inMs > 1e-7 && outMs > 1e-9)
                gainDb = juce::jlimit (-24.0, 24.0, 10.0 * std::log10 (inMs / outMs));
            return dsp::dbToGain (gainDb);
        }
    };

    /** The sidechain filter (bell / pass filters) applied to the detector signal. */
    struct KeyFilter
    {
        dsp::BandRunner<maxChannels> runner;
        int lastType = -1; double lastF = 0, lastG = 0, lastQ = 0;

        void update (int type, double f, double g, double q, double rate)
        {
            if (type == lastType && f == lastF && g == lastG && q == lastQ) return;
            static const Shape shapes[] { Shape::bell, Shape::highPass, Shape::lowPass, Shape::bandPass };
            runner.set (dsp::designBand (shapes[juce::jlimit (0, 3, type)], f, q, g, 12, rate));
            lastType = type; lastF = f; lastG = g; lastQ = q;
        }
    };

    //==============================================================================
    /** Static curve (output vs input, dB) with the live level dot. */
    class TransferView : public juce::Component, private juce::Timer
    {
    public:
        TransferView (std::function<double (double)> outputFor, std::function<std::pair<float, float>()> live, float minDb = -72.0f)
            : curve (std::move (outputFor)), level (std::move (live)), lo (minDb) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::bg.darker (0.15f));
            g.fillRoundedRectangle (r, 5.0f);
            auto map = [&] (float db, bool x) { return x ? juce::jmap (db, lo, 0.0f, r.getX(), r.getRight()) : juce::jmap (db, lo, 0.0f, r.getBottom(), r.getY()); };
            g.setFont (mono (9.0f));
            for (float d = lo; d <= 0.0f; d += 12.0f)
            {
                g.setColour (col::line.withAlpha (0.5f));
                g.drawVerticalLine (juce::roundToInt (map (d, true)), r.getY(), r.getBottom());
                g.drawHorizontalLine (juce::roundToInt (map (d, false)), r.getX(), r.getRight());
            }
            g.setColour (col::lineStrong);
            g.drawLine (map (lo, true), map (lo, false), map (0, true), map (0, false), 1.0f);

            juce::Path p;
            for (int i = 0; i <= 200; ++i)
            {
                const float x = lo + (0.0f - lo) * (float) i / 200.0f;
                const float y = (float) curve (x);
                const auto pt = juce::Point<float> (map (x, true), map (juce::jlimit (lo - 40.0f, 6.0f, y), false));
                if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
            }
            g.saveState();
            g.reduceClipRegion (getLocalBounds());
            g.setColour (col::accent);
            g.strokePath (p, juce::PathStrokeType (2.0f));
            g.restoreState();

            // the levels along the foot, over the curve: it begins in the corner where the first of them stands, and with a gate it
            // runs along the foot itself
            g.setFont (mono (9.0f));
            for (float d = lo; d < 0.0f; d += 12.0f)
                plated (g, juce::String ((int) d), { map (d, true) + (d == lo ? 13.0f : 2.0f), r.getBottom() - 13.0f, 24.0f, 11.0f }, juce::Justification::centredLeft, col::textFaint, col::bg.darker (0.15f));

            if (dotIn > lo)
            {
                g.setColour (col::warn);
                const float x = map (dotIn, true), y = map (juce::jlimit (lo, 0.0f, dotOut), false);
                g.fillEllipse (x - 4, y - 4, 8, 8);
            }
        }

    private:
        std::function<double (double)> curve;
        std::function<std::pair<float, float>()> level;
        float lo, dotIn = -200, dotOut = -200;

        void timerCallback() override
        {
            auto [i, o] = level();
            dotIn = i; dotOut = o;
            repaint();
        }
    };

    /** Scrolling history: input level (grey), output (white), gain reduction (from the top). */
    class HistoryView : public juce::Component, private juce::Timer
    {
    public:
        /** region: which region of pitch carries the sound now (SpectrumTap::region), for its colour in the picture. */
        explicit HistoryView (std::function<DynMeters::Snapshot()> src, std::function<double()> region = {}) : source (std::move (src)), regionNow (std::move (region)) { startTimerHz (30); }

        /** How many moments it holds (30 a second, on a machine that keeps up). */
        int moments() const { return (int) hist.size(); }

        float grRange = 20.0f;   // dB shown for the gain reduction

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (col::bg.darker (0.15f));
            g.fillRoundedRectangle (r, 5.0f);
            const int n = (int) hist.size();
            if (n < 2) return;
            auto x = [&] (int i) { return r.getX() + r.getWidth() * (float) i / (float) (cap - 1); };
            auto ly = [&] (float db) { return juce::jmap (juce::jlimit (-60.0f, 0.0f, db), -60.0f, 0.0f, r.getBottom(), r.getY() + 2); };

            juce::Path in, out, gr, edge;             // (edge: the foot of the reduction, where there is one)
            bool reducing = false;
            for (int i = 0; i < n; ++i)
            {
                const auto& s = hist[(size_t) i];
                const float xi = x (cap - n + i);
                if (i == 0) { in.startNewSubPath (xi, r.getBottom()); out.startNewSubPath (xi, ly (s.out)); gr.startNewSubPath (xi, r.getY()); }
                in.lineTo (xi, ly (s.in));
                out.lineTo (xi, ly (s.out));
                const float taken = -(s.gr + s.gr2), foot = r.getY() + r.getHeight() * juce::jlimit (0.0f, 1.0f, taken / grRange);
                gr.lineTo (xi, foot);
                if (taken < 0.05f) reducing = false;
                else { if (reducing) edge.lineTo (xi, foot); else edge.startNewSubPath (xi, foot); reducing = true; }
            }
            in.lineTo (x (cap - 1), r.getBottom()); in.closeSubPath();
            gr.lineTo (x (cap - 1), r.getY()); gr.closeSubPath();
            g.setColour (col::textDim.withAlpha (0.25f));
            if (! spectral::inSpectra() || regionNow == nullptr) g.fillPath (in);
            else
            {
                // each moment in the colour of what sounded then, as a waveform has it
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (in);
                const auto ground = col::bg.darker (0.15f);
                for (int i = 0; i < n; ++i)
                {
                    const auto region = regions[(size_t) i];
                    g.setColour (region < 0.0f ? col::textDim.withAlpha (0.25f) : spectral::regionOn (region, ground).withAlpha (0.6f));
                    const float a = x (cap - n + i), b = i + 1 < n ? x (cap - n + i + 1) : a + 1.0f;
                    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (std::floor (a), r.getY(), std::floor (b) + (i + 1 < n ? 0.0f : 1.0f), r.getBottom()));
                }
            }
            g.setColour (col::text.withAlpha (0.8f));
            g.strokePath (out, juce::PathStrokeType (1.2f));
            if (spectral::inSpectra() && regionNow != nullptr)
            {
                // (over the colours of the sound a red shape could be a low one: here what is taken away is dimmed, with a red edge)
                g.setColour (col::bg.darker (0.15f).withAlpha (0.62f)); g.fillPath (gr);
                g.setColour (col::record); g.strokePath (edge, juce::PathStrokeType (1.4f));
            }
            else { g.setColour (col::record.withAlpha (0.45f)); g.fillPath (gr); }

            g.setFont (mono (9.5f));
            g.setColour (col::textFaint);
            g.drawText ("GR " + tonkori::numbers::whole (grRange) + " dB", r.reduced (6, 3), juce::Justification::topRight);
        }

        void mouseDown (const juce::MouseEvent&) override
        {
            grRange = grRange < 15.0f ? 20.0f : (grRange < 30.0f ? 40.0f : 10.0f);
            repaint();
        }

    private:
        std::function<DynMeters::Snapshot()> source;
        std::function<double()> regionNow;
        std::deque<DynMeters::Snapshot> hist;
        std::deque<float> regions;
        static constexpr int cap = 160;

        void timerCallback() override
        {
            hist.push_back (source());
            regions.push_back (regionNow != nullptr ? (float) regionNow() : -1.0f);
            while ((int) hist.size() > cap) hist.pop_front();
            while ((int) regions.size() > cap) regions.pop_front();
            repaint();
        }
    };

    /** Bars for input, gain reduction and output. */
    class DynBars : public juce::Component
    {
    public:
        DynBars (std::function<float()> in, std::function<float()> gr, std::function<float()> out)
            : inBar (std::move (in), -60.0f, 0.0f, false, col::textDim),
              grBar ([g = std::move (gr)] { return g(); }, -20.0f, 0.0f, true, col::record),
              outBar (std::move (out), -60.0f, 0.0f, false, col::play)
        {
            addAndMakeVisible (inBar); addAndMakeVisible (grBar); addAndMakeVisible (outBar);
            for (auto* l : { &l1, &l2, &l3 })
            {
                l->setFont (font (10.0f));
                l->setColour (juce::Label::textColourId, col::textFaint);
                l->setJustificationType (juce::Justification::centred);
                l->setBorderSize ({ 0, 0, 0, 0 });
                addAndMakeVisible (*l);
            }
            l1.setText ("IN", juce::dontSendNotification); l2.setText ("GR", juce::dontSendNotification); l3.setText ("OUT", juce::dontSendNotification);
        }

        void resized() override
        {
            auto r = getLocalBounds();
            auto labels = r.removeFromBottom (14);
            const int w = r.getWidth() / 3;
            inBar.setBounds (r.removeFromLeft (w).reduced (3, 0)); grBar.setBounds (r.removeFromLeft (w).reduced (3, 0)); outBar.setBounds (r.reduced (3, 0));
            l1.setBounds (labels.removeFromLeft (w)); l2.setBounds (labels.removeFromLeft (w)); l3.setBounds (labels);
        }

    private:
        ui::Bar inBar, grBar, outBar;
        juce::Label l1, l2, l3;
    };
}
