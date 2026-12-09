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
