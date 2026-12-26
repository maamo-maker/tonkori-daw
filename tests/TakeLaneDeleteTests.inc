// Build 71, item 5 (group 221): deleting a take lane always works.
//
// The owner: "Deleting take lanes is hit or miss, sometimes it's non responsive." The lanes are drawn from 1 to the
// highest lane in use, so a take deleted from the middle (from its menu, or by selecting its clips and pressing
// Delete) left its lane standing, empty, and the delete looked as if nothing had happened; only the top lane went.
// Now the lanes close up (takes::compact), the "take N" a comped clip names follows its take, and every delete is
// one undo step.

namespace takelanedeletetest
{
    namespace tk = tonkori::takes;

    /** Each lane's first clip name, lane by lane: "1:A 2:B ...". */
    inline juce::String lanes (te::ClipTrack& t)
    {
        juce::StringArray s;
        for (int l = 1; l <= tk::numLanes (t); ++l)
        {
            auto on = tk::clipsOnLane (t, l);
            s.add (juce::String (l) + ":" + (on.isEmpty() ? juce::String ("(empty)") : on.getFirst()->getName()));
        }
        return s.joinIntoString (" ");
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto tone = dir.getChildFile ("takelane-tone.wav");
        {
            juce::AudioBuffer<float> b (1, (int) (2.0 * rate));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 220.0 * i / rate));
            writeWav (tone, b, rate, 24);
        }
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("takelane.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto& um = edit->getUndoManager();
        const te::ClipPosition pos { { 0_tp, te::TimePosition::fromSeconds (2.0) }, {} };

        // a comp on the main lane, from take 3, and four takes
        auto comp = t->insertWaveClip ("Comp", tone, pos, false);
        comp->state.setProperty (tk::fromLaneProp, 3, nullptr);
        const char* names[] = { "A", "B", "C", "D" };
        for (int l = 1; l <= 4; ++l)
            if (auto c = t->insertWaveClip (names[l - 1], tone, pos, false)) tk::setLane (*c, l);
        check (lanes (*t) == "1:A 2:B 3:C 4:D", "Take lanes: four takes to start (" + lanes (*t) + ")");

        // the middle take from its menu: the lanes above move down, no empty lane is left, the comp's "take 3" follows
        um.beginNewTransaction ("Delete take");
        const int removed = tk::deleteLane (*t, 2);
        check (removed == 1 && lanes (*t) == "1:A 2:C 3:D",
               "Take lanes: deleting a middle take leaves no empty lane (" + lanes (*t) + "; it left 1:A 2:(empty) 3:C 4:D)");
        check ((int) comp->state.getProperty (tk::fromLaneProp) == 2, "Take lanes: the comp names its take's new lane (take 2, was 3)");

        // the take the comp came from: its name goes with it
        um.beginNewTransaction ("Delete take");
        tk::deleteLane (*t, 2);
        check (lanes (*t) == "1:A 2:D" && ! comp->state.hasProperty (tk::fromLaneProp),
               "Take lanes: deleting the comp's own take drops the comp's \"take N\" (" + lanes (*t) + ")");

        // by selecting a take's clips and pressing Delete (the command removes the clips, then closes up the lanes)
        um.beginNewTransaction ("Delete");
        for (auto* c : tk::clipsOnLane (*t, 1)) c->removeFromParent();
        tk::compact (*t);
        check (lanes (*t) == "1:D", "Take lanes: a take's clips deleted by Delete close the lane up too (" + lanes (*t) + ")");

        um.undo(); um.undo(); um.undo();
        check (lanes (*t) == "1:A 2:B 3:C 4:D" && (int) comp->state.getProperty (tk::fromLaneProp) == 3,
               "Take lanes: each delete is one Undo, back to four takes and the comp's take 3 (" + lanes (*t) + ")");

        // 50 lanes in mixed states (muted, unmuted, two clips on one lane, empty gaps made by an old session), deleted
        // from the middle, the top and the bottom in turn: every delete lands; then each Undo the history holds (the
        // engine keeps 30 steps) brings back exactly the lanes before that delete
        {
            for (auto* c : juce::Array<te::Clip*> (t->getClips())) c->removeFromParent();
            for (int l = 1; l <= 50; ++l)
            {
                auto c = t->insertWaveClip ("T" + juce::String (l), tone, pos, false);
                tk::setLane (*c, l * 2);                                         // gaps: an old session's numbering
                if (l % 3 == 0) c->setMuted (false);                             // a take someone unmuted by hand
                if (l % 7 == 0)
                    if (auto c2 = t->insertWaveClip ("T" + juce::String (l) + "b", tone,
                                                    { { te::TimePosition::fromSeconds (3.0), te::TimePosition::fromSeconds (4.0) }, {} }, false))
                        tk::setLane (*c2, l * 2);
            }
            um.beginNewTransaction ("Close up");
            tk::compact (*t);
            const auto start = lanes (*t);
            check (tk::numLanes (*t) == 50 && start.startsWith ("1:T1 2:T2 3:T3") && start.endsWith ("50:T50"),
                   "Take lanes: an old session's gaps close up, order kept (" + start.substring (0, 40) + "...)");
            int landed = 0;
            juce::StringArray before;                                        // the lanes before each delete
            for (int i = 0; i < 50; ++i)
            {
                before.add (lanes (*t));
                const int n = tk::numLanes (*t);
                const int lane = i % 3 == 0 ? (n + 1) / 2 : (i % 3 == 1 ? n : 1);
                um.beginNewTransaction ("Delete take");
                tk::deleteLane (*t, lane);
                bool noGap = true;
                for (int l = 1; l <= tk::numLanes (*t); ++l) noGap = noGap && ! tk::clipsOnLane (*t, l).isEmpty();
                if (tk::numLanes (*t) == n - 1 && noGap) ++landed;
            }
            check (landed == 50 && t->getClips().isEmpty(), "Take lanes: 50 deletes from the middle, the top and the bottom, every one landed (" + juce::String (landed) + ")");
            int restored = 0;
            juce::String firstWrong;
            for (int i = 49; i >= 20; --i)                                   // the last 30 deletes, newest first
            {
                um.undo();
                if (lanes (*t) == before[i]) ++restored;
                else if (firstWrong.isEmpty()) firstWrong = "after undoing delete " + juce::String (i + 1) + ": " + lanes (*t).substring (0, 60);
            }
            check (restored == 30, "Take lanes: each of the last 30 deletes undone brings back exactly the lanes before it (" + juce::String (restored) + " of 30"
                   + (firstWrong.isEmpty() ? juce::String() : "; " + firstWrong) + ")");
        }
        juce::ignoreUnused (engine);
    }
}
