// Included by EngineSelfTest.cpp. Main line, the owner's ask of 13 Dec: Cmd-D duplicates a track or a clip exactly as
// Ableton Live does (group 125). Written before the code.
//
// What Live does, and what these checks hold Tonkori to:
//  - Tracks (a track header or a mixer strip clicked last, or a track selected with no clip or time selection): each
//    selected track is copied with everything on it, every attribute and plug-in (clips,
//    plug-ins, fader, pan, colour, output) and the copies sit right after the last selected track, in order, as a block.
//    The copy keeps the name. A group comes with all its members, and the copied members belong to the copied group.
//    A member duplicated on its own stays in its group. The copies become the selection, so Cmd-D again copies them.
//  - Clips: the copies go right after the selection's end, keeping their places relative to each other, and replace
//    what lay under them (clips never overlap in Live's arrangement). The copies become the selection.
//  - A time selection: what lies inside it on its tracks is copied right after it, replacing what was there; the
//    clipboard is left alone.
//  - One Undo takes a Cmd-D back.

namespace duplicatetest
{
    namespace dup = tonkori::duplicate;
    namespace gr = tonkori::groups;

    inline te::TimePosition at (double s)     { return te::TimePosition::fromSeconds (s); }
    inline te::TimeRange span (double a, double b) { return { at (a), at (b) }; }
    inline bool near (te::TimePosition a, double s) { return std::abs (a.inSeconds() - s) < 1e-6; }

    inline te::MidiClip* midiClip (te::AudioTrack& t, double a, double b, const juce::String& name)
    {
        auto c = t.insertMIDIClip (span (a, b), nullptr);
        if (c != nullptr) c->setName (name);
        return c.get();
    }

    /** The main-lane clips of a track, sorted by start, as "name a-b" strings (two decimals). */
    inline juce::String layout (te::AudioTrack& t)
    {
        juce::Array<te::Clip*> cs;
        for (auto* c : t.getClips()) if (! tonkori::takes::isTake (*c)) cs.add (c);
        std::sort (cs.begin(), cs.end(), [] (te::Clip* a, te::Clip* b) { return a->getPosition().getStart() < b->getPosition().getStart(); });
        juce::StringArray r;
        for (auto* c : cs) r.add (c->getName() + " " + juce::String (c->getPosition().getStart().inSeconds(), 2) + "-" + juce::String (c->getPosition().getEnd().inSeconds(), 2));
        return r.joinIntoString (", ");
    }

    inline juce::String names (te::Edit& e)
    {
        juce::StringArray r;
        for (auto* t : te::getAudioTracks (e)) r.add (t->getName());
        return r.joinIntoString (", ");
    }

