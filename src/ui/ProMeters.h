#pragma once

#include <JuceHeader.h>
#include "Motion.h"
#include "Theme.h"
#include "FrequencyColour.h"
#include "Material.h"
#include "../engine/Meters.h"

namespace te = tracktion;

/*  Pro metering in the interface.

    MeterHub attaches a MeterCore to every Tracktion LevelMeasurer it is asked about (track
    meters and the master), through the engine's audio tap (patch 0003), so every meter can
    show VU, PPM, K-System, RMS, sample or true peak with real ballistics. Cores are never
    deleted while the audio thread might still be inside them: retired cores wait two seconds.

    MeterBridge is the master's big meter window: two VU needles (or bars in the chosen scale),
    digital and true peak readouts, correlation, goniometer and a 1/3-octave spectrum. */

namespace tonkori::ui
{
    namespace tm = tonkori::meters;

    class MeterHub : private juce::Timer
    {
    public:
        explicit MeterHub (te::Engine& e) : engine (e)
        {
            auto& p = props();
            scale = (tm::Scale) juce::jlimit (0, (int) tm::Scale::rms, p.getIntValue ("tkMeterScale", (int) tm::Scale::digitalPeak));
            referenceDbfs = (float) p.getDoubleValue ("tkMeterReference", -18.0);
            startTimerHz (30);
        }

        ~MeterHub() override
        {
            stopTimer();
            // each waits until no audio thread is inside its tap (patch 0034); then the taps and cores can go
            for (auto& a : attached) if (a.measurer != nullptr) a.measurer->setAudioTap (nullptr);
        }

        tm::Scale scale;
        float referenceDbfs;
        std::function<void()> onSettingsChanged;

        void setScale (tm::Scale s)
        {
            scale = s;
            props().setValue ("tkMeterScale", (int) s);
            for (auto& a : attached) if (a.core) a.core->wantTruePeak = wantsTruePeak (a);
            if (onSettingsChanged) onSettingsChanged();
        }

        /** Build 63: the displays that move on the display's refresh call this each frame; the peaks are taken once per
            frame however many displays ask (they all read the same published values). */
        void publishFrame()
        {
            const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
            if (now - lastPublish < 0.004) return;
            lastPublish = now;
            for (auto& a : attached) a.core->publish();
        }
        double lastPublish = 0.0;

        void setReference (float dbfs)
        {
            referenceDbfs = dbfs;
            props().setValue ("tkMeterReference", (double) dbfs);
            if (onSettingsChanged) onSettingsChanged();
        }

        /** The core measuring this measurer (created and attached on first use). */
        /** Shared: a meter keeps the core it shows alive, even after its track is deleted and the
            hub retires the core (it used to hold a plain pointer the hub then freed). */
        std::shared_ptr<tm::MeterCore> coreFor (te::LevelMeasurer* m, bool isMaster)
        {
            if (m == nullptr) return nullptr;
            for (auto& a : attached)
                if (a.measurer.get() == m)
                {
                    if (m->getAudioTap() != a.tap.get()) m->setAudioTap (a.tap.get());
                    return a.core;
                }
            Attached a;
            a.measurer = m;
            a.master = isMaster;
            a.core = std::make_shared<tm::MeterCore>();
            a.core->prepare (rate());
            a.core->wantTruePeak = isMaster || scale == tm::Scale::truePeak;
            a.core->wantScope = isMaster;
            a.tap = std::make_unique<Tap> (*a.core);
            m->setAudioTap (a.tap.get());
            attached.push_back (std::move (a));
            return attached.back().core;
        }

        std::shared_ptr<tm::MeterCore> masterCore()
        {
            for (auto& a : attached) if (a.master && a.measurer != nullptr) return a.core;
            return nullptr;
        }

    private:
        struct Tap : te::LevelMeasurer::AudioTap
        {
            explicit Tap (tm::MeterCore& c) : core (c) {}
            void tapAudio (const juce::AudioBuffer<float>& b, int start, int n) noexcept override  { core.process (b, start, n); }
            void tapAudio (const juce::AudioBuffer<double>& b, int start, int n) noexcept override { core.process (b, start, n); }
            tm::MeterCore& core;
        };

        struct Attached
        {
            juce::WeakReference<te::LevelMeasurer> measurer;
            std::shared_ptr<tm::MeterCore> core;      // destroyed after the tap (declared first)
            std::unique_ptr<Tap> tap;
            bool master = false;
        };

        struct Retired { Attached a; double at; };

        te::Engine& engine;
        std::vector<Attached> attached;
        std::vector<Retired> retired;
        double preparedRate = 0;

        juce::PropertiesFile& props() { return engine.getPropertyStorage().getPropertiesFile(); }

        bool wantsTruePeak (const Attached& a) const { return a.master || scale == tm::Scale::truePeak; }

        double rate() const
        {
            const auto r = engine.getDeviceManager().getSampleRate();
            return r > 0 ? r : 48000.0;
        }

        int ticks = 0;

        void timerCallback() override
        {
            for (auto& a : attached) a.core->publish();
            if (++ticks % 15 != 0) return;
            const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;

            // measurers that went away (track deleted): retire their cores
            for (auto it = attached.begin(); it != attached.end();)
                if (it->measurer == nullptr) { retired.push_back ({ std::move (*it), now }); it = attached.erase (it); }
                else ++it;

            // device rate changed: re-create every core at the new rate
            if (std::abs (rate() - preparedRate) > 0.5)
            {
                preparedRate = rate();
                for (auto& a : attached)
                {
                    auto fresh = std::make_shared<tm::MeterCore>();
                    fresh->prepare (preparedRate);
                    fresh->wantTruePeak = wantsTruePeak (a);
                    fresh->wantScope = a.master;
                    auto tap = std::make_unique<Tap> (*fresh);
                    a.measurer->setAudioTap (tap.get());
                    Attached old;
                    old.core = std::move (a.core);
                    old.tap = std::move (a.tap);
                    retired.push_back ({ std::move (old), now });
                    a.core = std::move (fresh);
                    a.tap = std::move (tap);
                }
            }

            retired.erase (std::remove_if (retired.begin(), retired.end(), [now] (const Retired& r) { return now - r.at > 2.0; }), retired.end());
        }
    };

