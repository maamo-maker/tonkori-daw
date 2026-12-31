#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "Wheel.h"
#include "Motion.h"
#include "../notes/NoteRender.h"
#include "../notes/NotePreview.h"
#include "../notes/NotesToMidi.h"
#include "../notes/Guide.h"
#include "SpectralWindow.h"
#include "../platform/Haptics.h"
#include "NoteFigures.h"
#include "../spectral/SpectralEdit.h"
#include "../stems/LayerModel.h"

/*  Notes: the notes of a recording, under the arrangement. It follows the audio clip that is selected there, on the same time axis when
    asked to, so a note lies under the bar it is sung in. What is drawn of a note is how loud it is (its body) and its pitch as it will
    sound (the line in it).

    Every edit is a step of the session's Undo. The clip plays the result a moment later (spectral/SpectralEdit.h's Keeper), and exports
    wait for it.

    One tool does most of it, by where the pointer is on a note: its middle for pitch and time, its ends for its length, its top corners
    for fades, the ring between two that touch for the way from one to the other. A note sounds while it is held, at the pitch it is
    dragged to (notes/NotePreview.h).

    One Voice, or Every Voice: a line that is sung or played one note at a time, or a chord, a piano part, a mix, each note of it a line of its
    own (notes/Voices.h). All the tools work on both.

    A clip that has layers (Clip > Layers) has the notes of each: a row of names at the top says whose are shown. They are edited in that layer
    alone, inside the mix; the notes of the others lie faintly behind them.

    How a note is drawn depends on how large it is: a hairline when it is a few points wide, a body from there on, its name and its
    pitch line when there is room to read them. */
namespace tonkori::ui
{
    class NotesEditor : public juce::Component, public NoteFigures, private juce::Timer, private juce::ValueTree::Listener
    {
    public:
        enum class Tool { pitchTime, drift, vibrato, formant, level, draw, inside, cut, hear };
        enum class Zone { none, body, upper, start, end, slide, fadeIn, fadeOut, pin };

        struct Hooks
        {
            std::function<te::Edit*()> edit;
            std::function<te::AudioClipBase*()> selectedClip;
            std::function<tonkori::spectral::Keeper*()> keeper;
            std::function<double()> playhead;                                                    // in the session, in seconds
            std::function<void (double)> locate;
            std::function<juce::String (double)> timeText;
            std::function<double (double, bool)> snap;                                            // a moment to the grid (free: as it is)
            std::function<std::pair<double, double> (int, int)> under;                            // what the arrangement shows from one screen x to another
            std::function<juce::Colour (te::Clip&)> hue;
            std::function<void (const juce::String&)> say;                                        // the status bar
            std::function<void()> close, maximise;
            std::function<void (te::AudioClipBase&)> openSpectral;                                 // the Spectral Editor, on the region that was made last
            std::function<notes::HeldNote*()> voice;                                               // sounds a note that is held
            std::function<bool()> playing;                                                         // (then the session is what is heard)
        };

        explicit NotesEditor (Hooks h) : hooks (std::move (h))
        {
            setComponentID ("notes.editor");
            setWantsKeyboardFocus (true);
            const char* tips[] { "Up or down changes a note's pitch, by the scale (Cmd: free). Sideways moves it. An end makes it longer or shorter, a top corner fades it, the ring between two notes is the way from one to the next. Option leaves a copy. Double-click: to the scale; in the upper third: splits it (1 or S)",
                                 "Up keeps a note's slow drift, down takes it out, further turns it over (D: without, and back)", "Up deepens its vibrato, down takes it out, further turns it over (V: without, and back)",
                                 "The colour of the voice, up or down, at the same pitch (8)", "How loud the note is; on its s, how loud that is against the tone (5 or F)", "Draws the pitch by hand. Shift: a straight line. Double-click: as sung again (3)",
                                 "Moves a place inside a note, its ends stay. Click to pin a place. Double-click: lets go of it (4)", "Cuts a note where you click (6 or C)", "The note alone, where you press; sideways through it (7 or A)" };
            for (int i = 0; i < toolCount; ++i) { auto* b = button ((Tool) i); addAndMakeVisible (b); b->setClickingTogglesState (true); b->setRadioGroupId (0x4e01); b->setTooltip (tips[i]); b->setWantsKeyboardFocus (false); }
                        pitch.setToggleState (true, juce::dontSendNotification);
            for (int k = 0; k < 12; ++k) root.addItem (juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }[k], k + 1);
            for (int k = 0; k < notes::Scale::types().size(); ++k) type.addItem (notes::Scale::types()[k], k + 1);
            for (auto* c : { &root, &type }) { addAndMakeVisible (c); c->onChange = [this] { scaleChosen(); }; c->setWantsKeyboardFocus (false); }
            engine.addItem ("Stretcher", 1); engine.addItem ("Voice", 2);
            engine.setSelectedId (1, juce::dontSendNotification);
            engine.setTooltip ("What moves this clip's notes to another pitch. Voice: Tonkori's own, for one voice or one instrument at a time. Stretcher: the library, as before");
            engine.setWantsKeyboardFocus (false);
            engine.onChange = [this] { engineChosen(); };
            addAndMakeVisible (engine);
            kind.addItem ("One Voice", 1); kind.addItem ("Every Voice", 2);
            kind.setTooltip ("What the notes are of. One voice: a line that is sung, or played one note at a time. Every voice: chords, a piano part, a mix");
            kind.setWantsKeyboardFocus (false);
            kind.onChange = [this] { setKind (kind.getSelectedId() == 2 ? notes::Kind::every : notes::Kind::one); };
            addAndMakeVisible (kind);
            addAndMakeVisible (sound_);
            sound_.setClickingTogglesState (true); sound_.setWantsKeyboardFocus (false);
            sound_.setComponentID ("notes.sound");
            sound_.setTooltip ("The sound itself behind the notes: where it is loud, at every pitch, its harmonics above it (B)");
            sound_.onClick = [this] { showSound (sound_.getToggleState()); };
            root.setTooltip ("The key the notes are pulled to. It begins as the key the take is in");
            for (auto* b : { &correct, &quantise, &follow, &large, &close }) { addAndMakeVisible (b); b->setWantsKeyboardFocus (false); }
            correct.setTooltip ("Pulls the chosen notes, or all of them, to the scale");
            correct.onClick = [this] { showCorrect(); };
            quantise.setTooltip ("The starts of the chosen notes, or of all, to the grid");
            quantise.onClick = [this] { quantiseTime(); };
            follow.setClickingTogglesState (true);
            follow.setToggleState (true, juce::dontSendNotification);
            follow.setTooltip ("The notes lie under the bars they are sung in, and move with the arrangement");
            follow.onClick = [this] { moved = false; if (! follow.getToggleState()) fit(); repaint(); };
            large.setTooltip ("Fills most of the window, and back");
            large.onClick = [this] { if (hooks.maximise) hooks.maximise(); };
            close.onClick = [this] { if (hooks.close) hooks.close(); };
            showClip (hooks.selectedClip ? hooks.selectedClip() : nullptr);
            startTimerHz (30);
        }

        ~NotesEditor() override { stopTimer(); quiet(); watch ({}); stopLooking(); }

