#pragma once

#include <JuceHeader.h>
#include "PluginLibrary.h"
#include "../safety/Safety.h"
#include "../PluginScanner.h"
#include "Sandbox.h"
#include "../testing/RobotOptions.h"

namespace te = tracktion;

/*  The app-wide plug-in service: owns the user's library preferences, keeps the entry list in
    step with the engine's scanned list, inserts plug-ins, and runs scans.

    Scanning: each format (AU, VST3) is walked by a PluginDirectoryScanner. Four workers run at
    once; each plug-in is opened by a separate helper process (see PluginScanner.h), so a crash
    or hang only loses that plug-in, which is listed as failed and can be retried. */

namespace tonkori::plugins
{
    /** A note tool already in a chain: it takes notes and makes notes, and makes no sound. */
    inline bool isNoteTool (te::Plugin& p)
    {
        if (p.isSynth()) return false;
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
            if (auto* pi = ext->getAudioPluginInstance()) return pi->acceptsMidi() && pi->producesMidi();
        return false;
    }

    /** Where a new plug-in goes in a chain (the instrument path, Miniatures stage 2): an effect where the caller says
        (effectIndex, before the fader); a note tool just before the chain's instrument; an instrument in the place of
        the chain's instrument, which it replaces in the same undo step (`replaces`), or, with none there, at the head
        of the chain after any note tools. */
    inline int placeInChain (te::PluginList& list, Kind kind, int effectIndex, te::Plugin::Ptr& replaces)
    {
        replaces = nullptr;
        if (kind == Kind::effect) return effectIndex;
        const auto plugins = list.getPlugins();
        int firstSynth = -1;
        for (int i = 0; i < plugins.size() && firstSynth < 0; ++i) if (plugins[i]->isSynth()) firstSynth = i;
        if (kind == Kind::midiEffect) return firstSynth >= 0 ? firstSynth : 0;
        if (firstSynth >= 0) { replaces = plugins[firstSynth]; return firstSynth; }
        int i = 0;
        while (i < plugins.size() && isNoteTool (*plugins[i])) ++i;
        return i;
    }

