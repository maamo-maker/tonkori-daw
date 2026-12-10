// Included by EngineSelfTest.cpp. Tonkori Notes engine: pitch tracking, notes, editing, rendering.

#include "notes/NotesCore.h"

namespace notetest
{
    struct SynthNote { double start, end, midi, vibratoCents, vibratoHz, driftCents, scoopCents = 0; };   // a scoop rises into the note over 80 ms

    /** A voice-like test signal: 30 harmonics through an "ah" formant envelope, per-note pitch
        with optional vibrato and drift, 20 ms attack and release. */
    inline juce::AudioBuffer<float> voice (double fs, const std::vector<SynthNote>& notes, double total)
    {
        juce::AudioBuffer<float> b (1, (int) (total * fs));
        b.clear();
        auto formant = [] (double hz)
        {
            auto peak = [hz] (double f, double bw, double g) { const double d = (hz - f) / bw; return g / (1.0 + d * d); };
            return 0.05 + peak (700, 130, 1.0) + peak (1220, 150, 0.6) + peak (2600, 250, 0.25);
        };
        for (auto& n : notes)
        {
            double phase = 0;
            const int s0 = (int) (n.start * fs), s1 = (int) (n.end * fs);
            for (int i = s0; i < s1 && i < b.getNumSamples(); ++i)
            {
                const double t = (i - s0) / fs, dur = n.end - n.start;
                const double cents = n.driftCents * (t / dur) + n.vibratoCents * std::sin (juce::MathConstants<double>::twoPi * n.vibratoHz * t)
                                     + n.scoopCents * juce::jmax (0.0, 1.0 - t / 0.08);
                const double f0 = tonkori::notes::midiToHz (n.midi + cents / 100.0);
                phase += juce::MathConstants<double>::twoPi * f0 / fs;
                double v = 0;
                for (int h = 1; h <= 30 && h * f0 < fs * 0.45; ++h) v += formant (h * f0) * std::sin (h * phase) / h;
                const double env = juce::jmin (1.0, t / 0.02, (dur - t) / 0.02);
                b.setSample (0, i, (float) (0.3 * v * env));
            }
        }
        return b;
    }

    inline double medianPitch (const tonkori::notes::Analysis& a, double t0, double t1)
    {
        std::vector<float> v;
        for (size_t i = 0; i < a.frames.size(); ++i)
            if (a.frameTime ((int) i) >= t0 && a.frameTime ((int) i) <= t1 && a.frames[i].midi > 0) v.push_back (a.frames[i].midi);
        if (v.empty()) return 0;
        std::sort (v.begin(), v.end());
        return v[v.size() / 2];
    }

    inline double pitchSpread (const tonkori::notes::Analysis& a, double t0, double t1)
    {
        double s = 0, s2 = 0; int n = 0;
        for (size_t i = 0; i < a.frames.size(); ++i)
            if (a.frameTime ((int) i) >= t0 && a.frameTime ((int) i) <= t1 && a.frames[i].midi > 0) { s += a.frames[i].midi; s2 += a.frames[i].midi * a.frames[i].midi; ++n; }
        if (n < 2) return 0;
        const double m = s / n;
        return std::sqrt (juce::jmax (0.0, s2 / n - m * m));
    }

    inline double firstVoiced (const tonkori::notes::Analysis& a, double after)
    {
        for (size_t i = 0; i < a.frames.size(); ++i)
            if (a.frameTime ((int) i) > after && a.frames[i].midi > 0) return a.frameTime ((int) i);
        return -1;
    }
}