    //==============================================================================
    /** Scale marks for a scale, as (dBFS position, label). */
    inline std::vector<std::pair<float, juce::String>> scaleMarks (tm::Scale s, float ref)
    {
        std::vector<std::pair<float, juce::String>> m;
        const float z = tm::scaleZeroDbfs (s, ref);
        auto rel = [&] (std::initializer_list<int> v, bool plus)
        {
            for (int d : v) m.push_back ({ z + (float) d, (plus && d > 0 ? "+" : "") + juce::String (d) });
        };
        switch (s)
        {
            case tm::Scale::vu:        rel ({ 3, 0, -3, -7, -10, -20 }, true); break;
            case tm::Scale::ppmTypeI:  rel ({ 5, 0, -5, -10, -20, -30, -40, -50 }, true); break;
            case tm::Scale::ppmNordic: rel ({ 12, 9, 6, 0, -6, -12, -18, -24, -36 }, true); m.push_back ({ z, "TEST" }); break;
            case tm::Scale::ppmEbu:    rel ({ 12, 8, 4, -4, -8, -12 }, true); m.push_back ({ z, "TEST" }); break;
            case tm::Scale::ppmBbc:
                for (int mark = 1; mark <= 7; ++mark) m.push_back ({ z + (float) ((mark - 4) * 4), juce::String (mark) });
                break;
            case tm::Scale::k20: rel ({ 4, 0, -4, -8, -12, -20, -30, -40 }, true); break;
            case tm::Scale::k14: case tm::Scale::k12: rel ({ 4, 0, -4, -8, -12, -20, -30, -40 }, true); break;
            default: for (int d : { 0, -3, -6, -12, -18, -24, -36, -48, -60 }) m.push_back ({ (float) d, juce::String (d) }); break;
        }
        return m;
    }

    /** Bottom and top of the bar range for a scale (dBFS). */
    inline juce::Range<float> scaleRange (tm::Scale s, float ref)
    {
        const float z = tm::scaleZeroDbfs (s, ref);
        switch (s)
        {
            case tm::Scale::vu:                                       return { z - 22.0f, z + 4.0f };
            case tm::Scale::ppmTypeI:                                 return { z - 55.0f, z + 6.0f };
            case tm::Scale::ppmBbc: case tm::Scale::ppmEbu: case tm::Scale::ppmNordic: return { z - 16.0f, z + 14.0f };
            case tm::Scale::k20: case tm::Scale::k14: case tm::Scale::k12: return { z - 40.0f, juce::jmin (0.0f, z + 20.0f) };
            default:                                                  return { -60.0f, 0.0f };
        }
    }

