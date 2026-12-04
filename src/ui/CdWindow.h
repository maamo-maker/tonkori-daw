#pragma once

#include "ViewState.h"
#include "Theme.h"
#include "../model/CdLayout.h"
#include "../engine/Dither.h"
#include "../fx/FxCore.h"

/*  CD / DDP window (Window > CD / DDP): the disc's PQ code as a table (Pyramix's CD view).
    Disc data and CD-Text at the top, one row per track (start, pause, indexes, ISRC, flags,
    CD-Text, all editable), the Red Book check underneath, and the delivery buttons: DDP,
    WAV + cue, CD-R, and DDP import / verification. Every change is undoable and moves the
    markers in the CD strip. */

namespace tonkori::ui
{
    class CdWindowContent : public juce::Component,
                            private juce::ValueTree::Listener,
                            private juce::AsyncUpdater,
                            private juce::Timer,
                            private juce::TableListBoxModel
    {
    public:
        CdWindowContent (te::Edit& e, ViewState& v) : edit (e), vs (v)
        {
            edit.state.addListener (this);

            auto discField = [this] (juce::TextEditor& ed, const juce::String& hint, std::function<void (const juce::String&)> commit)
            {
                ed.setTextToShowWhenEmpty (hint, colours::textFaint);
                ed.setFont (font (13.0f));
                ed.onReturnKey = [this, &ed, commit] { commit (ed.getText()); unfocusAllComponents(); };
                ed.onFocusLost = [&ed, commit] { commit (ed.getText()); };
                ed.onEscapeKey = [this] { refresh(); unfocusAllComponents(); };
                addAndMakeVisible (ed);
            };
            discField (upc, "UPC / EAN (12 or 13 digits)", [this] (const juce::String& s) { setRoot (tonkori::cdlayout::ids::upc, s.trim()); });
            discField (masterId, "Master ID (for the plant; not on the disc)", [this] (const juce::String& s) { setRoot (tonkori::cdlayout::ids::masterId, s.trim()); });
            for (int f = 0; f < tonkori::cd::numFields; ++f)
                discField (discText[(size_t) f], "Disc " + tonkori::cd::fieldNames()[f].toLowerCase(),
                           [this, f] (const juce::String& s) { setRoot (tonkori::cdlayout::ids::text (f), s.trim()); });

            cdText.setButtonText ("Write CD-Text");
            cdText.onClick = [this]
            {
                auto r = tonkori::cdlayout::getOrCreate (edit);
                if ((bool) r.getProperty (tonkori::cdlayout::ids::cdText, true) == cdText.getToggleState()) return;
                edit.getUndoManager().beginNewTransaction ("CD-Text on/off");
                r.setProperty (tonkori::cdlayout::ids::cdText, cdText.getToggleState(), &edit.getUndoManager());
            };
            addAndMakeVisible (cdText);
            for (auto* l : { &summary, &ditherLabel, &ditherNote }) { l->setFont (font (12.5f)); addAndMakeVisible (*l); }
            summary.setJustificationType (juce::Justification::centredRight);
            ditherLabel.setText ("16-bit dither", juce::dontSendNotification);
            ditherNote.setColour (juce::Label::textColourId, colours::textDim);

            // the track table
            table.setModel (this);
            table.setRowHeight (24);
            table.setMultipleSelectionEnabled (false);
            table.setColour (juce::ListBox::backgroundColourId, colours::lane);
            auto& h = table.getHeader();
            const int flags = juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable;
            h.addColumn ("#", colNum, 34, 30, 50, flags);
            h.addColumn ("Start", colStart, 82, 70, 120, flags);
            h.addColumn ("Pause", colPause, 70, 56, 110, flags);
            h.addColumn ("Length", colLength, 76, 60, 110, flags);
            h.addColumn ("Session time", colSession, 104, 70, 160, flags);
            h.addColumn ("Indexes 02+", colIndexes, 128, 60, 400, flags);
            h.addColumn ("ISRC", colIsrc, 118, 90, 160, flags);
            h.addColumn ("PRE", colPre, 40, 36, 60, flags);
            h.addColumn ("DCP", colDcp, 40, 36, 60, flags);
            h.addColumn ("SCMS", colScms, 48, 40, 60, flags);
            for (int f = 0; f < tonkori::cd::numFields; ++f)
                h.addColumn (tonkori::cd::fieldNames()[f], colText + f, f == 0 ? 190 : 140, 60, 600, f < 3 ? flags : (flags & ~juce::TableHeaderComponent::visible));
            h.setStretchToFitActive (false);
            h.setColour (juce::TableHeaderComponent::backgroundColourId, colours::panelHi);
            h.setColour (juce::TableHeaderComponent::textColourId, colours::text);
            h.setColour (juce::TableHeaderComponent::outlineColourId, colours::line);
            h.setColour (juce::TableHeaderComponent::highlightColourId, colours::accent.withAlpha (0.3f));
            table.setColour (juce::ListBox::outlineColourId, colours::line);
            table.setOutlineThickness (1);
            addAndMakeVisible (table);
            addAndMakeVisible (issuesView);
            issuesView.setViewedComponent (&issues, false);
            issuesView.setScrollBarsShown (true, false);

            auto button = [this] (juce::TextButton& b, const juce::String& text, std::function<void()> fn, const juce::String& tip = {})
            {
                b.setButtonText (text);
                b.onClick = std::move (fn);
                b.setTooltip (tip);
                addAndMakeVisible (b);
            };
            namespace cl = tonkori::cdlayout;
            button (addTrack, "Add track at insert marker", [this]
            {
                const auto d = cl::read (edit);
                const double t = vs.insertMarker.inSeconds();
                edit.getUndoManager().beginNewTransaction ("Add CD track");
                cl::addTrack (edit, t, d.tracks.empty() || t < d.tracks.front().start ? cl::firstPregap : 0.0);
                if (onShowStrip) onShowStrip();
            });
            button (fromMarkers, "Tracks from markers", [this]
            {
                if (edit.getMarkerManager().getMarkers().isEmpty()) { flash ("The session has no markers."); return; }
                if (! confirmReplace()) return;
                edit.getUndoManager().beginNewTransaction ("CD tracks from markers");
                const int k = cl::tracksFromMarkers (edit);
                flash (juce::String (k) + (k == 1 ? " track" : " tracks") + " placed at the markers (names become titles).");
                if (onShowStrip) onShowStrip();
            }, "One CD track per marker; marker names become CD-Text titles");
            button (fromClips, "Tracks from clips", [this]
            {
                if (! confirmReplace()) return;
                auto selected = vs.selection.getItemsOfType<te::Track>();
                edit.getUndoManager().beginNewTransaction ("CD tracks from clips");
                const int n = cl::tracksFromClips (edit, selected.isEmpty() ? te::getAllTracks (edit) : selected);
                flash (juce::String (n) + (n == 1 ? " track" : " tracks") + " from the clips on " + (selected.isEmpty() ? juce::String ("all tracks") : juce::String ("the selected tracks"))
                       + ": each starts 0.2 s before its audio, the silence before it is its pause.");
                if (onShowStrip) onShowStrip();
            }, "One CD track per song (clips less than 0.5 s apart belong together), on the selected tracks or all");
            button (removeTrack, "Remove track", [this]
            {
                const auto d = cl::read (edit);
                const int row = table.getSelectedRow();
                if (row < 0 || row >= (int) d.tracks.size()) { flash ("Select a track first."); return; }
                edit.getUndoManager().beginNewTransaction ("Remove CD track");
                cl::removeTrack (edit, d.tracks[(size_t) row].state);
            });
            button (removeAll, "Remove all", [this]
            {
                if (! cl::read (edit).exists()) return;
                if (! juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Remove the CD layout",
                                                          "Remove every CD track, index and the disc data? (Edit > Undo brings them back.)", "Remove", "Cancel", this))
                    return;
                edit.getUndoManager().beginNewTransaction ("Remove CD layout");
                cl::clear (edit);
            });
            button (locate, "Locate", [this] { locateRow (table.getSelectedRow()); }, "Move the insert marker to the selected track's start (double-click a row does the same)");
            button (exportDdp, "Export DDP...", [this] { if (onExportDdp) onExportDdp(); },
                    "DDP 2.00 fileset for the replication plant: image, PQ, CD-Text, MD5 and CRC-32 checksums, PQ sheet; read back and verified");
            button (exportWav, "Export WAV + cue...", [this] { if (onExportWav) onExportWav(); }, "One 16-bit 44.1 kHz WAV of the whole disc with a cue sheet (for other burning software)");
            button (burnCd, "Burn CD-R...", [this] { if (onBurn) onBurn(); }, "Disc-at-once with pregaps, indexes, ISRC, UPC and CD-Text (macOS)");
            button (importDdp, "Import DDP...", [this] { if (onImportDdp) onImportDdp(); }, "Open a DDP fileset: verify it, place its audio on a new track and load its PQ code");
            button (verifyDdp, "Verify DDP...", [this] { if (onVerifyDdp) onVerifyDdp(); }, "Check a DDP fileset's checksums and PQ code without importing it");
            exportDdp.setColour (juce::TextButton::buttonColourId, colours::accent);
            exportDdp.setColour (juce::TextButton::textColourOffId, colours::onFill (colours::accent));

            for (auto& n : ditherChoices()) dither.addItem (n, dither.getNumItems() + 1);
            dither.onChange = [this]
            {
                auto r = tonkori::cdlayout::getOrCreate (edit);
                r.setProperty ("dither", dither.getSelectedItemIndex(), nullptr);     // a setting, not an undo step
                updateDitherNote();
            };
            addAndMakeVisible (dither);
            addAndMakeVisible (message);
            message.setColour (juce::Label::textColourId, colours::textDim);
            message.setFont (font (12.0f));

            refresh();
            startTimer (1000);
            setSize (1180, 720);        // last: the layout measures the buttons' text
        }

