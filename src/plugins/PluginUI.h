#pragma once

#include <JuceHeader.h>
#include "PluginService.h"
#include "../ui/Theme.h"

/*  The plug-in section's windows:
      - Scan window: progress, the plug-in being checked, found / failed counts, retry;
      - Plug-in Manager: every plug-in in one table, with favourites, hide, category,
        format and status, searchable and filterable;
      - Insert Plug-in search: type a few letters, Return inserts (Live's browser search,
        Logic's plug-in search). */

namespace tonkori::plugins::ui
{
    namespace colours = tonkori::ui::colours;
    using tonkori::ui::font;

    //==============================================================================
    class Window : public juce::DocumentWindow
    {
    public:
        Window (const juce::String& title, juce::Component* content, bool resizable, int w, int h)
            : juce::DocumentWindow (title, colours::panel, juce::DocumentWindow::closeButton)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (content, false);
            setResizable (resizable, false);
            centreWithSize (w, h);
        }
        void closeButtonPressed() override  { setVisible (false); if (onClose) onClose(); }
        std::function<void()> onClose;
    };

    inline std::unique_ptr<Window>& scanWindow()     { static std::unique_ptr<Window> w; return w; }
    inline std::unique_ptr<Window>& managerWindow()  { static std::unique_ptr<Window> w; return w; }
    inline std::unique_ptr<Window>& searchWindow()   { static std::unique_ptr<Window> w; return w; }

    inline void showScanWindow (Service::ScanMode mode);
    inline void showManager();

    //==============================================================================
    class ScanComponent : public juce::Component, private juce::Timer
    {
    public:
        explicit ScanComponent (Service& s) : service (s)
        {
            intro.setText ("Each plug-in is opened by a separate helper, so one that crashes or hangs can't take Tonkori down. "
                           "It is listed as failed and you can retry it later.", juce::dontSendNotification);
            intro.setFont (font (12.5f));
            intro.setColour (juce::Label::textColourId, colours::textDim);
            intro.setJustificationType (juce::Justification::topLeft);
            intro.setMinimumHorizontalScale (1.0f);
            for (auto* l : { &current, &counts })
            {
                l->setFont (font (13.0f));
                l->setColour (juce::Label::textColourId, colours::text);
            }
            failedList.setMultiLine (true);
            failedList.setReadOnly (true);
            failedList.setFont (font (12.0f));
            failedList.setColour (juce::TextEditor::backgroundColourId, colours::bg);
            failedList.setColour (juce::TextEditor::textColourId, colours::textDim);

            for (auto* c : std::initializer_list<juce::Component*> { &intro, &bar, &current, &counts, &failedList, &cancel, &retry, &openManager })
                addAndMakeVisible (c);

            cancel.onClick = [this]
            {
                if (service.scan.running) service.cancelScan();
                else if (auto* w = findParentComponentOfClass<Window>()) w->closeButtonPressed();
            };
            retry.onClick = [] { showScanWindow (Service::ScanMode::retryFailed); };
            openManager.onClick = [] { showManager(); };
            setSize (560, 360);
            startTimerHz (8);
            timerCallback();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (16);
            intro.setBounds (r.removeFromTop (40));
            r.removeFromTop (6);
            bar.setBounds (r.removeFromTop (22));
            r.removeFromTop (8);
            current.setBounds (r.removeFromTop (20));
            counts.setBounds (r.removeFromTop (20));
            r.removeFromTop (8);
            auto buttons = r.removeFromBottom (28);
            cancel.setBounds (buttons.removeFromRight (110));
            buttons.removeFromRight (8);
            retry.setBounds (buttons.removeFromRight (140));
            buttons.removeFromRight (8);
            openManager.setBounds (buttons.removeFromRight (150));
            r.removeFromBottom (10);
            failedList.setBounds (r);
        }

    private:
        Service& service;
        double progress = 0;
        juce::Label intro, current, counts;
        juce::ProgressBar bar { progress };
        juce::TextEditor failedList;
        juce::TextButton cancel { "Cancel" }, retry { "Retry failed" }, openManager { "Plug-in Manager..." };

        void timerCallback() override
        {
            auto& st = service.scan;
            progress = st.running ? (double) st.progress.load() : 1.0;
            juce::String now, failed;
            {
                const juce::ScopedLock sl (st.lock);
                now = st.current;
                failed = st.failedNames.joinIntoString ("\n");
            }
            const int found = juce::jmax (0, service.list().getNumTypes() - st.foundBefore.load());
            if (st.running)
            {
                current.setText ("Checking: " + now, juce::dontSendNotification);
                counts.setText (juce::String (st.done.load()) + " of " + juce::String (st.total.load()) + " checked    "
                                + juce::String (found) + " new    " + juce::String (st.failed.load()) + " failed", juce::dontSendNotification);
            }
            else
            {
                current.setText (st.total.load() == 0 ? "Nothing new to scan: every installed plug-in is already in the list."
                                                      : "Scan finished.", juce::dontSendNotification);
                counts.setText (juce::String (st.done.load()) + " checked    " + juce::String (found) + " new    "
                                + juce::String (st.failed.load()) + " failed    " + juce::String ((int) service.entries().size())
                                + " plug-ins in the library", juce::dontSendNotification);
            }
            failedList.setText (failed.isEmpty() ? juce::String ("No failures.") : "Failed (crashed, hung or not loadable):\n" + failed, false);
            cancel.setButtonText (st.running ? "Cancel" : "Close");
            retry.setEnabled (! st.running && ! service.list().getBlacklistedFiles().isEmpty());
        }
    };

    inline void showScanWindow (Service::ScanMode mode)
    {
        auto* s = Service::get();
        if (s == nullptr) return;
        s->startScan (mode);
        auto& w = scanWindow();
        if (w == nullptr) w = std::make_unique<Window> ("Scanning Plug-ins", new ScanComponent (*s), false, 560, 360);
        w->setVisible (true);
        w->toFront (true);
    }

    //==============================================================================
    /** Right-click menu for one entry, shared by the Manager and the search list. */
    inline void showEntryMenu (const Entry& e, std::function<void()> afterChange = {})
    {
        auto* s = Service::get();
        if (s == nullptr) return;
        const auto key = e.key;
        juce::PopupMenu m, cats, fmts;
        m.addItem (e.favourite ? "Remove from Favourites" : "Add to Favourites", [s, key, afterChange] { s->toggleFavourite (key); if (afterChange) afterChange(); });
        m.addItem (e.hidden ? "Show in Menus" : "Hide from Menus", [s, key, hidden = e.hidden, afterChange] { s->setHidden (key, ! hidden); if (afterChange) afterChange(); });

        const auto& names = e.kind == Kind::instrument ? instrumentCategories() : effectCategories();
        for (auto& c : names)
            cats.addItem (c, true, e.category == c, [s, key, c, afterChange] { s->setCategory (key, c); if (afterChange) afterChange(); });
        cats.addSeparator();
        cats.addItem ("Automatic (" + inferCategory (e.name, e.vendorCategory, e.kind == Kind::instrument) + ")", e.categoryIsUser,
                      ! e.categoryIsUser, [s, key, afterChange] { s->setCategory (key, {}); if (afterChange) afterChange(); });
        m.addSubMenu ("Category", cats);

        if (e.formats.size() > 1)
        {
            for (auto f : { "VST3", "AudioUnit" })
                fmts.addItem (juce::String ("Use ") + shortFormat (f), true, e.preferred.pluginFormatName == f,
                              [s, key, f, afterChange] { s->setFormatFor (key, f); if (afterChange) afterChange(); });
            m.addSubMenu ("Format", fmts);
        }
        m.addSeparator();
        const auto path = e.preferred.fileOrIdentifier;
        m.addItem ("Show in Finder", juce::File::isAbsolutePath (path), false, [path] { juce::File (path).revealToUser(); });
        m.showMenuAsync ({});
    }

    //==============================================================================
    class ManagerComponent : public juce::Component, private juce::TableListBoxModel, private juce::ChangeListener
    {
    public:
        explicit ManagerComponent (Service& s) : service (s)
        {
            search.setTextToShowWhenEmpty ("Search name, vendor or category", colours::textFaint);
            search.setFont (font (13.0f));
            search.onTextChange = [this] { refresh(); };

            filter.addItemList ({ "All plug-ins", "Effects", "Instruments", "Favourites", "Hidden", "Failed to scan" }, 1);
            filter.setSelectedId (1, juce::dontSendNotification);
            filter.onChange = [this] { refresh(); };

            preferred.addItemList ({ "Prefer VST3", "Prefer AU" }, 1);
            preferred.setSelectedId (service.prefs.preferredFormat == "AudioUnit" ? 2 : 1, juce::dontSendNotification);
            preferred.setTooltip ("Which copy to use when a plug-in is installed as both AU and VST3. ARA editors (Melodyne) need VST3.");
            preferred.onChange = [this] { service.setPreferredFormat (preferred.getSelectedId() == 2 ? "AudioUnit" : "VST3"); };

            scanNew.onClick    = [] { showScanWindow (Service::ScanMode::newOnly); };
            rescanAll.onClick  = [] { showScanWindow (Service::ScanMode::everything); };
            retryFailed.onClick = [] { showScanWindow (Service::ScanMode::retryFailed); };

            auto& h = table.getHeader();
            h.addColumn ("Fav", colFav, 40, 40, 40);
            h.addColumn ("Name", colName, 230);
            h.addColumn ("Vendor", colVendor, 150);
            h.addColumn ("Category", colCategory, 160);
            h.addColumn ("Type", colType, 80);
            h.addColumn ("Formats", colFormats, 90);
            h.addColumn ("Uses", colUses, 50);
            h.addColumn ("Status", colStatus, 120);
            h.setSortColumnId (colName, true);
            table.setModel (this);
            table.setRowHeight (24);
            table.setColour (juce::ListBox::backgroundColourId, colours::bg);
            table.setMultipleSelectionEnabled (false);

            summary.setFont (font (12.0f));
            summary.setColour (juce::Label::textColourId, colours::textDim);

            for (auto* c : std::initializer_list<juce::Component*> { &search, &filter, &preferred, &scanNew, &rescanAll, &retryFailed, &table, &summary })
                addAndMakeVisible (c);

            service.addChangeListener (this);
            refresh();
            setSize (980, 620);
        }

        ~ManagerComponent() override { service.removeChangeListener (this); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (28);
            search.setBounds (top.removeFromLeft (280));
            top.removeFromLeft (8);
            filter.setBounds (top.removeFromLeft (150));
            top.removeFromLeft (8);
            preferred.setBounds (top.removeFromLeft (130));
            retryFailed.setBounds (top.removeFromRight (110));
            top.removeFromRight (6);
            rescanAll.setBounds (top.removeFromRight (100));
            top.removeFromRight (6);
            scanNew.setBounds (top.removeFromRight (130));
            r.removeFromTop (8);
            summary.setBounds (r.removeFromBottom (20));
            table.setBounds (r);
        }

    private:
        enum { colFav = 1, colName, colVendor, colCategory, colType, colFormats, colUses, colStatus };

        struct Row { std::optional<Entry> entry; juce::String failedId; };   // copies: the library list is rebuilt on every change

        Service& service;
        juce::TextEditor search;
        juce::ComboBox filter, preferred;
        juce::TextButton scanNew { "Scan for New" }, rescanAll { "Rescan All" }, retryFailed { "Retry Failed" };
        juce::TableListBox table;
        juce::Label summary;
        std::vector<Row> rows;

        void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }

        void refresh()
        {
            rows.clear();
            const int f = filter.getSelectedId();
            const auto q = search.getText();
            if (f == 6)
            {
                for (auto& id : service.list().getBlacklistedFiles())
                    if (q.isEmpty() || id.containsIgnoreCase (q)) rows.push_back ({ std::nullopt, id });
            }
            else
            {
                for (auto& e : service.entries())
                {
                    if (f == 2 && e.kind == Kind::instrument) continue;
                    if (f == 3 && e.kind != Kind::instrument) continue;
                    if (f == 4 && ! e.favourite) continue;
                    if (f == 5 && ! e.hidden) continue;
                    if (q.isNotEmpty() && ! matches (e, q)) continue;
                    rows.push_back ({ e, {} });
                }
                sortRows();
            }

            int effects = 0, instruments = 0;
            for (auto& e : service.entries()) (e.kind == Kind::instrument ? instruments : effects)++;
            summary.setText (juce::String ((int) service.entries().size()) + " plug-ins (" + juce::String (effects) + " effects, "
                             + juce::String (instruments) + " instruments)    " + juce::String (service.list().getBlacklistedFiles().size())
                             + " failed to scan    right-click a row for favourites, category, format and hiding",
                             juce::dontSendNotification);
            table.updateContent();
            table.repaint();
        }

        void sortRows()
        {
            const int col = table.getHeader().getSortColumnId();
            const bool fwd = table.getHeader().isSortedForwards();
            std::stable_sort (rows.begin(), rows.end(), [col, fwd] (const Row& a, const Row& b)
            {
                auto key = [col] (const Entry& e) -> juce::String
                {
                    switch (col)
                    {
                        case colVendor:   return e.vendor + " " + e.name;
                        case colCategory: return e.category + " " + e.name;
                        case colType:     return juce::String ((int) e.kind) + e.name;
                        case colFormats:  return e.formatsText() + e.name;
                        case colUses:     return juce::String (100000 - e.uses).paddedLeft ('0', 6) + e.name;
                        case colFav:      return juce::String (e.favourite ? "0" : "1") + e.name;
                        default:          return e.name;
                    }
                };
                const int c = key (*a.entry).compareNatural (key (*b.entry));
                return fwd ? c < 0 : c > 0;
            });
        }

        int getNumRows() override { return (int) rows.size(); }

        void sortOrderChanged (int, bool) override { sortRows(); table.updateContent(); table.repaint(); }

        void paintRowBackground (juce::Graphics& g, int row, int, int, bool selected) override
        {
            g.fillAll (selected ? colours::selection : (row % 2 ? colours::laneAlt : colours::lane));
        }

        void paintCell (juce::Graphics& g, int row, int col, int w, int h, bool) override
        {
            if (row >= (int) rows.size()) return;
            auto& r = rows[(size_t) row];
            g.setFont (font (13.0f));
            if (! r.entry.has_value())
            {
                g.setColour (colours::record);
                if (col == colName) g.drawText (juce::File::isAbsolutePath (r.failedId) ? juce::File (r.failedId).getFileName() : r.failedId,
                                                6, 0, w - 8, h, juce::Justification::centredLeft, true);
                if (col == colStatus) g.drawText ("Failed to scan", 6, 0, w - 8, h, juce::Justification::centredLeft, true);
                return;
            }
            auto& e = *r.entry;
            g.setColour (e.hidden ? colours::textFaint : colours::text);
            juce::String t;
            switch (col)
            {
                case colFav:
                    g.setColour (e.favourite ? colours::warn : colours::textFaint);
                    g.drawText (juce::String::charToString (e.favourite ? 0x2605 : 0x2606), 0, 0, w, h, juce::Justification::centred);
                    return;
                case colName:     t = e.name; break;
                case colVendor:   t = e.vendor; break;
                case colCategory: t = e.category + (e.categoryIsUser ? " *" : ""); break;
                case colType:     t = e.kind == Kind::instrument ? "Instrument" : (e.kind == Kind::midiEffect ? "MIDI FX" : "Effect"); break;
                case colFormats:  t = e.formatsText(); break;
                case colUses:     t = e.uses > 0 ? juce::String (e.uses) : juce::String(); break;
                case colStatus:   t = e.hidden ? "Hidden" : "Ready"; break;
                default: break;
            }
            g.drawText (t, 6, 0, w - 8, h, juce::Justification::centredLeft, true);
        }

        void cellClicked (int row, int col, const juce::MouseEvent& ev) override
        {
            if (row >= (int) rows.size() || ! rows[(size_t) row].entry.has_value()) return;
            const auto e = *rows[(size_t) row].entry;
            if (ev.mods.isPopupMenu()) { showEntryMenu (e); return; }
            if (col == colFav) service.toggleFavourite (e.key);
        }
    };

    inline void showManager()
    {
        auto* s = Service::get();
        if (s == nullptr) return;
        auto& w = managerWindow();
        if (w == nullptr) w = std::make_unique<Window> ("Plug-in Manager", new ManagerComponent (*s), true, 980, 620);
        w->setVisible (true);
        w->toFront (true);
    }

    //==============================================================================
    /** Type-to-find plug-in picker. onChoose gets the entry; Return or double-click chooses. */
    class SearchComponent : public juce::Component, private juce::ListBoxModel, private juce::KeyListener
    {
    public:
        SearchComponent (Service& s, bool instruments, std::function<void (const Entry&)> chosen)
            : service (s), instrumentsOnly (instruments), onChoose (std::move (chosen))
        {
            box.setTextToShowWhenEmpty (instrumentsOnly ? "Type an instrument name..." : "Type a plug-in, vendor or category...", colours::textFaint);
            box.setFont (font (16.0f));
            box.onTextChange = [this] { update(); };
            box.onReturnKey = [this] { choose (list.getSelectedRow()); };
            box.onEscapeKey = [this] { close(); };
            box.addKeyListener (this);
            list.setModel (this);
            list.setRowHeight (26);
            list.setColour (juce::ListBox::backgroundColourId, colours::bg);
            hint.setFont (font (11.5f));
            hint.setColour (juce::Label::textColourId, colours::textFaint);
            hint.setText ("Return inserts    arrows move    right-click for favourite / category    Esc closes", juce::dontSendNotification);
            addAndMakeVisible (box);
            addAndMakeVisible (list);
            addAndMakeVisible (hint);
            setSize (560, 440);
            update();
        }

        void focus() { box.grabKeyboardFocus(); box.selectAll(); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (10);
            box.setBounds (r.removeFromTop (34));
            r.removeFromTop (6);
            hint.setBounds (r.removeFromBottom (18));
            list.setBounds (r);
        }

        std::function<void (const Entry&)> onChoose;

        static juce::Colour rowFill (int row, bool selected) { const auto lane = row % 2 ? colours::laneAlt : colours::lane; return selected ? lane.overlaidWith (colours::accent.withAlpha (colours::lightTheme ? 0.35f : 0.2f)) : lane; }
        /** The small words at the end of a row: full ink on the row chosen, whose ground is darker. */
        static juce::Colour rowInk (bool selected)           { return selected ? colours::text : colours::textDim; }

    private:
        Service& service;
        bool instrumentsOnly;
        juce::TextEditor box;
        juce::ListBox list;
        juce::Label hint;
        std::vector<Entry> results;          // copies: the library list is rebuilt on every change

        void update()
        {
            results.clear();
            for (auto* e : search (service.entries(), box.getText(), instrumentsOnly, false))
                if (instrumentsOnly || e->kind != Kind::instrument) results.push_back (*e);
            list.updateContent();
            list.selectRow (0);
            list.repaint();
        }

        void choose (int row)
        {
            if (row < 0 || row >= (int) results.size()) return;
            const auto key = results[(size_t) row].key;
            auto cb = onChoose;
            close();
            // run after this window's call stack has unwound (the callback may open another window)
            juce::MessageManager::callAsync ([key, cb]
            {
                if (auto* s = Service::get())
                    if (auto* e = s->find (key); e != nullptr && cb) cb (*e);
            });
        }

        void close()
        {
            if (auto* w = findParentComponentOfClass<Window>()) w->closeButtonPressed();
        }

        bool keyPressed (const juce::KeyPress& k, juce::Component*) override
        {
            if (k == juce::KeyPress::downKey) { list.selectRow (juce::jmin (list.getSelectedRow() + 1, (int) results.size() - 1)); list.scrollToEnsureRowIsOnscreen (list.getSelectedRow()); return true; }
            if (k == juce::KeyPress::upKey)   { list.selectRow (juce::jmax (list.getSelectedRow() - 1, 0)); list.scrollToEnsureRowIsOnscreen (list.getSelectedRow()); return true; }
            return false;
        }

        int getNumRows() override { return (int) results.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
        {
            if (row >= (int) results.size()) return;
            const auto& e = results[(size_t) row];
            g.fillAll (rowFill (row, selected));
            g.setColour (e.favourite ? colours::warn : colours::text);
            g.setFont (font (14.0f, true));
            g.drawText ((e.favourite ? juce::String::charToString (0x2605) + " " : juce::String()) + e.name, 10, 0, w / 2, h, juce::Justification::centredLeft, true);
            g.setFont (font (12.5f));
            g.setColour (rowInk (selected));
            g.drawText (e.vendor + "    " + e.category + "    " + e.formatsText(), w / 2, 0, w / 2 - 10, h, juce::Justification::centredRight, true);
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { choose (row); }
        void returnKeyPressed (int row) override { choose (row); }

        void listBoxItemClicked (int row, const juce::MouseEvent& ev) override
        {
            if (ev.mods.isPopupMenu() && row < (int) results.size())
            {
                const auto e = results[(size_t) row];
                showEntryMenu (e, [safe = juce::Component::SafePointer<SearchComponent> (this)] { if (safe != nullptr) safe->update(); });
            }
        }
    };

    inline void showSearch (bool instrumentsOnly, std::function<void (const Entry&)> onChoose)
    {
        auto* s = Service::get();
        if (s == nullptr) return;
        auto& w = searchWindow();
        auto* content = new SearchComponent (*s, instrumentsOnly, std::move (onChoose));
        w = std::make_unique<Window> (instrumentsOnly ? "Insert Instrument" : "Insert Plug-in", content, true, 560, 440);
        w->setAlwaysOnTop (true);
        w->setVisible (true);
        w->toFront (true);
        content->focus();
    }
}
