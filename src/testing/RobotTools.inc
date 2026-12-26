// Included by Robot.inc: `--robot tools`. "When I switch tools while editing there is an audible click" (the owner,
// 20 Dec). A steady tone plays and the app's own output is watched, sample by sample, while every tool is chosen by
// letter, by number and on the toolbar, and while the first click, and the first edit, is made with each.
//
//   A pure tone obeys x[n] = 2 cos(w) x[n-1] - x[n-2]. What breaks that is a click, and by how much is the size of the
//   step in it. The tone is 441.7 Hz, so a jump from one grid line to another cannot land on the same phase by luck.

struct ToneWatch
{
    static constexpr double hz = 441.7;
    std::atomic<float> step { 0.0f }, quietest { 1.0f };
    std::atomic<int> blocks { 0 };
    double x1 = 0, x2 = 0; int warm = 0; float windowPeak = 0; int inWindow = 0;       // the audio thread's
    std::vector<float> kept = std::vector<float> (48000);                                // the second after reset(): what the click looked like
    std::atomic<int> numKept { 48000 };

    void tap (const float* const* o, int numOuts, int n, double rate)
    {
        if (numOuts < 1) return;
        const double c = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * hz / rate);
        for (int i = 0; i < n; ++i)
        {
            const double x = o[0][i];
            if (const int k = numKept.load (std::memory_order_relaxed); k < (int) kept.size()) { kept[(size_t) k] = (float) x; numKept.store (k + 1, std::memory_order_release); }
            if (warm >= 2) { const float r = (float) std::abs (x - c * x1 + x2); if (r > step.load (std::memory_order_relaxed)) step.store (r, std::memory_order_relaxed); }
            else ++warm;
            x2 = x1; x1 = x;
            windowPeak = juce::jmax (windowPeak, (float) std::abs (x));
            if (++inWindow >= 240)                                                      // 5 ms: more than a cycle, so its peak is the level
            {
                if (windowPeak < quietest.load (std::memory_order_relaxed)) quietest.store (windowPeak, std::memory_order_relaxed);
                windowPeak = 0; inWindow = 0;
            }
        }
        blocks.fetch_add (1);
    }
    void reset() { step.store (0.0f); quietest.store (1.0f); numKept.store (0, std::memory_order_release); }

    /** The kept second, in words: how many breaks, how long the silence, the largest and where. */
    juce::String shape (float limit, double rate = 48000.0) const
    {
        const int n = numKept.load (std::memory_order_acquire);
        const double c = 2.0 * std::cos (2.0 * juce::MathConstants<double>::pi * hz / rate);
        int breaks = 0, last = -1000, silent = 0, longest = 0, longestAt = 0, first = -1;
        for (int i = 2; i < n; ++i)
        {
            const double r = std::abs ((double) kept[(size_t) i] - c * kept[(size_t) i - 1] + kept[(size_t) i - 2]);
            if (r > limit) { if (i - last > 64) ++breaks; last = i; if (first < 0) first = i; }
            if (kept[(size_t) i] == 0.0f) { if (++silent > longest) { longest = silent; longestAt = i - silent + 1; } } else silent = 0;
        }
        return juce::String (breaks) + " breaks, the first " + juce::String (first / rate * 1000.0, 1) + " ms after" + (longest > 8 ? "; silent for " + juce::String (longest / rate * 1000.0, 2) + " ms at " + juce::String (longestAt / rate * 1000.0, 1) + " ms" : juce::String());
    }
};
std::shared_ptr<ToneWatch> toneWatch;
juce::StringArray toolClicks;                               // what was louder than the limit in the step just run
te::EditItemID steadyId, sideId;

