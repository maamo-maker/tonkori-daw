#pragma once

#include <JuceHeader.h>
#include "TonkoriSplash.h"
#include "Theme.h"
#include "../safety/Safety.h"

/*  The image shown while Tonkori loads (the owner's brief, 13 Dec 2026): a pastiche of the elements that make up
    Tonkori (the tonkori itself, the piano roll and its keys, an audio clip, harmonic layers, mixer strips, a
    microphone, the immersive dome, the Kelvin scale) with the tree mark, the credits to Mamoru Kobayakawa and a
    small copyright line. The art is resources/splash.svg (made by tools/splash/gen_splash.py); every word is drawn
    here with Tonkori's own faces, and the loading step shows on the azure display.

    It sits on the desktop while the main window is built, stays 5 s more once Tonkori is ready (the owner's call,
    13 Dec, so the image is seen), then fades. A click skips it.
    The robot tests and the plug-in helpers never show it. */

namespace tonkori::ui::splash
{
    inline constexpr float designW = 1200.0f, designH = 750.0f;
    inline constexpr int minimumMs = 1200, holdAfterReadyMs = 5000, fadeMs = 450;   // the owner: 5 s more, so the image is seen

    /** "Version 0.5.0 · Build 57 (run 173)" */
    inline juce::String versionLine (const juce::String& version, const juce::String& build)
    {
        return "Version " + version + juce::String::fromUTF8 (" \xc2\xb7 Build ") + build;
    }

    /** "© 2026 Mamoru Kobayakawa" */
    inline juce::String copyrightLine (int year)
    {
        return juce::String::fromUTF8 ("\xc2\xa9 ") + juce::String (year) + " Mamoru Kobayakawa";
    }

    inline juce::String credit() { return "Created by Mamoru Kobayakawa"; }

    /** Robots and helpers run without it. */
    inline bool shouldShow (bool robotRunning) { return ! robotRunning && juce::SystemStats::getEnvironmentVariable ("TONKORI_NO_SPLASH", {}).isEmpty(); }

    class Window : public juce::Component, private juce::Timer
    {
    public:
        /** onDesktop false: a plain component (the self-test paints it into an image). */
        explicit Window (bool onDesktop, juce::String versionText = {}, int year = juce::Time::getCompilationDate().getYear())
            : version (std::move (versionText)), copyrightYear (year)
        {
            art = juce::Drawable::createFromImageData (TonkoriSplash::splash_svg, (size_t) TonkoriSplash::splash_svgSize);
            setOpaque (true);
            setInterceptsMouseClicks (true, false);
            shown = juce::Time::getMillisecondCounter();
            if (onDesktop)
            {
                const auto screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
                const auto area = screen != nullptr ? screen->userArea : juce::Rectangle<int> (0, 0, 1440, 900);
                const float scale = juce::jmin (1.0f, (float) area.getWidth() * 0.62f / designW, (float) area.getHeight() * 0.8f / designH);
                setSize (juce::roundToInt (designW * scale), juce::roundToInt (designH * scale));
                setCentrePosition (area.getCentre());
                addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowHasDropShadow);
                setAlwaysOnTop (true);
                setVisible (true);
                toFront (false);
                flush();
            }
            else
                setSize ((int) designW, (int) designH);
        }

        bool hasArt() const noexcept                 { return art != nullptr; }
        juce::Rectangle<float> artBounds() const     { return art != nullptr ? art->getDrawableBounds() : juce::Rectangle<float>(); }
        const juce::String& stepText() const noexcept { return step; }
        float progress() const noexcept               { return fraction; }
        bool isFinishing() const noexcept             { return finishing; }
        bool isGone() const noexcept                  { return gone; }

        /** What is loading now, and how far along (0 to 1). Paints at once: the message thread is busy. */
        void setStep (const juce::String& what, float howFar)
        {
            step = what;
            fraction = juce::jlimit (0.0f, 1.0f, howFar);
            repaint();
            flush();
        }

