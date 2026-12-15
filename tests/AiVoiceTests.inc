// Included by EngineSelfTest.cpp after SpeechTests.inc: group 213 (Branch 1, item 9, Phase 4: voice beside typing;
// docs/PLAN-CLAUDE-IN-DAW.md, section 3, with the owner's answer of 14 Dec: both voice and typing). Written before the code:
//   - hold Talk (or Option Space), speak, let go: the words become text on this Mac with the Whisper model
//     Speech-to-Text uses; only the text can leave, and only in Advise or Act. In Local the words wait in the box.
//   - the microphone is one chosen input, read without allocating on the audio thread, and at most a minute
//   - nothing heard (too short, too quiet, or only Whisper's [BLANK_AUDIO]) sends nothing
//   - with the model here (CI: TONKORI_REQUIRE_WHISPER): JFK's "ask not" heard through the Assistant's own path

#include "ai/AiVoice.h"

namespace aivoice
{
    namespace ai = tonkori::ai;
    namespace voice = tonkori::ai::voice;
    namespace sp = tonkori::speech;

    // a block through the listener the way the audio device hands it one
    inline bool outputsSilent = true;                                  // every block's outputs left silent

    inline void feed (voice::Listener& l, std::vector<std::vector<float>>& ins, int n)
    {
        std::vector<const float*> in;
        for (auto& c : ins) in.push_back (c.data());
        std::vector<float> outL ((size_t) n, 0.7f), outR ((size_t) n, 0.7f);
        float* out[2] = { outL.data(), outR.data() };
        l.audioDeviceIOCallbackWithContext (in.data(), (int) in.size(), out, 2, n, {});
        float most = 0.0f;
        for (int i = 0; i < n; ++i) most = juce::jmax (most, std::abs (outL[(size_t) i]), std::abs (outR[(size_t) i]));
        if (most != 0.0f) outputsSilent = false;
    }

