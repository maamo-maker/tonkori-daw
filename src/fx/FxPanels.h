#pragma once

#include "DynCore.h"
#include "FxUI.h"

/*  Panels of the build 40 processors: a panel made of titled sections (knobs, switches and
    choices by parameter), the level and gain-reduction bars, a needle meter for the vintage
    dynamics and a response curve for the equalizers. */

namespace tonkori::fx::ui
{
    namespace relief = tonkori::ui::relief;

    //==============================================================================
    /** Gain reduction on a needle: rest at the right (0), deflecting left as the gain comes down. */
    class NeedleMeter : public juce::Component, private juce::Timer
    {
    public:
        explicit NeedleMeter (std::function<float()> reductionDb, juce::String caption = "GAIN REDUCTION")
            : source (std::move (reductionDb)), text (std::move (caption)) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto window = getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (1.0f);
            relief::well (g, window, 4.0f, juce::Colours::black);
            auto card = window.reduced (2.0f);
            const auto top = col::lightTheme ? juce::Colour (0xfffbf8ef) : juce::Colour (0xffe9dfc6);
            const auto bottom = col::lightTheme ? juce::Colour (0xffe9e4d6) : juce::Colour (0xffbfb292);
            g.setGradientFill (juce::ColourGradient (top, 0.0f, card.getY(), bottom, 0.0f, card.getBottom(), false));
            g.fillRoundedRectangle (card, 2.5f);

            g.saveState();
            g.reduceClipRegion (card.toNearestInt());
            const juce::Colour ink (0xff23221f), red (0xffc4432c);
            const juce::Point<float> pivot (card.getCentreX(), card.getBottom() + card.getHeight() * 0.42f);
            const float radius = card.getHeight() * 0.98f;
            auto angleFor = [] (float gr) { return juce::jmap (juce::jlimit (0.0f, 22.0f, gr), 0.0f, 20.0f, 0.60f, -0.60f); };
            auto at = [&] (float a, float rad) { return pivot + juce::Point<float> (std::sin (a) * rad, -std::cos (a) * rad); };

