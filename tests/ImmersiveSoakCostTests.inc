// Included by EngineSelfTest.cpp after ImmersiveSoakTests.inc: group 79's cost tests (lane-soak-ci, Build 53). Written
// before the code. The soak on the Mac runner put 64 moving objects at a mean of 101% of a 64-sample block; these hold
// the cheaper object to what phase 3's evaluation gave, and count the work it does.
//
//   1. The object plug-in's audio loop: a float ramp over each grid step instead of a division and two checks per sample
//      per speaker. The same audio within 1e-6 of the signal's peak, every sample finite, at under 40% of the cost.
//   2. An object that has not moved since the last grid point keeps its gains: no render.
//   3. A moving object is rendered every 64 samples of session time (750 times a second at 48 kHz), not every 32.
//   4. The polar extent skips whole rows of virtual sources out of the extent's reach: the same gains bit for bit (the
//      comparison in ImmersiveSoakTests.inc covers it), at a fraction of the cost for an object a little inside the sphere.

namespace immersivesoakcosttest
{
    namespace im = tonkori::immersive;
    namespace ie = tonkori::immersive::engine;

    constexpr double rate = 48000.0;

    /** An object on its own track in a 7.1.4 session; `moving` gives it an orbit and a size that changes. */
    inline ie::ObjectPlugin* object (te::Engine& engine, std::unique_ptr<te::Edit>& e, const juce::String& name, bool cartesian, bool moving)
    {
        ie::registerTypes (engine);
        auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tk-soakcost-" + name + ".tracktionedit");
        f.deleteFile();
        e = te::createEmptyEdit (engine, f);
        im::scene::setOutputLayout (*e, im::preset ("7.1.4"), nullptr);
        e->ensureNumberOfAudioTracks (1);
        im::ObjectMeta m;
        m.position.cartesian = cartesian;
        auto* obj = ie::makeObject (*e, *te::getAudioTracks (*e)[0], m, nullptr);
        if (obj == nullptr) return nullptr;
        if (moving)
            for (double s = 0; s <= 61.0; s += 0.25)
            {
                const double a = 2.0 * juce::MathConstants<double>::pi * s / 4.0;
                obj->xParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) (0.9 * std::sin (a)), 0.0f, nullptr);
                obj->yParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) (0.9 * std::cos (a)), 0.0f, nullptr);
                obj->sizeParam->getCurve().addPoint (te::TimePosition::fromSeconds (s), (float) (0.1 + 0.1 * std::sin (a * 0.7)), 0.0f, nullptr);
            }
        else
        {
            obj->xParam->setParameter (0.4f, juce::dontSendNotification);
            obj->yParam->setParameter (0.7f, juce::dontSendNotification);
        }
        obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
        juce::MessageManager::getInstance()->runDispatchLoopUntil (50);          // its lanes copied
        return obj;
    }

    /** Plays `seconds` through the object in 64-sample blocks into `out` (12 channels), from a 1 kHz tone with an edge or two. */
    inline double play (ie::ObjectPlugin& obj, double seconds, juce::AudioBuffer<float>& out)
    {
        const int total = (int) (seconds * rate);
        out.setSize (12, total, false, true, true);
        out.clear();
        juce::AudioBuffer<float> buf (12, 64);
        double spent = 0;
        for (juce::int64 pos = 0; pos + 64 <= total; pos += 64)
        {
            buf.clear();
            for (int i = 0; i < 64; ++i)
            {
                const auto n = pos + i;
                float v = 0.4f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * (double) n / rate);
                if (n == 4800) v = std::numeric_limits<float>::quiet_NaN();          // the edges: a NaN, an infinity, a denormal
                if (n == 4801) v = std::numeric_limits<float>::infinity();
                if (n == 4802) v = 1.0e-40f;
                buf.setSample (0, i, v);
            }
            te::PluginRenderContext rc (&buf, 0, 64, nullptr, 0.0, { te::TimePosition::fromSamples (pos, rate), te::TimePosition::fromSamples (pos + 64, rate) }, true, false, false, false);
            const auto t0 = juce::Time::getHighResolutionTicks();
            obj.applyToBuffer (rc);
            spent += juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0);
            for (int c = 0; c < 12; ++c) out.copyFrom (c, (int) pos, buf, c, 0, 64);
        }
        return spent;
    }

    inline void tests (te::Engine& engine)
    {
        // 1. the loop: the same audio as phase 3's evaluation, for a moving Cartesian object with a size and a polar one
        {
            double worst = 0, peak = 0;
            bool finite = true;
            for (bool cartesian : { true, false })
            {
                std::unique_ptr<te::Edit> e;
                auto* obj = object (engine, e, cartesian ? "loop-cart" : "loop-polar", cartesian, true);
                if (obj == nullptr) { check (false, "Immersive object cost: the Object plug-in was not made"); return; }
                juce::AudioBuffer<float> fast, ref;
                ie::ObjectPlugin::referenceEvaluation = true;
                play (*obj, 10.0, ref);
                ie::ObjectPlugin::referenceEvaluation = false;
                obj->baseClassDeinitialise();
                obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
                play (*obj, 10.0, fast);
                for (int c = 0; c < 12; ++c)
                {
                    peak = std::max (peak, (double) ref.getMagnitude (c, 0, ref.getNumSamples()));
                    for (int i = 0; i < ref.getNumSamples(); ++i)
                    {
                        const float a = fast.getSample (c, i), b = ref.getSample (c, i);
                        finite = finite && std::isfinite (a);
                        worst = std::max (worst, (double) std::abs (a - b));
                    }
                }
                obj->baseClassDeinitialise();
            }
            check (peak > 0.1 && worst <= 1e-6 * peak && finite,
                   "Immersive object cost: the faster audio loop plays what phase 3's evaluation plays, within 1e-6 of the peak ("
                   + juce::String (worst, 10) + " of " + juce::String (peak, 3) + "), Cartesian and polar, moving with a size; NaN, infinite and denormal input give finite samples");
        }

        // 1 (cost) and 2. a still object: the loop, and no render while it stays where it is
        {
            std::unique_ptr<te::Edit> e;
            auto* obj = object (engine, e, "still", true, false);
            if (obj == nullptr) { check (false, "Immersive object cost: the Object plug-in was not made"); return; }
            juce::AudioBuffer<float> out;
            ie::ObjectPlugin::referenceEvaluation = true;
            const double refTime = play (*obj, 20.0, out);
            ie::ObjectPlugin::referenceEvaluation = false;
            obj->baseClassDeinitialise();
            obj->baseClassInitialise (te::PluginInitialisationInfo { te::TimePosition(), rate, 64 });
            const auto renders0 = obj->renders();
            const double fastTime = play (*obj, 20.0, out);
            const auto renders = obj->renders() - renders0;
            std::cout << "        a still object, 20 s at 64 samples: " << juce::String (fastTime * 1000.0, 2) << " ms (phase 3's evaluation "
                      << juce::String (refTime * 1000.0, 2) << " ms), " << renders << " renders" << std::endl;
            check (fastTime * 2.5 <= refTime,
                   "Immersive object cost: a still object costs under 40% of phase 3's evaluation (" + juce::String (refTime / std::max (1e-9, fastTime), 1) + " times less)");
            check (renders <= 2, "Immersive object cost: an object that does not move is rendered once, not every grid step (" + juce::String (renders) + " renders in 20 s)");
            obj->baseClassDeinitialise();
        }

        // 3. a moving object: rendered every 64 samples of session time
        {
            std::unique_ptr<te::Edit> e;
            auto* obj = object (engine, e, "grid", false, true);
            if (obj == nullptr) { check (false, "Immersive object cost: the Object plug-in was not made"); return; }
            juce::AudioBuffer<float> out;
            const auto renders0 = obj->renders();
            play (*obj, 10.0, out);
            const auto renders = obj->renders() - renders0;
            check (renders >= 7500 && renders <= 7502 && ie::gridSamples == 64,
                   "Immersive object cost: a moving object is rendered every 64 samples (" + juce::String (renders) + " renders in 10 s; 7,500 expected)");
            obj->baseClassDeinitialise();
        }

        // 4. the polar extent's row skip, for objects a little inside the sphere (BS.2127 widens them towards the listener)
        {
            const im::render::ObjectRenderer r (im::preset ("7.1.4"));
            auto cost = [&r] (bool reference)
            {
                auto st = r.makeState();
                st->reference = reference;
                std::vector<double> g ((size_t) r.channels());
                im::ObjectMeta m;
                m.position.cartesian = false;
                double sink = 0;
                const int calls = 4000;
                const auto t0 = juce::Time::getHighResolutionTicks();
                for (int i = 0; i < calls; ++i)
                {
                    m.position.azimuth = std::fmod (i * 0.1, 360.0) - 180.0;
                    m.position.elevation = 20.0 * std::sin (i * 0.003);
                    m.position.distance = 0.92 + 0.05 * std::sin (i * 0.01);
                    r.gains (m, *st, g.data());
                    sink += g[0];
                }
                const double us = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) * 1.0e6 / calls;
                return sink > 1.0e300 ? 0.0 : us;
            };
            const double full = cost (true), fast = cost (false);
            std::cout << "        a polar object a little inside the sphere, one render: " << juce::String (fast, 2) << " us (phase 2: " << juce::String (full, 2) << " us)" << std::endl;
            check (fast * 5.0 <= full, "Immersive object cost: an object a little inside the sphere renders at a fifth of phase 2's cost at most ("
                                       + juce::String (full / std::max (1e-9, fast), 1) + " times less)");
        }
    }
}
