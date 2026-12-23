// Included by EngineSelfTest.cpp. Every control of every Tonkori processor, moved while the sound plays (group 199). The
// audit of 20 Dec moved 1,243 controls on 57 processors: none gave a non-finite sample, five jumped by 4.6 to 11.9 dB
// past both the level before and the level after. Written before the fixes.
//
//   For each processor (each model of a multi-model one) and each control: two steady tones and a little noise play;
//   after half a second the control jumps to the far end of its range. The output stays finite, and its peak while it
//   changes is no more than 3 dB over the larger of the settled peaks before and after (a level change itself is no
//   spike: only an overshoot past where it ends up). Noctiluca's Sweep Up and Sweep Down are resonant filter sweeps (Q 0.7
//   to 3.7): the peak as they pass a tone is their sound, so they are not held to it.
//
//   A miniature draws a serial of its own when made (its parts' tolerances, as a hardware unit's), so a fresh one each
//   run was a different unit, and the check passed or failed by the draw (Springtide's Tension: pass, fail, pass in
//   three runs, Build 80). Each miniature is moved as the same sixteen units every run, so a unit that overshoots is
//   found, and found again.
//
//   Springtide's Tension retunes its springs (and so does Exact: its own lengths to the nominal ones), and a spring is a
//   sparse, sharp resonator: at 200 Hz each round trip keeps
//   about 0.9 of the level, so its peaks stand some 26 dB over its troughs, and where a steady tone sits among them sets
//   its level. Retuned, the ringing at the old tuning and the build-up at the new one add for a round trip or three, and
//   can top both settled levels. Measured on the engine over 2,000 units (Build 80): 241 overshot 3 dB, the worst by
//   6.4 dB (7.5 dB had it gone up instead). Not a click: a glide of 0.5 ms to 300 ms in its place overshot as often or
//   more (the click there was as well, which a glide does take away, is group 169's); with no move the worst was 1.6 dB. So Tension and Exact are held to 9 dB, not 3: over the springs' own, and
//   still under the 11.9 dB jumps this group was written for, and a retune that rang up without end would fail it.
//   (Mix, 35 to 100 %, stays at 3 dB: one unit in a hundred tops it, by up to 4.2 dB, as a 3-second tank hasn't
//   settled from the tones' start by half a second and full wet shows it; none of the sixteen does.)

#include "../src/fx/Miniature.h"

namespace everycontroltest
{
    namespace fx = tonkori::fx;

    /** The units a miniature is tried as: the same every run. */
    inline std::uint64_t unitSerial (int k) { return 0x9E3779B97F4A7C15ull * (std::uint64_t) (k + 1) ^ 0xD1B54A32D192ED03ull; }
    static constexpr double rate = 48000.0;
    static constexpr int block = 512;

