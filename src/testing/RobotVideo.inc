// Build 57: the MIDI robot's video steps, included at the end of buildMidiScript() in Robot.inc. Three video tracks of
// coded pictures (each frame carries its number), a second playlist, a split, the monitor and the Video Universe,
// each photographed.
{
    auto pictures = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-robot-video");
    auto codedFile = juce::File (pictures.getFullPathName() + "/f%04d.png");
    auto videoTracks = [this] { return tonkori::video::tracks::read (*edit()); };

    S ("Video: coded pictures (100 frames, each carrying its number) for three video tracks", [pictures]
       {
           pictures.deleteRecursively();
           pictures.createDirectory();
           juce::PNGImageFormat png;
           for (int i = 0; i < 100; ++i)
           {
               juce::Image img (juce::Image::RGB, 320, 180, true);
               juce::Graphics g (img);
               g.fillAll (juce::Colour (30, 40, 60));
               for (int bit = 0; bit < 8; ++bit) { g.setColour ((i >> bit) & 1 ? juce::Colours::white : juce::Colours::black); g.fillRect (bit * 40, 0, 40, 45); }
               g.setColour (juce::Colours::white);
               g.setFont (juce::FontOptions (40.0f));
               g.drawText ("frame " + juce::String (i), 0, 90, 320, 60, juce::Justification::centred);
               juce::FileOutputStream os (pictures.getChildFile ("f" + juce::String (i).paddedLeft ('0', 4) + ".png"));
               png.writeImageToStream (img, os);
           }
       },
       [pictures] { return pictures.getChildFile ("f0099.png").existsAsFile() ? juce::String() : juce::String ("no pictures"); }, 600);

    S ("Window > Video Tracks > New Video Track, three times; a clip on each at the playhead", [this, codedFile]
       {
           for (int i = 0; i < 3; ++i) invoke (Cmd::newVideoTrack);
           const auto ts = tonkori::video::tracks::read (*edit());
           for (int i = 0; i < (int) ts.size() && i < 3; ++i)
           {
               mc.setInsertMarker (te::TimePosition::fromSeconds (i * 0.5));
               mc.addVideoClipFile (ts[(size_t) i].id, codedFile);
           }
           mc.setInsertMarker (te::TimePosition::fromSeconds (1.0));
       },
       [this, videoTracks]
       {
           const auto ts = videoTracks();
           int clips = 0;
           for (auto& t : ts) if (auto* p = t.current()) clips += (int) p->clips.size();
           screenshot ("video-tracks");
           return ts.size() >= 3 && clips >= 3 && mc.videoTracksWindow != nullptr && mc.videoTracksWindow->isVisible() ? juce::String()
                  : juce::String ((int) ts.size()) + " tracks, " + juce::String (clips) + " clips";
       }, 1500);

    S ("Video Tracks: V1's playlist duplicated, then Split Video Clip at Playhead (1 s) on it", [this, videoTracks]
       {
           const auto ts = videoTracks();
           if (ts.empty()) return;
           transaction ("video playlist");
           tonkori::video::tracks::newPlaylist (*edit(), ts[0].id, {}, true, &edit()->getUndoManager());
           if (mc.videoTracksPanel != nullptr && ! ts.empty())
           {
               const auto now = videoTracks();
               if (auto* p = now[0].current(); p != nullptr && ! p->clips.empty()) mc.videoTracksPanel->select (p->clips[0].id, now[0].id);
           }
           invoke (Cmd::splitVideoClip);
       },
       [this, videoTracks]
       {
           const auto ts = videoTracks();
           if (ts.empty()) return juce::String ("no tracks");
           screenshot ("video-tracks-split");
           const auto& v1 = ts[0];
           return v1.playlists.size() == 2 && v1.current()->clips.size() == 2 && v1.playlists[0].clips.size() == 1 ? juce::String()
                  : juce::String ((int) v1.playlists.size()) + " playlists, " + juce::String (v1.current() != nullptr ? (int) v1.current()->clips.size() : 0) + " clips on the active one";
       }, 1200);

    S ("Window > Video Tracks > Video Monitor: every track's picture at 1 s, the session timecode burned in", [this]
       { invoke (Cmd::videoMonitor); },
       [this]
       {
           screenshot ("video-monitor");
           return mc.videoMonitorWindow != nullptr && mc.videoMonitorWindow->isVisible() ? juce::String() : juce::String ("no monitor");
       }, 2500);

    S ("Window > Video Tracks > Video Universe: the whole session's picture, a row per track", [this]
       { invoke (Cmd::videoUniverse); },
       [this]
       {
           screenshot ("video-universe");
           return mc.videoUniverseWindow != nullptr && mc.videoUniverseWindow->isVisible() ? juce::String() : juce::String ("no Video Universe");
       }, 2500);

    S ("Video: the windows closed; Undo takes the split back", [this]
       {
           if (mc.videoMonitorWindow) mc.videoMonitorWindow->setVisible (false);
           if (mc.videoUniverseWindow) mc.videoUniverseWindow->setVisible (false);
           if (mc.videoTracksWindow) mc.videoTracksWindow->setVisible (false);
           edit()->getUndoManager().undo();
       },
       [videoTracks]
       {
           const auto ts = videoTracks();
           return ! ts.empty() && ts[0].current() != nullptr && ts[0].current()->clips.size() == 1 ? juce::String() : juce::String ("the split is still there");
       }, 800);
}
