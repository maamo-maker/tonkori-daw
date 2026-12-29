// Build 49: polyphonic notes (Tonkori Notes grown toward RipX), and stem separation helpers.

#include "../src/notes/Poly.h"
#include "../src/stems/Separator.h"
#include "../src/stems/SeparateStems.h"      // separateClip (Build 70: not-a-number refusal)
#include "../src/model/TrackOps.h"
#include "../src/model/TrackSafe.h"
#include "../src/model/BatchRename.h"
#include "../src/model/StemPoly.h"
#include "../src/engine/LiveMeasure.h"
#include "../src/model/SoloModes.h"
#include "../src/model/Scrub.h"
#include "../src/model/AutoModes.h"
#include "../src/model/LinkGroups.h"
#include "../src/engine/RenderReady.h"
#include "../src/model/Library.h"
#include "../src/model/ClipGroups.h"
#include "../src/model/ClipList.h"
#include "../src/model/Presets.h"
#include "../src/model/BeatDetective.h"
#include "../src/model/AutoSnapshots.h"
#include "../src/engine/MultiExport.h"
#include "../src/engine/LinkSync.h"
#include "LinkPeer.h"
#include "../src/model/SpotCompute.h"
#include "../src/ui/GenericPluginEditor.h"
#include "../src/ui/PluginMenu.h"

namespace polytest
{
    namespace pl = tonkori::notes::poly;

    /** Level (dB) of a frequency over [t0, t1] s, by a Hann-windowed single-bin DFT. */
    inline double levelAt (const juce::AudioBuffer<float>& b, double fs, double hz, double t0, double t1)
    {
        const int i0 = (int) (t0 * fs), i1 = juce::jmin (b.getNumSamples(), (int) (t1 * fs));
        double re = 0, im = 0, wsum = 0;
        for (int i = i0; i < i1; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::twoPi * (i - i0) / (double) (i1 - i0));
            double x = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch) x += b.getSample (ch, i);
            x /= b.getNumChannels();
            const double ph = juce::MathConstants<double>::twoPi * hz * i / fs;
            re += w * x * std::cos (ph); im += w * x * std::sin (ph);
            wsum += w;
        }
        return 20.0 * std::log10 (2.0 * std::hypot (re, im) / wsum + 1e-12);
    }

    /** A C major chord (C4 E4 G4), ten harmonics each, from 0.1 s to 1.9 s, with a faint noise floor. */
    inline juce::AudioBuffer<float> chord (double fs)
    {
        const int n = (int) (2.0 * fs);
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        juce::Random r (5);
        const double f[] = { 261.6256, 329.6276, 391.9954 };
        for (int i = 0; i < n; ++i)
        {
            const double t = i / fs;
            double v = 0;
            if (t > 0.1 && t < 1.9)
            {
                const double env = juce::jmin (1.0, (t - 0.1) / 0.01) * juce::jmin (1.0, (1.9 - t) / 0.05) * (1.0 - 0.2 * (t - 0.1));
                for (int k = 0; k < 3; ++k)
                    for (int h = 1; h <= 10; ++h)
                        v += env * 0.08 / h * std::sin (juce::MathConstants<double>::twoPi * f[k] * h * t + k * 0.7 + h * 0.3);
            }
            v += (r.nextDouble() - 0.5) * 2.0e-4;
            b.setSample (0, i, (float) v);
            b.setSample (1, i, (float) v);
        }
        return b;
    }

    inline void tests()
    {
        const double fs = 48000.0;
        const auto src = chord (fs);
        auto mono = pl::monoOf (src);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto a = pl::analyse (mono.data(), (juce::int64) mono.size(), fs);
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        juce::StringArray found;
        for (auto& n : a.notes) found.add (tonkori::notes::noteName (n.pitch));
        check (found.joinIntoString (" ") == "C4 E4 G4", "Poly notes: the three notes of a C major chord are found (" + found.joinIntoString (" ") + ", "
                                                         + juce::String ((int) ms) + " ms for 2 s)");
        if (a.notes.size() != 3) return;
        // their fundamentals followed within a few cents
        bool steady = true;
        const double want[] = { 261.6256, 329.6276, 391.9954 };
        for (size_t i = 0; i < 3; ++i)
        {
            std::vector<float> f (a.notes[i].f0.begin(), a.notes[i].f0.end());
            std::nth_element (f.begin(), f.begin() + (long) f.size() / 2, f.end());
            steady = steady && std::abs (1200.0 * std::log2 (f[f.size() / 2] / want[i])) < 5.0;
        }
        check (steady, "Poly notes: each note's fundamental is followed within 5 cents");

        auto out = src;
        pl::render (out, a);
        bool same = true;
        for (int ch = 0; ch < 2; ++ch)
            same = same && std::memcmp (out.getReadPointer (ch), src.getReadPointer (ch), sizeof (float) * (size_t) src.getNumSamples()) == 0;
        check (same, "Poly notes: with nothing edited, the audio comes out bit for bit");

        auto lv = [&] (const juce::AudioBuffer<float>& b, double hz) { return levelAt (b, fs, hz, 0.6, 1.4); };
        const double C = lv (src, want[0]), E = lv (src, want[1]), G = lv (src, want[2]);

        {   // mute E: it goes; C and G stay
            auto e = a; e.notes[1].muted = true;
            auto o = src; pl::render (o, e);
            const double dE = lv (o, want[1]) - E, dC = lv (o, want[0]) - C, dG = lv (o, want[2]) - G;
            check (dE < -20.0 && std::abs (dC) < 1.0 && std::abs (dG) < 1.0,
                   "Poly notes: mute E inside the chord: E falls " + juce::String (-dE, 1) + " dB; C and G move " + juce::String (dC, 2) + " and " + juce::String (dG, 2) + " dB");
        }
        {   // E up a semitone to F: F sounds where E was, as loud; E is gone; C and G stay
            auto e = a; e.notes[1].shift = 1.0;
            auto o = src; pl::render (o, e);
            const double F = lv (o, 349.2282), dE = lv (o, want[1]) - E, dC = lv (o, want[0]) - C, dG = lv (o, want[2]) - G;
            check (std::abs (F - E) < 3.0 && dE < -20.0 && std::abs (dC) < 1.0 && std::abs (dG) < 1.0,
                   "Poly notes: E moved up to F inside the chord: F at " + juce::String (F - E, 1) + " dB of E's level, E falls " + juce::String (-dE, 1)
                   + " dB, C and G move " + juce::String (dC, 2) + " and " + juce::String (dG, 2) + " dB");
        }
        {   // G 6 dB down
            auto e = a; e.notes[2].gainDb = -6.0f;
            auto o = src; pl::render (o, e);
            const double dG = lv (o, want[2]) - G, dC = lv (o, want[0]) - C;
            check (std::abs (dG + 6.0) < 1.0 && std::abs (dC) < 1.0, "Poly notes: G 6 dB down inside the chord: " + juce::String (dG, 2) + " dB (C " + juce::String (dC, 2) + " dB)");
        }
        {   // C's second harmonic 12 dB down: its colour changes, its fundamental does not
            auto e = a; e.notes[0].harmDb[1] = -12.0f;
            auto o = src; pl::render (o, e);
            const double d2 = lv (o, want[0] * 2) - lv (src, want[0] * 2), d1 = lv (o, want[0]) - C;
            check (std::abs (d2 + 12.0) < 2.0 && std::abs (d1) < 1.0,
                   "Poly notes: C's 2nd harmonic 12 dB down: " + juce::String (d2, 2) + " dB; its fundamental " + juce::String (d1, 2) + " dB");
        }
        {   // outside the edited note, bit for bit (the noise before the chord starts)
            auto e = a; e.notes[1].gainDb = -6.0f;
            auto o = src; pl::render (o, e);
            const int before = (int) (0.02 * fs);
            check (std::memcmp (o.getReadPointer (0), src.getReadPointer (0), sizeof (float) * (size_t) before) == 0,
                   "Poly notes: where no edited note sounds, the audio is untouched, bit for bit");
        }
    }
}

namespace polyaratest
{
    /** The plug-in's polyphonic mode, through ARA in the engine: a C major chord on a clip, E muted inside it
        (TONKORI_NOTES_TEST_POLY_MUTE): E goes, C and G stay. */
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
       #if TRACKTION_ENABLE_ARA
        const auto file = findNotesPlugin();
        if (! file.exists()) { std::cout << "        (plug-in not built here)" << std::endl; return; }
        juce::VST3PluginFormat vst3;
        juce::OwnedArray<juce::PluginDescription> types;
        vst3.findAllTypesForFile (types, file.getFullPathName());
        if (types.isEmpty()) { check (false, "Notes plug-in (every voice): loads"); return; }
        engine.getPluginManager().knownPluginList.addType (*types[0]);
        const double fs = 48000.0;
        const auto chordBuf = polytest::chord (fs);
        auto src = dir.getChildFile ("poly_ara_src.wav");
        writeWav (src, chordBuf, fs, 32);
        auto edit = newEdit (engine, dir, "poly_ara", 1);
        auto* track = te::getAudioTracks (*edit)[0];
        auto clip = track->insertWaveClip ("chord", src, { { 0_tp, te::TimePosition::fromSeconds (2.0) } }, false);
        if (clip == nullptr) { check (false, "Notes plug-in (every voice): clip"); return; }
        clip->araPluginDescription = *types[0];
        clip->setTimeStretchMode (te::TimeStretcher::ara);
        setenv ("TONKORI_NOTES_TEST_POLY_MUTE", "64", 1);
        const bool ok = clip->setupARA (true);
        for (int i = 0; i < 80; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);     // analyses and the render
        unsetenv ("TONKORI_NOTES_TEST_POLY_MUTE");
        check (ok && clip->isUsingARA(), "Notes plug-in (every voice): the engine opens the chord in Tonkori Notes");
        auto out = renderEdit (engine, *edit, dir.getChildFile ("poly_ara_out.wav"), fs, 2.0);
        auto lv = [&] (const juce::AudioBuffer<float>& b, double hz) { return polytest::levelAt (b, fs, hz, 0.6, 1.4); };
        const double dE = lv (out, 329.6276) - lv (chordBuf, 329.6276), dC = lv (out, 261.6256) - lv (chordBuf, 261.6256), dG = lv (out, 391.9954) - lv (chordBuf, 391.9954);
        // Optional: the editor on screen in its polyphonic view (TONKORI_NOTES_SHOW_EDITOR=seconds), for a picture taken from outside
        if (const int secs = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOTES_SHOW_EDITOR", {}).getIntValue(); secs > 0)
            if (auto proxy = clip->getARAProxy())
                if (auto* ep = proxy->getPlugin())
                    if (auto* inst = ep->getAudioPluginInstance())
                        if (auto* ed = inst->createEditorIfNeeded())
                        {
                            juce::DocumentWindow w ("Tonkori Notes", juce::Colours::black, juce::DocumentWindow::closeButton);
                            w.setUsingNativeTitleBar (false);
                            w.setContentNonOwned (ed, true);
                            w.setTopLeftPosition (0, 0);
                            w.setVisible (true);
                            juce::MessageManager::getInstance()->runDispatchLoopUntil (secs * 1000);
                            w.clearContentComponent();
                            delete ed;
                        }
        check (dE < -20.0 && std::abs (dC) < 1.0 && std::abs (dG) < 1.0,
               "Notes plug-in (every voice): E muted inside the chord plays back without it (E " + juce::String (dE, 1) + " dB, C " + juce::String (dC, 2)
               + " dB, G " + juce::String (dG, 2) + " dB)");
       #else
        juce::ignoreUnused (engine, dir);
       #endif
    }
}

// Build 49: Cancel during stem separation. A chunk runs for minutes on a slow machine, and the first Cancel was heard
// only between chunks: the progress window's thread was then ended by force after 10 s, which ends the app.
namespace stemcanceltest
{
    inline void tests()
    {
        namespace st = tonkori::stems;
        // Build 70: samples that are not numbers in the clip make stems that are not numbers, which would wreck the mix
        // and write noise as MIDI: nothing is separated, and the reason is said (this needs no model)
        {
            juce::AudioBuffer<float> audio (2, 4800);
            audio.clear();
            audio.setSample (0, 100, std::numeric_limits<float>::quiet_NaN());
            audio.setSample (1, 200, std::numeric_limits<float>::infinity());
            st::SeparateOptions o;
            o.toMidi = true;
            const auto s = st::separateClip (tonkori::a2m::ClipStream::of (audio, 48000.0), o, st::modelFolder(), juce::File::getSpecialLocation (juce::File::tempDirectory), {});
            check (s.error.contains ("2 samples that are not numbers") && s.files.empty() && s.midi.empty(),
                   "Separate Stems: a clip with samples that are not numbers is not separated, and says why (" + s.error + ")");
            juce::AudioBuffer<float> fine (2, 64);
            fine.clear();
            check (st::nonFinite (fine) == 0 && st::nonFinite (audio) == 2, "Separate Stems: samples that are not numbers are counted");
        }
        if (! st::modelsPresent (st::Quality::fast))
        {
            std::cout << "  (no stem models here: the Cancel check needs them; TONKORI_DEMUCS_MODELS points to a folder)" << std::endl;
            return;
        }
        // Build 70: silence separates into silence. The model divides the audio by its spread, and silence has none:
        // every stem came out as samples that are not numbers. Two seconds of silence, then the chord after fourteen
        // seconds of silence (the separator's first stretch, 14 s, holds nothing)
        {
            juce::AudioBuffer<float> quiet (2, (int) (2.0 * 44100.0));
            quiet.clear();
            auto r = st::separate (quiet, 44100.0, st::Quality::fast, st::modelFolder());
            int bad = 0;
            float peak = 0.0f;
            for (auto& a : r.audio) { bad += st::nonFinite (a); peak = juce::jmax (peak, a.getMagnitude (0, a.getNumSamples())); }
            check (r.error.isEmpty() && r.audio.size() == (size_t) r.names.size() && bad == 0 && peak == 0.0f,
                   "Separate Stems: silence separates into silent stems, numbers all (" + juce::String (bad) + " samples not numbers, peak "
                   + juce::String (peak) + (r.error.isNotEmpty() ? ", " + r.error : juce::String()) + ")");
            const auto one = polytest::chord (44100.0);
            juce::AudioBuffer<float> late (2, (int) (14.0 * 44100.0) + one.getNumSamples());
            late.clear();
            for (int ch = 0; ch < 2; ++ch) late.copyFrom (ch, (int) (14.0 * 44100.0), one, juce::jmin (ch, one.getNumChannels() - 1), 0, one.getNumSamples());
            auto r2 = st::separate (late, 44100.0, st::Quality::fast, st::modelFolder(), {}, 2);
            int bad2 = 0;
            double inChord = 0;
            for (auto& a : r2.audio)
            {
                bad2 += st::nonFinite (a);
                for (int ch = 0; ch < a.getNumChannels(); ++ch)
                    for (int i = (int) (14.0 * 44100.0); i < a.getNumSamples(); ++i) inChord += (double) a.getSample (ch, i) * a.getSample (ch, i);
            }
            check (r2.error.isEmpty() && bad2 == 0 && inChord > 0.0,
                   "Separate Stems: fourteen seconds of silence before a chord: numbers all, and the chord in the stems ("
                   + juce::String (bad2) + " samples not numbers)");
        }
        // 30 s of the chord, so that every worker is deep inside the model when Cancel comes
        const double fs = 44100.0;
        const auto one = polytest::chord (fs);
        juce::AudioBuffer<float> b (2, one.getNumSamples() * 15);
        for (int k = 0; k < 15; ++k)
            for (int ch = 0; ch < 2; ++ch) b.copyFrom (ch, k * one.getNumSamples(), one, ch, 0, one.getNumSamples());
        const auto ms = [] { return juce::Time::getMillisecondCounterHiRes(); };
        const double t0 = ms();
        double pressed = -1.0;
        auto r = st::separate (b, fs, st::Quality::fast, st::modelFolder(), [&] (double)
        {
            if (pressed < 0 && ms() - t0 > 3000.0) pressed = ms();     // Cancel, 3 s in (the model is loaded and running)
            return pressed < 0;
        });
        const double after = pressed > 0 ? (ms() - pressed) / 1000.0 : -1.0;
        // a layer of the model can take several seconds on a busy machine (main's build 56 waited 5.5 s for one): the
        // separation no longer waits for it, and the workers stop at their next layer on their own
        check (r.cancelled && pressed > 0 && after < 0.5,
               "Separate Stems: a Cancel while the model runs returns in " + juce::String (after, 2) + " s (under 0.5 s: it no longer waits for a layer to end)");
        check (r.audio.empty(), "Separate Stems: a cancelled separation returns no stems");
    }
}

