#pragma once
// Build 61, music tools (lane C): Window > Sketch, a pad for loose ideas: MIDI and audio loops of whole bars kept with
// the session. Make an idea from the MIDI clip selected in the arrangement, or from an audio file; play it (it starts
// on the next bar, in time with the session); send it to the arrangement at the insertion point (looped for the
// passes chosen, on the selected track or a new one) or into the clip launcher; rename or delete it (Undo brings it
// back).

#include <JuceHeader.h>
#include "../music/Sketch.h"
#include "Theme.h"

namespace tonkori::ui
{
    class SketchPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        struct Hooks
        {
            std::function<te::Edit*()> edit;
            std::function<te::Clip*()> selectedClip;
            std::function<te::AudioTrack*()> selectedTrack;
            std::function<te::TimePosition()> insertPoint;
            std::function<void (std::function<void (juce::File)>)> chooseAudioFile;
        };

        explicit SketchPanel (Hooks h) : hooks (std::move (h))
        {
            addAndMakeVisible (list);
            list.setModel (this);
            list.setRowHeight (24);
            list.setColour (juce::ListBox::backgroundColourId, colours::panel.darker (0.2f));
            for (auto* b : { &fromClip, &fromFile, &playButton, &stopButton, &toArrangement, &toLauncher, &renameButton, &deleteButton }) addAndMakeVisible (b);
            addAndMakeVisible (passes);
            for (int p : { 1, 2, 4, 8 }) passes.addItem (juce::String (p) + (p == 1 ? " pass" : " passes"), p);
            passes.setSelectedId (2, juce::dontSendNotification);
            fromClip.onClick = [this] { newIdeaFromSelectedClip(); };
            fromFile.onClick = [this] { if (hooks.chooseAudioFile) hooks.chooseAudioFile ([this] (juce::File f) { newIdeaFromFile (f); }); };
            playButton.onClick = [this] { if (auto* e = hooks.edit()) sketch::play (*e, list.getSelectedRow()); };
            stopButton.onClick = [this] { if (auto* e = hooks.edit()) sketch::stop (*e); };
            toArrangement.onClick = [this] { sendSelectedToArrangement(); };
            toLauncher.onClick = [this] { sendSelectedToLauncher(); };
            renameButton.onClick = [this] { renameSelected(); };
            deleteButton.onClick = [this] { deleteSelected(); };
            setSize (520, 380);
            startTimerHz (8);
        }

        ~SketchPanel() override { list.setModel (nullptr); }

        /** The arrangement's selected MIDI clip, from its start, as an idea of whole bars. */
        int newIdeaFromSelectedClip()
        {
            auto* e = hooks.edit();
            auto* mc = dynamic_cast<te::MidiClip*> (hooks.selectedClip ? hooks.selectedClip() : nullptr);
            if (e == nullptr || mc == nullptr) return -1;
            auto& ts = e->tempoSequence;
            const auto range = mc->getEditTimeRange();
            const double start = ts.toBeats (range.getStart()).inBeats(), end = ts.toBeats (range.getEnd()).inBeats();
            te::MidiList notes;
            for (auto* n : mc->getSequence().getNotes())
            {
                if (n->isMute()) continue;
                const double s = ts.toBeats (n->getEditStartTime (*mc)).inBeats() - start;
                if (s < 0 || s >= end - start) continue;
                notes.addNote (n->getNoteNumber(), te::BeatPosition::fromBeats (s), n->getLengthBeats(), n->getVelocity(), 0, nullptr);
            }
            e->getUndoManager().beginNewTransaction ("New Sketch Idea");
            const int i = sketch::addMidiIdea (*e, mc->getName(), notes, std::ceil ((end - start) / sketch::beatsPerBar (*e) - 1e-9));
            refresh (i);
            return i;
        }

        int newIdeaFromFile (const juce::File& f)
        {
            auto* e = hooks.edit();
            if (e == nullptr) return -1;
            e->getUndoManager().beginNewTransaction ("New Sketch Idea");
            const int i = sketch::addAudioIdea (*e, f, f.getFileNameWithoutExtension());
            refresh (i);
            return i;
        }

        te::Clip* sendSelectedToArrangement()
        {
            auto* e = hooks.edit();
            if (e == nullptr || list.getSelectedRow() < 0) return nullptr;
            e->getUndoManager().beginNewTransaction ("Send Idea to Arrangement");
            auto* target = hooks.selectedTrack ? hooks.selectedTrack() : nullptr;
            return sketch::sendToArrangement (*e, list.getSelectedRow(), target, hooks.insertPoint ? hooks.insertPoint() : te::TimePosition(),
                                              std::max (1, passes.getSelectedId()));
        }