    //==============================================================================
    /** What the instruments of the bridge share (relief rule 4: what is on gives light, what is off is a dark
        aperture): each is a window let into the plate, dark behind its glass in every scheme, and what it
        shows is drawn in light. With relief off they are the flat panels they were. */
    namespace bridge
    {
        inline juce::Colour glass()  { return colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.72f) : juce::Colour (0xff070706); }
        inline juce::Colour light()  { return colours::lightTheme ? juce::Colour (0xfff1ede2) : colours::meterLo; }
        /** Ink for what is printed on the glass (the scheme's own text colour when relief is off). */
        inline juce::Colour ink (float alpha) { return (relief::on() ? light() : colours::text).withAlpha (alpha); }
        inline void window (juce::Graphics& g, juce::Rectangle<float> r, float radius = 4.0f)
        {
            if (relief::on()) relief::well (g, r.withTrimmedBottom (1.0f), radius, glass());
            else { g.setColour (colours::bg); g.fillRoundedRectangle (r, radius); }
        }
        /** A small window for figures (as under the mixer's faders): pale by day, dark by night. */
        inline void figures (juce::Graphics& g, juce::Rectangle<float> r)
        {
            if (! relief::on()) return;
            relief::well (g, r.withTrimmedBottom (1.0f), 3.0f, colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.04f) : juce::Colour (0xff0b0b0a));
        }
    }

    //==============================================================================
    /** Stereo bar meter in the chosen scale, with peak hold and an over light; used in mixer strips. */
    class BarMeter : public juce::Component
    {
    public:
        // Build 63: the bars move on the display's own refresh (their ballistics are timed in seconds, not ticks)
        BarMeter() { vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { if (hub != nullptr) hub->publishFrame(); update(); }); }

        void setSource (std::shared_ptr<tm::MeterCore> c, MeterHub* h) { core = std::move (c); hub = h; }

        void update()
        {
            const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            const double dt = lastUpdate > 0 ? juce::jmin (0.1, now - lastUpdate) : 1.0 / 30.0;
            lastUpdate = now;
            if (core == nullptr || hub == nullptr)
            {
                if (value[0] > -120.0f || value[1] > -120.0f) { value[0] = value[1] = -120.0f; repaint(); }
                return;
            }
            const auto s = hub->scale;
            bool moved = false;
            for (int c = 0; c < 2; ++c)
            {
                const float sp = core->publishedPeak[c];
                const float tp = core->wantTruePeak ? core->publishedTrue[c] : sp;
                const float hold = peak[c].holdDb;
                const bool over = peak[c].over;
                peak[c].update (s == tm::Scale::truePeak ? tp : sp, now, dt);
                const float v = (s == tm::Scale::digitalPeak || s == tm::Scale::truePeak) ? peak[c].db : tm::readingDb (*core, s, c);
                moved = moved || std::abs (v - value[c]) > 0.05f || hold != peak[c].holdDb || over != peak[c].over;
                value[c] = v;
            }
            // the over lamp lights at once and fades when the overs are reset (Build 63)
            const double lampWas = overGlow.level;
            overGlow.set (peak[0].over || peak[1].over ? 1.0 : 0.0);
            overGlow.step (dt);
            if (moved || overGlow.level != lampWas) repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            if (relief::on()) { paintWindow (g); return; }
            g.setColour (colours::bg);
            g.fillRoundedRectangle (r, 2.0f);
            auto led = r.removeFromTop (5.0f);
            g.setColour (colours::line.interpolatedWith (colours::record, (float) overGlow.level));   // Build 63: fades when reset
            g.fillRect (led.reduced (1.0f, 0.0f));
            r.removeFromTop (2.0f);
            if (hub == nullptr) return;
            const auto range = scaleRange (hub->scale, hub->referenceDbfs);
            const float zero = tm::scaleZeroDbfs (hub->scale, hub->referenceDbfs);
            const float w = (r.getWidth() - 1.0f) / 2.0f;
            auto y = [&] (float db) { return r.getBottom() - juce::jlimit (0.0f, 1.0f, (db - range.getStart()) / range.getLength()) * r.getHeight(); };
            for (int c = 0; c < 2; ++c)
            {
                auto bar = juce::Rectangle<float> (r.getX() + c * (w + 1.0f), r.getY(), w, r.getHeight());
                const float top = y (value[c]);
                // green below the reference, amber to the scale's 0, red above
                g.setColour (colours::play.darker (0.15f));
                g.fillRect (bar.withTop (juce::jmax (top, y (zero - 8.0f))));
                if (top < y (zero - 8.0f)) { g.setColour (colours::warn); g.fillRect (bar.withTop (juce::jmax (top, y (zero))).withBottom (y (zero - 8.0f))); }
                if (top < y (zero))        { g.setColour (colours::record); g.fillRect (bar.withTop (top).withBottom (y (zero))); }
                g.setColour (colours::text);
                g.fillRect (bar.getX(), y (peak[c].holdDb), w, 1.5f);
            }
            g.setColour (colours::warn.withAlpha (0.8f));
            g.fillRect (r.getX(), y (zero), r.getWidth(), 1.0f);
        }

        void mouseDown (const juce::MouseEvent&) override { peak[0].over = peak[1].over = false; repaint(); }

        /** Where a level sits on the bars, from the component's top (for a scale printed beside them). */
        float yForDb (float db) const
        {
            auto r = getLocalBounds().toFloat();
            if (relief::on()) { r = r.withTrimmedBottom (1.0f).reduced (2.0f, 2.0f); r.removeFromTop (6.0f); }
            else r.removeFromTop (7.0f);
            if (hub == nullptr) return r.getBottom();
            const auto range = scaleRange (hub->scale, hub->referenceDbfs);
            return r.getBottom() - juce::jlimit (0.0f, 1.0f, (db - range.getStart()) / range.getLength()) * r.getHeight();
        }

        /** With relief: a window in the plate. Behind it two columns of lamps, 2 px each: lit in
            the scheme's light up to the reference zone, ochre to the scale's 0, vermilion above;
            dark where the signal is not. The over lamp sits above; the hold is one bright lamp. */
        void paintWindow (juce::Graphics& g)
        {
            auto r = getLocalBounds().toFloat().withTrimmedBottom (1.0f);
            relief::well (g, r, 2.5f, colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.72f) : juce::Colour (0xff070706));
            r = r.reduced (2.0f, 2.0f);
            relief::lampGlowing (g, r.removeFromTop (4.0f).reduced (0.5f, 0.0f), colours::record, (float) overGlow.level);   // Build 63: fades when reset
            r.removeFromTop (2.0f);
            if (hub == nullptr) return;
            const auto range = scaleRange (hub->scale, hub->referenceDbfs);
            const float zero = tm::scaleZeroDbfs (hub->scale, hub->referenceDbfs);
            const float w = (r.getWidth() - 1.0f) / 2.0f;
            auto y = [&] (float db) { return r.getBottom() - juce::jlimit (0.0f, 1.0f, (db - range.getStart()) / range.getLength()) * r.getHeight(); };
            const float yRef = y (zero - 8.0f), yZero = y (zero);
            const auto lo = (colours::lightTheme ? juce::Colour (0xfff1ede2) : colours::meterLo).withMultipliedAlpha (0.82f);     // the hold lamp is the brightest
            const auto dark = juce::Colours::white.withAlpha (0.07f);
            const float pitch = 3.0f;
            for (int c = 0; c < 2; ++c)
            {
                const float x = r.getX() + (float) c * (w + 1.0f);
                const float top = y (value[c]), hold = y (peak[c].holdDb);
                for (float yy = r.getBottom() - 2.0f; yy >= r.getY(); yy -= pitch)
                {
                    const bool lit = yy + 1.0f >= top;
                    const bool isHold = std::abs (yy - hold) < pitch * 0.5f && peak[c].holdDb > range.getStart();
                    const auto zone = yy < yZero ? colours::record : (yy < yRef ? colours::meterRef : lo);
                    g.setColour (isHold ? zone.withAlpha (1.0f) : (lit ? zone : dark));
                    g.fillRect (x, yy, w, 2.0f);
                }
            }
            // the scale's 0, marked on the glass
            g.setColour (colours::meterRef.withAlpha (0.9f));
            g.fillRect (r.getX() - 1.0f, yZero - 0.5f, r.getWidth() + 2.0f, 1.0f);
        }

    private:
        std::shared_ptr<tm::MeterCore> core;
        MeterHub* hub = nullptr;
        tm::PeakDisplay peak[2];
        float value[2] = { -120.0f, -120.0f };
        double lastUpdate = 0;
        std::unique_ptr<juce::VBlankAttachment> vblank;
        motion::Glow overGlow;
    };

    //==============================================================================
    /** An analogue VU face: -20 ... +3 VU, red above 0, needle with the IEC ballistics.
        With relief it is the mixer's VU at full size: a lit card in a window, its needle behind the glass. */
    class NeedleVU : public juce::Component
    {
    public:
        NeedleVU (const juce::String& n) : name (n) {}
        float vuValue = -30.0f;   // in VU (dB relative to the reference)

        /** A VU's deflection follows the voltage, not the decibels: 0 at -20 VU, 1 at +3 VU. */
        static float travel (float vu, float below = -22.0f, float above = 3.5f)
        {
            const float lin = juce::Decibels::decibelsToGain (juce::jlimit (below, above, vu));
            const float lo = juce::Decibels::decibelsToGain (-20.0f), hi = juce::Decibels::decibelsToGain (3.0f);
            return (lin - lo) / (hi - lo);
        }

        void paint (juce::Graphics& g) override
        {
            if (! relief::on()) { paintFlat (g); return; }
            auto window = getLocalBounds().toFloat().reduced (2.0f, 2.0f).withTrimmedBottom (1.0f);
            relief::well (g, window, 5.0f, juce::Colours::black);
            const auto card = window.reduced (3.0f);
            // the card, lit from above (by day: paper; by night: a lamp behind it)
            const auto top = colours::lightTheme ? juce::Colour (0xfffbf8ef) : juce::Colour (0xffe9dfc6);
            const auto bottom = colours::lightTheme ? juce::Colour (0xffe9e4d6) : juce::Colour (0xffbfb292);
            g.setGradientFill (juce::ColourGradient (top, 0.0f, card.getY(), bottom, 0.0f, card.getBottom(), false));
            g.fillRoundedRectangle (card, 3.0f);

            g.saveState();
            g.reduceClipRegion (card.toNearestInt());
            const juce::Colour ink (0xff23221f), red (0xffc4432c);
            const float h = card.getHeight();
            const float radius = juce::jmin (h * 0.92f, card.getWidth() * 0.78f);
            const juce::Point<float> pivot (card.getCentreX(), card.getBottom() + h * 0.18f);
            // the sweep is as wide as the card lets the figures at its ends be read
            const float sweep = std::asin (juce::jlimit (0.30f, 0.62f, (card.getWidth() * 0.5f - 17.0f) / (radius + 11.0f)));
            auto angleFor = [sweep] (float v) { return juce::jmap (travel (v, -24.0f, 3.6f), -sweep, sweep); };
            auto at = [&] (float a, float rad) { return pivot + juce::Point<float> (std::sin (a) * rad, -std::cos (a) * rad); };

            juce::Path arc, hot;
            arc.addCentredArc (pivot.x, pivot.y, radius, radius, 0.0f, angleFor (-20.0f), angleFor (0.0f), true);
            hot.addCentredArc (pivot.x, pivot.y, radius + 1.5f, radius + 1.5f, 0.0f, angleFor (0.0f), angleFor (3.0f), true);
            g.setColour (ink);
            g.strokePath (arc, juce::PathStrokeType (1.2f));
            g.setColour (red);
            g.strokePath (hot, juce::PathStrokeType (4.0f));
            const auto figures = juce::Font (juce::FontOptions (juce::Font::getDefaultSansSerifFontName(), juce::jlimit (8.0f, 11.0f, h * 0.075f), juce::Font::plain));
            g.setFont (figures);
            for (int v : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
            {
                const float a = angleFor ((float) v);
                const bool major = v == -20 || v == -10 || v == -7 || v == -5 || v == -3 || v == 0 || v == 3;
                g.setColour (v > 0 ? red : ink);
                g.drawLine ({ at (a, radius), at (a, radius + (major ? 7.0f : 4.0f)) }, major ? 1.2f : 0.9f);
                if (major)
                    g.drawText (juce::String (std::abs (v)), juce::Rectangle<float> (20.0f, 12.0f).withCentre (at (a, radius + 14.0f)), juce::Justification::centred);
            }
            g.setColour (ink.withAlpha (0.8f));
            g.setFont (figures.withHeight (figures.getHeight() + 4.0f));
            g.drawText ("VU", card.withTrimmedTop (h * 0.52f).withHeight (18.0f), juce::Justification::centred);
            g.setColour (ink.withAlpha (0.55f));
            g.setFont (figures.withHeight (figures.getHeight() - 0.5f));
            g.drawText (name, card.withTrimmedTop (h * 0.52f + 18.0f).withHeight (12.0f), juce::Justification::centred);

            // the needle and the shadow it throws on the card
            const float a = angleFor (vuValue);
            g.setColour (juce::Colours::black.withAlpha (0.16f));
            g.drawLine ({ at (a, h * 0.10f).translated (2.0f, 2.0f), at (a, radius + 6.0f).translated (2.0f, 2.0f) }, 1.8f);
            g.setColour (juce::Colour (0xff161513));
            g.drawLine ({ at (a, h * 0.10f), at (a, radius + 6.0f) }, 1.4f);
            g.restoreState();

            // the cover over the pivot, and the glass
            auto cover = card.withTop (card.getBottom() - h * 0.14f);
            g.setColour (juce::Colour (0xff1b1a18));
            g.fillRoundedRectangle (cover, 2.5f);
            g.fillRect (cover.withHeight (4.0f));
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.16f * relief::amount()), 0.0f, card.getY(),
                                                      juce::Colours::white.withAlpha (0.0f), 0.0f, card.getY() + h * 0.45f, false));
            g.fillRoundedRectangle (card, 3.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.30f * relief::amount()), 0.0f, card.getY(),
                                                      juce::Colours::black.withAlpha (0.0f), 0.0f, card.getY() + 7.0f, false));
            g.fillRoundedRectangle (card.withHeight (10.0f), 3.0f);           // the window's upper edge shades the card
        }

        /** Relief off: the face as it was, with the needle kept inside it. */
        void paintFlat (juce::Graphics& g)
        {
            auto r = getLocalBounds().toFloat().reduced (4.0f);
            g.setColour (juce::Colour (0xfff2e6c9));
            g.fillRoundedRectangle (r, 6.0f);
            g.saveState();
            g.reduceClipRegion (r.toNearestInt());
            const auto centre = juce::Point<float> (r.getCentreX(), r.getBottom() + r.getHeight() * 0.30f);
            const float radius = juce::jmin (r.getHeight() * 0.95f, r.getWidth() * 0.80f);
            auto angleFor = [] (float vu) { return juce::jmap (travel (vu), -0.65f, 0.65f); };
            auto pointAt = [&] (float a, float rad) { return centre + juce::Point<float> (std::sin (a) * rad, -std::cos (a) * rad); };

            juce::Path arc;
            arc.addCentredArc (centre.x, centre.y, radius * 0.78f, radius * 0.78f, 0.0f, angleFor (-20.0f), angleFor (0.0f), true);
            g.setColour (juce::Colour (0xff2a2a2a));
            g.strokePath (arc, juce::PathStrokeType (1.5f));
            juce::Path red;
            red.addCentredArc (centre.x, centre.y, radius * 0.78f, radius * 0.78f, 0.0f, angleFor (0.0f), angleFor (3.0f), true);
            g.setColour (juce::Colour (0xffc0392b));
            g.strokePath (red, juce::PathStrokeType (3.0f));
            g.setFont (font (10.0f, true));
            for (int v : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
            {
                const float a = angleFor ((float) v);
                g.setColour (v > 0 ? juce::Colour (0xffc0392b) : juce::Colour (0xff2a2a2a));
                g.drawLine (juce::Line<float> (pointAt (a, radius * 0.78f), pointAt (a, radius * 0.86f)), 1.2f);
                if (v == -20 || v == -10 || v == -7 || v == -5 || v == -3 || v == 0 || v == 3)
                {
                    const auto p = pointAt (a, radius * 0.94f);
                    g.drawText ((v > 0 ? "+" : "") + juce::String (v), juce::Rectangle<float> (26.0f, 12.0f).withCentre (p), juce::Justification::centred);
                }
            }
            g.setColour (juce::Colour (0xff2a2a2a));
            g.setFont (font (16.0f, true));
            g.drawText ("VU", r.withTrimmedTop (r.getHeight() * 0.66f).withHeight (20.0f), juce::Justification::centred);
            g.setFont (font (10.0f));
            g.drawText (name, r.withTrimmedTop (r.getHeight() * 0.82f).withHeight (14.0f), juce::Justification::centred);

            const float a = angleFor (vuValue);
            g.setColour (juce::Colours::black);
            g.drawLine (juce::Line<float> (pointAt (a, radius * 0.35f), pointAt (a, radius * 0.9f)), 1.6f);
            g.restoreState();
        }

    private:
        juce::String name;
    };

    //==============================================================================
    /** Goniometer (L/R rotated 45 degrees, mono is vertical) and correlation bar. */
    class Goniometer : public juce::Component
    {
    public:
        void setSource (std::shared_ptr<tm::MeterCore> c) { core = std::move (c); }

        void paint (juce::Graphics& g) override
        {
            if (! relief::on()) { paintFlat (g); return; }
            auto r = getLocalBounds().toFloat();
            auto corrArea = r.removeFromBottom (30.0f);
            bridge::window (g, r);
            const auto c = r.getCentre();
            const float half = juce::jmin (r.getWidth(), r.getHeight()) * 0.44f;
            // the axes, engraved on the glass: mid upright, side across, left and right on the diagonals
            g.setColour (bridge::ink (0.16f));
            g.fillRect (c.x - 0.5f, c.y - half, 1.0f, half * 2.0f);
            g.fillRect (c.x - half, c.y - 0.5f, half * 2.0f, 1.0f);
            g.setColour (bridge::ink (0.09f));
            g.drawLine (c.x - half * 0.7f, c.y - half * 0.7f, c.x + half * 0.7f, c.y + half * 0.7f, 1.0f);
            g.drawLine (c.x + half * 0.7f, c.y - half * 0.7f, c.x - half * 0.7f, c.y + half * 0.7f, 1.0f);
            g.setFont (font (10.0f));
            g.setColour (bridge::ink (0.5f));
            g.drawText ("M", juce::Rectangle<float> (c.x - 8.0f, r.getY() + 5.0f, 16.0f, 12.0f), juce::Justification::centred);
            g.drawText ("L", juce::Rectangle<float> (c.x - half * 0.75f - 15.0f, c.y - half * 0.75f - 13.0f, 14.0f, 12.0f), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (c.x + half * 0.75f + 1.0f, c.y - half * 0.75f - 13.0f, 14.0f, 12.0f), juce::Justification::centred);

            const float v = core ? core->correlation.load() : 0.0f;
            if (core != nullptr)
            {
                // the trace is the light in this window: in the colour of what is sounding (a low sound's is red: that the two sides oppose
                // is said by the lamp and the figure under it). With those colours switched off, pale, and vermilion when they oppose
                const int w = core->scopeWrite.load (std::memory_order_acquire);
                const int n = 1024;
                g.saveState();
                g.reduceClipRegion (r.reduced (3.0f).toNearestInt());
                g.setColour (heard (bridge::glass(), v < -0.1f ? colours::record : bridge::light()).withAlpha (0.62f));
                for (int i = 0; i < n; ++i)
                {
                    const int idx = (w - n + i + tm::MeterCore::scopeSize) & (tm::MeterCore::scopeSize - 1);
                    const float l = core->scopeL[(size_t) idx].load (std::memory_order_relaxed), rr = core->scopeR[(size_t) idx].load (std::memory_order_relaxed);
                    const float side = (l - rr) * 0.7071f, mid = (l + rr) * 0.7071f;
                    g.fillRect (c.x + side * half - 0.6f, c.y - mid * half - 0.6f, 1.3f, 1.3f);
                }
                g.restoreState();
            }

            // correlation: a slot from -1 to +1 with one lamp travelling in it; the figures are printed on the plate under it
            corrArea.removeFromTop (6.0f);
            auto slot = corrArea.removeFromTop (8.0f);
            relief::well (g, slot.withTrimmedBottom (1.0f), 3.0f, bridge::glass());
            const auto track = slot.withTrimmedBottom (1.0f).reduced (3.0f, 2.0f);
            const float x = track.getX() + (juce::jlimit (-1.0f, 1.0f, v) + 1.0f) * 0.5f * track.getWidth();
            g.setColour (bridge::ink (0.22f));
            g.fillRect (track.getCentreX() - 0.5f, track.getY(), 1.0f, track.getHeight());                 // 0: the two sides unrelated
            const bool opposed = v < -0.1f;                     // a hair below 0 is two unrelated sides, not opposition
            const auto lampColour = opposed ? colours::record : bridge::light();
            g.setColour (lampColour.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (juce::jmin (x, track.getCentreX()), track.getY(), std::abs (x - track.getCentreX()), track.getHeight()));
            relief::lamp (g, juce::Rectangle<float> (7.0f, track.getHeight()).withCentre ({ x, track.getCentreY() }), lampColour, true);
            g.setFont (font (9.5f));
            g.setColour (colours::textFaint);
            g.drawText ("-1", corrArea, juce::Justification::centredLeft);
            g.drawText ("+1", corrArea, juce::Justification::centredRight);
            g.setColour (opposed ? colours::record : colours::textDim);
            g.drawText ("correlation " + juce::String (v, 2), corrArea, juce::Justification::centred);
        }

        /** Relief off: as it was. */
        void paintFlat (juce::Graphics& g)
        {
            auto r = getLocalBounds().toFloat();
            auto corrArea = r.removeFromBottom (18.0f);
            g.setColour (colours::bg);
            g.fillRoundedRectangle (r, 4.0f);
            const auto c = r.getCentre();
            const float half = juce::jmin (r.getWidth(), r.getHeight()) * 0.45f;
            g.setColour (colours::line);
            g.drawLine (c.x, c.y - half, c.x, c.y + half, 1.0f);
            g.drawLine (c.x - half, c.y, c.x + half, c.y, 1.0f);
            g.drawLine (c.x - half * 0.7f, c.y - half * 0.7f, c.x + half * 0.7f, c.y + half * 0.7f, 0.6f);
            g.drawLine (c.x + half * 0.7f, c.y - half * 0.7f, c.x - half * 0.7f, c.y + half * 0.7f, 0.6f);
            g.setFont (font (10.0f));
            g.setColour (colours::textFaint);
            g.drawText ("M", juce::Rectangle<float> (c.x - 8, r.getY() + 2, 16, 12), juce::Justification::centred);
            g.drawText ("L", juce::Rectangle<float> (c.x - half * 0.75f - 14, c.y - half * 0.75f - 12, 14, 12), juce::Justification::centred);
            g.drawText ("R", juce::Rectangle<float> (c.x + half * 0.75f, c.y - half * 0.75f - 12, 14, 12), juce::Justification::centred);

            if (core != nullptr)
            {
                const int w = core->scopeWrite.load (std::memory_order_acquire);
                const int n = 1024;
                g.setColour (heard (colours::bg, colours::play).withAlpha (0.55f));
                for (int i = 0; i < n; ++i)
                {
                    const int idx = (w - n + i + tm::MeterCore::scopeSize) & (tm::MeterCore::scopeSize - 1);
                    const float l = core->scopeL[(size_t) idx].load (std::memory_order_relaxed), rr = core->scopeR[(size_t) idx].load (std::memory_order_relaxed);
                    const float side = (l - rr) * 0.7071f, mid = (l + rr) * 0.7071f;
                    g.fillRect (c.x + side * half, c.y - mid * half, 1.2f, 1.2f);
                }
            }

            auto bar = corrArea.reduced (0, 4);
            g.setColour (colours::bg);
            g.fillRoundedRectangle (bar, 3.0f);
            const float v = core ? core->correlation.load() : 0.0f;
            const float x = bar.getX() + (v + 1.0f) * 0.5f * bar.getWidth();
            g.setColour (v < 0 ? colours::record : colours::play);
            g.fillRect (juce::Rectangle<float> (juce::jmin (x, bar.getCentreX()), bar.getY(), std::abs (x - bar.getCentreX()), bar.getHeight()));
            g.setColour (colours::textDim);
            g.setFont (font (9.5f));
            g.drawText ("-1", bar, juce::Justification::centredLeft);
            g.drawText ("+1", bar, juce::Justification::centredRight);
            g.drawText ("correlation " + juce::String (v, 2), bar, juce::Justification::centred);
        }

    private:
        std::shared_ptr<tm::MeterCore> core;
        spectral::Ear ear;

        /** The colour of what is sounding, as it reads on this ground; the plain one in silence, or with the colours switched off. */
        juce::Colour heard (juce::Colour ground, juce::Colour plain)
        {
            if (core == nullptr || ! spectral::inSpectra()) return plain;
            const int w = core->scopeWrite.load (std::memory_order_acquire);
            const double region = ear.hear (core->preparedRate.load(), [&] (int i)
            {
                const auto k = (size_t) ((w - spectral::Measurer::size + i + tm::MeterCore::scopeSize) & (tm::MeterCore::scopeSize - 1));
                return 0.5f * (core->scopeL[k].load (std::memory_order_relaxed) + core->scopeR[k].load (std::memory_order_relaxed));
            });
            return region < 0.0 ? plain : spectral::regionOn (region, ground);
        }
    };

    //==============================================================================
    /** 1/3-octave spectrum of the master (31 bands, 20 Hz - 20 kHz), with slow peak hold. */
    class SpectrumView : public juce::Component
    {
    public:
        void setSource (std::shared_ptr<tm::MeterCore> c) { core = std::move (c); }

        void update()
        {
            if (core == nullptr) return;
            const double fs = core->preparedRate.load();
            if (fs <= 0) return;
            const int w = core->scopeWrite.load (std::memory_order_acquire);
            for (int i = 0; i < fftSize; ++i)
            {
                const int idx = (w - fftSize + i + tm::MeterCore::scopeSize) & (tm::MeterCore::scopeSize - 1);
                const float win = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1));
                data[(size_t) i] = 0.5f * (core->scopeL[(size_t) idx].load (std::memory_order_relaxed) + core->scopeR[(size_t) idx].load (std::memory_order_relaxed)) * win;
            }
            std::fill (data.begin() + fftSize, data.end(), 0.0f);
            fft.performFrequencyOnlyForwardTransform (data.data());
            for (int b = 0; b < numBands; ++b)
            {
                const double fc = 1000.0 * std::pow (2.0, (b - 17) / 3.0);
                const double lo = fc / std::pow (2.0, 1.0 / 6.0), hi = fc * std::pow (2.0, 1.0 / 6.0);
                double e = 0;
                for (int k = juce::jmax (1, (int) (lo * fftSize / fs)); k <= juce::jmin (fftSize / 2, (int) (hi * fftSize / fs)); ++k)
                    e += (double) data[(size_t) k] * data[(size_t) k];
                const float db = (float) juce::Decibels::gainToDecibels (std::sqrt (e) * 4.0 / fftSize, -100.0);
                level[(size_t) b] = juce::jmax (db, level[(size_t) b] - 1.0f);
                hold[(size_t) b] = juce::jmax (level[(size_t) b], hold[(size_t) b] - 0.15f);
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            if (! relief::on()) { paintFlat (g); return; }
            auto r = getLocalBounds().toFloat();
            bridge::window (g, r);
            auto plot = r.withTrimmedBottom (1.0f).reduced (8.0f, 8.0f).withTrimmedBottom (14.0f).withTrimmedLeft (22.0f);
            const float bw = plot.getWidth() / numBands;
            auto y = [&] (float db) { return plot.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f) * plot.getHeight(); };
            // the levels, engraved: a hairline and its figure every 12 dB
            g.setFont (mono (9.0f));
            for (int d : { 0, -12, -24, -36, -48, -60, -72 })
            {
                const float yy = std::floor (y ((float) d)) + 0.5f;
                g.setColour (bridge::ink (d == 0 ? 0.20f : 0.09f));
                g.fillRect (plot.getX(), yy, plot.getWidth(), 1.0f);
                g.setColour (bridge::ink (0.42f));
                g.drawText (juce::String (d), juce::Rectangle<float> (r.getX() + 4.0f, yy - 6.0f + (d == 0 ? 5.0f : 0.0f), 22.0f, 12.0f), juce::Justification::centredRight);
            }
            // 31 columns of lamps: lit to the band's level, the peak held as one bright lamp above
            const auto lit = bridge::light().withMultipliedAlpha (0.80f);
            const bool hues = spectral::inSpectra();                        // each third of an octave in the colour of its pitch
            auto pitch3 = [] (int b) { return 1000.0 * std::pow (2.0, (b - 17) / 3.0); };
            const float pitch = 3.0f;
            for (int b = 0; b < numBands; ++b)
            {
                const float x = plot.getX() + (float) b * bw + 1.0f, w = bw - 2.0f;
                const float top = y (level[(size_t) b]);
                if (top < plot.getBottom() - 1.0f)
                {
                    g.setColour (hues ? spectral::pitchOn (pitch3 (b), bridge::glass()).withAlpha (0.85f) : lit);
                    g.fillRect (x, top, w, plot.getBottom() - top);
                }
                if (hold[(size_t) b] > -79.0f)
                {
                    g.setColour (hues ? spectral::pitchOn (pitch3 (b), bridge::glass(), 6.0f) : bridge::light());
                    g.fillRect (x, y (hold[(size_t) b]) - 1.0f, w, 2.0f);
                }
            }
            g.setColour (bridge::glass());                                   // the gaps between the lamps
            for (float yy = plot.getBottom() - pitch; yy > plot.getY() - 2.0f; yy -= pitch) g.fillRect (plot.getX(), yy, plot.getWidth(), 1.0f);
            g.setColour (bridge::ink (0.45f));
            g.setFont (font (9.5f));
            const char* labels[] = { "31", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
            for (int i = 0; i < 10; ++i)
                g.drawText (labels[i], juce::Rectangle<float> (plot.getX() + (float) (2 + i * 3) * bw - 10.0f, plot.getBottom() + 2.0f, bw + 20.0f, 11.0f), juce::Justification::centred);
        }

        /** Relief off: as it was. */
        void paintFlat (juce::Graphics& g)
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (colours::bg);
            g.fillRoundedRectangle (r, 4.0f);
            auto plot = r.reduced (6.0f, 6.0f).withTrimmedBottom (12.0f);
            const float bw = plot.getWidth() / numBands;
            auto y = [&] (float db) { return plot.getBottom() - juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f) * plot.getHeight(); };
            g.setColour (colours::line);
            for (int d : { -12, -24, -36, -48, -60, -72 }) g.drawHorizontalLine ((int) y ((float) d), plot.getX(), plot.getRight());
            for (int b = 0; b < numBands; ++b)
            {
                auto bar = juce::Rectangle<float> (plot.getX() + b * bw + 1.0f, y (level[(size_t) b]), bw - 2.0f, plot.getBottom() - y (level[(size_t) b]));
                g.setColour (spectral::inSpectra() ? spectral::pitchOn (1000.0 * std::pow (2.0, (b - 17) / 3.0), colours::bg).withAlpha (0.85f) : colours::accent.withAlpha (0.75f));
                g.fillRect (bar);
                g.setColour (colours::text);
                g.fillRect (bar.getX(), y (hold[(size_t) b]), bar.getWidth(), 1.0f);
            }
            g.setColour (colours::textFaint);
            g.setFont (font (9.5f));
            const char* labels[] = { "31", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
            for (int i = 0; i < 10; ++i)
                g.drawText (labels[i], juce::Rectangle<float> (plot.getX() + (2 + i * 3) * bw - 10.0f, plot.getBottom() + 1.0f, bw + 20.0f, 11.0f), juce::Justification::centred);
        }

    private:
        static constexpr int fftOrder = 12, fftSize = 1 << fftOrder, numBands = 31;
        std::shared_ptr<tm::MeterCore> core;
        juce::dsp::FFT fft { fftOrder };
        std::array<float, (size_t) (2 * fftSize)> data {};
        std::array<float, (size_t) numBands> level = filled (-100.0f), hold = filled (-100.0f);
        static std::array<float, (size_t) numBands> filled (float v) { std::array<float, (size_t) numBands> a; a.fill (v); return a; }
    };

    //==============================================================================
    /** Every track and bus side by side (name, meter on the bridge's scale, peak readout). */
    class TrackMeters : public juce::Component
    {
    public:
        struct Source { juce::String name; te::LevelMeasurer* measurer; juce::Colour colour; };

        explicit TrackMeters (MeterHub& h) : hub (h) {}

        void setSources (const std::vector<Source>& s)
        {
            bool same = s.size() == strips.size();
            for (size_t i = 0; same && i < s.size(); ++i) same = strips[i]->measurer == s[i].measurer && strips[i]->name == s[i].name;
            if (! same)
            {
                strips.clear();
                for (auto& src : s)
                {
                    auto st = std::make_unique<Strip>();
                    st->name = src.name; st->measurer = src.measurer; st->colour = src.colour;
                    addAndMakeVisible (st->bar);
                    strips.push_back (std::move (st));
                }
                resized();
            }
            for (auto& st : strips)
            {
                auto core = hub.coreFor (st->measurer, false);
                st->bar.setSource (core, &hub);
                st->bar.update();
                if (core != nullptr) st->max = juce::jmax (st->max, core->publishedPeak[0], core->publishedPeak[1]);
            }
            repaint();
        }

        int idealWidth() const { return (int) strips.size() * stripWidth + 8; }

        void resized() override
        {
            int x = 4;
            for (auto& st : strips)
            {
                if (relief::on()) st->bar.setBounds (x + (stripWidth - 4 - 26) / 2, 28, 26, getHeight() - 28 - 30);
                else st->bar.setBounds (x + (stripWidth - 26) / 2, 18, 26, getHeight() - 40);
                x += stripWidth;
            }
        }

        void paint (juce::Graphics& g) override
        {
            if (shownRelief != relief::on()) { shownRelief = relief::on(); resized(); }
            int x = 4;
            for (auto& st : strips)
            {
                auto col = juce::Rectangle<int> (x, 0, stripWidth - 4, getHeight());
                x += stripWidth;
                if (relief::on())
                {
                    // each track a plate standing on the floor: its name on a band of its colour, its meter a window, its peak in figures
                    const auto plate = col.toFloat().withTrimmedTop (1.0f).withTrimmedBottom (5.0f);
                    relief::raised (g, plate, 3.0f, colours::panel, 1.5f);
                    const auto band = juce::Rectangle<float> (plate.getX() + 3.0f, plate.getY() + 4.0f, plate.getWidth() - 6.0f, 17.0f);
                    relief::well (g, band, 3.0f, st->colour);
                    g.setColour (colours::onFill (st->colour));
                    g.setFont (font (10.0f));
                    g.drawFittedText (st->name, band.toNearestInt().reduced (2, 0), juce::Justification::centred, 1, 0.8f);
                    const auto figures = juce::Rectangle<float> (plate.getX() + 5.0f, plate.getBottom() - 21.0f, plate.getWidth() - 10.0f, 16.0f);
                    bridge::figures (g, figures);
                    g.setFont (mono (10.0f));
                    g.setColour (st->max >= 1.0f ? colours::record : colours::textDim);
                    g.drawText (st->max > 0.0f ? juce::String (juce::Decibels::gainToDecibels (st->max, -120.0f), 1) : juce::String ("-"), figures.withTrimmedBottom (1.0f), juce::Justification::centred);
                    continue;
                }
                g.setColour (colours::panelHi.withAlpha (0.4f));
                g.fillRoundedRectangle (col.toFloat(), 4.0f);
                g.setColour (st->colour);
                g.fillRect (col.removeFromTop (3));
                g.setColour (colours::text);
                g.setFont (font (10.5f));
                g.drawFittedText (st->name, col.removeFromTop (14).reduced (2, 0), juce::Justification::centred, 1);
                g.setFont (mono (10.0f));
                g.setColour (st->max >= 1.0f ? colours::record : colours::textDim);
                g.drawText (juce::String (juce::Decibels::gainToDecibels (st->max, -120.0f), 1), col.removeFromBottom (18), juce::Justification::centred);
            }
        }

        void mouseDown (const juce::MouseEvent&) override { for (auto& st : strips) st->max = 0; repaint(); }

    private:
        static constexpr int stripWidth = 58;
        struct Strip { juce::String name; te::LevelMeasurer* measurer = nullptr; juce::Colour colour; BarMeter bar; float max = 0; };
        MeterHub& hub;
        std::vector<std::unique_ptr<Strip>> strips;
        bool shownRelief = relief::on();
    };

    /** The meter bridge: the master's needles, bars, goniometer and spectrum, and every track and bus. */
    class MeterBridge : public juce::Component, private juce::Timer
    {
    public:
        MeterBridge (MeterHub& h, std::function<te::LevelMeasurer*()> masterMeasurer,
                     std::function<std::vector<TrackMeters::Source>()> trackSources = {})
            : hub (h), getMaster (std::move (masterMeasurer)), getTracks (std::move (trackSources)), tracks (h)
        {
            tracksView.setViewedComponent (&tracks, false);
            tracksView.setScrollBarsShown (false, true);
            addAndMakeVisible (tracksView);
            for (auto* c : std::initializer_list<juce::Component*> { &vuL, &vuR, &bars, &gonio, &spectrum, &scaleBox, &refBox, &readout })
                addAndMakeVisible (c);
            scaleBox.addItemList (tm::scaleNames(), 1);
            scaleBox.setSelectedId ((int) hub.scale + 1, juce::dontSendNotification);
            scaleBox.onChange = [this] { hub.setScale ((tm::Scale) (scaleBox.getSelectedId() - 1)); };
            refBox.addItemList ({ "0 VU = -18 dBFS (EBU R68)", "0 VU = -20 dBFS (SMPTE RP155)", "0 VU = -14 dBFS", "0 VU = -12 dBFS", "0 VU = -9 dBFS" }, 1);
            const float refs[] = { -18, -20, -14, -12, -9 };
            for (int i = 0; i < 5; ++i) if (std::abs (refs[i] - hub.referenceDbfs) < 0.1f) refBox.setSelectedId (i + 1, juce::dontSendNotification);
            refBox.onChange = [this, refs] { hub.setReference (refs[refBox.getSelectedId() - 1]); };
            readout.setFont (mono (12.0f));
            readout.setColour (juce::Label::textColourId, colours::text);
            readout.setJustificationType (juce::Justification::centredLeft);
            readout.setBorderSize ({ 0, 8, 0, 8 });
            readout.setInterceptsMouseClicks (false, false);           // a click on the figures resets them, as anywhere on the plate
            setSize (1000, getTracks ? 660 : 420);
            // Build 63: the needles, goniometer and spectrum move on the display's own refresh
            vblank = std::make_unique<juce::VBlankAttachment> (this, [this] { hub.publishFrame(); timerCallback(); });
        }
        std::unique_ptr<juce::VBlankAttachment> vblank;

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            floorTop = getHeight();
            if (getTracks)
            {
                auto t = r.removeFromBottom (230);
                tracksView.setBounds (t);
                tracks.setSize (juce::jmax (t.getWidth(), tracks.idealWidth()), t.getHeight() - 10);
                r.removeFromBottom (10);
                floorTop = t.getY() - 6;
            }
            auto top = r.removeFromTop (26);
            scaleBox.setBounds (top.removeFromLeft (220));
            top.removeFromLeft (8);
            refBox.setBounds (top.removeFromLeft (240));
            top.removeFromLeft (12);
            readout.setBounds (top);
            r.removeFromTop (10);
            auto left = r.removeFromLeft (360);
            auto vus = left.removeFromTop (150);
            vuL.setBounds (vus.removeFromLeft (175));
            vus.removeFromLeft (10);
            vuR.setBounds (vus);
            left.removeFromTop (10);
            gonio.setBounds (left);
            r.removeFromLeft (10);
            bars.setBounds (r.removeFromLeft (40));
            scaleArea = r.removeFromLeft (34);                   // the bars' scale, printed on the plate beside them
            r.removeFromLeft (6);
            spectrum.setBounds (r);
        }

        void paint (juce::Graphics& g) override
        {
            if (! relief::on()) g.fillAll (colours::panel);
            else
            {
                // the instruments are windows in one plate; under it the tracks stand on the floor, in the plate's shade
                const auto plate = getLocalBounds().withBottom (floorTop), floor = getLocalBounds().withTop (floorTop);
                material::fill (g, *this, plate, colours::panel, colours::schemeName);
                g.setColour (relief::lit (0.8f));
                g.fillRect (0.0f, 0.0f, (float) getWidth(), 1.0f);
                if (! floor.isEmpty())
                {
                    material::fill (g, *this, floor, colours::bg, colours::schemeName);
                    g.setColour (relief::shade (0.95f));
                    g.fillRect (0.0f, (float) floorTop, (float) getWidth(), 1.0f);
                    relief::cast (g, floor.toFloat().withTrimmedTop (1.0f), relief::From::above, 9.0f, 0.9f);
                }
                bridge::figures (g, readout.getBounds().toFloat().withTrimmedTop (2.0f).withTrimmedBottom (2.0f));
            }
            // the scale of the bars, in the chosen scale's own figures
            g.setFont (mono (9.0f));
            float lastY = -100.0f;
            for (auto& [db, label] : scaleMarks (hub.scale, hub.referenceDbfs))
            {
                const float y = (float) bars.getY() + bars.yForDb (db);
                if (y < (float) bars.getY() + 4.0f || y > (float) bars.getBottom() - 2.0f) continue;
                const bool zero = std::abs (db - tm::scaleZeroDbfs (hub.scale, hub.referenceDbfs)) < 0.01f;
                g.setColour (zero ? colours::text : colours::textFaint);
                g.fillRect ((float) scaleArea.getX() + 2.0f, y - 0.5f, zero ? 6.0f : 4.0f, zero ? 1.5f : 1.0f);
                if (std::abs (y - lastY) < 11.0f) continue;
                lastY = y;
                g.drawText (label, juce::Rectangle<float> ((float) scaleArea.getX() + 10.0f, y - 6.0f, (float) scaleArea.getWidth() - 10.0f, 12.0f), juce::Justification::centredLeft, false);
            }
        }

    private:
        MeterHub& hub;
        std::function<te::LevelMeasurer*()> getMaster;
        std::function<std::vector<TrackMeters::Source>()> getTracks;
        TrackMeters tracks;
        juce::Viewport tracksView;
        NeedleVU vuL { "LEFT" }, vuR { "RIGHT" };
        BarMeter bars;
        Goniometer gonio;
        SpectrumView spectrum;
        juce::ComboBox scaleBox, refBox;
        juce::Label readout;
        juce::Rectangle<int> scaleArea;
        int floorTop = 0;
        float maxSample = 0, maxTrue = 0;
        tm::Scale shownScale = tm::Scale::digitalPeak;
        float shownReference = 0.0f;

        void timerCallback() override
        {
            if (shownScale != hub.scale || std::abs (shownReference - hub.referenceDbfs) > 0.01f) { shownScale = hub.scale; shownReference = hub.referenceDbfs; repaint(); }
            auto core = hub.coreFor (getMaster ? getMaster() : nullptr, true);
            bars.setSource (core, &hub);
            gonio.setSource (core);
            spectrum.setSource (core);
            if (core != nullptr)
            {
                // VU needles always show VU against the reference, whatever the bar scale
                vuL.vuValue = juce::Decibels::gainToDecibels (core->vu[0].load(), -60.0f) - hub.referenceDbfs;
                vuR.vuValue = juce::Decibels::gainToDecibels (core->vu[1].load(), -60.0f) - hub.referenceDbfs;
                maxSample = juce::jmax (maxSample, core->publishedPeak[0], core->publishedPeak[1]);
                maxTrue = juce::jmax (maxTrue, core->publishedTrue[0], core->publishedTrue[1]);
            }
            bars.update();
            spectrum.update();
            if (getTracks)
            {
                const int before = tracks.idealWidth();
                tracks.setSources (getTracks());
                if (tracks.idealWidth() != before) tracks.setSize (juce::jmax (tracksView.getWidth(), tracks.idealWidth()), tracksView.getHeight() - 10);
            }
            vuL.repaint(); vuR.repaint(); gonio.repaint();
            readout.setText ("max peak " + juce::String (juce::Decibels::gainToDecibels (maxSample, -120.0f), 1) + " dBFS   true peak "
                             + juce::String (juce::Decibels::gainToDecibels (maxTrue, -120.0f), 1) + " dBTP   (click to reset)", juce::dontSendNotification);
        }

        void mouseDown (const juce::MouseEvent&) override { maxSample = maxTrue = 0; }
    };
}
