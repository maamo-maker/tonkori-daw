// Included by EngineSelfTest.cpp. Tempo map and warp.

#include "model/TempoWarp.h"

namespace tempotest
{
    /** Clicks (short 2 kHz bursts) at given times. */
    inline juce::AudioBuffer<float> clicks (double fs, double seconds, const std::vector<double>& at, float level = 0.6f)
    {
        juce::AudioBuffer<float> b (2, (int) (seconds * fs));
        b.clear();
        for (double t : at)
            for (int i = 0; i < (int) (0.01 * fs); ++i)
            {
                const int k = (int) (t * fs) + i;
                if (k >= b.getNumSamples()) break;
                const float v = level * (float) std::sin (juce::MathConstants<double>::twoPi * 2000.0 * i / fs) * (float) std::exp (-i / (0.002 * fs));
                b.setSample (0, k, v); b.setSample (1, k, v);
            }
        return b;
    }

    /** Times where the signal first rises above a threshold after silence. */
    inline std::vector<double> attacks (const juce::AudioBuffer<float>& b, double fs, float threshold = 0.05f)
    {
        std::vector<double> out;
        double last = -1;
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (std::abs (b.getSample (0, i)) > threshold && (last < 0 || i / fs - last > 0.1)) { out.push_back (i / fs); last = i / fs; }
        return out;
    }
}