    inline std::unique_ptr<te::Edit> makeEdit (te::Engine& engine, const juce::File& dir, const juce::String& name)
    {
        auto f = dir.getChildFile ("dup-" + name + ".tracktionedit");
        f.deleteFile();
        return te::createEmptyEdit (engine, f);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // which Cmd-D: the tracks when a header was clicked last; else a time selection; else the clips
        check (dup::choose (true, true, true, true) == dup::What::tracks, "Cmd-D after a click on a track header duplicates the tracks, even with a time selection standing");
        check (dup::choose (false, true, true, true) == dup::What::time, "Cmd-D after a time selection duplicates the time");
        check (dup::choose (false, true, false, true) == dup::What::clips, "Cmd-D with clips selected (no time selection) duplicates the clips");
        check (dup::choose (false, true, false, false) == dup::What::tracks, "Cmd-D with a track selected and no clip or time selection duplicates the track (the owner, 13 Dec: select a track, Cmd-D)");
        check (dup::choose (false, false, false, false) == dup::What::none, "Cmd-D with nothing selected does nothing");
        check (dup::choose (true, false, false, true) == dup::What::clips, "Cmd-D with no track selected falls back to the clips");

        // ---- tracks ----
        {
            auto edit = makeEdit (engine, dir, "tracks");
            edit->ensureNumberOfAudioTracks (3);
            auto all = te::getAudioTracks (*edit);
            auto* bass = all[0]; auto* keys = all[1]; auto* drums = all[2];
            bass->setName ("Bass"); keys->setName ("Keys"); drums->setName ("Drums");
            midiClip (*bass, 0.0, 2.0, "riff");
            midiClip (*bass, 4.0, 6.0, "riff 2");
            bass->setColour (juce::Colours::orange);
            if (auto* vp = bass->getVolumePlugin()) { vp->setVolumeDb (-6.0f); vp->setPan (-0.5f); }
            // a plug-in with its own settings, automation on the fader, a comment, a height, mute
            auto eq = edit->getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {});
            bass->pluginList.insertPlugin (eq, 0, nullptr);
            if (auto* eqp = dynamic_cast<te::EqualiserPlugin*> (eq.get())) eqp->loGain->setParameter (5.0f, juce::sendNotificationSync);
            if (auto* vp = bass->getVolumePlugin())
            {
                vp->volParam->getCurve().addPoint (at (0.0), 0.5f, 0.0f, nullptr);
                vp->volParam->getCurve().addPoint (at (4.0), 0.8f, 0.0f, nullptr);
            }
            bass->state.setProperty ("tkComment", "low end", nullptr);
            bass->state.setProperty ("tkHeight", 120, nullptr);
            bass->setMute (true);
            auto& um = edit->getUndoManager();

            um.beginNewTransaction ("Duplicate");
            auto copies = dup::tracks (*edit, { bass });
            all = te::getAudioTracks (*edit);
            auto* copy = copies.getFirst();
            check (copies.size() == 1 && all.size() == 4 && all[1] == copy, "Duplicate a track: the copy sits right under it");
            check (copy != nullptr && copy->getName() == "Bass", "Duplicate a track: the copy keeps the name, as in Live (got " + (copy ? copy->getName() : juce::String ("none")) + ")");
            check (copy != nullptr && layout (*copy) == layout (*bass) && layout (*copy) == "riff 0.00-2.00, riff 2 4.00-6.00",
                   "Duplicate a track: the copy has the same clips at the same places (" + (copy ? layout (*copy) : juce::String()) + ")");
            bool distinct = copy != nullptr;
            if (copy != nullptr)
                for (auto* c : copy->getClips()) for (auto* o : bass->getClips()) distinct = distinct && c->itemID != o->itemID;
            check (distinct && copy != nullptr && copy->itemID != bass->itemID, "Duplicate a track: the copy and its clips are new items (their own ids)");
            auto* cvp = copy != nullptr ? copy->getVolumePlugin() : nullptr;
            auto* ovp = bass->getVolumePlugin();
            check (cvp != nullptr && ovp != nullptr && cvp->state["volume"] == ovp->state["volume"] && std::abs (cvp->getPan() + 0.5f) < 0.01f
                       && copy->getColour() == juce::Colours::orange,
                   "Duplicate a track: the copy has the same fader, pan and colour");
            check (names (*edit) == "Bass, Bass, Keys, Drums", "Duplicate a track: the others keep their places (" + names (*edit) + ")");
            if (copy != nullptr)
            {
                // everything on the track comes along: the whole state matches, item ids aside
                // ids aside; empty containers the engine makes on its own (clip slots) aside; children in a stable order
                std::function<void (juce::ValueTree&)> strip = [&] (juce::ValueTree& v)
                {
                    for (auto id : { te::IDs::id, juce::Identifier ("uid") }) v.removeProperty (id, nullptr);
                    if (v.hasType (te::IDs::PLUGIN)) v.removeProperty ("parameters", nullptr);   // the engine's own cache of the values below
                    for (int i = v.getNumChildren(); --i >= 0;)
                    {
                        auto ch = v.getChild (i);
                        strip (ch);
                        if (ch.getNumChildren() == 0 && ch.getNumProperties() == 0) v.removeChild (i, nullptr);
                    }
                    juce::Array<juce::ValueTree> kids;
                    for (auto ch : v) kids.add (ch);
                    std::stable_sort (kids.begin(), kids.end(), [] (const juce::ValueTree& x, const juce::ValueTree& y) { return x.getType().toString() < y.getType().toString(); });
                    v.removeAllChildren (nullptr);
                    for (auto& ch : kids) v.appendChild (ch, nullptr);
                };
                bass->flushStateToValueTree(); copy->flushStateToValueTree();
                auto a = bass->state.createCopy(), b = copy->state.createCopy();
                strip (a); strip (b);
                // where they differ, if they do: the first property or child that is not the same
                std::function<juce::String (const juce::ValueTree&, const juce::ValueTree&, juce::String)> diff = [&] (const juce::ValueTree& x, const juce::ValueTree& y, juce::String path) -> juce::String
                {
                    path += "/" + x.getType().toString();
                    if (x.getType() != y.getType()) return path + " type " + y.getType().toString();
                    for (int i = 0; i < x.getNumProperties(); ++i)
                    {
                        auto n = x.getPropertyName (i);
                        if (! y.hasProperty (n) || y[n] != x[n]) return path + "@" + n.toString() + " " + x[n].toString().substring (0, 40) + " vs " + y[n].toString().substring (0, 40);
                    }
                    if (x.getNumProperties() != y.getNumProperties())
                        for (int i = 0; i < y.getNumProperties(); ++i) if (! x.hasProperty (y.getPropertyName (i))) return path + "@" + y.getPropertyName (i).toString() + " only on the copy";
                    if (x.getNumChildren() != y.getNumChildren()) return path + " children " + juce::String (x.getNumChildren()) + " vs " + juce::String (y.getNumChildren());
                    for (int i = 0; i < x.getNumChildren(); ++i) if (auto d = diff (x.getChild (i), y.getChild (i), path); d.isNotEmpty()) return d;
                    return {};
                };
                const auto where = diff (a, b, {});
                check (where.isEmpty(), "Duplicate a track: the copy's whole state is the original's, item ids aside (every attribute and plug-in)" + (where.isEmpty() ? juce::String() : " (differs at " + where + ")"));
                // and every parameter on the track, fader to plug-ins, holds the same value
                {
                    auto pa = bass->getAllAutomatableParams(), pb = copy->getAllAutomatableParams();
                    bool same = pa.size() == pb.size();
                    juce::String odd;
                    for (int i = 0; same && i < pa.size(); ++i)
                    {
                        auto& ca = pa[i]->getCurve();
                        auto& cb = pb[i]->getCurve();
                        same = pa[i]->paramID == pb[i]->paramID && ca.getNumPoints() == cb.getNumPoints();
                        if (same && ca.getNumPoints() == 0)      // an automated one plays its curve: the curves are compared instead
                            same = std::abs (pa[i]->getCurrentBaseValue() - pb[i]->getCurrentBaseValue()) < 1e-5f;
                        for (int k = 0; same && k < ca.getNumPoints(); ++k)
                            same = ca.getPointTime (k) == cb.getPointTime (k) && std::abs (ca.getPointValue (k) - cb.getPointValue (k)) < 1e-6f;
                        if (! same) odd = pa[i]->paramID + " " + juce::String (pa[i]->getCurrentBaseValue()) + " vs " + pb[i]->paramID + " " + juce::String (pb[i]->getCurrentBaseValue());
                    }
                    check (same, "Duplicate a track: every parameter (" + juce::String (pa.size()) + ") holds the same value and automation on the copy" + (odd.isEmpty() ? juce::String() : " (" + odd + ")"));
                }
                auto* ceq = copy->pluginList.findFirstPluginOfType<te::EqualiserPlugin>();
                check (ceq != nullptr && std::abs (ceq->loGain->getCurrentValue() - 5.0f) < 0.01f, "Duplicate a track: the plug-in comes along with its settings");
                auto* cv = copy->getVolumePlugin();
                check (cv != nullptr && cv->volParam->getCurve().getNumPoints() == 2, "Duplicate a track: the automation comes along");
                check (copy->isMuted (false) && copy->state["tkComment"].toString() == "low end" && (int) copy->state["tkHeight"] == 120,
                       "Duplicate a track: mute, comments and height come along");
            }
            um.undo();
            check (te::getAudioTracks (*edit).size() == 3 && names (*edit) == "Bass, Keys, Drums", "Duplicate a track: one Undo takes it back");

            // several selected: one block after the last of them, in their order
            um.beginNewTransaction ("Duplicate");
            all = te::getAudioTracks (*edit);
            auto block = dup::tracks (*edit, { all[1], all[0] });
            check (block.size() == 2 && names (*edit) == "Bass, Keys, Bass, Keys, Drums", "Duplicate two tracks: the copies follow the last selected, in order (" + names (*edit) + ")");
            // Cmd-D again on the copies (they are the selection): another block right after them
            dup::tracks (*edit, block);
            check (names (*edit) == "Bass, Keys, Bass, Keys, Bass, Keys, Drums", "Cmd-D again duplicates the copies, right after them (" + names (*edit) + ")");
            um.undo();
        }

