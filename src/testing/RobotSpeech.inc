// Speech-to-Text (Build 52, part 52.4, lane B): the MIDI robot's speech steps, included at the end of
// buildMidiScript() in Robot.inc. With Whisper's tiny.en model on the Mac (TONKORI_WHISPER_MODELS on the build Mac),
// a recording is transcribed, searched and separated by word through the menus; without it, the steps say so.
{
    const auto speechFile = juce::File (TONKORI_SOURCE_DIR).getChildFile ("libs/whisper.cpp/samples/jfk.wav");
    auto speechTrack = [this]() -> te::AudioTrack*
    {
        for (auto* t : tracks()) if (t->getName() == "Speech") return t;
        return nullptr;
    };
    auto speechClip = [speechTrack]() -> te::WaveAudioClip*
    {
        auto* t = speechTrack();
        return t != nullptr ? dynamic_cast<te::WaveAudioClip*> (t->getClips().getFirst()) : nullptr;
    };
    // the model, and the sample in the source tree (on the build Mac both must be there: TONKORI_REQUIRE_FIXTURES)
    auto haveModel = [speechFile] { auto* m = tonkori::speech::findModel ("tiny.en"); return m != nullptr && tonkori::speech::weightsPresent (*m) && speechFile.existsAsFile(); };

    S ("Speech: JFK's \"ask not\" (whisper.cpp's public-domain sample) on a track of its own, from 1 s", [this, speechFile]
       {
           transaction ("speech");
           auto t = edit()->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks().getLast()), nullptr);
           if (t == nullptr) return;
           t->setName ("Speech");
           t->insertWaveClip ("JFK", speechFile, { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (12.0) }, {} }, false);
           mc.props().setValue ("tkWhisperModel", "tiny.en");
       },
       [this, speechClip, speechFile]
       {
           if (! speechFile.existsAsFile())
           {
               if (fixturesRequired()) return missingFixture (speechFile);
               report.add ("        (Whisper's sample is not in a source tree here: transcription not tried)");
           }
           return speechClip() != nullptr ? juce::String() : "no clip (" + speechFile.getFullPathName() + ")";
       }, 800);

    SP ("Clip > Speech-to-Text > Transcribe Selected Clips: the words are kept with the session, the lane shows them", [this, speechClip]
        {
            if (auto* c = speechClip()) mc.selectionManager.selectOnly (c);
            mc.view->runCommand ("Transcribe Selected Clips");
        },
        [this, speechClip, haveModel]
        {
            if (! haveModel()) { report.add ("        (no Whisper model or sample on this Mac: transcription not tried)"); return juce::String(); }
            auto* c = speechClip();
            auto tr = c != nullptr ? tonkori::speech::transcriptOf (*edit(), *c) : nullptr;
            if (tr == nullptr) return juce::String ("no transcript yet");
            report.add ("        heard: " + tr->text());
            screenshot ("arrange-transcribed");
            const auto n = tonkori::speech::search (*tr, "country").size();
            return n == 2 && tonkori::speech::laneShown (*edit()) ? juce::String() : "\"country\" heard " + juce::String ((int) n) + " times";
        }, 2000, 120000);

    S ("Find in Transcripts: \"ask not\" is listed where it is said, and a click goes there", [this]
       {
           mc.view->runCommand ("Find in Transcripts...");
           if (mc.transcriptPanel != nullptr) mc.transcriptPanel->setQuery ("ask not");
       },
       [this, haveModel]
       {
           if (! haveModel()) return juce::String();
           if (mc.transcriptPanel == nullptr || mc.transcriptWindow == nullptr || ! mc.transcriptWindow->isVisible()) return juce::String ("no Transcript window");
           const auto hits = tonkori::speech::searchSession (*edit(), "ask not");
           screenshot ("transcript-search");
           if (hits.size() != 1 || mc.transcriptPanel->numRowsShown() != 1) return juce::String ((int) hits.size()) + " places listed (1 expected)";
           return hits[0].start > 1.0 && hits[0].start < 7.0 ? juce::String() : "at " + juce::String (hits[0].start, 2) + " s";
       }, 1200);

    S ("Clip > Speech-to-Text > Separate Clip by Word: a clip per word, named by it", [this, speechClip]
       {
           if (mc.transcriptWindow != nullptr) mc.transcriptWindow->setVisible (false);
           if (auto* c = speechClip()) mc.selectionManager.selectOnly (c);
           mc.view->runCommand ("Separate Clip by Word");
       },
       [this, speechTrack, haveModel]
       {
           if (! haveModel()) return juce::String();
           auto* t = speechTrack();
           if (t == nullptr) return juce::String ("no Speech track");
           juce::StringArray names;
           for (auto* c : t->getClips()) names.add (c->getName());
           screenshot ("arrange-words");
           return t->getClips().size() >= 18 && names.contains ("country") ? juce::String() : juce::String (t->getClips().size()) + " clips: " + names.joinIntoString (" | ");
       }, 1500);

    S ("Speech: one Undo puts the clip back whole", [this] { invoke (Cmd::undo); },
       [speechTrack, haveModel]
       {
           if (! haveModel()) return juce::String();
           auto* t = speechTrack();
           return t != nullptr && t->getClips().size() == 1 ? juce::String() : juce::String ("still in pieces");
       }, 800);
}
