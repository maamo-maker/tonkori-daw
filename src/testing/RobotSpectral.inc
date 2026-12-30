// Included by Robot.inc (its own robot, and in the File menu's). The Spectral Editor opened as the owner opens it, from the clip's
// right-click menu (30 Dec: "spectral editor doesn t show anything when I open it in the right click"): there is a picture in it;
// and with its window already open, choosing it on another clip shows that clip, where it used to close the window.
{
    auto panelNow = [this]() -> tonkori::ui::SpectralEditorPanel*
    { return mc.spectralWindow != nullptr && mc.spectralWindow->isVisible() ? dynamic_cast<tonkori::ui::SpectralEditorPanel*> (mc.spectralWindow->getContentComponent()) : nullptr; };
    auto two = std::make_shared<std::array<te::EditItemID, 2>>();
    auto clipOf = [this, two] (int i) { return dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit(), (*two)[(size_t) i])); };
    auto askedAt = std::make_shared<int> (0);
    // what the right-click does: the clip is selected if it was not, and the menu's item opens the editor on it
    auto rightClick = [this, clipOf] (int i)
    {
        auto* c = clipOf (i); if (c == nullptr) return;
        if (! mc.selectionManager.isSelected (c)) mc.selectionManager.selectOnly (c);
        if (mc.view->openSpectral) mc.view->openSpectral (*c);
    };

    S ("Spectral Editor, from a clip's right-click: two clips on a track", [this, two]
        {
            transaction ("spectral"); edit()->ensureNumberOfAudioTracks (1);
            for (int i = 0; i < 2; ++i)
            {
                const auto f = opt.dir.getChildFile ("spectral-" + juce::String (i + 1) + ".wav"); f.deleteFile();
                juce::AudioBuffer<float> b (2, 48000 * 6); juce::Random r (i + 1); for (int c = 0; c < 2; ++c) for (int k = 0; k < b.getNumSamples(); ++k) b.setSample (c, k, 0.1f * (r.nextFloat() * 2.0f - 1.0f));
                { juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os = f.createOutputStream(); if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
                if (auto c = tracks().getLast()->insertWaveClip ("Spectral " + juce::String (i + 1), f, { { te::TimePosition::fromSeconds (900.0 + 8.0 * i), te::TimePosition::fromSeconds (906.0 + 8.0 * i) }, {} }, false)) (*two)[(size_t) i] = c->itemID;
            }
        },
        [clipOf] { return clipOf (0) != nullptr && clipOf (1) != nullptr ? juce::String() : juce::String ("no clips"); }, 700);
    S ("Spectral Editor, from a clip's right-click: the sound is there to see, and is not asked for again and again", [this, rightClick, panelNow, askedAt]
        { if (panelNow() != nullptr) mc.spectralWindow->setVisible (false); rightClick (0); juce::Timer::callAfterDelay (2000, [panelNow, askedAt] { if (auto* p = panelNow()) *askedAt = p->asked(); }); },
        [this, panelNow, clipOf, askedAt]
        {
            auto* p = panelNow(); if (p == nullptr) return juce::String ("no window");
            if (p->clip() != clipOf (0)) return juce::String ("it shows another clip");
            const auto part = p->drawnPart(); const int more = p->asked() - *askedAt;
           #if JUCE_MAC
            // what the screen itself shows, where the build Mac lets it be photographed (said, not required)
            {
                const auto shot = opt.dir.getChildFile ("spectral-screen.png"); shot.deleteFile();
                const auto r = p->localAreaToGlobal (p->canvas());
                juce::ChildProcess cp; if (cp.start (juce::StringArray { "/usr/sbin/screencapture", "-x", "-R" + juce::String (r.getX()) + "," + juce::String (r.getY()) + "," + juce::String (r.getWidth()) + "," + juce::String (r.getHeight()), shot.getFullPathName() })) cp.waitForProcessToFinish (5000);
                const auto im = juce::ImageFileFormat::loadFrom (shot); int some = 0, all = 0;
                for (int y = 4; y < im.getHeight() - 4; y += 5) for (int x = 4; x < im.getWidth() - 4; x += 5) { ++all; some += std::abs (im.getPixelAt (x, y).getBrightness() - tonkori::ui::colours::lane.getBrightness()) > 0.05f; }
                log ("    on the screen itself: " + (all > 0 ? juce::String (100 * some / all) + " % of the canvas drawn (" + juce::String (im.getWidth()) + " x " + juce::String (im.getHeight()) + ")" : juce::String ("not photographed")));
            }
           #endif
            return part > 0.5 && more <= 1 ? juce::String() : juce::String (juce::roundToInt (100.0 * part)) + " % of the canvas drawn; asked " + juce::String (p->asked()) + " times, " + juce::String (more) + " in the last second";
        }, 3000);
    S ("Spectral Editor, already open: chosen from another clip's right-click it shows that clip", [this, rightClick]
        { if (auto* top = dynamic_cast<juce::TopLevelWindow*> (mc.getTopLevelComponent())) top->toFront (true); juce::Timer::callAfterDelay (500, [rightClick] { rightClick (1); }); },
        [this, panelNow, clipOf]
        {
            auto* p = panelNow(); if (p == nullptr) return juce::String ("the window was closed instead");
            if (p->clip() != clipOf (1)) return juce::String ("it shows another clip");
            const auto part = p->drawnPart();
            if (part <= 0.5) return juce::String (juce::roundToInt (100.0 * part)) + " % of the canvas drawn";
            return juce::String();
        }, 3000);
    S ("Spectral Editor, both clips selected and the first right-clicked: that one is shown", [this, rightClick, clipOf]
        { if (auto *a = clipOf (0), *b = clipOf (1); a != nullptr && b != nullptr) { mc.selectionManager.selectOnly (b); mc.selectionManager.addToSelection (a); } rightClick (0); },
        [panelNow, clipOf] { auto* p = panelNow(); return p == nullptr ? juce::String ("no window") : p->clip() != clipOf (0) ? juce::String ("it shows the other") : p->drawnPart() > 0.5 ? juce::String() : juce::String ("no picture"); }, 2500);
    S ("Spectral Editor, already open and chosen from the Clip menu: it closes, as every window does", [this] { invoke (Cmd::spectralEditor); },
        [this, panelNow]
        {
            const bool closed = panelNow() == nullptr;
            if (! closed) mc.spectralWindow->setVisible (false);
            invoke (Cmd::undo);
            return closed ? juce::String() : juce::String ("it stayed");
        }, 800);
}

#include "RobotColours.inc"