        //==============================================================================
        // (the app's, and the robot's)
        te::AudioClipBase* clip() const
        {
            auto* e = hooks.edit ? hooks.edit() : nullptr;
            return e != nullptr && shown.isValid() ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (*e, shown)) : nullptr;
        }
        const std::vector<notes::Note>& all() const { return list; }
        const std::set<int>& chosen() const { return selection; }
        bool isLooking() const { return looking; }
        juce::Rectangle<int> canvas() const { return getLocalBounds().withTrimmedTop (barHeight() + chipsHeight() + rulerHeight).withTrimmedLeft (keysWidth); }
        /** The middle of a note, as it is drawn. */
        juce::Point<float> placeOf (int id) const
        {
            for (size_t i = 0; i < list.size(); ++i) if (list[i].id == id) { const auto [a, b] = across (i); return { 0.5f * (a + b), yOf (list[i].editedCentre()) }; }
            return {};
        }
        /** The ring between a note and the next that it touches; nothing when they do not, or are too small for it. */
        std::optional<juce::Point<float>> ringOf (int id) const { const int i = indexOf (list, id); return i >= 0 ? ringAt ((size_t) i) : std::nullopt; }
        /** What lies at a place of the picture. */
        std::pair<int, Zone> under (juce::Point<float> p) const { const auto h = hit (p); return { h.index >= 0 ? list[(size_t) h.index].id : 0, h.zone }; }
        juce::Rectangle<float> boundsOf (int id) const
        {
            for (size_t i = 0; i < list.size(); ++i) if (list[i].id == id) { const auto [a, b] = across (i); const float h = juce::jmax (6.0f, rowHeight()); return { a, yOf (list[i].editedCentre()) - 0.5f * h, b - a, h }; }
            return {};
        }
        /** Whose notes: the clip's (-1), or those of one of its layers. */
        int layerShown() const { return layer; }
        void showLayer (int index)
        {
            auto* c = clip();
            const int n = c != nullptr ? tonkori::layers::listOf (*c).getNumChildren() : 0;
            index = index < n ? juce::jmax (-1, index) : -1;
            if (index == layer) return;
            layer = index;
            selection.clear(); drag.reset(); fitted = false; over = -1; ++version_; settled(); quiet(); audio = nullptr;
            found = nullptr; file = juce::File(); list.clear(); at.clear(); lines.clear();
            stopLooking(); trouble.clear();
            refresh();
            if (hooks.say && c != nullptr) hooks.say (layer < 0 ? "The notes of " + c->getName() : "The notes of its layer " + tonkori::layers::listOf (*c).getChild (layer)[tonkori::layers::nameProp].toString());
        }
        /** One voice, or every voice of it. What was edited of the one is not there in the other: that is one step of Undo. */
        notes::Kind kindShown() const { return ofKind; }
        void setKind (notes::Kind k)
        {
            auto* c = clip();
            if (c == nullptr || k == ofKind) return;
            kindOf()[sourceOf (*c).getFullPathName()] = k;
            if (auto l = notes::listOf (*c, layer); l.isValid())
            {
                const bool edits = notes::anyEdited (l);
                auto& um = c->edit.getUndoManager();
                um.beginNewTransaction (k == notes::Kind::every ? "Every Voice" : "One Voice");
                l.getParent().removeChild (l, &um);
                um.beginNewTransaction();
                if (edits && hooks.say) hooks.say (juce::String (k == notes::Kind::every ? "Every voice" : "One voice") + ": the notes are other ones, as they were recorded. One Undo brings the edited ones back");
            }
            selection.clear(); drag.reset(); fitted = false; ++version_; quiet();
            found = nullptr; list.clear(); at.clear(); lines.clear();
            stopLooking(); trouble.clear();
            refresh();
        }
        /** The sound itself behind the notes. */
        void showSound (bool on)
        {
            sound_.setToggleState (on, juce::dontSendNotification);
            if (! on) picture = nullptr;
            else if (picture == nullptr) picture = std::make_unique<SpectralPicture> ([this] { repaint (canvas()); });
            repaint();
        }
        bool isSoundShown() const { return picture != nullptr; }
        /** Its picture is there. */
        bool isSoundDrawn() const { return picture != nullptr && picture->got().came == SpectralPicture::Came::drawn && picture->got().ask.file == file; }

        /** The chosen notes, or all of them, as a MIDI clip on a track of its own under the clip's. */
        te::MidiClip* toMidi (bool bends)
        {
            auto* c = clip();
            const auto* a = analysis();
            if (c == nullptr || a == nullptr || list.empty()) return nullptr;
            std::vector<notes::Note> some;
            std::vector<std::pair<double, double>> where;
            for (size_t i = 0; i < list.size() && i < at.size(); ++i) if (selection.empty() || selection.count (list[i].id)) { some.push_back (list[i]); where.push_back (at[i]); }
            auto& um = c->edit.getUndoManager();
            um.beginNewTransaction ("Notes to MIDI");
            const auto of = layer >= 0 ? " " + tonkori::layers::listOf (*c).getChild (layer)[tonkori::layers::nameProp].toString() : juce::String();
            auto* m = notes::toMidi (*c, *a, some, where, mapOf (*c), bends, c->getName() + of + " notes");
            um.beginNewTransaction();
            if (hooks.say) hooks.say (m == nullptr ? juce::String ("There is no note to put on a MIDI track") : juce::String (m->getSequence().getNumNotes()) + (m->getSequence().getNumNotes() == 1 ? " note" : " notes") + " on a MIDI track under the clip's" + (bends ? ", with their bends" : ""));
            return m;
        }
        /** The chosen notes as regions of the Spectral Editor: each along its own line as it was sung, with its harmonics. They change nothing until
            something is done with them there. */
        int toRegions()
        {
            auto* c = clip();
            const auto* a = analysis();
            if (c == nullptr || a == nullptr || layer >= 0 || selection.empty()) return 0;
            auto& um = c->edit.getUndoManager();
            um.beginNewTransaction ("Notes as Spectral Regions");
            int made = 0;
            for (auto n : list)
            {
                if (! selection.count (n.id) || n.copy) continue;
                n.resetEdits();
                std::vector<std::pair<double, double>> line;
                for (auto& [t, p] : notes::simplified (notes::lineOf (*a, n, { n.start, n.end }), 0.03)) line.push_back ({ t, notes::midiToHz (p) });
                if (line.size() < 2) continue;
                tonkori::spectral::add (*c, tonkori::spectral::alongNote (line), &um);
                ++made;
            }
            um.beginNewTransaction();
            if (made > 0 && hooks.openSpectral) hooks.openSpectral (*c);
            if (made > 0 && hooks.say) hooks.say (juce::String (made) + (made == 1 ? " note is a region" : " notes are regions") + " of the Spectral Editor now, harmonics and all: Level, Heal and Off are there");
            return made;
        }

        /** The MIDI clips that sound while this one does, the nearest track first: any of them can be the guide. */
        std::vector<te::MidiClip*> guides() const
        {
            std::vector<te::MidiClip*> all;
            auto* c = clip();
            if (c == nullptr) return all;
            const auto tracks = te::getAudioTracks (c->edit);
            const int own = tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack()));
            std::vector<std::pair<int, te::MidiClip*>> by;
            for (int i = 0; i < tracks.size(); ++i)
                for (auto* x : tracks[i]->getClips())
                    if (auto* m = dynamic_cast<te::MidiClip*> (x); m != nullptr && m->getPosition().time.overlaps (c->getPosition().time) && m->getSequence().getNumNotes() > 0) by.push_back ({ std::abs (i - own), m });
            std::stable_sort (by.begin(), by.end(), [] (auto& x, auto& y) { return x.first < y.first; });
            for (auto& [d, m] : by) all.push_back (m);
            return all;
        }

        /** The chosen notes, or all of them, to the notes of a MIDI clip: each to the one it is, in the octave it was sung in. `time`: and when
            that one sounds. How many went. */
        int followMidi (te::MidiClip& guide, bool time)
        {
            auto* c = clip();
            if (c == nullptr || list.empty()) return 0;
            const auto map = mapOf (*c);
            const auto& tempo = c->edit.tempoSequence;
            const auto span = guide.getPosition().time;
            std::vector<notes::GuideNote> asks, sung;
            for (auto* n : guide.isLooping() ? guide.getSequenceLooped().getNotes() : guide.getSequence().getNotes())
            {
                if (n->isMute()) continue;
                const auto at = guide.isLooping() ? tempo.toBeats (span.getStart()).inBeats() + n->getStartBeat().inBeats() : guide.getContentStartBeat().inBeats() + n->getStartBeat().inBeats();
                const double s = tempo.toTime (te::BeatPosition::fromBeats (at)).inSeconds(), e = tempo.toTime (te::BeatPosition::fromBeats (at + n->getLengthBeats().inBeats())).inSeconds();
                if (e > span.getStart().inSeconds() && s < span.getEnd().inSeconds()) asks.push_back ({ juce::jmax (s, span.getStart().inSeconds()), juce::jmin (e, span.getEnd().inSeconds()), (double) n->getNoteNumber() });
            }
            std::sort (asks.begin(), asks.end(), [] (auto& x, auto& y) { return x.from < y.from; });
            std::vector<size_t> which;
            for (size_t i = 0; i < list.size() && i < at.size(); ++i)
            {
                if (list[i].mute || ! (selection.empty() || selection.count (list[i].id))) continue;
                double s = map.toSession (at[i].first), e = map.toSession (at[i].second);
                if (s > e) std::swap (s, e);
                sung.push_back ({ s, e, list[i].editedCentre() }); which.push_back (i);
            }
            double octaves = 0;
            const auto of = notes::guidedBy (sung, asks, octaves);
            const int went = (int) std::count_if (of.begin(), of.end(), [] (int k) { return k >= 0; });
            if (went == 0) { if (hooks.say) hooks.say ("No note of " + guide.getName() + " sounds where these do"); return 0; }
            const auto to = notes::timedBy (sung, asks, of);
            apply (time ? "Follow a MIDI Clip, Pitch and Time" : "Follow a MIDI Clip", [&] (auto& v)
            {
                for (size_t k = 0; k < which.size(); ++k)
                {
                    if (of[k] < 0) continue;
                    auto& n = v[which[k]];
                    n.pitchOffset += asks[(size_t) of[k]].pitch + octaves - n.editedCentre();
                    if (! time) continue;
                    double s = map.toRecording (to[k].first), e = map.toRecording (to[k].second);
                    if (s > e) std::swap (s, e);
                    n.newStart = juce::jmax (0.0, s); n.newEnd = juce::jmax (n.newStart + 0.02, e);
                }
            });
            if (hooks.say) hooks.say (juce::String (went) + (went == 1 ? " note follows " : " notes follow ") + guide.getName() + (octaves != 0 ? ", " + juce::String (juce::roundToInt (std::abs (octaves) / 12.0)) + (std::abs (octaves) > 12 ? " octaves " : " octave ") + (octaves < 0 ? "under" : "over") + " it" : juce::String())
                                      + (went < (int) sung.size() ? "; " + juce::String ((int) sung.size() - went) + " had none near" : juce::String()));
            return went;
        }
        void setEngine (bool voice) { engine.setSelectedId (voice ? 2 : 1, juce::sendNotificationSync); }
        void setTool (Tool t) { button (t)->setToggleState (true, juce::sendNotification); if (hooks.say) hooks.say (button (t)->getButtonText()); }
        void select (std::set<int> ids) { selection = std::move (ids); ++version_; repaint(); }
        void setScale (int key, int kind) { scale.root = key; scale.type = kind; root.setSelectedId (key + 1, juce::dontSendNotification); type.setSelectedId (kind + 1, juce::dontSendNotification); repaint(); }
        void showAgain() { refresh(); }
        float xOfSession (double t) const { return xOf (t); }
        /** Where a note sounds, in the recording's time. */
        std::pair<double, double> placesOf (int id) const { const int i = indexOf (list, id); return i >= 0 && i < (int) at.size() ? at[(size_t) i] : std::pair<double, double>(); }
        void setFollowing (bool on) { follow.setToggleState (on, juce::sendNotificationSync); }
        bool isFollowing() const { return follow.getToggleState() && hooks.under != nullptr; }
        void grab() { grabKeyboardFocus(); }

        /** All that was found, in view. */
        void fit()
        {
            auto* c = clip();
            if (c == nullptr) return;
            v0 = c->getPosition().getStart().inSeconds(); v1 = juce::jmax (v0 + 0.05, c->getPosition().getEnd().inSeconds());
            fitPitch();
        }

        /** One change of the notes, one step of Undo. False when there is nothing to change. */
        bool apply (const juce::String& name, const std::function<void (std::vector<notes::Note>&)>& change)
        {
            auto* c = clip();
            if (c == nullptr || ! known (*c)) return false;
            auto now = list;
            change (now);
            auto& um = c->edit.getUndoManager();
            um.beginNewTransaction (name);
            notes::setNotes (*c, now, &um, &scale, layer);
            keepKind (*c, um);
            um.beginNewTransaction();
            refresh();
            return true;
        }

        bool splitAt (int id, double session)
        {
            const auto* a = analysis();
            auto* c = clip();
            if (a == nullptr || c == nullptr) return false;
            auto tried = list;
            const int i = indexOf (tried, id);
            const double t = backToSung (i, mapOf (*c).toRecording (session));
            if (i < 0 || ! notes::splitNote (tried, *a, (size_t) i, t)) return false;
            return apply ("Split Note", [&] (auto& n) { notes::splitNote (n, *a, (size_t) i, t); });
        }

        bool mergeChosen()
        {
            const auto* a = analysis();
            if (a == nullptr || selection.empty()) return false;
            const int first = *std::min_element (selection.begin(), selection.end(), [this] (int x, int y) { return indexOf (list, x) < indexOf (list, y); });
            // with several chosen, all of them that follow each other; with one, the next
            const auto join = [&] (std::vector<notes::Note>& n)
            {
                int done = 0;
                for (int i = indexOf (n, first); i >= 0 && i + 1 < (int) n.size() && (done == 0 || selection.count (n[(size_t) i + 1].id)); ++done) if (! notes::mergeWithNext (n, *a, (size_t) i)) break;
                return done > 0;
            };
            auto tried = list;
            return join (tried) && apply ("Merge Notes", [&] (auto& n) { join (n); });
        }

        //==============================================================================
        // commands on what is chosen
        void change (const juce::String& name, const std::function<void (notes::Note&)>& how)
        {
            apply (name, [&] (auto& v) { for (int i : chosenOrAll (v)) how (v[(size_t) i]); });
        }

        void muteChosen()
        {
            if (selection.empty()) return;
            const bool all = std::all_of (list.begin(), list.end(), [this] (const notes::Note& n) { return ! selection.count (n.id) || n.mute; });
            change (all ? "Unmute Notes" : "Mute Notes", [all] (auto& n) { n.mute = ! all; });
        }

        /** Out, or back as it was sung. */
        void toggleVibrato() { const bool out = std::any_of (list.begin(), list.end(), [this] (auto& n) { return (selection.empty() || selection.count (n.id)) && n.modulationAmount != 0; }); change ("Note Vibrato", [out] (auto& n) { n.modulationAmount = out ? 0 : 1; }); }
        void toggleDrift()   { const bool out = std::any_of (list.begin(), list.end(), [this] (auto& n) { return (selection.empty() || selection.count (n.id)) && n.driftAmount != 0; }); change ("Note Drift", [out] (auto& n) { n.driftAmount = out ? 0 : 1; }); }

        /** By a time of the session, or to the next line of the grid that way. */
        void nudge (double seconds, int lines)
        {
            auto* c = clip();
            if (c == nullptr || selection.empty()) return;
            const auto m = mapOf (*c);
            if (lines != 0)
            {
                double first = 1.0e12;
                for (size_t i = 0; i < list.size(); ++i) if (selection.count (list[i].id)) first = juce::jmin (first, juce::jmin (m.toSession (at[i].first), m.toSession (at[i].second)));
                seconds = lineFrom (first, lines) - first;
            }
            apply ("Move Notes", [&] (auto& v)
            {
                for (size_t i = 0; i < v.size(); ++i)
                    if (selection.count (v[i].id))
                    {
                        const double s = i < at.size() ? at[i].first : v[i].editedStart(), e = i < at.size() ? at[i].second : v[i].editedEnd(), by = m.toRecording (m.toSession (s) + seconds) - s;
                        v[i].newStart = juce::jmax (0.0, s + by); v[i].newEnd = v[i].newStart + e - s;
                    }
            });
        }

        void bringLevelsNearer (double amount) { if (const auto* a = analysis()) apply ("Note Levels", [&] (auto& v) { notes::levelNotes (v, *a, amount, chosenOrAll (v)); }); }

        /** What was heard an octave off: the picture is put right, the sound is not changed by it. */
        void sungAt (double semitones) { change ("Correct What Was Heard", [semitones] (auto& n) { n.seat += semitones; n.centre += semitones; }); }
        void notNotes() { if (! selection.empty()) apply ("Not Notes", [&] (auto& v) { v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& n) { return selection.count (n.id) > 0; }), v.end()); }); }

        void copyChosen()
        {
            auto* c = clip();
            if (c == nullptr || selection.empty()) return;
            auto& b = board();
            b.notes.clear(); b.file = file;
            double first = 1.0e12;
            for (size_t i = 0; i < list.size(); ++i)
                if (selection.count (list[i].id))
                {
                    auto n = list[i];
                    n.copy = true; n.apart = false; n.glide = -1; n.newStart = at[i].first; n.newEnd = at[i].second;
                    first = juce::jmin (first, n.newStart);
                    b.notes.push_back (n);
                }
            for (auto& n : b.notes) { n.newStart -= first; n.newEnd -= first; }
            if (hooks.say) hooks.say (juce::String ((int) b.notes.size()) + (b.notes.size() == 1 ? " note copied" : " notes copied"));
        }

        /** What was copied, from a moment of the session on. */
        bool pasteAt (double session, const juce::String& name = "Paste Notes")
        {
            auto* c = clip();
            const auto& b = board();
            if (c == nullptr || b.notes.empty()) return false;
            if (b.file != file) { if (hooks.say) hooks.say ("Those notes are of another recording: they can be pasted where that one plays"); return false; }
            const double from = juce::jmax (0.0, mapOf (*c).toRecording (session)), total = analysis() != nullptr ? (double) analysis()->numSamples / analysis()->sampleRate : 1.0e12;
            if (from >= total) { if (hooks.say) hooks.say ("The recording ends before that"); return false; }
            std::set<int> were;
            for (auto& n : list) were.insert (n.id);
            if (! apply (name, [&] (auto& v) { for (auto n : b.notes) { n.id = 0; n.newStart += from; n.newEnd += from; v.push_back (n); } })) return false;
            selection.clear();
            for (auto& n : list) if (! were.count (n.id)) selection.insert (n.id);
            ++version_;
            repaint();
            return true;
        }

        void duplicateChosen()
        {
            auto* c = clip();
            if (c == nullptr || selection.empty()) return;
            const auto keep = board();
            copyChosen();
            double end = 0;
            for (size_t i = 0; i < list.size(); ++i) if (selection.count (list[i].id)) end = juce::jmax (end, at[i].second);
            const auto m = mapOf (*c);
            pasteAt (m.toSession (end), "Duplicate Notes");
            board() = keep;
        }

        /** Resets what is chosen; a copy goes. */
        void deleteChosen()
        {
            apply ("Reset Notes", [&] (auto& v)
            {
                v.erase (std::remove_if (v.begin(), v.end(), [&] (auto& n) { return n.copy && selection.count (n.id); }), v.end());
                for (auto& n : v) if (selection.count (n.id)) n.resetEdits();
            });
        }

        //==============================================================================
        // figures of what is chosen, for the Inspector
        int figuresCount() const override { return (int) selection.size(); }
        juce::uint32 figuresVersion() const override { return version_; }
        juce::String figure (Figure f) const override
        {
            juce::String all;
            auto* c = clip();
            for (size_t i = 0; i < list.size() && i < at.size(); ++i)
            {
                if (! selection.count (list[i].id) || c == nullptr) continue;
                const auto& n = list[i];
                const auto m = mapOf (*c);
                const auto percent = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + " %"; };
                const auto ms = [] (double v) { return juce::String (juce::roundToInt (v * 1000.0)) + " ms"; };
                const juce::String s = f == Figure::pitch ? notes::noteName (std::round (n.editedCentre())) + centsOf (n.editedCentre()) : f == Figure::vibrato ? percent (n.modulationAmount) : f == Figure::drift ? percent (n.driftAmount)
                    : f == Figure::formant ? juce::String (n.formantShift, 1) : f == Figure::level ? (n.mute ? juce::String ("muted") : juce::String (n.gainDb, 1) + " dB") : f == Figure::hiss ? juce::String (n.hissDb, 1) + " dB"
                    : f == Figure::start ? (hooks.timeText ? hooks.timeText (m.toSession (at[i].first)) : juce::String (m.toSession (at[i].first), 3)) : f == Figure::length ? ms (std::abs (m.toSession (at[i].second) - m.toSession (at[i].first)))
                    : f == Figure::fadeIn ? ms (n.fadeIn) : f == Figure::fadeOut ? ms (n.fadeOut) : n.glide < 0 ? juce::String ("as sung") : ms (n.glide);
                if (all.isEmpty()) all = s; else if (all != s) return "-";
            }
            return all;
        }
        bool setFigure (Figure f, const juce::String& text) override
        {
            const auto t_ = text.trim();
            const bool number = t_.isNotEmpty() && t_.containsAnyOf ("0123456789");
            const double v = t_.getDoubleValue();
            if (selection.empty() || (! number && f != Figure::level && f != Figure::slide)) return false;
            switch (f)
            {
                case Figure::pitch:
                {
                    // "A3", "A3 +12", or a number (60 is C4)
                    const int k = notes::parseNoteName (t_.upToFirstOccurrenceOf (" ", false, false));
                    const auto rest = t_.fromFirstOccurrenceOf (" ", false, false).retainCharacters ("+-0123456789.");
                    const double to = k >= 0 ? k + 0.01 * rest.getDoubleValue() : v;
                    if (k < 0 && (to < 12 || to > 120)) return false;
                    change ("Note Pitch", [to] (auto& n) { n.pitchOffset = to - n.centre; }); return true;
                }
                case Figure::vibrato:  change ("Note Vibrato", [v] (auto& n) { n.modulationAmount = juce::jlimit (-1.0, 2.0, v * 0.01); }); return true;
                case Figure::drift:    change ("Note Drift", [v] (auto& n) { n.driftAmount = juce::jlimit (-1.0, 2.0, v * 0.01); }); return true;
                case Figure::formant:  change ("Note Formant", [v] (auto& n) { n.formantShift = juce::jlimit (-12.0, 12.0, v); }); return true;
                case Figure::level:    if (! number && ! t_.startsWithIgnoreCase ("m")) return false;
                                       change ("Note Level", [v, number] (auto& n) { n.mute = ! number; if (number) n.gainDb = juce::jlimit (-60.0, 24.0, v); }); return true;
                case Figure::hiss:     change ("Note S", [v] (auto& n) { n.hissDb = juce::jlimit (-60.0, 24.0, v); }); return true;
                case Figure::fadeIn:   change ("Note Fade", [v] (auto& n) { n.fadeIn = juce::jlimit (0.0, n.end - n.start, v * 0.001); }); return true;
                case Figure::fadeOut:  change ("Note Fade", [v] (auto& n) { n.fadeOut = juce::jlimit (0.0, n.end - n.start, v * 0.001); }); return true;
                case Figure::slide:    change ("Note Slide", [v, number] (auto& n) { n.glide = number ? juce::jlimit (0.0, 0.5, v * 0.001) : -1.0; }); return true;
                case Figure::length:   if (v <= 0) return false;
                                       change ("Note Length", [v] (auto& n) { const double s = n.editedStart(); n.newStart = s; n.newEnd = s + juce::jmax (0.02, v * 0.001); }); return true;
                case Figure::start:    return false;
            }
            return false;
        }

        void transpose (double by, bool bySteps)
        {
            if (selection.empty()) return;
            apply ("Transpose Notes", [&] (auto& v)
            {
                for (auto& n : v)
                    if (selection.count (n.id))
                    {
                        if (! bySteps) { n.pitchOffset += by; continue; }
                        // to the next pitch of the scale that way
                        const double from = n.editedCentre();
                        double to = scale.snap (from + (by > 0 ? 0.51 : -0.51));
                        for (double more = 1.0; (to - from) * by <= 0.02 && more < 12.0; more += 0.5) to = scale.snap (from + (by > 0 ? more : -more));
                        n.pitchOffset += to - from;
                    }
            });
        }

        /** `keepDrift`: only their pitch, each keeps its drift as it is set. */
        void correctPitch (double centre, double straighten, bool keepDrift = false)
        {
            const auto* a = analysis();
            if (a == nullptr) return;
            apply ("Correct Pitch", [&] (auto& v)
            {
                std::vector<double> drifts;
                for (auto& n : v) drifts.push_back (n.driftAmount);
                notes::correctPitch (v, scale, centre, straighten, chosenOrAll (v), a);
                if (keepDrift) for (size_t i = 0; i < v.size(); ++i) v[i].driftAmount = drifts[i];
            });
            if (hooks.say) hooks.say ("Correct Pitch: " + juce::String (selection.empty() ? "every note" : selection.size() == 1 ? "one note" : juce::String ((int) selection.size()) + " notes") + " to " + root.getText() + " " + type.getText().toLowerCase());
        }

        void quantiseTime (double amount = 1.0)
        {
            auto* c = clip();
            if (c == nullptr || ! hooks.snap) return;
            const auto map = mapOf (*c);
            apply ("Quantise Notes", [&] (auto& v)
            {
                for (int i : chosenOrAll (v))
                {
                    auto& n = v[(size_t) i];
                    const double at = map.toSession (n.editedStart()), to = map.toRecording (at + amount * (hooks.snap (at, true) - at)), by = to - n.editedStart();
                    const double end = n.editedEnd() + by;
                    n.newStart = juce::jmax (0.0, to); n.newEnd = end;
                }
            });
        }

        void resetChosen() { apply ("Reset Notes", [&] (auto& v) { for (int i : chosenOrAll (v)) v[(size_t) i].resetEdits(); }); }

        /** The clip's list goes: it plays its recording, or its regions, again. */
        void listenAgain()
        {
            auto* c = clip();
            if (c == nullptr) return;
            if (auto l = notes::listOf (*c, layer); l.isValid())
            {
                auto& um = c->edit.getUndoManager();
                um.beginNewTransaction ("Remove Note Edits");
                l.getParent().removeChild (l, &um);
                um.beginNewTransaction();
            }
            selection.clear();
            refresh();
        }

        //==============================================================================
        void resized() override
        {
            auto r = getLocalBounds().removeFromTop (barHeight()).reduced (8, 5);
            close.setBounds (r.removeFromRight (56)); r.removeFromRight (4);
            large.setBounds (r.removeFromRight (56)); r.removeFromRight (4);
            follow.setBounds (r.removeFromRight (62)); r.removeFromRight (10);
            const float narrow = juce::jlimit (0.6f, 1.0f, (float) (r.getWidth() - 530) / 540.0f);
            for (auto [b, w] : { std::pair<juce::TextButton*, int> { &pitch, 92 }, { &draw, 48 }, { &inside, 62 }, { &level, 50 }, { &cutter, 42 }, { &hear, 46 }, { &formant, 66 }, { &vibrato, 60 }, { &drift, 46 } }) { b->setBounds (r.removeFromLeft (juce::roundToInt (narrow * (float) w))); r.removeFromLeft (2); }
            r.removeFromLeft (10);
            root.setBounds (r.removeFromLeft (58)); r.removeFromLeft (4);
            type.setBounds (r.removeFromLeft (juce::jmin (134, juce::jmax (80, r.getWidth() - 220)))); r.removeFromLeft (10);
            correct.setBounds (r.removeFromLeft (108)); r.removeFromLeft (4);
            quantise.setBounds (r.removeFromLeft (84)); r.removeFromLeft (10);
            kind.setBounds (r.getWidth() > 90 ? r.removeFromLeft (juce::jmin (106, r.getWidth())) : juce::Rectangle<int>()); r.removeFromLeft (4);
            engine.setBounds (r.getWidth() > 90 ? r.removeFromLeft (juce::jmin (104, r.getWidth())) : juce::Rectangle<int>());
            auto row = getLocalBounds().withTrimmedTop (barHeight()).withHeight (chipsHeight()).withTrimmedLeft (keysWidth).reduced (0, 2);
            const int each = chips.isEmpty() ? 0 : juce::jlimit (44, 96, (row.getWidth() - 8) / chips.size() - 3);
            for (auto* b : chips) { b->setBounds (row.removeFromLeft (each)); row.removeFromLeft (3); }
            sound_.setBounds (juce::Rectangle<int> (0, barHeight() + chipsHeight(), keysWidth, rulerHeight).reduced (2, 1));
            if (! fitted && list.size() > 0) fitPitch();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            const auto c = canvas();
            auto* cl = clip();
            paintRows (g, c);
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (c);
                if (cl != nullptr)
                {
                    const auto p = cl->getPosition();
                    g.setColour (colours::bg.withAlpha (0.45f));                                  // outside of the clip
                    const float a = xOf (p.getStart().inSeconds()), b = xOf (p.getEnd().inSeconds());
                    if (a > (float) c.getX()) g.fillRect (juce::Rectangle<float> ((float) c.getX(), (float) c.getY(), a - (float) c.getX(), (float) c.getHeight()));
                    if (b < (float) c.getRight()) g.fillRect (juce::Rectangle<float> (b, (float) c.getY(), (float) c.getRight() - b, (float) c.getHeight()));
                    paintSound (g, *cl);
                    paintNotes (g, *cl);
                }
                if (! marquee.isEmpty()) { g.setColour (colours::text.withAlpha (0.08f)); g.fillRect (marquee); g.setColour (colours::textDim); g.drawRect (marquee, 1.0f); }
                if (hooks.playhead)
                    if (const float x = xOf (hooks.playhead()); x >= (float) c.getX() && x <= (float) c.getRight()) { g.setColour (colours::playhead); g.fillRect (x - 0.5f, (float) c.getY(), 1.0f, (float) c.getHeight()); }
            }
            paintRuler (g);
            paintKeys (g);
            const auto say = cl == nullptr ? juce::String ("Select an audio clip in the arrangement") : looking ? "Listening for the notes... " + juce::String (juce::roundToInt (100.0 * heard.load())) + " %"
                           : trouble.isNotEmpty() ? trouble : list.empty() ? juce::String ("There are no notes in it") : juce::String();
            if (say.isNotEmpty())
            {
                g.setColour (trouble.isNotEmpty() && cl != nullptr ? colours::warn : colours::textFaint);
                g.setFont (font (14.0f));
                g.drawText (say, c, juce::Justification::centred);
            }
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto h = hit (e.position);
            using C = juce::MouseCursor;
            const auto t = tool();
            setMouseCursor (h.index < 0 ? (t == Tool::draw && canvas().contains (e.getPosition()) ? C::CrosshairCursor : C::NormalCursor)
                            : t == Tool::draw ? C::CrosshairCursor : t == Tool::cut ? C::IBeamCursor : t == Tool::hear ? C::PointingHandCursor : t == Tool::inside ? C::LeftRightResizeCursor
                            : t != Tool::pitchTime ? C::UpDownResizeCursor
                            : h.zone == Zone::start || h.zone == Zone::end || h.zone == Zone::slide || h.zone == Zone::pin || h.zone == Zone::fadeIn || h.zone == Zone::fadeOut ? C::LeftRightResizeCursor : C::DraggingHandCursor);
            if (h.index != over || h.zone != overZone) { over = h.index; overZone = h.zone; repaint (canvas()); tell(); }
        }
        void mouseExit (const juce::MouseEvent&) override { if (over >= 0) { over = -1; overZone = Zone::none; repaint (canvas()); } }

        void mouseDown (const juce::MouseEvent& e) override
        {
            grabKeyboardFocus();
            settled();
            auto* c = clip();
            if (c == nullptr) return;
            if (rulerArea().contains (e.getPosition())) { if (hooks.locate) hooks.locate (timeOf (e.position.x)); return; }
            if (! canvas().contains (e.getPosition())) return;
            auto h = hit (e.position);
            auto t = tool();
           #if JUCE_MAC
            const bool ctrl = e.mods.isCtrlDown() && ! e.mods.isRightButtonDown();               // a click with it is the menu, a drag is the vibrato, or with Option the drift
           #else
            const bool ctrl = false;
           #endif
            if (t == Tool::draw && ! e.mods.isPopupMenu()) { beginDrawing (e); return; }
            if (h.index >= 0)
            {
                const int id = list[(size_t) h.index].id;
                if (e.mods.isPopupMenu() && ! ctrl) { if (! selection.count (id)) select ({ id }); showMenu (timeOf (e.position.x)); return; }
                if (t == Tool::cut) { if (! splitAt (id, timeOf (e.position.x)) && hooks.say) hooks.say ("Too near an end to cut the note there"); return; }
                if (e.mods.isShiftDown()) { if (! selection.erase (id)) selection.insert (id); }
                else if (! selection.count (id)) selection = { id };
                ++version_;
                if (! selection.count (id)) { repaint(); return; }
                if (ctrl) { t = e.mods.isAltDown() ? Tool::drift : Tool::vibrato; h.zone = Zone::body; h.edge = 0; }
                drag = Drag { id, h.edge, t, list, 0 };
                drag->zone = h.zone; drag->pin = h.pin; drag->menu = ctrl; drag->since = juce::Time::getMillisecondCounter(); drag->x = e.position.x;
                drag->copying = t == Tool::pitchTime && e.mods.isAltDown() && (h.zone == Zone::body || h.zone == Zone::upper);
                drag->hiss = t == Tool::level && inHiss (h.index, e.position.x);
                if (t == Tool::inside) pinHere (h, e);
                if (t == Tool::hear) { drag->holding = true; sound (h.index, e.position.x); }
                tell();
            }
            else
            {
                if (e.mods.isPopupMenu()) { showMenu (timeOf (e.position.x)); return; }
                if (! e.mods.isShiftDown()) selection.clear();
                ++version_;
                kept = selection;
                marquee = { e.position.x, e.position.y, 0, 0 };
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag) { dragTo (e); return; }
            if (! canvas().contains (e.getMouseDownPosition()) || e.mods.isPopupMenu()) return;
            marquee = juce::Rectangle<float> (e.mouseDownPosition, e.position);
            selection = kept;
            for (size_t i = 0; i < list.size(); ++i) if (marquee.intersects (boundsOf (list[i].id))) selection.insert (list[i].id);
            ++version_;
            repaint();
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            marquee = {};
            quiet();
            if (auto d = std::exchange (drag, std::nullopt); d && d->axis != 0)
            {
                const auto shown_ = list;
                const auto now = d->lands.empty() ? list : d->lands;
                list = d->before;
                place();
                const char* names[] { "Move Notes", "Note Drift", "Note Vibrato", "Note Formant", "Note Level", "Draw Pitch", "Move Inside a Note", "", "" };
                const auto name = d->copying ? juce::String ("Copy Notes") : d->zone == Zone::slide ? juce::String ("Note Slide") : d->zone == Zone::fadeIn || d->zone == Zone::fadeOut ? juce::String ("Note Fade")
                                : d->zone == Zone::pin ? juce::String (names[(int) Tool::inside]) : d->hiss ? juce::String ("Note S") : d->axis == 1 && d->tool == Tool::pitchTime ? juce::String ("Note Pitch")
                                : d->edge != 0 ? juce::String ("Note Length") : juce::String (names[(int) d->tool]);
                apply (name, [&] (auto& v) { v = now; });
                // from where the hand left it to where it lies
                easing.clear();
                for (auto& n : shown_) if (const int i = indexOf (list, n.id); i >= 0 && std::abs (n.editedCentre() - list[(size_t) i].editedCentre()) > 1.0e-4) easing[n.id] = n.editedCentre() - list[(size_t) i].editedCentre();
                if (! easing.empty() && ! motion::reduced() && isShowing()) { eased = 0; lastFrame = juce::Time::getMillisecondCounterHiRes(); frames = std::make_unique<juce::VBlankAttachment> (this, [this] { ease(); }); }
                else easing.clear();
            }
            else if (d && d->menu) showMenu (timeOf (e.position.x));
            else if (d && ! d->holding && ! e.mods.isShiftDown() && e.getNumberOfClicks() == 1) { select ({ d->id }); tell(); }
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto h = hit (e.position);
            if (h.index < 0 || e.mods.isPopupMenu() || tool() == Tool::cut || tool() == Tool::hear) return;
            drag.reset(); quiet();
            const int id = list[(size_t) h.index].id;
            const auto one = [&] (const juce::String& name, const std::function<void (notes::Note&)>& how) { apply (name, [&] (auto& v) { if (const int i = indexOf (v, id); i >= 0) how (v[(size_t) i]); }); };
            switch (tool())
            {
                case Tool::draw:    one ("Note Pitch as Sung", [] (auto& n) { n.drawn.clear(); }); return;
                case Tool::drift:   one ("Note Drift", [] (auto& n) { n.driftAmount = 1; }); return;
                case Tool::vibrato: one ("Note Vibrato", [] (auto& n) { n.modulationAmount = 1; }); return;
                case Tool::formant: one ("Note Formant", [] (auto& n) { n.formantShift = 0; }); return;
                case Tool::level:   if (inHiss (h.index, e.position.x)) one ("Note S", [] (auto& n) { n.hissDb = 0; }); else one ("Note Level", [] (auto& n) { n.gainDb = 0; n.mute = false; }); return;
                case Tool::inside:  if (h.pin >= 0) one ("Move Inside a Note", [&] (auto& n) { if (h.pin < (int) n.inside.size()) n.inside.erase (n.inside.begin() + h.pin); }); return;
                default: break;
            }
            switch (h.zone)
            {
                case Zone::slide:   one ("Note Slide as Sung", [] (auto& n) { n.glide = -1; }); return;
                case Zone::fadeIn:  one ("Note Fade", [] (auto& n) { n.fadeIn = 0; }); return;
                case Zone::fadeOut: one ("Note Fade", [] (auto& n) { n.fadeOut = 0; }); return;
                case Zone::pin:     one ("Move Inside a Note", [&] (auto& n) { if (h.pin < (int) n.inside.size()) n.inside.erase (n.inside.begin() + h.pin); }); return;
                case Zone::start:
                case Zone::end:
                    // that end to the grid
                    if (auto* c = clip(); c != nullptr && hooks.snap)
                    {
                        const auto m = mapOf (*c);
                        const auto [s, en] = at[(size_t) h.index];
                        one ("Note Length", [&] (auto& n) { n.newStart = h.edge < 0 ? juce::jmax (0.0, m.toRecording (hooks.snap (m.toSession (s), true))) : s; n.newEnd = h.edge > 0 ? m.toRecording (hooks.snap (m.toSession (en), true)) : en; if (n.newEnd < n.newStart + 0.02) n.newEnd = n.newStart + 0.02; });
                    }
                    return;
                case Zone::upper:
                    if (! splitAt (id, timeOf (e.position.x)) && hooks.say) hooks.say ("Too near an end to split the note there");
                    return;
                default:
                {
                    const double to = scale.snap (list[(size_t) h.index].editedCentre());
                    one ("Note to the Scale", [to] (auto& n) { n.pitchOffset = to - n.centre; });
                    haptics::tick();
                    if (hooks.say) hooks.say (notes::noteName (std::round (to)) + ", in " + root.getText() + " " + type.getText().toLowerCase());
                }
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const auto c = canvas();
            if (e.mods.isCommandDown() || e.mods.isCtrlDown())
            {
                const double k = std::exp (-w.deltaY * 1.2);
                if (e.position.x < (float) c.getX() || e.mods.isAltDown())
                {
                    const double at = pitchOf (e.position.y), span = juce::jlimit (6.0, 90.0, (high - low) * k), part = (at - low) / (high - low);
                    low = at - part * span; high = low + span; keepPitch();
                }
                else
                {
                    letGo();
                    const double at = timeOf (e.position.x), span = juce::jlimit (0.05, 3600.0 * 12, (v1 - v0) * k), part = (at - v0) / juce::jmax (1.0e-9, v1 - v0);
                    v0 = juce::jmax (0.0, at - part * span); v1 = v0 + span;
                }
            }
            else
            {
                const bool sideways = std::abs (w.deltaX) > std::abs (w.deltaY) || e.mods.isShiftDown();
                const double px = wheelPixels (sideways && std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY, w, 120.0);
                if (sideways) { letGo(); const double by = -px / juce::jmax (1, c.getWidth()) * (v1 - v0), span = v1 - v0; v0 = juce::jmax (0.0, v0 + by); v1 = v0 + span; }
                else { const double by = px / juce::jmax (1, c.getHeight()) * (high - low); low += by; high += by; keepPitch(); }
            }
            repaint();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            const auto m = k.getModifiers();
            const int code = k.getKeyCode();
            if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
            {
                if (selection.empty()) return false;
                const double way = code == juce::KeyPress::upKey ? 1.0 : -1.0;
                if (m.isCommandDown()) transpose (0.01 * way, false); else if (m.isShiftDown()) transpose (12.0 * way, false); else transpose (way, true);
                return true;
            }
            if (code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey)
            {
                const int way = code == juce::KeyPress::rightKey ? 1 : -1;
                if (m.isAltDown()) { chooseNext (way, m.isShiftDown()); return true; }
                if (selection.empty()) return false;
                if (m.isCommandDown()) nudge (0.001 * way, 0); else nudge (0, way);
                return true;
            }
            if (code == juce::KeyPress::escapeKey) { if (selection.empty()) return false; select ({}); return true; }
            if ((code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey) && ! selection.empty()) { deleteChosen(); return true; }
            if (code == juce::KeyPress::returnKey && ! m.isAnyModifierKeyDown() && ! list.empty()) { correctPitch (1.0, 0.0, true); return true; }
            const auto cmd = [&] (juce::juce_wchar key, int more = 0) { return k == juce::KeyPress (key, juce::ModifierKeys::commandModifier | more, 0); };
            if (cmd ('c') && ! selection.empty()) { copyChosen(); return true; }
            if (cmd ('v') && ! board().notes.empty()) { pasteAt (hooks.playhead ? hooks.playhead() : 0.0); return true; }
            if (cmd ('d') && ! selection.empty()) { duplicateChosen(); return true; }
            if (cmd ('u') && ! list.empty()) { quantiseTime(); return true; }
            if (cmd ('u', juce::ModifierKeys::shiftModifier) && ! list.empty()) { showQuantise(); return true; }
            if (cmd ('e') && ! list.empty()) { splitAtCursor(); return true; }
            if (! m.isAnyModifierKeyDown() || m.getRawFlags() == juce::ModifierKeys::shiftModifier)
            {
                const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter() != 0 ? k.getTextCharacter() : (juce::juce_wchar) code);
                const std::pair<const char*, Tool> keys[] { { "1s", Tool::pitchTime }, { "3", Tool::draw }, { "4", Tool::inside }, { "5f", Tool::level }, { "6c", Tool::cut }, { "7a", Tool::hear }, { "8", Tool::formant } };
                for (auto& [chars, to] : keys) if (ch != 0 && juce::String (chars).containsChar (ch)) { setTool (to); return true; }
                if (ch == '0' && ! selection.empty()) { muteChosen(); return true; }
                if (ch == 'v' && ! list.empty()) { toggleVibrato(); return true; }
                if (ch == 'b') { showSound (picture == nullptr); return true; }
                if (ch == 'd' && ! list.empty()) { toggleDrift(); return true; }
            }
            if (k == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)) { std::set<int> all_; for (auto& n : list) all_.insert (n.id); select (all_); return true; }
            if ((k == juce::KeyPress ('m') || k == juce::KeyPress ('j', juce::ModifierKeys::commandModifier, 0)) && ! selection.empty()) { if (! mergeChosen() && hooks.say) hooks.say ("The next note does not touch it"); return true; }
            return false;
        }

        std::function<juce::String()> nothing;

    private:
        Hooks hooks;
        juce::TextButton pitch { "Pitch & Time" }, drift { "Drift" }, vibrato { "Vibrato" }, formant { "Formant" }, level { "Level" }, draw { "Draw" }, inside { "Handles" }, cutter { "Cut" }, hear { "Hear" }, correct { "Correct Pitch..." }, quantise { "Quantise" }, follow { "Follow" }, large { "Larger" }, close { "Close" }, sound_ { "Sound" };
        std::unique_ptr<SpectralPicture> picture;                                                // the sound behind the notes, when it is shown
        juce::ComboBox root, type, engine, kind;
        static constexpr int keysWidth = 54, rulerHeight = 20;
        static int barHeight() { return 36; }
        static constexpr int toolCount = 9;
        juce::TextButton* button (Tool t) { juce::TextButton* all_[] { &pitch, &drift, &vibrato, &formant, &level, &draw, &inside, &cutter, &hear }; return all_[(int) t]; }

        te::EditItemID shown;
        notes::Kind ofKind = notes::Kind::one;                                                   // one voice, or every voice
        int layer = -1;                                                                          // whose notes: the clip's, or one of its layers'
        juce::OwnedArray<juce::TextButton> chips;                                                // the clip and its layers, when it has any
        struct Behind { double from, to, pitch; };
        std::vector<Behind> behind;                                                              // the notes of the other layers, in the recording's time
        juce::ValueTree watched;
        juce::File file;                                                                         // whose notes these are
        std::shared_ptr<const notes::Found> found;
        std::vector<notes::Note> list;                                                           // as they are, in order
        std::vector<std::pair<double, double>> at;                                               // where each sounds, in the recording's time
        std::vector<std::vector<int>> whose;                                                     // each one's s, sh and f (Analysis::hisses)
        std::vector<std::pair<std::vector<float>, std::vector<float>>> lines;                    // each one's slow line and what moves about it, made when it is drawn
        notes::Scale scale;
        std::set<int> selection, kept;
        int over = -1;
        juce::Rectangle<float> marquee;
        struct Drag
        {
            int id; int edge; Tool tool; std::vector<notes::Note> before; int axis;                          // axis: 0 not yet, 1 up and down, 2 sideways, 3 both
            Zone zone = Zone::body; int pin = -1;
            bool copying = false, menu = false, hiss = false, holding = false;                               // holding: it is listened to, not moved
            juce::uint32 since = 0;
            float x = 0;                                                                                     // where the pointer is
            std::vector<notes::Note> lands;                                                                  // where it all comes to lie, when that is not where it is shown
            std::optional<double> line;                                                                      // of the scale or the grid, that it rests on
            std::map<int, double> stroke;                                                                    // drawn: by 5 ms of the sung note, semitones over its centre
            std::pair<int, double> last { 0, 0.0 }, from { 0, 0.0 };
        };
        std::optional<Drag> drag;
        Zone overZone = Zone::none;
        juce::uint32 version_ = 0;

        std::map<int, double> easing;                                                                        // on its way to where it lies: semitones off
        double eased = 0, lastFrame = 0;
        std::unique_ptr<juce::VBlankAttachment> frames;

        std::shared_ptr<tonkori::DiskAudio> audio;                                                             // of `file`, for what is heard while it is held
        std::shared_ptr<const notes::HeldNote::Sound> held;
        int heldId = 0;

        struct Board { std::vector<notes::Note> notes; juce::File file; };
        static Board& board() { static Board b; return b; }

        double v0 = 0, v1 = 10, low = 48, high = 72;                                             // in view: seconds of the session, and pitches
        bool fitted = false, moved = false, dirty = false;
        float lastHead = -1;
        juce::String trouble;
        juce::File saidLost;                                 // the recording whose lost edits were told

        std::thread looker;
        std::atomic<bool> stopIt { false };
        std::atomic<double> heard { 0.0 };
        bool looking = false;
        int asked = 0;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        //==============================================================================
        Tool tool() const { return pitch.getToggleState() ? Tool::pitchTime : drift.getToggleState() ? Tool::drift : vibrato.getToggleState() ? Tool::vibrato : formant.getToggleState() ? Tool::formant : draw.getToggleState() ? Tool::draw
                                   : inside.getToggleState() ? Tool::inside : cutter.getToggleState() ? Tool::cut : hear.getToggleState() ? Tool::hear : Tool::level; }
        static int indexOf (const std::vector<notes::Note>& v, int id) { for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) return (int) i; return -1; }
        const notes::Analysis* analysis() const { return found != nullptr ? &found->all.analysis : nullptr; }
        std::vector<int> chosenOrAll (const std::vector<notes::Note>& v) const { std::vector<int> r; for (size_t i = 0; i < v.size(); ++i) if (selection.empty() || selection.count (v[i].id)) r.push_back ((int) i); return r; }

        juce::Rectangle<int> rulerArea() const { return getLocalBounds().withTrimmedTop (barHeight() + chipsHeight()).withHeight (rulerHeight).withTrimmedLeft (keysWidth); }
        float xOf (double session) const { const auto c = canvas().toFloat(); return c.getX() + (float) ((session - v0) / juce::jmax (1.0e-9, v1 - v0)) * c.getWidth(); }
        double timeOf (float x) const    { const auto c = canvas().toFloat(); return v0 + (double) ((x - c.getX()) / juce::jmax (1.0f, c.getWidth())) * (v1 - v0); }
        float yOf (double midi) const    { const auto c = canvas().toFloat(); return c.getY() + (float) ((high - midi) / juce::jmax (1.0e-9, high - low)) * c.getHeight(); }
        double pitchOf (float y) const   { const auto c = canvas().toFloat(); return high - (double) ((y - c.getY()) / juce::jmax (1.0f, c.getHeight())) * (high - low); }
        float rowHeight() const          { return (float) canvas().getHeight() / (float) juce::jmax (1.0, high - low); }

        /** Where a note is across the picture. */
        std::pair<float, float> across (size_t i) const
        {
            auto* c = clip();
            if (c == nullptr || i >= at.size()) return { 0.0f, 0.0f };
            const auto m = mapOf (*c);
            const float a = xOf (m.toSession (at[i].first)), b = xOf (m.toSession (at[i].second));
            return { juce::jmin (a, b), juce::jmax (a, b) };
        }

        /** The moment of the recording a place in a note comes from, which may be somewhere else by now. */
        double backToSung (int i, double t) const
        {
            if (i < 0 || i >= (int) at.size()) return t;
            return notes::along (notes::pinsOf (list[(size_t) i], at[(size_t) i]), t, true);
        }

        struct Hit { int index = -1; int edge = 0; Zone zone = Zone::none; int pin = -1; };
        Hit hit (juce::Point<float> p) const
        {
            if (! canvas().toFloat().contains (p)) return {};
            Hit best; float nearest = 1.0e9f;
            const float h = juce::jmax (6.0f, rowHeight());
            if (tool() == Tool::pitchTime)
                for (size_t i = 0; i < list.size(); ++i)
                    if (const auto ring = ringAt (i); ring && ring->getDistanceFrom (p) < 7.0f) return { (int) i, 0, Zone::slide, -1 };
            for (size_t i = 0; i < list.size(); ++i)
            {
                const float y = std::abs (p.y - yOf (list[i].editedCentre()));
                if (y > 0.5f * h + 2.0f || y > nearest) continue;
                const auto [a, b] = across (i);
                if (p.x < a - 2.0f || p.x > b + 2.0f)
                {
                    // (its s may lie in front of it, or after it)
                    if (tool() == Tool::level && inHiss ((int) i, p.x)) { nearest = y; best = { (int) i, 0, Zone::body, -1 }; }
                    continue;
                }
                nearest = y;
                const float edge = juce::jmin (6.0f, 0.25f * (b - a)), corner = juce::jmin (11.0f, 0.25f * (b - a)), up = yOf (list[i].editedCentre()) - p.y;          // up: over its middle
                const bool backwards = clip() != nullptr && clip()->getIsReversed(), first = p.x < a + edge, last = p.x > b - edge;
                best = { (int) i, first ? (backwards ? 1 : -1) : last ? (backwards ? -1 : 1) : 0, first ? (backwards ? Zone::end : Zone::start) : last ? (backwards ? Zone::start : Zone::end) : Zone::body, -1 };
                if (h >= 14.0f && b - a >= 40.0f && up > 0.12f * h && (p.x < a + corner || p.x > b - corner)) { best.zone = (p.x < a + corner) != backwards ? Zone::fadeIn : Zone::fadeOut; best.edge = 0; }
                else if (best.zone == Zone::body)
                {
                    for (size_t k = 0; k < list[i].inside.size(); ++k) if (std::abs (p.x - pinX (i, k)) < 5.0f) { best.zone = Zone::pin; best.pin = (int) k; }
                    if (best.zone == Zone::body && h >= 12.0f && up > h / 6.0f) best.zone = Zone::upper;
                }
            }
            return best;
        }

        float pinX (size_t i, size_t k) const
        {
            auto* c = clip();
            return c == nullptr || i >= at.size() ? -1000.0f : xOf (mapOf (*c).toSession (at[i].first + list[i].inside[k].second * (at[i].second - at[i].first)));
        }

        std::optional<juce::Point<float>> ringAt (size_t i) const
        {
            auto* c = clip();
            if (c == nullptr || i + 1 >= list.size() || i + 1 >= at.size() || rowHeight() < 9.0f || ! notes::meets (list[i], list[i + 1])) return {};
            const auto [a, b] = across (i); const auto [a2, b2] = across (i + 1);
            const double up = std::abs (list[i].editedCentre() - list[i + 1].editedCentre());
            if (b - a < 18.0f || b2 - a2 < 18.0f || up < 0.8) return {};                                      // (two of the same pitch have no way between them)
            return juce::Point<float> { xOf (mapOf (*c).toSession (at[i].second)), 0.5f * (yOf (list[i].editedCentre()) + yOf (list[i + 1].editedCentre())) };
        }

        /** Its s, sh and f, as they lie across the picture. */
        std::vector<std::pair<float, float>> hissesAt (size_t i) const
        {
            std::vector<std::pair<float, float>> r;
            auto* c = clip();
            if (c == nullptr || i >= whose.size() || i >= at.size() || analysis() == nullptr) return r;
            const auto m = mapOf (*c);
            const auto pins = notes::pinsOf (list[i], at[i]);
            for (int k : whose[i])
            {
                const auto [h0, h1] = analysis()->hisses[(size_t) k];
                const float x0 = xOf (m.toSession (notes::along (pins, h0))), x1 = xOf (m.toSession (notes::along (pins, h1)));
                r.push_back ({ juce::jmin (x0, x1), juce::jmax (x0, x1) });
            }
            return r;
        }
        bool inHiss (int i, float x) const { for (auto& [a, b] : hissesAt ((size_t) i)) if (x >= a && x <= b) return true; return false; }

        //==============================================================================
        // what is heard while it is held
        double shiftAt (const notes::Note& n, double sung) const
        {
            const auto* a = analysis();
            if (a == nullptr) return n.pitchOffset;
            std::vector<float> slow, fast;
            notes::decompose (*a, n, slow, fast);
            const int k = notes::frameIn (*a, n, sung) - n.firstFrame;
            if (k < 0 || k >= (int) slow.size()) return n.pitchOffset;
            const double x = (sung - n.start) / juce::jmax (1.0e-6, n.end - n.start);
            if (! n.drawn.empty() && x >= n.drawn.front().first && x <= n.drawn.back().first)
                for (size_t i = 1; i < n.drawn.size(); ++i)
                    if (const auto [x1, y1] = n.drawn[i]; x <= x1) { const auto [x0, y0] = n.drawn[i - 1]; return n.pitchOffset + y0 + (x1 > x0 ? (y1 - y0) * (x - x0) / (x1 - x0) : 0.0) - slow[(size_t) k] - fast[(size_t) k]; }
            return n.pitchOffset + (n.driftAmount - 1.0) * slow[(size_t) k] + (n.modulationAmount - 1.0) * fast[(size_t) k];
        }

        /** Note `i` sounds as it is now, where the pointer is in it. */
        void sound (int i, float x)
        {
            auto* v = hooks.voice ? hooks.voice() : nullptr;
            auto* c = clip();
            const auto* a = analysis();
            if (v == nullptr || c == nullptr || a == nullptr || i < 0 || i >= (int) list.size() || (hooks.playing && hooks.playing())) return;
            const auto& n = list[(size_t) i];
            const double t = juce::jlimit (at[(size_t) i].first, at[(size_t) i].second, mapOf (*c).toRecording (timeOf (x))), sung = juce::jlimit (n.start, n.end, backToSung (i, t));
            const double db = (n.mute ? -100.0 : n.gainDb) + c->getGainDB();
            if (held == nullptr || heldId != n.id)
            {
                if (audio == nullptr) { juce::AudioFormatManager fm; fm.registerBasicFormats(); audio = notes::audioOf (file, fm); }
                if (audio == nullptr) return;
                if (found->chords != nullptr)
                {
                    // (that voice alone, not all that sounds with it)
                    notes::Stretch alone;
                    juce::String why;
                    const auto own = notes::aloneOf ([this] (juce::int64 s, int many, juce::AudioBuffer<float>& b) { return notes::readAround (*audio, s, many, b); }, audio->getNumChannels(), audio->getNumSamples(), *found->chords, n.voice - 1, alone)
                                         ? notes::onDisk (alone.audio, audio->getRate(), &why) : nullptr;
                    if (own != nullptr) held = notes::HeldNote::of (*own, *a, n, sung, (double) alone.at / audio->getRate());
                }
                else held = notes::HeldNote::of (*audio, *a, n, sung);
                heldId = n.id;
                if (held == nullptr) return;
                v->hold (held, sung, shiftAt (n, sung), n.formantShift, db);
            }
            else v->move (sung, shiftAt (n, sung), n.formantShift, db);
        }
        void quiet() { held = nullptr; heldId = 0; if (auto* v = hooks.voice ? hooks.voice() : nullptr) v->letGo(); }

        //==============================================================================
        // how a pitch feels: it rests on each line of the scale, and slides across from one to the next. {where it is shown, where it lands}
        std::pair<double, double> felt (double want)
        {
            auto& d = *drag;
            double line = scale.snap (want);
            if (d.line && std::abs (*d.line - line) > 1.0e-6)
            {
                const double gap = std::abs (line - *d.line);
                if (std::abs (want - *d.line) < 0.5 * gap + juce::jmin (0.12 * gap, 3.0 / juce::jmax (1.0f, rowHeight())) && gap < 4.0) line = *d.line;      // (kept a little past half way)
            }
            if (! d.line || std::abs (*d.line - line) > 1.0e-6) { if (d.line) haptics::tick(); d.line = line; }
            if (rowHeight() < 6.0f) return { line, line };
            double next = line;
            for (double more = 0.51; more < 12.0 && std::abs (next - line) < 1.0e-6; more += 0.5) next = scale.snap (line + (want > line ? more : -more));
            const double gap = next - line, away = std::abs (gap) > 1.0e-6 ? juce::jlimit (0.0, 0.5, (want - line) / gap) : 0.0, rest = 0.375;
            return { line + gap * juce::jlimit (0.0, 0.5, (away - rest) * 0.5 / (0.5 - rest)), line };
        }

        /** The next line of the grid from a moment of the session, that way. */
        double lineFrom (double t, int way) const
        {
            if (! hooks.snap) return t + 0.1 * way;
            for (int i = 1; i < 4000; ++i) if (const double l = hooks.snap (t + way * i * 0.005, true); (l - t) * way > 0.001) return l;
            return t;
        }

        void chooseNext (int way, bool adding)
        {
            if (list.empty()) return;
            std::vector<size_t> order (list.size());
            std::iota (order.begin(), order.end(), (size_t) 0);
            std::sort (order.begin(), order.end(), [this] (size_t x, size_t y) { return at[x].first < at[y].first; });
            int from = way > 0 ? -1 : (int) order.size();
            for (int i = 0; i < (int) order.size(); ++i) if (selection.count (list[order[(size_t) i]].id)) { from = i; if (way < 0) break; }
            const int to = juce::jlimit (0, (int) order.size() - 1, from + way), id = list[order[(size_t) to]].id;
            if (! adding) selection.clear();
            selection.insert (id);
            ++version_; over = (int) order[(size_t) to]; tell(); over = -1;
            repaint();
        }

        void splitAtCursor()
        {
            auto* c = clip();
            if (c == nullptr || ! hooks.playhead) return;
            const double t = mapOf (*c).toRecording (hooks.playhead());
            for (size_t i = 0; i < list.size() && i < at.size(); ++i)
                if ((selection.empty() || selection.count (list[i].id)) && t > at[i].first && t < at[i].second) { if (! splitAt (list[i].id, hooks.playhead()) && hooks.say) hooks.say ("Too near an end to split the note there"); return; }
            if (hooks.say) hooks.say ("No note at the cursor");
        }

        //==============================================================================
        // drawing
        void beginDrawing (const juce::MouseEvent& e)
        {
            auto* c = clip();
            if (c == nullptr || analysis() == nullptr) return;
            // the note that is over or under the pointer, the nearest one
            const double t = mapOf (*c).toRecording (timeOf (e.position.x));
            int best = -1; float nearest = 1.0e9f;
            for (size_t i = 0; i < list.size() && i < at.size(); ++i)
                if (t >= at[i].first && t <= at[i].second) if (const float y = std::abs (yOf (list[i].editedCentre()) - e.position.y); y < nearest) { nearest = y; best = (int) i; }
            if (best < 0) { if (hooks.say) hooks.say ("Draw over or under a note"); return; }
            select ({ list[(size_t) best].id });
            drag = Drag { list[(size_t) best].id, 0, Tool::draw, list, 0 };
            drag->from = drag->last = penAt (best, e.position);
            drag->x = e.position.x;
        }
        std::pair<int, double> penAt (int i, juce::Point<float> p) const
        {
            const auto& n = list[(size_t) i];
            const double t = mapOf (*clip()).toRecording (timeOf (p.x)), sung = juce::jlimit (n.start, n.end, backToSung (i, juce::jlimit (at[(size_t) i].first, at[(size_t) i].second, t)));
            return { juce::roundToInt ((sung - n.start) / 0.005), juce::jlimit (-36.0, 36.0, pitchOf (p.y) - n.editedCentre()) };
        }
        void drawTo (const juce::MouseEvent& e)
        {
            auto& d = *drag;
            const int i = indexOf (list, d.id);
            if (i < 0) return;
            const auto pen = penAt (i, e.position);
            const auto stroke = [&d] (std::pair<int, double> a, std::pair<int, double> b)
            {
                const int way = b.first >= a.first ? 1 : -1;
                for (int k = a.first;; k += way) { d.stroke[k] = b.first == a.first ? b.second : a.second + (b.second - a.second) * (k - a.first) / (double) (b.first - a.first); if (k == b.first) break; }
            };
            if (e.mods.isShiftDown()) { d.stroke.clear(); stroke (d.from, pen); } else stroke (d.last, pen);
            d.last = pen;
            d.axis = 1;
            const int k = indexOf (d.before, d.id);
            auto& n = list[(size_t) i];
            n = d.before[(size_t) k];
            notes::drawOver (n, d.stroke, 0.005, *analysis());
            place();
            sound (i, e.position.x);
            if (hooks.say) hooks.say ("Pitch drawn: " + notes::noteName (std::round (n.editedCentre() + pen.second)) + centsOf (n.editedCentre() + pen.second));
            repaint (canvas());
        }

        void pinHere (const Hit& h, const juce::MouseEvent& e)
        {
            auto& d = *drag;
            auto& n = list[(size_t) h.index];
            const double long_ = juce::jmax (1.0e-6, at[(size_t) h.index].second - at[(size_t) h.index].first), t = mapOf (*clip()).toRecording (timeOf (e.position.x)), w = (t - at[(size_t) h.index].first) / long_;
            d.zone = Zone::pin; d.edge = 0;
            if (h.pin >= 0) { d.pin = h.pin; return; }
            const double u = (backToSung (h.index, t) - n.start) / juce::jmax (1.0e-6, n.end - n.start);
            if (u < 0.02 || u > 0.98 || w < 0.02 || w > 0.98) { drag.reset(); return; }
            const auto it = std::lower_bound (n.inside.begin(), n.inside.end(), std::pair<double, double> { u, 0.0 });
            d.pin = (int) (it - n.inside.begin());
            n.inside.insert (it, { u, w });
            d.before = list;
            d.axis = 2;                                                                                       // (a click alone pins it where it is)
        }

        //==============================================================================
        void dragTo (const juce::MouseEvent& e)
        {
            auto& d = *drag;
            d.x = e.position.x;
            if (d.tool == Tool::draw) { drawTo (e); return; }
            const auto by = e.getOffsetFromDragStart().toFloat();
            if (d.holding)
            {
                // it is listened to: sideways goes through it, up and down takes hold of its pitch
                if (const int i = indexOf (list, d.id); i >= 0) sound (i, e.position.x);
                if (d.tool == Tool::hear || std::abs (by.y) < 6.0f || std::abs (by.y) < std::abs (by.x)) return;
                d.holding = false; d.axis = 1;
            }
            if (d.axis == 0)
            {
                if (std::abs (by.x) < 4.0f && std::abs (by.y) < 4.0f) return;
                const bool sideways = std::abs (by.x) > std::abs (by.y);
                d.axis = d.zone == Zone::slide || d.zone == Zone::pin || d.zone == Zone::fadeIn || d.zone == Zone::fadeOut ? 2 : d.tool != Tool::pitchTime ? 1 : d.edge != 0 ? 2 : sideways ? 2 : 1;
                d.menu = false;
                if (d.copying) leaveCopies();
            }
            auto* c = clip();
            const int k = indexOf (d.before, d.id);
            if (c == nullptr || k < 0) return;
            const bool freely = e.mods.isCommandDown();
            const auto& it = d.before[(size_t) k];
            const auto m = mapOf (*c);
            const double seconds = by.x / (double) juce::jmax (1, canvas().getWidth()) * (v1 - v0);
            const auto places = notes::placed (d.before, analysis() != nullptr ? (double) analysis()->numSamples / analysis()->sampleRate : 0.0);
            const auto [was0, was1] = places[(size_t) k];
            list = d.before;
            d.lands.clear();
            juce::String say;
            if (d.zone == Zone::slide)
            {
                // how long the way is: twice as far as the ring is pulled from where the notes meet
                const double now = it.glide >= 0 ? it.glide : 0.08, long_ = juce::jlimit (0.0, 0.5, now + 2.0 * seconds);
                for (auto& n : list) if (n.id == d.id) n.glide = long_ < 0.004 ? 0.0 : long_;
                say = "Slide to the next note: " + juce::String (juce::roundToInt (1000.0 * long_)) + " ms (double-click: as sung)";
            }
            else if (d.zone == Zone::fadeIn || d.zone == Zone::fadeOut)
            {
                const bool in = d.zone == Zone::fadeIn;
                const double back = (m.reversed ? -1.0 : 1.0) * seconds, long_ = was1 - was0;
                for (auto& n : list)
                    if (selection.count (n.id)) { auto& f = in ? n.fadeIn : n.fadeOut; f = juce::jlimit (0.0, long_, f + (in ? back : -back)); if (f < 0.003) f = 0; say = (in ? "Fade in " : "Fade out ") + juce::String (juce::roundToInt (1000.0 * f)) + " ms"; }
            }
            else if (d.zone == Zone::pin)
            {
                auto& n = list[(size_t) k];
                if (d.pin < 0 || d.pin >= (int) n.inside.size()) return;
                const double long_ = juce::jmax (1.0e-6, was1 - was0), least = (d.pin > 0 ? n.inside[(size_t) d.pin - 1].second : 0.0) + juce::jmin (0.1, 0.015 / long_), most = (d.pin + 1 < (int) n.inside.size() ? n.inside[(size_t) d.pin + 1].second : 1.0) - juce::jmin (0.1, 0.015 / long_);
                auto& w = n.inside[(size_t) d.pin].second;
                const double t = m.toSession (was0 + w * long_) + seconds, to = hooks.snap && ! freely ? hooks.snap (t, false) : t;
                w = juce::jlimit (juce::jmin (least, most), juce::jmax (least, most), (m.toRecording (to) - was0) / long_);
                if (! freely) onLine (to);
                say = "In the note: " + (hooks.timeText ? hooks.timeText (to) : juce::String (to, 3));
            }
            else if (d.tool == Tool::pitchTime)
            {
                if (d.axis == 1 || d.axis == 3)
                {
                    const double want = it.editedCentre() - by.y / rowHeight();
                    const auto [seen, lands] = freely ? std::pair<double, double> { want, want } : d.axis == 3 && std::abs (by.y) < 0.5f * rowHeight() ? std::pair<double, double> { it.editedCentre(), it.editedCentre() } : felt (want);
                    d.lands = list;
                    for (auto& n : list) if (selection.count (n.id)) n.pitchOffset += seen - it.editedCentre();
                    for (auto& n : d.lands) if (selection.count (n.id)) n.pitchOffset += lands - it.editedCentre();
                    say = notes::noteName (std::round (lands)) + centsOf (lands) + "   from " + notes::noteName (std::round (it.centre)) + centsOf (it.centre) + (freely ? "" : "   (Cmd: free)");
                }
                if (d.axis == 2 || d.axis == 3)
                {
                    const double was = m.toSession (d.edge > 0 ? was1 : was0), to = hooks.snap && ! freely ? hooks.snap (was + seconds, false) : was + seconds, shift = m.toRecording (to) - m.toRecording (was);
                    if (! freely) onLine (to);
                    const auto move = [&] (std::vector<notes::Note>& v)
                    {
                        for (auto& n : v)
                            if (selection.count (n.id))
                            {
                                if (d.edge <= 0) n.newStart = juce::jmax (0.0, n.editedStart() + shift);
                                if (d.edge >= 0) n.newEnd = juce::jmax (0.02, n.editedEnd() + shift);
                            }
                    };
                    move (list);
                    if (! d.lands.empty()) move (d.lands);
                    say = (hooks.timeText ? hooks.timeText (to) : juce::String (to, 3)) + "   " + (shift > 0 ? "+" : "") + juce::String (juce::roundToInt (shift * 1000.0)) + " ms" + (say.isNotEmpty() ? "   " + say : juce::String());
                }
            }
            else
            {
                const double up = -by.y;
                for (auto& n : list)
                {
                    if (! selection.count (n.id)) continue;
                    if (d.tool == Tool::drift) n.driftAmount = juce::jlimit (-1.0, 2.0, n.driftAmount + up * 0.006);
                    if (d.tool == Tool::vibrato) n.modulationAmount = juce::jlimit (-1.0, 2.0, n.modulationAmount + up * 0.006);
                    if (d.tool == Tool::formant) n.formantShift = juce::jlimit (-12.0, 12.0, freely ? n.formantShift + up * 0.02 : std::round ((n.formantShift + up * 0.05) * 2.0) / 2.0);
                    if (d.tool == Tool::level) { if (d.hiss) n.hissDb = juce::jlimit (-60.0, 24.0, n.hissDb + up * 0.1); else { n.gainDb = juce::jlimit (-60.0, 24.0, n.gainDb + up * 0.1); n.mute = false; } }
                }
                const auto& now = list[(size_t) k];
                say = d.tool == Tool::drift ? "Drift " + juce::String (juce::roundToInt (now.driftAmount * 100.0)) + " %" : d.tool == Tool::vibrato ? "Vibrato " + juce::String (juce::roundToInt (now.modulationAmount * 100.0)) + " %"
                    : d.tool == Tool::formant ? "Formant " + juce::String (now.formantShift, 1) + " semitones" : d.hiss ? "Its s " + juce::String (now.hissDb, 1) + " dB" : "Level " + juce::String (now.gainDb, 1) + " dB";
            }
            place();
            // it is heard as it changes: its pitch and its colour, not its place
            if (const int i = indexOf (list, d.id); i >= 0 && (d.axis == 1 || d.axis == 3) && ! d.hiss) sound (i, d.tool == Tool::pitchTime || d.tool == Tool::formant || d.tool == Tool::level ? e.mouseDownPosition.x + (d.axis == 3 ? by.x : 0.0f) : e.mouseDownPosition.x);
            if (hooks.say) hooks.say (say);
            repaint (canvas());
        }

        void onLine (double line) { auto& d = *drag; if (d.axis != 1 && (! d.line || std::abs (*d.line - line) > 1.0e-6)) { if (d.line && hooks.snap && std::abs (hooks.snap (line, true) - line) < 1.0e-6) haptics::tick(); d.line = line; } }

        /** The chosen notes stay, and copies of them are what is dragged. */
        void leaveCopies()
        {
            auto& d = *drag;
            std::vector<notes::Note> made;
            for (size_t i = 0; i < d.before.size() && i < at.size(); ++i)
                if (selection.count (d.before[i].id)) { auto n = d.before[i]; n.copy = true; n.apart = false; n.glide = -1; n.newStart = at[i].first; n.newEnd = at[i].second; made.push_back (n); }
            int next = 0;
            for (auto& n : d.before) next = juce::jmax (next, n.id);
            selection.clear();
            for (auto& n : made) { const bool grabbed = n.id == d.id; n.id = ++next; if (grabbed) d.id = n.id; selection.insert (n.id); d.before.push_back (n); }
            d.axis = 3; d.edge = 0;
            ++version_;
        }

        //==============================================================================
        // where it was let go to where it lies, in a tenth of a second
        void ease()
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            eased += (now - lastFrame) * 0.001;
            lastFrame = now;
            for (auto& [id, off] : easing) off *= std::exp (-(1.0 / 60.0) / 0.03);
            if (eased > 0.14) easing.clear();
            repaint (canvas());
        }
        void settled() { easing.clear(); frames = nullptr; }
        double centreOf (const notes::Note& n) const { const auto it = easing.find (n.id); return n.editedCentre() + (it != easing.end() ? it->second : 0.0); }

        static juce::String centsOf (double midi) { const int c = juce::roundToInt ((midi - std::round (midi)) * 100.0); return c == 0 ? juce::String() : (c > 0 ? " +" : " ") + juce::String (c); }

        void tell()
        {
            if (! hooks.say || over < 0 || over >= (int) list.size()) return;
            const auto& n = list[(size_t) over];
            juce::String s = notes::noteName (std::round (n.editedCentre())) + centsOf (n.editedCentre());
            if (std::abs (n.pitchOffset) > 0.004) s << ", moved " << (n.pitchOffset > 0 ? "+" : "") << juce::String (n.pitchOffset, 2);
            if (std::abs (n.gainDb) > 0.04) s << ", " << juce::String (n.gainDb, 1) << " dB";
            if (n.modulationAmount != 1) s << ", vibrato " << juce::roundToInt (n.modulationAmount * 100.0) << " %";
            if (n.driftAmount != 1) s << ", drift " << juce::roundToInt (n.driftAmount * 100.0) << " %";
            if (n.mute) s << ", muted";
            if (n.copy) s << ", a copy";
            if (tool() == Tool::pitchTime)
                s << (overZone == Zone::slide ? "   Drag: the slide to the next note" : overZone == Zone::fadeIn ? "   Drag: fade in" : overZone == Zone::fadeOut ? "   Drag: fade out" : overZone == Zone::start || overZone == Zone::end ? "   Drag: its length"
                      : overZone == Zone::pin ? "   Drag: this place in the note" : overZone == Zone::upper ? "   Double-click: split here" : "   Double-click: to the scale. Hold: listen");
            hooks.say (s);
        }

        void showMenu (double session)
        {
            juce::PopupMenu m, sungAs, back;
            const bool any = ! selection.empty();
            const auto item = [any] (juce::PopupMenu& to, const juce::String& name, std::function<void()> f, bool on = true, bool ticked = false, const juce::String& key = {})
            {
                juce::PopupMenu::Item i (name);
                i.setAction (std::move (f)); i.setEnabled (any && on); i.setTicked (ticked); i.shortcutKeyDescription = key;
                to.addItem (i);
            };
            const auto all = [this] (const std::function<bool (const notes::Note&)>& is) { return ! selection.empty() && std::all_of (list.begin(), list.end(), [&] (const notes::Note& n) { return ! selection.count (n.id) || is (n); }); };
            item (m, "To the Scale", [this] { correctPitch (1.0, 0.0, true); }, true, false, "Return");
            item (m, "Without Vibrato", [this] { toggleVibrato(); }, true, all ([] (auto& n) { return n.modulationAmount == 0; }), "V");
            item (m, "Straight", [this] { toggleDrift(); }, true, all ([] (auto& n) { return n.driftAmount == 0; }), "D");
            item (m, "An Octave Up", [this] { transpose (12, false); });
            item (m, "An Octave Down", [this] { transpose (-12, false); });
            m.addSeparator();
            item (m, "Split Here", [this, session] { splitAt (*selection.begin(), session); }, selection.size() == 1);
            item (m, selection.size() > 1 ? "Join" : "Join with the Next", [this] { if (! mergeChosen() && hooks.say) hooks.say ("The next note does not touch it"); }, true, false, "M");
            item (m, "Free of the Next Note", [this] { const bool on = ! std::all_of (list.begin(), list.end(), [this] (auto& n) { return ! selection.count (n.id) || n.apart; }); change ("Notes Free of Each Other", [on] (auto& n) { n.apart = on; }); }, true, all ([] (auto& n) { return n.apart; }));
            m.addSeparator();
            item (m, "Mute", [this] { muteChosen(); }, true, all ([] (auto& n) { return n.mute; }), "0");
            item (m, "Bring Levels Nearer", [this] { bringLevelsNearer (0.5); }, selection.size() > 1);
            m.addSeparator();
            item (m, "Copy", [this] { copyChosen(); });
            {
                juce::PopupMenu::Item i ("Paste Here");
                i.setAction ([this, session] { pasteAt (session); }); i.setEnabled (! board().notes.empty());
                m.addItem (i);
            }
            item (m, "Duplicate", [this] { duplicateChosen(); });
            m.addSeparator();
            item (sungAs, "An Octave Higher", [this] { sungAt (12); });
            item (sungAs, "An Octave Lower", [this] { sungAt (-12); });
            item (sungAs, "Not a Note", [this] { notNotes(); });
            m.addSubMenu ("It Was Sung", sungAs, any);
            item (back, "Pitch", [this] { change ("Note Pitch as Sung", [] (auto& n) { n.pitchOffset = 0; n.drawn.clear(); }); });
            item (back, "Vibrato and Drift", [this] { change ("Note Vibrato as Sung", [] (auto& n) { n.modulationAmount = n.driftAmount = 1; }); });
            item (back, "Slide to the Next", [this] { change ("Note Slide as Sung", [] (auto& n) { n.glide = -1; }); });
            item (back, "Time", [this] { change ("Note Time as Sung", [] (auto& n) { n.inside.clear(); if (n.copy) n.newEnd = n.newStart + n.end - n.start; else n.newStart = n.newEnd = -1; }); });
            item (back, "Level and Fades", [this] { change ("Note Level as Sung", [] (auto& n) { n.gainDb = n.hissDb = n.fadeIn = n.fadeOut = 0; n.mute = false; }); });
            item (back, "Formant", [this] { change ("Note Formant as Sung", [] (auto& n) { n.formantShift = 0; }); });
            back.addSeparator();
            item (back, "Everything", [this] { change ("Reset Notes", [] (auto& n) { n.resetEdits(); }); });
            m.addSubMenu ("As Sung", back, any);
            {
                juce::PopupMenu midi;
                midi.addItem ("The Notes", [this] { toMidi (false); });
                midi.addItem ("The Notes with Their Bends (MPE)", [this] { toMidi (true); });
                m.addSubMenu (any ? "Chosen Notes to a MIDI Track" : "All Notes to a MIDI Track", midi, analysis() != nullptr && ! list.empty());
            }
            {
                juce::PopupMenu pitch, both;
                for (auto* g : guides())
                {
                    const auto name = g->getName() + (g->getTrack() != nullptr ? ", on " + g->getTrack()->getName() : juce::String());
                    for (auto* to : { &pitch, &both })
                        to->addItem (name, [this, ref = te::Clip::Ptr (g), time = to == &both] { if (auto* x = dynamic_cast<te::MidiClip*> (ref.get()); x != nullptr && x->getTrack() != nullptr) followMidi (*x, time); });
                }
                juce::PopupMenu follow;
                follow.addSubMenu ("Pitch", pitch, pitch.getNumItems() > 0);
                follow.addSubMenu ("Pitch and Time", both, both.getNumItems() > 0);
                m.addSubMenu ("Follow a MIDI Clip", follow, pitch.getNumItems() > 0 && ! list.empty());
            }
            item (m, selection.size() > 1 ? "As Spectral Regions" : "As a Spectral Region", [this] { toRegions(); }, layer < 0);
            m.addSeparator();
            m.addItem ("Remove Every Note Edit", clip() != nullptr && notes::listOf (*clip(), layer).isValid(), false, [this] { listenAgain(); });
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
        }

        /** The amounts of Correct Pitch, under its button. */
        struct Amounts : public juce::Component
        {
            Amounts (std::function<void (double, double)> go) : apply (std::move (go))
            {
                for (auto* s : { &centre, &drift }) { addAndMakeVisible (s); s->setRange (0, 100, 1); s->setSliderStyle (juce::Slider::LinearHorizontal); s->setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20); s->setTextValueSuffix (" %"); }
                centre.setValue (100); drift.setValue (0);
                for (auto [l, t] : { std::pair<juce::Label*, const char*> { &a, "To the scale" }, { &b, "Straighten" } }) { addAndMakeVisible (l); l->setText (t, juce::dontSendNotification); l->setFont (font (13.0f)); }
                addAndMakeVisible (ok);
                ok.onClick = [this] { apply (centre.getValue() * 0.01, drift.getValue() * 0.01); if (auto* c = findParentComponentOfClass<juce::CallOutBox>()) c->dismiss(); };
                setSize (320, 104);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (8, 6);
                auto one = r.removeFromTop (28); a.setBounds (one.removeFromLeft (92)); centre.setBounds (one);
                auto two = r.removeFromTop (28); b.setBounds (two.removeFromLeft (92)); drift.setBounds (two);
                ok.setBounds (r.removeFromBottom (26).removeFromRight (80));
            }
            std::function<void (double, double)> apply;
            juce::Slider centre, drift;
            juce::Label a, b;
            juce::TextButton ok { "Correct" };
        };
        void showCorrect()
        {
            if (list.empty()) return;
            juce::CallOutBox::launchAsynchronously (std::make_unique<Amounts> ([safe = juce::Component::SafePointer<NotesEditor> (this)] (double c, double d) { if (safe != nullptr) safe->correctPitch (c, d); }), correct.getScreenBounds(), nullptr);
        }

        struct Amount : public juce::Component
        {
            explicit Amount (std::function<void (double)> go) : apply (std::move (go))
            {
                addAndMakeVisible (s); s.setRange (0, 100, 1); s.setSliderStyle (juce::Slider::LinearHorizontal); s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 20); s.setTextValueSuffix (" %"); s.setValue (100);
                addAndMakeVisible (l); l.setText ("To the grid", juce::dontSendNotification); l.setFont (font (13.0f));
                addAndMakeVisible (ok);
                ok.onClick = [this] { apply (s.getValue() * 0.01); if (auto* c = findParentComponentOfClass<juce::CallOutBox>()) c->dismiss(); };
                setSize (320, 76);
            }
            void resized() override { auto r = getLocalBounds().reduced (8, 6); auto one = r.removeFromTop (28); l.setBounds (one.removeFromLeft (92)); s.setBounds (one); ok.setBounds (r.removeFromBottom (26).removeFromRight (80)); }
            std::function<void (double)> apply;
            juce::Slider s; juce::Label l; juce::TextButton ok { "Quantise" };
        };
        void showQuantise()
        {
            juce::CallOutBox::launchAsynchronously (std::make_unique<Amount> ([safe = juce::Component::SafePointer<NotesEditor> (this)] (double a) { if (safe != nullptr) safe->quantiseTime (a); }), quantise.getScreenBounds(), nullptr);
        }

        void engineChosen()
        {
            auto* c = clip();
            const int now = engine.getSelectedId() == 2 ? 1 : 0;
            if (c == nullptr || ! known (*c) || (int) notes::listOf (*c, layer).getProperty (notes::engineProp, 0) == now) return;
            auto& um = c->edit.getUndoManager();
            um.beginNewTransaction ("How Notes Are Moved");
            notes::setNotes (*c, list, &um, &scale, layer);
            keepKind (*c, um);
            notes::listOf (*c, layer).setProperty (notes::engineProp, now, &um);
            um.beginNewTransaction();
            refresh();
            if (hooks.say) hooks.say (now == 1 ? "This clip's notes are moved by Tonkori's own engine, for one voice" : "This clip's notes are moved by the stretcher");
        }

        void scaleChosen()
        {
            scale.root = juce::jmax (0, root.getSelectedId() - 1); scale.type = juce::jmax (0, type.getSelectedId() - 1);
            if (auto* c = clip(); c != nullptr && notes::listOf (*c, layer).isValid()) apply ("Key", [] (auto&) {});
            repaint();
        }

        //==============================================================================
        // whose notes, and when they are other ones
        void showClip (te::AudioClipBase* c)
        {
            layer = -1;
            shown = c != nullptr ? c->itemID : te::EditItemID();
            watch (c != nullptr ? c->state : juce::ValueTree());
            selection.clear(); drag.reset(); fitted = false; over = -1; ++version_; settled(); quiet(); audio = nullptr;
            found = nullptr; file = juce::File(); list.clear(); at.clear(); lines.clear();
            if (c != nullptr) { v0 = c->getPosition().getStart().inSeconds(); v1 = juce::jmax (v0 + 0.05, c->getPosition().getEnd().inSeconds()); }
            refresh();
        }

        void watch (juce::ValueTree t) { if (watched.isValid()) watched.removeListener (this); watched = t; if (watched.isValid()) watched.addListener (this); }
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override { dirty = true; }
        void valueTreeChildAdded (juce::ValueTree&, juce::ValueTree&) override             { dirty = true; }
        void valueTreeChildRemoved (juce::ValueTree&, juce::ValueTree&, int) override      { dirty = true; }

        /** The recording as the clip's layers and regions leave it, or the layer as it was found: what the notes are made from. */
        juce::File sourceOf (te::AudioClipBase& c) const
        {
            if (layer < 0) return tonkori::spectral::underNotes (c);
            const auto l = tonkori::layers::of (c);
            return layer < (int) l.all.size() ? l.all[(size_t) layer].file : juce::File();
        }

        /** What was chosen for a recording, while the app runs (once a note is edited it is in the clip). */
        static std::map<juce::String, notes::Kind>& kindOf() { static std::map<juce::String, notes::Kind> m; return m; }
        void keepKind (te::AudioClipBase& c, juce::UndoManager& um)
        {
            auto l = notes::listOf (c, layer);
            if (! l.isValid()) return;
            if (notes::kindIn (l) != ofKind) l.setProperty (notes::kindProp, ofKind == notes::Kind::every ? 1 : 0, &um);
            if (notes::ofOtherVoices (l)) l.setProperty (notes::voicesProp, notes::voicesVersion, &um);       // (they were carried over when they were shown: refresh)
        }
        /** Whether its notes can be changed: they are found, or written down in the clip. Those of every voice that were written down from another
            finding are first carried over to what is found now. */
        bool known (te::AudioClipBase& c) const
        {
            const auto l = notes::listOf (c, layer);
            return found != nullptr || (l.isValid() && ! notes::ofOtherVoices (l));
        }
        /** The clip's list says; or what was chosen before; or, of a layer, what it is of. */
        notes::Kind kindFor (te::AudioClipBase& c, const juce::File& f) const
        {
            if (const auto l = notes::listOf (c, layer); l.isValid() && tonkori::spectral::isCurrent (c)) return notes::kindIn (l);
            if (const auto it = kindOf().find (f.getFullPathName()); it != kindOf().end()) return it->second;
            const auto name = layer >= 0 ? tonkori::layers::listOf (c).getChild (layer)[tonkori::layers::nameProp].toString() : juce::String();
            return name == "Guitar" || name == "Piano" || name == "Other" ? notes::Kind::every : notes::Kind::one;
        }

        /** Between the session's time and that of what is shown. */
        tonkori::spectral::TimeMap mapOf (te::AudioClipBase& c) const
        {
            tonkori::spectral::TimeMap m (c);
            if (layer >= 0) m.origin = juce::jmax (0.0, (double) tonkori::layers::listOf (c)[tonkori::layers::startProp]);
            return m;
        }

        int chipsHeight() const { return chips.isEmpty() ? 0 : 26; }

        /** The row of names: the clip, and its layers. Those that are out are faint; those with edited notes have a mark. */
        void layChips (te::AudioClipBase* c)
        {
            tonkori::layers::Layers l;
            if (c != nullptr && tonkori::layers::listOf (*c).isValid() && tonkori::spectral::isCurrent (*c)) l = tonkori::layers::of (*c);
            if (layer >= (int) l.all.size()) { layer = -1; found = nullptr; file = juce::File(); selection.clear(); fitted = false; }
            const int want = l.all.empty() ? 0 : (int) l.all.size() + 1;
            if (chips.size() != want)
            {
                chips.clear();
                for (int i = 0; i < want; ++i)
                {
                    auto* b = chips.add (new juce::TextButton());
                    b->setClickingTogglesState (true); b->setRadioGroupId (0x4e02); b->setWantsKeyboardFocus (false);
                    b->setComponentID ("notes.layer." + juce::String (i - 1));
                    b->setTooltip (i == 0 ? "The notes of the clip as a whole" : "The notes of this layer: what is changed is changed in it alone");
                    b->onClick = [this, i, b] { if (b->getToggleState()) showLayer (i - 1); };
                    addAndMakeVisible (b);
                }
                resized();
            }
            for (int i = 0; i < want; ++i)
            {
                const auto* x = i > 0 ? &l.all[(size_t) i - 1] : nullptr;
                const bool edited = x != nullptr ? x->notes.isValid() : notes::anyEdited (notes::listOf (*c));
                chips[i]->setButtonText ((x != nullptr ? x->name : juce::String ("Whole Clip")) + (edited ? juce::String::fromUTF8 (" \xe2\x80\xa2") : juce::String()));
                chips[i]->setAlpha (x == nullptr || l.heard (*x) ? 1.0f : 0.5f);
                chips[i]->setToggleState (i - 1 == layer, juce::dontSendNotification);
            }
            // what is known of the others, behind
            behind.clear();
            auto* k = hooks.keeper ? hooks.keeper() : nullptr;
            if (c == nullptr || k == nullptr) return;
            for (int i = 0; i < (int) l.all.size(); ++i)
            {
                if (i == layer || ! l.heard (l.all[(size_t) i])) continue;
                const auto own = notes::listOf (*c, i);
                auto known = own.isValid() ? nullptr : k->finder().get (l.all[(size_t) i].file, notes::Kind::every);
                if (known == nullptr && ! own.isValid()) known = k->finder().get (l.all[(size_t) i].file);
                const auto theirs = own.isValid() ? notes::notesIn (own) : known != nullptr ? known->notes : std::vector<notes::Note>();
                for (auto& n : theirs) if (! n.mute) behind.push_back ({ l.start + n.editedStart(), l.start + n.editedEnd(), n.editedCentre() });
            }
        }

        void refresh()
        {
            dirty = false;
            auto* c = clip();
            auto* k = hooks.keeper ? hooks.keeper() : nullptr;
            if (c == nullptr || k == nullptr) { layChips (nullptr); list.clear(); at.clear(); lines.clear(); repaint(); return; }
            layChips (c);
            const auto f = sourceOf (*c);
            const auto k_ = kindFor (*c, f);
            if (f != file || found == nullptr || k_ != ofKind)
            {
                if (f != file || k_ != ofKind) { trouble.clear(); quiet(); audio = nullptr; found = nullptr; if (looking && k_ != ofKind) stopLooking(); }
                file = f; ofKind = k_;
                kind.setSelectedId (ofKind == notes::Kind::every ? 2 : 1, juce::dontSendNotification);
                if (auto known = k->finder().get (f, ofKind)) { found = known; }
                else if (! looking && trouble.isEmpty()) look (*k, f);
            }
            const auto l = notes::listOf (*c, layer);
            const bool has = l.isValid() && tonkori::spectral::isCurrent (*c);
            int lost = 0;
            list = has ? notes::notesFor (l, found.get(), &lost) : found != nullptr ? found->notes : std::vector<notes::Note>();
            if (lost > 0 && saidLost != f && hooks.say)
                hooks.say (juce::String (lost) + (lost == 1 ? " edited note of this clip is" : " edited notes of this clip are") + " not among those Tonkori finds now. The clip plays as it did until you change a note");
            if (lost > 0) saidLost = f;
            if (has) scale = notes::scaleIn (l);
            else if (found != nullptr && found->key.root >= 0) { scale.root = found->key.root; scale.type = found->key.minor ? 2 : 1; }
            root.setSelectedId (scale.root + 1, juce::dontSendNotification);
            type.setSelectedId (scale.type + 1, juce::dontSendNotification);
            engine.setSelectedId (has && notes::engineIn (l) == notes::Engine::voice ? 2 : 1, juce::dontSendNotification);
            for (auto it = selection.begin(); it != selection.end();) if (indexOf (list, *it) < 0) it = selection.erase (it); else ++it;
            place();
            if (! fitted && ! list.empty() && getHeight() > 0) fitPitch();
            repaint();
        }

        void place()
        {
            at = notes::placed (list, found != nullptr ? (double) found->all.analysis.numSamples / found->all.analysis.sampleRate : 0.0);
            lines.assign (list.size(), {});
            ++version_;
            whose.assign (list.size(), {});
            if (const auto* a = analysis(); a != nullptr && ! a->hisses.empty())
            {
                std::vector<notes::Note> sung;
                std::vector<size_t> which;
                for (size_t i = 0; i < list.size(); ++i) if (! list[i].copy) { sung.push_back (list[i]); which.push_back (i); }
                const auto of = notes::hissesOf (*a, sung);
                for (size_t k = 0; k < of.size(); ++k) if (of[k] >= 0) whose[which[(size_t) of[k]]].push_back ((int) k);
            }
        }

        void look (tonkori::spectral::Keeper& k, const juce::File& f)
        {
            stopLooking();
            looking = true; heard = 0.0; stopIt = false;
            auto* finder = &k.finder();
            const int mine = ++asked;
            std::weak_ptr<bool> here (alive);
            looker = std::thread ([this, here, finder, f, mine, what_ = ofKind]
            {
                double frames = 0;
                if (juce::AudioFormatManager fm; true)
                {
                    fm.registerBasicFormats();
                    if (std::unique_ptr<juce::AudioFormatReader> r { fm.createReaderFor (f) }) frames = (double) r->lengthInSamples / (notes::hop * notes::spread (r->sampleRate));
                }
                const auto what = finder->find (f, [this] { return ! stopIt.load(); }, [this, frames] (int n) { heard = juce::jlimit (0.0, 1.0, n / juce::jmax (1.0, frames)); }, what_);
                const bool stopped = stopIt.load();
                juce::MessageManager::callAsync ([this, here, what, mine, stopped, f]
                {
                    if (here.expired() || mine != asked) return;
                    looking = false;
                    if (what == nullptr && ! stopped) trouble = f.getFileName() + " could not be read";
                    refresh();
                });
            });
        }

        void stopLooking() { stopIt = true; if (looker.joinable()) looker.join(); looking = false; }

        void fitPitch()
        {
            fitted = true;
            if (list.empty()) return;
            std::vector<double> p;
            for (auto& n : list) p.push_back (n.editedCentre());
            std::sort (p.begin(), p.end());
            // (a stray one far away does not make all the others small)
            const double a = p[p.size() / 50], b = p[p.size() - 1 - p.size() / 50], span = juce::jmax (14.0, b - a + 5.0), mid = 0.5 * (a + b);
            low = mid - 0.5 * span; high = mid + 0.5 * span;
            keepPitch();
            repaint();
        }
        void keepPitch() { const double span = high - low; low = juce::jlimit (0.0, 127.0 - juce::jmin (span, 127.0), low); high = low + span; }
        void letGo() { if (follow.getToggleState()) follow.setToggleState (false, juce::dontSendNotification); }

        void timerCallback() override
        {
            if (! isShowing()) return;
            auto* sel = hooks.selectedClip ? hooks.selectedClip() : nullptr;
            if (sel != nullptr && sel->itemID != shown && ! drag) showClip (sel);
            if (clip() == nullptr && shown.isValid()) showClip (nullptr);
            if (dirty && ! drag) refresh();
            if (looking) repaint (canvas());
            if (frames != nullptr && easing.empty()) frames = nullptr;
            // held still for a moment: it is listened to
            if (drag && drag->axis == 0 && ! drag->holding && ! drag->menu && ! drag->copying && drag->tool == Tool::pitchTime && (drag->zone == Zone::body || drag->zone == Zone::upper) && juce::Time::getMillisecondCounter() - drag->since > 220)
            {
                drag->holding = true;
                sound (indexOf (list, drag->id), drag->x);
            }
            if (isFollowing())
            {
                const auto c = localAreaToGlobal (canvas());
                const auto [a, b] = hooks.under (c.getX(), c.getRight());
                if (b > a && (std::abs (a - v0) > 1.0e-6 || std::abs (b - v1) > 1.0e-6)) { v0 = a; v1 = b; repaint(); }
            }
            const float x = hooks.playhead ? xOf (hooks.playhead()) : -1.0f;
            if (std::abs (x - lastHead) > 0.25f)
            {
                for (float p : { lastHead, x }) repaint (juce::Rectangle<float> (p - 2.0f, (float) canvas().getY(), 4.0f, (float) canvas().getHeight()).toNearestInt());
                lastHead = x;
            }
        }

        //==============================================================================
        static bool isBlack (int pc) { pc = (pc % 12 + 12) % 12; return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10; }

        void paintRows (juce::Graphics& g, juce::Rectangle<int> c) const
        {
            g.setColour (colours::lane);
            g.fillRect (c);
            const float h = rowHeight();
            if (h < 3.0f) return;
            const auto steps = scale.steps();
            for (int m = (int) std::floor (low); m <= (int) std::ceil (high); ++m)
            {
                const float y0 = juce::jmax ((float) c.getY(), yOf (m + 0.5)), y1 = juce::jmin ((float) c.getBottom(), yOf (m - 0.5));
                if (y1 <= y0) continue;
                const int degree = ((m - scale.root) % 12 + 12) % 12;
                const bool in = std::find (steps.begin(), steps.end(), degree) != steps.end();
                g.setColour (scale.type == 0 ? (isBlack (m) ? colours::laneAlt : colours::lane) : in ? colours::laneAlt : colours::lane.interpolatedWith (colours::bg, 0.6f));
                g.fillRect (juce::Rectangle<float> ((float) c.getX(), y0, (float) c.getWidth(), y1 - y0));
                if (h > 7.0f || degree == 0) { g.setColour (degree == 0 && scale.type != 0 ? colours::lineStrong.withAlpha (0.6f) : colours::line.withAlpha (0.6f)); g.fillRect ((float) c.getX(), y1 - 0.5f, (float) c.getWidth(), 0.7f); }
            }
        }

        void paintKeys (juce::Graphics& g) const
        {
            const auto c = canvas();
            const juce::Rectangle<int> area (0, c.getY(), keysWidth, c.getHeight());
            juce::Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (area);
            g.setColour (colours::panelHi);
            g.fillRect (area);
            const float h = rowHeight();
            int sounding = -1;
            if (hooks.playhead && clip() != nullptr)
            {
                const double t = mapOf (*clip()).toRecording (hooks.playhead());
                for (size_t i = 0; i < list.size() && i < at.size(); ++i) if (t >= at[i].first && t < at[i].second) sounding = (int) std::lround (list[i].editedCentre());
            }
            const auto ivory = colours::lightTheme ? juce::Colour (0xfffbf9f2) : juce::Colour (0xffcfcbc0), ebony = colours::lightTheme ? juce::Colour (0xff3a3833) : juce::Colour (0xff24241f);
            for (int m = (int) std::floor (low); m <= (int) std::ceil (high); ++m)
            {
                const float y0 = yOf (m + 0.5), y1 = yOf (m - 0.5);
                const bool black = isBlack (m);
                auto col = black ? ebony : ivory;
                if (m == sounding) col = col.interpolatedWith (colours::warn, 0.45f);
                g.setColour (col);
                g.fillRect (juce::Rectangle<float> (0, y0, (float) keysWidth - (black ? 18.0f : 1.0f), y1 - y0).reduced (0, juce::jmin (0.5f, 0.1f * h)));
                if (m % 12 == 0 && h > 6.0f)
                {
                    g.setColour (juce::Colour (0xff1c1b18));
                    g.setFont (font (juce::jlimit (9.0f, 12.0f, h * 0.9f)));
                    g.drawText (notes::noteName (m), juce::Rectangle<float> (0, 0.5f * (y0 + y1) - 8.0f, (float) keysWidth - 6.0f, 16.0f), juce::Justification::centredRight);
                }
            }
            g.setColour (colours::line);
            g.fillRect (keysWidth - 1, area.getY(), 1, area.getHeight());
        }

        void paintRuler (juce::Graphics& g) const
        {
            const auto r = rulerArea();
            g.setColour (colours::panelHi);
            g.fillRect (r.withX (0).withWidth (getWidth()));
            auto* e = hooks.edit ? hooks.edit() : nullptr;
            if (e == nullptr) return;
            // the session's bars, as many as there is room for
            const auto& ts = e->tempoSequence;
            const auto c = canvas();
            g.setFont (font (11.0f));
            const auto first = ts.toBarsAndBeats (te::TimePosition::fromSeconds (v0));
            const double bar = juce::jmax (1.0e-3, ts.toTime ({ first.bars + 1, {} }).inSeconds() - ts.toTime ({ first.bars, {} }).inSeconds()), px = bar / juce::jmax (1.0e-9, v1 - v0) * c.getWidth();
            int every = 1;
            while (px * every < 52.0 && every < 4096) every *= 2;
            for (int b = first.bars / every * every; b < first.bars + 100000; b += every)
            {
                const double t = ts.toTime ({ b, {} }).inSeconds();
                if (t > v1) break;
                const float x = xOf (t);
                if (b < 0 || x < (float) c.getX() - 1.0f) continue;
                g.setColour (colours::lineStrong.withAlpha (0.7f));
                g.fillRect (x, (float) r.getY() + 5.0f, 1.0f, (float) r.getHeight() - 5.0f);
                g.setColour (colours::line.withAlpha (0.8f));
                g.fillRect (x, (float) c.getY(), 1.0f, (float) c.getHeight());
                g.setColour (colours::textFaint);
                g.drawText (juce::String (b + 1), juce::Rectangle<float> (x + 4.0f, (float) r.getY(), 46.0f, (float) r.getHeight()), juce::Justification::centredLeft);
            }
        }

        /** The sound itself, under the notes: the same pitches up, the same time across, also where the clip is warped or turned round. */
        void paintSound (juce::Graphics& g, te::AudioClipBase& cl)
        {
            if (picture == nullptr || file == juce::File()) return;
            const auto c = canvas();
            const auto map = mapOf (cl);
            const auto p = cl.getPosition();
            const double s0 = juce::jmax (v0, p.getStart().inSeconds()), s1 = juce::jmin (v1, p.getEnd().inSeconds());
            if (s1 <= s0 || c.isEmpty()) return;
            double r0 = map.toRecording (s0), r1 = map.toRecording (s1);
            if (r0 > r1) std::swap (r0, r1);
            const float scale = juce::jlimit (1.0f, 2.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this));
            const int w = juce::jmax (1, (int) (xOf (s1) - xOf (s0))), h = c.getHeight();
            picture->want ({ file, r0, r1, notes::midiToHz (low), notes::midiToHz (high), (int) ((float) w * scale), (int) ((float) h * scale), 1, colours::lane, colours::textFaint.interpolatedWith (colours::lane, 0.35f), colours::textDim, true });
            const auto m = picture->got();
            if (! m.image.isValid() || m.ask.file != file) return;
            // (while a new view is made, the old one moves with the hand; of a warped clip each stretch by itself)
            std::vector<double> cuts { m.ask.t0, m.ask.t1 };
            for (auto& k : map.markers) if (const double t = k.source - map.origin; t > m.ask.t0 && t < m.ask.t1) cuts.push_back (t);
            std::sort (cuts.begin(), cuts.end());
            const float y0 = yOf (notes::hzToMidi (m.ask.high)), y1 = yOf (notes::hzToMidi (m.ask.low));
            const double px = m.image.getWidth() / juce::jmax (1.0e-9, m.ask.t1 - m.ask.t0);
            g.setOpacity (0.75f);
            g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
            for (size_t i = 0; i + 1 < cuts.size(); ++i)
            {
                const float x0 = xOf (map.toSession (cuts[i])), x1 = xOf (map.toSession (cuts[i + 1])), from = (float) ((cuts[i] - m.ask.t0) * px), wide = (float) ((cuts[i + 1] - cuts[i]) * px);
                if (wide < 0.5f) continue;
                juce::Graphics::ScopedSaveState keep (g);
                g.reduceClipRegion (juce::Rectangle<float> (juce::jmin (x0, x1), y0, std::abs (x1 - x0) + 0.5f, y1 - y0).getSmallestIntegerContainer());
                g.drawImageTransformed (m.image, juce::AffineTransform::translation (-from, 0.0f).scaled ((x1 - x0) / wide, (y1 - y0) / (float) m.image.getHeight()).translated (x0, y0));
            }
            g.setOpacity (1.0f);
        }

        void paintNotes (juce::Graphics& g, te::AudioClipBase& cl)
        {
            const auto* a = analysis();
            const auto c = canvas().toFloat();
            const auto hue = hooks.hue ? hooks.hue (cl) : colours::trackColour (0);
            const auto body = hue.withAlpha (0.65f), quiet = hue.withAlpha (0.35f);
            const float h = rowHeight();
            const auto map = mapOf (cl);
            const auto sx = [&] (double t) { return xOf (map.toSession (t)); };
            if (! behind.empty())
            {
                const tonkori::spectral::TimeMap whole (cl);
                const float tall = juce::jmax (1.0f, 0.5f * h);
                g.setColour (hue.withSaturation (0.3f * hue.getSaturation()).withAlpha (0.28f));
                for (auto& b : behind)
                {
                    const float p = xOf (whole.toSession (b.from)), q = xOf (whole.toSession (b.to)), y = yOf (b.pitch);
                    if (juce::jmax (p, q) >= c.getX() && juce::jmin (p, q) <= c.getRight()) g.fillRect (juce::Rectangle<float> (juce::jmin (p, q), y - 0.5f * tall, juce::jmax (1.0f, std::abs (q - p) - 0.5f), tall));
                }
            }
            for (size_t i = 0; i < list.size() && i < at.size(); ++i)
            {
                const auto& n = list[i];
                float x0 = sx (at[i].first), x1 = sx (at[i].second);
                if (x0 > x1) std::swap (x0, x1);
                if (x1 < c.getX() || x0 > c.getRight()) continue;
                const float y = yOf (centreOf (n)), w = x1 - x0;
                if (y < c.getY() - h || y > c.getBottom() + h) continue;
                const bool chosen = selection.count (n.id) > 0;
                // what it was, while it is dragged
                bool continue_ghost = true;
                if (chosen && drag && drag->axis != 0)
                    if (const int k = indexOf (drag->before, n.id); k >= 0)
                    {
                        const auto& was = drag->before[(size_t) k];
                        if (drag->copying || drag->tool == Tool::draw) continue_ghost = false;
                        float q0 = sx (was.editedStart()), q1 = sx (was.editedEnd());
                        if (q0 > q1) std::swap (q0, q1);
                        g.setColour (hue.withAlpha (0.5f));
                        if (continue_ghost) g.drawRect (juce::Rectangle<float> (q0, yOf (was.editedCentre()) - 0.5f * h, juce::jmax (1.0f, q1 - q0), juce::jmax (2.0f, h)), 0.8f);
                    }
                if (w < 6.0f || h < 5.0f || a == nullptr)
                {
                    g.setColour (chosen ? colours::text : hue);
                    g.fillRect (juce::Rectangle<float> (x0, y - 0.75f, juce::jmax (1.0f, w), 1.5f));
                    continue;
                }
                // the body: as high as it is loud, a point across at the most
                const int f0 = juce::jmax (0, n.firstFrame), f1 = juce::jmin ((int) a->frames.size() - 1, n.lastFrame);
                const auto pins = notes::pinsOf (n, at[i]);
                const auto when = [&] (int f) { return notes::along (pins, juce::jlimit (n.start, n.end, a->frameTime (f))); };
                const auto fade = [&] (int f)
                {
                    const double t = when (f), in = n.fadeIn > 0 ? juce::jlimit (0.0, 1.0, (t - at[i].first) / n.fadeIn) : 1.0, out = n.fadeOut > 0 ? juce::jlimit (0.0, 1.0, (at[i].second - t) / n.fadeOut) : 1.0;
                    return (float) (std::sin (juce::MathConstants<double>::halfPi * in) * std::sin (juce::MathConstants<double>::halfPi * out));
                };
                const int skip = juce::jmax (1, (int) ((f1 - f0 + 1) / juce::jmax (1.0f, w)));
                std::vector<juce::Point<float>> top;
                const auto high_ = [&] (int f) { float l = -100; for (int q = f; q < juce::jmin (f1 + 1, f + skip); ++q) l = juce::jmax (l, a->frames[(size_t) q].levelDb); return 0.5f * h * juce::jmax (0.06f, fade (f) * juce::jlimit (0.16f, 0.94f, (l + (float) n.gainDb + 54.0f) / 46.0f)); };
                for (int f = f0; f <= f1; f += skip) top.push_back ({ sx (when (f)), high_ (f) });
                if (top.empty()) continue;
                // its s, sh and f: hatched, as high as they are loud against it
                if (h > 7.0f)
                    for (auto& [s0, s1] : hissesAt (i))
                    {
                        const auto r_ = juce::Rectangle<float> (s0, y - 0.5f * h, juce::jmax (2.0f, s1 - s0), h).withSizeKeepingCentre (juce::jmax (2.0f, s1 - s0), h * (float) juce::jlimit (0.12, 0.9, 0.5 * std::pow (2.0, n.hissDb / 9.0)));
                        juce::Graphics::ScopedSaveState keep (g);
                        g.reduceClipRegion (r_.getSmallestIntegerContainer());
                        g.setColour (hue.withAlpha (0.55f));
                        for (float x = r_.getX() - r_.getHeight(); x < r_.getRight(); x += 3.5f) g.drawLine (x, r_.getBottom(), x + r_.getHeight(), r_.getY(), 0.8f);
                    }
                juce::Path p;
                p.startNewSubPath (map.reversed ? x1 : x0, y);
                for (auto& q : top) p.lineTo (q.x, y - q.y);
                p.lineTo (map.reversed ? x0 : x1, y);
                for (auto q = top.rbegin(); q != top.rend(); ++q) p.lineTo (q->x, y + q->y);
                p.closeSubPath();
                g.setColour (n.mute || n.gainDb < -40.0 ? hue.withAlpha (0.10f) : n.copy ? quiet : body);
                g.fillPath (p);
                g.setColour (hue);
                g.strokePath (p, juce::PathStrokeType (1.0f));
                if (chosen) { g.setColour (colours::text); g.strokePath (p, juce::PathStrokeType (1.6f)); }
                else if ((int) i == over) { g.setColour (colours::text.withAlpha (0.5f)); g.strokePath (p, juce::PathStrokeType (1.0f)); }
                // the pitch as it will sound
                if (w > 24.0f && h > 7.0f && ! n.mute)
                {
                    auto& [slow, fast] = lines[i];
                    if (slow.empty()) notes::decompose (*a, n, slow, fast);
                    juce::Path line;
                    bool on = false;
                    size_t pen = 0;
                    // (where a slide of its own length comes in or goes out, that is the line)
                    const double from_ = i > 0 && list[i - 1].glide >= 0 && notes::meets (list[i - 1], n) ? at[i].first + 0.5 * list[i - 1].glide : -1.0e9;
                    const double to_ = n.glide >= 0 && i + 1 < list.size() && notes::meets (n, list[i + 1]) ? at[i].second - 0.5 * n.glide : 1.0e9;
                    const auto ink = colours::inkOn (hue, colours::lane.interpolatedWith (hue, 0.65f), 4.5f);
                    for (int f = f0; f <= f1; f += juce::jmax (1, skip / 2))
                    {
                        const auto k = (size_t) (f - n.firstFrame);
                        if (a->frames[(size_t) f].midi <= 0 || k >= slow.size() || when (f) < from_ || when (f) > to_) { on = false; continue; }
                        const double u = (a->frameTime (f) - n.start) / juce::jmax (1.0e-6, n.end - n.start);
                        double over_ = n.driftAmount * slow[k] + n.modulationAmount * fast[k];
                        if (! n.drawn.empty() && u >= n.drawn.front().first && u <= n.drawn.back().first)
                        {
                            while (pen + 1 < n.drawn.size() && n.drawn[pen + 1].first < u) ++pen;
                            const auto [u0, y0] = n.drawn[pen]; const auto [u1, y1] = n.drawn[juce::jmin (pen + 1, n.drawn.size() - 1)];
                            over_ = u1 > u0 ? y0 + (y1 - y0) * (u - u0) / (u1 - u0) : y0;
                        }
                        const juce::Point<float> q (sx (when (f)), yOf (centreOf (n) + over_));
                        if (on) line.lineTo (q); else { line.startNewSubPath (q); on = true; }
                    }
                    g.setColour (ink.withAlpha (0.85f));
                    g.strokePath (line, juce::PathStrokeType (1.3f));
                }
                // places in it that are held, or were moved
                for (size_t k = 0; k < n.inside.size() && h > 9.0f; ++k)
                {
                    const float x = pinX (i, k);
                    const bool under_ = (int) i == over && overZone == Zone::pin;
                    g.setColour (colours::text.withAlpha (under_ ? 1.0f : 0.75f));
                    g.fillRect (x - 0.6f, y - 0.32f * h, 1.2f, 0.64f * h);
                    g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x, y - 0.32f * h }));
                }
                // free of the next one, which it touches: a bracket at its end
                if (n.apart && h > 8.0f && i + 1 < list.size() && list[i + 1].voice == n.voice && list[i + 1].start - n.end < 0.005)
                {
                    const float x = map.reversed ? x0 : x1, s_ = map.reversed ? 1.0f : -1.0f;
                    juce::Path b_;
                    b_.startNewSubPath (x + s_ * 4.0f, y - 0.45f * h); b_.lineTo (x + s_ * 0.8f, y - 0.45f * h); b_.lineTo (x + s_ * 0.8f, y + 0.45f * h); b_.lineTo (x + s_ * 4.0f, y + 0.45f * h);
                    g.setColour (colours::text); g.strokePath (b_, juce::PathStrokeType (1.3f));
                }
                // its name, where it does not lie on the line: over the note
                if (w > 34.0f && h > 11.0f)
                {
                    // (past the slide that comes down to it)
                    const bool arrives = i > 0 && ! map.reversed && notes::meets (list[i - 1], n) && list[i - 1].editedCentre() > n.editedCentre() + 0.8;
                    const float nameX = arrives ? juce::jmin (x1 - 30.0f, sx (at[i].first + juce::jmax (0.03, 0.5 * list[i - 1].glide)) + 4.0f) : x0;
                    g.setColour (chosen ? colours::text : colours::textDim);
                    g.setFont (font (juce::jlimit (9.0f, 12.0f, 0.62f * h)));
                    g.drawText (notes::noteName (std::round (n.editedCentre())) + centsOf (n.editedCentre()), juce::Rectangle<float> (nameX + 3.0f, y - 0.5f * h - 13.0f, juce::jmax (60.0f, w), 13.0f), juce::Justification::centredLeft, false);
                }
                // changed: a mark at its head
                if (n.edited() || n.copy) { g.setColour (colours::text); g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x0 + 1.0f, y + 0.5f * h + 3.0f })); }
            }
            if (a == nullptr || h < 9.0f) return;
            // from one note to the next it touches: the way, and a ring to take hold of it by
            for (size_t i = 0; i < list.size(); ++i)
            {
                const auto ring = ringAt (i);
                if (! ring || ring->x < c.getX() - 60.0f || ring->x > c.getRight() + 60.0f) continue;
                const auto &n = list[i], &m = list[i + 1];
                const bool near = ((int) i == over || (int) i + 1 == over || selection.count (n.id) || selection.count (m.id)), taken = (int) i == over && overZone == Zone::slide, own = n.glide >= 0;
                double before = 0.03, after = 0.03;
                if (own) before = after = 0.5 * n.glide;
                const float xa = sx (at[i].second - before), xb = sx (at[i + 1].first + after), ya = yOf (centreOf (n)), yb = yOf (centreOf (m));
                juce::Path way;
                way.startNewSubPath (xa, ya);
                way.cubicTo ({ 0.5f * (xa + xb), ya }, { 0.5f * (xa + xb), yb }, { xb, yb });
                g.setColour ((own ? colours::text : hue).withAlpha (near || own ? 0.9f : 0.45f));
                g.strokePath (way, juce::PathStrokeType (own ? 1.5f : 1.0f));
                if (near || own)
                {
                    const auto r_ = juce::Rectangle<float> (taken ? 9.0f : 7.0f, taken ? 9.0f : 7.0f).withCentre (*ring);
                    g.setColour (colours::lane); g.fillEllipse (r_);
                    g.setColour (colours::text); g.drawEllipse (r_, 1.3f);
                }
            }
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NotesEditor)
    };

    //==============================================================================
    /** The room under the arrangement it lies in, with a handle to make it higher. */
    class NotesDock : public juce::Component
    {
    public:
        explicit NotesDock (NotesEditor::Hooks h) : editor (std::move (h)) { addAndMakeVisible (handle); addAndMakeVisible (editor); handle.dock = this; }
        std::function<void (int)> onHeightChange;
        void resized() override { auto r = getLocalBounds(); handle.setBounds (r.removeFromTop (6)); editor.setBounds (r); }
        NotesEditor editor;

    private:
        struct Handle : public juce::Component
        {
            NotesDock* dock = nullptr;
            int from = 0;
            Handle() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (colours::panelHi);
                g.setColour (colours::lineStrong);
                g.drawHorizontalLine (0, 0.0f, (float) getWidth());
                g.setColour (colours::textFaint);
                g.fillRoundedRectangle (getLocalBounds().toFloat().withSizeKeepingCentre (36.0f, 2.0f), 1.0f);
            }
            void mouseDown (const juce::MouseEvent&) override { from = dock->getHeight(); }
            void mouseDrag (const juce::MouseEvent& e) override { if (dock->onHeightChange) dock->onHeightChange (from - e.getDistanceFromDragStartY()); }
        } handle;
    };
}
