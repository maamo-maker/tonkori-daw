// Included by EngineSelfTest.cpp. Build 42: automation shapes in a selection, the pencil's steps on the grid,
// a segment moved whole, and what the engine plays from a drawn shape.

#include "model/Automation.h"

#include "model/SessionFiles.h"

namespace reappeartest
{
    /** A file missing when a session pointed at it, then put back at the same path: importing it must read it, not report it unreadable. */
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto f = dir.getChildFile ("reappears.wav");
        f.deleteFile();
        te::AudioFile before (engine, f);
        const bool missingSeen = ! before.isValid();                         // the engine now remembers "unreadable" at this path
        writeWav (f, sine (48000.0, 1.0, 1000.0, -6.0), 48000.0, 24);
        const bool stale = ! te::AudioFile (engine, f).isValid();
        const auto now = tonkori::session::freshAudioFile (engine, f);
        check (missingSeen && now.isValid() && std::abs (now.getLength() - 1.0) < 1e-3,
               "Import: a file that was missing when the engine last looked and is back at the same path is read again (it was "
                   + juce::String (stale ? "still remembered as unreadable" : "already fresh") + " without the second look)");
    }
}

#include "model/Routing.h"

namespace fullchaintest
{
    /** A send asked of a track whose chain is full: none is made, nothing dangles, the chain is as it was. */
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        auto edit = newEdit (engine, dir, "full-chain", 1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto* bus = tonkori::routing::createBus (*edit);
        int guard = 0;
        while (t->pluginList.canInsertPlugin() && ++guard < 200)
            t->pluginList.insertPlugin (edit->getPluginCache().createNewPlugin (te::VolumeAndPanPlugin::xmlTypeName, {}), -1, nullptr);
        const int before = t->pluginList.size();
        auto* s = bus != nullptr ? tonkori::routing::addSend (*t, tonkori::routing::busNumberOf (*bus), true, -6.0f) : nullptr;
        check (bus != nullptr && ! t->pluginList.canInsertPlugin() && s == nullptr && t->pluginList.size() == before && tonkori::routing::findSend (*t, tonkori::routing::busNumberOf (*bus)) == nullptr,
               "Sends: a track whose chain is full (" + juce::String (before) + " plug-ins) gets no send, and nothing is handed back for one");
    }
}

#include "ui/MenuKeys.h"