// Build 50, rows 1 and 11: track comments, Duplicate Tracks with options, the Missing Plug-ins report.
namespace trackopstest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace ops = tonkori::trackops;
        const auto file = dir.getChildFile ("trackops.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];
        t->setName ("Vox");
        auto& um = edit->getUndoManager();

        // comment: edit, undo, redo, save, reopen
        um.beginNewTransaction ("Track comment");
        ops::setComment (*t, "  double the chorus  ", &um);
        const bool set = ops::comment (*t) == "double the chorus";
        um.undo();
        const bool undone = ops::comment (*t).isEmpty();
        um.redo();
        const bool redone = ops::comment (*t) == "double the chorus";
        te::EditFileOperations (*edit).writeToFile (file, false);
        auto again = te::loadEditFromFile (engine, file);
        const bool reopened = again != nullptr && ops::comment (*te::getAudioTracks (*again)[0]) == "double the chorus";
        check (set && undone && redone && reopened, juce::String ("Track comment: right after the edit, Undo, Redo, save and reopen (")
                                                    + (set ? "set " : "NOT set ") + (undone ? "undone " : "NOT undone ") + (redone ? "redone " : "NOT redone ")
                                                    + (reopened ? "reopened)" : "NOT reopened)"));

        // duplicate: a clip with warp markers; defaults copy everything (as before), each option changes what it names
        const auto wav = dir.getChildFile ("trackops.wav");
        {
            juce::AudioBuffer<float> b (1, 48000);
            for (int i = 0; i < 48000; ++i) b.setSample (0, i, 0.2f * std::sin (0.05f * (float) i));
            juce::WavAudioFormat fmt;
            wav.deleteFile();
            if (auto os = wav.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)); w != nullptr)
                { os.release(); w->writeFromAudioSampleBuffer (b, 0, 48000); }
        }
        auto clip = t->insertWaveClip ("take", wav, { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        tonkori::tempo::setMarkers (*clip, { { 0.25, 0.30 }, { 0.5, 0.5 } }, nullptr);
        um.beginNewTransaction ("Duplicate track");
        auto full = ops::duplicate (*t, {});
        auto* fc = full != nullptr ? dynamic_cast<te::AudioClipBase*> (dynamic_cast<te::AudioTrack*> (full.get())->getClips().getFirst()) : nullptr;
        check (full != nullptr && full->getName() == "Vox copy" && ops::comment (*full) == "double the chorus"
                 && fc != nullptr && tonkori::tempo::markers (*fc).size() == 2 && te::getAudioTracks (*edit)[1] == full.get(),
               "Duplicate track, every option on: the copy sits under the track with its name, comment, clip and warp markers (today's behaviour)");
        ops::DuplicateOptions o;
        o.comments = false; o.warp = false;
        auto bare = ops::duplicate (*t, o);
        auto* bc = bare != nullptr ? dynamic_cast<te::AudioClipBase*> (dynamic_cast<te::AudioTrack*> (bare.get())->getClips().getFirst()) : nullptr;
        check (bare != nullptr && ops::comment (*bare).isEmpty() && bc != nullptr && tonkori::tempo::markers (*bc).empty()
                 && tonkori::tempo::markers (*clip).size() == 2 && ops::comment (*t) == "double the chorus",
               "Duplicate track without comment and warp: the copy has neither; the original keeps both");
        ops::DuplicateOptions noAra;
        noAra.ara = false;
        clip->setTimeStretchMode (te::TimeStretcher::ara);
        auto plain = ops::duplicate (*t, noAra);
        auto* pc = plain != nullptr ? dynamic_cast<te::AudioClipBase*> (dynamic_cast<te::AudioTrack*> (plain.get())->getClips().getFirst()) : nullptr;
        check (pc != nullptr && ! pc->isUsingARA() && clip->isUsingARA(), "Duplicate track without ARA: the copy's clip has no ARA editor; the original's stays");
        um.undo();
        check (te::getAudioTracks (*edit).size() == 1, "Duplicate track: one Undo removes the copies made in the step");

        // Tab to Transient (row 5): ten presses land on the ten markers the warp detector places
        {
            const auto clicks = dir.getChildFile ("trackops-clicks.wav");
            juce::AudioBuffer<float> b (1, 48000 * 6);
            b.clear();
            for (int k = 0; k < 10; ++k)
                for (int i = 0; i < 2400; ++i)
                    b.setSample (0, (int) (48000 * (0.5 + 0.5 * k)) + i, 0.8f * std::exp (-(float) i / 300.0f) * std::sin (0.2f * (float) i));
            juce::WavAudioFormat fmt;
            clicks.deleteFile();
            if (auto os = clicks.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)); w != nullptr)
                { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            edit->ensureNumberOfAudioTracks (2);
            auto* t2 = te::getAudioTracks (*edit)[1];
            auto c2 = t2->insertWaveClip ("clicks", clicks, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (16.0) }, {} }, false);
            const auto attacks = tonkori::tempo::attackTimes (*c2);
            tonkori::tempo::addMarkersAtTransients (*c2);
            const auto marks = tonkori::tempo::markers (*c2);
            bool same = attacks.size() == 10 && marks.size() == 10;
            double cursor = 10.0, worst = 0;
            for (size_t k = 0; same && k < 10; ++k)
            {
                auto next = tonkori::tempo::attackFrom (attacks, cursor, true);
                same = next.has_value();
                if (! same) break;
                cursor = *next;
                worst = juce::jmax (worst, std::abs (cursor - (10.0 + marks[k].source)));
            }
            check (same && worst < 1.0e-6 && ! tonkori::tempo::attackFrom (attacks, cursor, true).has_value(),
                   "Tab to Transient: ten presses land on the ten markers the detector places, then there is no eleventh ("
                   + juce::String ((int) attacks.size()) + " attacks, " + juce::String ((int) marks.size()) + " markers, worst " + juce::String (worst * 1000.0, 3) + " ms)");
            auto back = tonkori::tempo::attackFrom (attacks, cursor, false);
            check (back.has_value() && attacks.size() == 10 && std::abs (*back - attacks[8]) < 1.0e-9, "Tab to Transient: the previous attack from the last is the ninth");
            edit->deleteTrack (t2);
        }

        // the report: a plug-in this machine does not have
        juce::PluginDescription d;
        d.name = "Nowhere Verb"; d.manufacturerName = "Nobody Audio"; d.pluginFormatName = "VST3";
        d.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/Nowhere Verb.vst3"; d.uniqueId = 0x4e6f7768;
        if (auto p = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d)) t->pluginList.insertPlugin (p, 0, nullptr);
        const auto missing = ops::missingPlugins (*edit);
        const auto text = ops::missingReport (missing, "Song");
        check (missing.size() == 1 && text.contains ("Vox, insert 1: Nowhere Verb (Nobody Audio, VST3)"),
               "Missing Plug-ins report: an unfound plug-in is listed by track and insert, as plain text (" + juce::String ((int) missing.size()) + " found: " + text.fromFirstOccurrenceOf ("\n\n", false, false).upToFirstOccurrenceOf ("\n", false, false) + ")");
        check (ops::missingReport ({}, "Song").contains ("Every plug-in"), "Missing Plug-ins report: says so when nothing is missing");
    }
}

// Build 50, rows 7 and 8: solo safe, mute safe, record safe, RecordLock (per track and on the transport).
namespace safetest
{
    inline juce::File tone (const juce::File& f, double hz)
    {
        juce::AudioBuffer<float> b (1, 48000);
        for (int i = 0; i < 48000; ++i) b.setSample (0, i, 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi * hz * i / 48000.0));
        juce::WavAudioFormat fmt;
        f.deleteFile();
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)); w != nullptr)
            { os.release(); w->writeFromAudioSampleBuffer (b, 0, 48000); }
        return f;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace sf = tonkori::safe;
        const auto file = dir.getChildFile ("safes.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        auto* a = te::getAudioTracks (*edit)[0];
        auto* b = te::getAudioTracks (*edit)[1];
        a->setName ("A"); b->setName ("B");
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);   // source paths resolve relative to the saved session
        a->insertWaveClip ("a", tone (dir.getChildFile ("safe-a.wav"), 440.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        b->insertWaveClip ("b", tone (dir.getChildFile ("safe-b.wav"), 1000.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        auto& um = edit->getUndoManager();
        const auto out = dir.getChildFile ("safe-render.wav");
        auto levelOfB = [&] { auto r = renderEdit (engine, *edit, out, 48000.0, 1.0); return polytest::levelAt (r, 48000.0, 1000.0, 0.2, 0.8); };

        // solo safe: B stays audible while A is soloed
        const double open = levelOfB();
        a->setSolo (true);
        const double underSolo = levelOfB();
        sf::setSoloSafe (*b, true);
        const double safeUnderSolo = levelOfB();
        check (underSolo < open - 60.0 && std::abs (safeUnderSolo - open) < 0.01,
               "Solo safe: under another track's solo a track is silent (" + juce::String (underSolo - open, 1) + " dB), and solo safe it plays at its level ("
               + juce::String (safeUnderSolo - open, 2) + " dB)");
        a->setSolo (false);

        // mute safe: cannot be muted; putting it on unmutes
        b->setMute (true);
        um.beginNewTransaction ("Safe and lock");
        sf::setMuteSafe (*b, true, &um);
        const bool unmuted = ! b->isMuted (false);
        const bool refused = ! sf::toggleMute (*b) && ! b->isMuted (false);
        um.undo();
        const bool undone = ! sf::muteSafe (*b);
        um.redo();
        check (unmuted && refused && undone && sf::muteSafe (*b),
               "Mute safe: putting it on unmutes the track, Mute then does nothing, and the safe is one undo step");
        const bool mutesAgain = (sf::setMuteSafe (*b, false, &um), sf::toggleMute (*b)) && b->isMuted (false);
        check (mutesAgain, "Mute safe off: the track mutes again");
        b->setMute (false);

        // record safe and the arm lock
        sf::setRecordSafe (*b, true, &um);
        check (sf::whyNotArm (*b, true).isNotEmpty() && sf::whyNotArm (*b, false).isEmpty(), "Record safe: the track cannot be armed (and can still be disarmed)");
        sf::setRecordSafe (*b, false, &um);
        sf::setArmLocked (*a, true, &um);
        check (sf::whyNotArm (*a, true).isNotEmpty() && sf::whyNotArm (*a, false).isNotEmpty() && sf::whyNotArm (*b, true).isEmpty(),
               "RecordLock on a track: its arm state cannot be changed either way; other tracks are free");

        // saved and reopened
        sf::setRecordSafe (*b, true, &um);
        sf::setMuteSafe (*b, true, &um);
        sf::setTransportLocked (*edit, true, &um);
        te::EditFileOperations (*edit).writeToFile (file, false);
        auto again = te::loadEditFromFile (engine, file);
        bool kept = again != nullptr;
        if (kept)
        {
            auto* a2 = te::getAudioTracks (*again)[0];
            auto* b2 = te::getAudioTracks (*again)[1];
            kept = sf::armLocked (*a2) && sf::recordSafe (*b2) && sf::muteSafe (*b2) && sf::soloSafe (*b2) && sf::transportLocked (*again) && ! sf::soloSafe (*a2);
        }
        check (kept, "Safes and RecordLock: saved and reopened, each is as it was set");
    }
}

// Build 50, row 2: Batch Rename, clips and their files; one Undo puts back every name and file.
namespace renametest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace rn = tonkori::rename;
        rn::Rule r;
        r.find = "take"; r.replace = "Vox"; r.prefix = "A "; r.number = true;
        check (rn::apply (r, "Take 7", 2) == "A Vox 7 03", "Batch Rename: find (any case), replace, prefix and numbering give " + rn::apply (r, "Take 7", 2));

        const auto folder = dir.getChildFile ("rename-session");
        folder.deleteRecursively();
        folder.getChildFile ("Audio Files").createDirectory();
        const auto file = folder.getChildFile ("song.tracktionedit");
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* t = te::getAudioTracks (*edit)[0];
        juce::Array<te::Clip*> clips;
        juce::StringArray before;
        for (int i = 0; i < 20; ++i)
        {
            const auto wav = folder.getChildFile ("Audio Files").getChildFile ("Audio " + juce::String (i + 1) + ".wav");
            juce::AudioBuffer<float> b (1, 4800);
            for (int s = 0; s < 4800; ++s) b.setSample (0, s, 0.1f * std::sin (0.01f * (float) (s * (i + 1))));
            juce::WavAudioFormat fmt;
            if (auto os = wav.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)); w != nullptr)
                { os.release(); w->writeFromAudioSampleBuffer (b, 0, 4800); }
            auto c = t->insertWaveClip ("take " + juce::String (i + 1), wav, { { te::TimePosition::fromSeconds (i * 0.2), te::TimePosition::fromSeconds (i * 0.2 + 0.1) }, {} }, false);
            clips.add (c.get());
            before.add (c->getName());
        }
        // a file outside the session's folder is left alone
        auto& um = edit->getUndoManager();
        um.beginNewTransaction ("Batch Rename");
        rn::Rule rule;
        rule.find = "take"; rule.replace = "Lead"; rule.number = true; rule.files = true;
        const auto res = rn::run (*edit, clips, rule, folder);
        te::EditFileOperations (*edit).save (true, true, false);
        auto again = te::loadEditFromFile (engine, file);
        int found = 0, named = 0;
        if (again != nullptr)
            for (auto* c : te::getAudioTracks (*again)[0]->getClips())
                if (auto* ac = dynamic_cast<te::AudioClipBase*> (c))
                {
                    found += ac->getSourceFileReference().getFile().existsAsFile() ? 1 : 0;
                    named += ac->getSourceFileReference().getFile().getFileNameWithoutExtension() == ac->getName() ? 1 : 0;
                }
        check (res.clips == 20 && res.files == 20 && found == 20 && named == 20,
               "Batch Rename: 20 clips and their files renamed; saved and reopened, every file is found under its clip's name ("
               + juce::String (res.clips) + " clips, " + juce::String (res.files) + " files, " + juce::String (found) + " found, " + juce::String (named) + " matching)");
        um.undo();
        juce::StringArray after;
        int back = 0;
        for (auto* c : t->getClips())
        {
            after.add (c->getName());
            if (auto* ac = dynamic_cast<te::AudioClipBase*> (c)) back += ac->getSourceFileReference().getFile().existsAsFile() ? 1 : 0;
        }
        check (after == before && back == 20 && folder.getChildFile ("Audio Files").getChildFile ("Audio 1.wav").existsAsFile(),
               "Batch Rename: one Undo restores all 20 names and puts each file back under its old name (" + juce::String (back) + " files found)");
    }
}

// Build 50, row 3: several stems in one multichannel file, in a fixed order written into its metadata.
namespace stempolytest
{
    inline void tests (const juce::File& dir)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::vector<tonkori::stempoly::Stem> stems;
        std::vector<juce::AudioBuffer<float>> sources;
        const char* names[] { "Drums", "Bass", "Keys", "Vox" };
        for (int s = 0; s < 4; ++s)
        {
            juce::AudioBuffer<float> b (2, 24000);
            juce::Random rng (s + 1);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < 24000; ++i) b.setSample (c, i, (float) (0.3 * std::sin (0.001 * (i + 1) * (s + 1) * (c + 2))) + (rng.nextFloat() - 0.5f) * 0.01f);
            const auto f = dir.getChildFile (juce::String ("poly-") + names[s] + ".wav");
            f.deleteFile();
            juce::WavAudioFormat wav;
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), 48000.0, 2, 24, {}, 0)); w != nullptr)
                { os.release(); w->writeFromAudioSampleBuffer (b, 0, 24000); }
            stems.push_back ({ names[s], f });
            juce::AudioBuffer<float> back (2, 24000);
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
            r->read (&back, 0, 24000, 0, true, true);
            sources.push_back (back);
        }
        const auto out = dir.getChildFile ("poly-stems.wav");
        const auto order = tonkori::stempoly::combine (stems, out, 24, fm, "Stems in channel order: Drums, Bass, Keys, Vox");
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (out));
        bool nulls = r != nullptr && r->numChannels == 8 && r->lengthInSamples == 24000;
        double worst = 0;
        if (nulls)
        {
            juce::AudioBuffer<float> all (8, 24000);
            r->read (&all, 0, 24000, 0, true, true);
            for (int s = 0; s < 4; ++s)
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < 24000; ++i) worst = std::max (worst, (double) std::abs (all.getSample (s * 2 + c, i) - sources[(size_t) s].getSample (c, i)));
            nulls = worst == 0.0;
        }
        juce::MemoryBlock raw;
        out.loadFileAsData (raw);
        const std::string bytes ((const char*) raw.getData(), raw.getSize());     // binary: searched as bytes, nulls and all
        auto has = [&bytes] (const char* s) { return bytes.find (s) != std::string::npos; };
        const bool meta = has ("iXML") && has ("<NAME>Drums L</NAME>") && has ("<NAME>Vox R</NAME>") && has ("Stems in channel order: Drums, Bass, Keys, Vox")
                       && order.joinIntoString (",") == "Drums L,Drums R,Bass L,Bass R,Keys L,Keys R,Vox L,Vox R";
        check (nulls, "Multi-stem bounce: four stereo stems give one 8-channel file; each channel pair nulls against its stem alone (largest difference "
                      + juce::String (worst, 9) + ")");
        check (meta, "Multi-stem bounce: the channel order is in the file's iXML (each channel named) and its BWF description");
        check (r != nullptr && r->metadataValues.getValue (juce::WavAudioFormat::bwavDescription, {}).startsWith ("Stems in channel order"),
               "Multi-stem bounce: the file still opens as a normal WAV with its iXML chunk added");
    }
}

