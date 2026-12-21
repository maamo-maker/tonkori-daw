// Build 71, item 7 (group 220): Consolidate over a time selection.
//
// The owner: "Consolidate doesn't work." The model's functions passed group 116's test, but the command did not go
// through them as the arrangement uses it: with a range dragged across clips and none clicked, the command took only
// the clips under the cursor, rendered the whole range from those alone, deleted them whole (the part before the
// range went with them) and left the other clips in the range under the new one. Here the command's own path
// (consolidate::gather, then consolidate::run) is held to what Consolidate means: every clip the range covers, on
// every track it covers, becomes one clip per track spanning exactly the range; the parts outside stay where they
// were; the session sounds the same; one undo step puts it back.

#include "../src/model/Consolidate.h"

namespace consolidaterangetest
{
    namespace co = tonkori::consolidate;

    struct Span { double start, end; };

    /** The main lane's clips in time order: "start-end ...". */
    inline juce::String spans (te::ClipTrack& t)
    {
        std::vector<std::pair<double, double>> v;
        for (auto* c : t.getClips())
            if (tonkori::takes::laneOf (*c) == 0) v.push_back ({ c->getPosition().getStart().inSeconds(), c->getPosition().getEnd().inSeconds() });
        std::sort (v.begin(), v.end());
        juce::StringArray s;
        for (auto& [a, b] : v) s.add (juce::String (a, 2) + "-" + juce::String (b, 2));
        return s.joinIntoString (" ");
    }

