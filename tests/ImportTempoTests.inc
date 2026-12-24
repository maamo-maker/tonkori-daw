// Included by EngineSelfTest.cpp. Group 225: an imported file follows the session's tempo only when it says it is a loop.
//
//   The engine read a tempo from a file's name, and any number from 51 to 249 counted when the file's length came to
//   whole bars at it: "Take 96.wav", 10 s long, was 16 beats at 96 bpm. Such a clip came in following the session's
//   tempo: stretched (to 8 s at 120 bpm), resized, and silent until its stretched copy was made (Build 80: Freeze 165's
//   test files, named after random seeds, "noise-168" being 28 beats at 168). The owner, 23 Dec 2026: a tempo comes from
//   an explicit "bpm" in the name, or from the file's own loop data, and from nothing else.

namespace importtempotest
{
    constexpr double rate = 48000.0;

    /** A WAV of quiet noise, `seconds` long, with optional loop data (an acid chunk) written into it. */
    inline juce::File makeFile (const juce::File& dir, const juce::String& name, double seconds, const juce::StringPairArray& meta = {})
    {
        auto f = dir.getChildFile (name);
        f.deleteFile();
        juce::AudioBuffer<float> b (2, (int) (seconds * rate));
        juce::Random rng (225);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, 0.1f * (rng.nextFloat() * 2.0f - 1.0f));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 2, 24, meta, 0));
        os.release();
        if (w != nullptr) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return f;
    }

    struct Case { juce::String name; double seconds; bool loopData; bool follows; double lengthAt120; };

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto folder = dir.getChildFile ("import-tempo");
        folder.deleteRecursively();
        folder.createDirectory();
        // a session as the app makes one: Tonkori's engine profile, saved (a clip's file is found from where the session is)
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("import-tempo.tracktionedit"));
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        for (auto* t : te::getAudioTracks (*edit)) edit->deleteTrack (t);
        if (auto* t = edit->tempoSequence.getTempo (0)) t->setBpm (120.0);

        const Case cases[] {
            // a bare number is not a tempo: a take, a seed, a count
            { "Take 96.wav",              10.0, false, false, 10.0 },
            { "freeze165-noise-168.wav",  10.0, false, false, 10.0 },
            { "Vocal_take_120.wav",        8.0, false, false,  8.0 },
            // an explicit "bpm" is: joined to the number, or beside it, either side
            { "Loop 120bpm.wav",           8.0, false, true,   8.0 },
            { "Drums_96_BPM.wav",         10.0, false, true,   8.0 },
            { "BPM120 Groove.wav",         8.0, false, true,   8.0 },
            { "Bass bpm 100.wav",          9.6, false, true,   8.0 },
            // and so is the file's own loop data, whatever the name says
            { "Groove 7.wav",              8.0, true,  true,   8.0 },
        };

        juce::StringArray wrong;
        int checked = 0;
        for (const auto& c : cases)
        {
            juce::StringPairArray meta;
            if (c.loopData)
            {
                meta.set (juce::WavAudioFormat::acidBeats, "16");
                meta.set (juce::WavAudioFormat::acidNumerator, "4");
                meta.set (juce::WavAudioFormat::acidDenominator, "4");
                meta.set (juce::WavAudioFormat::acidTempo, "120");
                meta.set (juce::WavAudioFormat::acidOneShot, "0");
            }
            const auto f = makeFile (folder, c.name, c.seconds, meta);
            auto track = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit).getLast()), nullptr);
            if (track == nullptr) { wrong.add (c.name + ": no track"); continue; }
            auto clip = track->insertWaveClip (c.name, f, { { 0_tp, te::TimePosition::fromSeconds (c.seconds) }, {} }, false);
            if (clip == nullptr) { wrong.add (c.name + ": no clip"); continue; }
            ++checked;
            const bool follows = clip->getAutoTempo();
            const double length = clip->getPosition().getLength().inSeconds();
            if (follows != c.follows || std::abs (length - c.lengthAt120) > 0.01)
                wrong.add (c.name + " " + (follows ? "follows the tempo" : "plays as recorded") + ", " + juce::String (length, 2) + " s (wanted "
                           + (c.follows ? "follows" : "as recorded") + ", " + juce::String (c.lengthAt120, 2) + " s)");
        }
        check (wrong.isEmpty() && checked == (int) std::size (cases),
               "Import: a clip follows the session's tempo only when its file says it is a loop: an explicit \"bpm\" in its name or its own "
               "loop data; a bare number (\"Take 96\", \"noise-168\") leaves it as recorded (" + juce::String (checked) + " files"
               + (wrong.isEmpty() ? juce::String() : "; " + wrong.joinIntoString ("; ")) + ")");
    }
}