        // ---- groups ----
        {
            auto edit = makeEdit (engine, dir, "groups");
            edit->ensureNumberOfAudioTracks (3);
            auto all = te::getAudioTracks (*edit);
            all[0]->setName ("Vox"); all[1]->setName ("Harmony"); all[2]->setName ("Piano");
            midiClip (*all[0], 0.0, 1.0, "line");
            auto* g = gr::group (*edit, { all[0], all[1] });
            check (g != nullptr && names (*edit) == g->getName() + ", Vox, Harmony, Piano", "Groups: a group above Vox and Harmony (" + names (*edit) + ")");
            if (g == nullptr) return;
            const auto groupName = g->getName();
            auto& um = edit->getUndoManager();

            um.beginNewTransaction ("Duplicate");
            auto copies = dup::tracks (*edit, { g });
            all = te::getAudioTracks (*edit);
            check (copies.size() == 3 && names (*edit) == groupName + ", Vox, Harmony, " + groupName + ", Vox, Harmony, Piano",
                   "Duplicate a group: it comes with all its members, right after the last of them (" + names (*edit) + ")");
            if (all.size() == 7)
            {
                auto* g2 = all[3]; auto* vox2 = all[4]; auto* har2 = all[5];
                check (gr::isGroup (*g2) && gr::groupOf (*vox2) == g2 && gr::groupOf (*har2) == g2,
                       "Duplicate a group: the copied members belong to the copied group");
                check (vox2->getOutput().getDestinationTrack() == g2 && har2->getOutput().getDestinationTrack() == g2,
                       "Duplicate a group: the copied members play into the copied group");
                check (gr::groupOf (*all[1]) == g && all[1]->getOutput().getDestinationTrack() == g, "Duplicate a group: the original members stay in the original group");
                check (layout (*vox2) == "line 0.00-1.00", "Duplicate a group: the members' clips come along (" + layout (*vox2) + ")");
            }
            um.undo();
            check (names (*edit) == groupName + ", Vox, Harmony, Piano", "Duplicate a group: one Undo takes it all back");

            // a member on its own stays in its group, right under itself
            um.beginNewTransaction ("Duplicate");
            all = te::getAudioTracks (*edit);
            auto one = dup::tracks (*edit, { all[1] });
            all = te::getAudioTracks (*edit);
            check (one.size() == 1 && names (*edit) == groupName + ", Vox, Vox, Harmony, Piano" && gr::groupOf (*all[2]) == g && all[2]->getOutput().getDestinationTrack() == g,
                   "Duplicate a member: the copy stays in the group, right under the original (" + names (*edit) + ")");
            um.undo();

            // a group and one of its members selected: the group's copy already holds the member
            um.beginNewTransaction ("Duplicate");
            all = te::getAudioTracks (*edit);
            auto both = dup::tracks (*edit, { all[0], all[1] });
            check (both.size() == 3 && te::getAudioTracks (*edit).size() == 7, "Duplicate a group with one of its members selected: the member is not copied twice");
            um.undo();
        }