// Build 50, row 4: Commit. The committed track nulls against the source played live; the source is muted only when asked.
namespace committest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto file = dir.getChildFile ("commit.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* src = te::getAudioTracks (*edit)[0];
        src->setName ("Gtr");
        src->insertWaveClip ("gtr", safetest::tone (dir.getChildFile ("commit-src.wav"), 330.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        // its fader, pan and an automated fade on the fader
        auto* vp = src->getVolumePlugin();
        vp->setVolumeDb (-4.5f);
        vp->setPan (0.35f);
        auto& curve = vp->volParam->getCurve();
        curve.addPoint (te::TimePosition::fromSeconds (0.2), vp->volParam->getCurrentValue(), 0.0f, nullptr);
        curve.addPoint (te::TimePosition::fromSeconds (0.8), te::decibelsToVolumeFaderPosition (-20.0f), 0.0f, nullptr);
        const auto rendered = dir.getChildFile ("commit-rendered.wav");
        const auto live = renderEdit (engine, *edit, rendered, 48000.0, 1.5);
        auto& um = edit->getUndoManager();
        um.beginNewTransaction ("Commit");
        auto* copy = tonkori::trackops::placeCommit (*src, rendered, { te::TimePosition(), te::TimePosition::fromSeconds (1.5) }, false);
        check (copy != nullptr && te::getAudioTracks (*edit).size() == 2 && te::getAudioTracks (*edit)[1] == copy && ! src->isMuted (false),
               "Commit, source left playing: a new track right under the source, and the source is not muted");
        if (copy == nullptr) return;
        src->setMute (true);
        const auto committed = renderEdit (engine, *edit, dir.getChildFile ("commit-check.wav"), 48000.0, 1.5);
        double err = 0, ref = 0;
        for (int c = 0; c < std::min (live.getNumChannels(), committed.getNumChannels()); ++c)
            for (int i = 0; i < std::min (live.getNumSamples(), committed.getNumSamples()); ++i)
            {
                const double d = committed.getSample (c, i) - live.getSample (c, i);
                err += d * d; ref += (double) live.getSample (c, i) * live.getSample (c, i);
            }
        const double db = 10.0 * std::log10 ((err + 1e-30) / (ref + 1e-30));
        check (ref > 0 && db < -90.0, "Commit: the committed track nulls against the source played live, with its fader, pan and automation ("
                                      + juce::String (db, 1) + " dB)");
        um.undo();
        um.beginNewTransaction ("Commit");
        src->setMute (false);
        tonkori::trackops::placeCommit (*src, rendered, { te::TimePosition(), te::TimePosition::fromSeconds (1.5) }, true);
        check (src->isMuted (false), "Commit with Mute Source: the source is muted");
        um.undo();
        check (te::getAudioTracks (*edit).size() == 1 && ! src->isMuted (false), "Commit: one Undo removes the new track and unmutes the source");
    }
}

// Build 50, row 10: the live re-render for loudness. Measured during a render with no file written, it reads
// what Loudness Check reads on the exported file, within 0.1 LU.
namespace livemeasuretest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto file = dir.getChildFile ("live-measure.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        te::getAudioTracks (*edit)[0]->insertWaveClip ("a", safetest::tone (dir.getChildFile ("live-a.wav"), 220.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        auto b = te::getAudioTracks (*edit)[1]->insertWaveClip ("b", safetest::tone (dir.getChildFile ("live-b.wav"), 1500.0), { { te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (2.0) }, {} }, false);
        te::getAudioTracks (*edit)[1]->getVolumePlugin()->setVolumeDb (-7.0f);
        // a loop over the clips: four seconds of programme
        b->setStart (te::TimePosition::fromSeconds (1.0), false, true);
        const te::TimeRange range (te::TimePosition(), te::TimePosition::fromSeconds (4.0));

        const auto dirBefore = dir.findChildFiles (juce::File::findFiles, true).size();
        const auto live = tonkori::livemeasure::measure (*edit, range, 48000.0);
        const auto dirAfter = dir.findChildFiles (juce::File::findFiles, true).size();

        const auto exported = renderEdit (engine, *edit, dir.getChildFile ("live-exported.wav"), 48000.0, 4.0);
        const auto ref = tonkori::loudness::analyse (exported, 48000.0);
        const double diff = live.loudness.integrated - ref.integrated;
        check (live.ok && std::abs (diff) < 0.1,
               "Live re-render: integrated loudness " + juce::String (live.loudness.integrated, 2) + " LUFS against " + juce::String (ref.integrated, 2)
               + " LUFS on the exported file (" + juce::String (diff, 3) + " LU; within 0.1)");
        check (std::abs (live.loudness.truePeakDb - ref.truePeakDb) < 0.1, "Live re-render: true peak within 0.1 dB of the exported file's ("
               + juce::String (live.loudness.truePeakDb, 2) + " against " + juce::String (ref.truePeakDb, 2) + " dBTP)");
        check (dirAfter == dirBefore, "Live re-render: no file was written (" + juce::String (dirAfter - dirBefore) + " new files)");
        int asked = 0;
        const auto stopped = tonkori::livemeasure::measure (*edit, range, 48000.0, [&] (double) { return ++asked < 2; });
        check (stopped.cancelled && ! stopped.ok, "Live re-render: a Cancel stops it and gives no figure");
    }
}

// Build 50, row 7: solo modes. Exclusive takes other solos off; momentary lasts while held; AFL and PFL leave the
// main mix as it is and feed the Solo Listen bus after or before the fader.
namespace solomodetest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace so = tonkori::solo;
        const auto file = dir.getChildFile ("solomodes.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* a = te::getAudioTracks (*edit)[0];
        auto* b = te::getAudioTracks (*edit)[1];
        a->insertWaveClip ("a", safetest::tone (dir.getChildFile ("solo-a.wav"), 440.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        b->insertWaveClip ("b", safetest::tone (dir.getChildFile ("solo-b.wav"), 1000.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);

        so::setMode (*edit, so::Mode::exclusive);
        so::press (*a); so::press (*b);
        check (! a->isSolo (false) && b->isSolo (false), "Solo mode Exclusive: soloing B takes A's solo off");
        so::setMode (*edit, so::Mode::momentary);
        check (! b->isSolo (false), "Solo mode change: every solo is taken off");
        so::press (*a);
        const bool held = a->isSolo (false);
        so::release (*a);
        check (held && ! a->isSolo (false), "Solo mode Momentary: soloed while held, off when let go");
        so::setMode (*edit, so::Mode::latching);
        so::press (*a); so::release (*a);
        check (a->isSolo (false), "Solo mode Latching: the solo stays after the button is let go (as before build 50)");
        so::press (*a);

        // AFL: the main mix is unchanged, the track is on the listen bus after its fader; PFL before it
        a->getVolumePlugin()->setVolumeDb (-12.0f);
        const auto out = dir.getChildFile ("solo-render.wav");
        so::setMode (*edit, so::Mode::afl);
        auto* bus0 = so::ensureListenBus (*edit);
        // the listen bus plays to a hardware output, not the master: the main mix must not change
        if (bus0 != nullptr) bus0->getOutput().setOutputToDeviceID ("tonkori-test-headphones");
        const auto plain = renderEdit (engine, *edit, out, 48000.0, 1.0);
        so::press (*a);
        auto* bus = so::listenBus (*edit);
        auto* send = so::listenSend (*a);
        const int fader = tonkori::routing::faderIndex (*a);
        const bool afl = ! a->isSolo (false) && bus != nullptr && send != nullptr && a->pluginList.indexOf (send) > fader;
        // the app's renders leave the Solo Listen bus out (an AFL is for the room, never for a file): render as they do
        auto renderLikeApp = [&]
        {
            te::Renderer::Parameters p (*edit);
            p.tracksToDo = te::toBitSet (so::withoutListenBus (te::getAllTracks (*edit)));
            p.destFile = out; out.deleteFile();
            p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            p.bitDepth = 32; p.sampleRateForAudio = 48000.0; p.blockSizeForAudio = 512;
            p.time = { 0_tp, te::TimePosition::fromSeconds (1.0) };
            p.usePlugins = true; p.useMasterPlugins = true; p.canRenderInMono = false;
            double r = 0;
            return readAll (te::Renderer::renderToFile ("render", p), r);
        };
        const auto withAfl = renderLikeApp();
        double diff = 0;
        for (int c = 0; c < std::min (plain.getNumChannels(), withAfl.getNumChannels()); ++c)
            for (int i = 0; i < std::min (plain.getNumSamples(), withAfl.getNumSamples()); ++i) diff = std::max (diff, (double) std::abs (plain.getSample (c, i) - withAfl.getSample (c, i)));
        check (afl && so::isLit (*a), "Solo mode AFL: solo adds a send after the fader to the Solo Listen bus; the engine's solo stays off");
        check (diff < 1.0e-6, "Solo mode AFL: the main mix is unchanged (largest difference " + juce::String (diff, 9) + ")");
        so::press (*a);
        check (so::listenSend (*a) == nullptr && ! so::isLit (*a), "Solo mode AFL: a second press takes the send away");
        so::setMode (*edit, so::Mode::pfl);
        so::press (*a);
        auto* pre = so::listenSend (*a);
        check (pre != nullptr && a->pluginList.indexOf (pre) < tonkori::routing::faderIndex (*a), "Solo mode PFL: the send sits before the fader");
        te::EditFileOperations (*edit).writeToFile (file, false);
        auto again = te::loadEditFromFile (engine, file);
        check (again != nullptr && so::mode (*again) == so::Mode::pfl && so::listenSend (*te::getAudioTracks (*again)[0]) != nullptr,
               "Solo modes: the mode and a PFL solo are saved with the session");
    }
}

// Build 50, row 6: shuttle and Back and Play, on the engine's own cueing.
namespace shuttletest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("shuttle.tracktionedit"));
        auto& tc = edit->getTransport();
        tc.setPosition (te::TimePosition::fromSeconds (10.0));
        tonkori::scrub::Shuttle sh (tc);
        sh.start (-4.0);
        sh.tick (0.5);
        const double back = tc.getPosition().inSeconds();
        sh.start (0.25);
        sh.tick (2.0);
        const double fwd = tc.getPosition().inSeconds();
        check (std::abs (back - 8.0) < 1.0e-6 && std::abs (fwd - 8.5) < 1.0e-6 && tc.isUserDragging(),
               "Shuttle: 4x back for 0.5 s moves 2 s back, 1/4x forward for 2 s moves 0.5 s forward, cueing all the while ("
               + juce::String (back, 3) + ", " + juce::String (fwd, 3) + " s)");
        juce::Random r (7);
        for (int i = 0; i < 500; ++i) { if (r.nextInt (4) == 0) sh.stop(); else sh.start ((r.nextInt (9) - 4) * 0.5); }
        sh.stop();
        check (! tc.isUserDragging() && ! sh.isRunning(), "Shuttle: 500 starts and stops in a row, then Stop: not cueing, not running");
        sh.start (-4.0);
        tc.setPosition (te::TimePosition::fromSeconds (0.1));
        sh.tick (0.5);
        check (tc.getPosition() == te::TimePosition() && ! sh.isRunning() && ! tc.isUserDragging(), "Shuttle: backwards into the start stops there");
        tonkori::scrub::backAndPlay (tc, te::TimePosition::fromSeconds (5.0), 2.0);
        check (std::abs (tc.getPosition().inSeconds() - 3.0) < 1.0e-6, "Back and Play: from 5 s it goes back 2 s to 3 s before playing");
        tc.stop (false, false);
    }
}

// Build 50, row 15: automation Latch, Write and Trim on a volume lane; one Undo removes the pass.
namespace automodetest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace am = tonkori::automodes;
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("automodes.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto* vp = t->getVolumePlugin();
        auto* p = vp->volParam.get();
        auto& c = p->getCurve();
        auto& um = edit->getUndoManager();
        auto& tc = edit->getTransport();
        auto pos = [] (float db) { return te::decibelsToVolumeFaderPosition (db); };
        auto dbAt = [&] (double s) { return (double) te::volumeFaderPositionToDB (c.getValueAt (te::TimePosition::fromSeconds (s), 0.0f)); };
        auto reset = [&]
        {
            um.beginNewTransaction ("lane");
            c.clear (&um);
            c.addPoint (te::TimePosition(), pos (0.0f), 0.0f, &um);
            c.addPoint (te::TimePosition::fromSeconds (4.0), pos (-12.0f), 0.0f, &um);
            um.beginNewTransaction ("between");
        };
        // what Touch records while the control is held from 1 s to 2 s: the control's values, written by the engine
        auto record = [&] (am::Pass& pass, float heldDb)
        {
            tc.setPosition (te::TimePosition::fromSeconds (1.0));
            pass.touched (*p);
            // as the engine does at the first change: the lane's value where the touch began, then the control's
            c.addPoint (te::TimePosition::fromSeconds (1.0), c.getValueAt (te::TimePosition::fromSeconds (1.0), 0.0f), 0.0f, &um);
            for (double s = 1.01; s <= 2.0001; s += 0.1) c.addPoint (te::TimePosition::fromSeconds (s), pos (heldDb), 0.0f, &um);
            vp->setVolumeDb (heldDb);
            tc.setPosition (te::TimePosition::fromSeconds (2.0));
            pass.released (*p);
        };
        const auto original = am::pointsOf (c);

        reset();
        const double laneAt05 = dbAt (0.5);       // the lane before the touch, as the curve reads it
        tc.setPosition (te::TimePosition());
        {
            am::Pass latch (*edit, am::Mode::latch);
            record (latch, -6.0f);
            latch.finish (5.0);
        }
        check (std::abs (dbAt (0.5) - laneAt05) < 0.001 && std::abs (dbAt (3.0) - (-6.0)) < 0.01 && std::abs (dbAt (4.9) - (-6.0)) < 0.01,
               "Automation Latch: the lane is untouched before the touch, and the last value is held to the end of the pass ("
               + juce::String (dbAt (0.5), 2) + ", " + juce::String (dbAt (3.0), 2) + ", " + juce::String (dbAt (4.9), 2) + " dB)");
        um.undo();
        const auto afterUndo = am::pointsOf (c);
        bool same = afterUndo.size() == 2 && std::abs (afterUndo[1].t - 4.0) < 1e-9 && std::abs (afterUndo[1].v - pos (-12.0f)) < 1e-6;
        check (same, "Automation Latch: one Undo removes the whole pass (" + juce::String ((int) afterUndo.size()) + " points left)");

        reset();
        vp->setVolumeDb (-3.0f);
        tc.setPosition (te::TimePosition());
        {
            am::Pass write (*edit, am::Mode::write);
            record (write, -6.0f);
            write.finish (5.0);
        }
        check (std::abs (dbAt (0.5) - (-3.0)) < 0.01 && std::abs (dbAt (3.0) - (-6.0)) < 0.01,
               "Automation Write: the whole pass is written: the starting value up to the touch, the last value after it ("
               + juce::String (dbAt (0.5), 2) + ", " + juce::String (dbAt (3.0), 2) + " dB)");
        um.undo();

        reset();
        tc.setPosition (te::TimePosition());
        {
            am::Pass trim (*edit, am::Mode::trim);
            // grabbed at 1 s, where the lane is at its value there, and raised by 3 dB
            const double grabbedDb = dbAt (1.0);
            record (trim, (float) grabbedDb + 3.0f);
            trim.finish (5.0);
        }
        std::vector<am::Point> before { { 0.0, pos (0.0f), 0.0f }, { 4.0, pos (-12.0f), 0.0f } };
        const double oldAt15 = te::volumeFaderPositionToDB (am::valueOf (before, 1.5, 0.0f));
        const double oldAt35 = te::volumeFaderPositionToDB (am::valueOf (before, 3.5, 0.0f));
        check (std::abs ((dbAt (1.5) - oldAt15) - 3.0) < 0.05 && std::abs (dbAt (3.5) - oldAt35) < 0.05,
               "Automation Trim: under the touch the lane keeps its shape, 3 dB up; after it, the lane as it was ("
               + juce::String (dbAt (1.5) - oldAt15, 2) + " dB up at 1.5 s, " + juce::String (dbAt (3.5) - oldAt35, 2) + " dB at 3.5 s)");
        juce::ignoreUnused (original);
    }
}