            juce::Path arc;
            arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (20.0f), angleFor (0.0f), true);
            g.setColour (ink);
            g.strokePath (arc, juce::PathStrokeType (1.0f));
            const auto figures = juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), juce::jlimit (7.5f, 10.0f, card.getHeight() * 0.11f), juce::Font::plain));
            g.setFont (figures);
            for (int v = 0; v <= 20; ++v)
            {
                const bool major = v == 0 || v == 3 || v == 6 || v == 10 || v == 15 || v == 20;
                if (! major && v > 10 && (v & 1)) continue;
                const float a = angleFor ((float) v);
                g.setColour (v == 0 ? red : ink);
                g.drawLine ({ at (a, radius), at (a, radius + (major ? 5.0f : 3.0f)) }, major ? 1.1f : 0.8f);
                if (major)
                    g.drawText (juce::String (v), juce::Rectangle<float> (20.0f, 10.0f).withCentre (at (a, radius + 11.0f)), juce::Justification::centred);
            }
            g.setColour (ink.withAlpha (0.72f));
            g.setFont (figures.withHeight (figures.getHeight() - 0.5f));
            g.drawText (text, card.withTrimmedTop (card.getHeight() * 0.58f).withHeight (11.0f), juce::Justification::centred);

            const float a = angleFor (shown);
            g.setColour (juce::Colours::black.withAlpha (0.16f));
            g.drawLine ({ at (a, radius * 0.2f).translated (1.5f, 1.5f), at (a, radius + 4.0f).translated (1.5f, 1.5f) }, 1.4f);
            g.setColour (juce::Colour (0xff161513));
            g.drawLine ({ at (a, radius * 0.2f), at (a, radius + 4.0f) }, 1.1f);
            g.restoreState();

            auto cover = card.withTop (card.getBottom() - card.getHeight() * 0.18f);
            g.setColour (juce::Colour (0xff1b1a18));
            g.fillRoundedRectangle (cover, 2.0f);
            g.fillRect (cover.withHeight (3.0f));
            if (relief::on())
            {
                g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f * relief::amount()), 0.0f, card.getY(),
                                                          juce::Colours::white.withAlpha (0.0f), 0.0f, card.getY() + card.getHeight() * 0.45f, false));
                g.fillRoundedRectangle (card, 2.5f);
                g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.30f * relief::amount()), 0.0f, card.getY(),
                                                          juce::Colours::black.withAlpha (0.0f), 0.0f, card.getY() + 5.0f, false));
                g.fillRoundedRectangle (card.withHeight (8.0f), 2.5f);
            }
        }

    private:
        std::function<float()> source;
        juce::String text;
        float shown = 0.0f;

        void timerCallback() override
        {
            // the movement has mass: it follows in about a tenth of a second
            const float target = juce::jmax (0.0f, source());
            const float next = shown + (target - shown) * 0.30f;
            if (std::abs (next - shown) > 0.01f) { shown = next; repaint(); }
        }
    };

    //==============================================================================
    /** The gain a processor applied over the last seconds, written by the audio thread a slice at a time
        (each slice keeps its lowest and highest gain) and read by the display. */
    struct GainHistory
    {
        static constexpr int slices = 240;
        std::array<std::atomic<float>, slices> lo {}, hi {};
        std::atomic<int> head { 0 };
        double sliceSeconds = 0.0125;                      // 240 slices: three seconds

        // audio thread
        void prepare (double rate) { perSlice = juce::jmax (1, (int) (rate * sliceSeconds)); count = 0; curLo = 1e9f; curHi = -1e9f; }
        inline void add (float db) noexcept
        {
            curLo = juce::jmin (curLo, db); curHi = juce::jmax (curHi, db);
            if (++count >= perSlice)
            {
                const int h = (head.load (std::memory_order_relaxed) + 1) % slices;
                lo[(size_t) h].store (curLo, std::memory_order_relaxed); hi[(size_t) h].store (curHi, std::memory_order_relaxed);
                head.store (h, std::memory_order_release);
                count = 0; curLo = 1e9f; curHi = -1e9f;
            }
        }

    private:
        int perSlice = 600, count = 0;
        float curLo = 1e9f, curHi = -1e9f;
    };

    /** The gain over the last three seconds as a band about the 0 dB line: lifts drawn warm above it, cuts cool below. */
    class GainTrace : public juce::Component, private juce::Timer
    {
    public:
        /** cutsOnly: the line at the top and the scale below it, for a processor that only ever takes gain away. */
        GainTrace (GainHistory& h, float rangeDb, juce::String caption, bool cutsOnly = false)
            : history (h), range (rangeDb), text (std::move (caption)), cuts (cutsOnly) { startTimerHz (30); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            relief::well (g, r, 4.0f, col::lightTheme ? juce::Colour (0xfff3efe4) : juce::Colour (0xff101012));
            auto plot = r.reduced (8.0f, 6.0f).withTrimmedLeft (22.0f);
            auto yFor = [&] (float db)
            {
                if (cuts) return plot.getY() + juce::jlimit (0.0f, range, -db) / range * plot.getHeight();
                return plot.getCentreY() - juce::jlimit (-range, range, db) / range * plot.getHeight() * 0.5f;
            };
            g.setFont (juce::FontOptions (9.0f));
            const std::vector<float> marks = cuts ? std::vector<float> { 0.0f, -range * 0.25f, -range * 0.5f, -range * 0.75f, -range }
                                                  : std::vector<float> { range, range * 0.5f, 0.0f, -range * 0.5f, -range };
            for (float db : marks)
            {
                g.setColour (col::text.withAlpha (db == 0.0f ? 0.35f : 0.12f));
                g.fillRect (plot.getX(), std::round (yFor (db)), plot.getWidth(), 1.0f);
                g.setColour (col::textDim.withAlpha (0.8f));
                g.drawText ((db > 0 ? "+" : "") + juce::String ((int) db), juce::Rectangle<float> (r.getX() + 4.0f, yFor (db) - 5.0f, 22.0f, 10.0f), juce::Justification::centredLeft);
            }
            const int head = history.head.load (std::memory_order_acquire);
            const float dx = plot.getWidth() / (float) GainHistory::slices;
            const auto warm = juce::Colour (0xffd9a14b), cool = juce::Colour (0xff6fa6c8);
            for (int k = 0; k < GainHistory::slices; ++k)
            {
                const int idx = (head + 1 + k) % GainHistory::slices;
                const float lo = history.lo[(size_t) idx].load (std::memory_order_relaxed), hi = history.hi[(size_t) idx].load (std::memory_order_relaxed);
                if (lo > hi) continue;                                   // not written yet
                const float x = plot.getX() + k * dx;
                const float zero = yFor (0.0f);
                if (hi > 0.05f) { g.setColour (warm.withAlpha (0.85f)); g.fillRect (x, yFor (hi), juce::jmax (1.0f, dx), zero - yFor (hi)); }
                if (lo < -0.05f) { g.setColour (cool.withAlpha (0.85f)); g.fillRect (x, zero, juce::jmax (1.0f, dx), yFor (lo) - zero); }
            }
            g.setColour (col::textDim);
            g.drawText (text, (cuts ? plot.withTrimmedTop (plot.getHeight() - 12.0f) : plot.withHeight (12.0f).translated (0.0f, -2.0f)), juce::Justification::centredRight);
        }

    private:
        GainHistory& history;
        float range;
        juce::String text;
        bool cuts = false;
        void timerCallback() override { repaint(); }
    };

    //==============================================================================
    /** The magnitude response of an equalizer, 20 Hz to 20 kHz, from a function of frequency. */
    class ResponseView : public juce::Component, private juce::Timer
    {
    public:
        ResponseView (std::function<double (double)> dbAt, float rangeDb) : response (std::move (dbAt)), range (rangeDb) { startTimerHz (12); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (1.0f);
            relief::well (g, r, 4.0f, col::bg.darker (0.18f));
            auto plot = r.reduced (6.0f, 5.0f);
            auto xFor = [&] (double hz) { return plot.getX() + plot.getWidth() * (float) (std::log (hz / 20.0) / std::log (1000.0)); };
            auto yFor = [&] (double db) { return plot.getCentreY() - (float) (db / range) * plot.getHeight() * 0.5f; };

            g.setFont (mono (9.0f));
            for (double hz : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
            {
                g.setColour (col::line.withAlpha (hz == 100.0 || hz == 1000.0 || hz == 10000.0 ? 0.55f : 0.28f));
                g.fillRect (xFor (hz), plot.getY(), 1.0f, plot.getHeight());
            }
            for (double hz : { 100.0, 1000.0, 10000.0 })
            {
                g.setColour (col::textFaint);
                g.drawText (hz >= 1000.0 ? juce::String ((int) (hz / 1000.0)) + "k" : juce::String ((int) hz),
                            juce::Rectangle<float> (xFor (hz) + 3.0f, plot.getBottom() - 11.0f, 30.0f, 10.0f), juce::Justification::centredLeft);
            }
            const float step = range > 13.0f ? 6.0f : 3.0f;
            for (float db = -range + step; db < range; db += step)
            {
                g.setColour (col::line.withAlpha (std::abs (db) < 0.01f ? 0.8f : 0.28f));
                g.fillRect (plot.getX(), yFor (db), plot.getWidth(), 1.0f);
            }

            juce::Path p;
            for (int i = 0; i < (int) points.size(); ++i)
            {
                const float x = plot.getX() + plot.getWidth() * (float) i / (float) (points.size() - 1);
                const float y = juce::jlimit (plot.getY(), plot.getBottom(), yFor (points[(size_t) i]));
                if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
            }
            auto fill = p;
            fill.lineTo (plot.getRight(), yFor (0.0)); fill.lineTo (plot.getX(), yFor (0.0)); fill.closeSubPath();
            const auto ground = col::bg.darker (0.18f);
            spectral::fillUnder (g, fill, spectral::octaves (plot.getX(), plot.getRight(), 20.0, 20000.0, ground, 0.55f), col::accent.withAlpha (0.13f));
            spectral::key (g, juce::Rectangle<float> (plot.getX(), r.getBottom() - 3.5f, plot.getWidth(), 2.5f), spectral::octaves (plot.getX(), plot.getRight(), 20.0, 20000.0, ground, 1.0f));
            g.setColour (col::accent);
            g.strokePath (p, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved));
        }

        void resized() override { timerCallback(); }

    private:
        std::function<double (double)> response;
        float range;
        std::vector<double> points;

        void timerCallback() override
        {
            const int n = juce::jmax (32, getWidth() / 3);
            std::vector<double> next ((size_t) n);
            for (int i = 0; i < n; ++i) next[(size_t) i] = response (20.0 * std::pow (1000.0, (double) i / (double) (n - 1)));
            if (next != points) { points = std::move (next); repaint(); }
        }
    };

    //==============================================================================
    /** Four bands on a frequency axis, their crossovers, and one figure per band as a bar:
        gain reduction hanging from the top, width or amount rising from the floor, or a
        value either side of the middle. */
    class BandView : public juce::Component, private juce::Timer
    {
    public:
        enum class Style { fromTop, fromFloor, centred };

        BandView (std::function<std::array<double, 3>()> crossovers, std::function<std::array<float, 4>()> figures, float low, float high, Style s, juce::String unitText)
            : xo (std::move (crossovers)), source (std::move (figures)), lo (low), hi (high), style (s), unit (std::move (unitText)) { startTimerHz (24); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.5f).withTrimmedBottom (1.0f);
            relief::well (g, r, 4.0f, col::bg.darker (0.18f));
            auto plot = r.reduced (6.0f, 5.0f);
            auto xFor = [&] (double hz) { return plot.getX() + plot.getWidth() * (float) (std::log (juce::jlimit (20.0, 20000.0, hz) / 20.0) / std::log (1000.0)); };
            const auto f = xo();
            const float edges[5] { plot.getX(), xFor (f[0]), xFor (f[1]), xFor (f[2]), plot.getRight() };
            static const char* names[] { "LOW", "LOW MID", "HIGH MID", "HIGH" };
            g.setFont (mono (9.0f));
            for (int b = 0; b < 4; ++b)
            {
                auto cell = juce::Rectangle<float> (edges[b], plot.getY(), edges[b + 1] - edges[b], plot.getHeight()).reduced (2.0f, 0.0f);
                if (cell.getWidth() < 4.0f) continue;
                const float t = juce::jlimit (0.0f, 1.0f, (shown[(size_t) b] - lo) / (hi - lo));
                juce::Rectangle<float> bar;
                if (style == Style::fromTop) bar = cell.withHeight (cell.getHeight() * (1.0f - t));
                else if (style == Style::fromFloor) bar = cell.withTrimmedTop (cell.getHeight() * (1.0f - t));
                else { const float y = cell.getY() + cell.getHeight() * (1.0f - t), mid = cell.getCentreY(); bar = cell.withY (juce::jmin (y, mid)).withHeight (std::abs (y - mid)); }
                const auto ground = col::bg.darker (0.18f);
                if (spectral::inSpectra()) g.setGradientFill (spectral::octaves (plot.getX(), plot.getRight(), 20.0, 20000.0, ground, 0.7f));
                else                       g.setColour ((style == Style::fromTop ? col::record : col::accent).withAlpha (0.55f));
                g.fillRect (bar);
                plated (g, names[b], cell.withHeight (11.0f).translated (0.0f, cell.getHeight() - 12.0f), juce::Justification::centred, col::textFaint, ground);
                plated (g, tonkori::numbers::fixed (shown[(size_t) b], std::abs (hi - lo) > 50.0f ? 0 : 1) + unit, cell.withHeight (11.0f).translated (0.0f, 2.0f), juce::Justification::centred, col::text, ground);
            }
            for (int i = 1; i < 4; ++i) { g.setColour (col::line); g.fillRect (edges[i] - 0.5f, plot.getY(), 1.0f, plot.getHeight()); }
            spectral::key (g, juce::Rectangle<float> (plot.getX(), r.getBottom() - 3.5f, plot.getWidth(), 2.5f), spectral::octaves (plot.getX(), plot.getRight(), 20.0, 20000.0, col::bg.darker (0.18f), 1.0f));
            if (style == Style::centred) { g.setColour (col::line.withAlpha (0.6f)); g.fillRect (plot.getX(), plot.getCentreY(), plot.getWidth(), 1.0f); }
        }

    private:
        std::function<std::array<double, 3>()> xo;
        std::function<std::array<float, 4>()> source;
        float lo, hi;
        Style style;
        juce::String unit;
        std::array<float, 4> shown {};
        std::array<double, 3> lastXo {};

        void timerCallback() override
        {
            const auto v = source(); const auto f = xo();
            if (v != shown || f != lastXo) { shown = v; lastXo = f; repaint(); }
        }
    };

    //==============================================================================
    /** A panel of titled sections. Each control is named by its parameter: a choice parameter
        becomes a menu, a switch a button, anything else a knob. A display (needle, curve) sits
        at the right or along the top; bars for level and gain reduction are optional. */
    class SectionPanel : public juce::Component
    {
    public:
        struct Spec { juce::String title; std::vector<std::pair<const char*, const char*>> items; };
        enum class Display { none, right, top };

        /** perRow: how many sections each row holds, top to bottom (the last row takes what is left). */
        SectionPanel (Processor& proc, std::vector<Spec> specs, std::vector<int> perRow = {}, DynMeters* m = nullptr)
            : rowCounts (std::move (perRow))
        {
            for (auto& s : specs)
            {
                auto* sec = sections.add (new Section (s.title));
                addAndMakeVisible (sec);
                std::vector<juce::Component*> group;
                for (auto& [id, label] : s.items)
                {
                    juce::Component* c = nullptr;
                    auto* prm = proc.apvts.getParameter (id);
                    jassert (prm != nullptr);
                    if (dynamic_cast<juce::AudioParameterChoice*> (prm) != nullptr) c = choices.add (new Choice (proc, id));
                    else if (dynamic_cast<juce::AudioParameterBool*> (prm) != nullptr) c = toggles.add (new Toggle (proc, id, label));
                    else c = knobs.add (new Knob (proc, id, label));
                    addAndMakeVisible (c);
                    group.push_back (c);
                }
                groups.push_back (group);
            }
            if (m != nullptr)
            {
                meters = m;
                bars = std::make_unique<DynBars> ([this] { snap = meters->take(); deepest = juce::jmin (snap.gr, snap.gr2); return snap.in; },
                                                  [this] { return snap.gr; }, [this] { return snap.out; });
                addAndMakeVisible (*bars);
            }
        }

        /** The gain reduction last read for the bars (dB, zero or negative): for a needle beside them. */
        float reduction() const noexcept { return deepest; }

        /** size: the display's width at the right, or its height along the top; shape: its height over its width at the right. */
        void setDisplay (std::unique_ptr<juce::Component> c, Display where, int size, float shape = 0.56f)
        {
            display = std::move (c); place = where; displaySize = size; displayShape = shape;
            if (display != nullptr) addAndMakeVisible (*display);
            resized();
        }

        /** Knobs are drawn up to this size (a vintage panel takes larger ones). */
        void setKnobSize (int w, int h) { knobW = w; knobH = h; resized(); }

        /** The height the panel wants for its rows, display and margins. */
        int idealHeight() const
        {
            const int rows = numRows();
            int h = 20 + rows * (knobH + 30) + 8 * (rows - 1);
            if (display != nullptr && place == Display::top) h += displaySize + 8;
            return h;
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            if (r.isEmpty() || sections.isEmpty()) return;
            if (bars != nullptr || (display != nullptr && place == Display::right))
            {
                auto side = r.removeFromRight (display != nullptr && place == Display::right ? displaySize : 96);
                r.removeFromRight (8);
                if (display != nullptr && place == Display::right)
                {
                    display->setBounds (side.removeFromTop (juce::jmin (side.getHeight() * 2 / 3, juce::roundToInt ((float) side.getWidth() * displayShape))));
                    side.removeFromTop (8);
                }
                if (bars != nullptr) bars->setBounds (side.withSizeKeepingCentre (juce::jmin (side.getWidth(), 110), side.getHeight()));
            }
            if (display != nullptr && place == Display::top)
            {
                display->setBounds (r.removeFromTop (displaySize));
                r.removeFromTop (8);
            }
            const int rows = numRows();
            const int rowH = (r.getHeight() - 8 * (rows - 1)) / rows;
            int index = 0;
            for (int row = 0; row < rows; ++row)
            {
                auto line = r.removeFromTop (rowH);
                r.removeFromTop (8);
                const int count = row < (int) rowCounts.size() && row < rows - 1 ? rowCounts[(size_t) row] : sections.size() - index;
                float total = 0;
                for (int k = 0; k < count; ++k) total += weight (index + k);
                const float usable = (float) (line.getWidth() - 8 * (count - 1));
                for (int k = 0; k < count; ++k, ++index)
                {
                    const int w = juce::roundToInt (usable * weight (index) / total);
                    place_ (*sections[index], k == count - 1 ? line : line.removeFromLeft (w), groups[(size_t) index]);
                    line.removeFromLeft (8);
                }
            }
        }

    private:
        std::vector<int> rowCounts;
        int displaySize = 0, knobW = 76, knobH = 86;
        float displayShape = 0.56f;
        Display place = Display::none;
        DynMeters* meters = nullptr;
        DynMeters::Snapshot snap { -120, -120, 0, 0, -120, 0 };
        float deepest = 0.0f;
        juce::OwnedArray<Section> sections;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<Toggle> toggles;
        juce::OwnedArray<Choice> choices;
        std::vector<std::vector<juce::Component*>> groups;
        std::unique_ptr<DynBars> bars;
        std::unique_ptr<juce::Component> display;

        int numRows() const { return rowCounts.empty() ? 1 : (int) rowCounts.size(); }

        static bool isTitleSwitch (juce::Component* c)
        {
            auto* b = dynamic_cast<juce::TextButton*> (c);
            return b != nullptr && b->getButtonText() == "On";
        }
        static float cells (juce::Component* c)
        {
            if (isTitleSwitch (c)) return 0.0f;
            if (dynamic_cast<juce::ComboBox*> (c) != nullptr) return 1.7f;
            return dynamic_cast<juce::TextButton*> (c) != nullptr ? 0.9f : 1.0f;
        }
        float weight (int section) const
        {
            float w = 0.25f;                     // the section's own margins
            for (auto* c : groups[(size_t) section]) w += cells (c);
            return juce::jmax (1.25f, w);
        }

        /** A section and its controls: a switch labelled "On" sits in the title row; the rest share the width by kind. */
        void place_ (Section& s, juce::Rectangle<int> area, const std::vector<juce::Component*>& items)
        {
            s.setBounds (area);
            std::vector<juce::Component*> inRow;
            for (auto* x : items)
            {
                if (isTitleSwitch (x)) x->setBounds (area.getRight() - 8 - 40, area.getY() + 4, 40, 18);
                else inRow.push_back (x);
            }
            if (! inRow.empty()) layoutCells (s.contentInParent(), inRow, { 1.7f, 0.9f, knobW, knobH, 24, 8, 76 });
        }
    };
}