        // ---- clips ----
        {
            auto edit = makeEdit (engine, dir, "clips");
            edit->ensureNumberOfAudioTracks (2);
            auto all = te::getAudioTracks (*edit);
            auto* a = midiClip (*all[0], 0.0, 2.0, "A");
            midiClip (*all[0], 2.5, 5.0, "next");
            auto& um = edit->getUndoManager();

            um.beginNewTransaction ("Duplicate");
            auto made = dup::clips ({ a });
            check (made.size() == 1 && near (made.getFirst()->getPosition().getStart(), 2.0) && near (made.getFirst()->getPosition().getEnd(), 4.0),
                   "Duplicate a clip: the copy starts where it ends");
            check (layout (*all[0]) == "A 0.00-2.00, A 2.00-4.00, next 4.00-5.00",
                   "Duplicate a clip: the copy replaces what lay under it, as in Live (" + layout (*all[0]) + ")");
            auto again = dup::clips (made);
            check (again.size() == 1 && near (again.getFirst()->getPosition().getStart(), 4.0) && layout (*all[0]) == "A 0.00-2.00, A 2.00-4.00, A 4.00-6.00",
                   "Cmd-D again on the copy makes a run of them (" + layout (*all[0]) + ")");
            um.undo();
            check (layout (*all[0]) == "A 0.00-2.00, next 2.50-5.00", "Duplicate a clip: one Undo takes back the copies and what they replaced (" + layout (*all[0]) + ")");

            // clips on two tracks keep their places relative to each other
            um.beginNewTransaction ("Duplicate");
            all = te::getAudioTracks (*edit);
            te::Clip* first = nullptr;
            for (auto* c : all[0]->getClips()) if (c->getName() == "A") first = c;
            auto* b = midiClip (*all[1], 0.5, 2.5, "B");
            auto pair = dup::clips ({ first, b });
            check (pair.size() == 2, "Duplicate clips on two tracks: both copied");
            juce::String bCopy;
            for (auto* c : pair) if (c->getTrack() == all[1]) bCopy = juce::String (c->getPosition().getStart().inSeconds(), 2);
            check (bCopy == "3.00", "Duplicate clips on two tracks: the block moves by its whole length, 0 to 2.5 s, so B's copy starts at 3.00 (got " + bCopy + ")");
            um.undo();
        }

