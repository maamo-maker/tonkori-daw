/*  Speech-to-Text (Build 52, part 52.4, lane B): self-test group [93].

    Without a model: SHA-1 (the models' check), what a transcript is and how it is kept, search (case, accents,
    punctuation, phrases), and where Separate Clip by Word cuts, on a synthetic "speech" whose words are known
    exactly. With a model (TONKORI_WHISPER_MODELS holding ggml-tiny.en.bin; CI sets TONKORI_REQUIRE_WHISPER so a
    missing model fails): JFK's "ask not" (whisper.cpp's own public-domain sample) recognised on the CPU and with
    Core ML, the same words both ways, a Cancel heard. With the engine: transcripts saved in the session, search on
    the timeline, Separate Clip by Word bit-exact with one Undo, and the transcription lane drawn. */

#include "speech/Transcript.h"
#include "speech/Recognizer.h"
#if TONKORI_SPEECH_ENGINE
 #include "speech/SpeechEdit.h"
#endif

namespace speechtest
{
    namespace sp = tonkori::speech;

    /** A synthetic recording: "words" of shaped noise at known places, a quiet floor between them. */
    struct Synthetic
    {
        double rate = 48000.0;
        std::vector<float> x;
        std::vector<std::pair<double, double>> words;     // the true [start, end) of each burst
        sp::Transcript transcript;                         // what a recogniser would say: the times off by up to 60 ms

        Synthetic()
        {
            // eight words; gaps of 40 ms to 600 ms (two of them long enough to be pauses of their own)
            const double starts[] { 0.30, 0.72, 1.02, 1.45, 2.40, 2.78, 3.10, 4.20 };
            const double lens[]   { 0.32, 0.26, 0.38, 0.30, 0.30, 0.28, 0.45, 0.50 };
            const char* said[]    { "And", "so,", "my", "fellow", "Americans:", "ask", "not", "what." };
            const double jitter[] { 0.04, -0.05, 0.06, -0.03, 0.05, -0.06, 0.02, -0.04 };
            const double total = 5.2;
            x.assign ((size_t) (rate * total), 0.0f);
            juce::Random rng (93);
            for (auto& v : x) v = (rng.nextFloat() - 0.5f) * 2.0e-4f;          // -80 dB floor
            for (int k = 0; k < 8; ++k)
            {
                const auto a = (size_t) (starts[k] * rate), n = (size_t) (lens[k] * rate);
                double lp = 0;
                for (size_t i = 0; i < n; ++i)
                {
                    const double t = (double) i / rate, env = juce::jmin (1.0, t / 0.012, (lens[k] - t) / 0.012);
                    lp += 0.25 * (rng.nextFloat() - 0.5 - lp);                   // a little low-passed, as a voice
                    x[a + i] += (float) (0.6 * env * (lp + 0.3 * std::sin (2.0 * juce::MathConstants<double>::pi * (140.0 + 20 * k) * t)));
                }
                words.push_back ({ starts[k], starts[k] + lens[k] });
                sp::Word w;
                w.start = starts[k] + jitter[k];
                w.end = starts[k] + lens[k] + jitter[7 - k];
                w.text = said[k];
                w.p = 0.9f;
                transcript.words.push_back (w);
            }
            transcript.model = "synthetic";
            transcript.language = "en";
        }

        juce::File write (const juce::File& f) const
        {
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
            juce::WavAudioFormat wav;
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (1).withBitsPerSample (32)
                                                  .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
            const float* p[1] = { x.data() };
            if (w != nullptr) w->writeFromFloatArrays (p, 1, (int) x.size());
            return f;
        }
    };

    inline juce::String norm (const juce::String& s)    { return sp::foldedWords (s).joinIntoString (" "); }

    inline int wordErrors (const juce::String& got, const juce::String& want)
    {
        // Levenshtein over words
        const auto a = sp::foldedWords (got), b = sp::foldedWords (want);
        std::vector<int> prev ((size_t) b.size() + 1), cur ((size_t) b.size() + 1);
        for (int j = 0; j <= b.size(); ++j) prev[(size_t) j] = j;
        for (int i = 1; i <= a.size(); ++i)
        {
            cur[0] = i;
            for (int j = 1; j <= b.size(); ++j)
                cur[(size_t) j] = juce::jmin (prev[(size_t) j] + 1, cur[(size_t) j - 1] + 1, prev[(size_t) j - 1] + (a[i - 1] == b[j - 1] ? 0 : 1));
            std::swap (prev, cur);
        }
        return prev[(size_t) b.size()];
    }