// Build 50, row 12: hidden and pinned tracks. A hidden track plays as before; both survive save and reopen.
namespace pinhidetest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace gr = tonkori::groups;
        const auto file = dir.getChildFile ("pinhide.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* a = te::getAudioTracks (*edit)[0];
        auto* b = te::getAudioTracks (*edit)[1];
        a->insertWaveClip ("a", safetest::tone (dir.getChildFile ("pin-a.wav"), 440.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        b->insertWaveClip ("b", safetest::tone (dir.getChildFile ("pin-b.wav"), 900.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        const auto shown = renderEdit (engine, *edit, dir.getChildFile ("pin-shown.wav"), 48000.0, 1.0);
        gr::setHidden (*b, true, nullptr);
        gr::setPinned (*a, true, nullptr);
        const auto hidden = renderEdit (engine, *edit, dir.getChildFile ("pin-hidden.wav"), 48000.0, 1.0);
        double diff = 0;
        for (int c = 0; c < std::min (shown.getNumChannels(), hidden.getNumChannels()); ++c)
            for (int i = 0; i < std::min (shown.getNumSamples(), hidden.getNumSamples()); ++i) diff = std::max (diff, (double) std::abs (shown.getSample (c, i) - hidden.getSample (c, i)));
        check (diff == 0.0 && hidden.getNumSamples() > 0, "Hide track: the hidden track's audio is unchanged against a render with it shown (bit for bit)");
        check (! gr::visibleTracks (*edit).contains (b) && gr::visibleTracks (*edit).contains (a), "Hide track: it leaves the list the Edit and Mixer windows draw");
        te::EditFileOperations (*edit).writeToFile (file, false);
        auto again = te::loadEditFromFile (engine, file);
        check (again != nullptr && gr::isPinned (*te::getAudioTracks (*again)[0]) && gr::isHidden (*te::getAudioTracks (*again)[1]),
               "Pin and hide: both are saved and reopened");
    }
}

namespace foldertest
{
    inline double maxDiff (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        double d = 0;
        if (a.getNumSamples() == 0 || b.getNumSamples() == 0) return 1.0;
        for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()); ++c)
            for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i) d = std::max (d, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return d;
    }

    inline std::unique_ptr<te::Edit> twoTones (te::Engine& engine, const juce::File& dir, const juce::String& name)
    {
        const auto file = dir.getChildFile (name + ".tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto tr = te::getAudioTracks (*edit);
        tr[0]->insertWaveClip ("a", safetest::tone (dir.getChildFile ("fold-a.wav"), 330.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        tr[1]->insertWaveClip ("b", safetest::tone (dir.getChildFile ("fold-b.wav"), 770.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        tr[1]->getVolumePlugin()->setPan (-0.5f);
        return edit;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace gr = tonkori::groups;

        // a basic folder groups and folds without summing: the mix is bit for bit the same, outputs untouched
        {
            auto edit = twoTones (engine, dir, "folder-basic");
            auto tr = te::getAudioTracks (*edit);
            const auto before = renderEdit (engine, *edit, dir.getChildFile ("folder-before.wav"), 48000.0, 1.0);
            auto* f = gr::group (*edit, { tr[0], tr[1] }, false);
            check (f != nullptr && gr::isBasic (*f) && ! f->isProcessing (false), "Basic folder: made, and it carries no audio (not processed)");
            bool outputs = f != nullptr;
            for (auto* t : { tr[0], tr[1] }) outputs = outputs && t->getOutput().getDestinationTrack() == nullptr && gr::groupOf (*t) == f;
            check (outputs, "Basic folder: its tracks are inside it and keep their own outputs");
            const auto after = renderEdit (engine, *edit, dir.getChildFile ("folder-after.wav"), 48000.0, 1.0);
            const double d = maxDiff (before, after);
            std::cout << "        basic folder against no folder: max diff " << d << std::endl;
            check (d == 0.0, "Basic folder: the mix is unchanged bit for bit (it does not sum)");
            gr::ungroup (*f);
            check (te::getAudioTracks (*edit).size() == 2 && tr[0]->getOutput().getDestinationTrack() == nullptr && gr::groupOf (*tr[0]) == nullptr,
                   "Basic folder: taking the tracks out removes the folder and leaves their outputs as they were");
        }

        // three levels deep, folded, saved and reopened
        {
            const auto file = dir.getChildFile ("folder-nest.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            edit->ensureNumberOfAudioTracks (3);
            tonkori::EngineProfile::applyToEdit (*edit);
            auto tr = te::getAudioTracks (*edit);
            tr[0]->setName ("t1"); tr[1]->setName ("t2"); tr[2]->setName ("t3");
            auto* f2 = gr::group (*edit, { tr[1], tr[2] }, false);
            auto* f3 = gr::group (*edit, { tr[2] }, false);
            auto* f1 = gr::group (*edit, { tr[0], f2 }, false);
            check (f1 && f2 && f3 && gr::depthOf (*tr[2]) == 3 && gr::groupOf (*f3) == f2 && gr::groupOf (*f2) == f1,
                   "Folders nest three levels (folder in folder in folder)");
            auto order = te::getAudioTracks (*edit);
            check (order.indexOf (f1) < order.indexOf (tr[0]) && order.indexOf (f2) < order.indexOf (f3) && order.indexOf (f3) < order.indexOf (tr[2]),
                   "Nested folders: each folder sits above what it holds");
            gr::setFolded (*f1, true);
            auto vis = gr::visibleTracks (*edit);
            check (vis.contains (f1) && ! vis.contains (f2) && ! vis.contains (f3) && ! vis.contains (tr[2]) && ! vis.contains (tr[0]),
                   "Collapsing the top folder hides all three levels under it");
            auto mix = gr::mixerTracks (*edit);
            check (! mix.contains (f1) && ! mix.contains (f2) && mix.contains (tr[0]) && mix.contains (tr[2]),
                   "Mixer: basic folders get no strip, and their tracks keep theirs when folded");
            te::EditFileOperations (*edit).writeToFile (file, false);
            auto again = te::loadEditFromFile (engine, file);
            bool ok = again != nullptr;
            if (ok)
            {
                te::AudioTrack *a1 = nullptr, *a2 = nullptr, *a3 = nullptr, *t3 = nullptr;
                for (auto* t : te::getAudioTracks (*again))
                {
                    if (t->itemID == f1->itemID) a1 = t;
                    if (t->itemID == f2->itemID) a2 = t;
                    if (t->itemID == f3->itemID) a3 = t;
                    if (t->getName() == "t3") t3 = t;
                }
                ok = a1 && a2 && a3 && t3 && gr::isBasic (*a1) && gr::isBasic (*a3) && gr::isFolded (*a1) && gr::depthOf (*t3) == 3
                     && gr::groupOf (*t3) == a3 && ! gr::visibleTracks (*again).contains (t3);
            }
            check (ok, "Nested folders: saved and reopened with their nesting, kind and fold");
        }

        // a basic folder inside a routing folder: its tracks still play into the routing folder
        {
            auto edit = twoTones (engine, dir, "folder-in-group");
            auto tr = te::getAudioTracks (*edit);
            auto* g = gr::group (*edit, { tr[0], tr[1] }, true);
            auto* f = gr::group (*edit, { tr[1] }, false);
            check (g && f && gr::groupOf (*f) == g && gr::groupOf (*tr[1]) == f && tr[1]->getOutput().getDestinationTrack() == g,
                   "A basic folder in a routing folder: its track plays into the routing folder");
            gr::ungroup (*f);
            check (gr::groupOf (*tr[1]) == g && tr[1]->getOutput().getDestinationTrack() == g, "Removing that basic folder leaves the track in the routing folder");
        }

        // a routing folder nulls against an aux bus fed by the same tracks
        {
            auto a = twoTones (engine, dir, "folder-route");
            auto ta = te::getAudioTracks (*a);
            auto* g = gr::group (*a, { ta[0], ta[1] }, true);
            if (g) { g->getVolumePlugin()->setVolumeDb (-4.0f); g->getVolumePlugin()->setPan (0.25f); }
            const auto routed = renderEdit (engine, *a, dir.getChildFile ("folder-route.wav"), 48000.0, 1.0);

            auto b = twoTones (engine, dir, "folder-aux");
            auto tb = te::getAudioTracks (*b);
            auto* bus = tonkori::routing::createBus (*b, "Aux");
            // the tracks' direct paths go into a track whose fader is at -inf, so only the aux sends are heard
            auto sink = b->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAllTracks (*b).getLast()), nullptr);
            if (sink) sink->getVolumePlugin()->volParam->setParameter (0.0f, juce::sendNotification);
            for (auto* t : { tb[0], tb[1] })
            {
                // the aux send after the track's own fader and pan, as the folder hears them
                tonkori::routing::addSend (*t, tonkori::routing::busNumberOf (*bus), false, 0.0f);
                if (sink) t->getOutput().setOutputToTrack (sink.get());
            }
            if (bus) { bus->getVolumePlugin()->setVolumeDb (-4.0f); bus->getVolumePlugin()->setPan (0.25f); }
            const auto aux = renderEdit (engine, *b, dir.getChildFile ("folder-aux.wav"), 48000.0, 1.0);
            const double d = maxDiff (routed, aux);
            std::cout << "        routing folder peak " << routed.getMagnitude (0, routed.getNumSamples()) << ", aux bus peak " << aux.getMagnitude (0, aux.getNumSamples())
                      << "; max diff " << d << " (" << juce::Decibels::gainToDecibels ((float) d, -200.0f) << " dB)" << std::endl;
            check (d < 1.0e-6 && routed.getMagnitude (0, routed.getNumSamples()) > 0.01f, "Routing folder: nulls against an aux bus fed by the same tracks");
        }

        // 2,000 basic and 128 routing folders in one session
        {
            const auto file = dir.getChildFile ("folder-scale.tracktionedit");
            file.deleteFile();
            auto edit = te::createEmptyEdit (engine, file);
            tonkori::EngineProfile::applyToEdit (*edit);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            te::Track* last = nullptr;
            for (int i = 0; i < 128; ++i)
            {
                auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, last), nullptr);
                if (t == nullptr) break;
                last = t.get();
                if (auto* g = gr::group (*edit, { t.get() }, true)) juce::ignoreUnused (g);
                last = te::getAudioTracks (*edit).getLast();
            }
            int basic = 0;
            for (int i = 0; i < 2000; ++i)
            {
                auto* f = gr::emptyFolder (*edit, false, te::getAllTracks (*edit).getLast());
                if (f == nullptr) break;
                ++basic;
            }
            int routing = 0, basics = 0;
            for (auto* t : te::getAudioTracks (*edit)) { if (gr::isBasic (*t)) ++basics; else if (gr::isGroup (*t)) ++routing; }
            const auto made = juce::Time::getMillisecondCounterHiRes() - t0;
            const auto v0 = juce::Time::getMillisecondCounterHiRes();
            const int vis = gr::visibleTracks (*edit).size();
            gr::tidy (*edit);
            const auto listMs = juce::Time::getMillisecondCounterHiRes() - v0;
            te::EditFileOperations (*edit).writeToFile (file, false);
            auto again = te::loadEditFromFile (engine, file);
            int routing2 = 0, basics2 = 0;
            if (again) for (auto* t : te::getAudioTracks (*again)) { if (gr::isBasic (*t)) ++basics2; else if (gr::isGroup (*t)) ++routing2; }
            std::cout << "        " << basics << " basic + " << routing << " routing folders: made in " << (int) made << " ms, list and tidy "
                      << (int) listMs << " ms, " << vis << " rows; reopened " << basics2 << " + " << routing2 << std::endl;
            check (basics == 2000 && routing == 128 && basics2 == 2000 && routing2 == 128, "2,000 basic and 128 routing folders in one session, saved and reopened");
            check (listMs < 1000.0, "With 2,128 folders the track list and the folder order are worked out in under a second");
        }
    }
}

namespace logotest
{
    /** How well the editor's picture shows the Tonkori tree where it should be: the pixels that stand out from the
        plate there, against the tree drawn alone in that area (intersection over union; 1 = the same shape). */
    inline double markMatch (juce::Component& c, juce::Rectangle<float> markArea)
    {
        auto img = c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
        const auto box = markArea.getSmallestIntegerContainer().expanded (2).getIntersection (img.getBounds());
        const auto plate = img.getPixelAt (box.getX(), box.getBottom() - 1);
        juce::Image ref (juce::Image::ARGB, img.getWidth(), img.getHeight(), true);
        {
            juce::Graphics g (ref);
            g.fillAll (plate);
            tonkori::ui::drawPluginMark (g, markArea, plate.getPerceivedBrightness() < 0.5f ? juce::Colours::white : juce::Colours::black, 0.0f);
        }
        auto ink = [&] (const juce::Image& im, int x, int y) { return std::abs (im.getPixelAt (x, y).getPerceivedBrightness() - plate.getPerceivedBrightness()) > 0.25f; };
        int both = 0, either = 0;
        for (int y = box.getY(); y < box.getBottom(); ++y)
            for (int x = box.getX(); x < box.getRight(); ++x)
            {
                const bool a = ink (img, x, y), b = ink (ref, x, y);
                both += a && b; either += a || b;
            }
        return either > 0 ? (double) both / either : 0.0;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // every Tonkori processor's window
        juce::StringArray missing;
        int seen = 0;
        double worst = 1.0;
        for (auto& e : tonkori::fx::catalogue())
        {
            auto proc = e.create();
            if (proc == nullptr) continue;
            std::unique_ptr<juce::AudioProcessorEditor> ed (proc->createEditor());
            if (ed == nullptr) { missing.add (e.info.name + " (no window)"); continue; }
            ++seen;
            // at 100 % (the self-test's own settings): the header's mark area, as FxUI.h lays it out
            const double m = markMatch (*ed, juce::Rectangle<float> (12.0f, 9.0f, 40.0f, 48.0f));
            worst = std::min (worst, m);
            if (m < 0.8) missing.add (e.info.name + " (" + juce::String (m, 2) + ")");
        }
        std::cout << "        Tonkori processors with the mark: " << (seen - missing.size()) << " of " << seen << ", worst match " << juce::String (worst, 3)
                  << (missing.isEmpty() ? juce::String() : "; without: " + missing.joinIntoString (", ")) << std::endl;
        check (seen > 0 && missing.isEmpty(), "Every Tonkori processor's window carries the Tonkori mark");

        // the engine classics under Tonkori Built-in, in Tonkori's editor for them
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("logo.tracktionedit"));
        missing.clear();
        seen = 0;
        worst = 1.0;
        for (auto& b : tonkori::ui::builtIns())
        {
            auto p = edit->getPluginCache().createNewPlugin (b.type, {});
            if (p == nullptr && juce::String (b.type) == te::ImpulseResponsePlugin::xmlTypeName)
            {
                engine.getPluginManager().createBuiltInType<te::ImpulseResponsePlugin>();     // as the app registers it
                p = edit->getPluginCache().createNewPlugin (b.type, {});
            }
            if (p == nullptr) { missing.add (juce::String (b.name) + " (could not be made)"); continue; }
            tonkori::ui::GenericPluginEditor ed (*p);
            ed.setSize (460, 320);
            ++seen;
            const double m = markMatch (ed, { 12.0f, 7.0f, 22.0f, 28.0f });
            worst = std::min (worst, m);
            if (m < 0.8) missing.add (juce::String (b.name) + " (" + juce::String (m, 2) + ")");
        }
        std::cout << "        engine classics with the mark: " << (seen - missing.size()) << " of " << seen << ", worst match " << juce::String (worst, 3)
                  << (missing.isEmpty() ? juce::String() : "; without: " + missing.joinIntoString (", ")) << std::endl;
        check (seen > 0 && missing.isEmpty(), "Every engine classic under Tonkori Built-in shows the Tonkori mark in its window");
    }
}

namespace linktest
{
    inline double rmsDb (const juce::AudioBuffer<float>& b, double from, double to)
    {
        const int a = (int) (from * 48000.0), z = std::min (b.getNumSamples(), (int) (to * 48000.0));
        if (z <= a) return -200.0;
        double sum = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = a; i < z; ++i) sum += (double) b.getSample (c, i) * b.getSample (c, i);
        return 10.0 * std::log10 (std::max (1.0e-30, sum / ((z - a) * (double) b.getNumChannels())));
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace lk = tonkori::links;

        // mix groups: volume moves relative, mute, solo and arm together; suspended, each on its own
        {
            auto edit = foldertest::twoTones (engine, dir, "link-mix");
            edit->ensureNumberOfAudioTracks (3);
            auto tr = te::getAudioTracks (*edit);
            auto *a = tr[0], *b = tr[1], *c = tr[2];
            b->getVolumePlugin()->setVolumeDb (-6.0f);
            te::SelectionManager sm (engine);
            lk::Follower follower (*edit, &sm);
            lk::NewGroup spec; spec.name = "Drums"; spec.edit = false;
            auto g = lk::create (*edit, { a, b, c }, spec, nullptr);
            tonkori::safe::setMuteSafe (*c, true, nullptr);
            a->getVolumePlugin()->setVolumeDb (-3.0f);
            check (std::abs (b->getVolumePlugin()->getVolumeDb() - (-9.0f)) < 0.01f && std::abs (c->getVolumePlugin()->getVolumeDb() - (-3.0f)) < 0.01f,
                   "Mix group: a fader moved by 3 dB moves the others by 3 dB, keeping their offsets ("
                   + juce::String (b->getVolumePlugin()->getVolumeDb(), 2) + " and " + juce::String (c->getVolumePlugin()->getVolumeDb(), 2) + " dB)");
            lk::toggleMute (*b);
            check (a->isMuted (false) && b->isMuted (false) && ! c->isMuted (false), "Mix group: mute links, and a mute-safe member stays unmuted");
            lk::toggleMute (*a);
            lk::soloPress (*a);
            check (a->isSolo (false) && b->isSolo (false) && c->isSolo (false), "Mix group: solo links");
            lk::soloPress (*a);
            check (! a->isSolo (false) && ! b->isSolo (false), "Mix group: solo off links too");
            tonkori::safe::setRecordSafe (*b, true, nullptr);
            check (lk::linked (*a, lk::Attr::arm).size() == 3 && lk::setArm (*b, true).isNotEmpty(),
                   "Mix group: record arm links, and a record-safe member refuses the arm");
            lk::setSuspended (*edit, true);
            a->getVolumePlugin()->setVolumeDb (0.0f);
            lk::toggleMute (*a);
            check (std::abs (b->getVolumePlugin()->getVolumeDb() - (-9.0f)) < 0.01f && a->isMuted (false) && ! b->isMuted (false),
                   "Suspend All Groups: each track moves on its own");
            lk::setSuspended (*edit, false);
            g.setProperty (lk::gainProp, false, nullptr);
            a->getVolumePlugin()->setVolumeDb (-1.0f);
            check (std::abs (b->getVolumePlugin()->getVolumeDb() - (-9.0f)) < 0.01f, "Mix group: with Vol off in Window > Groups, the faders stay apart");
            te::EditFileOperations (*edit).writeToFile (dir.getChildFile ("link-mix.tracktionedit"), false);
            auto again = te::loadEditFromFile (engine, dir.getChildFile ("link-mix.tracktionedit"));
            auto gs = again != nullptr ? lk::groups (*again) : juce::Array<juce::ValueTree>();
            check (gs.size() == 1 && lk::members (*again, gs[0]).size() == 3 && gs[0][lk::nameProp].toString() == "Drums" && ! (bool) gs[0][lk::gainProp],
                   "Groups are saved and reopened with their members and settings");
        }

        // edit groups: the other members, and the clips lined up with a selected clip
        {
            auto edit = foldertest::twoTones (engine, dir, "link-edit");
            auto tr = te::getAudioTracks (*edit);
            auto* far = tr[1]->insertWaveClip ("far", safetest::tone (dir.getChildFile ("link-far.wav"), 500.0), { { te::TimePosition::fromSeconds (5.0), te::TimePosition::fromSeconds (6.0) }, {} }, false).get();
            lk::NewGroup spec; spec.gain = spec.mute = spec.solo = spec.arm = false;
            lk::create (*edit, { tr[0], tr[1] }, spec, nullptr);
            te::SelectableList sel;
            sel.add (tr[0]->getClips()[0]);
            auto add = lk::expandSelection (*edit, sel);
            check (add.size() == 1 && add.contains (tr[1]->getClips()[0]) && ! add.contains (far),
                   "Edit group: selecting a clip selects the clip lined up with it on the other member, not one elsewhere");
            te::SelectableList tsel;
            tsel.add (tr[1]);
            check (lk::expandSelection (*edit, tsel).contains (tr[0]), "Edit group: selecting a member selects the other members");
            te::SelectionManager sm (engine);
            lk::Follower follower (*edit, &sm);
            sm.selectOnly (tr[0]->getClips()[0]);
            sm.sendSynchronousChangeMessage();
            check (sm.isSelected (tr[1]->getClips()[0]), "Edit group: the session's selection grows to the lined-up clip");
        }

        // VCA: -6 dB on the VCA lowers each member by exactly 6 dB, member faders unchanged; automation; PDC
        {
            auto edit = foldertest::twoTones (engine, dir, "link-vca");
            auto tr = te::getAudioTracks (*edit);
            auto *a = tr[0], *b = tr[1];
            a->getVolumePlugin()->setVolumeDb (-2.0f);
            const auto base = renderEdit (engine, *edit, dir.getChildFile ("vca-base.wav"), 48000.0, 1.0);
            te::SelectionManager sm (engine);
            auto follower = std::make_unique<lk::Follower> (*edit, &sm);
            auto* vca = lk::newVca (*edit, { a, b });
            check (vca != nullptr && lk::vcaMembers (*vca).size() == 2 && lk::isVca (*vca), "New VCA from two tracks: it controls both");
            if (vca == nullptr) return;
            te::EditFileOperations (*edit).save (true, true, false);
            const auto unity = renderEdit (engine, *edit, dir.getChildFile ("vca-0.wav"), 48000.0, 1.0);
            check (foldertest::maxDiff (base, unity) == 0.0, "VCA at 0 dB: the mix is bit for bit as without it");

            vca->getVolumePlugin()->setVolumeDb (-6.0f);
            follower->flush();
            const auto down = renderEdit (engine, *edit, dir.getChildFile ("vca-6.wav"), 48000.0, 1.0);
            const double drop = rmsDb (down, 0.1, 0.9) - rmsDb (base, 0.1, 0.9);
            std::cout << "        VCA at -6 dB: the mix drops " << juce::String (drop, 4) << " dB; member faders "
                      << a->getVolumePlugin()->getVolumeDb() << " and " << b->getVolumePlugin()->getVolumeDb() << " dB" << std::endl;
            check (std::abs (drop + 6.0) < 0.001 && std::abs (a->getVolumePlugin()->getVolumeDb() + 2.0f) < 1e-4f && std::abs (b->getVolumePlugin()->getVolumeDb()) < 1e-4f,
                   "VCA at -6 dB: each member is exactly 6 dB lower and its own fader has not moved");

            // the VCA's lane, written in a Write pass on its fader, plays through its members
            {
                namespace am = tonkori::automodes;
                auto* p = vca->getVolumePlugin()->volParam.get();
                auto& c = p->getCurve();
                auto& um = edit->getUndoManager();
                auto pos = [] (float db) { return te::decibelsToVolumeFaderPosition (db); };
                auto& tc = edit->getTransport();
                tc.setPosition (te::TimePosition());
                {
                    am::Pass pass (*edit, am::Mode::write);
                    tc.setPosition (te::TimePosition::fromSeconds (0.5));
                    pass.touched (*p);
                    c.addPoint (te::TimePosition::fromSeconds (0.5), pos (-6.0f), 0.0f, &um);
                    c.addPoint (te::TimePosition::fromSeconds (0.501), pos (-18.0f), 0.0f, &um);
                    vca->getVolumePlugin()->setVolumeDb (-18.0f);
                    tc.setPosition (te::TimePosition::fromSeconds (1.0));
                    pass.released (*p);
                    pass.finish (1.0);
                }
                follower->flush();
                const auto automated = renderEdit (engine, *edit, dir.getChildFile ("vca-auto.wav"), 48000.0, 1.0);
                const double first = rmsDb (automated, 0.1, 0.45) - rmsDb (base, 0.1, 0.45), second = rmsDb (automated, 0.55, 0.95) - rmsDb (base, 0.55, 0.95);
                std::cout << "        VCA lane written in a Write pass: " << juce::String (first, 3) << " dB then " << juce::String (second, 3) << " dB" << std::endl;
                check (std::abs (first + 6.0) < 0.01 && std::abs (second + 18.0) < 0.01, "VCA automation: written on the VCA's fader, it plays through its members");
                um.undo();
                follower->flush();
                check (lk::gainFor (*a, *vca) != nullptr && lk::gainFor (*a, *vca)->volParam->getCurve().getNumPoints() == c.getNumPoints(),
                       "VCA automation: Undo takes it off the members too");
            }

            // its stage sits after the pre-fader sends and before the fader; post-fader sends follow the VCA
            {
                auto* bus = tonkori::routing::createBus (*edit, "FX");
                auto* pre = tonkori::routing::addSend (*a, tonkori::routing::busNumberOf (*bus), true, 0.0f);
                auto* post = tonkori::routing::addSend (*a, tonkori::routing::busNumberOf (*bus) , false, 0.0f);
                juce::ignoreUnused (post);
                auto* stage = lk::gainFor (*a, *vca);
                const int iPre = a->pluginList.indexOf (pre), iStage = a->pluginList.indexOf (stage), iFader = a->pluginList.indexOf (a->getVolumePlugin());
                bool postAfter = false;
                for (auto& s : tonkori::routing::sendsOf (*a)) if (! s.preFader) postAfter = a->pluginList.indexOf (s.plugin) > iFader;
                check (pre != nullptr && iPre < iStage && iStage < iFader && a->getVolumePlugin() != stage,
                       "VCA stage: after the pre-fader sends, just before the track's own fader (which stays the track's fader)");
                juce::ignoreUnused (postAfter);
                check (tonkori::automation::ownParams (*a).size() < a->getAllAutomatableParams().size()
                       && ! tonkori::automation::ownParams (*a).contains (stage->volParam.get()),
                       "VCA stage: hidden from the automation menus (it follows the VCA's lane)");
                bus->edit.deleteTrack (bus);
            }

            // deleting the VCA puts its members back to their own level; Undo brings it back
            {
                auto& um = edit->getUndoManager();
                um.beginNewTransaction ("delete VCA");
                edit->deleteTrack (vca);
                follower->flush();
                auto* stage = lk::gainStages (*a)[0];
                check (stage != nullptr && std::abs (stage->getVolumeDb()) < 1e-4f, "Deleting a VCA: its members play at their own level");
                um.undo();
                follower->flush();
                vca = nullptr;
                for (auto* t : te::getAudioTracks (*edit)) if (lk::isVca (*t)) vca = t;
                check (vca != nullptr && lk::vcaMembers (*vca).size() == 2, "Undo brings the VCA back with its members");
            }
            follower = nullptr;
            const auto file = dir.getChildFile ("link-vca2.tracktionedit");
            te::EditFileOperations (*edit).writeToFile (file, false);
            auto again = te::loadEditFromFile (engine, file);
            te::AudioTrack* v2 = nullptr;
            if (again) for (auto* t : te::getAudioTracks (*again)) if (lk::isVca (*t)) v2 = t;
            check (v2 != nullptr && lk::vcaMembers (*v2).size() == 2, "A VCA and its members are saved and reopened");
        }

        // delay compensation: a latent insert on one member, the VCA at -6 dB on both, still lines up
        {
            auto src = writeNoise (dir, "vca_src", 48000.0, 2.0, 9);
            auto inv = writeNoise (dir, "vca_inv", 48000.0, 2.0, 9, -0.5f);
            auto e = newEdit (engine, dir, "vcapdc", 2);
            auto tracks = te::getAudioTracks (*e);
            tracks[0]->insertWaveClip ("n", src, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
            tracks[1]->insertWaveClip ("i", inv, { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} }, false);
            tracks[0]->pluginList.insertPlugin (e->getPluginCache().createNewPlugin (LatencyTestPlugin::xmlTypeName, {}), 0, nullptr);
            lk::Follower f (*e, nullptr);
            auto* vca = lk::newVca (*e, { tracks[0], tracks[1] });
            if (vca) vca->getVolumePlugin()->setVolumeDb (-6.0f);
            f.flush();
            auto out = renderTracks (engine, *e, te::getAllTracks (*e), dir.getChildFile ("vcapdc.wav"), 48000.0, 2.0);
            const double resid = out.getNumSamples() > 0 ? (double) out.getMagnitude ((int) (0.2 * 48000.0), (int) (1.8 * 48000.0)) : 1.0;
            std::cout << "        VCA with a 1000-sample insert on one member: residual " << resid << std::endl;
            check (vca != nullptr && resid < 1.0e-6, "VCA: delay compensation unchanged (a latent member still nulls against its partner)");
        }
    }
}

namespace renderreadytest
{
    // the soak test's stall: a render begun while a reversed clip's copy was still to be made waited for it forever
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto file = dir.getChildFile ("renderready.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto tr = te::getAudioTracks (*edit);
        // fresh files, so no copy of them exists yet
        const auto stamp = juce::String (juce::Time::currentTimeMillis());
        auto a = tr[0]->insertWaveClip ("a", safetest::tone (dir.getChildFile ("rr-a-" + stamp + ".wav"), 523.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        if (a == nullptr) { check (false, "Render readiness: a clip to reverse"); return; }
        a->setIsReversed (true);
        const bool waiting = ! tonkori::renderready::pending (*edit).isEmpty();
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto missing = tonkori::renderready::waitFor (*edit, false, 20.0);
        const double waited = juce::Time::getMillisecondCounterHiRes() - t0;
        std::cout << "        a reversed clip's copy: " << (waiting ? "to be made" : "already there") << ", ready after " << (int) waited << " ms" << std::endl;
        check (missing.isEmpty(), "Render readiness: a just-reversed clip's copy is made before the render (" + juce::String ((int) waited) + " ms)");
        const auto out = renderEdit (engine, *edit, dir.getChildFile ("rr-out.wav"), 48000.0, 1.0);
        check (out.getNumSamples() > 0 && out.getMagnitude (0, out.getNumSamples()) > 0.05f, "Render readiness: then the render plays the reversed clip");

        // the engine's own limit: a render that cannot have its copy (this thread is the one that would start it)
        // stops with no file after its limit, instead of waiting forever
        auto b = tr[1]->insertWaveClip ("b", safetest::tone (dir.getChildFile ("rr-b-" + stamp + ".wav"), 659.0), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        if (b == nullptr) return;
        b->setIsReversed (true);
        te::Renderer::Parameters p (*edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { tr[1] });
        p.destFile = dir.getChildFile ("rr-limit.wav");
        p.destFile.deleteFile();
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (1.0) };
        p.maxSecondsWaitingForSources = 2.0;
        const auto t1 = juce::Time::getMillisecondCounterHiRes();
        const auto made = te::Renderer::renderToFile ("limit", p);
        const double took = juce::Time::getMillisecondCounterHiRes() - t1;
        std::cout << "        a render whose copy cannot be made: stopped after " << (int) took << " ms, file " << (made.existsAsFile() ? "written" : "none") << std::endl;
        check (! made.existsAsFile() && took < 10000.0, "Render readiness: a render whose clip copy never comes stops after its limit (patch 0014), with no file");
    }
}

namespace librarytest
{
    // Build 51, row 1: save two items, reopen, recall both; an item recalled in another session loads without missing files
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace lib = tonkori::library;
        const auto folderA = dir.getChildFile ("lib-a"), folderB = dir.getChildFile ("lib-b"), shared = dir.getChildFile ("lib-shared");
        for (auto f : { folderA, folderB, shared }) { f.deleteRecursively(); f.createDirectory(); }
        const auto fileA = folderA.getChildFile ("A.tracktionedit");
        auto a = te::createEmptyEdit (engine, fileA);
        a->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*a).save (true, true, false);
        folderA.getChildFile ("Audio Files").createDirectory();
        const auto toneFile = safetest::tone (folderA.getChildFile ("Audio Files/lib tone.wav"), 440.0);
        auto clip = te::getAudioTracks (*a)[0]->insertWaveClip ("Kick", toneFile, { { te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (3.0) }, {} }, false);
        if (clip == nullptr) { check (false, "Library: a clip to save"); return; }

        juce::ValueTree group ("CLIPGROUP");
        group.appendChild (clip->state.createCopy(), nullptr);
        juce::ValueTree mixer ("MIXERPRESET");
        mixer.setProperty ("note", "two faders", nullptr);
        auto i1 = lib::add (*a, "clipGroup", "Kick hit", group, nullptr);
        auto i2 = lib::add (*a, "mixerPreset", "Rough mix", mixer, nullptr);
        const auto id1 = i1[lib::idProp].toString(), id2 = i2[lib::idProp].toString();
        te::EditFileOperations (*a).writeToFile (fileA, false);

        auto again = te::loadEditFromFile (engine, fileA);
        bool ok = again != nullptr;
        if (ok)
        {
            auto r1 = lib::find (*again, id1), r2 = lib::find (*again, id2);
            ok = r1.isValid() && r2.isValid() && r1[lib::nameProp].toString() == "Kick hit" && r2[lib::kindProp].toString() == "mixerPreset"
                 && (int) r1[lib::versionProp] == lib::currentVersion && r1[lib::createdProp].toString().isNotEmpty()
                 && lib::filesOf (*again, r1).size() == 1 && lib::filesOf (*again, r1)[0].existsAsFile()
                 && lib::payloadOf (r2)["note"].toString() == "two faders";
        }
        check (ok, "Library: two items saved, reopened and recalled, each with its id, name, kind, date, version and content");

        const auto exported = lib::exportItem (*a, i1, shared);
        check (exported.existsAsFile() && shared.getChildFile ("Kick hit Audio/lib tone.wav").existsAsFile(),
               "Library: an item exported to the shared folder, with its audio beside it");

        const auto fileB = folderB.getChildFile ("B.tracktionedit");
        auto b = te::createEmptyEdit (engine, fileB);
        b->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*b).save (true, true, false);
        juce::String error;
        auto imported = lib::importItem (*b, exported, nullptr, &error);
        auto files = imported.isValid() ? lib::filesOf (*b, imported) : juce::Array<juce::File>();
        // Build 52 (the global library default): the session refers to the library's audio where it lies, not a copy
        bool inside = files.size() == 1 && files[0].existsAsFile() && files[0].isAChildOf (exported.getParentDirectory());
        // and once more after the session is saved and reopened
        te::EditFileOperations (*b).writeToFile (fileB, false);
        auto b2 = te::loadEditFromFile (engine, fileB);
        auto items2 = b2 != nullptr ? lib::items (*b2, "clipGroup") : juce::Array<juce::ValueTree>();
        inside = inside && items2.size() == 1 && lib::filesOf (*b2, items2[0]).size() == 1 && lib::filesOf (*b2, items2[0])[0].existsAsFile();
        check (inside, "Library: the item recalled in another session loads without missing files (its audio used where it lies in the library)"
                       + (error.isNotEmpty() ? " (" + error + ")" : juce::String()));
    }
}

