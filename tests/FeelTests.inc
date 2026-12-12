// Included by EngineSelfTest.cpp. Build 63 (main line), "Feel": the motion that the display's own refresh drives
// (group 122). Written before the code.
// - The playhead glides: drawn every display frame from the transport's last position and its time, it advances
//   evenly (within 1 ms of a frame's worth) while the transport reports in uneven audio blocks, never steps back
//   except at a locate or a loop, and snaps there.
// - Keys on the MIDI editor's keyboard go down as notes sound, further for a harder note; they come back to rest
//   within 250 ms of the note's end, with a small settle; the sustain pedal holds them down until it lifts.
// - Which notes sound at a moment comes from the clip: its notes and its sustain pedal (CC 64).
// - A glow rises at once and fades; a spring eases a view to where it is sent (98 % in about 120 ms).
// - Reduced motion: every one of these goes straight to its end, with nothing eased or sprung.

namespace feeltest
{
    namespace mo = tonkori::ui::motion;

    inline void tests()
    {
        const double frame = 1.0 / 120.0;
        mo::mode() = mo::Mode::smooth;

        // 1. the playhead's glide
        {
            mo::Glide g;
            juce::Random r (63);
            double clockNow = 10.0, reportedAt = 10.0, transport = 5.0, lastDrawn = -1.0, worst = 0.0;
            bool back = false;
            double nextReport = clockNow;
            g.update (transport, reportedAt, true, 1.0);
            for (int f = 0; f < 1200; ++f)                       // 10 s at 120 frames a second
            {
                clockNow += frame;
                while (nextReport <= clockNow)                   // the audio thread reports every 512 samples at 48 kHz, 0 to 3 ms late
                {
                    transport += 512.0 / 48000.0;
                    reportedAt = nextReport + r.nextDouble() * 0.003;
                    nextReport += 512.0 / 48000.0;
                    if (reportedAt <= clockNow) g.update (transport, reportedAt, true, 1.0);
                }
                const double drawn = g.at (clockNow);
                if (lastDrawn >= 0.0)
                {
                    if (drawn < lastDrawn) back = true;
                    if (f > 30) worst = juce::jmax (worst, std::abs ((drawn - lastDrawn) - frame));
                }
                lastDrawn = drawn;
            }
            check (! back && worst < 0.001, "Feel: the playhead glides, every frame a frame's worth on (worst " + juce::String (worst * 1000.0, 3)
                                                + " ms off) while the transport reports in uneven blocks, never stepping back");

            // a locate or a loop snaps at once
            g.update (2.0, clockNow, true, 1.0);
            check (std::abs (g.at (clockNow + frame) - (2.0 + frame)) < 0.0005, "Feel: a locate or a loop moves the playhead there at once");
            g.update (7.5, clockNow, false, 1.0);
            check (g.at (clockNow + 1.0) == 7.5, "Feel: stopped, the playhead stays where the transport is");
        }

        // 2. keys go down with the note, further for a harder note, back within 250 ms, held by the pedal
        {
            auto run = [frame] (mo::KeyboardMotion& k, double seconds)
            {
                for (double t = 0.0; t < seconds; t += frame) k.step (frame);
            };
            mo::KeyboardMotion soft, hard;
            std::array<juce::uint8, 128> on {};
            on[60] = 40;
            soft.set (on, false);
            on[60] = 127;
            hard.set (on, false);
            run (soft, 0.08);
            run (hard, 0.08);
            const double d40 = soft.depth (60), d127 = hard.depth (60);
            check (d127 > d40 + 0.2 && d40 > 0.25 && hard.depth (61) == 0.0,
                   "Feel: a played key goes down, further at velocity 127 (" + juce::String (d127, 2) + ") than at 40 (" + juce::String (d40, 2) + "); its neighbour stays up");

            std::array<juce::uint8, 128> off {};
            hard.set (off, false);
            double restAt = -1.0, lowest = 0.0;
            for (double t = 0.0; t < 0.6; t += frame)
            {
                hard.step (frame);
                lowest = juce::jmin (lowest, hard.depth (60));
                if (restAt < 0.0 && std::abs (hard.depth (60)) < 0.02) restAt = t;
                if (restAt >= 0.0 && std::abs (hard.depth (60)) >= 0.02) restAt = -1.0;   // it must stay at rest
            }
            check (restAt >= 0.0 && restAt <= 0.25 && lowest < -0.002 && lowest > -0.1,
                   "Feel: a released key is back at rest within 250 ms (" + juce::String (restAt * 1000.0, 0) + " ms), with a small settle above rest ("
                       + juce::String (-lowest * 100.0, 1) + " % of its travel)");

            mo::KeyboardMotion pedal;
            on.fill (0); on[64] = 100;
            pedal.set (on, false);
            run (pedal, 0.1);
            pedal.set (off, true);                                   // note off, pedal down
            run (pedal, 0.5);
            const double held = pedal.depth (64);
            pedal.set (off, false);                                  // pedal up
            run (pedal, 0.3);
            check (held > 0.2 && std::abs (pedal.depth (64)) < 0.02, "Feel: with the sustain pedal down a released key stays down (" + juce::String (held, 2)
                                                                        + "), and comes up when the pedal lifts");
            check (pedal.glow (64) < 0.05 && hard.glow (60) < 0.05, "Feel: a key's glow fades once it is up");
        }

        // 3. which notes sound at a moment: the clip's notes and its pedal
        {
            te::MidiList list;
            list.addNote (60, te::BeatPosition::fromBeats (0.0), te::BeatDuration::fromBeats (1.0), 90, 0, nullptr);
            list.addNote (64, te::BeatPosition::fromBeats (0.5), te::BeatDuration::fromBeats (1.0), 30, 0, nullptr);
            list.addControllerEvent (te::BeatPosition::fromBeats (2.0), 64, 127 << 7, nullptr);
            list.addControllerEvent (te::BeatPosition::fromBeats (3.0), 64, 0, nullptr);
            auto a = mo::soundingAt (list, 0.75), b = mo::soundingAt (list, 1.25), c = mo::soundingAt (list, 2.5), d = mo::soundingAt (list, 3.5);
            check (a.velocity[60] == 90 && a.velocity[64] == 30 && b.velocity[60] == 0 && b.velocity[64] == 30 && ! a.pedal && c.pedal && ! d.pedal,
                   "Feel: the notes sounding and the sustain pedal at a moment come from the clip");
        }

        // 4. a glow and an eased view
        {
            mo::Glow glow;
            glow.set (1.0);
            glow.step (frame);
            const double lit = glow.level;
            glow.set (0.0);
            for (int i = 0; i < 24; ++i) glow.step (frame);        // 200 ms
            check (lit > 0.9 && glow.level < 0.3 && glow.level > 0.0, "Feel: a glow is lit at once and fades over about 150 ms");

            mo::Spring view;
            view.snap (0.0);
            view.target = 100.0;
            double at98 = -1.0, peak = 0.0;
            for (double t = 0.0; t < 0.5; t += frame)
            {
                view.step (frame);
                peak = juce::jmax (peak, view.value);
                if (at98 < 0.0 && view.value >= 98.0) at98 = t;
            }
            check (at98 > 0.06 && at98 < 0.16 && peak <= 100.5, "Feel: a view sent somewhere eases there, 98 % in " + juce::String (at98 * 1000.0, 0)
                                                                      + " ms, without overshooting");
        }

        // 4b. an eased zoom keeps the moment under the anchor where it is, every frame, and ends exactly at the new zoom;
        //     an eased page turn (Follow) lands where it was sent
        {
            mo::ViewEase z;
            z.zoom (60.0, 240.0, 300.0, 10.0);          // 60 to 240 px a second, anchored 300 px in, the view starting at 10 s
            const double anchorTime = 10.0 + 300.0 / 60.0;
            double worst = 0.0, pps = 60.0, start = 10.0;
            int frames = 0;
            while (z.active() && frames < 240) { z.step (frame, pps, start); worst = juce::jmax (worst, std::abs ((start + 300.0 / pps) - anchorTime)); ++frames; }
            check (worst < 1.0e-9 && std::abs (pps - 240.0) < 1.0e-9 && frames > 6 && frames < 40,
                   "Feel: an eased zoom keeps the moment under the anchor in place every frame and ends at the new zoom (" + juce::String (frames) + " frames)");
            mo::ViewEase p;
            p.scrollTo (10.0, 42.0);
            pps = 60.0; start = 10.0; frames = 0;
            bool back = false;
            double last = start;
            while (p.active() && frames < 240) { p.step (frame, pps, start); back = back || start < last - 1.0e-9; last = start; ++frames; }
            check (std::abs (start - 42.0) < 1.0e-9 && ! back && frames < 40, "Feel: an eased page turn moves on without going back and lands where it was sent");
        }

        // 5. reduced motion: straight to the end
        {
            mo::mode() = mo::Mode::reduced;
            mo::Spring view;
            view.snap (0.0);
            view.target = 100.0;
            view.step (frame);
            mo::KeyboardMotion k;
            std::array<juce::uint8, 128> on {};
            on[60] = 127;
            k.set (on, false);
            k.step (frame);
            const double down = k.depth (60);
            on.fill (0);
            k.set (on, false);
            k.step (frame);
            mo::Glow glow;
            glow.set (1.0); glow.step (frame); glow.set (0.0); glow.step (frame);
            mo::ViewEase z;
            z.zoom (60.0, 240.0, 300.0, 10.0);
            double pps = 60.0, start = 10.0;
            z.step (frame, pps, start);
            mo::mode() = mo::Mode::smooth;
            check (view.value == 100.0 && down > 0.9 && k.depth (60) == 0.0 && glow.level == 0.0 && pps == 240.0 && ! z.active(),
                   "Feel: with motion reduced, views, zooms, keys and glows go straight to where they are going");
        }
    }
}