namespace menukeystest
{
    /** Which shortcuts the macOS menu bar may take for itself (ui/MenuKeys.h): never a key a text box needs, unless it is
        held with Command or Ctrl. The left arrow was "Nudge Left" in the menu bar, and so never moved the caret in the name
        box of a Save dialog. */
    inline void tests()
    {
        using K = juce::KeyPress;
        using M = juce::ModifierKeys;
        namespace tk = tonkori::keys;
        int wrong = 0, cases = 0;
        juce::StringArray said;
        auto must = [&] (const K& k, bool menuMayTake)
        {
            ++cases;
            if (tk::menuBarMayTake (k) != menuMayTake) { ++wrong; said.add (k.getTextDescription()); }
        };
        // what a text box needs: plain, with Shift (selecting) and with Option (by the word)
        for (int code : { K::leftKey, K::rightKey, K::upKey, K::downKey, K::homeKey, K::endKey, K::pageUpKey, K::pageDownKey,
                          K::returnKey, K::tabKey, K::escapeKey, K::backspaceKey, K::deleteKey })
        {
            must (K (code), false);
            must (K (code, M::shiftModifier, 0), false);
            must (K (code, M::altModifier, 0), false);
            must (K (code, M::commandModifier, 0), true);
            must (K (code, M::ctrlModifier | M::shiftModifier, 0), true);
        }
        // what reaches a text box before the menu bar anyway, and what a text box has no use for
        for (int code : { (int) K::spaceKey, (int) 's', (int) 'm', (int) '1', (int) '+', K::F1Key, K::F9Key })
        {
            must (K (code), true);
            must (K (code, M::shiftModifier, 0), true);
            must (K (code, M::commandModifier | M::altModifier, 0), true);
        }
        must (K(), true);                                    // a command with no key at all
        check (wrong == 0, juce::String ("Menu bar keys: the arrows, Home, End, Page Up/Down, Return, Tab, Esc and Delete are withheld from the macOS menu bar ")
                           + "unless held with Command or Ctrl (plain, with Shift, with Option); Space, letters, digits and function keys are not ("
                           + (wrong == 0 ? juce::String (cases) + " cases" : juce::String (wrong) + " wrong: " + said.joinIntoString (", ")) + ")");

        // a plug-in's window: takes only the withheld keys, only while the host has the keyboard there
        struct Count : juce::KeyListener { int n = 0; bool keyPressed (const K&, juce::Component*) override { ++n; return true; } } app;
        auto& win = tk::PluginWindowKeys::instance();
        auto* before = tk::appShortcuts();
        tk::appShortcuts() = &app;
        tk::hostHasKeyboardForTests() = true;
        const bool takesHome = win.keyPressed (K (K::homeKey), nullptr), takesAltLeft = win.keyPressed (K (K::leftKey, M::altModifier, 0), nullptr);
        const bool leavesSpace = ! win.keyPressed (K (K::spaceKey), nullptr), leavesCmdLeft = ! win.keyPressed (K (K::leftKey, M::commandModifier, 0), nullptr);
        const int ran = app.n;
        tk::hostHasKeyboardForTests() = false;
        const bool leavesToPlugin = ! win.keyPressed (K (K::homeKey), nullptr) && ! win.keyPressed (K (K::leftKey), nullptr) && app.n == ran;
        tk::hostHasKeyboardForTests().reset();
        const bool noFocusNoKey = ! win.keyPressed (K (K::homeKey), nullptr);       // no window to ask: nothing taken
        tk::appShortcuts() = nullptr;
        tk::hostHasKeyboardForTests() = true;
        const bool noAppNoKey = ! win.keyPressed (K (K::homeKey), nullptr);         // the DAW gone: nothing taken
        tk::hostHasKeyboardForTests().reset();
        tk::appShortcuts() = before;
        check (takesHome && takesAltLeft && leavesSpace && leavesCmdLeft && ran == 2 && leavesToPlugin && noFocusNoKey && noAppNoKey,
               juce::String ("Plug-in window keys: Home and Option-Left run their commands while Tonkori has the keyboard there (") + juce::String (ran)
               + " of 2); Space and Command-Left stay the menu bar's (" + (leavesSpace && leavesCmdLeft ? "yes" : "no")
               + "); with the keyboard in the plug-in's own view they are left to the plug-in (" + (leavesToPlugin ? "yes" : "no") + ")");
    }
}

#include "plugins/BundledPlugins.h"