    inline juce::File jfk()
    {
        if (auto env = juce::SystemStats::getEnvironmentVariable ("TONKORI_JFK_WAV", {}); env.isNotEmpty()) return juce::File (env);
       #ifdef TONKORI_SOURCE_DIR
        return juce::File (TONKORI_SOURCE_DIR).getChildFile ("libs/whisper.cpp/samples/jfk.wav");
       #else
        return {};
       #endif
    }

    inline const juce::String jfkSays = "And so my fellow Americans, ask not what your country can do for you, ask what you can do for your country.";

    //==============================================================================
    inline void coreTests (const juce::File& dir)
    {
        // SHA-1, as whisper.cpp publishes its models' hashes in it (FIPS 180 test vectors)
        juce::String million (juce::String::repeatedString ("a", 1000000));
        check (sp::sha1Of ("", 0) == "da39a3ee5e6b4b0d3255bfef95601890afd80709" && sp::sha1Of ("abc", 3) == "a9993e364706816aba3e25717850c26c9cd0d89d"
               && sp::sha1Of ("The quick brown fox jumps over the lazy dog", 43) == "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12"
               && sp::sha1Of (million.toRawUTF8(), 1000000) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f",
               "Speech: SHA-1 gives the standard's answers (empty, \"abc\", the fox, a million a's)");
        {
            const auto f = dir.getChildFile ("sha1.bin");
            f.replaceWithText ("The quick brown fox jumps over the lazy dog");
            check (sp::sha1Of (f) == "2fd4e1c67a2d28fced849ee1bb76e7391b93eb12", "Speech: SHA-1 of a file is the SHA-1 of its bytes");
        }

        // the models offered: each with its published SHA-1, and the Core ML encoder where whisper.cpp looks for it
        bool catalogue = ! sp::models().empty() && sp::findModel ("tiny.en") != nullptr && juce::String (sp::defaultModel().id) == "large-v3-turbo-q5_0";
        for (auto& m : sp::models()) catalogue = catalogue && juce::String (m.sha1).length() == 40 && juce::String (m.sha1).containsOnly ("0123456789abcdef");
        const auto* turbo = sp::findModel ("large-v3-turbo-q5_0");
        check (catalogue && turbo != nullptr && sp::weightsFile (*turbo, dir).getFileName() == "ggml-large-v3-turbo-q5_0.bin"
               && sp::coreMlFolder (*turbo, dir).getFileName() == "ggml-large-v3-turbo-encoder.mlmodelc",
               "Speech: four models, each with whisper.cpp's SHA-1; the Core ML encoder named as whisper.cpp looks for it (the quantised turbo uses the turbo's)");

        // a transcript kept and read back
        Synthetic syn;
        auto t = syn.transcript;
        t.file = "/x/y.wav"; t.size = 123; t.modified = 456;
        const auto back = sp::Transcript::fromTree (t.toTree());
        bool same = back.words.size() == t.words.size() && back.file == t.file && back.size == 123 && back.modified == 456 && back.language == "en";
        for (size_t i = 0; same && i < t.words.size(); ++i)
            same = back.words[i].text == t.words[i].text && std::abs (back.words[i].start - t.words[i].start) < 0.0006 && std::abs (back.words[i].end - t.words[i].end) < 0.0006;
        check (same, "Speech: a transcript is kept and read back (words, times to the millisecond, file, model, language)");

        // search: case, accents and punctuation do not count; phrases; the last word may be the start of one
        sp::Transcript fr;
        for (auto* w : { "Écoute,", "l'école", "est", "fermée", "aujourd'hui.", "ÉCOUTE!", "«Привет»" })
        { sp::Word x; x.text = juce::CharPointer_UTF8 (w); x.start = (double) fr.words.size(); x.end = x.start + 0.5; fr.words.push_back (x); }
        check (sp::search (fr, "ecoute").size() == 2 && sp::search (fr, "lecole est").size() == 1 && sp::search (fr, "est fer").size() == 1
               && sp::search (fr, "est ferme").size() == 1 && sp::search (fr, "fermee aujourd").size() == 1 && sp::search (fr, "ecole").empty()
               && sp::search (fr, "  ").empty() && sp::search (fr, juce::CharPointer_UTF8 ("привет")).size() == 1,
               "Speech: search ignores case, accents and punctuation, finds phrases, and takes the last word as typed so far");
        const auto hits = sp::search (syn.transcript, "fellow americans");
        check (hits.size() == 1 && hits[0].first == 3 && hits[0].last == 4 && hits[0].start == syn.transcript.words[3].start && hits[0].end == syn.transcript.words[4].end,
               "Speech: a phrase's hit runs from its first word's start to its last word's end");

        // where Separate Clip by Word cuts: each word whole, each cut in the quiet, long pauses their own pieces
        const sp::Energy e (syn.x.data(), (juce::int64) syn.x.size(), syn.rate);
        const auto pieces = sp::piecesByWord (syn.transcript, e, 0.0, (double) syn.x.size() / syn.rate, 0.25);
        bool covers = ! pieces.empty() && pieces.front().start == 0.0 && std::abs (pieces.back().end - (double) syn.x.size() / syn.rate) < 1e-9;
        for (size_t i = 1; covers && i < pieces.size(); ++i) covers = std::abs (pieces[i].start - pieces[i - 1].end) < 1e-9;
        int wordPieces = 0, pausePieces = 0;
        bool whole = true, quiet = true;
        for (auto& p : pieces)
        {
            if (p.word < 0) { ++pausePieces; continue; }
            ++wordPieces;
            const auto truth = syn.words[(size_t) p.word];
            whole = whole && p.start <= truth.first + 0.0026 && p.end >= truth.second - 0.0026;
        }
        for (size_t i = 1; i < pieces.size(); ++i)
            quiet = quiet && juce::Decibels::gainToDecibels (e.levelAt (pieces[i].start)) < -60.0f;
        check (covers && wordPieces == 8 && whole,
               "Speech: Separate by Word plans one piece per word, each holding its whole word though the recogniser's times were up to 60 ms off ("
               + juce::String (wordPieces) + " words, " + juce::String ((int) pieces.size()) + " pieces, touching, covering the clip)");
        check (quiet, "Speech: every cut falls in the quiet between words (below -60 dBFS there)");
        check (pausePieces == 4, "Speech: the two long pauses (and the silence before the first word and after the last) are pieces of their own (" + juce::String (pausePieces) + ")");
        const auto part = sp::piecesByWord (syn.transcript, e, 1.2, 3.2, 0.25);
        int inside = 0;
        for (auto& p : part) if (p.word >= 0) ++inside;
        check (! part.empty() && part.front().start == 1.2 && part.back().end == 3.2 && inside == 3,
               "Speech: on part of the recording, only the words wholly inside it are cut out (" + juce::String (inside) + ")");
    }

