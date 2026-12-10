// Build 49: group tracks, consolidate, MIDI-file drops

#include "../src/model/Groups.h"

namespace grouptest
{
    namespace gr = tonkori::groups;

    inline juce::String order (te::Edit& e)
    {
        juce::StringArray n;
        for (auto* t : te::getAudioTracks (e)) n.add (juce::String (gr::depthOf (*t) > 0 ? juce::String::repeatedString (">", gr::depthOf (*t)) : juce::String()) + t->getName());
        return n.joinIntoString (" ");
    }

    inline te::AudioTrack* named (te::Edit& e, const juce::String& n)
    {
        for (auto* t : te::getAudioTracks (e)) if (t->getName() == n) return t;
        return nullptr;
    }

    inline double rmsDb (const juce::AudioBuffer<float>& b, int from, int to)
    {
        double s = 0; int n = 0;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = from; i < juce::jmin (to, b.getNumSamples()); ++i) { s += (double) b.getSample (c, i) * b.getSample (c, i); ++n; }
        return n > 0 ? 10.0 * std::log10 (s / n + 1.0e-30) : -300.0;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        // five tracks, each a tone of its own in a second of its own (A 0-1 s, B 1-2 s, ... E 4-5 s)
        const char* names[] = { "A", "B", "C", "D", "E" };
        for (int i = 0; i < 5; ++i)
        {
            juce::AudioBuffer<float> b (1, (int) rate);
            for (int s = 0; s < b.getNumSamples(); ++s) b.setSample (0, s, 0.1f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * (220.0 + 55.0 * i) * s / rate));
            writeWav (dir.getChildFile (juce::String ("group-tone-") + names[i] + ".wav"), b, rate, 24);
        }
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("groups.tracktionedit"));
        edit->ensureNumberOfAudioTracks (5);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);   // source paths resolve relative to the saved session
        for (int i = 0; i < 5; ++i)
        {
            auto* t = te::getAudioTracks (*edit)[i];
            t->setName (names[i]);
            t->insertWaveClip (names[i], dir.getChildFile (juce::String ("group-tone-") + names[i] + ".wav"),
                               { { te::TimePosition::fromSeconds (i), te::TimePosition::fromSeconds (i + 1.0) }, {} }, false);
        }
        auto& um = edit->getUndoManager();
        const auto before = renderEdit (engine, *edit, dir.getChildFile ("groups-before.wav"), rate, 5.0);

        // Cmd-G on B, C, D
        um.beginNewTransaction ("Group");
        auto* g = gr::group (*edit, { named (*edit, "B"), named (*edit, "D"), named (*edit, "C") });
        check (g != nullptr && gr::isGroup (*g) && g->getName() == "Group", "Groups: Cmd-G makes a group track named Group");
        if (g == nullptr) return;
        check (order (*edit) == "A Group >B >C >D E", "Groups: the group sits where the first track was, its members under it in order (" + order (*edit) + ")");
        bool routed = true;
        for (auto* m : gr::membersOf (*g)) routed = routed && m->getOutput().getDestinationTrack() == g;
        check (routed && g->getOutput().usesDefaultAudioOut(), "Groups: the members play into the group, and the group into the master");

        // the sound: the same with the group at unity; its fader moves only its members
        const auto grouped = renderEdit (engine, *edit, dir.getChildFile ("groups-grouped.wav"), rate, 5.0);
        double worst = 0;
        for (int c = 0; c < juce::jmin (before.getNumChannels(), grouped.getNumChannels()); ++c)
            for (int i = 0; i < juce::jmin (before.getNumSamples(), grouped.getNumSamples()); ++i)
                worst = juce::jmax (worst, (double) std::abs (before.getSample (c, i) - grouped.getSample (c, i)));
        check (worst < 1.0e-5, "Groups: grouping changes nothing in the sound at unity (difference " + dbStr (worst) + ")");
        if (auto* vp = g->getVolumePlugin()) vp->setVolumeDb (-6.0f);
        const auto down = renderEdit (engine, *edit, dir.getChildFile ("groups-down.wav"), rate, 5.0);
        const int sr = (int) rate;
        const double dA = rmsDb (down, sr / 4, sr * 3 / 4) - rmsDb (before, sr / 4, sr * 3 / 4);
        const double dC = rmsDb (down, sr * 9 / 4, sr * 11 / 4) - rmsDb (before, sr * 9 / 4, sr * 11 / 4);
        const double dE = rmsDb (down, sr * 17 / 4, sr * 19 / 4) - rmsDb (before, sr * 17 / 4, sr * 19 / 4);
        check (std::abs (dC + 6.0) < 0.1 && std::abs (dA) < 0.01 && std::abs (dE) < 0.01,
               "Groups: the group fader at -6 dB lowers its members by 6 dB (" + juce::String (dC, 2) + ") and leaves A and E alone ("
               + juce::String (dA, 2) + ", " + juce::String (dE, 2) + ")");
        if (auto* vp = g->getVolumePlugin()) vp->setVolumeDb (0.0f);

        // fold: the members hide; the group stays
        gr::setFolded (*g, true);
        juce::StringArray shown;
        for (auto* t : gr::visibleTracks (*edit)) shown.add (t->getName());
        check (shown.joinIntoString (" ") == "A Group E", "Groups: a folded group hides its members (" + shown.joinIntoString (" ") + ")");
        gr::setFolded (*g, false);

        // nesting: C and D into a group of their own, inside Group
        um.beginNewTransaction ("Group");
        auto* inner = gr::group (*edit, { named (*edit, "C"), named (*edit, "D") });
        check (inner != nullptr && order (*edit) == "A Group >B >Group 2 >>C >>D E", "Groups: a group made inside a group nests there (" + order (*edit) + ")");
        check (inner != nullptr && inner->getOutput().getDestinationTrack() == g, "Groups: the inner group plays into the outer one");
        gr::setFolded (*g, true);
        shown.clear();
        for (auto* t : gr::visibleTracks (*edit)) shown.add (t->getName());
        check (shown.joinIntoString (" ") == "A Group E", "Groups: folding the outer group hides the inner one and its members");
        gr::setFolded (*g, false);

        // the group moves with its members: Group to the end
        um.beginNewTransaction ("Move group");
        tonkori::trackorder::moveToIndex (*edit, *g, te::getAudioTracks (*edit).size() - 1);
        gr::afterMove (*edit, *g);
        check (order (*edit) == "A E Group >B >Group 2 >>C >>D", "Groups: moving a group brings its members along (" + order (*edit) + ")");

        // a track dragged in among the members joins; dragged out, it leaves
        um.beginNewTransaction ("Move track");
        auto* e = named (*edit, "E");
        tonkori::trackorder::moveToIndex (*edit, *e, te::getAudioTracks (*edit).indexOf (named (*edit, "B")));
        gr::afterMove (*edit, *e);
        check (gr::groupOf (*e) == g && e->getOutput().getDestinationTrack() == g, "Groups: a track dragged in among the members joins the group (" + order (*edit) + ")");
        um.beginNewTransaction ("Move track");
        tonkori::trackorder::moveToIndex (*edit, *e, 0);
        gr::afterMove (*edit, *e);
        check (gr::groupOf (*e) == nullptr && e->getOutput().usesDefaultAudioOut() && order (*edit) == "E A Group >B >Group 2 >>C >>D",
               "Groups: dragged out above everything, it leaves and plays to the master (" + order (*edit) + ")");

        // ungroup the inner group: C and D stay in the outer group
        um.beginNewTransaction ("Ungroup");
        if (inner != nullptr) gr::ungroup (*inner);
        auto* c = named (*edit, "C");
        check (c != nullptr && gr::groupOf (*c) == g && c->getOutput().getDestinationTrack() == g && order (*edit) == "E A Group >B >C >D",
               "Groups: ungrouping an inner group leaves its members in the outer group (" + order (*edit) + ")");

        // ungroup: everything back to the master, the same sound
        um.beginNewTransaction ("Ungroup");
        gr::ungroup (*g);
        bool master = true;
        for (auto* t : te::getAudioTracks (*edit)) master = master && t->getOutput().usesDefaultAudioOut() && gr::groupIdOf (*t).isEmpty();
        check (order (*edit) == "E A B C D" && master, "Groups: Ungroup removes the group track and sends its members to the master (" + order (*edit) + ")");

        // undo walks it all back: grouped, then nested, then the original five
        um.undo(); um.undo();
        check (order (*edit) == "E A Group >B >Group 2 >>C >>D", "Groups: undo brings both groups back (" + order (*edit) + ")");
        for (int i = 0; i < 5; ++i) um.undo();
        check (order (*edit) == "A B C D E", "Groups: undo all the way returns the five tracks as they were (" + order (*edit) + ")");
        bool back = true;
        for (auto* t : te::getAudioTracks (*edit)) back = back && t->getOutput().usesDefaultAudioOut();
        check (back, "Groups: ... each playing to the master again");

        // a session with groups saves and reopens with them
        um.beginNewTransaction ("Group");
        gr::group (*edit, { named (*edit, "A"), named (*edit, "B") });
        const auto file = dir.getChildFile ("groups-saved.tracktionedit");
        te::EditFileOperations (*edit).writeToFile (file, false);
        auto again = te::loadEditFromFile (engine, file);
        check (again != nullptr && order (*again) == "Group >A >B C D E", "Groups: saved and reopened, the group is there (" + (again ? order (*again) : juce::String ("none")) + ")");
        if (again != nullptr)
        {
            auto* g2 = named (*again, "Group");
            check (g2 != nullptr && named (*again, "A")->getOutput().getDestinationTrack() == g2, "Groups: ... and its members still play into it");
        }
    }
}