        te::Clip* sendSelectedToLauncher()
        {
            auto* e = hooks.edit();
            auto* t = hooks.selectedTrack ? hooks.selectedTrack() : nullptr;
            if (e == nullptr || list.getSelectedRow() < 0) return nullptr;
            if (t == nullptr || sketch::isSketchTrack (*t))
                for (auto* a : launcher::gridTracks (*e)) { t = a; break; }
            if (t == nullptr) return nullptr;
            launcher::ensureGrid (*e, 1);
            int scene = 0;
            while (launcher::slot (*t, scene) != nullptr && launcher::slot (*t, scene)->getClip() != nullptr) ++scene;
            e->getUndoManager().beginNewTransaction ("Send Idea to Clip Launcher");
            return sketch::sendToLauncher (*e, list.getSelectedRow(), *t, scene);
        }

        void selectIdea (int i) { list.selectRow (i); }
        int numIdeas() { auto* e = hooks.edit(); return e != nullptr ? (int) sketch::ideas (*e).size() : 0; }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            auto top = r.removeFromTop (26);
            fromClip.setBounds (top.removeFromLeft (190)); top.removeFromLeft (6);
            fromFile.setBounds (top.removeFromLeft (130));
            r.removeFromTop (6);
            auto bottom = r.removeFromBottom (26);
            playButton.setBounds (bottom.removeFromLeft (50)); bottom.removeFromLeft (4);
            stopButton.setBounds (bottom.removeFromLeft (50)); bottom.removeFromLeft (8);
            passes.setBounds (bottom.removeFromLeft (84)); bottom.removeFromLeft (4);
            toArrangement.setBounds (bottom.removeFromLeft (120)); bottom.removeFromLeft (4);
            toLauncher.setBounds (bottom.removeFromLeft (110));
            r.removeFromBottom (6);
            auto edits = r.removeFromBottom (24);
            renameButton.setBounds (edits.removeFromLeft (70)); edits.removeFromLeft (4);
            deleteButton.setBounds (edits.removeFromLeft (70));
            r.removeFromBottom (6);
            list.setBounds (r);
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

    private:
        Hooks hooks;
        juce::ListBox list;
        juce::ComboBox passes;
        juce::TextButton fromClip { "New Idea from Selected Clip" }, fromFile { "Add Audio Loop..." }, playButton { "Play" }, stopButton { "Stop" },
                         toArrangement { "To Arrangement" }, toLauncher { "To Launcher" }, renameButton { "Rename" }, deleteButton { "Delete" };
        size_t lastCount = 0;

        void refresh (int select)
        {
            list.updateContent();
            if (select >= 0) list.selectRow (select);
            repaint();
        }

        void renameSelected()
        {
            auto* e = hooks.edit();
            const int i = list.getSelectedRow();
            if (e == nullptr || i < 0) return;
            auto* aw = new juce::AlertWindow ("Rename Idea", {}, juce::MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("name", sketch::ideas (*e)[(size_t) i].name);
            aw->addButton ("Rename", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([this, aw, i] (int r)
            {
                if (auto* ed = hooks.edit(); ed != nullptr && r == 1)
                {
                    ed->getUndoManager().beginNewTransaction ("Rename Idea");
                    sketch::rename (*ed, i, aw->getTextEditorContents ("name"));
                    refresh (i);
                }
            }), true);
        }

        void deleteSelected()
        {
            auto* e = hooks.edit();
            const int i = list.getSelectedRow();
            if (e == nullptr || i < 0) return;
            e->getUndoManager().beginNewTransaction ("Delete Idea");
            sketch::remove (*e, i, &e->getUndoManager());
            refresh (std::min (i, numIdeas() - 1));
        }

        int getNumRows() override { return numIdeas(); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            auto* e = hooks.edit();
            if (e == nullptr) return;
            const auto all = sketch::ideas (*e);
            if (row < 0 || row >= (int) all.size()) return;
            if (selected) g.fillAll (colours::panel.brighter (0.25f));
            const bool playing = sketch::playingIdea (*e) == row;
            g.setColour (playing ? juce::Colour (0xff3fa35b) : colours::text);
            g.setFont (juce::FontOptions (13.0f));
            const auto& i = all[(size_t) row];
            g.drawText ((playing ? juce::String::fromUTF8 ("\xe2\x96\xb6 ") : juce::String ("   ")) + i.name, 6, 0, w - 140, h, juce::Justification::centredLeft);
            g.setColour (colours::textDim);
            g.drawText (juce::String (i.midi ? "MIDI" : "Audio") + ", " + juce::String (i.bars, 0) + (i.bars == 1 ? " bar" : " bars"), w - 134, 0, 128, h,
                        juce::Justification::centredRight);
        }

        void timerCallback() override
        {
            const auto n = (size_t) numIdeas();
            if (n != lastCount) { lastCount = n; list.updateContent(); }
            list.repaint();
        }
    };
}