        /** Tonkori is ready: the image stays 5 s more (and at least its minimum time), fades, then calls onGone. */
        void finish()
        {
            setStep ("Ready", 1.0f);
            finishing = true;
            readyAt = juce::Time::getMillisecondCounter();
            startTimerHz (60);
        }

        std::function<void()> onGone;

        void mouseDown (const juce::MouseEvent&) override
        {
            finishing = true;
            skipped = true;
            startTimerHz (60);
        }

        void paint (juce::Graphics& g) override
        {
            g.addTransform (juce::AffineTransform::scale ((float) getWidth() / designW, (float) getHeight() / designH));
            if (art != nullptr) art->drawWithin (g, { 0.0f, 0.0f, designW, designH }, juce::RectanglePlacement::stretchToFit, 1.0f);
            else g.fillAll (juce::Colour (0xff121311));
            paintWords (g);
            paintDisplay (g, { 48.0f, 618.0f, 340.0f, 44.0f });
        }

    private:
        std::unique_ptr<juce::Drawable> art;
        juce::String version, step { "Starting" };
        int copyrightYear;
        float fraction = 0.0f, alpha = 1.0f;
        bool finishing = false, skipped = false, gone = false;
        juce::uint32 shown = 0, readyAt = 0, fadeStart = 0;

        void flush()
        {
            if (auto* peer = getPeer()) peer->performAnyPendingRepaintsNow();
        }

        void timerCallback() override
        {
            if (! finishing) return;
            const auto now0 = juce::Time::getMillisecondCounter();
            const auto age = (int) (now0 - shown), sinceReady = (int) (now0 - readyAt);
            if (! skipped && (age < minimumMs || sinceReady < holdAfterReadyMs)) return;
            // the fade runs on the clock, not on the timer's ticks (a busy or throttled timer still fades on time)
            const auto now = juce::Time::getMillisecondCounter();
            if (fadeStart == 0) fadeStart = now;
            alpha = 1.0f - (float) (now - fadeStart) / (float) fadeMs;
            if (alpha <= 0.0f)
            {
                stopTimer();
                gone = true;
                setVisible (false);
                if (onGone) onGone();
                return;
            }
            setAlpha (alpha);
        }

        static juce::Font face (juce::Typeface::Ptr t, float px, juce::Font fallback)
        {
            return t != nullptr ? juce::Font (juce::FontOptions (t).withPointHeight (px)) : fallback.withPointHeight (px);
        }