static void notesTests()
{
    namespace tn = tonkori::notes;
    using notetest::SynthNote;
    const double fs = 48000.0;
    // A3, C4 (rising 25 cents), E4 (vibrato 5.5 Hz +/- 40 cents), D4 sung 30 cents sharp
    const std::vector<SynthNote> sung {
        { 0.10, 0.70, 57.0, 0, 0, 0 }, { 0.85, 1.45, 60.0, 0, 0, 25 }, { 1.60, 2.40, 64.0, 40, 5.5, 0 }, { 2.55, 3.05, 62.3, 0, 0, 0 } };
    auto src = notetest::voice (fs, sung, 3.25);
    const float* x = src.getReadPointer (0);

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto a = tn::trackPitch (x, src.getNumSamples(), fs);
    auto notes = tn::segment (a);
    const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
    std::cout << "        analysis of 3.25 s: " << juce::String (ms, 1) << " ms, " << notes.size() << " notes:";
    for (auto& n : notes) std::cout << " " << tn::noteName (n.centre) << juce::String (n.centre, 2) << " [" << juce::String (n.start, 3) << "-" << juce::String (n.end, 3) << "]";
    std::cout << std::endl;

    check (notes.size() == 4, "Notes: four sung notes detected as four notes");
    if (notes.size() != 4) return;
    bool pitchesOk = true, boundsOk = true;
    const double expectedCentre[] = { 57.0, 60.125, 64.0, 62.3 };
    for (size_t i = 0; i < 4; ++i)
    {
        pitchesOk = pitchesOk && std::abs (notes[i].centre - expectedCentre[i]) < 0.08;
        boundsOk = boundsOk && std::abs (notes[i].start - sung[i].start) < 0.035 && std::abs (notes[i].end - sung[i].end) < 0.035;
    }
    check (pitchesOk, "Notes: centre pitch of each note within 8 cents (vibrato and drift included)");
    check (boundsOk, "Notes: note starts and ends within 35 ms");

    // untouched: bit-identical
    auto same = tn::render (src, fs, a, notes);
    check (maxAbsDiff (same, src, 0, src.getNumSamples(), 1) == 0.0, "Notes: with no edits the output is the original, bit for bit");

    // pitch: C4 up two semitones
    {
        auto ed = notes;
        ed[1].pitchOffset = 2.0;
        auto out = tn::render (src, fs, a, ed);
        auto ra = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
        const double before = notetest::medianPitch (a, 1.0, 1.3), after = notetest::medianPitch (ra, 1.0, 1.3);
        const double outside = juce::jmax (maxAbsDiff (out, src, 0, (int) (0.70 * fs), 1), maxAbsDiff (out, src, (int) (1.60 * fs), src.getNumSamples(), 1));
        std::cout << "        +2 semitones: " << juce::String (before, 3) << " -> " << juce::String (after, 3) << ", other notes " << dbStr (outside) << std::endl;
        check (std::abs (after - before - 2.0) < 0.06, "Notes: moving a note up 2 semitones lands within 6 cents");
        check (outside == 0.0, "Notes: the other notes stay bit-identical (transparent until touched)");
    }

    if (juce::SystemStats::getEnvironmentVariable ("TK_LEAD_SWEEP", {}).isNotEmpty())
    {
        // the same at 96 kHz
        const double fs2 = 96000.0;
        auto src2 = notetest::voice (fs2, sung, 3.25);
        auto a2 = tn::trackPitch (src2.getReadPointer (0), src2.getNumSamples(), fs2);
        auto n2 = tn::segment (a2);
        for (double lead : { -0.01, 0.0, 0.01 })
            if (n2.size() == 4)
            {
                tn::pitchLeadRef() = lead + 1e-9;
                auto ed = n2; ed[2].driftAmount = 0; ed[2].modulationAmount = 0;
                auto out = tn::render (src2, fs2, a2, ed);
                auto ra = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs2);
                std::cout << "        96k lead " << lead << " spread " << notetest::pitchSpread (ra, 1.75, 2.25) * 100 << std::endl;
            }
    }
    if (juce::SystemStats::getEnvironmentVariable ("TK_LEAD_SWEEP", {}).isNotEmpty())
        for (double lead : { -0.01, -0.005, 0.0, 0.005, 0.01 })
        {
            tn::pitchLeadRef() = lead;
            auto ed = notes;
            ed[2].driftAmount = 0; ed[2].modulationAmount = 0;
            auto out = tn::render (src, fs, a, ed);
            auto ra = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
            std::cout << "        lead " << lead << " spread " << notetest::pitchSpread (ra, 1.75, 2.25) * 100 << std::endl;
        }
    tn::pitchLeadRef() = 0;
    // straighten: E4 vibrato and drift to 0
    {
        auto ed = notes;
        ed[2].driftAmount = 0; ed[2].modulationAmount = 0;
        auto out = tn::render (src, fs, a, ed);
        auto ra = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
        const double before = notetest::pitchSpread (a, 1.75, 2.25), after = notetest::pitchSpread (ra, 1.75, 2.25);
        std::cout << "        vibrato spread: " << juce::String (before * 100, 1) << " -> " << juce::String (after * 100, 1) << " cents rms" << std::endl;
        check (before > 0.2 && after < 0.07, "Notes: modulation and drift to 0 flatten a +/-40 cent vibrato to under 7 cents");
    }

    // correct to scale: D4 sung 30 cents sharp -> D4 in C major
    {
        auto ed = notes;
        tn::Scale cmaj; cmaj.root = 0; cmaj.type = 1;
        tn::correctPitch (ed, cmaj, 1.0, 0.0, { 3 });
        auto out = tn::render (src, fs, a, ed);
        auto ra = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
        const double after = notetest::medianPitch (ra, 2.65, 2.95);
        check (std::abs (ed[3].pitchOffset + 0.3) < 0.08 && std::abs (after - 62.0) < 0.06,
               "Notes: Correct Pitch snaps a 30-cent-sharp D4 to D4 in C major (" + juce::String (after, 3) + ")");
    }

    // timing: C4 moved 60 ms later
    {
        auto ed = notes;
        ed[1].newStart = notes[1].start + 0.06;
        ed[1].newEnd = notes[1].end + 0.06;
        auto out = tn::render (src, fs, a, ed);
        auto ra = tn::trackPitch (out.getReadPointer (0), out.getNumSamples(), fs);
        const double was = notetest::firstVoiced (a, 0.75), now = notetest::firstVoiced (ra, 0.75);
        const double pitchAfter = notetest::medianPitch (ra, 1.05, 1.35);
        double bestLag = 0, best = -1;
        {
            // where the note body (source 1.0-1.2 s) is now: lag of the best match
            for (int lag = -200; lag <= 4000; lag += 8)
            {
                double acc = 0, e1 = 0, e2 = 0;
                for (int i = (int) (1.0 * fs); i < (int) (1.2 * fs); ++i)
                { const double u = src.getSample (0, i), v = out.getSample (0, i + lag); acc += u * v; e1 += u * u; e2 += v * v; }
                const double c = acc / std::sqrt (e1 * e2 + 1e-12);
                if (c > best) { best = c; bestLag = lag / fs; }
            }
        }
        juce::ignoreUnused (was, now);
        std::cout << "        timing: note body moved " << juce::String (bestLag * 1000, 1) << " ms (match " << juce::String (best, 3) << "), pitch " << juce::String (pitchAfter, 2) << std::endl;
        check (std::abs (bestLag - 0.06) < 0.012 && best > 0.98 && std::abs (pitchAfter - 60.1) < 0.15 && out.getNumSamples() == src.getNumSamples(),
               "Notes: moving a note 60 ms later moves it 60 ms (+/- 12), same sound and pitch, take length kept");
    }

    // gain, split, merge, persistence
    {
        auto ed = notes;
        ed[0].gainDb = -6.0;
        auto out = tn::render (src, fs, a, ed);
        double ratio = 0; int k = 0;
        for (int i = (int) (0.3 * fs); i < (int) (0.5 * fs); ++i)
            if (std::abs (src.getSample (0, i)) > 0.01f) { ratio += out.getSample (0, i) / src.getSample (0, i); ++k; }
        check (k > 0 && std::abs (ratio / k - juce::Decibels::decibelsToGain (-6.0)) < 1e-4, "Notes: note gain -6 dB is exact inside the note");

        auto sp = notes;
        check (tn::splitNote (sp, a, 2, 2.0) && sp.size() == 5 && tn::mergeWithNext (sp, a, 2) && sp.size() == 4
                   && std::abs (sp[2].centre - notes[2].centre) < 0.05, "Notes: split a note and merge it back");

        tn::Scale sc; sc.root = 9; sc.type = 2;
        auto x2 = tn::toXml (ed, sc);
        tn::Scale back;
        auto re = tn::fromXml (*x2, back);
        check (re.size() == ed.size() && back.root == 9 && back.type == 2 && std::abs (re[0].gainDb + 6.0) < 1e-9
                   && std::abs (re[1].centre - ed[1].centre) < 1e-9, "Notes: notes and edits survive saving and loading");
    }
}

