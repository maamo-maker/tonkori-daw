// Lane D: ADM movement as automation (Build 55's deferred row, on lane C's phase 7 code). Included by
// tests/EngineSelfTest.cpp after tests/AdmTests.inc; group 76.
//
// Import: each object's blocks become its Object plug-in's X, Y, Z (and Size) lanes with the ADM's interpolation
// (ramps, jumpPositions with an interpolation length, steps). Export: the lanes back as blocks, one per segment.
// Lane C's 16 moving objects (polar and Cartesian, five blocks each) go into a session and out again through the
// lanes, their positions equal at ten times within 1e-4.

#include "immersive/AdmMotion.h"
#include "immersive/Panner.h"

namespace admmotiontest
{
    namespace im = tonkori::immersive;
    namespace adm = tonkori::immersive::adm;
    namespace mo = tonkori::immersive::adm::motion;
    namespace ie = tonkori::immersive::engine;

    constexpr double rate = 48000.0;
    // ten times across the second: inside ramps, inside jumpPositions' 50 ms moves, on steps, and holding
    const double times[10] = { 0.03, 0.17, 0.2, 0.22, 0.31, 0.4, 0.43, 0.66, 0.8, 0.97 };

    inline double distance (mo::Xyz a, mo::Xyz b) { return std::sqrt ((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

    /** Where the Object plug-in's lanes put the object at t, as its renderer reads them. */
    inline mo::Xyz lanesAt (ie::ObjectPlugin& p, double t)
    {
        auto at = [t] (te::AutomatableParameter& q) { auto c = ie::CurveCopy::of (q); return c.empty() ? (double) q.getCurrentValue() : (double) c.valueAt (t); };
        return { at (*p.xParam), at (*p.yParam), at (*p.zParam) };
    }

    struct Placed { te::AudioTrack* track = nullptr; ie::ObjectPlugin* plugin = nullptr; };

    /** The session's objects, in the scene's order: their tracks and Object plug-ins. */
    inline std::vector<Placed> objectsOf (te::Edit& e)
    {
        std::vector<Placed> r;
        for (auto& o : im::scene::objects (e))
        {
            Placed p;
            p.track = adm::trackFor (e, o[im::trackProp]);
            if (p.track != nullptr) p.plugin = ie::rendererOn<ie::ObjectPlugin> (*p.track);
            r.push_back (p);
        }
        return r;
    }

    /** The worst distance between two documents' objects at the ten times (by the ADM's interpolation). */
    inline double worstBetween (const adm::Document& a, const adm::Document& b)
    {
        if (a.objects.size() != b.objects.size()) return 1.0e9;
        double worst = 0;
        for (size_t i = 0; i < a.objects.size(); ++i)
            for (double t : times)
                worst = std::max (worst, distance (mo::toXyz (adm::positionAt (a.objects[i], t)), mo::toXyz (adm::positionAt (b.objects[i], t))));
        return worst;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto d = dir.getChildFile ("adm motion");
        d.deleteRecursively();
        d.createDirectory();
        ie::registerTypes (engine);
        const auto source = admtest::scene();                    // a 7.1 bed and 16 moving objects, five blocks each
        const auto sourceAudio = admtest::audio (24, (int) rate, 76);

        // 1. import: the blocks become the lanes
        auto a = aaftest::freshEdit (engine, d.getChildFile ("motion a.tracktionedit"));
        a->getUndoManager().beginNewTransaction ("Import ADM BW64");
        adm::Report ra;
        const int made = adm::toScene (*a, source, sourceAudio, d.getChildFile ("Audio Files"), "motion", te::TimePosition(), ra);
        auto placed = objectsOf (*a);
        auto* bus = ie::speakerBus (*a);
        int playing = 0, withLanes = 0;
        double worst = 0;
        for (size_t i = 0; i < placed.size() && i < source.objects.size(); ++i)
        {
            auto& p = placed[i];
            if (p.plugin == nullptr) continue;
            if (bus != nullptr && p.track->getOutput().getDestinationTrack() == bus) ++playing;
            if (mo::hasLanes (*p.plugin)) ++withLanes;
            for (double t : times)
                worst = std::max (worst, distance (lanesAt (*p.plugin, t), mo::toXyz (adm::positionAt (source.objects[i], t))));
        }
        check (made == 17 && placed.size() == 16 && playing == 16 && withLanes == 16,
               "ADM movement: an import makes each of the 16 objects an Object plug-in on its track, out to the speaker bus, its blocks its X, Y and Z lanes ("
               + juce::String (withLanes) + " with lanes, " + juce::String (playing) + " to the bus)");
        check (withLanes == 16 && worst < 1.0e-4,
               "ADM movement: the lanes move as the ADM does (ramps, 50 ms jumpPositions, steps; polar and Cartesian): 16 objects at ten times within 1e-4 (worst "
               + juce::String (worst, 9) + ")");

        // 2. exported unchanged: while the lanes are as imported, the file's own blocks, block for block
        adm::Document back;
        juce::AudioBuffer<float> backAudio;
        adm::Report rb;
        const bool exported = adm::fromScene (*a, rate, back, backAudio, rb);
        const auto diff = exported ? admtest::sameDocument (source, back, 1.0e-12) : rb.error;
        check (exported && diff.isEmpty(), "ADM movement: a session imported and exported again unchanged writes the file's own blocks, block for block"
                                            + (diff.isEmpty() ? juce::String() : " (" + diff + ")"));

        // 3. the lanes written back as blocks, one per segment (the session's movement as lanes alone, as the panner
        //    leaves it), then into a new session and out again: the positions at the ten times within 1e-4 each way
        for (auto o : im::scene::objects (*a))
            if (auto m = o.getChildWithName (adm::motionType); m.isValid()) o.removeChild (m, nullptr);
        adm::Document fromLanes;
        juce::AudioBuffer<float> lanesAudio;
        adm::Report rl;
        const bool viaLanes = adm::fromScene (*a, rate, fromLanes, lanesAudio, rl);
        bool onePerSegment = viaLanes && fromLanes.objects.size() == 16;
        for (size_t i = 0; onePerSegment && i < placed.size(); ++i)
        {
            std::vector<double> ts;
            for (auto* q : { placed[i].plugin->xParam.get(), placed[i].plugin->yParam.get(), placed[i].plugin->zParam.get() })
                for (auto& pt : mo::pointsOf (*q)) ts.push_back (pt.t);
            std::sort (ts.begin(), ts.end());
            ts.erase (std::unique (ts.begin(), ts.end()), ts.end());
            // a block before the first point (or at it), then one per segment; a step before a move adds one sample's block
            const auto n = fromLanes.objects[i].blocks.size();
            onePerSegment = n + 1 >= ts.size() && n <= ts.size() + 6;
        }
        const double worstOut = viaLanes ? worstBetween (source, fromLanes) : 1.0;
        check (viaLanes && onePerSegment && worstOut < 1.0e-4,
               "ADM movement: exported from the lanes, one block per segment, the 16 objects at ten times within 1e-4 of the file's (worst "
               + juce::String (worstOut, 9) + ")");

        auto c = aaftest::freshEdit (engine, d.getChildFile ("motion c.tracktionedit"));
        c->getUndoManager().beginNewTransaction ("Import ADM BW64");
        adm::Report rc;
        adm::toScene (*c, fromLanes, lanesAudio, d.getChildFile ("Audio Files"), "motion again", te::TimePosition(), rc);
        for (auto o : im::scene::objects (*c))
            if (auto m = o.getChildWithName (adm::motionType); m.isValid()) o.removeChild (m, nullptr);
        adm::Document twice;
        juce::AudioBuffer<float> twiceAudio;
        adm::Report rt;
        const bool again = adm::fromScene (*c, rate, twice, twiceAudio, rt);
        const double worstTwice = again ? worstBetween (source, twice) : 1.0;
        check (again && worstTwice < 1.0e-4,
               "ADM movement: 16 moving objects round-trip through the lanes (file, lanes, file, lanes, file): positions at ten times within 1e-4 (worst "
               + juce::String (worstTwice, 9) + ")");

        // 4. lanes edited after an import win over the file's blocks: an orbit written on the first object (the panner's)
        auto d2 = aaftest::freshEdit (engine, d.getChildFile ("motion d.tracktionedit"));
        d2->getUndoManager().beginNewTransaction ("Import ADM BW64");
        adm::Report rd;
        adm::toScene (*d2, source, sourceAudio, d.getChildFile ("Audio Files"), "motion orbit", te::TimePosition(), rd);
        auto placed2 = objectsOf (*d2);
        bool orbitWins = false;
        if (! placed2.empty() && placed2[0].plugin != nullptr)
        {
            namespace pn = tonkori::immersive::panner;
            pn::Orbit orbit;
            orbit.radius = 0.7;
            orbit.cycles = 1.0;
            pn::writeOrbit (*placed2[0].plugin, { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, orbit, nullptr);
            adm::Document edited;
            juce::AudioBuffer<float> editedAudio;
            adm::Report re;
            if (adm::fromScene (*d2, rate, edited, editedAudio, re) && edited.objects.size() == 16)
            {
                double w = 0;
                for (double t : times)
                    w = std::max (w, distance (mo::toXyz (adm::positionAt (edited.objects[0], t)), lanesAt (*placed2[0].plugin, t)));
                adm::Document others = source, otherBack = edited;
                others.objects.erase (others.objects.begin());
                otherBack.objects.erase (otherBack.objects.begin());
                const auto rest = admtest::sameDocument (others, otherBack, 1.0e-12);
                orbitWins = w < 1.0e-4 && edited.objects[0].blocks.size() > 300 && rest.isEmpty();
                if (! orbitWins) std::cout << "        orbit: worst " << w << ", " << edited.objects[0].blocks.size() << " blocks; the others: " << rest << std::endl;
            }
        }
        check (orbitWins, "ADM movement: an orbit written on an imported object's lanes is what the export writes (a block per segment); the 15 others still as the file had them");

        // 5. Size: an extent that changes (one size for all three axes) is a Size lane, and comes back
        {
            adm::Document sized;
            sized.sampleRate = rate;
            adm::Object o;
            o.name = "Growing";
            o.track = 0;
            for (int k = 0; k < 3; ++k)
            {
                adm::Block b;
                b.rtime = k * 0.3;
                b.duration = 0.3;
                b.meta.position.cartesian = true;
                b.meta.position.x = -0.5 + 0.5 * k; b.meta.position.y = 0.5; b.meta.position.z = 0;
                b.meta.width = b.meta.height = b.meta.depth = 0.1 + 0.25 * k;
                o.blocks.push_back (b);
            }
            sized.objects.push_back (o);
            auto e = aaftest::freshEdit (engine, d.getChildFile ("motion size.tracktionedit"));
            adm::Report rs;
            adm::toScene (*e, sized, admtest::audio (1, (int) rate, 7), d.getChildFile ("Audio Files"), "size", te::TimePosition(), rs);
            auto ps = objectsOf (*e);
            bool sizeLane = false, sizeBack = false;
            if (ps.size() == 1 && ps[0].plugin != nullptr)
            {
                auto sc = ie::CurveCopy::of (*ps[0].plugin->sizeParam);
                sizeLane = ! sc.empty() && std::abs (sc.valueAt (0.1) - 0.1f) < 1e-6f && std::abs (sc.valueAt (0.45) - 0.225f) < 1e-6f && std::abs (sc.valueAt (0.9) - 0.6f) < 1e-6f;
                for (auto n : im::scene::objects (*e))
                    if (auto m = n.getChildWithName (adm::motionType); m.isValid()) n.removeChild (m, nullptr);
                adm::Document out;
                juce::AudioBuffer<float> outAudio;
                adm::Report ro;
                if (adm::fromScene (*e, rate, out, outAudio, ro) && out.objects.size() == 1 && ! out.objects[0].blocks.empty())
                {
                    const auto& last = out.objects[0].blocks.back().meta;
                    sizeBack = std::abs (last.width - 0.6) < 1e-6 && last.width == last.height && last.height == last.depth;
                }
            }
            check (sizeLane && sizeBack, "ADM movement: an extent that grows (one size on every axis) is the Size lane, moving with the blocks, and is written back as the blocks' extent");
        }

        // 6. one undo takes the import away, the lanes and the speaker bus with it
        a->getUndoManager().undo();
        check (te::getAudioTracks (*a).isEmpty() && im::scene::objects (*a).isEmpty(),
               "ADM movement: one undo takes an import away, its Object plug-ins, lanes and speaker bus with its tracks");
    }
}