namespace bundledtest
{
    /** Tonkori Notes from inside the app: installed for the user, unless the installer put the same build in the
        folders for every user (then a user copy would only be a duplicate, and an earlier one of ours goes). */
    inline void tests (const juce::File& dir)
    {
        namespace bp = tonkori::plugins::bundled;
        auto root = dir.getChildFile ("bundled"); root.deleteRecursively();
        auto makeBundle = [] (const juce::File& b, const juce::String& build)
        {
            b.getChildFile ("Contents/MacOS").createDirectory();
            b.getChildFile ("Contents/Info.plist").replaceWithText ("<plist>" + build + "</plist>");
            b.getChildFile ("Contents/MacOS/Tonkori Notes").replaceWithText ("binary " + build);
        };
        auto src = root.getChildFile ("app"), user = root.getChildFile ("user"), system = root.getChildFile ("system");
        for (auto& it : bp::items()) makeBundle (src.getChildFile (it.folder).getChildFile (it.bundleName), "44");
        auto userDir = [user] (const juce::String& f) { return user.getChildFile (f); };
        auto systemDir = [system] (const juce::String& f) { return system.getChildFile (f); };

        // no installer copy: the user gets one
        auto changed = bp::installOrUpdate (src, userDir, systemDir);
        const bool installed = changed.size() == 2 && user.getChildFile ("VST3/Tonkori Notes.vst3/Contents/Info.plist").loadFileAsString().contains ("44");
        // the installer then puts the same build for every user: the user's copy goes
        for (auto& it : bp::items()) makeBundle (system.getChildFile (it.folder).getChildFile (it.bundleName), "44");
        changed = bp::installOrUpdate (src, userDir, systemDir);
        const bool removed = changed.size() == 2 && changed[0].startsWith ("removed ") && ! user.getChildFile ("VST3/Tonkori Notes.vst3").exists()
                             && ! user.getChildFile ("Components/Tonkori Notes.component").exists();
        // and nothing more happens next time
        const bool quiet = bp::installOrUpdate (src, userDir, systemDir).isEmpty();
        // an app newer than the installer's copy installs its own again
        for (auto& it : bp::items()) makeBundle (src.getChildFile (it.folder).getChildFile (it.bundleName), "45");
        changed = bp::installOrUpdate (src, userDir, systemDir);
        const bool newer = changed.size() == 2 && user.getChildFile ("Components/Tonkori Notes.component/Contents/Info.plist").loadFileAsString().contains ("45");
        check (installed && removed && quiet && newer,
               juce::String ("Tonkori Notes: installed for the user with no installer copy (") + (installed ? "yes" : "no") + "); left to the installer's copy of the same build, the user's taken away ("
                   + (removed ? "yes" : "no") + "); then nothing (" + (quiet ? "yes" : "no") + "); a newer app installs its own again (" + (newer ? "yes" : "no") + ")");
        root.deleteRecursively();
    }
}

namespace autoshapetest
{
    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        namespace au = tonkori::automation;
        const double fs = 48000.0;
        auto src = dir.getChildFile ("shape_sine.wav");
        writeWav (src, sine (fs, 3.0, 1000.0, -6.0), fs, 32);
        auto edit = newEdit (engine, dir, "automation-shapes", 1);
        auto* t = te::getAudioTracks (*edit)[0];
        t->insertWaveClip ("sine", src, { { 0_tp, te::TimePosition::fromSeconds (3.0) } }, false);
        auto* vol = au::volumeOf (*t);
        auto* pan = au::panOf (*t);
        check (vol != nullptr && pan != nullptr, "Shapes: the track's volume and pan are automatable");
        if (vol == nullptr || pan == nullptr) return;
        auto* um = &edit->getUndoManager();
        auto& c = pan->getCurve();
        auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        auto normAt = [&] (te::AutomatableParameter& p, double s) { return au::toNorm (p, au::valueAt (p, sec (s))); };
        auto near = [] (float a, float b, float tol = 0.02f) { return std::abs (a - b) <= tol; };

        // the curve before and after a range is kept
        au::addPoint (*pan, sec (0.0), au::fromNorm (*pan, 0.5f), um);
        au::addPoint (*pan, sec (10.0), au::fromNorm (*pan, 0.5f), um);
        edit->getUndoManager().beginNewTransaction ("rise");
        const int before = c.getNumPoints();
        au::drawShape (*pan, { sec (1.0), sec (3.0) }, au::Shape::rise, 0.0f, 1.0f, 1, um);
        check (near (normAt (*pan, 1.0), 0.0f) && near (normAt (*pan, 2.0), 0.5f) && near (normAt (*pan, 3.0), 1.0f),
               "Shapes: Rise goes from the bottom to the top across the selection (" + juce::String (normAt (*pan, 1.0), 2) + ", "
                   + juce::String (normAt (*pan, 2.0), 2) + ", " + juce::String (normAt (*pan, 3.0), 2) + ")");
        check (near (normAt (*pan, 0.5), 0.5f) && near (normAt (*pan, 3.5), 0.5f),
               "Shapes: the curve outside the selection keeps its value (centre before and after)");
        edit->getUndoManager().beginNewTransaction ("after rise");
        edit->getUndoManager().undo();
        check (c.getNumPoints() == before && near (normAt (*pan, 2.0), 0.5f), "Shapes: one undo takes the whole shape away");

