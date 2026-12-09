#pragma once

#include <JuceHeader.h>
#include "Theme.h"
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
            for (auto& a : attached) if (a.measurer != nullptr) a.measurer->setAudioTap (nullptr);
            juce::Thread::sleep (50);   // let a running audio callback leave the cores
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
            void tapAudio (const juce::AudioBuffer<float>& b, int start, int n) noexcept override { core.process (b, start, n); }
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
    /** Stereo bar meter in the chosen scale, with peak hold and an over light; used in mixer strips. */
    class BarMeter : public juce::Component
    {
    public:
        void setSource (std::shared_ptr<tm::MeterCore> c, MeterHub* h) { core = std::move (c); hub = h; }

        void update()
        {
            const double now = juce::Time::getMillisecondCounterHiRes() / 1000.0;
            const double dt = lastUpdate > 0 ? now - lastUpdate : 1.0 / 30.0;
            lastUpdate = now;
            if (core == nullptr || hub == nullptr) { repaint(); return; }
            const auto s = hub->scale;
            for (int c = 0; c < 2; ++c)
            {
                const float sp = core->publishedPeak[c];
                const float tp = core->wantTruePeak ? core->publishedTrue[c] : sp;
                peak[c].update (s == tm::Scale::truePeak ? tp : sp, now, dt);
                value[c] = (s == tm::Scale::digitalPeak || s == tm::Scale::truePeak) ? peak[c].db : tm::readingDb (*core, s, c);
            }
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            if (relief::on()) { paintWindow (g); return; }
            g.setColour (colours::bg);
            g.fillRoundedRectangle (r, 2.0f);
            auto led = r.removeFromTop (5.0f);
            const bool over = peak[0].over || peak[1].over;
            g.setColour (over ? colours::record : colours::line);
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

        /** With relief: a window in the plate. Behind it two columns of lamps, 2 px each: lit in
            the scheme's light up to the reference zone, ochre to the scale's 0, vermilion above;
            dark where the signal is not. The over lamp sits above; the hold is one bright lamp. */
        void paintWindow (juce::Graphics& g)
        {
            auto r = getLocalBounds().toFloat().withTrimmedBottom (1.0f);
            relief::well (g, r, 2.5f, colours::lightTheme ? colours::bg.interpolatedWith (juce::Colours::black, 0.72f) : juce::Colour (0xff070706));
            r = r.reduced (2.0f, 2.0f);
            const bool over = peak[0].over || peak[1].over;
            relief::lamp (g, r.removeFromTop (4.0f).reduced (0.5f, 0.0f), colours::record, over);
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
    };

    //==============================================================================
    /** An analogue VU face: -20 ... +3 VU, red above 0, needle with the IEC ballistics. */
    class NeedleVU : public juce::Component
    {
    public:
        NeedleVU (const juce::String& n) : name (n) {}
        float vuValue = -30.0f;   // in VU (dB relative to the reference)

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (4.0f);
            g.setColour (juce::Colour (0xfff2e6c9));
            g.fillRoundedRectangle (r, 6.0f);
            const auto centre = juce::Point<float> (r.getCentreX(), r.getBottom() + r.getHeight() * 0.30f);
            const float radius = juce::jmin (r.getHeight() * 0.95f, r.getWidth() * 0.80f);
            auto angleFor = [] (float vu)
            {
                // VU scale is a volume-unit scale: position follows the needle current (linear voltage)
                const float lin = juce::Decibels::decibelsToGain (juce::jlimit (-22.0f, 3.5f, vu));
                const float pos = (lin - juce::Decibels::decibelsToGain (-20.0f)) / (juce::Decibels::decibelsToGain (3.0f) - juce::Decibels::decibelsToGain (-20.0f));
                return juce::jmap (pos, -0.65f, 0.65f);
            };
            auto pointAt = [&] (float a, float rad) { return centre + juce::Point<float> (std::sin (a) * rad, -std::cos (a) * rad); };

            // arc and marks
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

            // needle
            const float a = angleFor (vuValue);
            g.setColour (juce::Colours::black);
            g.drawLine (juce::Line<float> (pointAt (a, radius * 0.35f), pointAt (a, radius * 0.9f)), 1.6f);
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
                g.setColour (colours::play.withAlpha (0.55f));
                for (int i = 0; i < n; ++i)
                {
                    const int idx = (w - n + i + tm::MeterCore::scopeSize) & (tm::MeterCore::scopeSize - 1);
                    const float l = core->scopeL[(size_t) idx], rr = core->scopeR[(size_t) idx];
                    const float side = (l - rr) * 0.7071f, mid = (l + rr) * 0.7071f;
                    g.fillRect (c.x + side * half, c.y - mid * half, 1.2f, 1.2f);
                }
            }

            // correlation: -1 ... +1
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
                data[(size_t) i] = 0.5f * (core->scopeL[(size_t) idx] + core->scopeR[(size_t) idx]) * win;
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
                g.setColour (colours::accent.withAlpha (0.75f));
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
                st->bar.setBounds (x + (stripWidth - 26) / 2, 18, 26, getHeight() - 40);
                x += stripWidth;
            }
        }

        void paint (juce::Graphics& g) override
        {
            int x = 4;
            for (auto& st : strips)
            {
                auto col = juce::Rectangle<int> (x, 0, stripWidth - 4, getHeight());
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
                x += stripWidth;
            }
        }

        void mouseDown (const juce::MouseEvent&) override { for (auto& st : strips) st->max = 0; repaint(); }

    private:
        static constexpr int stripWidth = 58;
        struct Strip { juce::String name; te::LevelMeasurer* measurer = nullptr; juce::Colour colour; BarMeter bar; float max = 0; };
        MeterHub& hub;
        std::vector<std::unique_ptr<Strip>> strips;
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
            setSize (1000, getTracks ? 660 : 420);
            startTimerHz (30);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            if (getTracks)
            {
                auto t = r.removeFromBottom (230);
                tracksView.setBounds (t);
                tracks.setSize (juce::jmax (t.getWidth(), tracks.idealWidth()), t.getHeight() - 10);
                r.removeFromBottom (10);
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
            r.removeFromLeft (10);
            spectrum.setBounds (r);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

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
        float maxSample = 0, maxTrue = 0;

        void timerCallback() override
        {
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
