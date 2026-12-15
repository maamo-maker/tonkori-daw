// Included by EngineSelfTest.cpp. Group 142: Halo becomes Parhelion (docs/TRADEMARKS.md). Halo is NUGEN Audio's
// plug-in name, so Tonkori's sympathetic strings are called Parhelion: the name on screen changes; the id (fx.halo),
// its state keys and its preset file (resources/presets/fx.halo.json) never do. A session saved with Halo opens with
// Parhelion running and its settings intact; a plug-in list kept from an earlier build is updated to one Parhelion
// entry; Search Plug-ins finds it by either name; the presets and the chain that used Halo as the product's name are
// renamed to describe the sound, and every old name still loads them.

namespace parheliontest
{
    namespace fx = tonkori::fx;
    inline const juce::String newName { "Parhelion" }, oldName { "Halo" };

    inline fx::Processor* builtIn (te::Plugin* p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p)) return dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance());
        return nullptr;
    }

    inline float value (fx::Processor& p, const char* id)
    {
        if (auto* rp = p.apvts.getParameter (id)) return rp->convertFrom0to1 (rp->getValue());
        return -1.0f;
    }

    inline void set (fx::Processor& p, const char* id, float plain)
    {
        if (auto* rp = p.apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (plain));
    }

    /** "Halo" as a word in a name ("Sitar Halo", "Halo"), not inside another word. */
    inline bool namesHalo (const juce::String& s)
    {
        juce::StringArray words;
        words.addTokens (s, " -()", "");
        return words.contains (oldName) || words.contains (newName);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // ===== the catalogue: the name is Parhelion, formerly Halo; the id is still fx.halo, and so is the preset file
        {
            const fx::Info* info = nullptr;
            for (auto& e : fx::catalogue()) if (e.info.id == "fx.halo") info = &e.info;
            auto p = fx::create ("fx.halo");
            juce::PluginDescription d;
            if (p != nullptr) p->fillInPluginDescription (d);
            int named = 0;
            for (auto& e : fx::catalogue()) if (e.info.name == oldName) ++named;
            check (info != nullptr && info->name == newName && info->formerly.contains (oldName) && p != nullptr && p->getName() == newName
                       && d.name == newName && d.fileOrIdentifier == "tonkori:fx.halo" && named == 0
                       && ! fx::libraryPresets ("fx.halo").empty() && fx::libraryPresets ("fx.parhelion").empty(),
                   "Parhelion: the catalogue calls it Parhelion (formerly Halo); its id is still fx.halo and its presets still come from fx.halo.json");
        }

        // ===== a session saved while it was Halo opens with Parhelion running, its settings as they were
        {
            auto file = dir.getChildFile ("parhelion saved as halo.tracktionedit");
            file.deleteFile();
            const float sustain = 7.25f, courses = 13.0f, scale = 2.0f;           // values no default or preset has
            {
                auto edit = te::createEmptyEdit (engine, file);
                edit->ensureNumberOfAudioTracks (1);
                tonkori::EngineProfile::applyToEdit (*edit);
                auto p = fx::create ("fx.halo");
                juce::PluginDescription d;
                if (p != nullptr) p->fillInPluginDescription (d);
                auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                te::getAudioTracks (*edit)[0]->pluginList.insertPlugin (plug, 0, nullptr);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                if (auto* proc = builtIn (plug.get())) { set (*proc, "sustain", sustain); set (*proc, "courses", courses); set (*proc, "scale", scale); }
                if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plug.get())) ext->flushPluginStateToValueTree();
                te::EditFileOperations (*edit).save (true, true, false);
            }

            // the file as a build before the rename wrote it: the plug-in's name is Halo
            int renamed = 0;
            if (auto xml = juce::parseXML (file))
            {
                std::function<void (juce::XmlElement&)> walk = [&] (juce::XmlElement& e)
                {
                    if (e.hasTagName ("PLUGIN") && e.getStringAttribute ("filename") == "tonkori:fx.halo") { e.setAttribute ("name", oldName); ++renamed; }
                    for (auto* c : e.getChildIterator()) walk (*c);
                };
                walk (*xml);
                xml->writeTo (file);
            }

            auto again = te::loadEditFromFile (engine, file);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            te::Plugin* found = nullptr;
            if (again != nullptr)
                for (auto* t : te::getAudioTracks (*again))
                    for (auto* pl : t->pluginList)
                        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl); ext != nullptr && ext->desc.fileOrIdentifier == "tonkori:fx.halo") found = pl;
            auto* proc = builtIn (found);
            const float s = proc != nullptr ? value (*proc, "sustain") : -1.0f, c = proc != nullptr ? value (*proc, "courses") : -1.0f,
                        sc = proc != nullptr ? value (*proc, "scale") : -1.0f;
            check (renamed == 1 && proc != nullptr && found->getName() == newName && std::abs (s - sustain) < 0.01f && c == courses && sc == scale,
                   "Parhelion: a session saved while it was Halo opens with it running, named Parhelion, at the settings saved ("
                       + (found != nullptr ? found->getName() : juce::String ("not found")) + ", sustain " + juce::String (s, 2) + " s, "
                       + juce::String ((int) c) + " strings)");
        }

        // ===== a plug-in list kept from an earlier build still says Halo: registering replaces it with one Parhelion entry
        {
            auto p = fx::create ("fx.halo");
            juce::PluginDescription stale;
            if (p != nullptr) p->fillInPluginDescription (stale);
            stale.name = oldName;
            stale.descriptiveName = oldName + " (Tonkori)";
            juce::KnownPluginList list;
            list.addType (stale);
            fx::registerAll (list);
            fx::registerAll (list);
            int count = 0, haloNamed = 0;
            for (auto& t : list.getTypes())
            {
                if (t.fileOrIdentifier == "tonkori:fx.halo") ++count;
                if (t.name == oldName) ++haloNamed;
            }
            auto now = list.getTypeForFile ("tonkori:fx.halo");
            check (count == 1 && haloNamed == 0 && now != nullptr && now->name == newName,
                   "Parhelion: a plug-in list kept from a build where it was Halo becomes a single Parhelion entry (" + juce::String (count) + " entries)");
        }

        // ===== search: by "parhelion" and by "halo"; another vendor's Halo is found by its own name only
        {
            auto p = fx::create ("fx.halo");
            tonkori::plugins::Entry e;
            if (p != nullptr) p->fillInPluginDescription (e.preferred);
            e.name = e.preferred.name;
            e.vendor = "Tonkori";
            e.category = e.preferred.category;
            tonkori::plugins::Entry other;
            other.name = "Reverb Plus";
            other.vendor = "Someone";
            other.preferred.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/Reverb Plus.vst3";
            other.preferred.descriptiveName = "Halo-style shimmer";
            check (tonkori::plugins::matches (e, "parhelion") && tonkori::plugins::matches (e, "halo") && tonkori::plugins::matches (e, "Halo")
                       && ! tonkori::plugins::matches (other, "halo") && tonkori::plugins::matches (other, "reverb"),
                   "Parhelion: Search Plug-ins finds it by \"parhelion\" and by \"halo\"; another vendor's plug-in is searched by its name as before");
        }

        // ===== the presets and the chain that used Halo as the product's name: renamed, no factory name says Halo or
        // Parhelion, and every old name still loads the same preset (templates and saved work name presets this way)
        {
            const auto presets = fx::libraryPresets ("fx.halo");
            juce::StringArray naming;
            for (auto& pr : presets) if (namesHalo (pr.name)) naming.add (pr.name);
            for (auto& c : tonkori::chains::factoryChains()) if (namesHalo (c.name)) naming.add (c.name);
            check (naming.isEmpty(), "Parhelion: no factory preset or chain is named after the product (" + naming.joinIntoString (", ") + ")");

            const juce::StringArray old { "Sitar Halo", "Ducked Vocal Halo", "Tight Pluck Halo", "Major Pentatonic Halo" };
            juce::StringArray loaded, failed;
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("parhelion old preset names.tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            auto* track = te::getAudioTracks (*edit)[0];
            for (auto& o : old)
            {
                const fx::Preset* answer = nullptr;
                int answering = 0;
                for (auto& pr : presets) if (pr.answersTo (o)) { answer = &pr; ++answering; }
                const auto before = track->pluginList.size();
                const auto oldUtf8 = o.toStdString();
                tonkori::templates::detail::insert (*edit, track->pluginList, { "fx.halo", oldUtf8.c_str() }, 0);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                auto* proc = track->pluginList.size() > before ? builtIn (track->pluginList[0]) : nullptr;
                const auto now = proc != nullptr ? proc->currentPresetName() : juce::String();
                if (answering == 1 && answer->name != o && now == answer->name) loaded.add (o + " -> " + now);
                else failed.add (o + " (" + juce::String (answering) + " answer, loaded \"" + now + "\")");
            }
            check (failed.isEmpty() && loaded.size() == old.size(),
                   "Parhelion: every preset name that said Halo loads its renamed preset (" + (failed.isEmpty() ? loaded.joinIntoString ("; ") : failed.joinIntoString ("; ")) + ")");

            const auto* chain = tonkori::chains::find ("Piano Pedal Halo");
            const auto* same = chain != nullptr ? tonkori::chains::find (chain->name) : nullptr;
            int added = 0;
            if (chain != nullptr)
            {
                auto e2 = te::createEmptyEdit (engine, dir.getChildFile ("parhelion old chain name.tracktionedit"));
                e2->ensureNumberOfAudioTracks (1);
                added = tonkori::chains::addToTrack (*te::getAudioTracks (*e2)[0], *chain, nullptr);
            }
            check (chain != nullptr && same == chain && chain->name != "Piano Pedal Halo" && chain->formerly.contains ("Piano Pedal Halo")
                       && added == (int) chain->inserts.size(),
                   "Parhelion: the chain Piano Pedal Halo is found by its old name, now " + (chain != nullptr ? chain->name : juce::String ("missing"))
                       + ", and puts all " + juce::String (added) + " of its processors on a track");
        }
    }
}