//==============================================================================
// [22] The Tonkori Notes plug-in itself, hosted as the DAW hosts it.

static juce::File findNotesPlugin()
{
    auto env = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOTES_PLUGIN", {});
    if (env.isNotEmpty()) return juce::File (env);
   #ifdef TONKORI_NOTES_VST3_PATH
    return juce::File (TONKORI_NOTES_VST3_PATH);
   #else
    return {};
   #endif
}

static juce::AudioProcessorParameter* paramNamed (juce::AudioPluginInstance& p, const juce::String& name)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (64) == name)
            return prm;
    return nullptr;
}

static void notesPluginTests (te::Engine& engine, const juce::File& dir)
{
    namespace tn = tonkori::notes;
    const auto file = findNotesPlugin();
    const bool required = juce::SystemStats::getEnvironmentVariable ("TONKORI_REQUIRE_NOTES_PLUGIN", {}).isNotEmpty();
    if (! file.exists())
    {
        std::cout << "        (plug-in not built here: " << file.getFullPathName() << ")" << std::endl;
        check (! required, "Notes plug-in: the built VST3 is present");
        return;
    }

    juce::VST3PluginFormat vst3;
    juce::OwnedArray<juce::PluginDescription> types;
    vst3.findAllTypesForFile (types, file.getFullPathName());
    check (types.size() == 1 && types[0]->name == "Tonkori Notes" && types[0]->hasARAExtension,
           "Notes plug-in: one plug-in, named Tonkori Notes, with an ARA extension");
    if (types.isEmpty()) return;
    const auto desc = *types[0];
    engine.getPluginManager().knownPluginList.addType (desc);

    // --- live mode: a sung A4 that is 45 cents sharp comes out on A4 ---
    {
        juce::String err;
        auto inst = engine.getPluginManager().pluginFormatManager.createPluginInstance (desc, 48000.0, 512, err);
        check (inst != nullptr, "Notes plug-in: loads (" + err + ")");
        if (inst != nullptr)
        {
            // its editor opens; when asked (TONKORI_NOTES_SHOW=seconds) it stays on screen that long, for a picture taken from outside
            // (a hosted plug-in draws in its own window, which the host cannot read back)
            if (std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded()); ed != nullptr)
            {
                check (ed->getWidth() > 0 && ed->getHeight() > 0, "Notes plug-in: its editor opens (" + juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight()) + ")");
                if (const int secs = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOTES_SHOW", "0").getIntValue(); secs > 0)
                {
                    auto w = std::make_unique<juce::DocumentWindow> ("Tonkori Notes", juce::Colours::black, 0, true);
                    w->setUsingNativeTitleBar (false);
                    w->setContentNonOwned (ed.get(), true);
                    w->setTopLeftPosition (0, 0);
                    w->setVisible (true);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (secs * 1000);
                    w->setVisible (false);
                    w->clearContentComponent();
                    w.reset();
                }
                inst->editorBeingDeleted (ed.get());
            }
            else check (false, "Notes plug-in: its editor opens");
            const double fs = 48000.0;
            inst->setPlayConfigDetails (2, 2, fs, 512);
            if (auto* k = paramNamed (*inst, "Key"))   k->setValueNotifyingHost (9.0f / 11.0f);    // A
            if (auto* s = paramNamed (*inst, "Scale")) s->setValueNotifyingHost (0.0f);            // chromatic
            if (auto* a = paramNamed (*inst, "Amount")) a->setValueNotifyingHost (1.0f);
            if (auto* sp = paramNamed (*inst, "Retune speed (ms)")) sp->setValueNotifyingHost (0.0f);
            inst->prepareToPlay (fs, 512);
            const double inHz = 440.0 * std::pow (2.0, 0.45 / 12.0);
            const int total = (int) (4.0 * fs);
            juce::AudioBuffer<float> out (2, total);
            juce::MidiBuffer midi;
            double ph = 0;
            for (int pos = 0; pos < total; pos += 512)
            {
                juce::AudioBuffer<float> blk (2, 512);
                for (int i = 0; i < 512; ++i)
                {
                    float v = 0;
                    for (int h = 1; h <= 6; ++h) v += (float) (0.4 / h * std::sin (h * ph));   // a richer tone than a sine
                    ph += juce::MathConstants<double>::twoPi * inHz / fs;
                    blk.setSample (0, i, v); blk.setSample (1, i, v);
                }
                inst->processBlock (blk, midi);
                for (int c = 0; c < 2; ++c) out.copyFrom (c, pos, blk, c, 0, juce::jmin (512, total - pos));
            }
            juce::AudioBuffer<float> mono (1, total);
            mono.copyFrom (0, 0, out, 0, 0, total);
            const auto an = tn::trackPitch (mono.getReadPointer (0), total, fs);
            const double got = notetest::medianPitch (an, 2.5, 3.9);
            std::cout << "        live: in " << juce::String (tn::hzToMidi (inHz), 2) << " -> out " << juce::String (got, 2)
                      << " (latency " << inst->getLatencySamples() << " samples)" << std::endl;
            check (std::abs (got - 69.0) < 0.06, "Notes plug-in (live): a note 45 cents sharp is corrected to A4 within 6 cents");
            inst->releaseResources();
        }
    }

   #if TRACKTION_ENABLE_ARA
    // --- ARA through the engine: a clip opened in Tonkori Notes plays back bit for bit ---
    {
        const double fs = 48000.0;
        auto voiceBuf = notetest::voice (fs, { { 0.2, 0.9, 60, 0, 0, 0 }, { 1.0, 1.8, 64, 30, 5.5, 0 }, { 1.9, 2.6, 67, 0, 0, 20 } }, 3.0);
        juce::AudioBuffer<float> stereo (2, voiceBuf.getNumSamples());
        stereo.copyFrom (0, 0, voiceBuf, 0, 0, voiceBuf.getNumSamples());
        stereo.copyFrom (1, 0, voiceBuf, 0, 0, voiceBuf.getNumSamples());
        auto src = dir.getChildFile ("notes_ara_src.wav");
        writeWav (src, stereo, fs, 32);

        auto edit = newEdit (engine, dir, "notes_ara", 1);
        auto* track = te::getAudioTracks (*edit)[0];
        auto clip = track->insertWaveClip ("voice", src, { { 0_tp, te::TimePosition::fromSeconds (3.0) } }, false);
        check (clip != nullptr, "Notes ARA: clip created");
        if (clip == nullptr) return;
        clip->araPluginDescription = desc;
        clip->setTimeStretchMode (te::TimeStretcher::ara);
        const bool ok = clip->setupARA (true);
        check (ok && clip->isUsingARA(), "Notes ARA: the engine opens the clip in Tonkori Notes");
        // let the plug-in's analysis run (it reads the clip through ARA on its own thread)
        for (int i = 0; i < 40; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);

        auto rendered = renderEdit (engine, *edit, dir.getChildFile ("notes_ara_out.wav"), fs, 3.0);
        const int n = juce::jmin (rendered.getNumSamples(), stereo.getNumSamples());
        double maxDiff = 0, peak = 0;
        for (int c = 0; c < 2 && c < rendered.getNumChannels(); ++c)
            for (int i = 0; i < n; ++i)
            {
                maxDiff = juce::jmax (maxDiff, (double) std::abs (rendered.getSample (c, i) - stereo.getSample (c, i)));
                peak = juce::jmax (peak, (double) std::abs (rendered.getSample (c, i)));
            }
        std::cout << "        ARA render: peak " << dbStr (peak) << ", max difference to the source " << dbStr (maxDiff) << std::endl;
        check (peak > 0.05 && maxDiff < 1.0e-6, "Notes ARA: an untouched clip renders identical to its source");

        // Optional: open the note editor on screen (for a screenshot of the UI)
        const auto shotSeconds = juce::SystemStats::getEnvironmentVariable ("TONKORI_NOTES_SHOW_EDITOR", {}).getIntValue();
        if (shotSeconds > 0)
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
                            juce::MessageManager::getInstance()->runDispatchLoopUntil (shotSeconds * 1000);
                            w.clearContentComponent();
                            delete ed;
                        }
    }
   #endif
}
