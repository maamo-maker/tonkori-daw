#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../model/ContentBrowser.h"
#include "../engine/Audition.h"

/*  Window > Content Browser: the global library, a folder at a time, or every file beneath it whose name has the
    typed text. Double-click (or Insert) puts a file in the session at the insert marker, on the selected track, where
    it lies (the session refers to it); a folder opens. Audition plays a file on its own while the session plays or
    not. Library items insert as their kind says: a clip group at the insert marker, a track preset on the selected
    track, a mixer preset on every strip. */

namespace tonkori::ui
{
    class ContentBrowserPanel : public juce::Component, private juce::ListBoxModel, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<juce::File()> libraryFolder;
            std::function<void()> chooseLibraryFolder;
            std::function<void (const content::Entry&)> insert;
            std::function<juce::AudioFormatManager&()> formats;
            std::function<juce::AudioDeviceManager&()> devices;
        };

        explicit ContentBrowserPanel (Host h) : host (std::move (h))
        {
            setComponentID ("content.browser");
            path.setFont (font (12.5f));
            path.setColour (juce::Label::textColourId, colours::text);
            addAndMakeVisible (path);
            up.setButtonText ("Up");
            up.onClick = [this] { if (folder != root()) open (folder.getParentDirectory()); };
            addAndMakeVisible (up);
            choose.setButtonText ("Library Folder...");
            choose.setTooltip ("The folder the library is (Settings > Library)");
            choose.onClick = [this] { if (host.chooseLibraryFolder) host.chooseLibraryFolder(); };
            addAndMakeVisible (choose);
            search.setTextToShowWhenEmpty ("Search the library", colours::textFaint);
            search.setFont (font (13.0f));
            search.onTextChange = [this] { refresh(); };
            search.onEscapeKey = [this] { search.clear(); refresh(); };
            addAndMakeVisible (search);
            list.setModel (this);
            list.setRowHeight (24);
            list.setColour (juce::ListBox::backgroundColourId, colours::panel.darker (0.15f));
            list.setMultipleSelectionEnabled (false);
            addAndMakeVisible (list);
            insertB.setButtonText ("Insert");
            insertB.setTooltip ("At the insert marker, on the selected track (double-click does the same)");
            insertB.onClick = [this] { insertRow (list.getSelectedRow()); };
            audition.setButtonText ("Audition");
            audition.setClickingTogglesState (false);
            audition.onClick = [this] { toggleAudition (list.getSelectedRow()); };
            reveal.setButtonText ("Reveal");
            reveal.onClick = [this] { if (auto* e = entryAt (list.getSelectedRow())) e->file.revealToUser(); };
            for (auto* b : { &insertB, &audition, &reveal }) addAndMakeVisible (*b);
            open (root());
            startTimerHz (8);
            setSize (520, 560);
        }

        ~ContentBrowserPanel() override { player.reset(); }

        juce::File root() const { return host.libraryFolder ? host.libraryFolder() : library::sharedFolder(); }

        /** Shows a folder (the library or one inside it). */
        void open (const juce::File& f)
        {
            folder = f.isAChildOf (root()) || f == root() ? f : root();
            search.clear();
            refresh();
        }

        /** For the robot and the search box: the typed text. */
        void setSearch (const juce::String& t) { search.setText (t, true); refresh(); }
        void select (int row)                  { list.selectRow (row); }
        int rows() const                       { return (int) entries.size(); }
        int rowOf (const juce::String& name) const
        {
            for (size_t i = 0; i < entries.size(); ++i) if (entries[i].name == name) return (int) i;
            return -1;
        }
        void insertRow (int row)              { if (auto* e = entryAt (row)) { if (e->kind == content::Kind::folder) open (e->file); else if (host.insert) host.insert (*e); } }
        void toggleAudition (int row)
        {
            auto* e = entryAt (row);
            if (player != nullptr && player->isPlaying()) { const bool same = e != nullptr && player->playing() == e->file; player->stop(); if (same) return; }
            if (e == nullptr || e->kind != content::Kind::audio) return;
            if (player == nullptr && host.devices && host.formats) player = std::make_unique<Audition> (host.devices(), host.formats());
            if (player != nullptr) player->play (e->file);
        }
        Audition* auditionPlayer() { return player.get(); }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            auto top = r.removeFromTop (26);
            choose.setBounds (top.removeFromRight (130));
            top.removeFromRight (6);
            up.setBounds (top.removeFromLeft (44));
            top.removeFromLeft (8);
            path.setBounds (top);
            r.removeFromTop (6);
            search.setBounds (r.removeFromTop (26));
            r.removeFromTop (6);
            auto bottom = r.removeFromBottom (28);
            insertB.setBounds (bottom.removeFromRight (90));
            bottom.removeFromRight (6);
            audition.setBounds (bottom.removeFromRight (90));
            bottom.removeFromRight (6);
            reveal.setBounds (bottom.removeFromRight (80));
            r.removeFromBottom (6);
            list.setBounds (r);
        }

    private:
        Host host;
        juce::File folder;
        std::vector<content::Entry> entries;
        std::map<juce::String, juce::String> info;           // audio files' length, rate and channels, read once
        juce::Label path;
        juce::TextButton up, choose, insertB, audition, reveal;
        juce::TextEditor search;
        juce::ListBox list;
        std::unique_ptr<Audition> player;

        const content::Entry* entryAt (int row) const { return row >= 0 && row < (int) entries.size() ? &entries[(size_t) row] : nullptr; }

        void refresh()
        {
            if (! root().isDirectory()) root().createDirectory();
            if (! folder.isDirectory()) folder = root();
            entries = content::list (folder, search.getText());
            const auto rel = folder == root() ? juce::String ("Library") : "Library / " + folder.getRelativePathFrom (root()).replace ("/", " / ");
            path.setText (search.getText().trim().isEmpty() ? rel : rel + " (" + juce::String ((int) entries.size()) + " found)", juce::dontSendNotification);
            up.setEnabled (folder != root());
            list.updateContent();
            list.repaint();
        }

        int getNumRows() override { return (int) entries.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            auto* e = entryAt (row);
            if (e == nullptr) return;
            if (selected) g.fillAll (colours::accent.withAlpha (0.25f));
            const bool playing = player != nullptr && player->playing() == e->file;
            g.setColour (playing ? colours::accent : colours::textDim);
            g.setFont (font (11.0f));
            g.drawText (playing ? "Playing" : content::kindName (*e), 8, 0, 80, h, juce::Justification::centredLeft);
            g.setColour (colours::text);
            g.setFont (font (13.0f));
            g.drawText (e->name, 92, 0, w - 92 - 170, h, juce::Justification::centredLeft, true);
            if (e->kind == content::Kind::audio && host.formats)
            {
                auto key = e->file.getFullPathName();
                if (! info.count (key)) info[key] = content::audioInfo (e->file, host.formats());
                g.setColour (colours::textFaint);
                g.setFont (mono (11.0f));
                g.drawText (info[key], w - 168, 0, 160, h, juce::Justification::centredRight);
            }
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { insertRow (row); }
        void returnKeyPressed (int row) override { insertRow (row); }
        void selectedRowsChanged (int) override
        {
            auto* e = entryAt (list.getSelectedRow());
            audition.setEnabled (e != nullptr && e->kind == content::Kind::audio);
            insertB.setButtonText (e != nullptr && e->kind == content::Kind::folder ? "Open" : "Insert");
        }

        void timerCallback() override
        {
            // the library folder changed in Settings; a file auditioned ended
            if (! (folder == root() || folder.isAChildOf (root()))) open (root());
            audition.setButtonText (player != nullptr && player->isPlaying() ? "Stop" : "Audition");
            if (player != nullptr) list.repaint();
        }
    };
}