    /** Puts p in a chain where placeInChain says, taking an instrument's place if it should. The caller has begun the
        undo transaction. */
    inline void placeInChain (te::PluginList& list, const te::Plugin::Ptr& p, Kind kind, int effectIndex)
    {
        te::Plugin::Ptr replaces;
        const int at = placeInChain (list, kind, effectIndex, replaces);
        if (replaces != nullptr) replaces->deleteFromParent();
        list.insertPlugin (p, at, nullptr);
    }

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
        /** Creates the plug-in (not yet inserted) and remembers it as recently used. A plug-in that
            crashed before isn't created: the question whether to load it anyway is asked (without
            stopping everything else), and retry runs if the answer is yes. */
        te::Plugin::Ptr create (te::Edit& edit, const Entry& e, std::function<void()> retry = {})
        {
            tonkori::safety::Quarantine q (engine.getPropertyStorage().getPropertiesFile());
            const auto id = e.preferred.createIdentifierString();
            if (q.contains (id) && ! tonkori::testing::robotActive())
            {
                juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::WarningIcon, "Load " + e.name + "?",
                    e.name + " crashed before: " + q.find (id) + ".\n\nTonkori DAW switches a plug-in off if it crashes, but it can't "
                    "protect against every kind of failure. Load it anyway?", "Load", "Cancel", nullptr,
                    juce::ModalCallbackFunction::create ([id, retry] (int r)
                    {
                        if (r == 0) return;
                        if (auto* s = Service::get()) tonkori::safety::Quarantine (s->engine.getPropertyStorage().getPropertiesFile()).remove (id);
                        if (retry) retry();
                    }));
                return {};
            }
            tonkori::safety::note ("Loading plug-in " + e.name + " (" + e.preferred.pluginFormatName + ")");
            // Settings > Plug-ins: third-party plug-ins can start in a process of their own
            const bool own = props().getBoolValue ("tkPluginsOwnProcess", false) && TONKORI_SANDBOX
                             && e.preferred.pluginFormatName != tonkori::fx::formatName && ! tonkori::sandbox::isWrapped (e.preferred);
            auto p = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, own ? tonkori::sandbox::wrap (e.preferred) : e.preferred);
            if (p != nullptr)
            {
                prefs.noteUsed (e.key);
                savePrefs();
            }
            return p;
        }

        /** Inserts e into list at index, opens its editor, one undo step. */
        te::Plugin::Ptr insert (te::Edit& edit, te::PluginList& pluginList, int index, const Entry& e, std::function<void()> retry = {})
        {
            auto p = create (edit, e, std::move (retry));
            if (p == nullptr) return {};
            edit.getUndoManager().beginNewTransaction ("Insert " + e.name);
            placeInChain (pluginList, p, e.kind, index);     // a note tool before the instrument; an instrument in its place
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

            // The work list is made here, on the message thread: the plug-in list is only ever read
            // or changed on this thread (four scan helpers used to change it at once, unlocked).
            std::vector<ScanJob> jobs;
            int total = 0;
            for (auto* f : scannableFormats())
            {
                juce::StringArray ids;
                if (mode == ScanMode::retryFailed) { for (auto& id : retry) if (f->fileMightContainThisPluginType (id)) ids.add (id); }
                else if (mode == ScanMode::newOnly) ids = newCandidates (*f);
                else ids = f->searchPathsForPlugins (f->getDefaultLocationsToSearch(), true, false);
                total += ids.size();
                jobs.push_back ({ f, ids });
            }
            scan.total = total;

            scan.running = true;
            worker = std::make_unique<ScanThread> (*this, std::move (jobs));
            worker->startThread();
        }

        /** A helper's result, applied on the message thread. */
        void applyScanResult (const juce::String& id, bool ok, const juce::Array<juce::PluginDescription>& found)
        {
            JUCE_ASSERT_MESSAGE_THREAD
            if (! ok) { list().addToBlacklist (id); return; }
            list().removeFromBlacklist (id);
            for (auto& d : found) list().addType (d);
        }

        void cancelScan()
        {
            scan.cancelled = true;
            if (worker) worker->stopThread (10000);
            worker.reset();
            scan.running = false;
        }

        struct ScanJob { juce::AudioPluginFormat* format; juce::StringArray ids; };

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
            ScanThread (Service& s, std::vector<ScanJob> j)
                : juce::Thread ("Tonkori plug-in scan"), owner (s), jobs (std::move (j)) {}

            void run() override
            {
                auto& st = owner.scan;
                for (auto& job : jobs)
                {
                    if (threadShouldExit() || st.cancelled || job.ids.isEmpty()) continue;

                    // Four helpers at once: each opens a plug-in in its own process. Results go to
                    // the message thread; nothing here touches the plug-in list.
                    std::atomic<int> next { 0 };
                    juce::ThreadPool pool (juce::ThreadPoolOptions{}.withNumberOfThreads (4));
                    for (int w = 0; w < 4; ++w)
                        pool.addJob ([this, &st, &job, &next]
                        {
                            tonkori::scan::OutOfProcessScanner scanner;
                            for (;;)
                            {
                                if (threadShouldExit() || st.cancelled) return;
                                const int i = next++;
                                if (i >= job.ids.size()) return;
                                const auto id = job.ids[i];
                                const auto label = displayNameForId (id) + "  (" + shortFormat (job.format->getName()) + ")";
                                { const juce::ScopedLock sl (st.lock); st.current = label; }

                                juce::OwnedArray<juce::PluginDescription> found;
                                const bool ok = scanner.findPluginTypesFor (*job.format, found, id);
                                if (threadShouldExit() || st.cancelled) return;
                                juce::Array<juce::PluginDescription> copies;
                                for (auto* d : found) copies.add (*d);
                                juce::MessageManager::callAsync ([id, ok, copies]
                                {
                                    if (auto* s = Service::get()) s->applyScanResult (id, ok, copies);
                                });

                                if (! ok)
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
            std::vector<ScanJob> jobs;
        };

        std::unique_ptr<ScanThread> worker;
    };
}