        // the cyclic shapes, two cycles across four seconds
        const te::TimeRange four (sec (1.0), sec (5.0));
        au::drawShape (*pan, four, au::Shape::sine, 0.0f, 1.0f, 2, um);
        check (near (normAt (*pan, 1.5), 1.0f) && near (normAt (*pan, 2.5), 0.0f) && near (normAt (*pan, 3.5), 1.0f) && near (normAt (*pan, 4.0), 0.5f),
               "Shapes: Sine, two cycles: tops at a quarter, bottoms at three quarters of each cycle");
        au::drawShape (*pan, four, au::Shape::square, 0.0f, 1.0f, 2, um);
        check (near (normAt (*pan, 1.3), 1.0f) && near (normAt (*pan, 1.99), 1.0f) && near (normAt (*pan, 2.01), 0.0f) && near (normAt (*pan, 2.9), 0.0f)
                   && near (normAt (*pan, 3.2), 1.0f) && near (normAt (*pan, 4.9999), 0.0f),
               "Shapes: Square, two cycles: flat tops and bottoms, edges a millisecond wide, no spike at the end ("
                   + juce::String (normAt (*pan, 4.99), 3) + ", " + juce::String (normAt (*pan, 4.9999), 3) + ", " + juce::String (normAt (*pan, 5.0), 3) + ")");
        {
            const int once = c.getNumPoints();
            au::drawShape (*pan, four, au::Shape::square, 0.0f, 1.0f, 2, um);
            check (c.getNumPoints() == once && near (normAt (*pan, 0.5), 0.5f), "Shapes: drawn again in the same place, a shape replaces the last one, edges and all ("
                                                                                    + juce::String (once) + " points, then " + juce::String (c.getNumPoints()) + ")");
        }
        au::drawShape (*pan, four, au::Shape::saw, 0.0f, 1.0f, 2, um);
        check (near (normAt (*pan, 2.0), 0.5f) && near (normAt (*pan, 2.95), 0.975f) && near (normAt (*pan, 3.05), 0.025f),
               "Shapes: Saw, two cycles: each tooth rises and falls back at its end");
        au::drawShape (*pan, four, au::Shape::triangle, 0.25f, 0.75f, 2, um);
        check (near (normAt (*pan, 1.0), 0.25f) && near (normAt (*pan, 2.0), 0.75f) && near (normAt (*pan, 2.5), 0.5f) && near (normAt (*pan, 3.0), 0.25f),
               "Shapes: Triangle between a quarter and three quarters keeps to that range");
        au::drawShape (*pan, four, au::Shape::sCurve, 0.0f, 1.0f, 1, um);
        check (near (normAt (*pan, 1.4), 0.024f, 0.03f) && near (normAt (*pan, 3.0), 0.5f) && near (normAt (*pan, 4.6), 0.976f, 0.03f),
               "Shapes: S-curve leaves and arrives gently, passing the middle halfway");
        check (near (normAt (*pan, 0.5), 0.5f) && near (normAt (*pan, 6.0), 0.5f), "Shapes: after five shapes in the same place the curve around it is untouched");

        // the pencil on the grid: flat steps, cell by cell
        au::drawSteps (*pan, { { sec (6.0), sec (6.5) }, { sec (6.5), sec (7.0) }, { sec (7.0), sec (7.5) } }, { 0.2f, 0.8f, 0.4f }, um);
        check (near (normAt (*pan, 6.05), 0.2f) && near (normAt (*pan, 6.49), 0.2f) && near (normAt (*pan, 6.51), 0.8f) && near (normAt (*pan, 6.99), 0.8f)
                   && near (normAt (*pan, 7.25), 0.4f),
               "Steps: each grid cell holds its own value from edge to edge");
        check (near (normAt (*pan, 8.0), 0.5f), "Steps: after the last cell the curve returns to what it was");

