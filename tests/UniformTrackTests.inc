// Included by EngineSelfTest.cpp. One kind of track, any routing (group 238): any track takes the output and the sends of any
// other, beside its own clips; notes go along an output into another track's instrument; loops are refused; a bus is a track shown
// as one; freezing, saving and Undo; sessions with buses are as they were. Rendered, and read from the samples.

#include "engine/Power.h"
#include "model/Consolidate.h"
#include "ui/Console.h"
#include "model/TrackOps.h"

namespace uniformtest
{
    namespace rt = tonkori::routing;
    constexpr double rate = 48000.0;

    inline juce::File tone (const juce::File& dir, double hz, float level)
    {
        // (a file of its own for each: the engine keeps what it has read of one)
        static int number = 0;
        const auto f = dir.getChildFile ("t" + juce::String (juce::roundToInt (hz)) + "-" + juce::String (++number) + ".wav");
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

    /** An instrument that takes time to answer, and says nothing. */
    struct Late : te::Plugin
    {
        explicit Late (te::PluginCreationInfo i) : Plugin (i) {}
        ~Late() override { notifyListenersOfDeletion(); }
        static const char* getPluginName() { return "Late"; }
        static constexpr const char* xmlTypeName = "testlate";
        juce::String getName() const override { return "Late"; }
        juce::String getPluginType() override { return xmlTypeName; }
        juce::String getSelectableDescription() override { return "Late"; }
        BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
        bool isSynth() override { return true; }
        bool takesMidiInput() override { return true; }
        bool producesAudioWhenNoAudioInput() override { return true; }
        double getLatencySeconds() override { return 0.0123; }
        void initialise (const te::PluginInitialisationInfo&) override {}
        void deinitialise() override {}
        void applyToBuffer (const te::PluginRenderContext& c) override { if (c.destBuffer != nullptr) c.destBuffer->clear(); if (c.destBufferDouble != nullptr) c.destBufferDouble->clear(); }
    };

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

        // frozen, with what plays and sends into it, and heard from its file as playback hears it
        {
            namespace fr = freezeroutingtest;
            const juce::Array<te::Track*> three { t[0], t[1], t[2] };
            const auto live = fr::asHeard (*edit, three, d.getChildFile ("live.wav"));
            juce::String said, where;
            float worst = 0.0f;
            bool froze = true;
            for (int which : { 1, 2 })
            {
                const auto o = tonkori::power::applyFreeze (*t[which], true);
                froze = froze && o.error.isEmpty() && tonkori::power::isFrozen (*t[which]) && o.feeders == 1;
                const auto heard = fr::asHeard (*edit, three, d.getChildFile ("frozen" + juce::String (which) + ".wav"));
                worst = juce::jmax (worst, fr::largestDifference (live, heard));
                where << " " << t[which]->getName() << " " << fr::dbfs (fr::largestDifference (live, heard)) << " at " << juce::String (fr::whereTheyPart (live, heard, engine.getDeviceManager().getSampleRate()), 3) << " s";
                tonkori::power::applyFreeze (*t[which], false);
                said << o.error;
            }
            check (froze && worst < fr::nullLimit, "A track that another plays into, or sends to, freezes with it, and is heard as before (" + where.trim() + ")" + (said.isEmpty() ? juce::String() : " [" + said + "]"));
        }

        // frozen by itself, then another plays into it: its file doesn't hold that one, so it is not frozen any more
        {
            auto e10 = fresh (3);
            auto m = te::getAudioTracks (*e10);
            for (int i = 0; i < 3; ++i) { m[i]->setName (juce::String ("Part ") + juce::String (i + 1)); put (*m[i], 300 + 200 * i, 0.1f); }
            tonkori::power::FreezeGuard guard (*e10);
            juce::String who;
            guard.onBusUnfrozen = [&] (const juce::String& a2, const juce::String& b2) { who = a2 + " because of " + b2; };
            tonkori::power::applyFreeze (*m[1], true);
            guard.checkBuses();
            const bool stays = tonkori::power::isFrozen (*m[1]);
            for (auto& x : rt::destinationsFor (*m[0])) if (x.track == m[1]) { rt::setDestination (*m[0], x); break; }
            guard.checkBuses();
            const bool woke = ! tonkori::power::isFrozen (*m[1]);
            tonkori::power::applyFreeze (*m[1], true);                        // with the first in it now
            guard.checkBuses();
            const bool again = tonkori::power::isFrozen (*m[1]);
            const auto first = who; who.clear();
            tonkori::power::applyFreeze (*m[2], true);
            rt::sendTo (*m[0], *m[2]);
            guard.checkBuses();                                               // (the check of every 400 ms, come before the re-freeze that the send asked for: by chance until 30 Dec, on a busy Mac)
            for (int i = 0; i < 20 && tonkori::power::isFrozen (*m[2]) && ! m[2]->state[tonkori::power::freezeWithProp].toString().contains (m[0]->itemID.toString()); ++i)
            { juce::MessageManager::getInstance()->runDispatchLoopUntil (50); guard.checkBuses(); }
            // frozen again, with the send in its file. (Part 2 wakes: the first, which plays into it, has a send more now)
            const bool sentTo = tonkori::power::isFrozen (*m[2]) && m[2]->state[tonkori::power::freezeWithProp].toString().contains (m[0]->itemID.toString());
            check (stays && woke && first == "Part 2 because of Part 1" && again && sentTo && ! who.startsWith ("Part 3"), "A frozen track that another begins to play or send into does not lose it: " + first + (sentTo ? "" : "; Part 3 is not frozen with the send in its file") + (who.startsWith ("Part 3") ? "; and unfrozen, not frozen again: " + who : juce::String()));
        }

        // rendered by themselves: a track that plays into another, and one that others play into
        {
            const auto first = levels (engine, *edit, { t[0] }, out, { 300, 700 });
            check (near (first[0], unit, 0.001), "A track that plays into another, rendered by itself (a stem, a commit, a clip to consolidate), is heard: " + juce::String (first[0], 3) + " for " + juce::String (unit, 3));
            juce::Array<te::Track*> alone2 { t[1] }, alone3 { t[2] };
            std::vector<double> second, third;
            { const tonkori::power::WithFeeders w (alone2); second = levels (engine, *edit, alone2, out, { 300, 700, 1100 }); }
            { const tonkori::power::WithFeeders w (alone3); third = levels (engine, *edit, alone3, out, { 300, 700, 1100 }); }
            check (near (second[0], both[0]) && near (second[1], both[1]) && second[2] < 1e-5 && near (third[0], unit * juce::Decibels::decibelsToGain (-12.0), 0.002) && near (third[2], sent[2]) && third[1] < 1e-5
                       && t[0]->getOutput().getDestinationTrack() == t[1],
                   "The stem of a track that others go into is what comes out of it: its own clip and theirs, once (" + juce::String (second[0], 3) + ", " + juce::String (second[1], 3) + "; " + juce::String (third[0], 3) + ", " + juce::String (third[2], 3) + "), and their outputs are as they were");
        }
        // the stems of what plays to the master add up to the mix, whatever goes where: outputs, sends, a group, a key
        {
            auto e5 = fresh (5);
            auto m = te::getAudioTracks (*e5);
            const double hz[] = { 200, 330, 470, 610, 790 };
            for (int i = 0; i < 5; ++i) put (*m[i], hz[i], 0.1f);
            auto into = [&] (te::AudioTrack& a2, te::AudioTrack& b2) { for (auto& x : rt::destinationsFor (a2)) if (x.track == &b2) { rt::setDestination (a2, x); return true; } return false; };
            auto* bus = rt::createBus (*e5, "Hall");
            bool made = into (*m[0], *m[1]) && into (*m[1], *m[2]) && rt::sendTo (*m[3], *m[1], false, -6.0f) != nullptr && rt::addSend (*m[2], rt::busNumberOf (*bus), true, -9.0f) != nullptr;
            // the third is ducked by the fifth
            auto comp = e5->getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {});
            m[2]->pluginList.insertPlugin (comp, 0, nullptr);
            if (auto* c = dynamic_cast<te::CompressorPlugin*> (comp.get())) { c->useSidechainTrigger = true; c->thresholdGain.parameter->setParameter (0.02f, juce::sendNotificationSync); c->ratio.parameter->setParameter (0.1f, juce::sendNotificationSync); }
            comp->setSidechainSourceID (m[4]->itemID);
            auto audio = [&] (juce::Array<te::Track*> tracks, const char* n)
            {
                te::Renderer::Parameters p (*e5);
                p.tracksToDo = te::toBitSet (tracks);
                p.destFile = d.getChildFile (n);
                p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
                p.bitDepth = 32; p.sampleRateForAudio = rate; p.blockSizeForAudio = 512;
                p.time = { te::TimePosition(), te::TimePosition::fromSeconds (2.0) };
                p.canRenderInMono = false; p.checkNodesForAudio = false;
                p.destFile.deleteFile();
                const auto f = te::Renderer::renderToFile (n, p);
                double r = 0;
                return readAll (f, r);
            };
            const auto mix = audio (te::getAllTracks (*e5), "mix.wav");
            juce::AudioBuffer<float> sum (mix.getNumChannels(), mix.getNumSamples());
            sum.clear();
            const auto heads = rt::playingToTheMaster (*e5);
            juce::StringArray names;
            for (auto* h : heads)
            {
                juce::Array<te::Track*> one { h };
                const tonkori::power::WithFeeders w (one);
                const auto b = audio (one, "one.wav");
                for (int c = 0; c < juce::jmin (sum.getNumChannels(), b.getNumChannels()); ++c) sum.addFrom (c, 0, b, c, 0, juce::jmin (sum.getNumSamples(), b.getNumSamples()));
                names.add (h->getName());
            }
            const float off = freezeroutingtest::largestDifference (mix, sum);
            check (made && heads.size() == 4 && off < 1.0e-5f && freezeroutingtest::rmsDb (mix) > -40.0,
                   "The stems of what plays to the master (" + juce::String (heads.size()) + " of " + juce::String (te::getAudioTracks (*e5).size()) + ") add up to the mix, through outputs, sends and a side-chain (" + freezeroutingtest::dbfs (off) + ")");
        }
        // consolidated: the clip's sound, wherever the track plays, muted or not
        {
            namespace co = tonkori::consolidate;
            juce::String why;
            auto whole = [&] (te::AudioTrack& tr) { juce::Array<te::Clip*> c; for (auto* x : tr.getClips()) c.add (x); return co::renderFile (tr, c, { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, rate, d.getChildFile ("con.wav")); };
            auto peak = [&] (const juce::File& f)
            {
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                if (r == nullptr) return 0.0f;
                juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&b, 0, b.getNumSamples(), 0, true, true);
                return b.getMagnitude (0, b.getNumSamples());
            };
            const float routed = peak (whole (*t[0]));
            const float plain = peak (whole (*t[1]));
            t[0]->setMute (true);
            const float muted = peak (whole (*t[0]));
            t[0]->setMute (false);
            t[3]->setSolo (true);
            const float underSolo = peak (whole (*t[0]));
            t[3]->setSolo (false);
            t[1]->setMute (true);                                       // what it plays into
            const float intoMuted = peak (whole (*t[0]));
            t[1]->setMute (false);
            check (routed > 0.19f && plain > 0.19f && muted > 0.19f && underSolo > 0.19f && intoMuted > 0.19f, "Consolidating a clip keeps its sound whatever the track plays into, muted or under another's solo ("
                       + juce::String (routed, 2) + ", " + juce::String (plain, 2) + ", " + juce::String (muted, 2) + ", " + juce::String (underSolo, 2) + ", " + juce::String (intoMuted, 2) + ")");

            // a track rendered for what is on it, muted, with one that plays into it (heard) and one that sends to it but is muted (not)
            auto e9 = fresh (3);
            auto m = te::getAudioTracks (*e9);
            put (*m[0], 300, 0.1f); put (*m[1], 500, 0.1f); put (*m[2], 700, 0.1f);
            for (auto& x : rt::destinationsFor (*m[1])) if (x.track == m[0]) { rt::setDestination (*m[1], x); break; }
            rt::sendTo (*m[2], *m[0]);
            m[0]->setMute (true); m[2]->setMute (true);
            double r9 = 0;
            const auto f9 = tonkori::ai::renderDirect (*e9, { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, { m[0] }, d.getChildFile ("muted.wav"));
            const auto b9 = readAll (f9, r9);
            auto at = [&] (double hz) { double s = 0, c = 0; const int n = (int) r9; for (int i = 0; i < n && n / 2 + i < b9.getNumSamples(); ++i) { const double ph = 6.283185307179586 * hz * i / r9, x = b9.getSample (0, n / 2 + i); s += x * std::sin (ph); c += x * std::cos (ph); } return n > 0 ? 2.0 * std::hypot (s, c) / n : 0.0; };
            check (near (at (300), 0.1) && near (at (500), 0.1) && at (700) < 1e-5, "A muted track measured or committed: its clip and what plays into it are there, a muted one that sends to it is not (" + juce::String (at (300), 3) + ", " + juce::String (at (500), 3) + ", " + juce::String (at (700), 3) + ")");
        }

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

        // an instrument of the kind the plug-ins are: it leaves the audio on its track alone, on both sides and to the sample
        {
            auto e6 = fresh (2);
            auto m = te::getAudioTracks (*e6);
            put (*m[0], 500, 0.2f); put (*m[1], 500, 0.2f);
            auto inst = tonkori::console::makeProcessor (*e6, "inst.quintile");
            if (inst != nullptr) m[1]->pluginList.insertPlugin (inst, 0, nullptr);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            const juce::Array<te::Track*> plain { m[0] }, withInst { m[1] };
            const auto a2 = freezeroutingtest::asHeard (*e6, plain, d.getChildFile ("plain.wav"));
            const auto b2 = freezeroutingtest::asHeard (*e6, withInst, d.getChildFile ("inst.wav"));
            const float right = b2.getNumChannels() > 1 ? b2.getMagnitude (1, 0, b2.getNumSamples()) : 0.0f;
            check (inst != nullptr && freezeroutingtest::largestDifference (a2, b2) < 1.0e-5f && right > 0.1f, "Audio on the track of an instrument that takes none is heard beside it, to the sample, on both sides (" + freezeroutingtest::dbfs (freezeroutingtest::largestDifference (a2, b2)) + ", right " + juce::String (right, 3) + ")");
        }

        // one that takes time: the audio beside it waits for it, and the session lines both up with everything else
        {
            engine.getPluginManager().createBuiltInType<Late>();
            auto e11 = fresh (3);
            auto m = te::getAudioTracks (*e11);
            put (*m[0], 500, 0.2f); put (*m[1], 500, -0.2f);           // one the other's opposite: together, in time, they are silence
            auto late = e11->getPluginCache().createNewPlugin (Late::xmlTypeName, {});
            if (late != nullptr) m[1]->pluginList.insertPlugin (late, 0, nullptr);
            const auto a3 = freezeroutingtest::asHeard (*e11, { m[1] }, d.getChildFile ("late.wav"));
            const auto b3 = freezeroutingtest::asHeard (*e11, { m[0], m[1] }, d.getChildFile ("both.wav"));
            check (late != nullptr && freezeroutingtest::peakOf (a3) > 0.19f && freezeroutingtest::peakOf (b3) < 1.0e-5f, "Beside an instrument that takes 12.3 ms, the audio is in time with the other tracks, to the sample (it nulls against another track to "
                   + freezeroutingtest::dbfs (freezeroutingtest::peakOf (b3)) + ")");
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

        // a bus deleted leaves its sends pointing at its number: the next bus takes another; a send goes by the name its track has now
        {
            auto e7 = fresh (1);
            auto* a = te::getAudioTracks (*e7)[0];
            put (*a, 300, 0.2f);
            auto* old = rt::createBus (*e7, "Old");
            const int was = rt::busNumberOf (*old);
            auto* s7 = rt::addSend (*a, was, false);
            const rt::BusNames names (*e7);
            e7->getUndoManager().beginNewTransaction();
            old->setName ("Older");
            bool named = s7 != nullptr && s7->getBusName() == "Older";
            e7->getUndoManager().undo();
            named = named && s7->getBusName() == "Old";
            e7->deleteTrack (old);
            auto* fresh7 = rt::createBus (*e7, "New");
            const auto heard = levels (engine, *e7, { fresh7 }, out, { 300 });
            check (named && fresh7 != nullptr && rt::busNumberOf (*fresh7) != was && heard[0] < 1e-6, "A new bus does not hear the sends of one that was deleted; a send goes by the name its bus has now");
        }

        // a track that takes sends, copied: what is sent to the one is not sent to its copy too
        {
            auto e8 = fresh (2);
            auto m = te::getAudioTracks (*e8);
            m[1]->setName ("Takes");
            rt::sendTo (*m[0], *m[1]);
            auto copy = tonkori::trackops::duplicate (*m[1], {});
            check (copy != nullptr && rt::receives (*m[1]) && ! rt::receives (*copy) && ! copy->state.hasProperty (rt::asTrackProp), "The copy of a track that takes sends takes none until it is sent to");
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