        void paintWords (juce::Graphics& g)
        {
            auto& t = Typefaces::get();
            const juce::Colour ink (0xffe8e4da), dim (0xffaaa69b), faint (0xff89857b), cream (0xfff3ebda),
                               ochre (0xffd19e4b), vermilion (0xffe5543a), line (0xff2a2a27);
            const juce::Font sans (juce::FontOptions (13.0f));
            const auto label = [&] (float px) { return face (t.condensed != nullptr ? t.condensed : t.medium, px, sans); };
            const auto mono = [&] (float px, bool medium = false) { return face (medium && t.monoMedium != nullptr ? t.monoMedium : t.mono, px, sans); };

            // the clip's name, on its strip
            g.setColour (juce::Colour (0xff151614));
            g.setFont (face (t.semibold, 10.0f, sans));
            g.drawText ("Tonkori, take 3", juce::Rectangle<float> (56.0f, 240.0f, 300.0f, 16.0f), juce::Justification::centredLeft, false);

            // transport and loudness
            g.setColour (line);
            g.fillRect (48.0f, 372.0f, 332.0f, 1.0f);
            g.setColour (faint);
            g.setFont (label (10.5f));
            g.drawText (juce::String::fromUTF8 ("TIMECODE \xc2\xb7 BAR 17 \xc2\xb7 1 \xc2\xb7 1"), juce::Rectangle<float> (48.0f, 384.0f, 332.0f, 14.0f), juce::Justification::centredLeft, false);
            g.setColour (ink);
            g.setFont (mono (40.0f));
            g.drawText ("01:00:24:12", juce::Rectangle<float> (46.0f, 398.0f, 336.0f, 46.0f), juce::Justification::centredLeft, false);
            const auto bar = [&] (float y, const juce::String& name, float filled, float warmFrom, float hotFrom, const juce::String& value, float marker)
            {
                g.setColour (faint);
                g.setFont (label (10.5f));
                g.drawText (name, juce::Rectangle<float> (48.0f, y - 6.0f, 66.0f, 14.0f), juce::Justification::centredLeft, false);
                const juce::Rectangle<float> track (120.0f, y - 2.5f, 180.0f, 5.0f);
                g.setColour (line);
                g.fillRoundedRectangle (track, 2.5f);
                const float w = track.getWidth() * filled;
                g.setColour (ink);
                g.fillRoundedRectangle (track.withWidth (juce::jmin (w, track.getWidth() * warmFrom)), 2.5f);
                if (filled > warmFrom)
                {
                    g.setColour (ochre);
                    g.fillRect (track.getX() + track.getWidth() * warmFrom, track.getY(), track.getWidth() * (juce::jmin (filled, hotFrom) - warmFrom), track.getHeight());
                }
                if (filled > hotFrom)
                {
                    g.setColour (vermilion);
                    g.fillRect (track.getX() + track.getWidth() * hotFrom, track.getY(), track.getWidth() * (filled - hotFrom), track.getHeight());
                }
                if (marker > 0.0f)
                {
                    g.setColour (ink);
                    g.fillRect (track.getX() + track.getWidth() * marker, y - 5.5f, 1.0f, 11.0f);
                }
                g.setColour (ink);
                g.setFont (mono (11.0f));
                g.drawText (value, juce::Rectangle<float> (300.0f, y - 7.0f, 80.0f, 14.0f), juce::Justification::centredRight, false);
            };
            bar (458.0f, "LOUDNESS", 0.72f, 0.70f, 2.0f, juce::String::fromUTF8 ("\xe2\x88\x92" "14.0 LUFS"), 0.78f);
            bar (477.0f, "TRUE PEAK", 0.86f, 0.76f, 0.92f, juce::String::fromUTF8 ("\xe2\x88\x92" "1.2 dBTP"), 0.0f);

            // the Kelvin scale's words
            const auto kx = [] (double k) { return (float) (800.0 + 6.0 + (352.0 - 12.0) * std::log10 (1.0 + k) / 6.0); };
            g.setColour (faint);
            g.setFont (face (t.semibold, 10.0f, sans));
            g.drawText ("KELVIN", juce::Rectangle<float> (806.0f, 642.0f, 80.0f, 12.0f), juce::Justification::centredLeft, false);
            g.setColour (dim);
            g.setFont (mono (10.0f));
            g.drawText ("0 K", juce::Rectangle<float> (kx (0.0), 686.0f, 60.0f, 12.0f), juce::Justification::centredLeft, false);
            g.drawText ("293 K", juce::Rectangle<float> (kx (293.15) - 30.0f, 686.0f, 60.0f, 12.0f), juce::Justification::centred, false);
            g.drawText ("5778 K", juce::Rectangle<float> (kx (5778.0) - 30.0f, 686.0f, 60.0f, 12.0f), juce::Justification::centred, false);
            g.drawText (juce::String::fromUTF8 ("10\xe2\x81\xb6 K"), juce::Rectangle<float> (kx (1.0e6) - 60.0f, 686.0f, 60.0f, 12.0f), juce::Justification::centredRight, false);

            // the name, and the credits
            g.setColour (cream);
            const auto title = face (t.semibold, 64.0f, sans);
            g.setFont (title);
            g.drawText ("Tonkori", juce::Rectangle<float> (46.0f, 540.0f, 300.0f, 66.0f), juce::Justification::centredLeft, false);
            const float titleW = juce::GlyphArrangement::getStringWidth (title, "Tonkori");
            g.setColour (dim);
            g.setFont (face (t.semibold, 15.0f, sans).withExtraKerningFactor (0.24f));
            g.drawText ("DAW", juce::Rectangle<float> (46.0f + titleW + 12.0f, 548.0f, 80.0f, 40.0f), juce::Justification::centredLeft, false);

            g.setColour (dim);
            g.setFont (face (t.regular, 12.0f, sans));
            g.drawText (credit(), juce::Rectangle<float> (48.0f, 674.0f, 340.0f, 16.0f), juce::Justification::centredLeft, false);
            g.setColour (faint);
            g.setFont (mono (10.5f));
            g.drawText (copyrightLine (copyrightYear), juce::Rectangle<float> (48.0f, 692.0f, 340.0f, 14.0f), juce::Justification::centredLeft, false);
            if (version.isNotEmpty())
                g.drawText (version, juce::Rectangle<float> (48.0f, 707.0f, 340.0f, 14.0f), juce::Justification::centredLeft, true);
        }

