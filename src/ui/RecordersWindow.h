#pragma once

#include <JuceHeader.h>
#include "ui/Theme.h"
#include "rec/Recorders.h"
#include "testing/RobotOptions.h"

/*  Record > Recorders...: the list of recorders (rec/Recorders.h), each on a row of its own:
    on, name, inputs, format, DSD rate and source, one file per input or one multichannel file,
    whether it starts and stops with Record, and its folder. Under each row, whether it can record
    with the interface as it is now, or why not. Run Now starts (and stops) the recorders that are
    on without the transport. The list belongs to the Mac (its drives), not to a session. */

namespace tonkori::ui
{
    class RecordersPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<std::vector<rec::Spec>()> load;
            std::function<void (const std::vector<rec::Spec>&)> save;
            std::function<bool()> isRunning;
            std::function<void()> runNow;                       // starts the recorders that are on, or stops them
            std::function<juce::String()> status;               // what is recording, what the last pass made, what went wrong
            std::function<std::pair<double, int>()> device;     // the interface's rate and open inputs
            std::function<juce::File()> defaultFolder;
            std::function<void()> importLastPass, revealLastPass;
        };

        explicit RecordersPanel (Host h) : host (std::move (h))
        {
            specs = host.load ? host.load() : std::vector<rec::Spec> {};
            addAndMakeVisible (viewport);
            viewport.setViewedComponent (&list, false);
            viewport.setScrollBarsShown (true, false);
            for (auto* b : { &add, &run, &reveal, &import }) addAndMakeVisible (b);
            addAndMakeVisible (statusLabel);
            statusLabel.setColour (juce::Label::textColourId, colours::textDim);
            statusLabel.setJustificationType (juce::Justification::centredLeft);
            add.onClick = [this]
            {
                rec::Spec s;
                s.name = "Recorder " + juce::String ((int) specs.size() + 1);
                s.folder = host.defaultFolder ? host.defaultFolder().getChildFile (s.name) : juce::File();
                const auto dev = host.device ? host.device() : std::pair<double, int> { 48000.0, 2 };
                s.inputs = rec::Spec::parseInputs ("1-" + juce::String (juce::jmax (1, dev.second)));
                specs.push_back (s);
                changed (true);
            };
            run.onClick = [this] { if (host.runNow) host.runNow(); refresh(); };
            reveal.onClick = [this] { if (host.revealLastPass) host.revealLastPass(); };
            import.onClick = [this] { if (host.importLastPass) host.importLastPass(); };
            rebuild();
            setSize (1080, 360);
            startTimerHz (4);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto bottom = r.removeFromBottom (32);
            add.setBounds (bottom.removeFromLeft (120));
            bottom.removeFromLeft (8);
            run.setBounds (bottom.removeFromLeft (110));
            bottom.removeFromLeft (8);
            import.setBounds (bottom.removeFromRight (200));
            bottom.removeFromRight (8);
            reveal.setBounds (bottom.removeFromRight (150));
            bottom.removeFromRight (8);
            statusLabel.setBounds (bottom);
            r.removeFromBottom (8);
            header = r.removeFromTop (22);
            viewport.setBounds (r);
            list.setBounds (0, 0, juce::jmax (r.getWidth() - 12, 1040), juce::jmax (1, (int) rows.size() * rowHeight));
            for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, (int) i * rowHeight, list.getWidth(), rowHeight);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            g.setColour (colours::textFaint);
            g.setFont (juce::FontOptions (12.0f));
            int x = header.getX();
            for (auto& [label, w] : columns())
            {
                g.drawText (label, x, header.getY(), w, header.getHeight(), juce::Justification::centredLeft);
                x += w + gap;
            }
            if (rows.empty())
            {
                g.setColour (colours::textDim);
                g.drawFittedText ("No recorders yet. Add Recorder makes one: its inputs, its folder (a drive of its own), its format. "
                                  "Recorders set to go with Record start and stop with the transport's Record, all on the same sample.",
                                  viewport.getBounds().reduced (20), juce::Justification::centred, 3);
            }
        }

    private:
        static constexpr int rowHeight = 56, gap = 6;
        static std::vector<std::pair<juce::String, int>> columns()
        {
            return { { "On", 34 }, { "Name", 120 }, { "Inputs", 84 }, { "Format", 140 }, { "DSD", 150 }, { "Files", 150 }, { "With Record", 92 }, { "Folder", 200 }, { "", 26 } };
        }

        struct Row : public juce::Component
        {
            Row (RecordersPanel& p, int i) : panel (p), index (i)
            {
                const auto& s = panel.specs[(size_t) index];
                for (auto* c : std::initializer_list<juce::Component*> { &on, &name, &inputs, &format, &dsdMode, &files, &follows, &folder, &remove, &note })
                    addAndMakeVisible (c);
                on.setToggleState (s.on, juce::dontSendNotification);
                on.setTooltip ("Records when Record starts (or Run Now) while this is on");
                name.setText (s.name, false);
                inputs.setText (s.inputs.isEmpty() ? juce::String() : s.inputsText().fromFirstOccurrenceOf (" ", false, false), false);
                inputs.setTooltip ("The interface's inputs, as 1-8, 11, 13-14");
                format.addItemList (rec::formatNames(), 1);
                format.setSelectedItemIndex ((int) s.format, juce::dontSendNotification);
                for (int m : { 1, 2, 4 })
                {
                    dsdMode.addItem ("DSD" + juce::String (64 * m) + " from PCM", m * 10 + 1);
                    dsdMode.addItem ("DSD" + juce::String (64 * m) + " from DoP", m * 10 + 2);
                }
                dsdMode.setSelectedId (s.dsdMultiple * 10 + (s.dsdFrom == rec::DsdFrom::pcm ? 1 : 2), juce::dontSendNotification);
                dsdMode.setTooltip ("From PCM: the inputs are modulated to DSD as they record (the interface at 44.1, 88.2, 176.4 or 352.8 kHz). "
                                    "From DoP: a DSD converter's own bits, untouched (the interface at 176.4, 352.8 or 705.6 kHz)");
                files.addItem ("A file per input", 1);
                files.addItem ("One multichannel file", 2);
                files.setSelectedId (s.filePerInput ? 1 : 2, juce::dontSendNotification);
                follows.setButtonText ("With Record");
                follows.setToggleState (s.followsRecord, juce::dontSendNotification);
                folder.setButtonText (s.folder == juce::File() ? juce::String ("Choose Folder...") : s.folder.getFullPathName());
                folder.setTooltip (s.folder.getFullPathName());
                remove.setButtonText ("x");
                remove.setTooltip ("Remove this recorder");
                note.setFont (juce::FontOptions (12.0f));

                on.onClick = [this] { edit ([this] (rec::Spec& s) { s.on = on.getToggleState(); }); };
                follows.onClick = [this] { edit ([this] (rec::Spec& s) { s.followsRecord = follows.getToggleState(); }); };
                name.onFocusLost = name.onReturnKey = [this] { edit ([this] (rec::Spec& s) { if (name.getText().trim().isNotEmpty()) s.name = name.getText().trim().substring (0, 40); }); };
                inputs.onFocusLost = inputs.onReturnKey = [this] { edit ([this] (rec::Spec& s) { s.inputs = rec::Spec::parseInputs (inputs.getText()); }); };
                format.onChange = [this] { edit ([this] (rec::Spec& s) { s.format = (rec::Format) juce::jlimit (0, 3, format.getSelectedItemIndex()); }); };
                dsdMode.onChange = [this] { edit ([this] (rec::Spec& s) { const int id = dsdMode.getSelectedId(); s.dsdMultiple = juce::jlimit (1, 4, id / 10); s.dsdFrom = id % 10 == 2 ? rec::DsdFrom::dop : rec::DsdFrom::pcm; }); };
                files.onChange = [this] { edit ([this] (rec::Spec& s) { s.filePerInput = files.getSelectedId() == 1; }); };
                remove.onClick = [this] { auto& p = panel; const int i = index; juce::MessageManager::callAsync ([&p, i, safe = juce::Component::SafePointer<RecordersPanel> (&p)]
                                          { if (safe != nullptr && i < (int) p.specs.size()) { p.specs.erase (p.specs.begin() + i); p.changed (true); } }); };
                folder.onClick = [this]
                {
                    const auto start = panel.specs[(size_t) index].folder;
                    chooser = std::make_shared<juce::FileChooser> ("Folder for " + panel.specs[(size_t) index].name, start, juce::String(), ! tonkori::testing::robotActive());
                    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
                    {
                        const auto f = fc.getResult();
                        if (f == juce::File()) return;
                        edit ([f] (rec::Spec& s) { s.folder = f; });
                        folder.setButtonText (f.getFullPathName());
                        folder.setTooltip (f.getFullPathName());
                    });
                };
                updateEnablement();
            }

            void edit (const std::function<void (rec::Spec&)>& fn)
            {
                if (index >= (int) panel.specs.size()) return;
                fn (panel.specs[(size_t) index]);
                updateEnablement();
                panel.changed (false);
            }

            void updateEnablement()
            {
                const auto& s = panel.specs[(size_t) index];
                dsdMode.setEnabled (s.isDsd());
                const auto dev = panel.host.device ? panel.host.device() : std::pair<double, int> { 0.0, 0 };
                const auto why = s.check (dev.first, dev.second);
                note.setText (! s.on ? juce::String ("Off") : why.isEmpty() ? "Ready: " + s.describe() : why.fromFirstOccurrenceOf (": ", false, false), juce::dontSendNotification);
                note.setColour (juce::Label::textColourId, ! s.on ? colours::textFaint : why.isEmpty() ? colours::play : colours::warn);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (0, 4);
                auto top = r.removeFromTop (26);
                juce::Component* cs[] { &on, &name, &inputs, &format, &dsdMode, &files, &follows, &folder, &remove };
                int i = 0;
                for (auto& [label, w] : columns())
                {
                    cs[i++]->setBounds (top.removeFromLeft (w));
                    top.removeFromLeft (gap);
                }
                note.setBounds (r.withTrimmedLeft (columns()[0].second + gap));
            }

            void paint (juce::Graphics& g) override
            {
                g.setColour (colours::line);
                g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
            }

            RecordersPanel& panel;
            int index;
            juce::ToggleButton on, follows;
            juce::TextEditor name, inputs;
            juce::ComboBox format, dsdMode, files;
            juce::TextButton folder, remove;
            juce::Label note;
            std::shared_ptr<juce::FileChooser> chooser;
        };

        Host host;
        std::vector<rec::Spec> specs;
        std::vector<std::unique_ptr<Row>> rows;
        juce::Viewport viewport;
        juce::Component list;
        juce::TextButton add { "Add Recorder" }, run { "Run Now" }, reveal { "Show in Finder" }, import { "Import Last Pass as Tracks" };
        juce::Label statusLabel;
        juce::Rectangle<int> header;

        void changed (bool structure)
        {
            if (host.save) host.save (specs);
            if (structure) rebuild();
        }

        void rebuild()
        {
            rows.clear();
            for (int i = 0; i < (int) specs.size(); ++i)
            {
                rows.push_back (std::make_unique<Row> (*this, i));
                list.addAndMakeVisible (*rows.back());
            }
            resized();
            repaint();
        }

        void refresh()
        {
            const bool running = host.isRunning && host.isRunning();
            run.setButtonText (running ? "Stop" : "Run Now");
            run.setColour (juce::TextButton::textColourOffId, running ? colours::record : colours::text);
            statusLabel.setText (host.status ? host.status() : juce::String(), juce::dontSendNotification);
            for (auto& r : rows) r->updateEnablement();
        }

        void timerCallback() override   { refresh(); }
    };
}
