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
        // it stays off the graph (a bypassed Tonkori effect keeps processing, to cross back in without a click: switching
        // every resting effect on would cost the CPU of each), and its own Bypass is set so its window says so too
        check (moved == 1 && ! plug->isEnabled() && own->getValue() >= 0.5f && bp::isBypassed (*plug),
               "Bypass: opening such a session sets the effect's own Bypass so its window agrees, and leaves it off the graph (moved " + juce::String (moved) + ")");
        bp::toggle (*plug);
        check (! bp::isBypassed (*plug) && plug->isEnabled() && own->getValue() < 0.5f, "Bypass: and one switch then brings it back in");
        edit->getUndoManager().undo();
        check (! plug->isEnabled() && own->getValue() >= 0.5f, "Bypass: Undo puts it back to rest, off the graph, its window still saying Bypass");

        // the Classic Console's modules rest the same way: off the graph, their window saying Bypass; a swap keeps the
        // rest; the console's switch brings one in and Undo puts it back to rest (group 57's swap failed on Build 71's
        // first run: the swap moved the rest onto the new module's own Bypass and switched it on)
        {
            namespace cs = tonkori::console;
            edit->ensureNumberOfAudioTracks (2);
            auto* t2 = te::getAudioTracks (*edit)[1];
            cs::preload (*t2);
            auto* dyn = cs::moduleOf (*t2, cs::Slot::dyn);
            const bool rests = dyn != nullptr && ! dyn->isEnabled() && ownParam (*dyn) != nullptr && ownParam (*dyn)->getValue() >= 0.5f && bp::isBypassed (*dyn);
            check (rests, "Bypass: a Classic Console module rests off the graph, and its window says Bypass");
            edit->getUndoManager().beginNewTransaction ("swap");
            auto* swapped = cs::swap (*t2, cs::Slot::dyn, "dyn.opto");
            check (swapped != nullptr && ! swapped->isEnabled() && ownParam (*swapped) != nullptr && ownParam (*swapped)->getValue() >= 0.5f,
                   "Bypass: a swapped module rests as the one it replaced, off the graph, its window saying Bypass");
            if (swapped != nullptr)
            {
                bp::set (*swapped, false);
                check (swapped->isEnabled() && ownParam (*swapped)->getValue() < 0.5f && ! bp::isBypassed (*swapped), "Bypass: the console's switch brings a resting module in");
                edit->getUndoManager().undo();
                check (! swapped->isEnabled() && ownParam (*swapped)->getValue() >= 0.5f, "Bypass: Undo puts the module back to rest");
            }
        }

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