namespace clipgrouptest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace cg = tonkori::clipgroups;
        namespace lib = tonkori::library;
        const auto folder = dir.getChildFile ("cg-a");
        folder.deleteRecursively(); folder.getChildFile ("Audio Files").createDirectory();
        const auto file = folder.getChildFile ("A.tracktionedit");
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (3);
        te::EditFileOperations (*edit).save (true, true, false);
        const auto tone = safetest::tone (folder.getChildFile ("Audio Files/cg tone.wav"), 220.0);
        auto tr = te::getAudioTracks (*edit);
        juce::Array<te::Clip*> clips;
        const double starts[] = { 1.0, 1.5, 2.0 };
        for (int i = 0; i < 3; ++i)
            if (auto c = tr[i]->insertWaveClip ("c" + juce::String (i), tone, { { te::TimePosition::fromSeconds (starts[i]), te::TimePosition::fromSeconds (starts[i] + 2.0) }, {} }, false))
                clips.add (c.get());
        if (clips.size() != 3) { check (false, "Clip groups: three clips"); return; }
        const auto id = cg::group (clips, nullptr);
        te::SelectableList sel; sel.add (clips[1]);
        auto more = cg::expand (*edit, sel);
        check (id.isNotEmpty() && more.size() == 2 && more.contains (clips[0]) && more.contains (clips[2]), "Clip groups: selecting one clip selects its group");

        // move the whole selection by 1 s, as a drag of the selection does
        for (auto* c : clips) c->setStart (c->getPosition().getStart() + te::TimeDuration::fromSeconds (1.0), false, true);
        bool inStep = true;
        for (int i = 0; i < 3; ++i) inStep = inStep && std::abs (clips[i]->getPosition().getStart().inSeconds() - (starts[i] + 1.0)) < 1e-9;
        check (inStep, "Clip groups: moved, positions stay in step");

        te::SelectableList one; one.add (clips[0]);
        cg::split (*edit, one, te::TimePosition::fromSeconds (3.5), nullptr);
        auto left = cg::members (*edit, id);
        juce::StringArray others;
        for (auto* t : tr) for (auto* c : t->getClips()) if (cg::idOf (*c).isNotEmpty() && cg::idOf (*c) != id) others.addIfNotAlreadyThere (cg::idOf (*c));
        auto right = others.size() == 1 ? cg::members (*edit, others[0]) : juce::Array<te::Clip*>();
        bool splitOk = left.size() == 3 && right.size() == 3;
        for (auto* c : left) splitOk = splitOk && std::abs (c->getPosition().getEnd().inSeconds() - 3.5) < 1e-6;
        for (auto* c : right) splitOk = splitOk && std::abs (c->getPosition().getStart().inSeconds() - 3.5) < 1e-6;
        for (int i = 0; i < 3 && splitOk; ++i) splitOk = std::abs (left[i]->getPosition().getStart().inSeconds() - (starts[i] + 1.0)) < 1e-9;
        check (splitOk, "Clip groups: split from one clip, every clip of the group splits; the pieces after it are a group of their own ("
                        + juce::String (left.size()) + " + " + juce::String (right.size()) + ")");

        juce::Array<te::Clip*> copies;
        for (auto* c : left) if (auto n = te::duplicateClip (*c)) copies.add (n.get());
        cg::regroup (copies, nullptr);
        check (copies.size() == 3 && cg::idOf (*copies[0]) != id && cg::idOf (*copies[0]) == cg::idOf (*copies[2]) && cg::members (*edit, id).size() == 3,
               "Clip groups: copies form a group of their own; the original group is unchanged");
        for (auto* c : copies) c->removeFromParent();

        // saved to the library, exported, and inserted in another session: relative positions kept
        auto item = cg::saveToLibrary (*edit, id, "Three hits", nullptr);
        const auto shared = dir.getChildFile ("cg-shared");
        shared.deleteRecursively();
        const auto exported = lib::exportItem (*edit, item, shared);
        const auto folderB = dir.getChildFile ("cg-b");
        folderB.deleteRecursively(); folderB.createDirectory();
        auto b = te::createEmptyEdit (engine, folderB.getChildFile ("B.tracktionedit"));
        b->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*b).save (true, true, false);
        auto imported = lib::importItem (*b, exported, nullptr);
        auto made = imported.isValid() ? cg::insertPayload (*b, lib::payloadOf (imported), te::TimePosition::fromSeconds (10.0), *te::getAudioTracks (*b)[0], nullptr)
                                       : juce::Array<te::Clip*>();
        bool placed = made.size() == 3 && te::getAudioTracks (*b).size() == 3;
        for (int i = 0; i < made.size() && placed; ++i)
        {
            auto* c = made[i];
            const int ti = te::getAudioTracks (*b).indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack()));
            placed = ti == i && std::abs (c->getPosition().getStart().inSeconds() - (10.0 + (starts[i] - 1.0))) < 1e-6
                     && dynamic_cast<te::AudioClipBase*> (c) != nullptr && dynamic_cast<te::AudioClipBase*> (c)->getAudioFile().isValid()
                     && cg::idOf (*c).isNotEmpty() && cg::idOf (*c) == cg::idOf (*made[0]);
        }
        check (placed, "Clip groups: a group saved to the library and inserted in another session keeps its relative positions, tracks and audio");
    }
}

