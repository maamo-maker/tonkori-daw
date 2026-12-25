// Claude by voice (Branch 1, item 9, Phase 4): the MIDI robot's voice steps, included after RobotSpeech.inc in
// buildMidiScript(). JFK's "ask not" (whisper.cpp's public-domain sample) is handed to the Assistant as if Talk had
// heard it, against a scripted Claude: in Local the words wait in the box and nothing is sent; in Advise only the words
// go. With Whisper's tiny.en model (TONKORI_WHISPER_MODELS on the build Mac); without it, the steps say so.
{
    namespace ai = tonkori::ai;
    const auto voiceFile = juce::File (TONKORI_SOURCE_DIR).getChildFile ("libs/whisper.cpp/samples/jfk.wav");
    auto haveVoiceModel = [] { auto* m = tonkori::speech::findModel ("tiny.en"); return m != nullptr && tonkori::speech::weightsPresent (*m); };
    auto heardJfk = [voiceFile] (std::vector<float>& mono, double& rate)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (voiceFile));
        if (r == nullptr) return false;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
        mono.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
        rate = r->sampleRate;
        return true;
    };

    S ("Voice: the Assistant opens in Local, against a scripted Claude, with Talk beside Send", [this]
       {
           mc.assistantWindow = nullptr;
           mc.props().setValue ("tkAiMode", 1);
           mc.props().setValue ("tkWhisperModel", "tiny.en");
           mc.assistantKey = [] { return juce::String ("robot-key"); };
           mc.assistantTransport = [this] (const ai::Request& rq, const std::function<bool()>&)
           {
               const juce::ScopedLock sl (aiLock);
               aiBodies.add (rq.body);
               const int i = aiBodies.size() - 1;
               return i < (int) aiScript.size() ? aiScript[(size_t) i] : aiWords ("Done.");
           };
           aiPlay ({ aiWords ("Ask what you can do.") });
           invoke (Cmd::assistantWindow);
       },
       [this]
       {
           auto* a = assistant();
           auto* talkButton = a != nullptr ? a->findChildWithID ("assistant.talk") : nullptr;
           return a != nullptr && a->mode() == ai::Mode::local && talkButton != nullptr && talkButton->isShowing() ? juce::String() : juce::String ("no Assistant in Local, or no Talk");
       }, 800);

    SP ("Voice, Local: what Talk heard waits in the box, and nothing is sent", [this, heardJfk]
        {
            std::vector<float> mono; double rate = 0.0;
            if (auto* a = assistant(); a != nullptr && heardJfk (mono, rate)) a->hearAudio (std::move (mono), rate);
        },
        [this, haveVoiceModel]
        {
            auto* a = assistant();
            if (a == nullptr) return juce::String ("no Assistant");
            if (a->isHearing()) return juce::String ("still hearing");
            if (! haveVoiceModel())
            {
                report.add ("        (no Whisper model on this Mac: voice heard nothing, as it says)");
                return a->transcriptText().contains ("Clip > Speech-to-Text > Model") && aiSent() == 0 ? juce::String() : juce::String ("no word of the missing model");
            }
            report.add ("        in the box: " + a->inputText());
            return tonkori::speech::foldedWords (a->inputText()).joinIntoString (" ").contains ("ask not what your country") && aiSent() == 0
                 ? juce::String() : "box: \"" + a->inputText() + "\", " + juce::String (aiSent()) + " sent";
        }, 1500, 60000);

    SP ("Voice, Advise: what Talk heard goes to Claude as words, and only words", [this, heardJfk]
        {
            if (auto* a = assistant()) a->setMode (ai::Mode::advise);
            aiPlay ({ aiWords ("Ask what you can do.") });
            std::vector<float> mono; double rate = 0.0;
            if (auto* a = assistant(); a != nullptr && heardJfk (mono, rate)) a->hearAudio (std::move (mono), rate);
        },
        [this, haveVoiceModel]
        {
            auto* a = assistant();
            if (a == nullptr) return juce::String ("no Assistant");
            if (a->isHearing() || a->isBusy()) return juce::String ("still hearing or answering");
            if (! haveVoiceModel()) return aiSent() == 0 ? juce::String() : juce::String ("sent with nothing heard");
            juce::String body;
            { const juce::ScopedLock sl (aiLock); if (! aiBodies.isEmpty()) body = aiBodies[0]; }
            if (body.isEmpty()) return juce::String ("nothing was sent");
            const bool wordsOnly = ! body.contains ("RIFF") && ! body.contains ("\"audio\"") && ! body.contains ("base64") && body.length() < 200000;
            return tonkori::speech::foldedWords (body).joinIntoString (" ").contains ("ask not what your country") && wordsOnly && a->transcriptText().contains ("Ask what you can do.")
                 ? juce::String() : juce::String ("the words were not sent, or more than words was");
        }, 1500, 60000);

    S ("Voice: Window > Talk to Claude from the menu listens, and again stops (no input open on the robot's device is said plainly)", [this]
       {
           invoke (Cmd::talkToClaude);
           invoke (Cmd::talkToClaude);
       },
       [this]
       {
           auto* a = assistant();
           if (a == nullptr) return juce::String ("no Assistant");
           if (a->isListening()) return juce::String ("still listening");
           return juce::String();
       }, 1500);

    S ("Voice: back to Off, and the window closes", [this] { if (auto* a = assistant()) a->setMode (ai::Mode::off); invoke (Cmd::assistantWindow); },
       [this] { return mc.assistantWindow != nullptr && ! mc.assistantWindow->isVisible() ? juce::String() : juce::String ("still open"); }, 500);
}
