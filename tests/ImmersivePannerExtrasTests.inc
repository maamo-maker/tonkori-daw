// Included by EngineSelfTest.cpp, run in group 73 after the main line's panner tests. Tonkori Immersive, phase 4,
// lane C's follow-up: written before the code.
//   - Fixed: after an Undo of a change made outside the panner (a controller, MIDI learn, a script), the object plays
//     what the session holds. It kept playing the undone value, and a save wrote the other one.
//   - An orbit bounced through the speaker bus: at five checked blocks each speaker gets the renderer's gain for the
//     orbit's position, within 1e-4 (the main line's group 73 checks the positions the renderer reads; this checks
//     the speakers).
//   - The panner's extras: a move along one axis (the X, Y and Z handles), the size from an Alt-drag, and azimuth,
//     elevation and distance for a polar object, each one Undo step.

#include "../src/immersive/PannerExtras.h"

namespace immersivepannerextrastest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;
    namespace pn = tonkori::immersive::panner;

    inline void pumpFor (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    inline bool near (double a, double b, double tol = 1e-6) { return std::abs (a - b) <= tol; }

    inline juce::File dcFile (const juce::File& f, double seconds, double rate)
    {
        f.deleteFile();
        juce::AudioBuffer<float> b (1, (int) (seconds * rate));
        for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.5f);
        juce::WavAudioFormat wav;
        if (auto os = f.createOutputStream())
            if (std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (os.get(), rate, 1, 32, {}, 0)); w != nullptr)
            { os.release(); w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
        return f;
    }

    /** The speaker bus bounced: one channel a speaker. */
    inline juce::AudioBuffer<float> bounce (te::Engine& engine, te::Edit& edit, double seconds, int channels, const juce::File& out)
    {
        auto* bus = ie::speakerBus (edit);
        if (bus == nullptr) return {};
        edit.getTransport().stop (false, false);
        pumpFor (100);                                   // the Object's copies of its lanes made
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
        return readAll (te::Renderer::renderToFile ("panner extras", p), r);
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        ie::registerTypes (engine);
        const auto folder = dir.getChildFile ("immersive panner extras");
        folder.deleteRecursively();
        folder.createDirectory();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("extras.tracktionedit"));
        tonkori::EngineProfile::applyToEdit (*edit);
        im::scene::setOutputLayout (*edit, im::preset ("7.1.4"), nullptr);
        edit->ensureNumberOfAudioTracks (1);
        te::EditFileOperations (*edit).save (true, true, false);
        auto& um = edit->getUndoManager();
        auto* t = te::getAudioTracks (*edit)[0];
        t->insertWaveClip ("dc", dcFile (folder.getChildFile ("dc.wav"), 5.0, 48000.0), { { te::TimePosition(), te::TimePosition::fromSeconds (5.0) }, {} }, false);
        im::ObjectMeta meta;
        meta.position.cartesian = true;
        auto* obj = ie::makeObject (*edit, *t, meta, &um);
        if (obj == nullptr) { check (false, "Panner extras: the Object plug-in was not made"); return; }

        // the loudest speaker of a bounce, and how loud the rest are
        auto loudest = [] (const juce::AudioBuffer<float>& b, int sample, int& which, double& rest)
        {
            which = -1; rest = 0;
            double top = 0;
            for (int ch = 0; ch < b.getNumChannels(); ++ch)
            {
                const double v = std::abs (b.getSample (ch, sample));
                if (v > top) { if (which >= 0) rest = std::max (rest, top); top = v; which = ch; }
                else rest = std::max (rest, v);
            }
            return top;
        };

        // --- Fixed: an Undo of a change made outside the panner (a controller moving X, as MIDI learn does)
        {
            um.beginNewTransaction ("controller");
            obj->xParam->setParameter (-1.0f, juce::sendNotificationSync);      // to M+030's side: (-1, 1, 0)
            obj->yParam->setParameter (1.0f, juce::sendNotificationSync);
            um.beginNewTransaction ("after");
            um.undo();
            const float stored = (float) obj->state.getProperty ("x", 0.0);           // (no property: the default, 0)
            const float playing = obj->xParam->getCurrentValue();
            const auto out = bounce (engine, *edit, 0.5, 12, folder.getChildFile ("undone.wav"));
            int which = -1; double rest = 1;
            const double top = out.getNumChannels() == 12 && out.getNumSamples() > 20000 ? loudest (out, 20000, which, rest) : 0.0;
            check (near (stored, 0.0) && near (playing, 0.0) && top > 0.1 && which == 2 && rest < 1e-6,
                   "Fixed: after Undo of a move made outside the panner (a controller), the object plays what the session holds: X "
                   + juce::String (playing, 3) + " playing, " + juce::String (stored, 3) + " stored, the centre speaker alone (speaker "
                   + juce::String (which + 1) + "). It kept playing the undone X, and a save wrote the other");
        }

        // --- an orbit bounced: at five checked blocks the speakers get the renderer's gains for the orbit's position
        {
            um.beginNewTransaction ("orbit");
            pn::Orbit o;
            o.radius = 1.0; o.startAzimuth = 0.0; o.cycles = 1.0; o.height = 0.25;
            const te::TimeRange range (te::TimePosition(), te::TimePosition::fromSeconds (4.0));
            pn::writeOrbit (*obj, range, o, &um);
            const auto out = bounce (engine, *edit, 4.0, 12, folder.getChildFile ("orbit.wav"));
            auto renderer = ie::rendererFor (im::scene::outputLayout (*edit));
            auto state = renderer->makeState();
            double worst = 0;
            int blocks = 0;
            for (int block : { 28, 96, 177, 251, 340 })
            {
                const int sample = block * 512 + 255;                 // the last sample of a grid step: the gains for sample + 1
                if (out.getNumChannels() != 12 || sample >= out.getNumSamples()) { worst = 1; continue; }
                const auto p = pn::orbitAt (o, range, (sample + 1) / 48000.0);
                auto m = im::scene::objectMeta (*edit, t->itemID);
                m.position.cartesian = true; m.position.x = p.x; m.position.y = p.y; m.position.z = p.z;
                std::vector<double> g ((size_t) renderer->channels(), 0.0);
                renderer->gains (m, *state, g.data());
                double gn = 0, on = 0;
                for (int ch = 0; ch < 12; ++ch) { gn += g[(size_t) ch] * g[(size_t) ch]; on += (double) out.getSample (ch, sample) * out.getSample (ch, sample); }
                gn = std::sqrt (gn); on = std::sqrt (on);
                if (on < 0.05 || gn <= 0) { worst = 1; continue; }             // a silent bounce compares nothing
                for (int ch = 0; ch < 12; ++ch) worst = std::max (worst, std::abs (out.getSample (ch, sample) / on - g[(size_t) ch] / gn));
                ++blocks;
            }
            check (blocks == 5 && worst <= 1e-4,
                   "Panner, an orbit bounced through the speaker bus (7.1.4): at five checked blocks each speaker gets the renderer's gain for the "
                   "orbit's position (worst " + juce::String (worst, 7) + ", within 1e-4)");
            um.undo();
        }

        // --- the extras' arithmetic
        {
            const auto c = pn::fromPolar (90.0, 30.0, 0.8);
            const auto back = pn::toPolar (c);
            const auto along = pn::alongAxis ({ 0.2, 0.3, 0.4 }, { 0.9, -0.5, 0.1 }, 2);
            check (near (c.x, -0.8 * std::cos (juce::degreesToRadians (30.0)), 1e-9) && near (c.y, 0.0, 1e-9) && near (c.z, 0.4, 1e-9)
                       && near (back.azimuth, 90.0, 1e-9) && near (back.elevation, 30.0, 1e-9) && near (back.distance, 0.8, 1e-9)
                       && near (along.x, 0.2) && near (along.y, 0.3) && near (along.z, 0.1)
                       && near (pn::sizeFromDrag ({ 0.2, 0.3 }, { 0.5, 0.7 }), 0.5, 1e-9) && near (pn::sizeFromDrag ({ 0.0, 0.0 }, { 1.0, 1.0 }), 1.0),
                   "Panner extras: azimuth 90, elevation 30, distance 0.8 to X, Y, Z and back; a move along Z alone keeps X and Y; an Alt-drag "
                   "0.5 from the object sizes it 0.5 (at most 1)");
        }

        // --- azimuth, elevation and distance set from the panner: one Undo step, X, Y and Z as they give
        {
            pn::setPosition (*obj, 0.0, 1.0, 0.0, nullptr);
            um.beginNewTransaction ("polar");
            pn::setPolar (*obj, 90.0, 30.0, 0.8, &um);
            const bool set = near (obj->xParam->getCurrentValue(), -0.8 * std::cos (juce::degreesToRadians (30.0)), 1e-6)
                             && near (obj->zParam->getCurrentValue(), 0.4, 1e-6);
            um.beginNewTransaction ("after polar");
            um.undo();
            const bool undone = near (obj->xParam->getCurrentValue(), 0.0, 1e-6) && near (obj->yParam->getCurrentValue(), 1.0, 1e-6)
                                && near (obj->zParam->getCurrentValue(), 0.0, 1e-6);
            check (set && undone, "Panner extras: azimuth 90, elevation 30, distance 0.8 typed in move the object there; one Undo puts it back");
        }
    }
}
