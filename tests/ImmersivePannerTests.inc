// Included by EngineSelfTest.cpp. Tonkori Immersive, phase 4 (Build 54, main line): the panner and the position lanes.
// Written before the code, as docs/DESIGN-IMMERSIVE.md's phase 4 row lists them: an automated orbit at the expected
// position at five checked blocks within 1e-4 in the renderer's own coordinates; every panner edit undoable; Read,
// Touch, Latch, Write and Trim on a position lane.

#include "../src/immersive/Panner.h"
#include "../src/model/AutoModes.h"

namespace immersivepannertest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace pn = tonkori::immersive::panner;
    namespace am = tonkori::automodes;

    inline void writeFloatWav (const juce::File& f, const juce::AudioBuffer<float>& b, double rate)
    {
        f.deleteFile();
        juce::WavAudioFormat w;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> wr (w.createWriterFor (os.get(), rate, (unsigned int) b.getNumChannels(), 32, {}, 0)); wr != nullptr)
            { os.release(); wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
    }

    inline void renderBus (te::Engine& engine, te::Edit& edit, int channels, double seconds, int block, const juce::File& out)
    {
        auto* bus = ie::speakerBus (edit);
        if (bus == nullptr) return;
        te::Renderer::Parameters p (edit);
        p.tracksToDo = te::toBitSet (juce::Array<te::Track*> { bus });
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = 48000.0;
        p.blockSizeForAudio = block;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (seconds) };
        p.usePlugins = true;
        p.useMasterPlugins = false;
        p.canRenderInMono = false;
        p.channelConfig = te::ChannelConfiguration::discreteChannels (channels);
        p.ditheringEnabled = false;
        out.deleteFile();
        te::Renderer::renderToFile ("immersive panner", p);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        const double rate = 48000.0;
        const auto folder = dir.getChildFile ("immersive-panner");
        folder.deleteRecursively(); folder.createDirectory();

        juce::AudioBuffer<float> dc (1, (int) rate * 6);
        dc.clear();
        for (int i = 0; i < dc.getNumSamples(); ++i) dc.setSample (0, i, 0.5f);
        const auto dcFile = folder.getChildFile ("dc.wav");
        writeFloatWav (dcFile, dc, rate);

        auto makeEdit = [&] (const juce::String& name)
        {
            auto e = te::createEmptyEdit (engine, folder.getChildFile (name + ".tracktionedit"));
            tonkori::EngineProfile::applyToEdit (*e);
            im::scene::setOutputLayout (*e, im::preset ("7.1.4"), nullptr);
            e->ensureNumberOfAudioTracks (1);
            auto* t = te::getAudioTracks (*e)[0];
            t->insertWaveClip ("dc", dcFile, { { {}, te::TimePosition::fromSeconds (6.0) }, {} }, false);
            im::ObjectMeta m;
            m.position.cartesian = true;
            ie::makeObject (*e, *t, m, nullptr);
            te::EditFileOperations (*e).save (true, true, false);
            return e;
        };

        // 1. an automated orbit: the renderer's own position at five checked blocks, against the orbit, within 1e-4
        {
            auto e = makeEdit ("Orbit");
            auto* obj = ie::rendererOn<ie::ObjectPlugin> (*te::getAudioTracks (*e)[0]);
            pn::Orbit o;
            o.radius = 0.8; o.startAzimuth = 30.0; o.cycles = 2.0; o.height = 0.25; o.clockwise = false;
            const te::TimeRange range (te::TimePosition::fromSeconds (1.0), te::TimePosition::fromSeconds (5.0));
            auto& um = e->getUndoManager();
            um.beginNewTransaction ("before");
            um.beginNewTransaction ("Orbit");
            const int points = obj != nullptr ? pn::writeOrbit (*obj, range, o, &um) : 0;
            ie::ObjectPlugin::Probe probe;
            probe.reserve (12000);
            if (obj != nullptr) obj->probe.store (&probe);
            renderBus (engine, *e, 12, 6.0, 512, folder.getChildFile ("orbit.wav"));
            if (obj != nullptr) obj->probe.store (nullptr);
            const double checks[] { 1.25, 2.0, 2.9, 3.6, 4.8 };
            double worst = 1e9;
            int found = 0;
            juce::String where;
            for (double s : checks)
            {
                const auto sample = (juce::int64) std::ceil (s * rate / ie::gridSamples) * ie::gridSamples;
                for (size_t i = 0; i < probe.count.load(); ++i)
                    if (probe.sample[i] == sample)
                    {
                        const auto want = pn::orbitAt (o, range, (double) sample / rate);
                        const auto& got = probe.pos[i];
                        const double d = std::max ({ std::abs (got[0] - want.x), std::abs (got[1] - want.y), std::abs (got[2] - want.z) });
                        worst = found == 0 ? d : std::max (worst, d);
                        where << juce::String (s, 2) << " s (" << juce::String (got[0], 4) << ", " << juce::String (got[1], 4) << ", " << juce::String (got[2], 4) << "); ";
                        ++found;
                        break;
                    }
            }
            check (points > 700 && found == 5 && worst < 1e-4,
                   "Panner: an automated orbit (radius 0.8, from 30 degrees, two turns anticlockwise, height 0.25, 1 s to 5 s) puts the object where the orbit is at five checked blocks, within 1e-4 in the renderer's coordinates (worst "
                       + juce::String (worst, 7) + "; " + juce::String (found) + " found; " + where.trimEnd() + ")");
            um.undo();
            check (obj != nullptr && ! obj->xParam->hasAutomationPoints() && ! obj->yParam->hasAutomationPoints() && ! obj->zParam->hasAutomationPoints(),
                   "Panner: the orbit is one Undo step: Undo leaves the X, Y and Z lanes empty");
        }

        // 2. spin: a turn from where the object is, keeping its distance and height
        {
            auto e = makeEdit ("Spin");
            auto* obj = ie::rendererOn<ie::ObjectPlugin> (*te::getAudioTracks (*e)[0]);
            auto& um = e->getUndoManager();
            um.beginNewTransaction ("Place");
            if (obj != nullptr) pn::setPosition (*obj, 0.5, 0.5, 0.1, &um);
            um.beginNewTransaction ("Spin");
            if (obj != nullptr) pn::writeSpin (*obj, { te::TimePosition(), te::TimePosition::fromSeconds (2.0) }, 1.0, true, &um);
            const auto x = obj != nullptr ? ie::CurveCopy::of (*obj->xParam) : ie::CurveCopy(), y = obj != nullptr ? ie::CurveCopy::of (*obj->yParam) : ie::CurveCopy(),
                       z = obj != nullptr ? ie::CurveCopy::of (*obj->zParam) : ie::CurveCopy();
            // a quarter turn clockwise (to the right) from (0.5, 0.5): (0.5, -0.5); half: (-0.5, -0.5)
            const bool ok = ! x.empty() && std::abs (x.valueAt (0.5) - 0.5) < 1e-4 && std::abs (y.valueAt (0.5) + 0.5) < 1e-4
                            && std::abs (x.valueAt (1.0) + 0.5) < 1e-4 && std::abs (y.valueAt (1.0) + 0.5) < 1e-4 && std::abs (z.valueAt (1.3) - 0.1) < 1e-6;
            check (ok, "Panner: Spin turns the object from where it is, keeping its distance and height: a quarter turn clockwise from (0.5, 0.5) is ("
                           + juce::String (x.valueAt (0.5), 4) + ", " + juce::String (y.valueAt (0.5), 4) + "), half ("
                           + juce::String (x.valueAt (1.0), 4) + ", " + juce::String (y.valueAt (1.0), 4) + ")");
        }

        // 3. every panner edit is one Undo step: a drag, the size
        {
            auto e = makeEdit ("Undo");
            auto* obj = ie::rendererOn<ie::ObjectPlugin> (*te::getAudioTracks (*e)[0]);
            auto& um = e->getUndoManager();
            const float x0 = obj != nullptr ? obj->xParam->getCurrentValue() : 9.0f, y0 = obj != nullptr ? obj->yParam->getCurrentValue() : 9.0f;
            um.beginNewTransaction ("Panner: move");
            if (obj != nullptr) pn::setPosition (*obj, -0.3, 0.6, 0.2, &um);
            const bool moved = obj != nullptr && std::abs (obj->xParam->getCurrentValue() + 0.3f) < 1e-6f && std::abs (obj->zParam->getCurrentValue() - 0.2f) < 1e-6f;
            um.beginNewTransaction ("Panner: size");
            if (obj != nullptr) pn::setSize (*obj, 0.4, &um);
            const bool sized = obj != nullptr && std::abs (obj->sizeParam->getCurrentValue() - 0.4f) < 1e-6f;
            um.undo();
            const bool sizeBack = obj != nullptr && std::abs (obj->sizeParam->getCurrentValue()) < 1e-6f;
            um.undo();
            const bool moveBack = obj != nullptr && std::abs (obj->xParam->getCurrentValue() - x0) < 1e-6f && std::abs (obj->yParam->getCurrentValue() - y0) < 1e-6f;
            check (moved && sized && sizeBack && moveBack, "Panner: a move and a size change are one Undo step each, and Undo puts each back");
        }

        // 4. snap to speakers: within reach the nearest speaker's own position (BS.2127's Cartesian speaker positions), never an LFE
        {
            const auto& l = im::preset ("7.1.4");
            bool s1 = false, s2 = true, s3 = true;
            juce::String label1, label3;
            const auto a = pn::snap (l, { -0.93, 0.95, 0.05 }, 0.15, &s1, &label1);
            const auto b = pn::snap (l, { 0.0, 0.0, 0.0 }, 0.15, &s2);
            const auto c = pn::snap (l, { -1.0, 1.0, -0.95 }, 0.15, &s3, &label3);      // where LFE1 sits in BS.2127's table
            check (s1 && label1 == "M+030" && a.x == -1.0 && a.y == 1.0 && a.z == 0.0 && ! s2 && b.x == 0.0 && b.y == 0.0 && ! (s3 && label3.startsWith ("LFE")),
                   "Panner: snap puts a point near M+030 on M+030 (" + label1 + "), leaves the room's centre where it is, and never snaps to an LFE"
                       + juce::String (s3 ? " (" + label3 + ")" : juce::String()));
            juce::ignoreUnused (c);
        }

        // 5. Read, Touch, Latch, Write and Trim on a position lane (X, from -1 to 1), as build 50's volume test drives them
        {
            auto e = makeEdit ("Modes");
            auto* obj = ie::rendererOn<ie::ObjectPlugin> (*te::getAudioTracks (*e)[0]);
            if (obj == nullptr) { check (false, "Panner: no Object plug-in for the automation modes"); return; }
            auto* p = obj->xParam.get();
            auto& c = p->getCurve();
            auto& um = e->getUndoManager();
            auto& tc = e->getTransport();
            auto at = [&] (double s) { return (double) c.getValueAt (te::TimePosition::fromSeconds (s), 0.0f); };
            auto reset = [&]
            {
                um.beginNewTransaction ("lane");
                c.clear (&um);
                c.addPoint (te::TimePosition(), -0.6f, 0.0f, &um);
                c.addPoint (te::TimePosition::fromSeconds (4.0), -0.2f, 0.0f, &um);
                um.beginNewTransaction ("between");
            };
            // what the engine records while the handle is held from 1 s to 2 s
            auto record = [&] (am::Pass* pass, float held)
            {
                tc.setPosition (te::TimePosition::fromSeconds (1.0));
                if (pass) pass->touched (*p);
                c.addPoint (te::TimePosition::fromSeconds (1.0), c.getValueAt (te::TimePosition::fromSeconds (1.0), 0.0f), 0.0f, &um);
                for (double s = 1.01; s <= 2.0001; s += 0.1) c.addPoint (te::TimePosition::fromSeconds (s), held, 0.0f, &um);
                p->setParameter (held, juce::sendNotificationSync);
                tc.setPosition (te::TimePosition::fromSeconds (2.0));
                if (pass) pass->released (*p);
            };

            // Read: the renderer plays the lane
            reset();
            {
                ie::ObjectPlugin::Probe probe;
                probe.reserve (12000);
                obj->probe.store (&probe);
                renderBus (engine, *e, 12, 4.0, 512, folder.getChildFile ("read.wav"));
                obj->probe.store (nullptr);
                const auto sample = (juce::int64) (2 * rate);
                double got = 9;
                for (size_t i = 0; i < probe.count.load(); ++i) if (probe.sample[i] == sample) got = probe.pos[i][0];
                check (std::abs (got - (-0.4)) < 1e-4, "Position lane, Read: the object plays the lane (X at 2 s: " + juce::String (got, 5) + ", the lane -0.4)");
            }

            // Touch: written while held, the lane as it was after the release
            reset();
            {
                record (nullptr, 0.5f);
                check (std::abs (at (1.5) - 0.5) < 1e-4 && std::abs (at (0.5) + 0.55) < 1e-4,
                       "Position lane, Touch: written while held (" + juce::String (at (1.5), 3) + "), the lane before it untouched (" + juce::String (at (0.5), 3) + ")");
            }
            um.undo();

            // Latch: the last value held to the end of the pass
            reset();
            tc.setPosition (te::TimePosition());
            {
                am::Pass latch (*e, am::Mode::latch);
                record (&latch, 0.5f);
                latch.finish (5.0);
            }
            check (std::abs (at (0.5) + 0.55) < 1e-4 && std::abs (at (3.0) - 0.5) < 1e-4 && std::abs (at (4.9) - 0.5) < 1e-4,
                   "Position lane, Latch: untouched before, the last value held to the pass's end (" + juce::String (at (0.5), 3) + ", " + juce::String (at (3.0), 3) + ", " + juce::String (at (4.9), 3) + ")");
            um.undo();

            // Write: the whole pass
            reset();
            p->setParameter (-0.9f, juce::sendNotificationSync);
            tc.setPosition (te::TimePosition());
            {
                am::Pass write (*e, am::Mode::write);
                record (&write, 0.5f);
                write.finish (5.0);
            }
            check (std::abs (at (0.5) + 0.9) < 1e-3 && std::abs (at (3.0) - 0.5) < 1e-4,
                   "Position lane, Write: the starting value up to the touch, the last after it (" + juce::String (at (0.5), 3) + ", " + juce::String (at (3.0), 3) + ")");
            um.undo();

            // Trim: the lane's shape kept, moved by the handle's change; below 0 too (X runs from -1 to 1)
            reset();
            tc.setPosition (te::TimePosition());
            {
                am::Pass trim (*e, am::Mode::trim);
                const float grabbed = (float) at (1.0);                 // -0.5
                record (&trim, grabbed + 0.2f);
                trim.finish (5.0);
            }
            // before: -0.6 at 0 s to -0.2 at 4 s, so -0.45 at 1.5 s and -0.25 at 3.5 s
            check (std::abs (at (1.5) - (-0.25)) < 1e-3 && std::abs (at (3.5) - (-0.25)) < 1e-3,
                   "Position lane, Trim: under the touch the lane keeps its shape, 0.2 to the right (X at 1.5 s: " + juce::String (at (1.5), 4)
                       + ", want -0.25); after it the lane as it was (3.5 s: " + juce::String (at (3.5), 4) + ", want -0.25)");
        }
    }
}