        /** The azure display (the owner's signature screen): dark ink on a lit panel, in a dark bezel. */
        void paintDisplay (juce::Graphics& g, juce::Rectangle<float> r)
        {
            const juce::Colour inkDark (0xff061626), top (0xff5aa2ff), mid (0xff3d8bff), bottom (0xff3784f0);
            g.setColour (juce::Colour (0xff0a0b09));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (juce::Colour (0x14fff0d4));
            g.drawLine (r.getX() + 6.0f, r.getBottom() + 0.5f, r.getRight() - 6.0f, r.getBottom() + 0.5f, 1.0f);
            const auto panel = r.reduced (3.0f);
            juce::ColourGradient lit (top, 0.0f, panel.getY(), bottom, 0.0f, panel.getBottom(), false);
            lit.addColour (0.45, mid);
            g.setGradientFill (lit);
            g.fillRoundedRectangle (panel, 3.0f);
            g.setColour (inkDark.withAlpha (0.05f));
            for (float y = panel.getY() + 2.0f; y < panel.getBottom(); y += 3.0f)
                g.fillRect (panel.getX(), y, panel.getWidth(), 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.4f));
            g.fillRect (panel.getX() + 3.0f, panel.getY(), panel.getWidth() - 6.0f, 1.0f);

            auto& t = Typefaces::get();
            const juce::Font sans (juce::FontOptions (13.0f));
            g.setColour (inkDark);
            g.setFont (face (t.mono, 10.5f, sans).withExtraKerningFactor (0.04f));
            const auto words = panel.reduced (9.0f, 6.0f);
            const auto status = fraction >= 1.0f ? juce::String ("READY") : juce::String::fromUTF8 ("LOADING \xc2\xb7 ") + step.toUpperCase();
            g.drawText (status, words.withHeight (14.0f), juce::Justification::centredLeft, true);
            g.setFont (face (t.monoMedium != nullptr ? t.monoMedium : t.mono, 10.5f, sans));
            g.drawText (juce::String (juce::roundToInt (fraction * 100.0f)) + " %", words.withHeight (14.0f), juce::Justification::centredRight, false);

            // the segment bar: 5 px segments, 2 px apart
            const juce::Rectangle<float> segs (words.getX(), words.getY() + 19.0f, words.getWidth(), 5.0f);
            const int count = (int) (segs.getWidth() / 7.0f);
            const int lit2 = juce::roundToInt ((float) count * fraction);
            for (int i = 0; i < count; ++i)
            {
                g.setColour (i < lit2 ? inkDark : inkDark.withAlpha (0.2f));
                g.fillRect (segs.getX() + (float) i * 7.0f, segs.getY(), 5.0f, segs.getHeight());
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Window)
    };

    /** The splash that is up, if any (Main.cpp owns it). */
    inline Window*& current() { static Window* w = nullptr; return w; }

    /** Called from the main window's construction as each part loads. */
    inline void step (const juce::String& what, float howFar)
    {
        if (auto* w = current()) w->setStep (what, howFar);
    }
}