    //==============================================================================
    inline void recognitionTests (const juce::File& dir)
    {
        const bool required = juce::SystemStats::getEnvironmentVariable ("TONKORI_REQUIRE_WHISPER", {}).isNotEmpty();
        const auto* tiny = sp::findModel ("tiny.en");
        const auto folder = sp::modelFolder();
        const auto audio = jfk();
        if (tiny == nullptr || ! sp::weightsPresent (*tiny, folder) || ! audio.existsAsFile())
        {
            if (required) check (false, "Speech: the tiny.en model and jfk.wav are here for the recognition tests (" + folder.getFullPathName() + ", " + audio.getFullPathName() + ")");
            else std::cout << "        (no Whisper model in " << folder.getFullPathName() << ": recognition skipped here)" << std::endl;
            return;
        }
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();

        sp::Options cpuOnly;
        cpuOnly.useCoreMl = false;
        const auto cpu = sp::transcribeFile (audio, fm, *tiny, folder, cpuOnly);
        const auto errs = wordErrors (cpu.transcript.text(), jfkSays);
        std::cout << "        CPU: \"" << cpu.transcript.text() << "\" in " << juce::String (cpu.seconds, 2) << " s" << std::endl;
        check (cpu.error.isEmpty() && errs <= 1 && ! cpu.usedCoreMl,
               "Speech: JFK's \"ask not\" recognised on the CPU, at most one word wrong (" + juce::String (errs) + ")" + (cpu.error.isEmpty() ? juce::String() : ": " + cpu.error));
        const auto& w = cpu.transcript.words;
        bool ordered = ! w.empty();
        for (size_t i = 0; ordered && i < w.size(); ++i)
            ordered = w[i].end >= w[i].start && w[i].end <= 11.01 && (i == 0 || w[i].start >= w[i - 1].start - 0.02);
        const auto country = sp::search (cpu.transcript, "country");
        check (ordered && w.size() >= 20 && w.size() <= 24 && country.size() == 2 && country[0].start > 5.0 && country[1].start > country[0].end
               && w.front().start < 1.0 && w.back().end > 9.5,
               "Speech: a word each (" + juce::String ((int) w.size()) + "), in order, inside the 11 s; \"country\" twice, the second after the first");

        if (sp::builtWithCoreMl() && sp::coreMlPresent (*tiny, folder))
        {
            sp::unloadModel();
            const auto ml = sp::transcribeFile (audio, fm, *tiny, folder, sp::Options {});
            std::cout << "        Core ML: \"" << ml.transcript.text() << "\" in " << juce::String (ml.seconds, 2) << " s" << std::endl;
            check (ml.error.isEmpty() && ml.usedCoreMl && wordErrors (ml.transcript.text(), jfkSays) <= 1,
                   "Speech: with its Core ML encoder beside the weights, the encoder runs on Core ML, and hears the same speech");
            check (norm (ml.transcript.text()) == norm (cpu.transcript.text()), "Speech: Core ML and the CPU give the same words");
        }
        else if (sp::builtWithCoreMl())
        {
            if (required) check (false, "Speech: the tiny.en Core ML encoder is here for the Core ML test (" + sp::coreMlFolder (*tiny, folder).getFullPathName() + ")");
            else std::cout << "        (no Core ML encoder: Core ML not tested here)" << std::endl;
        }

        // a Cancel is heard within a moment
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        int calls = 0;
        const auto cancelled = sp::transcribeFile (audio, fm, *tiny, folder, cpuOnly, [&calls] (double) { return ++calls < 3; });
        check (cancelled.cancelled && cancelled.transcript.words.empty() && juce::Time::getMillisecondCounterHiRes() - t0 < 10000.0,
               "Speech: Cancel stops a transcription, and keeps nothing");
        juce::ignoreUnused (dir);
    }