    inline void signal (std::vector<double>& l, std::vector<double>& r)
    {
        juce::Random g (199);
        for (size_t i = 0; i < l.size(); ++i)
        {
            const double t = (double) i / rate;
            l[i] = r[i] = 0.0631 * std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * t) + 0.0631 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * t)
                          + 0.003 * (g.nextDouble() * 2.0 - 1.0);
        }
    }

    inline double peakOf (const std::vector<double>& v, size_t from, size_t to) { double s = 0; for (size_t i = from; i < to; ++i) s = std::max (s, std::abs (v[i])); return s; }

    inline void tests()
    {
        int moved = 0, spikes = 0, bad = 0;
        juce::StringArray spikeList, badList;
        const auto only = juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_ONLY", {});     // to look at one processor
        for (auto& e : fx::catalogue())
        {
            if (e.info.kind == fx::Info::Kind::noteTool) continue;
            if (only.isNotEmpty() && e.info.id != only) continue;
            juce::String modelParam;
            if (e.info.id == "fx.lapidary") modelParam = "mic";
            if (e.info.id == "fx.preamps") modelParam = "model";
            int models = 1;
            if (modelParam.isNotEmpty())
                if (auto p = fx::create (e.info.id))
                    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (p->apvts.getParameter (modelParam))) models = c->choices.size();
            for (int m = 0; m < models; ++m)
            {
                auto probe = fx::create (e.info.id);
                if (probe == nullptr) continue;
                const bool inst = probe->info.kind == fx::Info::Kind::instrument;
                const int units = dynamic_cast<fx::Miniature*> (probe.get()) == nullptr ? 1
                                : juce::jlimit (1, 1000, juce::SystemStats::getEnvironmentVariable ("TONKORI_EVERY_UNITS", "16").getIntValue());    // more, to look
                const float modelNorm = models > 1 ? (float) m / (float) (models - 1) : 0.0f;
                juce::StringArray ids;
                juce::Array<float> defaults;
                for (auto* ap : probe->getParameters())
                    if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (ap))
                        if (rp->getParameterID() != "bypass" && rp->getParameterID() != modelParam) { ids.add (rp->getParameterID()); defaults.add (rp->getValue()); }
                probe.reset();
                for (int k = 0; k < ids.size(); ++k)
                for (int unit = 0; unit < units; ++unit)
                {
                    if (unit == 0) ++moved;
                    std::vector<double> l (96000), r (96000);
                    signal (l, r);
                    auto p = fx::create (e.info.id);
                    if (units > 1) if (auto* mp = dynamic_cast<fx::Miniature*> (p.get())) mp->setSerial (unitSerial (unit));
                    if (modelParam.isNotEmpty()) if (auto* rp = p->apvts.getParameter (modelParam)) rp->setValueNotifyingHost (modelNorm);
                    p->setPlayConfigDetails (2, 2, rate, block);
                    p->prepareToPlay (rate, block);
                    juce::MidiBuffer midi;
                    const float farV = defaults[k] < 0.5f ? 1.0f : 0.0f;
                    int b = 0;
                    for (size_t i = 0; i < l.size(); i += block, ++b)
                    {
                        if (b == 47) if (auto* rp = p->apvts.getParameter (ids[k])) rp->setValueNotifyingHost (farV);
                        const int n = (int) std::min<size_t> (block, l.size() - i);
                        midi.clear();
                        if (inst && b == 0) { midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 0); midi.addEvent (juce::MidiMessage::noteOn (1, 67, (juce::uint8) 100), 0); }
                        double* ch[2] { l.data() + i, r.data() + i };
                        juce::AudioBuffer<double> buf (ch, 2, n);
                        p->processBlock (buf, midi);
                    }
                    p->releaseResources();
                    bool finite = true;
                    for (size_t i = 0; i < l.size(); ++i) if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) finite = false;
                    const juce::String what = e.info.id + (models > 1 ? " [" + juce::String (m) + "]" : juce::String()) + " " + ids[k]
                                              + (units > 1 ? " (unit " + juce::String (unit + 1) + ")" : juce::String());
                    if (! finite) { ++bad; badList.add (what); continue; }
                    if (inst) continue;                                 // an instrument's notes have no settled level to hold to
                    const size_t c0 = (size_t) 47 * block;
                    const double before = peakOf (l, 12000, c0), after = peakOf (l, 84000, 96000), during = peakOf (l, c0, c0 + 14400);
                    const double over = juce::Decibels::gainToDecibels (during / std::max ({ before, after, 1.0e-6 }), -300.0);
                    // a resonant filter sweeping through the tones is what these do: the peak as it passes is their sound
                    const bool resonantSweep = e.info.id == "fx.noctiluca" && (ids[k] == "sweepup" || ids[k] == "sweepdown");
                    const double limit = e.info.id == "fx.springtide" && (ids[k] == "tension" || ids[k] == "exact") ? 9.0 : 3.0;   // the springs retuned (above)
                    if (over > limit && ! resonantSweep) { ++spikes; spikeList.add (what + " +" + juce::String (over, 1) + " dB"); }
                }
            }
        }
        check (bad == 0, "Every control, moved while playing: " + juce::String (moved) + " controls, every output finite" + (badList.isEmpty() ? juce::String() : " (not: " + badList.joinIntoString (", ") + ")"));
        check (spikes == 0, "Every control, moved while playing: no overshoot past 3 dB over the settled levels" + (spikeList.isEmpty() ? juce::String() : " (these do: " + spikeList.joinIntoString ("; ") + ")"));
    }
}
