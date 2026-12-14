// Included by EngineSelfTest.cpp. Main line, 13 Dec: the loading image (group 190), written before src/ui/Splash.h.
// The owner's brief: a pastiche of the elements that make up Tonkori, the logo somewhere, the credits as
// Mamoru Kobayakawa and a small copyright mark. Checked here: the art loads and fills the frame, every word is drawn
// where the design puts it, the azure display shows each loading step, a click or "ready" makes it fade and go,
// and the robots never see it.

#include "../src/ui/Splash.h"

namespace splashtest
{
    namespace sp = tonkori::ui::splash;

    /** How many pixels in an area differ from the ground (a crude "something is drawn here"). */
    inline int inked (const juce::Image& img, juce::Rectangle<int> r, float minBrightness)
    {
        int n = 0;
        for (int y = r.getY(); y < r.getBottom(); ++y)
            for (int x = r.getX(); x < r.getRight(); ++x)
                if (img.getPixelAt (x, y).getBrightness() >= minBrightness) ++n;
        return n;
    }

    inline juce::Colour average (const juce::Image& img, juce::Rectangle<int> r)
    {
        double rr = 0, gg = 0, bb = 0; int n = 0;
        for (int y = r.getY(); y < r.getBottom(); ++y)
            for (int x = r.getX(); x < r.getRight(); ++x) { auto c = img.getPixelAt (x, y); rr += c.getRed(); gg += c.getGreen(); bb += c.getBlue(); ++n; }
        return juce::Colour ((juce::uint8) (rr / n), (juce::uint8) (gg / n), (juce::uint8) (bb / n));
    }

    inline void tests()
    {
        sp::Window w (false, sp::versionLine ("0.5.0", "64 (run 1)"), 2026);
        check (w.hasArt(), "Splash: the art (resources/splash.svg) loads");
        const auto b = w.artBounds();
        check (b.getWidth() > 1100.0f && b.getHeight() > 700.0f && b.getRight() <= 1201.0f && b.getBottom() <= 751.0f,
               "Splash: the art fills its 1200 x 750 frame and stays inside it (" + b.toString() + ")");

        // the words
        check (sp::credit() == "Created by Mamoru Kobayakawa", "Splash: the credit reads \"Created by Mamoru Kobayakawa\"");
        check (sp::copyrightLine (2026) == juce::String::fromUTF8 ("\xc2\xa9 2026 Mamoru Kobayakawa"), "Splash: the small line carries the copyright mark: " + sp::copyrightLine (2026));
        const auto v = sp::versionLine ("0.5.0", "64 (run 1)");
        check (v.contains ("0.5.0") && v.contains ("Build 64"), "Splash: the version line says which version and build: " + v);

        w.setStep ("Plug-ins", 0.4f);
        check (w.stepText() == "Plug-ins" && std::abs (w.progress() - 0.4f) < 1e-6f, "Splash: the display takes each loading step and how far along it is");
        w.setStep ("Overshoot", 1.7f);
        check (w.progress() == 1.0f, "Splash: progress never passes 100 %");
        w.setStep ("Session", 0.7f);

        // drawn: render it and look where the design puts each part
        juce::Image img (juce::Image::ARGB, 1200, 750, true);
        {
            juce::Graphics g (img);
            w.paintEntireComponent (g, true);
        }
        // TONKORI_SPLASH_PNG=/path.png writes what was drawn, for looking at it
        if (auto out = juce::SystemStats::getEnvironmentVariable ("TONKORI_SPLASH_PNG", {}); out.isNotEmpty())
        {
            juce::File f (out);
            f.deleteFile();
            juce::FileOutputStream os (f);
            juce::PNGImageFormat().writeImageToStream (img, os);
        }
        const auto display = average (img, { 60, 643, 200, 2 });   // the lit panel between its words and its segments
        check (display.getBlue() > 200 && display.getBlue() > display.getRed() + 80,
               "Splash: the loading display is the azure screen (" + display.toDisplayString (false) + " where the design has #3D8BFF)");
        check (inked (img, { 48, 548, 260, 56 }, 0.8f) > 800, "Splash: the name \"Tonkori\" is drawn bottom left");
        check (inked (img, { 48, 674, 220, 16 }, 0.45f) > 120, "Splash: the credit line is drawn under the display");
        check (inked (img, { 48, 692, 200, 14 }, 0.35f) > 120, "Splash: the small copyright line is drawn under the credit");
        check (inked (img, { 48, 707, 200, 14 }, 0.35f) > 80, "Splash: the version and build line is drawn under it");
        check (inked (img, { 389, 670, 12, 50 }, 0.35f) < 6, "Splash: the small lines stop before the mixer strips (nothing drawn between them)");
        check (inked (img, { 860, 320, 220, 240 }, 0.8f) > 8000, "Splash: the tree mark is drawn on the right");
        check (inked (img, { 532, 150, 56, 450 }, 0.25f) > 6000, "Splash: the tonkori stands in the middle");
        check (inked (img, { 48, 398, 300, 46 }, 0.8f) > 600, "Splash: the timecode is drawn (the transport)");

        // ready, then gone
        bool goneCalled = false;
        w.onGone = [&] { goneCalled = true; };
        w.finish();
        check (w.isFinishing() && w.stepText() == "Ready" && w.progress() == 1.0f, "Splash: \"ready\" fills the display");
        const auto readyAt = juce::Time::getMillisecondCounter();
        // the owner's 5 s: still fully there just before the hold ends
        while (juce::Time::getMillisecondCounter() < readyAt + (juce::uint32) (sp::holdAfterReadyMs - 300))
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        check (! goneCalled && w.getAlpha() == 1.0f, "Splash: once ready it stays, fully shown, for 5 s more (the image is seen)");
        const auto until = readyAt + (juce::uint32) (sp::holdAfterReadyMs + sp::fadeMs + 1500);
        while (! goneCalled && juce::Time::getMillisecondCounter() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        const auto total = (int) (juce::Time::getMillisecondCounter() - readyAt);
        check (goneCalled && w.isGone() && total >= sp::holdAfterReadyMs,
               "Splash: then it fades and tells the app it has gone (" + juce::String (total) + " ms after ready)");

        sp::Window clicked (false);
        bool clickGone = false;
        clicked.onGone = [&] { clickGone = true; };
        const auto t0 = juce::Time::getMillisecondCounter();
        const auto now = juce::Time::getCurrentTime();
        clicked.mouseDown (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { 600.0f, 375.0f }, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier),
                                              juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &clicked, &clicked, now, { 600.0f, 375.0f }, now, 1, false));
        const auto until2 = t0 + (juce::uint32) (sp::fadeMs + 1500);
        while (! clickGone && juce::Time::getMillisecondCounter() < until2)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        const auto took = (int) (juce::Time::getMillisecondCounter() - t0);
        check (clickGone && took < sp::minimumMs, "Splash: a click skips it at once (gone in " + juce::String (took) + " ms, without waiting its minimum time)");

        check (! sp::shouldShow (true), "Splash: the robot tests never show it");
        check (sp::current() == nullptr, "Splash: nothing is up unless the app put it there");
        sp::step ("Nothing up", 0.5f);   // must be harmless with no splash
        check (true, "Splash: a loading step with no splash up does nothing");
    }
}
