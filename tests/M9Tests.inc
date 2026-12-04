// Included by EngineSelfTest.cpp. Automation lanes: points, ramps, drawing, and what the engine plays.

#include "model/Automation.h"

static void automationTests (te::Engine& engine, const juce::File& dir)
{
    namespace au = tonkori::automation;
    const double fs = 48000.0;
    auto src = dir.getChildFile ("auto_sine.wav");
    writeWav (src, sine (fs, 3.2, 1000.0, -6.0), fs, 32);
    auto edit = newEdit (engine, dir, "automation", 1);
    auto* t = te::getAudioTracks (*edit)[0];
    t->insertWaveClip ("sine", src, { { 0_tp, te::TimePosition::fromSeconds (3.2) } }, false);
    auto* vol = au::volumeOf (*t);
    check (vol != nullptr, "Automation: the track's volume is automatable");
    if (vol == nullptr) return;

    // lanes are saved on the track and survive by key
    au::show (*t, *vol, true);
    if (auto* pan = au::panOf (*t)) au::show (*t, *pan, true);
    check (au::lanes (*t).size() == 2 && au::lanes (*t)[0] == vol && au::isShown (*t, *vol), "Automation: volume and pan lanes shown on the track");
    au::show (*t, *au::panOf (*t), false);
    check (au::lanes (*t).size() == 1, "Automation: hiding a lane");

    // 0 dB to 1 s, down to -20 dB at 2 s, then held
    const float p0 = te::decibelsToVolumeFaderPosition (0.0f), p1 = te::decibelsToVolumeFaderPosition (-20.0f);
    auto* um = &edit->getUndoManager();
    au::addPoint (*vol, te::TimePosition::fromSeconds (1.0), p0, um);
    au::addPoint (*vol, te::TimePosition::fromSeconds (2.0), p1, um);
    check (vol->getCurve().getNumPoints() == 3, "Automation: the first point adds an anchor at the session start");

    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    auto out = renderTracks (engine, *edit, { t }, dir.getChildFile ("auto_out.wav"), fs, 3.0);
    auto levelAt = [&] (double sec)
    {
        const int a = (int) (sec * fs) - 1200, n = 2400;
        double sum = 0;
        for (int i = a; i < a + n; ++i) sum += (double) out.getSample (0, i) * out.getSample (0, i);
        return juce::Decibels::gainToDecibels (std::sqrt (sum / n) * std::sqrt (2.0));
    };
    const double l0 = levelAt (0.5), l1 = levelAt (1.5), l2 = levelAt (2.5);
    const double mid = te::volumeFaderPositionToDB (0.5f * (p0 + p1)) - 6.0;
    std::cout << "        level 0.5 s " << juce::String (l0, 2) << " dB, 1.5 s " << juce::String (l1, 2) << " dB (curve says " << juce::String (mid, 2)
              << "), 2.5 s " << juce::String (l2, 2) << " dB" << std::endl;
    check (std::abs (l0 + 6.0) < 0.1 && std::abs (l2 + 26.0) < 0.1 && std::abs (l1 - mid) < 0.6,
           "Automation: the engine plays the volume curve (0 dB, the ramp, -20 dB)");

    // ramp and hold over a range, thinning
    au::ramp (*vol, { te::TimePosition::fromSeconds (2.2), te::TimePosition::fromSeconds (2.8) }, p1, p0, um);
    check (std::abs (au::valueAt (*vol, te::TimePosition::fromSeconds (2.5)) - 0.5f * (p0 + p1)) < 0.01f
               && std::abs (au::valueAt (*vol, te::TimePosition::fromSeconds (2.1)) - p1) < 1e-4f,
           "Automation: a ramp over a selection, keeping the level before it");
    au::drawRange (*vol, { te::TimePosition::fromSeconds (0.1), te::TimePosition::fromSeconds (0.6) },
                   [p0] (te::TimePosition) { return p0; }, te::TimeDuration::fromSeconds (0.01), um);
    const int before = vol->getCurve().getNumPoints();
    um->beginNewTransaction ("Thin");
    au::simplify (*vol, { te::TimePosition(), te::TimePosition::fromSeconds (3.0) }, 0.001f, um);
    check (before > 40 && vol->getCurve().getNumPoints() < 12, "Automation: freehand drawing, then thinning out a flat stretch ("
           + juce::String (before) + " -> " + juce::String (vol->getCurve().getNumPoints()) + " points)");

    // undo takes it back
    edit->getUndoManager().undo();
    check (vol->getCurve().getNumPoints() == before, "Automation: undo");
}
