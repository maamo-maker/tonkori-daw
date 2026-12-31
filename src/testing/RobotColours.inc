// Included by RobotSpectral.inc. The colours of what is sounding (30 Dec: "add in comparisonics in everything relevant"): in the
// arrangement a clip that is stretched or reversed has them too, each part in its sound's own, where it now lies.
{
    auto three = std::make_shared<std::array<te::EditItemID, 3>>();
    auto clipAt = [this, three] (int i) { return dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit(), (*three)[(size_t) i])); };
    // the region of pitch whose colour most of a clip's waveform has, about a place in it (0 to 1); -1 with none, -2 where it is out of view
    auto regionAt = [this, clipAt] (int i, double place) -> double
    {
        namespace sp = tonkori::ui::spectral;
        auto* c = clipAt (i); auto canvases = allById ("arrange.canvas"); if (c == nullptr || canvases.isEmpty() || mc.arrange == nullptr) return -1.0;
        auto* canvas = canvases.getFirst(); const auto r = canvas->getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (*c)); const int x = r.getX() + juce::roundToInt (place * r.getWidth());
        const auto area = juce::Rectangle<int> (x - 9, r.getY() + 16, 18, r.getHeight() - 18).getIntersection (canvas->getLocalBounds()); if (area.getWidth() < 10) return -2.0;
        const auto shot = canvas->createComponentSnapshot (area, true, 1.0f); std::vector<double> v;
        for (int y = 0; y < shot.getHeight(); ++y) for (int k = 0; k < shot.getWidth(); ++k)
        {
            const auto q = shot.getPixelAt (k, y); if (q.getSaturation() < 0.45f) continue; float least = 0.05f; double at = -1.0;
            for (int n = 0; n <= 62; ++n) { const float d = std::abs (sp::lerpPalette (sp::regionColours(), n / 10.0).getHue() - q.getHue()), turn = juce::jmin (d, 1.0f - d); if (turn < least) { least = turn; at = n / 10.0; } }
            if (at >= 0.0) v.push_back (at);
        }
        if (v.size() < 12) return -1.0; std::sort (v.begin(), v.end()); return v[v.size() / 2];
    };

    S ("Colours of the sound: a low note then a high one, as it is, reversed, and stretched to twice its length", [this, three]
        {
            transaction ("colours"); edit()->ensureNumberOfAudioTracks (1); mc.setWaveMode (tonkori::ui::spectral::Mode::comparisonics);
            const auto f = opt.dir.getChildFile ("colours.wav"); f.deleteFile(); juce::AudioBuffer<float> b (1, 48000 * 6);
            for (int k = 0; k < b.getNumSamples(); ++k) b.setSample (0, k, (float) (0.5 * std::sin (juce::MathConstants<double>::twoPi * (k < 48000 * 3 ? 245.0 : 3870.0) * k / 48000.0)));
            { juce::WavAudioFormat wav; std::unique_ptr<juce::OutputStream> os = f.createOutputStream(); if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000.0).withNumChannels (1).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            for (int i = 0; i < 3; ++i)
            {
                const double at = 1000.0 + 8.0 * i; auto c = tracks().getLast()->insertWaveClip ("Colours " + juce::String (i + 1), f, { { te::TimePosition::fromSeconds (at), te::TimePosition::fromSeconds (at + 6.0) }, {} }, false); if (c == nullptr) continue;
                (*three)[(size_t) i] = c->itemID; if (i == 1) c->setIsReversed (true);
                if (i == 2) { c->setTimeStretchMode (tonkori::stretch::algorithms().front().mode); c->setSpeedRatio (0.5); c->setLength (te::TimeDuration::fromSeconds (12.0), true); }
            }
            // (all three in view, however small the screen: on the build Mac's the third clip ran out of the window)
            auto canvases = allById ("arrange.canvas"); const double width = canvases.isEmpty() ? 600.0 : (double) canvases.getFirst()->getWidth();
            mc.view->follow = false; mc.view->viewStart = 999.0; mc.view->pixelsPerSecond = juce::jmin (24.0, width / 31.0); mc.view->changed(); mc.arrange->repaint();
            mc.arrange->showTrack (*tracks().getLast());                        // (and their track, however many are over it: there it was under the edge)
            log ("    the arrangement is " + juce::String (juce::roundToInt (width)) + " points wide");
        },
        [clipAt] { return clipAt (0) != nullptr && clipAt (1) != nullptr && clipAt (2) != nullptr ? juce::String() : juce::String ("no clips"); }, 9000);
    // (their track may be the ninth or the eighteenth, in the File menu's own session: brought into view)
    S ("Colours of the sound: each clip has them where the sound now lies", [this] { mc.arrange->showTrack (*tracks().getLast()); mc.view->changed(); mc.arrange->repaint(); },
        [this, clipAt, regionAt]
        {
            juce::String wrong; const double low = 2.0, high = 5.0;
            if (auto canvases = allById ("arrange.canvas"); ! canvases.isEmpty()) { const auto shot = canvases.getFirst()->createComponentSnapshot (canvases.getFirst()->getLocalBounds(), true, 1.0f); juce::FileOutputStream o (opt.dir.getChildFile ("colours.png")); if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (shot, o); } }
            const char* names[] { "as it is", "reversed", "stretched" };
            for (int i = 0; i < 3; ++i)
            {
                const double a = regionAt (i, 0.25), b = regionAt (i, 0.75), wantA = i == 1 ? high : low, wantB = i == 1 ? low : high;
                if (std::abs (a - wantA) > 0.6 || std::abs (b - wantB) > 0.6) wrong << names[i] << ": regions " << juce::String (a, 1) << " and " << juce::String (b, 1) << ", not " << juce::String (wantA, 0) << " and " << juce::String (wantB, 0) << (clipAt (i) != nullptr && clipAt (i)->usesTimeStretchedProxy() ? " (from the file made for it)" : "") << (clipAt (i) != nullptr ? " drawn from " + clipAt (i)->getPlaybackFile().getFile().getFileName() + (clipAt (i)->getPlaybackFile().getFile().existsAsFile() ? "" : ", which is not there") : juce::String()) << "; ";
            }
            if (wrong.isNotEmpty())
            {
                auto canvases = allById ("arrange.canvas");
                auto* c = clipAt (0);
                if (c != nullptr && ! canvases.isEmpty())
                    wrong << "(the first clip at " << canvases.getFirst()->getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (*c)).toString() << " of " << canvases.getFirst()->getLocalBounds().toString()
                          << ", scrolled down " << mc.view->scrollY << ", " << tracks().size() << " tracks)";
            }
            return wrong;
        }, 2500);
    S ("Colours of the sound: View > Waveform Colours takes them out of the spectra, and puts them back", [this] { mc.setSpectraColours (false); },
        [this] { const bool off = ! tonkori::ui::spectral::inSpectra() && ! mc.props().getBoolValue ("tkSpectraColours", true); mc.setSpectraColours (true); invoke (Cmd::undo); return off && tonkori::ui::spectral::inSpectra() && mc.props().getBoolValue ("tkSpectraColours", false) ? juce::String() : juce::String ("the switch did not hold"); }, 400);
}