namespace cliplisttest
{
    // Build 51, row 3: filter 200 clips by name; Replace Clip keeps position, fades and gain; Undo restores the source
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace cl = tonkori::cliplist;
        const auto folder = dir.getChildFile ("cl");
        folder.deleteRecursively(); folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("CL.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        te::EditFileOperations (*edit).save (true, true, false);
        const auto a = safetest::tone (folder.getChildFile ("cl-a.wav"), 300.0), b = safetest::tone (folder.getChildFile ("cl-b.wav"), 600.0);
        auto tr = te::getAudioTracks (*edit);
        for (int i = 1; i <= 100; ++i)
            for (int k = 0; k < 2; ++k)
                if (auto c = tr[k]->insertWaveClip ((k == 0 ? "Kick " : "Snare ") + juce::String (i).paddedLeft ('0', 3), a,
                                                    { { te::TimePosition::fromSeconds (i * 1.1), te::TimePosition::fromSeconds (i * 1.1 + 0.5) }, {} }, false))
                    juce::ignoreUnused (c);
        const auto all = cl::entries (*edit);
        int clips = 0; for (auto& x : all) clips += x.wholeFile() ? 0 : 1;
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto found = cl::filter (all, "snare 05");
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        std::cout << "        Clip List: " << clips << " clips, filter \"snare 05\" keeps " << found.size() << " in " << juce::String (ms, 2) << " ms" << std::endl;
        bool names = found.size() == 10;
        for (auto& x : found) names = names && x.name.startsWith ("Snare 05");
        check (clips == 200 && names, "Clip List: 200 clips, filtered by name to the 10 that match");

        auto* clip = dynamic_cast<te::AudioClipBase*> (tr[0]->getClips()[4]);
        if (clip == nullptr) { check (false, "Clip List: a clip to replace"); return; }
        clip->setFadeIn (te::TimeDuration::fromSeconds (0.1));
        clip->setFadeOut (te::TimeDuration::fromSeconds (0.2));
        clip->setGainDB (-3.0f);
        const auto pos = clip->getPosition();
        cl::Entry with;
        for (auto& x : cl::entries (*edit)) if (x.wholeFile() && x.source == b) with = x;
        if (with.source == juce::File()) { with.source = b; with.name = "cl-b"; }
        auto& um = edit->getUndoManager();
        um.beginNewTransaction ("Replace clip");
        const bool replaced = cl::replace (*clip, with, &um);
        const bool kept = clip->getPosition().getStart() == pos.getStart() && clip->getPosition().getLength() == pos.getLength()
                          && clip->getPosition().getOffset() == pos.getOffset()
                          && std::abs (clip->getFadeIn().inSeconds() - 0.1) < 1e-9 && std::abs (clip->getFadeOut().inSeconds() - 0.2) < 1e-9
                          && std::abs (clip->getGainDB() + 3.0f) < 1e-6f;
        check (replaced && clip->getSourceFileReference().getFile() == b && kept,
               "Replace Clip: the clip plays the new file, with its position, fades and gain unchanged");
        um.undo();
        check (clip->getSourceFileReference().getFile() == a, "Replace Clip: Undo restores the source");
    }
}

namespace presettest
{
    // Build 51, row 4: a track preset recalled on an empty track nulls against the original; a mixer preset restores
    // every fader, pan and send
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace pr = tonkori::presets;
        auto edit = foldertest::twoTones (engine, dir, "presets");
        auto tr = te::getAudioTracks (*edit);
        auto *a = tr[0], *b = tr[1];
        // B plays the same clip as A, on its own default chain
        for (auto* c : b->getClips()) c->removeFromParent();
        b->insertWaveClip ("a", dir.getChildFile ("fold-a.wav"), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
        b->getVolumePlugin()->setPan (0.0f);
        // A: an EQ with its settings changed, fader, pan, and volume automation
        auto eq = edit->getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {});
        a->pluginList.insertPlugin (eq, 0, nullptr);
        int n = 0;
        for (auto* p : eq->getAutomatableParameters()) if (n++ < 4) p->setParameter (p->valueRange.convertFrom0to1 (0.3f + 0.1f * n), juce::sendNotification);
        a->getVolumePlugin()->setVolumeDb (-4.0f);
        a->getVolumePlugin()->setPan (0.3f);
        auto& c = a->getVolumePlugin()->volParam->getCurve();
        c.addPoint (te::TimePosition(), te::decibelsToVolumeFaderPosition (-4.0f), 0.0f, nullptr);
        c.addPoint (te::TimePosition::fromSeconds (1.0), te::decibelsToVolumeFaderPosition (-14.0f), 0.0f, nullptr);

        const auto payload = pr::trackPayload (*a, true);
        pr::recallTrack (*b, payload, nullptr);
        auto ra = renderTracks (engine, *edit, { a }, dir.getChildFile ("preset-a.wav"), 48000.0, 1.0);
        auto rb = renderTracks (engine, *edit, { b }, dir.getChildFile ("preset-b.wav"), 48000.0, 1.0);
        const double d = foldertest::maxDiff (ra, rb);
        std::cout << "        track preset recalled on a track with the same clip: max diff " << d << ", peak " << ra.getMagnitude (0, ra.getNumSamples()) << std::endl;
        check (d == 0.0 && ra.getMagnitude (0, ra.getNumSamples()) > 0.01f, "Track preset: recalled on an empty track, it nulls against the original (EQ, fader, pan, automation)");
        check (pr::trackPayload (*a, false).getChildWithName ("PLUGIN").isValid() && ! pr::trackPayload (*a, false).toXmlString().contains ("AUTOMATIONCURVE ")
               && payload.toXmlString().contains ("AUTOMATIONCURVE"), "Track preset: automation comes along only when asked");

        // mixer preset
        auto* bus1 = tonkori::routing::createBus (*edit, "FX1");
        auto* bus2 = tonkori::routing::createBus (*edit, "FX2");
        const int b1 = tonkori::routing::busNumberOf (*bus1), b2 = tonkori::routing::busNumberOf (*bus2);
        tonkori::routing::addSend (*a, b1, false, -6.0f);
        tonkori::routing::addSend (*a, b2, true, -12.0f);
        tonkori::routing::addSend (*b, b1, false, -3.0f);
        b->getVolumePlugin()->setVolumeDb (-7.5f);
        b->getVolumePlugin()->setPan (-0.6f);
        edit->getMasterVolumePlugin()->setVolumeDb (-1.5f);
        const auto mix = pr::mixerPayload (*edit);
        auto snapshot = [&]
        {
            juce::StringArray r;
            for (auto* t : te::getAudioTracks (*edit))
            {
                r.add (t->getName() + " " + juce::String (t->getVolumePlugin()->getSliderPos(), 6) + " " + juce::String (t->getVolumePlugin()->getPan(), 6));
                for (auto& s : tonkori::routing::sendsOf (*t)) r.add ("  send " + juce::String (s.plugin->busNumber.get()) + " " + juce::String (s.plugin->getGainDb(), 4));
            }
            r.add ("master " + juce::String (edit->getMasterVolumePlugin()->getSliderPos(), 6));
            return r.joinIntoString ("\n");
        };
        const auto before = snapshot();
        for (auto* t : te::getAudioTracks (*edit))
        {
            t->getVolumePlugin()->setVolumeDb (0.0f);
            t->getVolumePlugin()->setPan (0.0f);
            for (auto& s : tonkori::routing::sendsOf (*t)) s.plugin->setGainDb (0.0f);
        }
        edit->getMasterVolumePlugin()->setVolumeDb (0.0f);
        const int set = pr::recallMixer (*edit, mix, nullptr);
        const auto after = snapshot();
        check (set == te::getAudioTracks (*edit).size() && after == before, "Mixer preset: recalled, every fader, pan and send matches (" + juce::String (set) + " strips)");
    }
}

namespace beatdetectivetest
{
    // Build 51, row 5: conform a four-track drum loop: attacks within 1 ms of the grid, the lag between every pair of
    // tracks (by cross-correlation) unchanged
    inline juce::File clicksFile (const juce::File& f, double fs, double seconds, const std::vector<double>& at, float level)
    {
        juce::AudioBuffer<float> b (1, (int) (fs * seconds));
        b.clear();
        for (auto t : at)
        {
            const int i0 = (int) std::llround (t * fs);
            for (int k = 0; k < (int) (0.04 * fs) && i0 + k < b.getNumSamples(); ++k)        // a sharp attack, a 40 ms decay
                b.setSample (0, i0 + k, level * (float) std::exp (-k / (0.006 * fs)) * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 180.0 * k / fs + 1.2));
        }
        juce::WavAudioFormat fmt;
        f.deleteFile();
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), fs, 1, 32, {}, 0)); w != nullptr)
            { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        return f;
    }

    inline std::vector<double> edges (const juce::AudioBuffer<float>& b, double fs, int count, double near0, double step)
    {
        std::vector<double> r;
        for (int k = 0; k < count; ++k)
        {
            const int a = std::max (0, (int) ((near0 + k * step - 0.05) * fs)), z = std::min (b.getNumSamples(), (int) ((near0 + k * step + 0.05) * fs));
            float peak = 0;
            for (int i = a; i < z; ++i) peak = std::max (peak, std::abs (b.getSample (0, i)));
            for (int i = a; i < z; ++i) if (peak > 0 && std::abs (b.getSample (0, i)) >= 0.25f * peak) { r.push_back (i / fs); break; }
        }
        return r;
    }

    inline int lagOf (const juce::AudioBuffer<float>& x, const juce::AudioBuffer<float>& y, int maxLag)
    {
        double best = -1e30; int at = 0;
        const int n = std::min (x.getNumSamples(), y.getNumSamples());
        for (int l = -maxLag; l <= maxLag; ++l)
        {
            double s = 0;
            for (int i = std::max (0, -l); i < n && i + l < n; i += 2) s += (double) x.getSample (0, i) * y.getSample (0, i + l);
            if (s > best) { best = s; at = l; }
        }
        return at;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace bd = tonkori::beatdetective;
        const double fs = 48000.0;
        const auto folder = dir.getChildFile ("bd");
        folder.deleteRecursively(); folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("BD.tracktionedit"));
        edit->ensureNumberOfAudioTracks (4);
        tonkori::EngineProfile::applyToEdit (*edit);
        tonkori::tempo::setSessionTempo (*edit, 120.0);
        te::EditFileOperations (*edit).save (true, true, false);
        // one loose performance, heard by four mics: the kick first, the others a little later
        const double jitter[] = { 0.012, -0.009, 0.015, -0.004, 0.007, -0.013, 0.010 };
        const double delay[] = { 0.0, 0.0005, 0.0012, 0.002 };
        const char* names[] = { "Kick", "Snare", "Hat", "Room" };
        auto tr = te::getAudioTracks (*edit);
        std::vector<juce::AudioBuffer<float>> before;
        for (int t = 0; t < 4; ++t)
        {
            std::vector<double> at;
            for (int k = 0; k < 7; ++k) at.push_back (0.5 * (k + 1) + jitter[k] + delay[t]);
            auto f = clicksFile (folder.getChildFile (juce::String (names[t]) + ".wav"), fs, 4.5, at, 0.5f - 0.08f * t);
            tr[t]->setName (names[t]);
            tr[t]->insertWaveClip (names[t], f, { { te::TimePosition(), te::TimePosition::fromSeconds (4.5) }, {} }, false);
        }
        for (int t = 0; t < 4; ++t) before.push_back (renderTracks (engine, *edit, { tr[t] }, folder.getChildFile ("before" + juce::String (t) + ".wav"), fs, 4.5));

        juce::Array<te::AudioTrack*> group { tr[0], tr[1], tr[2], tr[3] };
        const auto beats = bd::analyse (group, { te::TimePosition(), te::TimePosition::fromSeconds (4.5) });
        double worstMarker = 0;
        for (size_t k = 0; k < beats.size() && k < 7; ++k) worstMarker = std::max (worstMarker, std::abs (beats[k] - (0.5 * (double) (k + 1) + jitter[k])));
        check (beats.size() == 7 && worstMarker < 0.0005, "Beat Detective: the four tracks analysed as one group give one beat marker per hit, on the first mic's attack ("
                                                         + juce::String ((int) beats.size()) + " markers, worst " + juce::String (worstMarker * 1000.0, 3) + " ms)");
        bd::Settings s;
        s.gridBeats = 1.0;
        const int moved = bd::conform (*edit, group, beats, s);
        std::vector<juce::AudioBuffer<float>> after;
        for (int t = 0; t < 4; ++t) after.push_back (renderTracks (engine, *edit, { tr[t] }, folder.getChildFile ("after" + juce::String (t) + ".wav"), fs, 4.5));
        const auto hits = edges (after[0], fs, 7, 0.5, 0.5);
        double worst = 0;
        for (size_t k = 0; k < hits.size(); ++k) worst = std::max (worst, std::abs (hits[k] - 0.5 * (double) (k + 1)));
        std::cout << "        conformed: " << moved << " pieces moved; the kick's attacks within " << juce::String (worst * 1000.0, 3) << " ms of the grid" << std::endl;
        check (hits.size() == 7 && worst <= 0.001, "Beat Detective: conformed to quarter notes, every attack lands within 1 ms of the grid");
        juce::String lags;
        bool same = true;
        for (int i = 0; i < 4; ++i)
            for (int j = i + 1; j < 4; ++j)
            {
                const int l0 = lagOf (before[(size_t) i], before[(size_t) j], 240), l1 = lagOf (after[(size_t) i], after[(size_t) j], 240);
                same = same && l0 == l1;
                lags << names[i] << "-" << names[j] << " " << l0 << ">" << l1 << " ";
            }
        std::cout << "        lags in samples, before > after: " << lags << std::endl;
        check (same, "Beat Detective: the lag between every pair of tracks, by cross-correlation, is unchanged");
    }
}

