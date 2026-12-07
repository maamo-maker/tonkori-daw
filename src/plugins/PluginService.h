#pragma once

#include <JuceHeader.h>
#include "PluginLibrary.h"
#include "../safety/Safety.h"
#include "../testing/RobotOptions.h"

namespace te = tracktion;

/*  The app-wide plug-in service: owns the user's library preferences, keeps the entry list in
    step with the engine's scanned list, inserts plug-ins, and runs scans.

    Scanning: each format (AU, VST3) is walked by a PluginDirectoryScanner. Four workers run at
    once; each plug-in is opened by a separate helper process (see PluginScanner.h), so a crash
    or hang only loses that plug-in, which is listed as failed and can be retried. */

namespace tonkori::plugins
{
    class Service : public juce::ChangeBroadcaster, private juce::ChangeListener
    {
    public:
        explicit Service (te::Engine& e) : engine (e)
        {
            instance = this;
            if (auto xml = props().getXmlValue ("tkPluginLibrary")) prefs.fromXml (xml.get());
            list().addChangeListener (this);
        }

        ~Service() override
        {
            cancelScan();
            list().removeChangeListener (this);
            if (instance == this) instance = nullptr;
        }

        static Service* get() noexcept      { return instance; }
        te::Engine& getEngine() noexcept    { return engine; }
        juce::KnownPluginList& list()       { return engine.getPluginManager().knownPluginList; }

        //==============================================================================
        const std::vector<Entry>& entries()
        {
            if (dirty)
            {
                entriesCache = build (list().getTypes(), prefs);
                dirty = false;
            }
            return entriesCache;
        }

        const Entry* find (const juce::String& key)
        {
            for (auto& e : entries()) if (e.key == key) return &e;
            return nullptr;
        }

        /** Every entry visible in menus, by category (only categories that have plug-ins). */
        std::vector<std::pair<juce::String, std::vector<const Entry*>>> byCategory (Kind kind)
        {
            std::vector<std::pair<juce::String, std::vector<const Entry*>>> out;
            const auto& names = kind == Kind::instrument ? instrumentCategories() : effectCategories();
            for (auto& c : names)
            {
                std::vector<const Entry*> v;
                for (auto& e : entries())
                    if (! e.hidden && e.category == c && (kind == Kind::instrument) == (e.kind == Kind::instrument)) v.push_back (&e);
                if (! v.empty()) out.push_back ({ c, std::move (v) });
            }
            // categories the user typed that are not in the standard list
            std::map<juce::String, std::vector<const Entry*>> extra;
            for (auto& e : entries())
                if (! e.hidden && ! names.contains (e.category) && (kind == Kind::instrument) == (e.kind == Kind::instrument))
                    extra[e.category].push_back (&e);
            for (auto& [c, v] : extra) out.push_back ({ c, v });
            return out;
        }

        //==============================================================================
        Prefs prefs;

        void savePrefs()
        {
            if (auto x = prefs.toXml()) props().setValue ("tkPluginLibrary", x.get());
            props().saveIfNeeded();
            dirty = true;
            sendChangeMessage();
        }

        void toggleFavourite (const juce::String& key)
        {
            if (prefs.favourites.count (key)) prefs.favourites.erase (key); else prefs.favourites.insert (key);
            savePrefs();
        }

        void setHidden (const juce::String& key, bool h)
        {
            if (h) prefs.hidden.insert (key); else prefs.hidden.erase (key);
            savePrefs();
        }

        void setCategory (const juce::String& key, const juce::String& c)
        {
            if (c.isEmpty()) prefs.category.erase (key); else prefs.category[key] = c;
            savePrefs();
        }

        void setFormatFor (const juce::String& key, const juce::String& formatName)
        {
            if (formatName.isEmpty()) prefs.format.erase (key); else prefs.format[key] = formatName;
            savePrefs();
        }

        void setPreferredFormat (const juce::String& formatName)
        {
            prefs.preferredFormat = formatName;
            savePrefs();
        }

