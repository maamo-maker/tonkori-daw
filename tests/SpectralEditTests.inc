// Included by EngineSelfTest.cpp. Spectral editing (group 235): a region changes what is in it and nothing else; outside its time
// every sample is the recording's own; the recording is never touched; Undo, a saved session, and a clip processed since.

#include "spectral/SpectralEdit.h"

namespace spectraltest
{
    namespace sp = tonkori::spectral;
    constexpr double rate = 48000.0;

    /** The level (dB, of a sine) at a frequency, between two moments. */
    inline double level (const juce::AudioBuffer<float>& b, double hz, double from, double to)
    {
        double s = 0, c = 0, w = 0;
        const int a = (int) (from * rate), n = (int) ((to - from) * rate);
        for (int i = 0; i < n; ++i)
        {
            const double h = 0.5 - 0.5 * std::cos (6.283185307179586 * i / n), ph = 6.283185307179586 * hz * i / rate, x = b.getSample (0, a + i) * h;
            s += x * std::sin (ph); c += x * std::cos (ph); w += h;
        }
        return 20.0 * std::log10 (2.0 * std::hypot (s, c) / w + 1.0e-12);
    }

    inline juce::AudioBuffer<float> readAll (const juce::File& f)
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) return {};
        juce::AudioBuffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        return b;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("spectral");
        d.deleteRecursively(); d.createDirectory();
        // six seconds: tones at 300, 1000 and 4000 Hz, a little noise, and a whistle at 2500 Hz from 3.0 to 3.4 s; the second channel its own
        juce::AudioBuffer<float> src (2, (int) (6 * rate));
        juce::Random rnd (7);
        for (int i = 0; i < src.getNumSamples(); ++i)
        {
            const double t = i / rate;
            auto tone = [&] (double hz, double a) { return a * std::sin (6.283185307179586 * hz * t); };
            double x = tone (300, 0.1) + tone (1000, 0.1) + tone (4000, 0.05) + 0.001 * (rnd.nextDouble() - 0.5);
            if (t > 3.0 && t < 3.4) x += tone (2500, 0.2) * juce::jmin (1.0, (t - 3.0) / 0.01, (3.4 - t) / 0.01);
            src.setSample (0, i, (float) x);
            src.setSample (1, i, (float) (tone (500, 0.1) + 0.001 * (rnd.nextDouble() - 0.5)));
        }
        const auto file = d.getChildFile ("take.wav");
        writeWav (file, src, rate, 24);
        const auto before = readAll (file);
        const auto stamp = file.getLastModificationTime();

        juce::AudioFormatManager fm; fm.registerBasicFormats();
        auto rendered = [&] (std::vector<sp::Region> list, int window = 1)
        {
            const auto to = d.getChildFile ("out.wav");
            const auto wrong = sp::render (file, list, window, to, fm, nullptr);
            if (wrong.isNotEmpty()) std::cout << "    " << wrong << std::endl;
            return readAll (to);
        };
        /** The first and last sample that is not the recording's. */
        auto touched = [&] (const juce::AudioBuffer<float>& b, int ch)
        {
            int first = -1, last = -1;
            for (int i = 0; i < b.getNumSamples(); ++i) if (b.getSample (ch, i) != before.getSample (ch, i)) { if (first < 0) first = i; last = i; }
            return std::make_pair (first / rate, last / rate);
        };

        // nothing asked: nothing done
        const auto same = rendered ({});
        bool exact = same.getNumSamples() == before.getNumSamples() && same.getNumChannels() == 2;
        for (int c = 0; exact && c < 2; ++c) for (int i = 0; i < same.getNumSamples(); ++i) exact = exact && same.getSample (c, i) == before.getSample (c, i);
        check (exact, "With no region the file is the recording, sample for sample");

        // a box around 1000 Hz from 1 to 2 s, 40 dB down
        sp::Region box; box.t0 = 1.0; box.t1 = 2.0; box.f0 = 800; box.f1 = 1250; box.gainDb = -40;
        const auto b1 = rendered ({ box });
        const double in = level (b1, 1000, 1.15, 1.85) - level (before, 1000, 1.15, 1.85), n300 = level (b1, 300, 1.15, 1.85) - level (before, 300, 1.15, 1.85),
                     n4000 = level (b1, 4000, 1.15, 1.85) - level (before, 4000, 1.15, 1.85), after = level (b1, 1000, 2.2, 3.0) - level (before, 1000, 2.2, 3.0);
        const auto [f, l] = touched (b1, 0);
        const double reach = box.feather + sp::windowFor (rate, 1) / rate;
        check (std::abs (in + 40.0) < 0.5 && std::abs (n300) < 0.02 && std::abs (n4000) < 0.02 && std::abs (after) < 1.0e-6 && f > 1.0 - reach && l < 2.0 + reach,
               "A box from 800 to 1250 Hz, 40 dB down: 1000 Hz is " + juce::String (in, 2) + " dB, 300 Hz " + juce::String (n300, 3) + " and 4000 Hz " + juce::String (n4000, 3)
               + "; outside " + juce::String (f, 3) + " to " + juce::String (l, 3) + " s every sample is the recording's own");

        // the second channel has nothing there but noise, and keeps its tone
        check ([&] { auto x = juce::AudioBuffer<float> (1, before.getNumSamples()); x.copyFrom (0, 0, b1, 1, 0, x.getNumSamples()); auto y = x; y.copyFrom (0, 0, before, 1, 0, y.getNumSamples()); return std::abs (level (x, 500, 1.15, 1.85) - level (y, 500, 1.15, 1.85)) < 0.02; }(),
               "Each channel is itself: a tone outside the box in the other channel stays");

        // healed: the whistle comes down to what is around it, and what was around it stays
        sp::Region heal; heal.t0 = 2.98; heal.t1 = 3.42; heal.f0 = 2100; heal.f1 = 3000; heal.heal = true;
        const auto b2 = rendered ({ heal });
        const double whistle = level (before, 2500, 3.05, 3.35), left = level (b2, 2500, 3.05, 3.35), around = level (before, 2500, 1.0, 1.3), kept = level (b2, 1000, 3.05, 3.35) - level (before, 1000, 3.05, 3.35);
        check (whistle > -16 && left < -60.0 && std::abs (kept) < 0.05, "Healed: a whistle at " + juce::String (whistle, 1) + " dB is " + juce::String (left, 1) + " dB, down in the noise that is around it (" + juce::String (around, 1)
               + "); the tone beside it is untouched (" + juce::String (kept, 3) + " dB)");

        // a stroke along 4000 Hz takes only what it passes over; harmonics of a box
        sp::Region stroke; stroke.stroke = { { 4.2, 4000 }, { 4.8, 4000 } }; stroke.width = 0.04; stroke.octaves = 0.2; stroke.gainDb = -120; stroke.measure();
        const auto b3 = rendered ({ stroke });
        sp::Region comb; comb.t0 = 5.0; comb.t1 = 5.8; comb.f0 = 920; comb.f1 = 1080; comb.harmonics = 4; comb.gainDb = -120;
        const auto b4 = rendered ({ comb });
        check (level (b3, 4000, 4.3, 4.7) < -65 && std::abs (level (b3, 1000, 4.3, 4.7) - level (before, 1000, 4.3, 4.7)) < 0.02 && level (b4, 1000, 5.15, 5.65) < -65 && level (b4, 4000, 5.15, 5.65) < -65
               && std::abs (level (b4, 300, 5.15, 5.65) - level (before, 300, 5.15, 5.65)) < 0.02, "A stroke takes what it passes over (" + juce::String (level (b3, 4000, 4.3, 4.7), 1) + " dB left of the tone); a box with its harmonics takes 1000 and 4000 Hz and leaves 300");

        // two that overlap; and louder, not only quieter
        sp::Region up; up.t0 = 0.3; up.t1 = 0.9; up.f0 = 200; up.f1 = 450; up.gainDb = 6;
        auto twice = box; twice.gainDb = -20;
        const auto b5 = rendered ({ up, box, twice });
        check (std::abs (level (b5, 300, 0.45, 0.75) - level (before, 300, 0.45, 0.75) - 6.0) < 0.1 && std::abs (level (b5, 1000, 1.15, 1.85) - level (before, 1000, 1.15, 1.85) + 60.0) < 1.5,
               "Louder works as quieter does, and two regions over each other add up");
        check (file.getLastModificationTime() == stamp && [&] { const auto now = readAll (file); for (int i = 0; i < now.getNumSamples(); i += 17) if (now.getSample (0, i) != before.getSample (0, i)) return false; return true; }(), "The recording itself is not touched");

        // in a session: the clip plays its list, Undo and Redo go back and forth, and it is saved
        {
            auto edit = aaftest::freshEdit (engine, d.getChildFile ("song.tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            auto& um = edit->getUndoManager();
            auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("take", file, { { te::TimePosition(), te::TimePosition::fromSeconds (6.0) }, {} }, false);
            auto keeper = std::make_unique<sp::Keeper> (*edit);
            um.beginNewTransaction ("Spectral edit");
            sp::add (*c, box, &um);
            const bool made = keeper->finish (20000);
            const auto first = c->getOriginalFile();
            um.beginNewTransaction ("Spectral edit");
            sp::add (*c, heal, &um);
            keeper->finish (20000);
            const auto second = c->getOriginalFile();
            const auto heard = readAll (second);
            const bool both = level (heard, 1000, 1.15, 1.85) < level (before, 1000, 1.15, 1.85) - 39 && level (heard, 2500, 3.05, 3.35) < -60;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            um.undo(); keeper->finish (20000);
            const bool one = c->getOriginalFile() == first && sp::regions (*c).size() == 1;
            const double quick = juce::Time::getMillisecondCounterHiRes() - t0;
            um.undo(); keeper->finish (20000);
            const bool none = c->getOriginalFile() == file && ! sp::listOf (*c).isValid();
            um.redo(); um.redo(); keeper->finish (20000);
            const bool again = c->getOriginalFile() == second && sp::regions (*c).size() == 2;
            check (made && first != file && first.existsAsFile() && both && one && none && again && quick < 1500.0,
                   juce::String ("A clip plays what its list says; Undo and Redo go through the versions, whose files are found again (") + juce::String (quick, 0) + " ms)"
                   + (made ? "" : " [made]") + (both ? "" : " [both]") + (one ? "" : " [one]") + (none ? "" : " [none]") + (again ? "" : " [again]"));

            // a region switched off, a level changed; every region off is the recording
            um.beginNewTransaction ("Off");
            for (auto t : sp::listOf (*c)) t.setProperty (sp::onProp, false, &um);
            keeper->finish (20000);
            const bool off = c->getOriginalFile() == file;
            um.undo(); keeper->finish (20000);
            check (off && c->getOriginalFile() == second, "Every region switched off is the recording again");

            // saved, its file thrown away, opened: it is made again
            te::EditFileOperations (*edit).save (true, true, false);
            keeper = nullptr;
            second.deleteFile();
            auto back = te::loadEditFromFile (engine, edit->editFileRetriever(), te::Edit::forEditing);
            sp::Keeper k2 (*back);
            k2.finish (20000);
            auto* bc = dynamic_cast<te::AudioClipBase*> (te::getAudioTracks (*back)[0]->getClips()[0]);
            check (bc != nullptr && bc->getOriginalFile() == second && second.existsAsFile() && sp::regions (*bc).size() == 2, "A session opened without the edited files makes them again from the recording and the list");

            // given another file since: the old list says nothing about it, and a new region begins a new list on that file
            const auto processed = d.getChildFile ("processed.wav");
            writeWav (processed, src, rate, 24);
            bc->state.setProperty (te::IDs::source, te::SourceFileReference::findPathFromFile (*back, processed, true), nullptr);
            sp::add (*bc, up, &back->getUndoManager());
            k2.finish (20000);
            check (sp::regions (*bc).size() == 1 && sp::originalOf (*bc) == processed && bc->getOriginalFile() != processed && bc->getOriginalFile() != second, "After a process the next region is made on the processed sound, and nothing is lost of it");
        }

        // a warped clip: the regions lie in the recording, and the warp is made again from what they leave
        {
            namespace tp = tonkori::tempo;
            auto edit = aaftest::freshEdit (engine, d.getChildFile ("warped.tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            auto& um = edit->getUndoManager();
            const auto folder = d.getChildFile ("Warped Audio");
            // half a second in, starting at 10 s in the song
            auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("take", file, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (15.0) }, te::TimeDuration::fromSeconds (0.5) }, false);
            tp::setMarkers (*c, { { 0.5, 0.5 }, { 3.0, 3.5 }, { 5.5, 5.5 } }, &um);
            const bool warped = tp::applyWarp (*c, folder);
            const auto plainWarp = c->getOriginalFile();
            const sp::TimeMap m (*c);
            double back = 0;
            for (double x = 0.6; x < 5.4; x += 0.1) back = juce::jmax (back, std::abs (m.toRecording (m.toSession (x)) - x));
            check (warped && plainWarp != file && sp::whyNot (*c).isEmpty() && std::abs (m.toSession (1.0) - 10.6) < 1e-9 && std::abs (m.toSession (2.0) - 11.8) < 1e-9 && back < 1e-9,
                   "A warped clip: each moment of the recording is found where it plays, and the other way round (1 s plays at " + juce::String (m.toSession (1.0), 3) + ")");
            sp::Keeper keeper (*edit);
            um.beginNewTransaction ("Spectral edit");
            sp::add (*c, box, &um);                                  // 1 to 2 s of the recording: 1.1 to 2.3 s of the warped file
            const bool made = keeper.finish (60000);
            const auto edited = sp::beforeWarp (*c), played = c->getOriginalFile();
            const auto was = readAll (plainWarp), now = readAll (played), rec = readAll (edited);
            const double in = level (now, 1000, 1.3, 2.1) - level (was, 1000, 1.3, 2.1), out = level (now, 1000, 2.6, 3.4) - level (was, 1000, 2.6, 3.4), beside = level (now, 4000, 1.3, 2.1) - level (was, 4000, 1.3, 2.1);
            const double inRecording = level (rec, 1000, 1.15, 1.85) - level (before, 1000, 1.15, 1.85);
            check (made && edited != file && played != plainWarp && played != edited && in < -36.0 && std::abs (out) < 1.0 && std::abs (beside) < 1.5 && std::abs (inRecording + 40.0) < 1.0 && now.getNumSamples() == was.getNumSamples(),
                   "Its spectrum is edited before the warp, and it plays the warp of that: 1 kHz " + juce::String (in, 1) + " dB where the region plays, " + juce::String (out, 2) + " dB after it, 4 kHz " + juce::String (beside, 2) + " dB");
            um.undo(); keeper.finish (60000);
            const bool undone = c->getOriginalFile() == plainWarp && sp::beforeWarp (*c) == file && ! sp::listOf (*c).isValid();
            um.redo(); keeper.finish (60000);
            check (undone && c->getOriginalFile() == played && sp::beforeWarp (*c) == edited, "Undo plays the warp of the recording again, and Redo that of the edited one");
            // warped another way: the region goes with it; and with no warp it is still there
            um.beginNewTransaction ("Warp");
            tp::setMarkers (*c, { { 0.5, 0.5 }, { 3.0, 2.6 }, { 5.5, 5.5 } }, &um);
            const bool other = tp::applyWarp (*c, folder);
            const auto w2 = readAll (c->getOriginalFile());
            const double in2 = level (w2, 1000, 1.05, 1.6), after2 = level (w2, 1000, 2.0, 2.5);
            um.beginNewTransaction ("Clear Warp");
            tp::clearWarp (*c);
            const bool cleared = c->getOriginalFile() == edited && sp::regions (*c).size() == 1;
            check (other && in2 < after2 - 36.0 && cleared, "Warped another way the region goes with it (" + juce::String (in2 - after2, 1) + " dB), and with its warp cleared it is still there");
            // every region off, warped: the warp of the recording
            um.undo();
            um.beginNewTransaction ("Off");
            for (auto x : sp::listOf (*c)) x.setProperty (sp::onProp, false, &um);
            keeper.finish (60000);
            check (sp::beforeWarp (*c) == file && std::abs (level (readAll (c->getOriginalFile()), 1000, 1.05, 1.6) - after2) < 1.0, "Every region switched off, it is the warp of the recording");
        }

        // a reversed clip
        {
            auto edit = aaftest::freshEdit (engine, d.getChildFile ("reversed.tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            auto& um = edit->getUndoManager();
            auto c = te::getAudioTracks (*edit)[0]->insertWaveClip ("take", file, { { te::TimePosition(), te::TimePosition::fromSeconds (6.0) }, {} }, false);
            c->setIsReversed (true);
            const sp::TimeMap m (*c);
            sp::Keeper keeper (*edit);
            um.beginNewTransaction ("Spectral edit");
            sp::add (*c, box, &um);
            const bool made = keeper.finish (20000);
            for (int i = 0; i < 200 && ! c->getPlaybackFile().getFile().existsAsFile(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
            const auto heard = renderEdit (engine, *edit, d.getChildFile ("reversed out.wav"), rate, 6.0);
            const double in = heard.getNumSamples() > 0 ? level (heard, 1000, 4.15, 4.85) : 0.0, out = heard.getNumSamples() > 0 ? level (heard, 1000, 1.15, 1.85) : 0.0;
            check (made && c->getIsReversed() && std::abs (m.toSession (1.0) - 5.0) < 1e-6 && std::abs (m.toRecording (5.0) - 1.0) < 1e-6 && in < out - 38.0 && sp::regions (*c).size() == 1,
                   "A reversed clip: a region at 1 to 2 s of the recording is heard at 4 to 5 s, where it plays (" + juce::String (in - out, 1) + " dB)");
        }

        // the cost: ten minutes of stereo with one region a second long
        {
            const auto longFile = d.getChildFile ("long.wav");
            { juce::AudioBuffer<float> b (2, (int) (120 * rate)); for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, src.getSample (c, i % src.getNumSamples())); writeWav (longFile, b, rate, 24); }
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            const auto wrong = sp::render (longFile, { box }, 1, d.getChildFile ("long out.wav"), fm, nullptr);
            const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
            check (wrong.isEmpty() && ms < 6000, "Two minutes of stereo with one region: " + juce::String (ms, 0) + " ms");
        }
        d.deleteRecursively();
    }
}