static void tempoWarpTests (te::Engine& engine, const juce::File& dir)
{
    using namespace tempotest;
    namespace tp = tonkori::tempo;
    const double fs = 48000.0;

    // tempo detection on a click track at 128 BPM starting at 0.3 s, with accents and some off-beats
    {
        std::vector<double> beats;
        for (double t = 0.3; t < 12.0; t += 60.0 / 128.0) beats.push_back (t);
        auto all = beats;
        for (size_t i = 0; i + 1 < beats.size(); i += 2) all.push_back (beats[i] + 30.0 / 128.0);   // some eighths
        auto b = clicks (fs, 12.5, all);
        const auto est = tp::detect (b.getReadPointer (0), b.getNumSamples(), fs);
        const double period = 60.0 / 128.0;
        double phaseErr = std::fmod (est.firstBeat - 0.3 + 10 * period, period);
        if (phaseErr > period / 2) phaseErr -= period;
        std::cout << "        detected " << juce::String (est.bpm, 2) << " BPM (128), first beat " << juce::String (est.firstBeat, 3) << " s (0.300)" << std::endl;
        check (std::abs (est.bpm - 128.0) < 0.3 && std::abs (phaseErr) < 0.02, "Tempo: detects 128 BPM within 0.3 and the beat within 20 ms");
        // 92 BPM, no accents
        std::vector<double> b92;
        for (double t = 0.1; t < 14.0; t += 60.0 / 92.0) b92.push_back (t);
        auto c = clicks (fs, 14.5, b92);
        const auto e92 = tp::detect (c.getReadPointer (0), c.getNumSamples(), fs);
        std::cout << "        detected " << juce::String (e92.bpm, 2) << " BPM (92)" << std::endl;
        check (std::abs (e92.bpm - 92.0) < 0.3, "Tempo: detects 92 BPM within 0.3");
    }

    // tempo map: changes and metre
    {
        auto edit = newEdit (engine, dir, "tempo_map", 1);
        tp::setSessionTempo (*edit, 100.0);
        tp::setTempoAt (*edit, 8.0, 150.0);          // bar 3 in 4/4
        auto& ts = edit->tempoSequence;
        const double t8 = ts.toTime (te::BeatPosition::fromBeats (8.0)).inSeconds();
        const double t12 = ts.toTime (te::BeatPosition::fromBeats (12.0)).inSeconds();
        check (std::abs (t8 - 4.8) < 1e-6 && std::abs (t12 - (4.8 + 1.6)) < 1e-6 && ts.getNumTempos() == 2,
               "Tempo map: 100 BPM then 150 BPM from bar 3 (beat timing exact)");
        // metre change in a session of its own
        auto e2 = newEdit (engine, dir, "metre", 1);
        tp::setTimeSigAt (*e2, 16.0, 3, 4);        // bar 5 in 3/4
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        auto& ts2 = e2->tempoSequence;
        const auto bb = ts2.toBarsAndBeats (ts2.toTime (te::BeatPosition::fromBeats (19.0)));
        std::cout << "        beat 19 is bar " << bb.bars + 1 << " beat " << bb.getWholeBeats() + 1 << std::endl;
        check (bb.bars == 5 && bb.getWholeBeats() == 0, "Tempo map: a 3/4 bar from bar 5 (beat 19 is the first beat of bar 6)");
    }

    // warp markers: the click at 1.0 s in the source is pinned to play at 1.2 s
    {
        std::vector<double> at { 0.25, 0.5, 1.0, 1.5, 2.0 };
        auto src = dir.getChildFile ("warp_clicks.wav");
        writeWav (src, clicks (fs, 2.5, at), fs, 32);
        auto edit = newEdit (engine, dir, "warp", 1);
        auto* t = te::getAudioTracks (*edit)[0];
        auto clip = t->insertWaveClip ("clicks", src, { { 0_tp, te::TimePosition::fromSeconds (2.5) } }, false);
        tp::addMarker (*clip, 0.0);
        const int i = tp::addMarker (*clip, 1.0);
        tp::addMarker (*clip, 2.0);
        tp::moveMarkerToEditTime (*clip, i, 1.2);
        const auto m = tp::markers (*clip);
        check (m.size() == 3 && std::abs (m[1].target - 1.2) < 1e-9 && std::abs (tp::warpedTime (m, 0.5) - 0.6) < 1e-9 && std::abs (tp::warpedTime (m, 1.5) - 1.6) < 1e-9,
               "Warp: markers pin 1.0 s to 1.2 s; 0.5 s stretches to 0.6 s, 1.5 s to 1.6 s");
        const bool ok = tp::applyWarp (*clip, dir.getChildFile ("Warped Audio"));
        check (ok && clip->getOriginalFile().getParentDirectory().getFileName() == "Warped Audio" && tp::originalOf (*clip) == src,
               "Warp: rendered into Warped Audio, the clip plays it and remembers the original");
        auto out = renderTracks (engine, *edit, { t }, dir.getChildFile ("warp_out.wav"), fs, 2.5);
        const auto got = attacks (out, fs);
        juce::String s; for (auto g : got) s << juce::String (g, 3) << " ";
        std::cout << "        clicks play at " << s << "(0.3, 0.6, 1.2, 1.6, 2.0)" << std::endl;
        const double want[] = { 0.3, 0.6, 1.2, 1.6, 2.0 };
        bool placed = got.size() == 5;
        for (size_t k = 0; k < got.size() && k < 5; ++k) placed = placed && std::abs (got[k] - want[k]) < 0.012;
        check (placed, "Warp: every click plays where the markers put it (within 12 ms)");
        tp::clearWarp (*clip);
        check (clip->getOriginalFile() == src && tp::markers (*clip).empty(), "Warp: clear restores the original audio");

        // transients and quantise: markers on loose clicks, then onto a 1/8 grid at 120 BPM (0.25 s)
        std::vector<double> loose { 0.23, 0.49, 0.77, 0.98 };
        auto src2 = dir.getChildFile ("warp_loose.wav");
        writeWav (src2, clicks (fs, 1.5, loose), fs, 32);
        auto c2 = t->insertWaveClip ("loose", src2, { { te::TimePosition::fromSeconds (3.0), te::TimePosition::fromSeconds (4.5) } }, false);
        tp::setSessionTempo (*edit, 120.0);
        const int added = tp::addMarkersAtTransients (*c2);
        tp::quantiseMarkers (*c2, 0.5);
        tp::applyWarp (*c2, dir.getChildFile ("Warped Audio"));
        auto out2 = renderTracks (engine, *edit, { t }, dir.getChildFile ("warp_q.wav"), fs, 4.5);
        auto got2 = attacks (out2, fs);
        got2.erase (std::remove_if (got2.begin(), got2.end(), [] (double x) { return x < 2.9; }), got2.end());
        juce::String s2; for (auto g : got2) s2 << juce::String (g, 3) << " ";
        std::cout << "        " << added << " markers on transients; quantised clicks at " << s2 << "(grid 3.25, 3.5, 3.75, 4.0)" << std::endl;
        bool onGrid = got2.size() == 4 && added == 4;
        for (size_t k = 0; k < got2.size() && k < 4; ++k) onGrid = onGrid && std::abs (got2[k] - (3.25 + 0.25 * (double) k)) < 0.012;
        check (onGrid, "Warp: markers on the transients, quantised to 1/8, put every click on the grid (audio quantise)");
    }

    // follow the session tempo: a 128 BPM loop in a 96 BPM session plays its beats 96 BPM apart
    {
        std::vector<double> at;
        for (int k = 1; k < 8; ++k) at.push_back (k * 60.0 / 128.0);
        auto src = dir.getChildFile ("loop128.wav");
        writeWav (src, clicks (fs, 8 * 60.0 / 128.0, at), fs, 32);
        auto edit = newEdit (engine, dir, "follow", 1);
        tp::setSessionTempo (*edit, 96.0);
        auto* t = te::getAudioTracks (*edit)[0];
        auto clip = t->insertWaveClip ("loop", src, { { 0_tp, te::TimePosition::fromSeconds (5.0) } }, false);
        tp::followSessionTempo (*clip, 128.0);
        clip->setLength (te::TimeDuration::fromSeconds (8 * 60.0 / 96.0), true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
        auto out = renderTracks (engine, *edit, { t }, dir.getChildFile ("follow_out.wav"), fs, 5.0);
        const auto got = attacks (out, fs);
        juce::String s; for (auto g : got) s << juce::String (g, 3) << " ";
        std::cout << "        beats at " << s << "(every 0.625 s from 0.625)" << std::endl;
        bool ok = got.size() >= 6;
        for (size_t k = 0; k < got.size() && k < 6; ++k) ok = ok && std::abs (got[k] - 0.625 * (double) (k + 1)) < 0.015;
        check (ok, "Warp: a 128 BPM loop following a 96 BPM session plays its beats 0.625 s apart");
    }
}