static void toolsPump (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static juce::String dbOf (float g) { return g <= 1.0e-7f ? juce::String ("none") : juce::String (juce::Decibels::gainToDecibels (g, -200.0f), 1) + " dB"; }

/** Does something while the tone plays and reports the largest step it put into the output. */
void toolsMeasure (const juce::String& what, std::function<void()> act, float limit, bool keepsPlaying = true, int listenMs = 350)
{
    auto w = toneWatch;
    if (w == nullptr || ! edit()) return;
    auto& tr = edit()->getTransport();
    if (keepsPlaying && (! tr.isPlaying() || tr.getPosition().inSeconds() > 95.0)) { playFrom (20.0); toolsPump (300); }
    toolsPump (120);
    w->reset();
    const int b0 = w->blocks.load();
    act();
    toolsPump (listenMs);
    const float s = w->step.load(), q = w->quietest.load();
    const bool heard = s > limit;
    report.add ("        " + what.paddedRight (' ', 62) + " step " + dbOf (s).paddedLeft (' ', 9) + "   level's lowest " + juce::String (q, 3)
                + (tr.isPlaying() ? "" : "   (stopped)") + (heard ? "   <-- CLICK: " + w->shape (limit) : ""));
    log ("  " + what + ": step " + dbOf (s) + ", lowest " + juce::String (q, 3) + ", " + juce::String (w->blocks.load() - b0) + " blocks" + (heard ? "  CLICK: " + w->shape (limit) : ""));
    if (heard) toolClicks.add (what + " (" + dbOf (s) + ")");
}

te::WaveAudioClip* toolsClip (te::EditItemID id) { return edit() ? dynamic_cast<te::WaveAudioClip*> (te::findClipForID (*edit(), id)) : nullptr; }
juce::Rectangle<float> toolsRect (te::Clip& c)
{
    auto* canvas = autoCanvas();
    return canvas != nullptr ? canvas->getLocalArea (nullptr, mc.arrange->getScreenBoundsOfClip (c)).toFloat() : juce::Rectangle<float>();
}
juce::TextButton* toolsButton (const juce::String& text)
{
    std::function<juce::TextButton* (juce::Component&)> find = [&] (juce::Component& c) -> juce::TextButton*
    {
        for (auto* ch : c.getChildren())
        {
            if (auto* b = dynamic_cast<juce::TextButton*> (ch)) if (b->getButtonText() == text && b->isVisible()) return b;
            if (auto* b = find (*ch)) return b;
        }
        return nullptr;
    };
    return mc.toolbar != nullptr ? find (*mc.toolbar) : nullptr;
}
void toolsKey (juce::juce_wchar k)
{
    if (auto* top = mc.getTopLevelComponent())
        if (auto* peer = top->getPeer()) { mc.grabKeyboardFocus(); peer->handleKeyPress (juce::KeyPress ((int) k, 0, k)); }
}
juce::String toolsResult() { return toolClicks.isEmpty() ? juce::String() : juce::String (toolClicks.size()) + " clicked: " + toolClicks.joinIntoString ("; "); }

void buildToolsScript()
{
    // -56.5 dBFS, under a tone at -10 dBFS. The engine's own 2 ms fade, a raised cosine, bends this tone by -65 dB (and by
    // -58 through the live stretcher); what was heard as clicks measured -31 to -44 dB, and the dropouts -10 to -29
    const float limit = 0.0015f;
    const juce::StringArray names = tui::toolNames();
    const juce::String letters ("srgtfca");

    S ("New Session", [this] { answer (sessions().getChildFile ("Tools Robot")); invoke (Cmd::newSet); },
       [this] { return current().getFileName().startsWith ("Tools Robot") ? juce::String() : juce::String ("no session"); }, 1500);

    S ("A steady tone on the first track, a silent clip on the second; the tone comes out whole", [this]
       {
           auto writeTone = [this] (const juce::File& f, double gain)
           {
               f.deleteFile();
               juce::WavAudioFormat wav;
               std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
               std::unique_ptr<juce::AudioFormatWriter> w (os != nullptr ? wav.createWriterFor (os.get(), 48000.0, 2, 32, {}, 0) : nullptr);
               if (w == nullptr) return;
               os.release();
               juce::AudioBuffer<float> b (2, 48000 * 120);
               for (int i = 0; i < b.getNumSamples(); ++i)
                   for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (gain * std::sin (2.0 * juce::MathConstants<double>::pi * ToneWatch::hz * i / 48000.0)));
               w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
           };
           auto steady = fixtures.getChildFile ("steady tone.wav"), side = fixtures.getChildFile ("silent.wav");
           writeTone (steady, 0.3); writeTone (side, 0.0);
           edit()->ensureNumberOfAudioTracks (4);
           if (auto c = tracks()[0]->insertWaveClip ("Steady", steady, { { 0_tp, te::TimePosition::fromSeconds (120.0) }, {} }, false)) steadyId = c->itemID;
           if (auto c = tracks()[1]->insertWaveClip ("Side", side, { { te::TimePosition::fromSeconds (30.0), te::TimePosition::fromSeconds (90.0) }, {} }, false)) sideId = c->itemID;
           edit()->getUndoManager().clearUndoHistory();          // no step's Undo can reach the clips themselves
           mc.view->follow = false; mc.view->viewStart = 0.0; mc.view->pixelsPerSecond = 7.0; mc.view->changed();
           toneWatch = std::make_shared<ToneWatch>();
           {
               const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
               auto w = toneWatch;
               tonkori::audio::VirtualAudioDevice::outputTap() = [w] (const float* const* o, int no, int n, double rate) { w->tap (o, no, n, rate); };
           }
           playFrom (20.0);
           toolsPump (1200);
           toolClicks.clear();
           for (int i = 0; i < 3; ++i) toolsMeasure ("nothing done", [] {}, 0.0005f);
       },
       [this] { if (toolsClip (steadyId) == nullptr || toolsClip (sideId) == nullptr) return juce::String ("the clips were not made");
                if (toneWatch->quietest.load() < 0.29f) return "the tone's level is " + juce::String (toneWatch->quietest.load(), 3);
                return toolsResult(); }, 500);

    S ("Playing: every tool chosen by its letter, its number and on the toolbar: nothing in the audio", [this, names, letters, limit]
       {
           toolClicks.clear();
           for (int i = 0; i < names.size(); ++i)
           {
               toolsMeasure (names[i] + ": letter " + juce::String::charToString (letters[i]).toUpperCase(), [this, letters, i] { toolsKey (letters[i]); }, limit);
               if ((int) mc.view->tool != i) toolClicks.add (names[i] + ": the letter did not choose it");
               toolsKey (letters[(i + 1) % names.size()]); toolsPump (60);
               toolsMeasure (names[i] + ": number " + juce::String (i + 1), [this, i] { toolsKey ((juce::juce_wchar) ('1' + i)); }, limit);
               if ((int) mc.view->tool != i) toolClicks.add (names[i] + ": the number did not choose it");
               toolsKey (letters[(i + 1) % names.size()]); toolsPump (60);
               toolsMeasure (names[i] + ": toolbar", [this, names, i] { if (auto* b = toolsButton (names[i])) b->triggerClick(); else toolClicks.add (names[i] + ": no button"); }, limit);
               if ((int) mc.view->tool != i) toolClicks.add (names[i] + ": the button did not choose it");
           }
       }, [this] { return toolsResult(); }, 300);

    S ("Playing: the first click with each tool on the clip that is sounding, no drag", [this, names, limit]
       {
           toolClicks.clear();
           for (int i = 0; i < names.size(); ++i)
               for (int half = 0; half < (i == 0 ? 2 : 1); ++half)
               {
                   auto* canvas = autoCanvas(); auto* c = toolsClip (steadyId);
                   if (canvas == nullptr || c == nullptr) { toolClicks.add ("no clip"); return; }
                   mc.view->tool = (tui::Tool) i; mc.view->changed(); toolsPump (60);
                   const auto r = toolsRect (*c);
                   const auto at = juce::Point<float> (r.getX() + 7.0f * 60.3f, i == 0 ? r.getY() + r.getHeight() * (half == 0 ? 0.3f : 0.8f) : r.getCentreY());
                   const double before = pos();
                   transaction ("tools click");
                   toolsMeasure (names[i] + (i == 0 ? (half == 0 ? " (upper half)" : " (lower half)") : "") + ": click on the sounding clip", [this, canvas, at] { pointer (*canvas, at); }, limit);
                   const double moved = pos() - before;
                   if (std::abs (moved) > 3.0) report.add ("              the playhead jumped " + juce::String (moved, 1) + " s");
                   if (tracks()[0]->getClips().size() > 1) { edit()->getUndoManager().undo(); toolsPump (200); }
               }
       }, [this] { return toolsResult(); }, 300);

    S ("Playing: the first click with each tool on empty space", [this, names, limit]
       {
           toolClicks.clear();
           for (int i = 0; i < names.size(); ++i)
           {
               auto* canvas = autoCanvas(); auto* c = toolsClip (sideId);
               if (canvas == nullptr || c == nullptr) { toolClicks.add ("no clip"); return; }
               mc.view->tool = (tui::Tool) i; mc.view->changed(); toolsPump (60);
               const auto r = toolsRect (*c);
               const auto at = juce::Point<float> (7.0f * 12.3f, r.getCentreY());                  // the second track, before its clip
               const double before = pos();
               toolsMeasure (names[i] + ": click on empty space", [this, canvas, at] { pointer (*canvas, at); }, limit);
               const double moved = pos() - before;
               if (std::abs (moved) > 3.0) report.add ("              the playhead jumped " + juce::String (moved, 1) + " s");
           }
       }, [this] { return toolsResult(); }, 300);

    S ("Playing: an edit with each tool on another track's clip, which is silent", [this, names, limit]
       {
           toolClicks.clear();
           for (int i = 0; i < names.size(); ++i)
           {
               auto* canvas = autoCanvas(); auto* c = toolsClip (sideId);
               if (canvas == nullptr || c == nullptr) { toolClicks.add ("no clip"); return; }
               mc.view->tool = (tui::Tool) i; mc.view->changed(); toolsPump (60);
               const auto r = toolsRect (*c);
               const float y = i == 0 ? r.getY() + r.getHeight() * 0.8f : r.getCentreY();
               const float x = i == (int) tui::Tool::trim || i == (int) tui::Tool::fade ? r.getX() + 10.0f : r.getX() + 7.0f * 30.3f;
               std::vector<juce::Point<float>> path;
               if (i != (int) tui::Tool::split) for (int k = 1; k <= 6; ++k) path.push_back ({ x + 6.0f * (float) k, y });
               transaction ("tools edit");
               toolsMeasure (names[i] + (path.empty() ? ": cut" : ": drag") + " on the silent clip", [this, canvas, x, y, path] { pointer (*canvas, { x, y }, path); }, limit);
               if (i != (int) tui::Tool::range && i != (int) tui::Tool::scrub)
                   toolsMeasure (names[i] + ": and its Undo", [this] { invoke (Cmd::undo); }, limit);
           }
       }, [this] { return toolsResult(); }, 300);

    S ("Playing: an edit with each tool on the clip that is sounding, away from the playhead", [this, names, limit]
       {
           toolClicks.clear();
           for (int round = 0; round < 5; ++round)
           for (int i : { (int) tui::Tool::split, (int) tui::Tool::trim, (int) tui::Tool::fade })
           {
               auto* canvas = autoCanvas(); auto* c = toolsClip (steadyId);
               if (canvas == nullptr || c == nullptr) { toolClicks.add ("no clip"); return; }
               mc.view->tool = (tui::Tool) i; mc.view->changed(); toolsPump (60);
               const auto r = toolsRect (*c);
               const float y = r.getCentreY(), x = i == (int) tui::Tool::split ? r.getX() + 7.0f * 110.3f : r.getRight() - 12.0f;
               std::vector<juce::Point<float>> path;
               if (i != (int) tui::Tool::split) for (int k = 1; k <= 6; ++k) path.push_back ({ x - 6.0f * (float) k, y });
               transaction ("tools edit");
               toolsMeasure (names[i] + " on the sounding clip, 15 s or more from the playhead", [this, canvas, x, y, path] { pointer (*canvas, { x, y }, path); }, limit);
               toolsMeasure (names[i] + ": and its Undo", [this] { invoke (Cmd::undo); }, limit);
           }
       }, [this] { return toolsResult(); }, 300);

    S ("Playing: a jump asked for (the ruler's click), Stop and Play: how much of a step each makes", [this, limit]
       {
           toolClicks.clear();
           for (int k = 0; k < 4; ++k)
               toolsMeasure ("the playhead sent somewhere else, as the ruler's click does", [this, k] { edit()->getTransport().setPosition (te::TimePosition::fromSeconds (33.123 + 7.777 * k)); }, limit);
           for (int k = 0; k < 3; ++k)
           {
               toolsMeasure ("Space: Stop, and the playhead back at the marker", [this] { invoke (Cmd::playStop); }, limit);
               toolsMeasure ("Play, from the middle of the clip", [this, k] { edit()->getTransport().setPosition (te::TimePosition::fromSeconds (41.231 + k)); edit()->getTransport().play (false); }, limit, false);
           }
       }, [this] { return toolsResult(); }, 300);

    S ("Playing: a clip played through the live stretcher (no proxy): the same edits on the silent clip", [this, names, limit]
       {
           toolClicks.clear();
           auto* c = toolsClip (steadyId);
           if (c == nullptr) { toolClicks.add ("no clip"); return; }
           c->setUsesProxy (false);
           toolsPump (800);
           toolsMeasure ("nothing done", [] {}, limit);
           for (int i : { (int) tui::Tool::grab, (int) tui::Tool::trim, (int) tui::Tool::fade, (int) tui::Tool::split })
           {
               auto* canvas = autoCanvas(); auto* side = toolsClip (sideId);
               if (canvas == nullptr || side == nullptr) { toolClicks.add ("no clip"); return; }
               mc.view->tool = (tui::Tool) i; mc.view->changed(); toolsPump (60);
               const auto r = toolsRect (*side);
               const float y = r.getCentreY(), x = i == (int) tui::Tool::trim || i == (int) tui::Tool::fade ? r.getX() + 10.0f : r.getX() + 7.0f * 30.3f;
               std::vector<juce::Point<float>> path;
               if (i != (int) tui::Tool::split) for (int k = 1; k <= 6; ++k) path.push_back ({ x + 6.0f * (float) k, y });
               transaction ("tools edit");
               toolsMeasure (names[i] + " on the silent clip", [this, canvas, x, y, path] { pointer (*canvas, { x, y }, path); }, limit);
               toolsMeasure (names[i] + ": and its Undo", [this] { invoke (Cmd::undo); }, limit);
           }
           toolsMeasure ("the playhead sent somewhere else", [this] { edit()->getTransport().setPosition (te::TimePosition::fromSeconds (52.345)); }, limit);
           if (auto* again = toolsClip (steadyId)) again->setUsesProxy (true);
           toolsPump (500);
       }, [this] { return toolsResult(); }, 300);

    S ("Stopped: every tool chosen and clicked: silence stays silent (the Audition tool plays, and says so)", [this, names, letters, limit]
       {
           edit()->getTransport().stop (false, false);
           toolsPump (400);
           toolClicks.clear();
           for (int i = 0; i < names.size(); ++i)
           {
               toolsMeasure (names[i] + ": letter, stopped", [this, letters, i] { toolsKey (letters[i]); }, limit, false);
               auto* canvas = autoCanvas(); auto* c = toolsClip (steadyId);
               if (canvas == nullptr || c == nullptr) { toolClicks.add ("no clip"); return; }
               const auto r = toolsRect (*c);
               const float x = r.getX() + 7.0f * 60.3f;
               transaction ("tools click");
               toolsMeasure (names[i] + ": click on the clip, stopped", [this, canvas, x, r] { pointer (*canvas, { x, r.getCentreY() }); },
                             i == (int) tui::Tool::scrub ? 10.0f : limit, false);
               if (tracks()[0]->getClips().size() > 1) { edit()->getUndoManager().undo(); toolsPump (200); }
           }
       }, [this] { return toolsResult(); }, 300);

    S ("The MIDI editor's tools, chosen while the tone plays", [this, limit]
       {
           toolClicks.clear();
           if (tracks().size() < 3) { toolClicks.add ("no third track"); return; }
           auto mcl = tracks()[2]->insertMIDIClip ("Notes", { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (18.0) }, nullptr);
           if (mcl == nullptr) { toolClicks.add ("no MIDI clip"); return; }
           for (int k = 0; k < 8; ++k) mcl->getSequence().addNote (60 + k, te::BeatPosition::fromBeats (k), te::BeatDuration::fromBeats (0.5), 90, 0, nullptr);
           mc.openMidiEditor (*mcl, 0);
           toolsPump (600);
           juce::Array<juce::TextButton*> found;
           std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
           { for (auto* ch : c.getChildren()) { if (auto* b = dynamic_cast<juce::TextButton*> (ch)) if (b->getRadioGroupId() == 12) found.add (b); walk (*ch); } };
           if (mc.clipDock != nullptr) walk (*mc.clipDock);
           if (found.size() < 4) toolClicks.add ("found " + juce::String (found.size()) + " of its tools");
           for (auto* b : found) toolsMeasure ("MIDI editor: " + b->getButtonText(), [b] { b->triggerClick(); }, limit);
       }, [this] { return toolsResult(); }, 300);

    S ("Recording: a click on the ruler, on empty timeline, with Range on a clip, and an Audition press: the take goes on", [this]
       {
           toolClicks.clear();
           auto* canvas = autoCanvas();
           auto rulers = allById ("arrange.ruler");
           auto* side = toolsClip (sideId);
           if (canvas == nullptr || rulers.isEmpty() || side == nullptr) { toolClicks.add ("no canvas, ruler or clip"); return; }
           auto* ruler = rulers.getFirst();
           edit()->getTransport().stop (false, false);
           toolsPump (200);
           mc.setInsertMarker (te::TimePosition::fromSeconds (100.0));
           armFirstTrack (true);
           toolsPump (300);
           const double recordedFrom = juce::Time::getMillisecondCounterHiRes();
           invoke (Cmd::record);
           toolsPump (900);
           auto going = [this, recordedFrom] (const juce::String& after)
           {
               toolsPump (150);
               auto& tr = edit()->getTransport();
               log ("  after " + after + ": at " + juce::String (tr.getPosition().inSeconds(), 2) + " s, " + juce::String ((juce::Time::getMillisecondCounterHiRes() - recordedFrom) / 1000.0, 2) + " s on the clock since Record");
               if (! tr.isRecording()) toolClicks.add (after + " ended the take");
               else if (std::abs (tr.getPosition().inSeconds() - 101.5) > 6.0) toolClicks.add (after + " moved the playhead to " + juce::String (tr.getPosition().inSeconds(), 1) + " s");
           };
           going ("nothing");
           const auto r = toolsRect (*side);
           pointer (*ruler, { 7.0f * 20.0f, (float) tonkori::ui::ArrangeView::rulerBaseHeight - 6.0f }); going ("a click on the ruler");
           mc.view->tool = tui::Tool::smart; pointer (*canvas, { 7.0f * 12.0f, r.getCentreY() }); going ("a click on empty timeline");
           mc.view->tool = tui::Tool::range; pointer (*canvas, { r.getX() + 60.0f, r.getCentreY() }); going ("a click with Range on a clip");
           mc.view->tool = tui::Tool::scrub; pointer (*canvas, { r.getX() + 60.0f, r.getCentreY() }); going ("a press with Audition");
           mc.view->tool = tui::Tool::smart; mc.view->changed();
           edit()->getTransport().stop (false, false);
           armFirstTrack (false);
           toolsPump (300);
       }, [this] { return toolsResult().replace ("clicked", "faults"); }, 300);

    S ("The watch taken off", [this]
       {
           const juce::ScopedLock sl (tonkori::audio::VirtualAudioDevice::inputLock());
           tonkori::audio::VirtualAudioDevice::outputTap() = nullptr;
           if (edit()) edit()->getTransport().stop (false, false);
       }, [] { return juce::String(); }, 300);
}