    /** A difference in dBFS, exactly (dbStr stops at -100). */
    inline juce::String exactDb (double v) { return v > 0 ? juce::String (20.0 * std::log10 (v), 1) + " dBFS" : juce::String ("0 (exact)"); }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto noise = dir.getChildFile ("consolidate-range-noise.wav");
        {
            juce::AudioBuffer<float> b (2, (int) (8.0 * rate));
            juce::Random r (71);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, 0.25f * (r.nextFloat() * 2.0f - 1.0f));
            writeWav (noise, b, rate, 32);
        }
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("consolidate-range.tracktionedit"));
        edit->ensureNumberOfAudioTracks (3);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto tracks = te::getAudioTracks (*edit);
        auto* t0 = tracks[0];
        auto* t1 = tracks[1];
        auto* t2 = tracks[2];
        auto& um = edit->getUndoManager();

        auto place = [&] (te::AudioTrack& t, double start, double end, double offset, float gainDb) -> te::WaveAudioClip*
        {
            auto c = t.insertWaveClip ("Take", noise, { { te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (end) },
                                                        te::TimeDuration::fromSeconds (offset) }, false);
            if (c != nullptr) c->setGainDB (gainDb);
            return c.get();
        };
        // track 1: three clips, gaps between, each its own gain and part of the source; a fade in inside the range,
        // a fade out outside it; the fader at -6 dB (never printed into a consolidated clip)
        place (*t0, 0.5, 2.0, 0.0, 0.0f);
        auto* b = place (*t0, 2.5, 3.5, 2.0, -4.0f);
        auto* c = place (*t0, 4.0, 5.5, 4.5, 3.0f);
        if (b != nullptr) b->setFadeIn (te::TimeDuration::fromSeconds (0.1));
        if (c != nullptr) c->setFadeOut (te::TimeDuration::fromSeconds (0.3));
        if (auto* vp = t0->getVolumePlugin()) vp->setVolumeDb (-6.0f);
        // track 2: one long clip that ends inside the range (the consolidated clip carries silence after it), its
        // fade in cut through by the range's start: a fade can't be cut (the engine fits a fade into its clip), so
        // that side is consolidated whole and the new clip reaches back to where the fade starts
        if (auto* d = place (*t1, 1.0, 4.5, 1.0, -2.0f)) d->setFadeIn (te::TimeDuration::fromSeconds (0.5));

        // track 3: MIDI at 120 bpm (beat = 0.5 s): a clip from beat 0 to 4 and one from 8 to 12
        auto& tempo = edit->tempoSequence;
        auto beats = [&] (double b0, double b1) { return te::TimeRange (tempo.toTime (te::BeatPosition::fromBeats (b0)), tempo.toTime (te::BeatPosition::fromBeats (b1))); };
        auto m1 = t2->insertMIDIClip ("Riff", beats (0, 4), nullptr);
        auto m2 = t2->insertMIDIClip ("Riff 2", beats (8, 12), nullptr);
        m1->getSequence().addNote (60, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
        m1->getSequence().addNote (64, te::BeatPosition::fromBeats (3), te::BeatDuration::fromBeats (1), 90, 0, nullptr);   // inside the range
        m2->getSequence().addNote (72, te::BeatPosition::fromBeats (1), te::BeatDuration::fromBeats (0.5), 70, 0, nullptr);   // beat 9
        m2->getSequence().addNote (74, te::BeatPosition::fromBeats (3), te::BeatDuration::fromBeats (0.5), 60, 0, nullptr);   // beat 11, after the range

        const double length = 7.0;
        const auto before = renderEdit (engine, *edit, dir.getChildFile ("consolidate-range-before.wav"), rate, length);

        // the range, dragged across all three tracks, no clip clicked: 1.2 s to 4.6 s (beats 2.4 to 9.2)
        const te::TimeRange range (te::TimePosition::fromSeconds (1.2), te::TimePosition::fromSeconds (4.6));
        const juce::Array<te::Track*> rangeTracks { t0, t1, t2 };
        auto gathered = co::gather ({}, range, rangeTracks);
        check (gathered.size() == 6,
               "Consolidate over a range: every clip the range covers on every track it covers is taken, none clicked (" + juce::String (gathered.size()) + " of 6)");
        // a clip on a track the range does not cover is left alone
        check (co::gather ({}, range, { t1 }).size() == 1, "Consolidate over a range: only the tracks the range covers");
        // a clip that ends where the range starts is not under it
        check (co::gather ({}, te::TimeRange (te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (2.4)), { t0 }).isEmpty(),
               "Consolidate over a range: a clip that only touches the range's edge is not taken");

        um.beginNewTransaction ("Consolidate");
        const auto result = co::run (gathered, range, rate, co::audioFolder (*edit));
        check (result.made.size() == 3 && result.tracks == 3 && ! result.cancelled,
               "Consolidate over a range: one clip per track (" + juce::String (result.made.size()) + " clips on " + juce::String (result.tracks) + " tracks)");
        bool exact = result.made.size() == 3;
        for (auto* m : result.made)
        {
            const double from = m->getTrack() == t1 ? 1.0 : 1.2;
            exact = exact && std::abs (m->getPosition().getStart().inSeconds() - from) < 1e-9 && std::abs (m->getPosition().getEnd().inSeconds() - 4.6) < 1e-9
                    && tonkori::takes::laneOf (*m) == 0;
        }
        check (exact, "Consolidate over a range: each new clip spans exactly the range (track 2's from where the fade it cut through starts), on the main lane");
        check (spans (*t0) == "0.50-1.20 1.20-4.60 4.60-5.50" && spans (*t1) == "1.00-4.60",
               "Consolidate over a range: the parts outside it stay where they were (track 1: " + spans (*t0) + "; track 2: " + spans (*t1) + ")");

        const auto after = renderEdit (engine, *edit, dir.getChildFile ("consolidate-range-after.wav"), rate, length);
        // the session sounds the same: to the bit outside the fade in; inside it the engine draws the curve per block
        // and the consolidating render's blocks start at the range, so its steps fall a little apart (group 116's rule)
        double worst = 0, worstFade = 0;
        // (the fades printed: track 1's fade in at 2.5 s, track 2's at 1.0 s)
        auto inFade = [rate] (int i) { return (i >= (int) (2.5 * rate) && i < (int) (2.6 * rate)) || (i >= (int) (1.0 * rate) && i < (int) (1.5 * rate)); };
        const int n = juce::jmin (before.getNumSamples(), after.getNumSamples());
        for (int ch = 0; ch < juce::jmin (before.getNumChannels(), after.getNumChannels()); ++ch)
            for (int i = 0; i < n; ++i)
            {
                const double d = std::abs (before.getSample (ch, i) - after.getSample (ch, i));
                if (inFade (i)) worstFade = juce::jmax (worstFade, d); else worst = juce::jmax (worst, d);
            }
        double level = 0;
        for (int i = (int) (0.6 * rate); i < (int) (1.1 * rate); ++i) level = juce::jmax (level, (double) std::abs (after.getSample (0, i)));
        check (n >= (int) (length * rate) - 1 && worst < 1.0e-7 && worstFade < 3.0e-5,
               "Consolidate over a range: the session sounds the same, nulled below -140 dBFS outside the printed fades (" + exactDb (worst) + "; in the fades " + exactDb (worstFade) + ")");
        check (level > 0.05, "Consolidate over a range: the audio before the range is still there (it was deleted with its clip)");

        // MIDI: the notes inside where they played, the ones outside left in the parts outside
        juce::StringArray notes;
        for (auto* clip : t2->getClips())
            if (auto* mc = dynamic_cast<te::MidiClip*> (clip))
                for (auto* note : mc->getSequence().getNotes())
                {
                    const auto s = note->getEditStartTime (*mc);
                    if (mc->getEditTimeRange().contains (s))
                        notes.add (juce::String (note->getNoteNumber()) + "@" + juce::String (tempo.toBeats (s).inBeats(), 1));
                }
        notes.sort (false);
        check (spans (*t2) == "0.00-1.20 1.20-4.60 4.60-6.00" && notes.joinIntoString (" ") == "60@0.0 64@3.0 72@9.0 74@11.0",
               "Consolidate over a range: MIDI cut at the range, each note heard where it was (" + spans (*t2) + "; " + notes.joinIntoString (" ") + ")");

        um.undo();
        check (spans (*t0) == "0.50-2.00 2.50-3.50 4.00-5.50" && spans (*t1) == "1.00-4.50" && spans (*t2) == "0.00-2.00 4.00-6.00"
               && t1->getClips().size() == 1 && dynamic_cast<te::AudioClipBase*> (t1->getClips().getFirst()) != nullptr
               && std::abs (dynamic_cast<te::AudioClipBase*> (t1->getClips().getFirst())->getFadeIn().inSeconds() - 0.5) < 1e-9,
               "Consolidate over a range: one Undo puts every clip back (" + spans (*t0) + "; " + spans (*t1) + "; " + spans (*t2) + ")");

        // without a range the selected clips are consolidated as before (group 116), and a clicked clip with no
        // range takes only itself
        check (co::gather ({ t1->getClips().getFirst() }, std::nullopt, rangeTracks).size() == 1,
               "Consolidate without a range: the clicked clips only");
    }
}