#include "../src/model/Consolidate.h"

namespace consolidatetest
{
    namespace co = tonkori::consolidate;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto noise = dir.getChildFile ("consolidate-noise.wav");
        {
            juce::AudioBuffer<float> b (2, (int) (6.0 * rate));
            juce::Random r (49);
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, 0.25f * (r.nextFloat() * 2.0f - 1.0f));
            writeWav (noise, b, rate, 32);
        }
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("consolidate.tracktionedit"));
        edit->ensureNumberOfAudioTracks (2);
        tonkori::EngineProfile::applyToEdit (*edit);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* track = te::getAudioTracks (*edit)[0];
        auto& um = edit->getUndoManager();

        // three clips with gaps, each its own gain, a fade in on the first, a different part of the source each
        auto place = [&] (double start, double len, double offset, float gainDb) -> te::WaveAudioClip*
        {
            auto c = track->insertWaveClip ("Take", noise, { { te::TimePosition::fromSeconds (start), te::TimePosition::fromSeconds (start + len) },
                                                             te::TimeDuration::fromSeconds (offset) }, false);
            if (c != nullptr) c->setGainDB (gainDb);
            return c.get();
        };
        auto* a = place (0.5, 1.0, 0.0, 0.0f);
        place (2.0, 0.7, 2.0, -4.0f);
        place (3.2, 1.1, 3.5, 3.0f);
        if (a != nullptr) a->setFadeIn (te::TimeDuration::fromSeconds (0.2));
        if (auto* vp = track->getVolumePlugin()) vp->setVolumeDb (-6.0f);      // the fader is not printed into the clip
        const auto before = renderEdit (engine, *edit, dir.getChildFile ("consolidate-before.wav"), rate, 5.0);

        um.beginNewTransaction ("Consolidate");
        juce::Array<te::Clip*> all;
        for (auto* c : track->getClips()) all.add (c);
        auto plans = co::plan (all);
        check (plans.size() == 1 && std::abs (plans[0].range.getStart().inSeconds() - 0.5) < 1e-9 && std::abs (plans[0].range.getEnd().inSeconds() - 4.3) < 1e-9
               && ! co::joinsWithoutRender (plans[0].audio),
               "Consolidate: three clips on one track make one plan, 0.5 s to 4.3 s, rendered (they are not pieces of one take)");
        te::WaveAudioClip* made = nullptr;
        if (! plans.empty())
            made = co::renderAudio (*plans[0].track, plans[0].audio, plans[0].range, rate, co::audioFolder (*edit).getChildFile ("consolidate-test.wav"));
        check (made != nullptr && track->getClips().size() == 1 && std::abs (made->getPosition().getStart().inSeconds() - 0.5) < 1e-9
               && std::abs (made->getPosition().getEnd().inSeconds() - 4.3) < 1e-9,
               "Consolidate: one clip in their place, from the first one's start to the last one's end");
        check (made != nullptr && made->getOriginalFile().getParentDirectory().getFileName() == "Audio Files",
               "Consolidate: its audio is in the session's Audio Files folder");
        const auto after = renderEdit (engine, *edit, dir.getChildFile ("consolidate-after.wav"), rate, 5.0);
        // outside the fade, the same to the last bit of a float; inside it the engine draws a fade's curve per block,
        // and the render starts its blocks where the consolidated span starts, so the curve's steps fall a little apart
        double worst = 0, worstFade = 0;
        const int fadeFrom = (int) (0.5 * rate), fadeTo = (int) (0.7 * rate);
        for (int c = 0; c < juce::jmin (before.getNumChannels(), after.getNumChannels()); ++c)
            for (int i = 0; i < juce::jmin (before.getNumSamples(), after.getNumSamples()); ++i)
            {
                const double d = std::abs (before.getSample (c, i) - after.getSample (c, i));
                if (i >= fadeFrom && i < fadeTo) worstFade = juce::jmax (worstFade, d); else worst = juce::jmax (worst, d);
            }
        check (before.getNumSamples() > 0 && worst < 1.0e-6 && worstFade < 3.0e-5,
               "Consolidate: the track sounds the same, gaps and gains included, fader not printed in (difference " + dbStr (worst) + "; in the fade "
               + dbStr (worstFade) + ")");
        um.undo();
        check (track->getClips().size() == 3, "Consolidate: undo brings the three clips back");

        // pieces of one take, split and untouched: joined, no render
        {
            for (auto* c : juce::Array<te::Clip*> (track->getClips())) c->removeFromParent();
            auto whole = track->insertWaveClip ("Whole", noise, { { te::TimePosition::fromSeconds (0.0), te::TimePosition::fromSeconds (3.0) }, {} }, false);
            te::SelectableList l; l.add (whole.get());
            auto pieces = te::splitClips (l, te::TimePosition::fromSeconds (1.0));
            juce::Array<te::Clip*> now;
            for (auto* c : track->getClips()) now.add (c);
            if (now.size() == 2)
            {
                te::SelectableList l2; l2.add (now[1]);
                te::splitClips (l2, te::TimePosition::fromSeconds (2.0));
            }
            now.clear();
            for (auto* c : track->getClips()) now.add (c);
            check (now.size() == 3 && co::joinsWithoutRender (now), "Consolidate: three touching pieces of one take are joined without a render");
            juce::ignoreUnused (pieces);
        }

        // MIDI: two clips into one, each note where it was; a note outside its clip's window (not heard) is not kept
        {
            auto* mt = te::getAudioTracks (*edit)[1];
            auto& tempo = edit->tempoSequence;
            auto m1 = mt->insertMIDIClip ("Riff", { tempo.toTime (te::BeatPosition::fromBeats (0)), tempo.toTime (te::BeatPosition::fromBeats (4)) }, nullptr);
            auto m2 = mt->insertMIDIClip ("Riff 2", { tempo.toTime (te::BeatPosition::fromBeats (8)), tempo.toTime (te::BeatPosition::fromBeats (12)) }, nullptr);
            m1->getSequence().addNote (60, te::BeatPosition::fromBeats (0), te::BeatDuration::fromBeats (1), 100, 0, nullptr);
            m1->getSequence().addNote (64, te::BeatPosition::fromBeats (2), te::BeatDuration::fromBeats (1), 90, 0, nullptr);
            m1->getSequence().addNote (67, te::BeatPosition::fromBeats (6), te::BeatDuration::fromBeats (1), 80, 0, nullptr);   // beyond the clip's end
            m2->getSequence().addNote (72, te::BeatPosition::fromBeats (1), te::BeatDuration::fromBeats (2), 70, 0, nullptr);
            um.beginNewTransaction ("Consolidate MIDI");
            auto mplans = co::plan ({ m1.get(), m2.get() });
            te::MidiClip* merged = mplans.size() == 1 ? co::mergeMidi (*mplans[0].track, mplans[0].midi, mplans[0].range) : nullptr;
            juce::StringArray got;
            if (merged != nullptr)
                for (auto* n : merged->getSequence().getNotes())
                    got.add (juce::String (n->getNoteNumber()) + "@" + juce::String (tempo.toBeats (n->getEditStartTime (*merged)).inBeats(), 2) + "v" + juce::String (n->getVelocity()));
            check (merged != nullptr && mt->getClips().size() == 1 && got.joinIntoString (" ") == "60@0.00v100 64@2.00v90 72@9.00v70",
                   "Consolidate: two MIDI clips become one, each note where it played, the unheard one left out (" + got.joinIntoString (" ") + ")");
        }
    }
}

