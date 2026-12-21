// Included by EngineSelfTest.cpp. One bypass per plug-in (group 196): the owner, 20 Dec, "Bypass on the plugin does not
// communicate with the console plugin bypass". Written before the fix.
//
//   A Tonkori effect: the console's switch and the effect window's Bypass are the same switch, each shows what the
//   other set; the console's is one undo step; it is kept with the session; a session that bypassed the effect with
//   the engine's flag (before Build 71) opens with the effect's own Bypass on, and still sounds bypassed.
//   Another maker's plug-in (here the engine's own) keeps the engine's flag.

namespace bypasstest
{
    namespace fx = tonkori::fx;
    namespace bp = tonkori::bypass;

    inline juce::RangedAudioParameter* ownParam (te::Plugin& p)
    {
        if (auto* ext = dynamic_cast<te::ExternalPlugin*> (&p))
            if (auto* pr = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
                return dynamic_cast<juce::RangedAudioParameter*> (pr->apvts.getParameter ("bypass"));
        return nullptr;
    }

    inline te::Plugin::Ptr addEffect (te::Edit& edit, te::AudioTrack& t, const char* id)
    {
        auto proc = fx::create (id);
        juce::PluginDescription d;
        if (proc != nullptr) proc->fillInPluginDescription (d);
        auto plug = edit.getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
        t.pluginList.insertPlugin (plug, 0, nullptr);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        return plug;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto folder = dir.getChildFile ("bypass");
        folder.deleteRecursively();
        folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Bypass.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*edit).save (true, true, false);
        auto* track = te::getAudioTracks (*edit)[0];
        auto plug = addEffect (*edit, *track, "eq.parametric");
        auto* own = plug != nullptr ? ownParam (*plug) : nullptr;
        if (own == nullptr) { check (false, "Bypass: a Tonkori effect could be put on a track"); return; }

        // the console's switch: the effect's own Bypass follows, and the window (which shows that parameter) with it
        bp::set (*plug, true);
        check (own->getValue() >= 0.5f && plug->isEnabled() && bp::isBypassed (*plug),
               "Bypass: the console's switch sets the effect's own Bypass (what its window shows), and the plug-in stays in the graph so the change is crossfaded");
        // the window's switch: the console shows it
        own->setValueNotifyingHost (0.0f);
        check (! bp::isBypassed (*plug), "Bypass: the window's switch is what the console shows (switched in)");
        own->setValueNotifyingHost (1.0f);
        check (bp::isBypassed (*plug), "Bypass: the window's switch is what the console shows (bypassed)");
        own->setValueNotifyingHost (0.0f);

        // one undo step
        bp::set (*plug, true);
        edit->getUndoManager().undo();
        check (! bp::isBypassed (*plug) && own->getValue() < 0.5f, "Bypass: Undo switches the effect back in");
        edit->getUndoManager().redo();
        check (bp::isBypassed (*plug) && own->getValue() >= 0.5f, "Bypass: Redo bypasses it again");

        // kept with the session
        te::EditFileOperations (*edit).save (true, true, false);
        {
            auto again = te::loadEditFromFile (engine, edit->editFileRetriever());
            again->getTransport().ensureContextAllocated();
            again->dispatchPendingUpdatesSynchronously();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
            te::Plugin* p2 = nullptr;
            for (auto* p : te::getAllPlugins (*again, false)) if (ownParam (*p) != nullptr) p2 = p;
            check (p2 != nullptr && bp::isBypassed (*p2) && ownParam (*p2)->getValue() >= 0.5f, "Bypass: saved and opened again, the effect is still bypassed");
        }

        // a session from before: the effect bypassed with the engine's flag
        bp::set (*plug, false);
        plug->setEnabled (false);
        check (bp::isBypassed (*plug), "Bypass: an effect switched off with the engine's flag (an older session) shows as bypassed");
        const int moved = bp::open (*edit);
        check (moved == 1 && plug->isEnabled() && own->getValue() >= 0.5f && bp::isBypassed (*plug),
               "Bypass: opening such a session moves it onto the effect's own Bypass (moved " + juce::String (moved) + ")");
        bp::toggle (*plug);
        check (! bp::isBypassed (*plug) && plug->isEnabled() && own->getValue() < 0.5f, "Bypass: and one switch then brings it back in");

        // another maker's plug-in keeps the engine's flag
        {
            auto other = edit->getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {});
            track->pluginList.insertPlugin (other, 0, nullptr);
            bp::set (*other, true);
            check (! other->isEnabled() && bp::isBypassed (*other), "Bypass: a plug-in that is not Tonkori's uses the engine's switch");
            edit->getUndoManager().undo();
            check (other->isEnabled(), "Bypass: and its switch is one undo step too");
        }
    }
}