        ~CdWindowContent() override
        {
            edit.state.removeListener (this);
        }

        std::function<void()> onExportDdp, onExportWav, onBurn, onImportDdp, onVerifyDdp, onShowStrip;

        /** Selects a track's row (from the CD strip). */
        void showTrack (int i)
        {
            refresh();
            if (i >= 0 && i < table.getNumRows())
            {
                table.selectRow (i);
                table.scrollToEnsureRowIsOnscreen (i);
            }
        }

        static juce::StringArray ditherChoices()
        {
            return { "TPDF flat", "Noise-shaped: gentle", "Noise-shaped: moderate", "Noise-shaped: strong", "None: the master is already 16-bit" };
        }

        static dither::Shape shapeFor (int choice)
        {
            switch (choice)
            {
                case 1: return dither::Shape::gentle;
                case 2: return dither::Shape::moderate;
                case 3: return dither::Shape::strong;
                case 4: return dither::Shape::none;
                default: return dither::Shape::flat;
            }
        }

        dither::Shape ditherShape() const { return shapeFor (dither.getSelectedItemIndex()); }

        /** True when the master chain ends in an active Tonkori Redither set to 16 bits. */
        static bool masterRedithers16 (te::Edit& e)
        {
            auto plugins = e.getMasterPluginList().getPlugins();
            for (int i = plugins.size(); --i >= 0;)
            {
                auto* p = plugins.getUnchecked (i).get();
                if (! p->isEnabled()) continue;
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p))
                    if (auto* tk = tonkori::fx::asTonkori (ext->getAudioPluginInstance()))
                        return tk->info.id == "util.redither" && tk->raw ("bypass") < 0.5f && (int) tk->raw ("bits") == 3;
                return false;        // the last active plug-in isn't a Redither
            }
            return false;
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::textDim);
            g.setFont (font (11.0f, true));
            g.drawText ("DISC", 14, 8, 200, 14, juce::Justification::centredLeft);
            g.drawText ("TRACKS", 14, tracksTop - 18, 200, 14, juce::Justification::centredLeft);
            g.drawText ("RED BOOK CHECK", 14, issuesView.getY() - 18, 300, 14, juce::Justification::centredLeft);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            r.removeFromTop (16);
            auto row1 = r.removeFromTop (28);
            upc.setBounds (row1.removeFromLeft (190));
            row1.removeFromLeft (8);
            masterId.setBounds (row1.removeFromLeft (300));
            row1.removeFromLeft (12);
            cdText.setBounds (row1.removeFromLeft (130));
            summary.setBounds (row1);
            r.removeFromTop (6);
            for (int line = 0; line < 2; ++line)
            {
                auto row = r.removeFromTop (28);
                const int w = (row.getWidth() - 16) / 3;
                for (int k = 0; k < 3; ++k)
                {
                    discText[(size_t) (line * 3 + k)].setBounds (row.removeFromLeft (w));
                    row.removeFromLeft (8);
                }
                r.removeFromTop (6);
            }
            r.removeFromTop (4);
            auto tools = r.removeFromTop (28);
            for (auto* b : { &addTrack, &fromMarkers, &fromClips, &removeTrack, &removeAll, &locate })
            {
                b->setBounds (tools.removeFromLeft (textWidth (*b)));
                tools.removeFromLeft (6);
            }
            r.removeFromTop (24);
            tracksTop = r.getY();

            auto bottom = r.removeFromBottom (34);
            exportDdp.setBounds (bottom.removeFromRight (130));
            bottom.removeFromRight (6);
            for (auto* b : { &burnCd, &exportWav, &verifyDdp, &importDdp })
            {
                b->setBounds (bottom.removeFromRight (textWidth (*b)));
                bottom.removeFromRight (6);
            }
            ditherLabel.setBounds (bottom.removeFromLeft (86));
            dither.setBounds (bottom.removeFromLeft (250).reduced (0, 3));
            bottom.removeFromLeft (8);
            ditherNote.setBounds (bottom);
            r.removeFromBottom (6);
            message.setBounds (r.removeFromBottom (20));
            r.removeFromBottom (4);
            issuesView.setBounds (r.removeFromBottom (112));
            r.removeFromBottom (24);
            table.setBounds (r);
            issues.setSize (issuesView.getMaximumVisibleWidth(), juce::jmax (issuesView.getHeight(), issues.preferredHeight()));
        }

        void flash (const juce::String& s) { message.setText (s, juce::dontSendNotification); }

        static int textWidth (const juce::TextButton& b)
        {
            return (int) std::ceil (juce::GlyphArrangement::getStringWidth (font (14.0f), b.getButtonText())) + 32;
        }

    private:
        te::Edit& edit;
        ViewState& vs;
        tonkori::cdlayout::Data data;
        tonkori::cdlayout::Mapped mapped;
        std::vector<tonkori::cd::Issue> problems;
        double lastSessionEnd = -1;
        int tracksTop = 200;

        juce::TextEditor upc, masterId;
        std::array<juce::TextEditor, tonkori::cd::numFields> discText;
        juce::ToggleButton cdText;
        juce::Label summary, ditherLabel, ditherNote, message;
        juce::TableListBox table;
        juce::TextButton addTrack, fromMarkers, fromClips, removeTrack, removeAll, locate, exportDdp, exportWav, burnCd, importDdp, verifyDdp;
        juce::ComboBox dither;

        enum Columns { colNum = 1, colStart, colPause, colLength, colSession, colIndexes, colIsrc, colPre, colDcp, colScms, colText };

        //==============================================================================
        struct IssueList : public juce::Component
        {
            std::vector<tonkori::cd::Issue> items;
            bool empty = true;
            int preferredHeight() const { return juce::jmax (20, (int) juce::jmax ((size_t) 1, items.size()) * 20 + 4); }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (colours::lane);
                g.setFont (font (12.5f));
                if (empty)
                {
                    g.setColour (colours::textDim);
                    g.drawText ("Place CD tracks to check the disc.", 10, 2, getWidth() - 20, 20, juce::Justification::centredLeft);
                    return;
                }
                if (items.empty())
                {
                    g.setColour (colours::play);
                    g.drawText ("No problems: the disc meets the Red Book, ready for DDP and CD-R.", 10, 2, getWidth() - 20, 20, juce::Justification::centredLeft);
                    return;
                }
                int y = 2;
                for (auto& i : items)
                {
                    const bool err = i.level == tonkori::cd::Issue::error;
                    g.setColour (err ? colours::record : colours::warn);
                    g.fillEllipse (10.0f, (float) y + 6.0f, 8.0f, 8.0f);
                    g.setColour (colours::text);
                    g.drawText ((i.track > 0 ? "Track " + juce::String (i.track) + ": " : juce::String()) + i.message,
                                26, y, getWidth() - 36, 20, juce::Justification::centredLeft, true);
                    y += 20;
                }
            }
        } issues;
        juce::Viewport issuesView;

        //==============================================================================
        bool confirmReplace()
        {
            if (tonkori::cdlayout::read (edit).tracks.empty()) return true;
            return juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace the CD tracks",
                                                       "This replaces the current CD tracks (disc data and CD-Text of the disc are kept). Edit > Undo brings them back.",
                                                       "Replace", "Cancel", this);
        }

        void setRoot (const juce::Identifier& id, const juce::String& value)
        {
            auto r = tonkori::cdlayout::find (edit);
            if (r.getProperty (id).toString() == value) return;
            r = tonkori::cdlayout::getOrCreate (edit);
            edit.getUndoManager().beginNewTransaction ("Edit CD disc data");
            if (value.isEmpty()) r.removeProperty (id, &edit.getUndoManager());
            else r.setProperty (id, value, &edit.getUndoManager());
        }

        void locateRow (int row)
        {
            if (row < 0 || row >= (int) data.tracks.size()) return;
            vs.insertMarker = te::TimePosition::fromSeconds (data.tracks[(size_t) row].start);
            if (! edit.getTransport().isPlaying()) edit.getTransport().setPosition (vs.insertMarker);
            vs.changed();
        }

        void updateDitherNote()
        {
            const bool redithered = masterRedithers16 (edit);
            const double rate = vs.sampleRate();
            juce::String note;
            if (std::abs (rate - 44100.0) > 1.0) note << "Session at " << juce::String (rate / 1000.0, 1) << " kHz: converted to 44.1 kHz (140 dB SRC), then dithered. ";
            if (redithered && std::abs (rate - 44100.0) <= 1.0) note << "The master ends in a 16-bit Redither: choose None.";
            else if (redithered) note << "Remove the master's Redither: the conversion needs the dither after it.";
            else if (dither.getSelectedItemIndex() == 4) note << "Only right if the master is already 16-bit.";
            ditherNote.setText (note, juce::dontSendNotification);
        }

        void refresh()
        {
            namespace cl = tonkori::cdlayout;
            data = cl::read (edit);
            mapped = cl::map (edit, data);
            lastSessionEnd = cl::sessionEnd (edit);
            problems = data.tracks.empty() ? std::vector<tonkori::cd::Issue>() : tonkori::cd::validate (mapped.disc, data.cdText);

            auto setIfIdle = [] (juce::TextEditor& ed, const juce::String& s) { if (! ed.hasKeyboardFocus (true) && ed.getText() != s) ed.setText (s, false); };
            setIfIdle (upc, data.upc);
            setIfIdle (masterId, data.masterId);
            for (int f = 0; f < tonkori::cd::numFields; ++f) setIfIdle (discText[(size_t) f], data.text[(size_t) f]);
            cdText.setToggleState (data.cdText, juce::dontSendNotification);

            int choice = data.state.isValid() && data.state.hasProperty ("dither") ? (int) data.state.getProperty ("dither")
                                                                                   : (masterRedithers16 (edit) && std::abs (vs.sampleRate() - 44100.0) <= 1.0 ? 4 : 2);
            dither.setSelectedItemIndex (juce::jlimit (0, 4, choice), juce::dontSendNotification);
            updateDitherNote();

            if (data.tracks.empty()) summary.setText ("No CD tracks yet", juce::dontSendNotification);
            else
            {
                const auto len = mapped.disc.leadOut;
                juce::String s;
                s << (int) data.tracks.size() << (data.tracks.size() == 1 ? " track" : " tracks") << ",  " << tonkori::cd::msf (len) << " to the lead-out,  ";
                s << (len <= 74 * 60 * 75 ? "fits 74 and 80-minute discs" : len <= 80 * 60 * 75 ? "needs an 80-minute disc" : "too long for a CD-R");
                summary.setText (s, juce::dontSendNotification);
            }
            issues.empty = data.tracks.empty();
            issues.items = problems;
            issues.setSize (juce::jmax (100, issuesView.getMaximumVisibleWidth()), juce::jmax (issuesView.getHeight(), issues.preferredHeight()));
            issues.repaint();
            table.updateContent();
            table.repaint();
            exportDdp.setEnabled (! data.tracks.empty());
            exportWav.setEnabled (! data.tracks.empty());
            burnCd.setEnabled (! data.tracks.empty());
        }

        // ValueTree listener: anything under TKCD
        static bool concernsCd (const juce::ValueTree& t)
        {
            return t.hasType (tonkori::cdlayout::ids::root) || t.getParent().hasType (tonkori::cdlayout::ids::root);
        }
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override { if (concernsCd (t)) triggerAsyncUpdate(); }
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override { if (concernsCd (p) || c.hasType (tonkori::cdlayout::ids::root)) triggerAsyncUpdate(); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree& c, int) override { if (concernsCd (p) || c.hasType (tonkori::cdlayout::ids::root)) triggerAsyncUpdate(); }
        void handleAsyncUpdate() override { refresh(); }
        void timerCallback() override
        {
            if (std::abs (tonkori::cdlayout::sessionEnd (edit) - lastSessionEnd) > 1e-6 && ! data.end) refresh();
        }

        //==============================================================================
        // Table
        int getNumRows() override { return (int) data.tracks.size(); }

        bool rowHasError (int row) const
        {
            for (auto& i : problems) if (i.track == row + 1 && i.level == tonkori::cd::Issue::error) return true;
            return false;
        }

        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            g.fillAll (selected ? colours::selection : (row % 2 == 0 ? colours::lane : colours::laneAlt));
            if (rowHasError (row))
            {
                g.setColour (colours::record.withAlpha (0.14f));
                g.fillAll();
            }
        }

        juce::String cellText (int row, int col) const
        {
            if (row < 0 || row >= (int) data.tracks.size()) return {};
            const auto& t = data.tracks[(size_t) row];
            const auto& c = mapped.disc.tracks[(size_t) row];
            switch (col)
            {
                case colNum:     return juce::String (row + 1).paddedLeft ('0', 2);
                case colStart:   return tonkori::cd::msf (c.start());
                case colPause:   return row == 0 || t.pregap > 0 ? tonkori::cd::msf (c.start() - c.first()) : juce::String ("-");
                case colLength:  return tonkori::cd::msf (mapped.disc.trackLength ((size_t) row));
                case colSession: return vs.format (te::TimePosition::fromSeconds (t.start));
                case colIndexes:
                {
                    juce::StringArray a;
                    for (size_t k = 1; k < c.indexes.size(); ++k) a.add (tonkori::cd::msf (c.indexes[k]));
                    return a.joinIntoString (", ");
                }
                case colIsrc:    return t.isrc;
                default: break;
            }
            if (col >= colText && col < colText + tonkori::cd::numFields) return t.text[(size_t) (col - colText)];
            return {};
        }

        void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
        {
            g.setColour (col == colNum ? colours::textDim : colours::text);
            g.setFont (col == colNum || col == colLength || col == colSession ? mono (12.5f) : font (12.5f));
            g.drawText (cellText (row, col), 6, 0, w - 10, h, juce::Justification::centredLeft, true);
        }

        void cellDoubleClicked (int row, int col, const juce::MouseEvent&) override
        {
            if (col == colNum || col == colLength || col == colSession) locateRow (row);
        }

        struct EditCell : public juce::Label
        {
            EditCell (CdWindowContent& o) : owner (o)
            {
                setEditable (false, true, false);
                setFont (tonkori::ui::font (12.5f));
                setColour (juce::Label::textColourId, colours::text);
                onTextChange = [this] { owner.commitCell (row, col, getText()); };
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                owner.table.selectRowsBasedOnModifierKeys (row, e.mods, false);
                juce::Label::mouseDown (e);
            }
            CdWindowContent& owner;
            int row = 0, col = 0;
        };

        struct FlagCell : public juce::Component
        {
            FlagCell (CdWindowContent& o) : owner (o)
            {
                addAndMakeVisible (box);
                box.onClick = [this] { owner.setFlag (row, col, box.getToggleState()); };
            }
            void resized() override { box.setBounds (getLocalBounds().withSizeKeepingCentre (24, 22)); }
            CdWindowContent& owner;
            juce::ToggleButton box;
            int row = 0, col = 0;
        };

        juce::Component* refreshComponentForCell (int row, int col, bool, juce::Component* existing) override
        {
            if (col == colNum || col == colLength || col == colSession) { delete existing; return nullptr; }
            if (row < 0 || row >= (int) data.tracks.size()) { delete existing; return nullptr; }
            if (col == colPre || col == colDcp || col == colScms)
            {
                auto* f = dynamic_cast<FlagCell*> (existing);
                if (f == nullptr) { delete existing; f = new FlagCell (*this); }
                f->row = row; f->col = col;
                const auto& fl = data.tracks[(size_t) row].flags;
                f->box.setToggleState (col == colPre ? fl.pre : col == colDcp ? fl.dcp : fl.scms, juce::dontSendNotification);
                f->box.setTooltip (col == colPre ? "Pre-emphasis (50/15 us): only for masters recorded with it"
                                   : col == colDcp ? "Digital copy permitted" : "SCMS: one digital copy, no copies of copies");
                return f;
            }
            auto* c = dynamic_cast<EditCell*> (existing);
            if (c == nullptr) { delete existing; c = new EditCell (*this); }
            c->row = row; c->col = col;
            c->setText (cellText (row, col), juce::dontSendNotification);
            c->setTooltip (col == colStart ? "INDEX 01 in disc time (MM:SS:FF, 75 frames a second). Track 1's start is its pregap (2 s at least)."
                           : col == colPause ? "Pause before the track (INDEX 00): MM:SS:FF or seconds; 0 for gapless"
                           : col == colIndexes ? "Further index points in disc time, separated by commas"
                           : col == colIsrc ? "ISRC: CC-XXX-YY-NNNNN (dashes optional)" : "CD-Text (ISO 8859-1)");
            return c;
        }

        static double parseDuration (const juce::String& text, bool& ok)
        {
            const auto s = text.trim();
            ok = true;
            if (s.isEmpty() || s == "-") return 0.0;
            if (s.containsChar (':')) { const int f = tonkori::cd::parseMsf (s); ok = f >= 0; return f / (double) tonkori::cd::framesPerSecond; }
            if (! s.containsOnly ("0123456789.,")) { ok = false; return 0.0; }
            return s.replaceCharacter (',', '.').getDoubleValue();
        }

        void commitCell (int row, int col, const juce::String& text)
        {
            namespace cl = tonkori::cdlayout;
            if (row < 0 || row >= (int) data.tracks.size()) return;
            auto t = data.tracks[(size_t) row];
            auto& um = edit.getUndoManager();
            um.beginNewTransaction ("Edit CD track " + juce::String (row + 1));
            const double origin = mapped.origin;
            bool ok = true;
            switch (col)
            {
                case colStart:
                {
                    const int f = tonkori::cd::parseMsf (text);
                    if (f < 0) { flash ("Start times are MM:SS:FF (frames 0-74)."); break; }
                    if (row == 0) cl::setPregap (edit, t.state, juce::jmax (cl::firstPregap, f / (double) tonkori::cd::framesPerSecond));
                    else cl::setStart (edit, t.state, cl::toTime (f, origin));
                    break;
                }
                case colPause:
                {
                    const double secs = parseDuration (text, ok);
                    if (! ok) { flash ("A pause is MM:SS:FF or seconds."); break; }
                    cl::setPregap (edit, t.state, row == 0 ? juce::jmax (cl::firstPregap, secs) : secs);
                    break;
                }
                case colIndexes:
                {
                    std::vector<double> v;
                    for (auto& s : juce::StringArray::fromTokens (text, ",; ", {}))
                    {
                        if (s.isEmpty()) continue;
                        const int f = tonkori::cd::parseMsf (s);
                        if (f < 0) { ok = false; break; }
                        v.push_back (cl::toTime (f, origin));
                    }
                    if (! ok) { flash ("Index points are MM:SS:FF disc times, separated by commas."); break; }
                    cl::setIndexes (edit, t.state, v);
                    break;
                }
                case colIsrc:
                {
                    const auto isrc = tonkori::cd::normaliseIsrc (text);
                    if (isrc.isEmpty()) t.state.removeProperty (cl::ids::isrc, &um);
                    else t.state.setProperty (cl::ids::isrc, isrc, &um);
                    break;
                }
                default:
                    if (col >= colText && col < colText + tonkori::cd::numFields) cl::setText (edit, t.state, col - colText, text.trim());
                    break;
            }
            triggerAsyncUpdate();
        }

        void setFlag (int row, int col, bool on)
        {
            namespace cl = tonkori::cdlayout;
            if (row < 0 || row >= (int) data.tracks.size()) return;
            auto st = data.tracks[(size_t) row].state;
            auto& um = edit.getUndoManager();
            um.beginNewTransaction ("CD track flags");
            if (col == colPre) st.setProperty (cl::ids::pre, on, &um);
            if (col == colDcp) { st.setProperty (cl::ids::dcp, on, &um); if (on) st.setProperty (cl::ids::scms, false, &um); }
            if (col == colScms) { st.setProperty (cl::ids::scms, on, &um); if (on) st.setProperty (cl::ids::dcp, false, &um); }
        }

        void selectedRowsChanged (int) override {}
    };
}
