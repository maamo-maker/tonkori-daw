// Included by Robot.inc inside the File menu script. A movie with 5.1 sound: File > Import > Import Video puts its channels
// on tracks of their own; on one track, every channel is drawn, and Clip > Split Channels takes it apart.
{
    auto importMovie = [this] (const moviemaker::Stream& stream, double seconds, int sound, const juce::String& picture)
    {
        movie = out.getChildFile (stream.codec == "aac" ? "Robot Film.mp4" : "Robot Film.mov");
        movieSaid = movie.existsAsFile() ? juce::String() : moviemaker::write (movie, seconds, { stream });
        tracksBefore = tracks().size();
        clipsBefore = clips().size();
        if (movieSaid.isNotEmpty()) return;
        mc.importVideoFile (movie);
        auto* mcm = juce::ModalComponentManager::getInstance();
        auto* aw = mcm->getNumModalComponents() > 0 ? dynamic_cast<juce::AlertWindow*> (mcm->getModalComponent (0)) : nullptr;
        auto* ways = aw != nullptr ? aw->getComboBoxComponent ("audio") : nullptr;
        if (ways == nullptr) { movieSaid = "the import window did not open"; return; }
        movieChoices.clear();
        for (int i = 0; i < ways->getNumItems(); ++i) movieChoices.add (ways->getItemText (i));
        movieDefault = ways->getSelectedItemIndex();
        if (sound >= 0) ways->setSelectedItemIndex (sound, juce::dontSendNotification);
        juce::FileOutputStream o (opt.dir.getChildFile (picture));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (aw->createComponentSnapshot (aw->getLocalBounds(), true, 2.0f), o); }
        aw->exitModalState (1);
    };
    auto newNames = [this] (int from)
    {
        juce::StringArray n;
        for (int i = from; i < tracks().size(); ++i) n.add (tracks()[i]->getName());
        return n.joinIntoString ("|");
    };
    // how many of a clip's rows have something drawn in them, of `rows` over its height
    auto rowsDrawn = [this] (te::Clip& c, int rows)
    {
        auto* canvas = autoCanvas();
        if (canvas == nullptr) return -1;
        const auto r = canvas->getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (c)).getIntersection (canvas->getLocalBounds()).withTrimmedTop (17).reduced (6, 1);
        const auto img = canvas->createComponentSnapshot (r, true, 1.0f);
        int drawn = 0;
        for (int row = 0; row < rows; ++row)
        {
            const int y0 = img.getHeight() * row / rows, y1 = img.getHeight() * (row + 1) / rows, x = img.getWidth() / 2;
            const float lane = img.getPixelAt (x, y0 + 1).getPerceivedBrightness();
            bool any = false;
            for (int y = y0 + 1; y < y1; ++y) any = any || std::abs (img.getPixelAt (x, y).getPerceivedBrightness() - lane) > 0.04f;
            if (any) ++drawn;
        }
        return drawn;
    };

    auto mainShot = [this] (const juce::String& name)
    {
        juce::FileOutputStream o (opt.dir.getChildFile (name));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (mc.createComponentSnapshot (mc.getLocalBounds()), o); }
    };

    SP ("Import Video, a movie in 5.1: left and right in stereo, C, LFE, Ls and Rs on tracks of their own, and one Undo takes picture and tracks away", [importMovie] { importMovie ({ "5.1", "aac" }, 60.0, -1, "import-video.png"); },
        [this, newNames]
        {
            if (movieSaid.isNotEmpty()) return movieSaid;
            if (tracks().size() == tracksBefore) return juce::String ("its sound has not come yet");
            const auto names = newNames (tracksBefore);
            const auto wanted = juce::String ("Robot Film L R|Robot Film C|Robot Film LFE|Robot Film Ls|Robot Film Rs");
            juce::StringArray channels;
            for (int i = tracksBefore; i < tracks().size(); ++i)
                if (auto* a = tracks()[i]->getClips().isEmpty() ? nullptr : dynamic_cast<te::AudioClipBase*> (tracks()[i]->getClips()[0]))
                    channels.add (juce::String (a->getActiveChannelConfiguration().getNumChannels()) + "@" + juce::String (a->getActiveChannelConfiguration()[0].indexInDevice));
            const bool picture = tonkori::video::SessionVideo::get (*edit()).file == movie;
            invoke (Cmd::undo);
            const bool back = tracks().size() == tracksBefore && tonkori::video::SessionVideo::get (*edit()).file != movie;
            // (this look has undone it: another one says what this one found)
            const auto found = [&]() -> juce::String
            {
                if (movieDefault != 2 || movieChoices.size() != 4) return "the window offers " + movieChoices.joinIntoString (" | ") + ", the choice made is " + juce::String (movieDefault);
                if (names != wanted || channels.joinIntoString (" ") != "2@0 1@2 1@3 1@4 1@5") return "tracks " + names + ", channels " + channels.joinIntoString (" ");
                return ! picture ? juce::String ("the picture is not in the session") : back ? juce::String() : "after one Undo there are " + juce::String (tracks().size() - tracksBefore) + " tracks more than before";
            }();
            movieSaid = found;
            return found;
        }, 1500, 12000);
    SP ("Import Video with its sound on one track: all six channels are drawn; Clip > Split Channels puts them on tracks and mutes the clip; Undo", [importMovie] { importMovie ({ "5.1" }, 3.0, 1, "import-video-one-track.png"); },
        [this, newNames, rowsDrawn, mainShot]
        {
            if (movieSaid.isNotEmpty()) return movieSaid;
            if (tracks().size() == tracksBefore) return juce::String ("its sound has not come yet");
            auto* t = tracks().getLast();
            auto* c = t->getClips().isEmpty() ? nullptr : dynamic_cast<te::AudioClipBase*> (t->getClips()[0]);
            if (tracks().size() != tracksBefore + 1 || c == nullptr) return "tracks: " + newNames (tracksBefore);
            mc.view->setTrackHeight (*t, 170);
            mc.view->follow = false;
            mc.view->pixelsPerSecond = 120.0;
            mc.view->viewStart = c->getPosition().getStart().inSeconds() - 0.5;
            mc.selectionManager.selectOnly (c);
            mc.arrange->showTrack (*t);
            mc.view->changed();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (900);
            const int six = rowsDrawn (*c, 6);
            mainShot ("one-track-5.1.png");
            invoke (Cmd::splitChannelsPair);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (600);
            const auto names = newNames (tracksBefore);
            const bool muted = c->isMuted();
            mainShot ("split-channels.png");
            invoke (Cmd::undo);
            const bool back = tracks().size() == tracksBefore + 1 && ! c->isMuted();
            for (int i = 0; i < 3 && tracks().size() > tracksBefore; ++i) invoke (Cmd::undo);        // the track's new height may be a step of its own
            const auto found = [&]() -> juce::String
            {
                if (six != 6) return juce::String (six) + " of the clip's six channels are drawn";
                if (names != "Robot Film audio|Robot Film audio L R|Robot Film audio C|Robot Film audio LFE|Robot Film audio Ls|Robot Film audio Rs" || ! muted) return "after the split: " + names + (muted ? "" : ", the clip not muted");
                return ! back ? juce::String ("one Undo did not take the split back") : tracks().size() == tracksBefore ? juce::String() : juce::String ("Undo did not take the import back");
            }();
            movieSaid = found;
            return found;
        }, 1500, 12000);
}
