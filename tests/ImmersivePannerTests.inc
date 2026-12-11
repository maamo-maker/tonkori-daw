// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 4 (Build 54, lane C): the object panner and the position
// lanes. Written before the panner, as docs/DESIGN-IMMERSIVE.md section 4 and docs/SPRINT-NEXT-BRANCHES.md list them:
//   - an automated orbit puts the object at the expected position at five checked blocks, within 1e-4;
//   - every panner edit is undoable;
//   - Read, Touch, Latch, Write and Trim each work on a position lane;
//   - the window's helpers: snap to speakers, orbit and spin.

#include "../src/immersive/ImmersivePlugins.h"
#include "../src/immersive/Panner.h"
#include "../src/model/AutoModes.h"

namespace immersivepannertest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace pn = tonkori::panner;
    namespace am = tonkori::automodes;

    inline te::TimePosition sec (double s) { return te::TimePosition::fromSeconds (s); }
    inline void pumpFor (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    inline bool near (double a, double b, double tol = 1e-6) { return std::abs (a - b) <= tol; }

    inline juce::File monoFile (const juce::File& f, double seconds, double rate, bool dc)
    {
        f.deleteFile();
        juce::AudioBuffer<float> b (1, (int) (seconds * rate));
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, dc ? 0.5f : 0.25f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 440.0 * i / rate));
        juce::WavAudioFormat wav;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 1, 32, {}, 0)); w != nullptr)
            { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        return f;
    }

    inline juce::AudioBuffer<float> renderBus (te::Engine& engine, te::Edit& edit, double seconds, int channels, const juce::File& out)
    {
        auto* bus = ie::speakerBus (edit);
        if (bus == nullptr) return {};
        edit.getTransport().stop (false, false);
        pumpFor (100);                                      // the objects' lane copies made
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { bus });
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.channelConfig = te::ChannelConfiguration::discreteChannels (channels);
        p.ditheringEnabled = false;
        out.deleteFile();
        double r = 0;
        return readAll (te::Renderer::renderToFile ("panner", p), r);
    }

    inline im::Position cart (double x, double y, double z) { im::Position p; p.cartesian = true; p.x = x; p.y = y; p.z = z; return p; }
    inline im::Position polar (double az, double el, double d) { im::Position p; p.cartesian = false; p.azimuth = az; p.elevation = el; p.distance = d; return p; }
    inline bool sameXyz (const im::Position& a, const im::Position& b, double tol = 1e-6) { return near (a.x, b.x, tol) && near (a.y, b.y, tol) && near (a.z, b.z, tol); }

    /** One turn towards positive azimuth (counter-clockwise seen from above) from `startAz`, radius r, at height z. */
    inline im::Position orbitAt (double t, double t0, double t1, double turns, double r, double startAz, double z)
    {
        const double az = juce::degreesToRadians (startAz) + juce::MathConstants<double>::twoPi * turns * (t - t0) / (t1 - t0);
        return cart (-r * std::sin (az), r * std::cos (az), z);
    }

    /** The engine's audio thread, as the app's device runs it: blocks of 512 at 96 kHz on a thread of its own, in real
        time (the engine stamps what it records with the playhead's time, which it estimates from the clock). */
    struct Player
    {
        te::Edit& edit;
        std::atomic<bool> stopping { false };
        std::thread audio;

        explicit Player (te::Edit& e) : edit (e)
        {
            auto& hosted = edit.engine.getDeviceManager().getHostedAudioDeviceInterface();
            hosted.prepareToPlay (96000.0, 512);
            pumpFor (50);
            audio = std::thread ([this, &hosted]
            {
                juce::AudioBuffer<float> buf (2, 512);
                juce::MidiBuffer midi;
                auto next = std::chrono::steady_clock::now();
                while (! stopping.load())
                {
                    buf.clear();
                    hosted.processBlock (buf, midi);
                    std::this_thread::sleep_until (next);
                    next += std::chrono::microseconds (5333);                            // 512 samples at 96 kHz
                    // fallen behind (a busy machine): carry on from now rather than race through the backlog, as a
                    // device's callback would
                    if (std::chrono::steady_clock::now() > next + std::chrono::milliseconds (20)) next = std::chrono::steady_clock::now();
                }
            });
        }
        ~Player() { stopping = true; if (audio.joinable()) audio.join(); }

        double now() const
        {
            if (auto* epc = edit.getTransport().getCurrentPlaybackContext())
                if (auto sp = epc->getSyncPoint()) return sp->time.inSeconds();
            return 0.0;
        }
        void runTo (double seconds) { for (int i = 0; i < 6000 && now() < seconds; ++i) pumpFor (5); }
    };

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        const auto folder = dir.getChildFile ("immersive panner");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto file = folder.getChildFile ("panner.tracktionedit");
        auto edit = te::createEmptyEdit (engine, file);
        tonkori::EngineProfile::applyToEdit (*edit);
        im::scene::setOutputLayout (*edit, im::preset ("7.1.4"), nullptr);
        edit->ensureNumberOfAudioTracks (2);
        te::EditFileOperations (*edit).save (true, true, false);
        auto& um = edit->getUndoManager();
        auto* t = te::getAudioTracks (*edit)[0];
        auto* t2 = te::getAudioTracks (*edit)[1];
        t->insertWaveClip ("dc", monoFile (folder.getChildFile ("dc.wav"), 6.0, 48000.0, true), { { sec (0), sec (6) }, {} }, false);

        // --- Make Object: the plug-in goes last, after the fader; the scene has the object; one Undo takes both away
        um.beginNewTransaction ("before");
        auto* obj = pn::makeObject (*t);
        auto plugins = t->pluginList.getPlugins();
        const int volIndex = plugins.indexOf (t->getVolumePlugin());
        const bool last = obj != nullptr && plugins.getLast().get() == obj && volIndex >= 0 && volIndex < plugins.size() - 1;
        const bool inScene = im::scene::findFor (*edit, t->itemID).isValid();
        const auto p0 = obj != nullptr ? pn::position (*t) : im::Position();
        const bool lanes = obj != nullptr && obj->getAutomatableParameter (0)->getParameterName() == "X"
                           && obj->getAutomatableParameter (1)->getParameterName() == "Y"
                           && obj->getAutomatableParameter (2)->getParameterName() == "Z"
                           && obj->getAutomatableParameter (3)->getParameterName() == "Size";
        um.beginNewTransaction ("after");
        um.undo();
        const bool gone = pn::objectOf (*t) == nullptr && ! im::scene::findFor (*edit, t->itemID).isValid();
        um.redo();
        obj = pn::objectOf (*t);
        check (last && inScene && p0.cartesian && sameXyz (p0, cart (0, 1, 0)) && lanes && gone && obj != nullptr
                   && im::scene::findFor (*edit, t->itemID).isValid(),
               "Panner: Make Object puts the Tonkori Immersive Object last on the track, after the fader, and the object in the scene "
               "straight ahead (0, 1, 0), with X, Y, Z and Size as its lanes; one Undo removes both, Redo brings them back");
        if (obj == nullptr) return;

        // --- every panner edit is undoable, one step each, and the scene follows the plug-in
        um.beginNewTransaction ("edits");
        pn::setPosition (*t, cart (-0.5, 0.25, 0.5));
        const auto a = pn::position (*t);
        pn::setSize (*t, 0.3);
        const double sz = pn::size (*t);
        pn::setPosition (*t, cart (2.0, std::numeric_limits<double>::quiet_NaN(), -3.0));     // clamped; NaN keeps the last value
        const auto c = pn::position (*t);
        const auto metaC = im::scene::objectMeta (*edit, t->itemID);
        const bool edited = sameXyz (a, cart (-0.5, 0.25, 0.5)) && near (sz, 0.3) && sameXyz (c, cart (1.0, 0.25, -1.0))
                            && sameXyz (metaC.position, c) && near (metaC.width, 0.3) && near (metaC.height, 0.3) && near (metaC.depth, 0.3);
        um.undo();
        const bool undo1 = sameXyz (pn::position (*t), a) && sameXyz (im::scene::objectMeta (*edit, t->itemID).position, a);
        um.undo();
        const bool undo2 = near (pn::size (*t), 0.0) && near (im::scene::objectMeta (*edit, t->itemID).width, 0.0);
        um.undo();
        const bool undo3 = sameXyz (pn::position (*t), cart (0, 1, 0)) && sameXyz (im::scene::objectMeta (*edit, t->itemID).position, cart (0, 1, 0));
        um.redo(); um.redo(); um.redo();
        const bool redone = sameXyz (pn::position (*t), c);
        um.undo(); um.undo(); um.undo();
        // what plays after the Undos: the object straight ahead again, so the centre speaker (M+000) alone
        const auto heard = renderBus (engine, *edit, 0.5, 12, folder.getChildFile ("undone.wav"));
        double centre = 0, rest = 0;
        if (heard.getNumChannels() == 12 && heard.getNumSamples() > 20000)
            for (int ch = 0; ch < 12; ++ch) (ch == 2 ? centre : rest) = std::max (ch == 2 ? centre : rest, (double) std::abs (heard.getSample (ch, 20000)));

        check (edited && undo1 && undo2 && undo3 && redone,
               "Panner: a move, a size and a move out of range (clamped to the cube, NaN keeping the last value) are three undo steps; "
               "each Undo puts the plug-in and the scene back as they were, Redo forward again");
        check (centre > 0.1 && rest < 1e-6,
               "Fixed: after Undo the object plays where it was put back (straight ahead: the centre speaker alone, " + juce::String (centre, 3)
               + "; the rest " + juce::String (rest, 7) + "). It kept playing where the undone move had put it");

        // --- an automated orbit, written by Write Orbit and played through the renderer: five checked blocks within 1e-4
        um.beginNewTransaction ("orbit");
        pn::setPosition (*t, cart (0, 1, 0.25));
        const int written = pn::writeOrbit (*t, { sec (0.0), sec (4.0) }, 1.0, 1.0, 0.0, 0.25);
        um.beginNewTransaction ("after orbit");
        const auto lx = ie::CurveCopy::of (*obj->xParam), ly = ie::CurveCopy::of (*obj->yParam), lz = ie::CurveCopy::of (*obj->zParam);
        const auto out = renderBus (engine, *edit, 4.0, 12, folder.getChildFile ("orbit.wav"));
        const auto layout = im::scene::outputLayout (*edit);
        auto renderer = ie::rendererFor (layout);
        auto state = renderer->makeState();
        double worstPos = 0, worstGain = 0;
        int blocks = 0;
        juce::String at;
        for (int blockIndex : { 28, 96, 177, 251, 340 })              // blocks of 512 at 48 kHz: 0.30, 1.02, 1.89, 2.68, 3.63 s
        {
            const int sample = blockIndex * 512 + 255;               // a grid point's last sample: the gains for (sample + 1)
            const double tPos = (sample + 1) / 48000.0;
            const auto want = orbitAt (tPos, 0.0, 4.0, 1.0, 1.0, 0.0, 0.25);
            worstPos = std::max ({ worstPos, std::abs (lx.valueAt (tPos) - want.x), std::abs (ly.valueAt (tPos) - want.y), std::abs (lz.valueAt (tPos) - want.z) });
            if (out.getNumChannels() != 12 || sample >= out.getNumSamples()) { worstGain = 1; continue; }
            auto meta = im::scene::objectMeta (*edit, t->itemID);
            meta.position = want;
            std::vector<double> g ((size_t) renderer->channels(), 0.0);
            renderer->gains (meta, *state, g.data());
            double gn = 0, on = 0;
            for (int ch = 0; ch < 12; ++ch) { gn += g[(size_t) ch] * g[(size_t) ch]; on += (double) out.getSample (ch, sample) * out.getSample (ch, sample); }
            gn = std::sqrt (gn); on = std::sqrt (on);
            if (on < 0.05) { worstGain = 1; continue; }                // a silent bounce compares nothing
            for (int ch = 0; ch < 12 && gn > 0 && on > 0; ++ch)
                worstGain = std::max (worstGain, std::abs (out.getSample (ch, sample) / on - g[(size_t) ch] / gn));
            ++blocks;
            at << juce::String (tPos, 3) << " ";
        }
        check (written > 100 && blocks == 5 && worstPos <= 1e-4 && worstGain <= 1e-4,
               "Panner: Write Orbit (one turn in 4 s, radius 1, height 0.25), bounced: at five checked blocks (" + at.trim() + " s) the "
               "lanes put the object where the orbit is (worst " + juce::String (worstPos, 7) + ") and the speakers get the renderer's gains "
               "for it (worst " + juce::String (worstGain, 7) + "), both within 1e-4");
        um.undo();
        const bool orbitUndone = obj->xParam->getCurve().getNumPoints() == 0 && obj->yParam->getCurve().getNumPoints() == 0;
        um.redo();
        check (orbitUndone && obj->xParam->getCurve().getNumPoints() > 100, "Panner: Write Orbit is one undo step; Undo clears the lanes it wrote");

        // --- Read: the lane drives the object; a panner move while playing writes nothing
        auto& tc = edit->getTransport();
        const auto lanePoints = am::pointsOf (obj->xParam->getCurve());
        {
            am::setMode (*edit, am::Mode::read);
            Player pl (*edit);
            tc.ensureContextAllocated();
            tc.setPosition (sec (0.0));
            tc.play (false);
            pl.runTo (0.5);
            pn::Drag d (*t);
            d.move (cart (0.9, 0.9, 0.9));
            pl.runTo (1.0);
            const double when = pl.now();
            const double shown = obj->xParam->getCurrentValue();
            d.end();
            tc.stop (false, false);
            pumpFor (100);
            const auto after = am::pointsOf (obj->xParam->getCurve());
            const auto e = orbitAt (when, 0.0, 4.0, 1.0, 1.0, 0.0, 0.25);
            check (after.size() == lanePoints.size() && std::abs (shown - e.x) < 0.02,
                   "Position lane in Read: the lane drives the object while a panner move is held (x " + juce::String (shown, 3) + ", the orbit's "
                   + juce::String (e.x, 3) + " near " + juce::String (when, 2) + " s), and the move writes nothing (" + juce::String ((int) after.size()) + " points)");
        }

        // --- Touch: the engine writes the held move, then the lane goes back to the orbit
        {
            am::setMode (*edit, am::Mode::touch);
            Player pl (*edit);
            tc.ensureContextAllocated();
            tc.setPosition (sec (0.0));
            tc.play (false);
            pl.runTo (0.5);
            {
                pn::Drag d (*t);
                for (double s = 0.5; s < 1.0; s += 0.05) { d.move (cart (0.9, -0.2, 0.25)); pl.runTo (s + 0.05); }
            }
            pl.runTo (2.0);
            tc.stop (false, false);
            pumpFor (300);
            auto& cx = obj->xParam->getCurve();
            const double held = cx.getValueAt (sec (0.8), 0.0f), back = cx.getValueAt (sec (1.8), 0.0f);
            const auto e = orbitAt (1.8, 0.0, 4.0, 1.0, 1.0, 0.0, 0.25);
            check (std::abs (held - 0.9) < 1e-3 && std::abs (back - e.x) < 2e-3,
                   "Position lane in Touch: the move held from 0.5 s to 1.0 s is written (x " + juce::String (held, 4) + " at 0.8 s) and the lane "
                   "goes back to the orbit after it (" + juce::String (back, 4) + " at 1.8 s, the orbit's " + juce::String (e.x, 4) + ")");
        }

        // --- Latch, Write and Trim on a position lane (Z), finished as the transport stops (as group 32's volume tests do)
        auto* zp = obj->zParam.get();
        auto& cz = zp->getCurve();
        auto zAt = [&] (double s) { return (double) cz.getValueAt (sec (s), 0.0f); };
        auto resetZ = [&]
        {
            um.beginNewTransaction ("z lane");
            cz.clear (&um);
            cz.addPoint (sec (0.0), -0.8f, 0.0f, &um);
            cz.addPoint (sec (4.0), 0.4f, 0.0f, &um);
            um.beginNewTransaction ("between");
        };
        // what Touch records while the panner's height is held from 1 s to 2 s: the values, written by the engine
        auto record = [&] (am::Pass& pass, te::AutomatableParameter& p, float held)
        {
            auto& cv = p.getCurve();
            tc.setPosition (sec (1.0));
            pass.touched (p);
            cv.addPoint (sec (1.0), cv.getValueAt (sec (1.0), 0.0f), 0.0f, &um);
            for (double s = 1.01; s <= 2.0001; s += 0.1) cv.addPoint (sec (s), held, 0.0f, &um);
            p.setParameter (held, juce::dontSendNotification);
            tc.setPosition (sec (2.0));
            pass.released (p);
        };
        const std::vector<am::Point> before { { 0.0, -0.8f, 0.0f }, { 4.0, 0.4f, 0.0f } };

        resetZ();
        const double z05 = zAt (0.5);
        tc.setPosition (sec (0.0));
        { am::Pass latch (*edit, am::Mode::latch); record (latch, *zp, 0.6f); latch.finish (5.0); }
        const bool latched = near (zAt (0.5), z05, 1e-4) && near (zAt (3.0), 0.6, 1e-3) && near (zAt (4.9), 0.6, 1e-3);
        um.undo();
        const bool latchUndone = am::pointsOf (cz).size() == 2;

        resetZ();
        zp->setParameter (-0.3f, juce::dontSendNotification);
        tc.setPosition (sec (0.0));
        { am::Pass write (*edit, am::Mode::write); record (write, *zp, 0.6f); write.finish (5.0); }
        const bool wrote = near (zAt (0.5), -0.3, 1e-3) && near (zAt (3.0), 0.6, 1e-3);
        um.undo();

        resetZ();
        tc.setPosition (sec (0.0));
        { am::Pass trim (*edit, am::Mode::trim); record (trim, *zp, (float) zAt (1.0) + 0.2f); trim.finish (5.0); }
        const double old15 = am::valueOf (before, 1.5, 0.0f), old35 = am::valueOf (before, 3.5, 0.0f);
        const bool trimmed = near (zAt (1.5) - old15, 0.2, 2e-3) && near (zAt (3.5), old35, 2e-3) && zAt (1.5) < 0.0;
        check (latched && latchUndone && wrote && trimmed,
               "Position lane in Latch, Write and Trim (the height lane, from -0.8 to 0.4): Latch holds the last height to the end of the pass and "
               "one Undo removes it; Write writes the whole pass from the starting height; Trim raises the touched span by 0.2 and keeps its "
               "shape below zero (" + juce::String (zAt (1.5), 3) + " at 1.5 s, was " + juce::String (old15, 3) + ")");

        // Fixed with it: Trim on a lane that goes below 0 (a pan lane) clamped it to 0
        {
            auto* pan = t2->getVolumePlugin()->panParam.get();
            auto& cp = pan->getCurve();
            um.beginNewTransaction ("pan lane");
            cp.clear (&um);
            cp.addPoint (sec (0.0), -0.8f, 0.0f, &um);
            cp.addPoint (sec (4.0), 0.4f, 0.0f, &um);
            um.beginNewTransaction ("pan trim");
            tc.setPosition (sec (0.0));
            { am::Pass trim (*edit, am::Mode::trim); record (trim, *pan, cp.getValueAt (sec (1.0), 0.0f) + 0.2f); trim.finish (5.0); }
            const double p15 = cp.getValueAt (sec (1.5), 0.0f);
            check (near (p15 - old15, 0.2, 2e-3) && p15 < 0.0,
                   "Fixed: Automation Trim on a pan lane left of centre raises it by the move and keeps it left of centre (" + juce::String (p15, 3)
                   + " at 1.5 s, was " + juce::String (old15, 3) + "; it was clamped to centre)");
            um.undo(); um.undo();
        }

        // --- a polar object: the panner shows azimuth, elevation and distance; X, Y and Z hold its Cartesian form
        um.beginNewTransaction ("polar");
        auto* obj2 = pn::makeObject (*t2);
        bool polarOk = false, polarUndo = false, polarOrbit = false;
        if (obj2 != nullptr)
        {
            pn::setPosition (*t2, polar (90.0, 30.0, 0.8));
            const auto pp = pn::position (*t2);
            const double cx = -std::sin (juce::degreesToRadians (90.0)) * std::cos (juce::degreesToRadians (30.0)) * 0.8;
            polarOk = ! pp.cartesian && near (pp.azimuth, 90.0, 1e-3) && near (pp.elevation, 30.0, 1e-3) && near (pp.distance, 0.8, 1e-4)
                      && ! im::scene::objectMeta (*edit, t2->itemID).position.cartesian
                      && near (obj2->xParam->getCurrentValue(), cx, 1e-4) && near (obj2->yParam->getCurrentValue(), 0.0, 1e-4)
                      && near (obj2->zParam->getCurrentValue(), 0.4, 1e-4);
            um.undo();
            const auto back = pn::position (*t2);
            polarUndo = back.cartesian && sameXyz (back, cart (0, 1, 0));
            um.redo();
            pn::writeOrbit (*t2, { sec (0.0), sec (4.0) }, 1.0, 0.8 * std::cos (juce::degreesToRadians (30.0)), 90.0, 0.4);
            const auto q = ie::CurveCopy::of (*obj2->xParam), r = ie::CurveCopy::of (*obj2->yParam);
            const auto want = orbitAt (1.0, 0.0, 4.0, 1.0, 0.8 * std::cos (juce::degreesToRadians (30.0)), 90.0, 0.4);
            polarOrbit = near (q.valueAt (1.0), want.x, 1e-4) && near (r.valueAt (1.0), want.y, 1e-4);
        }
        check (polarOk && polarUndo && polarOrbit,
               "Panner, polar object: azimuth 90, elevation 30, distance 0.8 read back as set, the scene keeps it polar and X, Y, Z hold its "
               "Cartesian form; Undo returns it; its orbit keeps its elevation and distance");

        // --- snap to speakers: near M+030, a move lands exactly on it and only that speaker plays
        {
            const auto snapped = pn::snapToSpeaker (*edit, cart (-0.93, 0.95, 0.04), 0.15);
            const auto none = pn::snapToSpeaker (*edit, cart (0.0, 0.0, 0.0), 0.15);
            bool onlyOne = false;
            juce::String label;
            if (snapped)
            {
                label = snapped->second;
                um.beginNewTransaction ("snap");
                obj->xParam->getCurve().clear (&um); obj->yParam->getCurve().clear (&um); obj->zParam->getCurve().clear (&um);
                pn::setPosition (*t, snapped->first);
                const auto out2 = renderBus (engine, *edit, 0.5, 12, folder.getChildFile ("snap.wav"));
                if (out2.getNumChannels() == 12 && out2.getNumSamples() > 20000)
                {
                    double others = 0;
                    for (int ch = 1; ch < 12; ++ch) others = std::max (others, (double) std::abs (out2.getSample (ch, 20000)));
                    onlyOne = std::abs (out2.getSample (0, 20000)) > 0.1f && others < 1e-6;
                }
            }
            check (snapped && label == "M+030" && sameXyz (snapped->first, cart (-1, 1, 0)) && ! none && onlyOne,
                   "Panner, Snap to Speakers: a move near M+030 lands on its allocentric position (-1, 1, 0) and only that speaker plays; "
                   "a move far from every speaker doesn't snap (" + label + ")");
        }

        // --- spin: a circle over the listener's head (front, up, back, down) on the Y and Z lanes
        {
            um.beginNewTransaction ("spin");
            pn::setPosition (*t, cart (0.0, 1.0, 0.0));
            const int n = pn::writeSpin (*t, { sec (0.0), sec (4.0) }, 1.0, 1.0, 0.0, 0.0);
            const auto y = ie::CurveCopy::of (*obj->yParam), z = ie::CurveCopy::of (*obj->zParam), x = ie::CurveCopy::of (*obj->xParam);
            check (n > 100 && near (y.valueAt (1.0), 0.0, 1e-4) && near (z.valueAt (1.0), 1.0, 1e-4) && near (y.valueAt (2.0), -1.0, 1e-4)
                       && near (z.valueAt (2.0), 0.0, 1e-4) && near (z.valueAt (3.0), -1.0, 1e-4) && near (x.valueAt (2.0), 0.0, 1e-6),
                   "Panner, Write Spin: one turn in 4 s goes front, overhead at 1 s, behind at 2 s, below at 3 s, on the Y and Z lanes");
            um.undo();
        }

        // --- saved and reopened: lanes, the polar form, and the position of an object without lanes
        //     (with a lane, the lane is the position: the engine copies what it plays into the control)
        edit->ensureNumberOfAudioTracks (te::getAudioTracks (*edit).size() + 1);
        auto* t3 = te::getAudioTracks (*edit).getLast();
        pn::makeObject (*t3);
        pn::setPosition (*t3, cart (-0.25, 0.5, 0.75));
        pn::setSize (*t3, 0.4);
        const int savedX = obj2 != nullptr ? obj2->xParam->getCurve().getNumPoints() : -1;
        const auto t3id = t3->itemID, t2id = t2->itemID;
        te::EditFileOperations (*edit).save (true, true, false);
        auto back = te::loadEditFromFile (engine, file, te::Edit::forEditing);
        bool kept = false;
        if (back != nullptr)
        {
            te::AudioTrack* b2 = nullptr; te::AudioTrack* b3 = nullptr;
            for (auto* bt : te::getAudioTracks (*back)) { if (bt->itemID == t2id) b2 = bt; if (bt->itemID == t3id) b3 = bt; }
            auto* bo2 = b2 != nullptr ? pn::objectOf (*b2) : nullptr;
            auto* bo3 = b3 != nullptr ? pn::objectOf (*b3) : nullptr;
            kept = bo2 != nullptr && bo3 != nullptr && bo2->xParam->getCurve().getNumPoints() == savedX && ! pn::position (*b2).cartesian
                   && sameXyz (pn::position (*b3), cart (-0.25, 0.5, 0.75)) && near (pn::size (*b3), 0.4)
                   && sameXyz (im::scene::objectMeta (*back, t3id).position, cart (-0.25, 0.5, 0.75));
        }
        check (kept, "Panner: saved and reopened, the objects come back: the polar object still polar with its orbit's lanes, and an object "
                     "without lanes exactly where it was, its size 0.4, in the scene too");
        tc.stop (false, false);
        am::setMode (*edit, am::Mode::touch);
    }
}