#include "../src/midi/NoteVariation.h"

namespace notevartest
{
    namespace nv = tonkori::notevar;

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("chance.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto& tempo = edit->tempoSequence;
        auto clip = t->insertMIDIClip ("Chance", { tempo.toTime (te::BeatPosition::fromBeats (0)), tempo.toTime (te::BeatPosition::fromBeats (4)) }, nullptr);
        auto& seq = clip->getSequence();
        auto add = [&] (int pitch, double beat) { return seq.addNote (pitch, te::BeatPosition::fromBeats (beat), te::BeatDuration::fromBeats (0.5), 100, 0, nullptr); };
        add (60, 0.0);                                   // always
        auto* half = add (62, 1.0);     nv::setChance (*half, 0.5, nullptr);
        auto* never = add (64, 2.0);    nv::setChance (*never, 0.0, nullptr);
        auto* ga = add (67, 3.0);       nv::setGroup (*ga, 1, nullptr);
        auto* gb = add (71, 3.0);       nv::setGroup (*gb, 1, nullptr);
        auto* range = add (72, 3.5);    nv::setVelRange (*range, 27, nullptr);
        nv::refresh (*clip);
        check ((int) clip->state.getProperty (nv::variantsProp, 1) == nv::variations, "Note chance: a clip with chances asks the engine for 64 variations");

        // 4000 passes
        juce::Random rng (4949);
        int c60 = 0, c62 = 0, c64 = 0, cA = 0, cB = 0, both = 0, c72 = 0, vMin = 200, vMax = -1;
        const int passes = 4000;
        for (int i = 0; i < passes; ++i)
        {
            auto ms = nv::rolled (seq, *clip, te::MidiList::TimeBase::beatsRaw, false, rng);
            bool a = false, b = false;
            for (auto* e : ms)
            {
                if (! e->message.isNoteOn()) continue;
                const int p = e->message.getNoteNumber();
                c60 += p == 60; c62 += p == 62; c64 += p == 64;
                if (p == 67) a = true;
                if (p == 71) b = true;
                if (p == 72) { ++c72; vMin = juce::jmin (vMin, (int) e->message.getVelocity()); vMax = juce::jmax (vMax, (int) e->message.getVelocity()); }
            }
            cA += a; cB += b; both += a && b;
        }
        check (c60 == passes && c64 == 0, "Note chance: 100 % plays every pass, 0 % never (" + juce::String (c60) + ", " + juce::String (c64) + ")");
        check (std::abs (c62 - passes / 2) < passes / 20, "Note chance: 50 % plays about half the passes (" + juce::String (c62) + " of " + juce::String (passes) + ")");
        check (both == 0 && cA + cB == passes && std::abs (cA - passes / 2) < passes / 20,
               "Note chance: of a probability group exactly one note plays each pass, each about half the time (" + juce::String (cA) + " / " + juce::String (cB) + ")");
        check (c72 == passes && vMin >= 100 && vMax <= 127 && vMax - vMin >= 20,
               "Note chance: a velocity range of +27 plays between 100 and 127 (" + juce::String (vMin) + " to " + juce::String (vMax) + ")");

        // through the engine: the playback export varies; a MIDI file export writes every note
        std::set<int> counts;
        for (int i = 0; i < 64; ++i)
        {
            auto ms = seq.exportToPlaybackMidiSequence (*clip, te::MidiList::TimeBase::beatsRaw, false);
            int n = 0;
            for (auto* e : ms) n += e->message.isNoteOn();
            counts.insert (n);
        }
        check (counts.size() >= 2, "Note chance: the engine's playback sequences differ from pass to pass (" + juce::String ((int) counts.size()) + " different note counts)");
        {
            const juce::ScopedValueSetter<bool> ex (nv::exporting(), true);
            auto ms = seq.exportToPlaybackMidiSequence (*clip, te::MidiList::TimeBase::beatsRaw, false);
            int n = 0;
            for (auto* e : ms) n += e->message.isNoteOn();
            check (n == 6, "Note chance: a MIDI file export writes every note as written (" + juce::String (n) + " of 6)");
        }

        // undo takes a chance back; a clip without any goes back to one sequence
        auto& um = edit->getUndoManager();
        um.beginNewTransaction ("Chance");
        nv::setChance (*seq.getNotes()[0], 0.25, &um);
        um.undo();
        check (nv::chanceOf (*seq.getNotes()[0]) == 1.0, "Note chance: undo restores the chance");
        for (auto* n : seq.getNotes()) { nv::setChance (*n, 1.0, nullptr); nv::setGroup (*n, 0, nullptr); nv::setVelRange (*n, 0, nullptr); }
        nv::refresh (*clip);
        check (! clip->state.hasProperty (nv::variantsProp), "Note chance: with every note certain again, the clip plays one sequence");
    }
}