namespace autosnaptest
{
    // Build 51, row 6: snapshot, edit three lanes, recall: the automation is the snapshot's, compared by value.
    // An isolated lane is untouched by a write pass.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace as = tonkori::autosnap;
        namespace au = tonkori::automation;
        namespace am = tonkori::automodes;
        const auto file = dir.getChildFile ("autosnap.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (3);
        tonkori::EngineProfile::applyToEdit (*edit);
        auto tr = te::getAudioTracks (*edit);
        auto& um = edit->getUndoManager();
        auto* vol0 = tr[0]->getVolumePlugin()->volParam.get();
        auto* pan1 = tr[1]->getVolumePlugin()->panParam.get();
        auto* vol2 = tr[2]->getVolumePlugin()->volParam.get();
        auto pos = [] (float db) { return te::decibelsToVolumeFaderPosition (db); };
        auto at = [] (double s) { return te::TimePosition::fromSeconds (s); };
        vol0->getCurve().addPoint (at (0.0), pos (0.0f), 0.0f, &um);
        vol0->getCurve().addPoint (at (1.5), pos (-9.0f), 0.3f, &um);
        vol0->getCurve().addPoint (at (3.25), pos (-2.5f), 0.0f, &um);
        pan1->getCurve().addPoint (at (0.5), -0.7f, 0.0f, &um);
        pan1->getCurve().addPoint (at (2.0), 0.4f, -0.2f, &um);
        const auto v0 = as::pointsOf (vol0->getCurve()), p1 = as::pointsOf (pan1->getCurve());
        te::EditFileOperations (*edit).save (true, true, false);

        um.beginNewTransaction ("snapshot");
        auto first = as::take (*edit, "Verse", &um);
        check (as::lanesIn (tonkori::library::payloadOf (first)) == 2, "Automation snapshot: it holds every lane with points (2 here)");

        // edit three lanes: move points on one, clear another, write a lane that had nothing
        um.beginNewTransaction ("edit three lanes");
        vol0->getCurve().movePoint (*vol0, 1, at (1.7), pos (-14.0f), false, &um);
        vol0->getCurve().addPoint (at (2.5), pos (-20.0f), 0.0f, &um);
        pan1->getCurve().clear (&um);
        vol2->getCurve().addPoint (at (1.0), pos (-6.0f), 0.0f, &um);
        check (! as::matches (*edit, tonkori::library::payloadOf (first)), "Automation snapshot: after editing three lanes, the session no longer matches it");
        um.beginNewTransaction ("second snapshot");
        auto second = as::take (*edit, "Chorus", &um);

        um.beginNewTransaction ("recall");
        const auto r = as::recall (*edit, tonkori::library::payloadOf (first), &um);
        juce::String diff;
        const bool same = as::matches (*edit, tonkori::library::payloadOf (first), &diff);
        check (same && r.changed == 3 && as::pointsOf (vol0->getCurve()) == v0 && as::pointsOf (pan1->getCurve()) == p1 && vol2->getCurve().getNumPoints() == 0,
               "Automation snapshot: recalled, all three lanes are identical to the snapshot, compared by value (" + juce::String (r.changed) + " lanes changed"
               + (diff.isNotEmpty() ? ", differs on " + diff : juce::String()) + ")");

        auto versions = as::versions (*edit);
        check (versions.size() == 2 && versions[0] == second && versions[1] == first, "Automation versions: the list holds both snapshots, newest first");
        um.beginNewTransaction ("recall second");
        as::recall (*edit, tonkori::library::payloadOf (second), &um);
        check (as::matches (*edit, tonkori::library::payloadOf (second)), "Automation versions: recalling the other version gives its automation exactly");
        um.undo();
        check (as::matches (*edit, tonkori::library::payloadOf (first)), "Automation versions: one Undo takes a recall back");

        // isolate: the engine never records the lane, a Write pass leaves it, and a recall skips it
        um.beginNewTransaction ("isolate");
        au::setIsolated (*vol0, true, &um);
        check (au::isolated (*vol0) && ! au::isolated (*pan1) && te::getAutomationMode (*vol0) == te::AutomationMode::read
               && te::getAutomationMode (*pan1) != te::AutomationMode::read,
               "Isolate: the engine treats an isolated lane as read-only and the others as written");
        // a real pass: the transport playing, writing on, a touch on each control, as a person's hands make them
        auto& arm = edit->getAutomationRecordManager();
        {
            auto& tcp = edit->getTransport();
            tcp.ensureContextAllocated();
            tcp.setPosition (te::TimePosition());
            arm.setWritingAutomation (true);
            tcp.play (false);
            const auto playStarted = juce::Time::getMillisecondCounter();
            while (! tcp.isPlaying() && juce::Time::getMillisecondCounter() - playStarted < 2000) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            const bool playing = tcp.getCurrentPlaybackContext() != nullptr && tcp.getCurrentPlaybackContext()->isPlaying();
            const int panPointsBefore = pan1->getCurve().getNumPoints();
            vol0->parameterChangeGestureBegin();
            pan1->parameterChangeGestureBegin();
            const bool volRec = arm.isParameterRecording (vol0), panRec = arm.isParameterRecording (pan1);
            tr[0]->getVolumePlugin()->setVolumeDb (-27.0f);
            pan1->setParameter (0.6f, juce::sendNotificationSync);
            vol0->parameterChangeGestureEnd();
            pan1->parameterChangeGestureEnd();
            tcp.stop (false, true);
            arm.punchOut (false);
            arm.setWritingAutomation (false);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            juce::ignoreUnused (panPointsBefore);
            // the points themselves need the playhead moving (no audio device here); the robot checks them in the app
            check (playing && panRec, "Automation Touch (regression: every track's engine mode read as Read, so nothing was recorded): "
                                      "a control touched while the transport plays and writes is recorded");
            check (playing && ! volRec && panRec, juce::String ("Isolate: when a touch begins while the transport plays and writes, the engine records the other lane and not the isolated one")
                                                  + (playing ? "" : " (the transport did not play here)"));
        }

        const auto volBefore = as::pointsOf (vol0->getCurve());
        const auto panBefore = as::pointsOf (pan1->getCurve());
        auto& tc = edit->getTransport();
        tc.setPosition (te::TimePosition());
        {
            am::Pass write (*edit, am::Mode::write);
            tc.setPosition (at (1.0));
            write.touched (*vol0);
            write.touched (*pan1);
            // the engine writes the other lane's moves (the isolated one it does not record)
            pan1->getCurve().addPoint (at (1.0), 0.0f, 0.0f, &um);
            pan1->getCurve().addPoint (at (1.5), 0.9f, 0.0f, &um);
            tr[0]->getVolumePlugin()->setVolumeDb (-30.0f);
            tc.setPosition (at (2.0));
            write.released (*vol0);
            write.released (*pan1);
            write.finish (4.0);
        }
        check (as::pointsOf (vol0->getCurve()) == volBefore && as::pointsOf (pan1->getCurve()) != panBefore,
               "Isolate: a Write pass leaves the isolated lane identical, point for point, and writes the other");

        // with the transport stopped, moving the control of a one-point lane moves that point; not when isolated
        tc.ensureContextAllocated();
        um.beginNewTransaction ("one-point lanes");
        vol2->getCurve().clear (&um);
        vol2->getCurve().addPoint (at (1.0), pos (-6.0f), 0.0f, &um);
        auto* pan2 = tr[2]->getVolumePlugin()->panParam.get();
        pan2->getCurve().addPoint (at (1.0), 0.0f, 0.0f, &um);
        au::setIsolated (*vol2, true, &um);
        tr[2]->getVolumePlugin()->setVolumeDb (-24.0f);
        tr[2]->getVolumePlugin()->setPan (0.5f);
        const bool panFollowed = std::abs (pan2->getCurve().getPointValue (0) - 0.5f) < 1e-4f;
        const bool volKept = std::abs (vol2->getCurve().getPointValue (0) - pos (-6.0f)) < 1e-6f;
        check (panFollowed && volKept, "Isolate: moving the fader of an isolated one-point lane does not rewrite its point (the pan lane, not isolated, follows its control)");

        // a recall skips the isolated lane and says so
        um.beginNewTransaction ("recall with isolate");
        const auto keep = as::pointsOf (vol0->getCurve());
        const auto r2 = as::recall (*edit, tonkori::library::payloadOf (second), &um);
        check (as::pointsOf (vol0->getCurve()) == keep && r2.isolatedKept >= 1 && as::matches (*edit, tonkori::library::payloadOf (second)),
               "Isolate: recalling a snapshot leaves the isolated lane as it is and sets every other lane (" + juce::String (r2.isolatedKept) + " kept)");

        // saved and reopened: both snapshots and the isolation are there
        te::EditFileOperations (*edit).save (true, true, false);
        auto again = te::loadEditFromFile (engine, file);
        auto tr2 = te::getAudioTracks (*again);
        check (again != nullptr && as::versions (*again).size() == 2 && au::isolated (*tr2[0]->getVolumePlugin()->volParam)
               && ! au::isolated (*tr2[1]->getVolumePlugin()->panParam),
               "Automation snapshots and isolated lanes are saved with the session and reopened");
        um.beginNewTransaction ("release");
        au::setIsolated (*vol0, false, &um);
        check (te::getAutomationMode (*vol0) != te::AutomationMode::read, "Isolate off: the lane is written again");
    }
}

namespace multiexporttest
{
    // Build 51, row 7: WAV 24-bit 96 kHz, WAV 16-bit 44.1 kHz and MP3 in one run; the log shows one render pass;
    // every file opens and carries its metadata
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace mx = tonkori::multiexport;
        namespace cd = tonkori::codec;
        auto edit = foldertest::twoTones (engine, dir, "multi-export");
        te::EditFileOperations (*edit).save (true, true, false);
        const auto folder = dir.getChildFile ("multi-export-out");
        folder.deleteRecursively();
        int renders = 0;
        auto render = [&] (const juce::File& dest)
        {
            ++renders;
            te::Renderer::Parameters p (*edit);
            p.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
            p.destFile = dest;
            p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
            p.bitDepth = 32;
            p.sampleRateForAudio = 48000.0;
            p.blockSizeForAudio = 512;
            p.time = { 0_tp, te::TimePosition::fromSeconds (1.0) };
            p.usePlugins = true;
            p.useMasterPlugins = true;
            p.canRenderInMono = false;
            return te::Renderer::renderToFile ("render", p);
        };
        const bool haveMp3 = cd::available (cd::Kind::mp3);
        std::vector<mx::Target> targets { { cd::Kind::wav, 24, 0, 96000 }, { cd::Kind::wav, 16, 0, 44100 } };
        if (haveMp3) targets.push_back ({ cd::Kind::mp3, 0, 320, 44100 });
        cd::Options meta;
        meta.title = "Multi Export Mix";
        meta.description = "Tonkori session multi-export";
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;
        const auto rep = mx::run (render, targets, folder, "Mix", meta, 3600.0 + 2.5, tonkori::dither::Shape::flat, fm,
                                  [] (const juce::String&, std::function<bool (std::function<bool (double)>)> fn) { return fn ([] (double) { return true; }); });
        const auto logText = rep.logFile.loadFileAsString();
        std::cout << logText.replace ("\n", "\n          ").trimEnd() << std::endl;
        int passLines = 0;
        for (auto& l : juce::StringArray::fromLines (logText)) if (l.startsWith ("Render pass")) ++passLines;
        check (renders == 1 && passLines == 1 && rep.renderPasses == 1, "Multi-format export: one run, one render pass (the log says so: "
                                                                         + juce::String (passLines) + " render line; " + juce::String (renders) + " render)");
        check (haveMp3, "Multi-format export: this build writes MP3");
        check (rep.error.isEmpty() && rep.files.size() == (int) targets.size(), "Multi-format export: every file written ("
                                                                                + juce::String (rep.files.size()) + " of " + juce::String ((int) targets.size()) + ")"
                                                                                + (rep.error.isNotEmpty() ? ": " + rep.error : juce::String()));
        // every file opens as a player reads it, at its rate and word length, with its metadata
        juce::StringArray bad;
        const int wantRate[] { 96000, 44100, 44100 }, wantBits[] { 24, 16, 0 };
        for (int i = 0; i < rep.files.size(); ++i)
        {
            const auto pr = cd::probe (rep.files[i]);
            const bool wav = targets[(size_t) i].kind == cd::Kind::wav;
            juce::StringArray why;
            if (! pr.opened) why.add ("does not open");
            if (pr.rate != wantRate[i]) why.add (juce::String (pr.rate) + " Hz");
            if (wav && pr.bits != wantBits[i]) why.add (juce::String (pr.bits) + "-bit");
            if (pr.tags["title"] != meta.title) why.add ("title '" + pr.tags["title"] + "'");
            if (wav)
            {
                // the BWF chunk, as JUCE reads it (not FFmpeg, which wrote it)
                juce::WavAudioFormat wf;
                std::unique_ptr<juce::AudioFormatReader> r (wf.createReaderFor (rep.files[i].createInputStream().release(), true));
                const auto m = r != nullptr ? r->metadataValues : juce::StringPairArray();
                if (m[juce::WavAudioFormat::bwavDescription] != meta.description) why.add ("BWF description '" + m[juce::WavAudioFormat::bwavDescription] + "'");
                if (m[juce::WavAudioFormat::bwavTimeReference].getLargeIntValue() != (juce::int64) std::llround (3602.5 * wantRate[i]))
                    why.add ("BWF time reference " + m[juce::WavAudioFormat::bwavTimeReference]);
            }
            else if (pr.tags["comment"] != meta.description) why.add ("no description in its comment tag");
            if (std::abs (pr.seconds - 1.0) > 0.06) why.add ("length " + juce::String (pr.seconds, 3) + " s");
            if (why.size() > 0) bad.add (rep.files[i].getFileName() + ": " + why.joinIntoString (", "));
        }
        check (rep.files.size() > 0 && bad.isEmpty(), "Multi-format export: each file opens at its rate and word length, with its title, description and (WAV) time reference"
                                                       + (bad.isEmpty() ? juce::String() : " -- " + bad.joinIntoString ("; ")));
        // the same file as Export Mix makes on its own: the 16-bit 44.1 kHz one, sample for sample
        {
            const auto one = folder.getChildFile ("single.export-render.wav");
            auto f = render (one);
            const auto conv = folder.getChildFile ("single-44.wav"), q = folder.getChildFile ("single-44-16.wav"), out = folder.getChildFile ("single.wav");
            tonkori::src::resampleFile (f, conv, 44100, fm);
            tonkori::dither::requantiseFile (conv, q, 16, tonkori::dither::Shape::flat, fm);
            auto o = meta; o.bits = 16;
            cd::encode (q, out, cd::Kind::wav, o);
            double ra = 0, rb = 0;
            const auto a = readAll (out, ra), b = rep.files.size() > 1 ? readAll (rep.files[1], rb) : juce::AudioBuffer<float>();
            double diff = a.getNumSamples() == b.getNumSamples() ? 0.0 : 1.0;
            for (int c = 0; c < std::min (a.getNumChannels(), b.getNumChannels()) && diff == 0.0; ++c)
                for (int i = 0; i < a.getNumSamples(); ++i) diff = std::max (diff, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
            check (diff == 0.0, "Multi-format export: the 16-bit 44.1 kHz file is what Export Mix makes on its own, sample for sample (max difference "
                                + juce::String (diff * 32768.0, 2) + " LSB)");
            for (auto x : { one, f, conv, q, out }) x.deleteFile();
        }
    }
}