        //==============================================================================
        /** Creates the plug-in (not yet inserted) and remembers it as recently used. */
        te::Plugin::Ptr create (te::Edit& edit, const Entry& e)
        {
            // A plug-in that crashed before: ask first
            tonkori::safety::Quarantine q (engine.getPropertyStorage().getPropertiesFile());
            const auto id = e.preferred.createIdentifierString();
            if (q.contains (id) && ! tonkori::testing::robotActive())
            {
                if (! juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Load " + e.name + "?",
                        e.name + " crashed before: " + q.find (id) + ".\n\nTonkori DAW switches a plug-in off if it crashes, but it can't "
                        "protect against every kind of failure. Load it anyway?", "Load", "Cancel", nullptr, nullptr))
                    return {};
                q.remove (id);
            }
            tonkori::safety::note ("Loading plug-in " + e.name + " (" + e.preferred.pluginFormatName + ")");
            auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, e.preferred);
            if (p != nullptr)
            {
                prefs.noteUsed (e.key);
                savePrefs();
            }
            return p;
        }

        /** Inserts e into list at index, opens its editor, one undo step. */
        te::Plugin::Ptr insert (te::Edit& edit, te::PluginList& pluginList, int index, const Entry& e)
        {
            auto p = create (edit, e);
            if (p == nullptr) return {};
            edit.getUndoManager().beginNewTransaction ("Insert " + e.name);
            pluginList.insertPlugin (p, index, nullptr);
            p->showWindowExplicitly();
            return p;
        }

        //==============================================================================
        // Scanning

        struct ScanState
        {
            std::atomic<bool> running { false }, cancelled { false };
            std::atomic<float> progress { 0.0f };
            std::atomic<int> done { 0 }, total { 0 }, failed { 0 }, foundBefore { 0 };
            juce::CriticalSection lock;
            juce::String current;
            juce::StringArray failedNames;
        };

        ScanState scan;

        /** Plug-in files/components on this Mac that the list does not know yet (and that did not fail before). */
        juce::StringArray newCandidates (juce::AudioPluginFormat& f)
        {
            juce::StringArray r;
            for (auto& id : f.searchPathsForPlugins (f.getDefaultLocationsToSearch(), true, false))
                if (! list().isListingUpToDate (id, f) && ! list().getBlacklistedFiles().contains (id))
                    r.add (id);
            return r;
        }

        int countNewCandidates()
        {
            int n = 0;
            for (auto* f : scannableFormats()) n += newCandidates (*f).size();
            return n;
        }

        juce::Array<juce::AudioPluginFormat*> scannableFormats()
        {
            juce::Array<juce::AudioPluginFormat*> r;
            for (auto* f : engine.getPluginManager().pluginFormatManager.getFormats())
                if (f->getName() == "AudioUnit" || f->getName() == "VST3")
                    r.add (f);
            return r;
        }

        enum class ScanMode { newOnly, everything, retryFailed };

        /** Starts a background scan; poll scan.* for progress. */
        void startScan (ScanMode mode)
        {
            if (scan.running) return;
            cancelScan();
            scan.cancelled = false;
            scan.done = 0; scan.failed = 0; scan.progress = 0;
            scan.foundBefore = list().getNumTypes();
            { const juce::ScopedLock sl (scan.lock); scan.failedNames.clear(); scan.current = {}; }

            if (mode == ScanMode::everything)
                list().clearBlacklistedFiles();

            juce::StringArray retry;
            if (mode == ScanMode::retryFailed)
            {
                retry = list().getBlacklistedFiles();
                for (auto& f : retry) list().removeFromBlacklist (f);
            }

            scan.running = true;
            worker = std::make_unique<ScanThread> (*this, mode, retry);
            worker->startThread();
        }

        void cancelScan()
        {
            scan.cancelled = true;
            if (worker) worker->stopThread (10000);
            worker.reset();
            scan.running = false;
        }

        juce::File deadMansPedal() const
        {
            return engine.getTemporaryFileManager().getTempFile ("TonkoriScanPedal");
        }

    private:
        te::Engine& engine;
        bool dirty = true;
        std::vector<Entry> entriesCache;
        inline static Service* instance = nullptr;

        juce::PropertiesFile& props() { return engine.getPropertyStorage().getPropertiesFile(); }

        void changeListenerCallback (juce::ChangeBroadcaster*) override
        {
            dirty = true;
            sendChangeMessage();
        }

        //==============================================================================
        class ScanThread : public juce::Thread
        {
        public:
            ScanThread (Service& s, ScanMode m, juce::StringArray r)
                : juce::Thread ("Tonkori plug-in scan"), owner (s), mode (m), retry (std::move (r)) {}

            void run() override
            {
                auto& st = owner.scan;
                const bool newOnly = mode != ScanMode::everything;

                // Count the work first so the bar is honest across both formats.
                struct Job { juce::AudioPluginFormat* format; juce::StringArray ids; };
                std::vector<Job> jobs;
                int total = 0;
                for (auto* f : owner.scannableFormats())
                {
                    juce::StringArray ids;
                    if (mode == ScanMode::retryFailed)
                    {
                        for (auto& id : retry) if (f->fileMightContainThisPluginType (id)) ids.add (id);
                    }
                    else if (mode == ScanMode::newOnly) ids = owner.newCandidates (*f);
                    else ids = f->searchPathsForPlugins (f->getDefaultLocationsToSearch(), true, false);
                    total += ids.size();
                    jobs.push_back ({ f, ids });
                }
                st.total = total;

                for (auto& job : jobs)
                {
                    if (threadShouldExit() || st.cancelled || job.ids.isEmpty()) continue;

                    // Four helpers at once: each opens a plug-in in its own process.
                    std::atomic<int> next { 0 };
                    juce::ThreadPool pool (juce::ThreadPoolOptions{}.withNumberOfThreads (4));
                    for (int w = 0; w < 4; ++w)
                        pool.addJob ([this, &st, &job, &next, newOnly]
                        {
                            for (;;)
                            {
                                if (threadShouldExit() || st.cancelled) return;
                                const int i = next++;
                                if (i >= job.ids.size()) return;
                                const auto id = job.ids[i];
                                const auto label = displayNameForId (id) + "  (" + shortFormat (job.format->getName()) + ")";
                                { const juce::ScopedLock sl (st.lock); st.current = label; }

                                juce::OwnedArray<juce::PluginDescription> found;
                                owner.list().scanAndAddFile (id, newOnly, found, *job.format);

                                if (owner.list().getBlacklistedFiles().contains (id))
                                {
                                    ++st.failed;
                                    const juce::ScopedLock sl (st.lock);
                                    st.failedNames.add (label);
                                }
                                ++st.done;
                                st.progress = st.total > 0 ? (float) st.done / (float) st.total : 1.0f;
                            }
                        });

                    while (pool.getNumJobs() > 0)
                    {
                        if (threadShouldExit() || st.cancelled) pool.removeAllJobs (true, 15000);
                        wait (100);
                    }
                }

                st.progress = 1.0f;
                st.running = false;
            }

            static juce::String displayNameForId (const juce::String& id)
            {
                if (juce::File::isAbsolutePath (id)) return juce::File (id).getFileNameWithoutExtension();
                return id.fromLastOccurrenceOf ("/", false, false);
            }

        private:
            Service& owner;
            ScanMode mode;
            juce::StringArray retry;
        };

        std::unique_ptr<ScanThread> worker;
    };
}