#include "../src/midi/MidiTools12.h"

namespace live12test
{
    namespace mt = tonkori::midi;

    inline juce::String notesOf (te::MidiClip& c)
    {
        auto n = mt::allNotes (c);
        mt::sortByTime (n);
        juce::StringArray s;
        for (auto* x : n) s.add (juce::String (x->getNoteNumber()) + "@" + juce::String (mt::start (x), 3) + "+" + juce::String (mt::length (x), 3) + "v" + juce::String (x->getVelocity()));
        return s.joinIntoString (" ");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("live12.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto& tempo = edit->tempoSequence;
        auto clip = t->insertMIDIClip ("Tools", { tempo.toTime (te::BeatPosition::fromBeats (0)), tempo.toTime (te::BeatPosition::fromBeats (16)) }, nullptr);
        auto& seq = clip->getSequence();
        auto reset = [&] (std::vector<std::tuple<int, double, double, int>> ns)
        {
            for (auto* n : mt::allNotes (*clip)) seq.removeNote (*n, nullptr);
            for (auto [p, s, l, v] : ns) seq.addNote (p, te::BeatPosition::fromBeats (s), te::BeatDuration::fromBeats (l), v, 0, nullptr);
        };
        tonkori::notes::Scale cmaj; cmaj.root = 0; cmaj.type = 1;

        reset ({ { 60, 0, 0.5, 100 }, { 60, 1, 0.5, 90 }, { 60, 3, 1, 80 }, { 64, 0, 1, 70 } });
        mt::join (*clip, mt::allNotes (*clip));
        check (notesOf (*clip) == "60@0.000+4.000v100 64@0.000+1.000v70", "Live 12 Join: three C notes with gaps become one from the first start to the last end (" + notesOf (*clip) + ")");

        reset ({ { 60, 1, 1, 100 }, { 62, 2, 1, 100 }, { 64, 3, 1, 100 } });
        mt::fitToRange (*clip, mt::allNotes (*clip), { 4.0, 10.0 });
        check (notesOf (*clip) == "60@4.000+2.000v100 62@6.000+2.000v100 64@8.000+2.000v100", "Live 12 Fit to Time Range: 3 beats onto 6, starting at 4 (" + notesOf (*clip) + ")");

        reset ({ { 60, 0, 1, 100 }, { 62, 1, 1, 100 } });
        mt::toggleDeactivated (*clip, mt::allNotes (*clip));
        bool allMuted = true; for (auto* n : mt::allNotes (*clip)) allMuted = allMuted && n->isMute();
        mt::toggleDeactivated (*clip, mt::allNotes (*clip));
        bool noneMuted = true; for (auto* n : mt::allNotes (*clip)) noneMuted = noneMuted && ! n->isMute();
        check (allMuted && noneMuted, "Deactivate (0): the notes go quiet, and come back");
        {
            mt::toggleDeactivated (*clip, { mt::allNotes (*clip)[0] });
            auto ms = seq.exportToPlaybackMidiSequence (*clip, te::MidiList::TimeBase::beatsRaw, false);
            int ons = 0; for (auto* e : ms) ons += e->message.isNoteOn();
            check (ons == 1, "Deactivate (0): a deactivated note does not play (" + juce::String (ons) + " of 2 play)");
        }

        reset ({ { 64, 0, 1, 100 }, { 71, 1, 1, 100 } });
        mt::transposeInScale (*clip, mt::allNotes (*clip), 1, cmaj);
        check (notesOf (*clip) == "65@0.000+1.000v100 72@1.000+1.000v100", "In-scale transpose: E up a degree is F, B is C (" + notesOf (*clip) + ")");
        mt::transposeInScale (*clip, mt::allNotes (*clip), -2, cmaj);
        check (notesOf (*clip) == "62@0.000+1.000v100 69@1.000+1.000v100", "In-scale transpose: two degrees down, D and A (" + notesOf (*clip) + ")");

        reset ({ { 60, 0, 0.5, 100 }, { 67, 2, 0.5, 100 } });
        mt::ConnectOptions co; co.rate = 0.5; co.density = 1.0;
        const int conn = mt::connect (*clip, mt::allNotes (*clip), co, cmaj);
        check (conn == 3 && notesOf (*clip) == "60@0.000+0.500v100 62@0.500+0.450v80 64@1.000+0.450v80 65@1.500+0.450v80 67@2.000+0.500v100",
               "Connect: passing notes fill the gap, on the rate, rising in the scale (" + notesOf (*clip) + ")");

        reset ({ { 60, 1, 0.5, 100 } });
        mt::OrnamentOptions oo; oo.kind = mt::OrnamentKind::graceAbove; oo.count = 2; oo.offset = 0.125;
        mt::ornament (*clip, mt::allNotes (*clip), oo, cmaj);
        check (notesOf (*clip) == "64@0.750+0.113v60 62@0.875+0.113v60 60@1.000+0.500v100", "Ornament: two grace notes from above, in the scale, softer (" + notesOf (*clip) + ")");

        reset ({ { 60, 0, 1, 100 }, { 62, 1, 1, 90 }, { 64, 2, 1, 80 } });
        mt::recombine (*clip, mt::allNotes (*clip), mt::Dimension::pitch, mt::RecombineMode::rotate, 1);
        check (notesOf (*clip) == "62@0.000+1.000v100 64@1.000+1.000v90 60@2.000+1.000v80", "Recombine: pitches rotate, positions and velocities stay (" + notesOf (*clip) + ")");
        mt::recombine (*clip, mt::allNotes (*clip), mt::Dimension::velocity, mt::RecombineMode::mirror);
        check (notesOf (*clip) == "62@0.000+1.000v80 64@1.000+1.000v90 60@2.000+1.000v100", "Recombine: velocities mirrored (" + notesOf (*clip) + ")");

        reset ({ { 60, 0, 0.25, 100 }, { 62, 1, 0.25, 100 }, { 64, 3, 0.25, 100 } });
        mt::SpanOptions so; so.mode = mt::SpanMode::legato;
        mt::spanLengths (*clip, mt::allNotes (*clip), so);
        check (notesOf (*clip).startsWith ("60@0.000+1.000v100 62@1.000+2.000v100"), "Span legato: each note runs to the next (" + notesOf (*clip) + ")");

        reset ({ { 60, 0, 1, 100 }, { 60, 2, 1, 100 }, { 60, 4, 1, 100 } });
        mt::timeWarp (*clip, mt::allNotes (*clip), 0.5);
        auto warped = mt::allNotes (*clip); mt::sortByTime (warped);
        check (std::abs (mt::start (warped[0])) < 1e-9 && mt::start (warped[1]) > 2.2 && mt::start (warped[1]) < 4.0,
               "Time Warp: the middle note moves later (accelerando: notes bunch toward the end) (" + notesOf (*clip) + ")");

        reset ({ { 60, 0, 1, 50 }, { 60, 1, 1, 50 }, { 60, 2, 1, 50 }, { 60, 3, 1, 50 }, { 60, 4, 1, 50 } });
        mt::velocityShape (*clip, mt::allNotes (*clip), mt::Shape::arch, 40, 120);
        check (notesOf (*clip) == "60@0.000+1.000v40 60@1.000+1.000v97 60@2.000+1.000v120 60@3.000+1.000v97 60@4.000+1.000v40", "Velocity Shaper: an arch from 40 to 120 over the onsets (" + notesOf (*clip) + ")");

        reset ({});
        mt::StacksOptions st;
        const int chords = mt::stacks (*clip, { 0.0, 16.0 }, st, cmaj);
        check (chords == 12 && notesOf (*clip).startsWith ("60@0.000+3.920v96 64@0.000+3.920v96 67@0.000+3.920v96 57@4.000"),
               "Stacks: I vi IV V in C, triads near middle C (" + notesOf (*clip).substring (0, 120) + "...)");

        reset ({});
        mt::euclidean (*clip, { 0.0, 4.0 }, { { 36, 3, 8, 0, 100 } }, 0.5);
        check (notesOf (*clip) == "36@0.000+0.450v100 36@1.500+0.450v100 36@3.000+0.450v100", "Euclidean: 3 in 8 is the tresillo (" + notesOf (*clip) + ")");

        reset ({});
        mt::SeedOptions sd; sd.count = 12; sd.low = 60; sd.high = 72; sd.seed = 7;
        mt::seedNotes (*clip, { 0.0, 8.0 }, sd, cmaj);
        bool inScale = true, inRange = true;
        for (auto* n : mt::allNotes (*clip)) { const int pc = n->getNoteNumber() % 12; inScale = inScale && (pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11); inRange = inRange && n->getNoteNumber() >= 60 && n->getNoteNumber() <= 72; }
        const auto first = notesOf (*clip);
        reset ({});
        mt::seedNotes (*clip, { 0.0, 8.0 }, sd, cmaj);
        check (mt::allNotes (*clip).size() == 12 && inScale && inRange && notesOf (*clip) == first, "Seed: 12 notes in C major between C4 and C5, the same again for the same seed");

        reset ({});
        const int r = mt::shapeNotes (*clip, { 0.0, 4.0 }, mt::Shape::rampUp, 60, 72, 0.5, 1.0, cmaj);
        auto sh = mt::allNotes (*clip); mt::sortByTime (sh);
        bool rising = true; for (size_t i = 1; i < sh.size(); ++i) rising = rising && sh[i]->getNoteNumber() >= sh[i - 1]->getNoteNumber();
        check (r == 8 && rising, "Shape: a rising ramp, eight notes, never falling (" + notesOf (*clip) + ")");

        reset ({});
        mt::RhythmOptions ro; ro.density = 0.5; ro.seed = 3;
        const int hits = mt::rhythm (*clip, { 0.0, 4.0 }, ro);
        check (hits >= 4 && hits <= 14, "Rhythm: a pattern of hits at the rate (" + juce::String (hits) + " in a bar of sixteenths)");
    }
}

#include "../src/midi/Capture.h"

namespace capturetest
{
    inline void tests()
    {
        // played onsets at 96 bpm, with human timing (+/- 12 ms) and a few rests
        for (double bpm : { 96.0, 128.0, 82.0 })
        {
            std::vector<std::pair<double, int>> onsets;
            juce::Random r (7);
            const double beat = 60.0 / bpm;
            const int pattern[] = { 0, 2, 3, 4, 6, 8, 10, 11, 12, 14, 16, 18, 19, 20, 22, 24, 26, 28, 30 };     // sixteenths
            for (int k : pattern)
                onsets.push_back ({ 1.37 + k * beat / 4.0 * 2.0 + (r.nextDouble() - 0.5) * 0.024, k % 4 == 0 ? 110 : 80 });
            const double found = tonkori::capture::detectTempo (onsets);
            check (std::abs (found - bpm) < 1.0, "Capture MIDI: the tempo of a played phrase at " + juce::String (bpm, 0) + " bpm is found (" + juce::String (found, 1) + ")");
        }
    }
}
