// Included by EngineSelfTest.cpp. One kind of track, any routing (group 238): any track takes the output and the sends of any
// other, beside its own clips; notes go along an output into another track's instrument; loops are refused; a bus is a track shown
// as one; freezing, saving and Undo; sessions with buses are as they were. Rendered, and read from the samples.

#include "engine/Power.h"

namespace uniformtest
{
    namespace rt = tonkori::routing;
    constexpr double rate = 48000.0;

    inline juce::File tone (const juce::File& dir, double hz, float level)
    {
        const auto f = dir.getChildFile ("t" + juce::String (juce::roundToInt (hz)) + ".wav");
        juce::AudioBuffer<float> b (1, (int) (2 * rate));
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, level * (float) std::sin (6.283185307179586 * hz * i / rate));
        writeWav (f, b, rate, 32);
        return f;
    }

    /** The level of each tone in what a set of tracks plays, 0.5 to 1.5 s. */
    inline std::vector<double> levels (te::Engine& engine, te::Edit& edit, juce::Array<te::Track*> tracks, const juce::File& out, std::vector<double> hz)
    {
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (tracks);
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32; p.sampleRateForAudio = rate; p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (2.0) };
        p.canRenderInMono = false; p.checkNodesForAudio = false;
        juce::File f;
        out.deleteFile();
        for (int attempt = 0; attempt < 12 && ! f.existsAsFile(); ++attempt) { if (attempt > 0) juce::MessageManager::getInstance()->runDispatchLoopUntil (300); f = te::Renderer::renderToFile ("uniform", p); }
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        std::vector<double> v (hz.size(), 0.0);
        if (r == nullptr) return v;
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        const int from = (int) (0.5 * rate), n = (int) rate;
        for (size_t k = 0; k < hz.size(); ++k)
        {
            double s = 0, c = 0;
            for (int i = 0; i < n && from + i < b.getNumSamples(); ++i) { const double ph = 6.283185307179586 * hz[k] * i / rate, x = b.getSample (0, from + i); s += x * std::sin (ph); c += x * std::cos (ph); }
            v[k] = 2.0 * std::hypot (s, c) / n;
        }
        return v;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("uniform");
        d.deleteRecursively(); d.createDirectory();
        const auto out = d.getChildFile ("out.wav");
        auto fresh = [&] (int tracks) { auto e = aaftest::freshEdit (engine, d.getChildFile ("u.tracktionedit")); e->ensureNumberOfAudioTracks (tracks); return e; };
        auto put = [&] (te::AudioTrack& t, double hz, float level) { return t.insertWaveClip (juce::String (hz), tone (d, hz, level), { { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, {} }, false); };
        auto near = [] (double a, double b, double by = 0.002) { return std::abs (a - b) < by; };
        auto edit = fresh (4);
        auto t = te::getAudioTracks (*edit);
        for (int i = 0; i < 4; ++i) t[i]->setName (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        put (*t[0], 300, 0.2f); put (*t[1], 700, 0.2f);
        auto& um = edit->getUndoManager();

        // what one plays alone, to compare with (the track's own pan law)
        const auto alone = levels (engine, *edit, { t[0] }, out, { 300, 700 });
        const double unit = alone[0];

        // an output into a track that has a clip of its own: both are heard through it, and its fader moves both
        rt::setDestination (*t[0], [&] { for (auto& x : rt::destinationsFor (*t[0])) if (x.track == t[1]) return x; return rt::Destination(); }());
        const auto both = levels (engine, *edit, { t[0], t[1] }, out, { 300, 700 });
        t[1]->getVolumePlugin()->setVolumeDb (-6.0f);
        const auto down = levels (engine, *edit, { t[0], t[1] }, out, { 300, 700 });
        const double six = juce::Decibels::decibelsToGain (-6.0);
        t[1]->getVolumePlugin()->setVolumeDb (0.0f);
        check (t[0]->getOutput().getDestinationTrack() == t[1] && ! rt::isBus (*t[1]) && ! rt::receives (*t[1]) && both[1] > 0.1 && both[0] > 0.1 && near (down[0] / both[0], six, 0.01) && near (down[1] / both[1], six, 0.01),
               "Any track plays into any other: the second is heard with its own clip and the first one's, and its fader moves both (" + juce::String (juce::Decibels::gainToDecibels (down[0] / both[0]), 2) + " dB)");

        // a send to a plain track beside that: it takes sends from then on, and is still a track
        auto* s = rt::sendTo (*t[0], *t[2], false, -12.0f);
        put (*t[2], 1100, 0.1f);
        const auto sent = levels (engine, *edit, { t[0], t[1], t[2] }, out, { 300, 700, 1100 });
        const double expected = both[0] + unit * juce::Decibels::decibelsToGain (-12.0);
        check (s != nullptr && rt::receives (*t[2]) && ! rt::isBus (*t[2]) && rt::busTrack (*edit, s->busNumber.get()) == t[2] && near (sent[0], expected, 0.01) && sent[2] > 0.05 && near (sent[1], both[1]),
               "A send to a track with a clip on it: heard there at its level beside the clip (" + juce::String (sent[0], 3) + " for " + juce::String (expected, 3) + "), and it is a track, not a bus");

        // loops, by any way round
        auto offered = [&] (te::AudioTrack& from, te::AudioTrack& to) { for (auto& x : rt::destinationsFor (from)) if (x.track == &to) return true; return false; };
        const bool refused = rt::sendTo (*t[2], *t[0]) == nullptr && ! rt::receives (*t[0]) && ! offered (*t[1], *t[0]) && ! offered (*t[2], *t[0]) && rt::sendTo (*t[1], *t[1]) == nullptr && offered (*t[1], *t[2]) && offered (*t[1], *t[3]);
        auto* round = rt::sendTo (*t[1], *t[3]);
        const bool longWay = round != nullptr && rt::sendTo (*t[3], *t[0]) == nullptr && ! offered (*t[3], *t[0]);
        check (refused && longWay, "A track that would hear itself is refused, directly or the long way round; every other way is open");

        // shown as a bus, and back; Undo; what nobody sends to any more
        um.beginNewTransaction ("Show as Bus");
        rt::showAsBus (*t[2], true);
        const bool shown = rt::isBus (*t[2]) && rt::buses (*edit).contains (t[2]) && t[2]->getClips().size() == 1;
        const auto asBus = levels (engine, *edit, { t[0], t[1], t[2] }, out, { 300, 700, 1100 });
        um.undo();
        const bool back = ! rt::isBus (*t[2]) && rt::receives (*t[2]);
        round->deleteFromParent();
        rt::tidy (*edit);
        check (shown && back && near (asBus[0], sent[0], 1e-6) && near (asBus[2], sent[2], 1e-6) && ! rt::receives (*t[3]) && rt::receives (*t[2]), "Shown as a bus it sounds the same to the sample, clip and all; Undo shows it as a track again; a track nobody sends to has no return left");

        // saved and opened
        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto b = te::loadEditFromFile (engine, edit->editFileRetriever(), te::Edit::forEditing);
            auto bt = te::getAudioTracks (*b);
            const auto again = levels (engine, *b, { bt[0], bt[1], bt[2] }, out, { 300, 700, 1100 });
            check (bt[0]->getOutput().getDestinationTrack() == bt[1] && rt::receives (*bt[2]) && ! rt::isBus (*bt[2]) && near (again[0], sent[0], 1e-5) && near (again[2], sent[2], 1e-5), "Saved and opened, the routing and the sound are the same");
        }

        // frozen, with what plays into it
        const auto unfrozen = levels (engine, *edit, { t[0], t[1], t[2] }, out, { 300, 700, 1100 });
        const auto fr = tonkori::power::setFrozen (*t[1], true);
        const auto frozen = levels (engine, *edit, { t[0], t[1], t[2] }, out, { 300, 700, 1100 });
        const bool was = tonkori::power::isFrozen (*t[1]);
        tonkori::power::setFrozen (*t[1], false);
        check (fr.error.isEmpty() && was && near (frozen[0], unfrozen[0], 0.004) && near (frozen[1], unfrozen[1], 0.004), "A track that another plays into freezes with it, and sounds as before (" + juce::String (frozen[0], 3) + ", " + juce::String (frozen[1], 3) + ")" + (fr.error.isEmpty() ? juce::String() : " [" + fr.error + "]"));

        // notes go along an output: a track of notes with no instrument plays the instrument on the track it plays into
        {
            auto e2 = fresh (2);
            auto n = te::getAudioTracks (*e2);
            if (auto pl = e2->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {})) n[1]->pluginList.insertPlugin (pl, 0, nullptr);
            auto m = n[0]->insertMIDIClip ("notes", { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, nullptr);
            m->getSequence().addNote (69, te::BeatPosition(), te::BeatDuration::fromBeats (4), 110, 0, nullptr);
            const auto silent = levels (engine, *e2, { n[0], n[1] }, out, { 440 });
            rt::setDestination (*n[0], [&] { for (auto& x : rt::destinationsFor (*n[0])) if (x.track == n[1]) return x; return rt::Destination(); }());
            const auto played = levels (engine, *e2, { n[0], n[1] }, out, { 440 });
            // and beside an audio clip on that same track, which is heard too
            put (*n[1], 1500, 0.1f);
            const auto beside = levels (engine, *e2, { n[0], n[1] }, out, { 440, 1500 });
            check (silent[0] < 1e-4 && played[0] > 0.01 && beside[0] > 0.01 && beside[1] > 0.04, "Notes go along an output into another track's instrument (" + juce::String (played[0], 3) + "), and an audio clip on that track is heard beside it (" + juce::String (beside[1], 3) + ")");
        }

        // a bus from before is a bus still, and can hold a clip and be recorded on
        {
            auto e3 = fresh (1);
            auto* a = te::getAudioTracks (*e3)[0];
            put (*a, 300, 0.2f);
            auto* b = rt::createBus (*e3, "Reverb");
            rt::addSend (*a, rt::busNumberOf (*b), false, 0.0f);
            const auto before = levels (engine, *e3, { a, b }, out, { 300, 900 });
            put (*b, 900, 0.1f);
            const auto after = levels (engine, *e3, { a, b }, out, { 300, 900 });
            check (rt::isBus (*b) && near (after[0], before[0], 1e-6) && before[1] < 1e-6 && after[1] > 0.05, "A bus is a bus as before; a clip put on it is heard beside what comes to it");
        }

        // many
        {
            auto e4 = fresh (80);
            auto m = te::getAudioTracks (*e4);
            int made = 0;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 1; i < 80; ++i) if (rt::sendTo (*m[0], *m[i], false, -30.0f) != nullptr) ++made;
            std::set<int> numbers;
            for (int i = 1; i < 80; ++i) numbers.insert (rt::busNumberOf (*m[i]));
            const int most = made;
            check (most >= 32 || ! m[0]->pluginList.canInsertPlugin(), "One track sends to " + juce::String (most) + " others (as many plug-ins as a chain holds), each with a number of its own ("
                   + juce::String ((int) numbers.size()) + "), in " + juce::String (juce::Time::getMillisecondCounterHiRes() - t0, 0) + " ms");
        }
        d.deleteRecursively();
    }
}