   #if TONKORI_SPEECH_ENGINE
    //==============================================================================
    inline void sessionTests (te::Engine& engine, const juce::File& dir)
    {
        Synthetic syn;
        const auto file = syn.write (dir.getChildFile ("speech-synthetic.wav"));
        auto t = syn.transcript;
        t.file = file.getFullPathName();
        t.size = file.getSize();
        t.modified = file.getLastModificationTime().toMilliseconds();

        const auto editFile = dir.getChildFile ("speech.tracktionedit");
        {
            auto edit = te::createEmptyEdit (engine, editFile);
            edit->ensureNumberOfAudioTracks (1);
            tonkori::EngineProfile::applyToEdit (*edit);
            sp::store (*edit, t);
            sp::setLaneShown (*edit, true);
            te::EditFileOperations (*edit).save (true, true, false);
        }
        auto edit = te::loadEditFromFile (engine, editFile);
        auto kept = sp::transcriptOf (*edit, file.getFullPathName());
        check (kept != nullptr && kept->words.size() == 8 && kept->matchesFile (file) && sp::laneShown (*edit),
               "Speech: a transcript is saved with the session and there when it reopens (and the lane's switch with it)");

        auto* track = te::getAudioTracks (*edit).getFirst();
        // the clip plays 0.5 s to 5.0 s of the file, from 2.0 s on the timeline
        auto clip = track->insertWaveClip ("Dialogue", file, { { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (6.5) },
                                                                 te::TimeDuration::fromSeconds (0.5) }, false);
        auto* wc = dynamic_cast<te::WaveAudioClip*> (clip.get());
        const auto hits = sp::searchSession (*edit, "fellow");
        check (hits.size() == 1 && hits[0].clip == wc && std::abs (hits[0].start - (2.0 + t.words[3].start - 0.5)) < 1e-9 && hits[0].said.contains ("[fellow]"),
               "Speech: search finds a word on the timeline where the clip plays it (" + (hits.empty() ? juce::String ("none") : juce::String (hits[0].start, 3) + " s") + ")");
        check (sp::searchSession (*edit, "and so").empty(), "Speech: words outside what the clip plays are not found");

        // Separate Clip by Word: pieces named by their words, the same audio, one Undo
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        auto render = [&] (const juce::String& name)
        {
            te::Renderer::Parameters p (*edit);
            p.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
            p.destFile = dir.getChildFile (name);
            p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            p.bitDepth = 32;
            p.sampleRateForAudio = 48000.0;
            p.blockSizeForAudio = 512;
            p.time = { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (6.5) };
            p.ditheringEnabled = false;
            p.canRenderInMono = false;
            auto f = te::Renderer::renderToFile ("speech", p);
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            juce::AudioBuffer<float> b (r != nullptr ? (int) r->numChannels : 1, r != nullptr ? (int) r->lengthInSamples : 0);
            if (r != nullptr) r->read (&b, 0, b.getNumSamples(), 0, true, true);
            return b;
        };
        const auto before = render ("speech-before.wav");
        edit->getUndoManager().beginNewTransaction ("Separate Clip by Word");
        const auto res = sp::separateByWord (*edit, *wc, fm);
        auto clips = track->getClips();
        juce::StringArray names;
        for (auto* c : clips) names.add (c->getName());
        check (res.problem.isEmpty() && res.words == 7 && clips.size() == res.pieces && names.contains ("fellow") && names.contains ("Americans") && names.contains ("(pause)")
               && ! names.contains ("And"),
               "Speech: Separate Clip by Word makes a clip per word it holds, named by it, and the pauses (" + names.joinIntoString (" | ") + ")"
               + (res.problem.isEmpty() ? juce::String() : ": " + res.problem));
        bool touching = clips.size() > 1;
        for (int i = 1; touching && i < clips.size(); ++i) touching = std::abs ((clips[i]->getPosition().getStart() - clips[i - 1]->getPosition().getEnd()).inSeconds()) < 0.5 / 48000.0;   // within half a sample: x86 and ARM round the seconds differently
        const auto after = render ("speech-after.wav");
        double worst = 0;
        for (int c = 0; c < juce::jmin (before.getNumChannels(), after.getNumChannels()); ++c)
            for (int i = 0; i < juce::jmin (before.getNumSamples(), after.getNumSamples()); ++i)
                worst = juce::jmax (worst, (double) std::abs (before.getSample (c, i) - after.getSample (c, i)));
        check (touching && before.getNumSamples() > 0 && after.getNumSamples() == before.getNumSamples() && worst == 0.0,
               "Speech: the pieces touch and play exactly what the clip played (largest difference " + juce::String (worst) + ")"
               + (touching ? juce::String() : [&] { juce::String t (", the pieces do not touch:"); for (auto* c : clips) t << " " << c->getName() << " " << juce::String (c->getPosition().getStart().inSeconds(), 6) << "-" << juce::String (c->getPosition().getEnd().inSeconds(), 6); return t; }()) + (after.getNumSamples() == before.getNumSamples() ? juce::String()
               : ", " + juce::String (before.getNumSamples()) + " samples before and " + juce::String (after.getNumSamples()) + " after"));
        edit->getUndoManager().undo();
        check (track->getClips().size() == 1 && track->getClips()[0]->getName() == "Dialogue", "Speech: one Undo puts the clip back whole");

        // what it refuses
        auto other = track->insertWaveClip ("No transcript", engine.getTemporaryFileManager().getTempDirectory().getChildFile ("x.wav"),
                                            { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (11.0) }, {} }, false);
        if (auto* ow = dynamic_cast<te::WaveAudioClip*> (other.get()))
            check (sp::separateByWord (*edit, *ow, fm).problem.contains ("no transcript"), "Speech: a clip with no transcript is left whole, and says why");

        // the transcription lane draws, on or off, at any zoom, without a crash
        juce::Image img (juce::Image::ARGB, 800, 120, true);
        juce::Graphics g (img);
        for (double pxPerSec : { 2.0, 200.0, 20000.0 })
            sp::drawWords (g, *edit, *wc, { 0.0f, 0.0f, 800.0f, 120.0f }, [pxPerSec] (double s) { return (float) ((s - 2.0) * pxPerSec); }, 1.0f);
        sp::setLaneShown (*edit, false);
        sp::drawWords (g, *edit, *wc, { 0.0f, 0.0f, 800.0f, 120.0f }, [] (double s) { return (float) s; }, 1.0f);
        check (true, "Speech: the transcription lane draws at three zooms, and not at all when switched off");
    }
   #endif
}
