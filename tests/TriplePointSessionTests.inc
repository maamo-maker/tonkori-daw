// Included by EngineSelfTest.cpp, after TriplePointTests.inc. Group 141, the session half: Triple Point in a session.
// A session saved while it was called Kelvin opens with it running under the new name and its exact temperature;
// its insert slot shows the emblem before the name (a built-in without an emblem shows none); Search Plug-ins finds
// it by "triple", "ocean water" and "kelvin", while other plug-ins' search is as it was.

namespace triplepointtest
{
    inline fx::Processor* builtIn (te::Plugin* p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (p)) return dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance());
        return nullptr;
    }

    inline void sessionTests (te::Engine& engine, const juce::File& dir)
    {
        // ===== a session saved with Kelvin: it loads, under the new name, at the exact temperature it was saved at
        {
            const double T = 1234.5678901234567;                                  // not a float: only the exact double survives
            auto file = dir.getChildFile ("triple point saved as kelvin.tracktionedit");
            file.deleteFile();
            {
                auto edit = te::createEmptyEdit (engine, file);
                edit->ensureNumberOfAudioTracks (1);
                tonkori::EngineProfile::applyToEdit (*edit);
                auto p = fx::create ("fx.kelvin");
                juce::PluginDescription d;
                if (p != nullptr) p->fillInPluginDescription (d);
                auto plug = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
                te::getAudioTracks (*edit)[0]->pluginList.insertPlugin (plug, 0, nullptr);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
                if (auto* proc = builtIn (plug.get())) fx::kelvinSetForTest (*proc, T);
                te::EditFileOperations (*edit).save (true, true, false);
            }

            // the file as a build before the rename wrote it: the plug-in's name is Kelvin
            int renamed = 0;
            if (auto xml = juce::parseXML (file))
            {
                std::function<void (juce::XmlElement&)> walk = [&] (juce::XmlElement& e)
                {
                    if (e.hasTagName ("PLUGIN") && e.getStringAttribute ("filename") == "tonkori:fx.kelvin") { e.setAttribute ("name", "Kelvin"); ++renamed; }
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
                        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (pl); ext != nullptr && ext->desc.fileOrIdentifier == "tonkori:fx.kelvin") found = pl;
            auto* proc = builtIn (found);
            const double back = proc != nullptr ? fx::kelvinExactForTest (*proc) : -1.0;
            check (renamed == 1 && found != nullptr && proc != nullptr && found->getName() == shortName && back == T,
                   "Triple Point: a session saved while it was Kelvin opens with it running, named Triple Point, at the exact temperature saved ("
                       + juce::String (renamed) + " renamed, " + (found != nullptr ? found->getName() : juce::String ("not found")) + ", " + juce::String (back, 13) + " K)");

            // ===== its insert slot: the emblem between the dot and the name, in the name's colour; a built-in without one, none
            if (again != nullptr && found != nullptr)
            {
                tonkori::ui::LookAndFeel lnf;
                juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
                tonkori::ui::InsertSlot slot (*found);
                slot.setSize (130, 20);
                const auto e = slot.emblemArea();
                auto img = slot.createComponentSnapshot (slot.getLocalBounds(), true, 1.0f);
                const auto atDot = img.getPixelAt (juce::roundToInt (e.getX() + 0.45f * e.getWidth()), juce::roundToInt (e.getY() + 0.60f * e.getHeight()));
                const auto corner = img.getPixelAt (juce::roundToInt (e.getRight()) - 1, juce::roundToInt (e.getBottom()) - 1);

                auto eqDesc = juce::PluginDescription();
                if (auto eq = fx::create ("eq.parametric")) eq->fillInPluginDescription (eqDesc);
                auto eqPlug = again->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, eqDesc);
                te::getAudioTracks (*again)[0]->pluginList.insertPlugin (eqPlug, 1, nullptr);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
                tonkori::ui::InsertSlot eqSlot (*eqPlug);
                eqSlot.setSize (130, 20);
                check (! e.isEmpty() && e.getX() >= 20.0f && e.getHeight() >= 10.0f && e.getRight() < 50.0f && distance (atDot, corner) > 80
                           && eqSlot.emblemArea().isEmpty(),
                       "Triple Point: its insert slot draws the emblem between the bypass dot and the name; a built-in without an emblem draws none");
                juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
            }
        }

        // ===== search: by its name, its full title and its former name; other plug-ins' search unchanged
        {
            auto p = fx::create ("fx.kelvin");
            tonkori::plugins::Entry e;
            if (p != nullptr) p->fillInPluginDescription (e.preferred);
            e.name = e.preferred.name;
            e.vendor = "Tonkori";
            e.category = e.preferred.category;
            tonkori::plugins::Entry other;
            other.name = "Thermostat";
            other.vendor = "Someone";
            other.preferred.fileOrIdentifier = "/Library/Audio/Plug-Ins/VST3/Thermostat.vst3";
            other.preferred.descriptiveName = "Kelvin-style warmth";
            check (tonkori::plugins::matches (e, "triple") && tonkori::plugins::matches (e, "ocean water") && tonkori::plugins::matches (e, "kelvin")
                       && ! tonkori::plugins::matches (other, "kelvin") && tonkori::plugins::matches (other, "thermo"),
                   "Triple Point: Search Plug-ins finds it by \"triple\", \"ocean water\" and \"kelvin\"; another vendor's plug-in is searched by name as before");
        }
    }
}