        // a segment moved whole: both ends together, stopping at the edge of the range
        c.clear (um);
        au::addPoint (*pan, sec (0.0), au::fromNorm (*pan, 0.3f), um);
        au::addPoint (*pan, sec (2.0), au::fromNorm (*pan, 0.6f), um);
        au::addPoint (*pan, sec (4.0), au::fromNorm (*pan, 0.1f), um);
        au::moveSegment (*pan, 0, 0.2f, { 0.3f, 0.6f }, um);
        check (near (normAt (*pan, 0.0), 0.5f) && near (normAt (*pan, 2.0), 0.8f) && near (normAt (*pan, 4.0), 0.1f),
               "Segment: up by a fifth moves both its ends and leaves the next point");
        au::moveSegment (*pan, 0, 0.9f, { 0.3f, 0.6f }, um);
        check (near (normAt (*pan, 0.0), 0.7f) && near (normAt (*pan, 2.0), 1.0f), "Segment: a move past the top stops there, the slope kept");
        au::moveSegment (*pan, 0, -0.9f, { 0.3f, 0.6f }, um);
        check (near (normAt (*pan, 0.0), 0.0f) && near (normAt (*pan, 2.0), 0.3f), "Segment: a move past the bottom stops there, the slope kept");
        check (c.getPointTime (0) == sec (0.0) && c.getPointTime (1) == sec (2.0), "Segment: moving a segment never moves it in time");

        // a value typed as the lane shows it
        auto typedDb = [&] (const char* text) { auto v = au::valueFromText (*vol, text); return v ? te::volumeFaderPositionToDB (*v) : 999.0f; };
        check (std::abs (typedDb ("-6") + 6.0f) < 0.01f && std::abs (typedDb ("-6.5 dB") + 6.5f) < 0.01f && std::abs (typedDb ("+3") - 3.0f) < 0.01f
                   && std::abs (typedDb ("0.0 dB")) < 0.01f,
               "Typed values: a fader point takes -6, -6.5 dB, +3 and 0.0 dB as typed (" + juce::String (typedDb ("-6"), 3) + ", " + juce::String (typedDb ("-6.5 dB"), 3) + ")");
        check (! au::valueFromText (*vol, "loud").has_value() || vol->stringToValueFunction != nullptr, "Typed values: words without a figure are not guessed at");
        {
            auto proc = tonkori::fx::create ("fx.echo");
            juce::PluginDescription d; proc->fillInPluginDescription (d);
            auto pl = edit->getPluginCache().createNewPlugin (te::ExternalPlugin::xmlTypeName, d);
            t->pluginList.insertPlugin (pl, 0, nullptr);
            te::AutomatableParameter* mix = nullptr;
            for (auto* prm : pl->getAutomatableParameters()) if (prm->getParameterName() == "Mix") mix = prm;
            if (mix != nullptr)
            {
                const auto v = au::valueFromText (*mix, "40 %");
                check (v.has_value() && mix->valueToString (*v).getDoubleValue() == 40.0,
                       "Typed values: an effect's mix takes 40 % and shows 40 % (" + (v ? mix->valueToString (*v) : juce::String ("nothing")) + ")");
            }
            else check (false, "Typed values: the echo has a Mix parameter");
            pl->deleteFromParent();
        }

        // the A button: no lanes chosen yet opens one for each automated parameter; then it folds and unfolds them, keeping the choice
        {
            au::setLaneKeys (*t, {});
            au::addPoint (*pan, sec (1.0), au::fromNorm (*pan, 0.2f), um);
            au::toggleLanes (*t);
            const auto opened = au::lanes (*t);
            check (opened.size() == 1 && opened[0] == pan && ! au::folded (*t), "A button: with no lanes chosen, it opens the automated parameter's lane (pan here)");
            au::toggleLanes (*t);
            check (au::folded (*t) && au::lanes (*t).size() == 1, "A button: a second press folds the lanes away and keeps which they were");
            au::show (*t, *vol, true);
            check (! au::folded (*t) && au::lanes (*t).size() == 2, "A button: showing a lane from a menu unfolds them");
            c.clear (um);
            au::setLaneKeys (*t, {});
            au::toggleLanes (*t);
            check (au::lanes (*t).size() == 1 && au::lanes (*t)[0] == vol, "A button: with nothing automated, it opens the volume");
        }