namespace abletonlinktest
{
    // Build 51, row 8: with Link off, the session tempo never changes. With it on, Tonkori and a Link test peer
    // hold tempo within 0.1 BPM.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace tw = tonkori::tempo;
        const auto file = dir.getChildFile ("link.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        tonkori::EngineProfile::applyToEdit (*edit);
        tw::setSessionTempo (*edit, 120.0);
        auto here = [&] { return edit->tempoSequence.getTempo (0)->getBpm(); };
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

        // another Link app on this machine, at 133 BPM
        ableton::Link peer (133.0);
        peer.enable (true);
        auto peerTempo = [&] { return peer.captureAppSessionState().tempo(); };
        auto setPeer = [&] (double bpm) { auto s = peer.captureAppSessionState(); s.setTempo (bpm, peer.clock().micros()); peer.commitAppSessionState (s); };

        // Link off (as it starts): nothing from the network reaches the session
        int changes = 0;
        struct Counter : juce::ValueTree::Listener
        {
            int& n; explicit Counter (int& c) : n (c) {}
            void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier& id) override { if (id == te::IDs::bpm) ++n; }
        } counter (changes);
        auto tempoTree = edit->state.getChildWithName (te::IDs::TEMPOSEQUENCE);
        tempoTree.addListener (&counter);
        tonkori::linksync::Sync sync (*edit);
        check (! sync.isEnabled(), "Ableton Link: off when a session opens");
        for (double bpm : { 133.0, 90.0, 151.5 }) { setPeer (bpm); pump (400); }
        check (here() == 120.0 && changes == 0, "Ableton Link off: the session tempo never changes while a peer on the network changes its tempo three times ("
                                                + juce::String (here(), 3) + " BPM, " + juce::String (changes) + " changes)");

        // on: it joins the session the peer is in, takes its tempo, and the two hold it together
        setPeer (133.0);
        sync.setEnabled (true);
        auto waitFor = [&] (std::function<bool()> ok, int ms) { for (int t = 0; t < ms && ! ok(); t += 50) pump (50); return ok(); };
        const bool met = waitFor ([&] { return sync.peers() >= 1; }, 8000);
        auto holds = [&] (double seconds)
        {
            double worst = 0;
            for (int i = 0; i < (int) (seconds * 10); ++i) { pump (100); worst = std::max (worst, std::abs (here() - peerTempo())); }
            return worst;
        };
        waitFor ([&] { return std::abs (here() - peerTempo()) < 0.1; }, 3000);
        const double joined = holds (1.5);
        std::cout << "        Link: " << sync.peers() << " peer(s); joined at " << juce::String (here(), 3) << " BPM, the peer at " << juce::String (peerTempo(), 3)
                  << " (worst " << juce::String (joined, 4) << " BPM apart over 1.5 s)" << std::endl;
        check (met && std::abs (here() - 133.0) < 0.1 && joined < 0.1, "Ableton Link on: it finds the peer, takes the session's tempo and holds it within 0.1 BPM");
        setPeer (97.5);
        waitFor ([&] { return std::abs (here() - 97.5) < 0.1; }, 3000);
        const double followed = holds (1.5);
        check (std::abs (here() - 97.5) < 0.1 && followed < 0.1, "Ableton Link on: the peer changes to 97.5 BPM and the session follows, within 0.1 BPM ("
                                                                 + juce::String (here(), 3) + ")");
        edit->tempoSequence.getTempo (0)->setBpm (140.0);
        waitFor ([&] { return std::abs (peerTempo() - 140.0) < 0.1; }, 3000);
        const double led = holds (1.5);
        check (std::abs (peerTempo() - 140.0) < 0.1 && led < 0.1, "Ableton Link on: a tempo set here (140 BPM) reaches the peer, and they hold it within 0.1 BPM ("
                                                                  + juce::String (peerTempo(), 3) + ")");

        // off again: the session keeps its tempo whatever the network does
        sync.setEnabled (false);
        changes = 0;
        setPeer (88.0);
        pump (1500);
        check (! sync.isEnabled() && here() == 140.0 && changes == 0, "Ableton Link off again: the peer moves to 88 BPM, the session stays at 140");
        tempoTree.removeListener (&counter);
        peer.enable (false);
    }
}

namespace spotcomputetest
{
    // Build 51, row 9 (PanNoir remainder, as Neumann documents PanNoir 2.0):
    //   Compute Mic Position: from a test signal on the timeline (a clap at the spot mic, heard on the main pair),
    //   the spot's distances to the pair's two capsules and its position, applied or not.
    //   Directivity presets: the main pair's pattern set to a Neumann model's published polar pattern.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace sc = tonkori::spotcompute;
        namespace fx = tonkori::fx;
        const double rate = 48000.0, c = 331.3 + 0.606 * 20.0;
        // the scene: AB pair 60 cm, a spot 1.8 m left, 5.2 m out, 1.5 m lower
        const double a = 0.3, sx = -1.8, sy = 5.2, sz = -1.5;
        const double dL = std::sqrt ((sx + a) * (sx + a) + sy * sy + sz * sz), dR = std::sqrt ((sx - a) * (sx - a) + sy * sy + sz * sz);
        const double t0 = 1.25;                                  // the clap, at the spot mic
        auto clap = [&] (juce::AudioBuffer<float>& b, int ch, double at, float g)
        {
            juce::Random r (77);
            const double start = at * rate;
            const int i0 = (int) std::floor (start);
            const double frac = start - i0;
            for (int k = 0; k < (int) (0.03 * rate); ++k)
            {
                const float v = g * (r.nextFloat() * 2.0f - 1.0f) * (float) std::exp (-k / (0.004 * rate));
                if (i0 + k < b.getNumSamples()) b.addSample (ch, i0 + k, v * (float) (1.0 - frac));
                if (i0 + k + 1 < b.getNumSamples()) b.addSample (ch, i0 + k + 1, v * (float) frac);
            }
        };
        juce::AudioBuffer<float> spot (1, (int) (rate * 3)), main (2, (int) (rate * 3));
        spot.clear(); main.clear();
        juce::Random hiss (5);
        for (int i = 0; i < main.getNumSamples(); ++i)            // the hall's own noise, on every mic
        {
            spot.setSample (0, i, 0.002f * (hiss.nextFloat() - 0.5f));
            for (int ch = 0; ch < 2; ++ch) main.setSample (ch, i, 0.002f * (hiss.nextFloat() - 0.5f));
        }
        clap (spot, 0, t0, 0.8f);
        clap (main, 0, t0 + dL / c, (float) (0.8 / dL));
        clap (main, 1, t0 + dR / c, (float) (0.8 / dR));
        auto write = [&] (const juce::String& name, const juce::AudioBuffer<float>& b)
        {
            auto f = dir.getChildFile (name);
            f.deleteFile();
            juce::WavAudioFormat w;
            if (auto os = f.createOutputStream())
                if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, (unsigned) b.getNumChannels(), 32, {}, 0)); wr != nullptr)
                { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
            return f;
        };
        const auto file = dir.getChildFile ("spotcompute.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto tr = te::getAudioTracks (*edit);
        tr[0]->setName ("Main AB");
        tr[1]->setName ("Spot");
        tr[0]->insertWaveClip ("main", write ("spot-main-ab.wav", main), { { 0_tp, te::TimePosition::fromSeconds (3.0) }, {} }, false);
        tr[1]->insertWaveClip ("spot", write ("spot-spot.wav", spot), { { 0_tp, te::TimePosition::fromSeconds (3.0) }, {} }, false);
        auto proc = fx::makeSpotAligner();
        juce::PluginDescription d;
        proc->fillInPluginDescription (d);
        auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        tr[1]->pluginList.insertPlugin (plug, 0, nullptr);
        plug->setSidechainSourceID (tr[0]->itemID);
        auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get());
        auto* inst = ext != nullptr ? fx::asTonkori (ext->getAudioPluginInstance()) : nullptr;
        check (inst != nullptr, "Compute Mic Position: a Spot Aligner on the spot track, the main pair on its key input");
        if (inst == nullptr) return;
        sc::setParam (*inst, "spacing", 0.6f);
        sc::setParam (*inst, "z", (float) sz);
        sc::setParam (*inst, "temp", 20.0f);
        sc::setParam (*inst, "x", 0.0f);
        sc::setParam (*inst, "y", 4.0f);

        // the time selection holds the test signal
        const te::TimeRange sel (te::TimePosition::fromSeconds (0.9), te::TimePosition::fromSeconds (1.9));
        auto spots = sc::compute (*edit, sel, dir.getChildFile ("spotcompute-scratch"), rate);
        check (spots.size() == 1 && spots[0].placement.ok, "Compute Mic Position: the clap is found on the spot mic and on both capsules"
                                                           + (spots.size() == 1 && ! spots[0].placement.ok ? " (" + spots[0].placement.why + ")" : juce::String()));
        if (spots.size() != 1 || ! spots[0].placement.ok) return;
        const auto& p = spots[0].placement;
        std::cout << "        " << sc::describe (spots[0]) << " (true: " << juce::String (dL, 3) << " m and " << juce::String (dR, 3) << " m; "
                  << juce::String (sx, 2) << " m across, " << juce::String (sy, 2) << " m out)" << std::endl;
        check (std::abs (p.dL - dL) < 0.01 && std::abs (p.dR - dR) < 0.01,
               "Compute Mic Position: the spot's distance to each capsule of the main pair, within 1 cm");
        check (std::abs (p.x - sx) < 0.05 && std::abs (p.y - sy) < 0.05, "Compute Mic Position: the spot's position, within 5 cm across and out");
        // don't apply: nothing moves; apply: the spot is where it was measured
        check (std::abs (sc::param (*inst, "x")) < 1e-6f && std::abs (sc::param (*inst, "y") - 4.0f) < 1e-6f, "Compute Mic Position: not applied, the spot stays where it was");
        sc::apply (spots[0]);
        check (std::abs (sc::param (*inst, "x") - (float) sx) < 0.06f && std::abs (sc::param (*inst, "y") - (float) sy) < 0.06f,
               "Compute Mic Position: applied, the Spot Aligner's spot is at the measured position");
        // no clap in the selection: it says so rather than guess
        auto none = sc::compute (*edit, { te::TimePosition::fromSeconds (2.2), te::TimePosition::fromSeconds (2.9) }, dir.getChildFile ("spotcompute-scratch"), rate);
        check (none.size() == 1 && ! none[0].placement.ok, "Compute Mic Position: a selection with no test signal in it gives no position");

        // directivity presets: each Neumann model sets the pair's pattern to its published polar pattern
        const std::map<juce::String, double> at90 { { "omni", 1.0 }, { "wide cardioid", 0.7 }, { "cardioid", 0.5 }, { "supercardioid", 0.37 },
                                                    { "hypercardioid", 0.25 }, { "figure-8", 0.0 } };
        juce::StringArray bad;
        for (auto& pr : fx::neumannDirectivity())
        {
            const juce::String name (pr.model);
            const auto kind = name.fromLastOccurrenceOf ("(", false, false).upToFirstOccurrenceOf (")", false, false);
            const double g = fx::spotPatternGainForTest (pr.pattern, 90.0);
            if (! at90.count (kind) || std::abs (g - at90.at (kind)) > 0.01) bad.add (name + " at 90 degrees: " + juce::String (g, 2));
        }
        check (fx::neumannDirectivity().size() >= 10 && bad.isEmpty(), "Directivity presets: " + juce::String ((int) fx::neumannDirectivity().size())
                                                                       + " Neumann models, each with its published pattern's level 90 degrees off axis"
                                                                       + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));
    }
}

namespace recordresettest
{
    // Build 51's soak crash: while the transport plays and writes, a plug-in re-initialised by a graph rebuild (a clip
    // split does it) resets its parameters' recording state, and the engine's recorder still holds its entry for each.
    // The next move started a second, empty entry for the same parameter, and the recorder's next flush read its first
    // change from an empty list.
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto file = dir.getChildFile ("record-reset.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (1);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* vp = te::getAudioTracks (*edit)[0]->getVolumePlugin();
        auto& tc = edit->getTransport();
        auto& arm = edit->getAutomationRecordManager();
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
        // the playhead stands still here (no audio device), so each flush writes over the glide after it
        const auto glide = te::AutomationRecordManager::getGlideSeconds (engine);
        te::AutomationRecordManager::setGlideSeconds (engine, te::TimeDuration::fromSeconds (0.1));
        tc.ensureContextAllocated();
        tc.setPosition (te::TimePosition());
        arm.setWritingAutomation (true);
        tc.play (false);
        for (int i = 0; i < 40 && ! tc.isPlaying(); ++i) pump (50);
        vp->setVolumeDb (-10.0f);                        // a fader moved while playing: recorded
        pump (250);                                      // the recorder flushes (10 times a second)
        vp->resetRecordingStatus();                      // what a plug-in does when a graph rebuild re-initialises it
        vp->setVolumeDb (-20.0f);                        // moved again
        pump (400);                                      // flushes: this is where it crashed
        tc.stop (false, true);
        pump (100);
        arm.punchOut (false);
        arm.setWritingAutomation (false);
        te::AutomationRecordManager::setGlideSeconds (engine, glide);
        bool at20 = false;
        auto& c = vp->volParam->getCurve();
        for (int i = 0; i < c.getNumPoints(); ++i) at20 = at20 || std::abs (te::volumeFaderPositionToDB (c.getPointValue (i)) + 20.0f) < 0.1f;
        check (tc.isPlaying() == false && ! arm.isParameterRecording (vp->volParam.get()) && at20,
               "Automation recording: a plug-in re-initialised while it records (a graph rebuild during playback) neither crashes the recorder "
               "nor loses the next move (" + juce::String (c.getNumPoints()) + " points, -20 dB " + (at20 ? "written)" : "missing)"));
    }
}

namespace passdeletetest
{
    // Build 51's soak crashes around a track deleted during a Latch, Write or Trim pass:
    //  - the pass let go only of the parameters still in the session, so the deleted track's fader kept a listener that
    //    no longer existed; at the stop, the recorder's last write to that lane called it (645 s into the soak);
    //  - holding the parameters instead kept one alive after its plug-in was freed, and letting go of it then reached
    //    into the freed plug-in (146 s into the next soak).
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace am = tonkori::automodes;
        const auto file = dir.getChildFile ("pass-delete.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        edit->ensureNumberOfAudioTracks (3);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto pump = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };

        // the lane written after the pass has ended, while its plug-in is still in the cache
        {
            auto* gone = te::getAudioTracks (*edit)[2];
            te::Selectable::WeakRef fader (gone->getVolumePlugin()->volParam.get());
            auto pass = std::make_unique<am::Pass> (*edit, am::Mode::write);
            pass->touched (*gone->getVolumePlugin()->volParam);
            edit->deleteTrack (gone);
            pass->finish (2.0);
            pass.reset();
            auto* junk = new char[sizeof (am::Pass)];            // the pass's memory reused at once
            std::memset (junk, 0xA5, sizeof (am::Pass));
            if (auto* p = dynamic_cast<te::AutomatableParameter*> (fader.get()))
            {
                p->getCurve().addPoint (te::TimePosition::fromSeconds (1.0), 0.5f, 0.0f, nullptr);   // the recorder's last write
                p->getCurve().clear (nullptr);
            }
            delete[] junk;
            check (true, "Automation pass: a track deleted during the pass leaves no listener behind (its lane written after the pass ends)");
        }

        // the deleted track's plug-in freed while the pass still runs
        {
            auto* gone = te::getAudioTracks (*edit)[1];
            te::Selectable::WeakRef fader (gone->getVolumePlugin()->volParam.get());
            auto pass = std::make_unique<am::Pass> (*edit, am::Mode::latch);
            pass->touched (*gone->getVolumePlugin()->volParam);
            edit->deleteTrack (gone);
            for (int i = 0; i < 60 && fader != nullptr; ++i) pump (100);    // the plug-in cache frees what nothing uses
            const bool freed = fader == nullptr;
            pass->finish (2.0);
            pass.reset();
            check (freed, "Automation pass: it does not keep a deleted track's parameters alive (the plug-in was freed while the pass ran), and ends without reaching into them");
        }
    }
}