        // ---- a time selection ----
        {
            auto edit = makeEdit (engine, dir, "time");
            edit->ensureNumberOfAudioTracks (3);
            auto all = te::getAudioTracks (*edit);
            auto* long1 = midiClip (*all[0], 0.0, 3.0, "long");
            midiClip (*all[1], 1.0, 2.0, "short");
            midiClip (*all[2], 0.0, 4.0, "other");
            auto& um = edit->getUndoManager();

            um.beginNewTransaction ("Duplicate");
            auto made = dup::time ({ all[0], all[1] }, span (0.5, 2.5));
            check (layout (*all[0]) == "long 0.00-2.50, long 2.50-4.50",
                   "Duplicate a time selection: the part inside it is copied right after, replacing what was there (" + layout (*all[0]) + ")");
            te::Clip* lc = nullptr;
            for (auto* c : made) if (c->getTrack() == all[0]) lc = c;
            check (lc != nullptr && std::abs (lc->getPosition().getOffset().inSeconds() - (long1->getPosition().getOffset().inSeconds() + 0.5)) < 1e-6,
                   "Duplicate a time selection: the copy plays the same material (its start is trimmed, not shifted)");
            check (layout (*all[1]) == "short 1.00-2.00, short 3.00-4.00", "Duplicate a time selection: a clip inside it is copied whole (" + layout (*all[1]) + ")");
            check (layout (*all[2]) == "other 0.00-4.00", "Duplicate a time selection: tracks outside it are untouched");
            um.undo();
            check (layout (*all[0]) == "long 0.00-3.00" && layout (*all[1]) == "short 1.00-2.00", "Duplicate a time selection: one Undo takes it back");

            // automation inside the range is copied too, as in Live, and the curve outside both spans is unchanged
            auto* vp = all[0]->getVolumePlugin();
            if (vp != nullptr)
            {
                auto& curve = vp->volParam->getCurve();
                curve.addPoint (at (0.0), 0.2f, 0.0f, nullptr);
                curve.addPoint (at (1.0), 0.6f, 0.0f, nullptr);
                curve.addPoint (at (6.0), 0.4f, 0.0f, nullptr);
                const float before = curve.getValueAt (at (0.25), 0.0f), after = curve.getValueAt (at (5.5), 0.0f);
                const float inside = curve.getValueAt (at (1.0), 0.0f);
                um.beginNewTransaction ("Duplicate");
                dup::time ({ all[0] }, span (0.5, 2.5));
                check (std::abs (curve.getValueAt (at (3.0), 0.0f) - inside) < 1e-4f, "Duplicate a time selection: the automation inside it is copied (the point at 1.0 s is now also at 3.0 s)");
                check (std::abs (curve.getValueAt (at (0.25), 0.0f) - before) < 1e-4f && std::abs (curve.getValueAt (at (5.5), 0.0f) - after) < 1e-4f,
                       "Duplicate a time selection: the automation outside both spans is as it was");
                check (std::abs (curve.getValueAt (at (2.0), 0.0f) - curve.getValueAt (at (4.0), 0.0f)) < 1e-4f, "Duplicate a time selection: the copied span matches the original span");
                um.undo();
            }
        }
    }
}