        // automation that goes with a clip
        {
            c.clear (um); vol->getCurve().clear (um);
            au::addPoint (*pan, sec (0.0), au::fromNorm (*pan, 0.5f), um);
            au::addPoint (*pan, sec (2.0), au::fromNorm (*pan, 0.5f), um);
            au::addPoint (*pan, sec (2.5), au::fromNorm (*pan, 0.9f), um);           // inside the clip (2 to 4 s): a lift to 0.9
            au::addPoint (*pan, sec (3.5), au::fromNorm (*pan, 0.1f), um);           // and a dip to 0.1
            au::addPoint (*pan, sec (4.0), au::fromNorm (*pan, 0.5f), um);
            au::addPoint (*pan, sec (12.0), au::fromNorm (*pan, 0.3f), um);          // what is around where it lands
            const double atLift = normAt (*pan, 2.5), atDip = normAt (*pan, 3.5);
            const double landBefore = normAt (*pan, 7.0), landAfter = normAt (*pan, 11.0);
            const int n = au::carry (*pan, *pan, { sec (2.0), sec (4.0) }, te::TimeDuration::fromSeconds (6.0), false, um);
            check (n > 0 && near (normAt (*pan, 8.5), (float) atLift) && near (normAt (*pan, 9.5), (float) atDip),
                   "Clip automation: moved 6 s later, the lift and the dip land with it (" + juce::String (normAt (*pan, 8.5), 2) + ", " + juce::String (normAt (*pan, 9.5), 2) + ")");
            check (near (normAt (*pan, 3.0), 0.5f) && near (normAt (*pan, 2.5), 0.5f),
                   "Clip automation: where the clip was, the curve runs on as around it (" + juce::String (normAt (*pan, 3.0), 2) + ")");
            check (near (normAt (*pan, 7.0), (float) landBefore, 0.005f) && near (normAt (*pan, 11.0), (float) landAfter, 0.005f),
                   "Clip automation: the curve around where it lands is as it was (" + juce::String (normAt (*pan, 7.0), 3) + " and " + juce::String (normAt (*pan, 11.0), 3) + ")");
            const int nc = au::carry (*pan, *pan, { sec (8.0), sec (10.0) }, te::TimeDuration::fromSeconds (-7.0), true, um);
            check (nc > 0 && near (normAt (*pan, 1.5), (float) atLift) && near (normAt (*pan, 2.5), (float) atDip) && near (normAt (*pan, 8.5), (float) atLift),
                   "Clip automation: copied back to 1 s, it is in both places");
            c.clear (um);
        }

        // what is drawn is what plays: a square on the volume, -6 dBFS against silence (pan back in the centre)
        c.clear (um);
        pan->setParameter (0.0f, juce::sendNotificationSync);
        au::drawShape (*vol, { sec (0.2), sec (2.2) }, au::Shape::square, 0.0f, au::toNorm (*vol, te::decibelsToVolumeFaderPosition (0.0f)), 2, um);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        auto out = renderTracks (engine, *edit, { t }, dir.getChildFile ("shape_out.wav"), fs, 2.6);
        auto levelAt = [&] (double s)
        {
            const int a = (int) (s * fs) - 600, n = 1200;
            double sum = 0;
            for (int i = a; i < a + n; ++i) sum += (double) out.getSample (0, i) * out.getSample (0, i);
            return juce::Decibels::gainToDecibels (std::sqrt (sum / n) * std::sqrt (2.0), -150.0);
        };
        const double hi1 = levelAt (0.45), lo1 = levelAt (0.95), hi2 = levelAt (1.45), lo2 = levelAt (1.95);
        check (std::abs (hi1 - (-6.0)) < 1.0 && std::abs (hi2 - (-6.0)) < 1.0 && lo1 < -60.0 && lo2 < -60.0,
               "Shapes: a square drawn on the volume plays as drawn (" + juce::String (hi1, 1) + ", " + juce::String (lo1, 1) + ", "
                   + juce::String (hi2, 1) + ", " + juce::String (lo2, 1) + " dB)");
    }
}