    inline void tests (const juce::File& dir)
    {
        // ===== the microphone: one chosen input, at most a minute
        {
            voice::Listener l (2.0);                                       // a 2 s limit, for the test
            l.prepare (48000.0);
            l.setInput (2);                                                // the second active input
            std::vector<std::vector<float>> ins (3, std::vector<float> (480));
            for (int i = 0; i < 480; ++i) { ins[0][(size_t) i] = 0.9f; ins[1][(size_t) i] = 0.25f * std::sin (i * 0.05f); ins[2][(size_t) i] = -0.9f; }
            for (int b = 0; b < 10; ++b) feed (l, ins, 480);
            const auto got = l.take();
            bool same = got.size() == 4800;
            for (size_t i = 0; same && i < got.size(); ++i) same = got[i] == ins[1][i % 480];
            check (same && l.sampleRate() == 48000.0,
                   "Voice: the listener keeps the chosen input only (input 2 of 3), at the device's rate (" + juce::String ((int) got.size()) + " samples)");
            check (std::abs (l.peak() - 0.25f) < 0.01f, "Voice: the listener's level is the chosen input's peak (" + juce::String (l.peak(), 3) + ")");

            voice::Listener full (0.1);                                    // 0.1 s at 48 kHz: 4800 samples
            full.prepare (48000.0);
            full.setInput (1);
            for (int b = 0; b < 20; ++b) feed (full, ins, 480);
            check (full.take().size() == 4800 && full.isFull(), "Voice: the listener stops at its limit and says so (a minute in the app)");

            voice::Listener none (1.0);
            none.prepare (48000.0);
            none.setInput (5);                                             // an input that is not active
            feed (none, ins, 480);
            check (none.take().empty() && ! none.inputThere(), "Voice: an input that is not there gives nothing, and says so");

            check (voice::Listener().limitSeconds() == 60.0, "Voice: a minute at most, unless a test says otherwise");
            check (outputsSilent, "Voice: the listener leaves silence in the outputs it is handed (it only listens)");
        }

        // ===== where the words go
        {
            check (voice::routeFor (ai::Mode::off, "hello") == voice::Route::nothing
                   && voice::routeFor (ai::Mode::local, "hello") == voice::Route::box
                   && voice::routeFor (ai::Mode::advise, "hello") == voice::Route::send
                   && voice::routeFor (ai::Mode::act, "hello") == voice::Route::send
                   && voice::routeFor (ai::Mode::act, "  ") == voice::Route::nothing,
                   "Voice: in Off nothing; in Local the words wait in the box; in Advise and Act they are sent; nothing heard is never sent");
        }

        // ===== what Whisper writes for no words
        {
            check (voice::cleanHeard ("[BLANK_AUDIO]").isEmpty() && voice::cleanHeard (" (music) ").isEmpty()
                   && voice::cleanHeard ("  Is it too loud?  ") == "Is it too loud?"
                   && voice::cleanHeard ("[BLANK_AUDIO] Make it warmer.") == "Make it warmer."
                   && voice::cleanHeard ("[Music] (applause)") == "",
                   "Voice: Whisper's marks for no words ([BLANK_AUDIO], (music)) are not words; the rest is trimmed");
        }

        // ===== nothing heard sends nothing; no model says where to get one
        {
            const auto* tiny = sp::findModel ("tiny.en");
            const auto empty = dir.getChildFile ("NoModels");
            empty.createDirectory();
            std::vector<float> speech ((size_t) 48000, 0.0f);
            for (size_t i = 0; i < speech.size(); ++i) speech[i] = 0.3f * std::sin ((float) i * 0.07f);

            const auto shortOne = voice::hear (std::vector<float> ((size_t) 9600, 0.3f), 48000.0, *tiny, empty, "en");
            check (shortOne.text.isEmpty() && shortOne.error.contains ("Nothing was heard"),
                   "Voice: under 0.3 s is nothing heard (" + shortOne.error + ")");
            const auto quiet = voice::hear (std::vector<float> ((size_t) 96000, 0.001f), 48000.0, *tiny, empty, "en");
            check (quiet.text.isEmpty() && quiet.error.contains ("Nothing was heard"),
                   "Voice: quieter than -50 dBFS is nothing heard (" + quiet.error + ")");
            const auto noModel = voice::hear (speech, 48000.0, *tiny, empty, "en");
            check (noModel.text.isEmpty() && noModel.error.contains ("Clip > Speech-to-Text > Model"),
                   "Voice: with no Speech-to-Text model, it says where to get one (" + noModel.error + ")");
        }

        // ===== with the model: JFK's "ask not", heard through the Assistant's own path
        {
            const bool required = juce::SystemStats::getEnvironmentVariable ("TONKORI_REQUIRE_WHISPER", {}).isNotEmpty();
            const auto* tiny = sp::findModel ("tiny.en");
            const auto folder = sp::modelFolder();
            const auto audio = speechtest::jfk();
            if (tiny == nullptr || ! sp::weightsPresent (*tiny, folder) || ! audio.existsAsFile())
            {
                if (required) check (false, "Voice: the tiny.en model and jfk.wav are here (" + folder.getFullPathName() + ")");
                else std::cout << "        (no Whisper model in " << folder.getFullPathName() << ": JFK by voice skipped here)" << std::endl;
                return;
            }
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (audio));
            std::vector<float> mono;
            double rate = 0.0;
            if (r != nullptr)
            {
                juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, (int) r->lengthInSamples, 0, true, true);
                mono.assign (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
                rate = r->sampleRate;
            }
            const auto heard = voice::hear (mono, rate, *tiny, folder, "en");
            const auto errs = speechtest::wordErrors (heard.text, speechtest::jfkSays);
            std::cout << "        heard: \"" << heard.text << "\"" << std::endl;
            check (heard.error.isEmpty() && errs <= 1,
                   "Voice: JFK's \"ask not\" heard on this Mac, at most one word wrong (" + juce::String (errs) + ")" + (heard.error.isEmpty() ? juce::String() : ": " + heard.error));
        }
    }
}
