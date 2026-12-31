// Included by Robot.inc: `--robot transport`. One rule for the transport, tried in the app as a hand would: what a click
// on a clip, a lane, the ruler and the loop does, where Play and Record then start, and that nothing on the timeline can
// end a take. (The engine's part of it is group 228.)

te::EditItemID trClipA, trClipB, trClipLate;
juce::StringArray trNotes;      // what a step found wrong

static te::TimePosition trSecs (double s) { return te::TimePosition::fromSeconds (s); }
void trStop() { if (edit()) { auto& t = edit()->getTransport(); if (t.isPlaying()) mc.stopTransport(); t.setPosition (mc.insertMarker()); } toolsPump (60); }
void trFresh (double loopFrom, double loopTo, bool on)
{
    trStop();
    auto& t = edit()->getTransport();
    t.looping = false;
    t.setLoopRange ({ trSecs (loopFrom), trSecs (loopTo) });
    t.looping = on;
    mc.view->timeSelection.reset(); mc.view->rangeTracks.clear();
    mc.selectionManager.deselectAll();
    mc.view->follow = false; mc.view->followPaused = false;
    mc.view->tool = tui::Tool::smart; mc.view->mode = tui::EditMode::grid;
    mc.view->viewStart = 0.0; mc.view->pixelsPerSecond = 30.0; mc.view->changed();
    mc.preRollOn = mc.postRollOn = false;
    toolsPump (60);
}
/** A press (and a drag), as a hand makes them, with the keys held. */
void trMouse (juce::Component& c, juce::Point<float> from, std::vector<juce::Point<float>> path = {}, int mods = 0, int clicks = 1)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto t0 = juce::Time::getCurrentTime();
    auto event = [&] (juce::Point<float> p, int m, bool dragged)
    {
        return juce::MouseEvent (source, p, juce::ModifierKeys (m), juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), from, t0, clicks, dragged);
    };
    const int left = juce::ModifierKeys::leftButtonModifier;
    c.mouseDown (event (from, left | mods, false));
    auto last = from;
    for (auto p : path) { c.mouseDrag (event (p, left | mods, true)); last = p; }
    c.mouseUp (event (last, mods, ! path.empty()));
    if (clicks == 2) c.mouseDoubleClick (event (from, left | mods, false));
}
juce::Component* trRuler() { auto r = allById ("arrange.ruler"); return r.isEmpty() ? nullptr : r.getFirst(); }
float trX (double seconds) { return (float) mc.view->timeToX (trSecs (seconds)); }
te::Clip* trClip (te::EditItemID id) { return edit() ? te::findClipForID (*edit(), id) : nullptr; }
juce::Point<float> trOn (te::Clip& c, double seconds, float height) { const auto r = toolsRect (c); return { trX (seconds), r.getY() + r.getHeight() * height }; }
/** The lane under a clip's track, where there is no clip. */
juce::Point<float> trLane (double seconds) { auto* c = trClip (trClipA); const auto r = c != nullptr ? toolsRect (*c) : juce::Rectangle<float>(); return { trX (seconds), r.getCentreY() }; }
double trCursor() { return mc.insertMarker().inSeconds(); }
static bool trNear (double a, double b, double by = 0.002) { return std::abs (a - b) <= by; }
static juce::String trS (double s) { return juce::String (s, 3) + " s"; }

/** Presses Play and says where it started: the engine's own record of it, and where the playhead is a moment later has to agree with
    that. (Until 30 Dec it was the position a moment later, less the time since the press: on a slow Mac the sixth of a second before
    the first sound was taken for a start that much too early.) How long it took to begin is said, and is a fault when long. */
double trPlayedFrom()
{
    const double pressed = juce::Time::getMillisecondCounterHiRes();
    invoke (Cmd::playStop);
    double p = pos(), since = 0.0;
    for (int i = 0; i < 60; ++i) { toolsPump (10); p = pos(); since = (juce::Time::getMillisecondCounterHiRes() - pressed) * 0.001; if (isPlaying() && i > 25) break; }
    if (! isPlaying()) { trNotes.add ("Play did not begin"); return p; }
    const double from = edit()->getTransport().getTimeWhenStarted().inSeconds(), late = since - (p - from);
    log ("        from " + trS (from) + ", " + juce::String (juce::roundToInt (1000.0 * late)) + " ms after the press");
    if (late < -0.05 || late > 0.6) trNotes.add ("started at " + trS (from) + " and " + trS (since) + " after the press it was at " + trS (p));
    return from;
}

void buildTransportScript()
{
    using juce::String;
    const int shift = juce::ModifierKeys::shiftModifier;

    S ("New Session", [this] { answer (sessions().getChildFile ("Transport Robot")); invoke (Cmd::newSet); },
       [this] { return current().getFileName().startsWith ("Transport Robot") ? String() : String ("no session"); }, 1500);

    S ("Three clips: 5 to 9 s, 12 to 14 s, 20 to 24 s", [this]
       {
           auto f = fixtures.getChildFile ("transport.wav");
           f.deleteFile();
           juce::WavAudioFormat wav;
           std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
           if (std::unique_ptr<juce::AudioFormatWriter> w { os != nullptr ? wav.createWriterFor (os.get(), 48000.0, 2, 24, {}, 0) : nullptr })
           {
               os.release();
               juce::AudioBuffer<float> b (2, 48000 * 10);
               for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, 0.2f * std::sin (0.05f * (float) i));
               w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
           }
           edit()->ensureNumberOfAudioTracks (3);
           auto put = [&] (double a, double b) { auto c = tracks()[0]->insertWaveClip ("Clip", f, { { trSecs (a), trSecs (b) }, {} }, false); return c != nullptr ? c->itemID : te::EditItemID(); };
           trClipA = put (5.0, 9.0); trClipB = put (12.0, 14.0); trClipLate = put (20.0, 24.0);
           edit()->getUndoManager().clearUndoHistory();
           trFresh (4.0, 8.0, false);
       },
       [this] { return trClip (trClipA) != nullptr && trClip (trClipLate) != nullptr && autoCanvas() != nullptr && trRuler() != nullptr ? String() : String ("no clips"); }, 1200);

    S ("A clip clicked on its bar: it is selected, the cursor is at its start, and Play starts there, Loop off or on", [this]
       {
           trNotes.clear();
           for (bool on : { false, true })
           {
               trFresh (4.0, 8.0, on);
               auto* c = trClip (trClipA); auto* canvas = autoCanvas();
               trMouse (*canvas, trOn (*c, 6.6, 0.8f));
               if (! mc.selectionManager.isSelected (c)) trNotes.add ("not selected");
               if (! trNear (trCursor(), 5.0)) trNotes.add ("the cursor at " + trS (trCursor()));
               const double from = trPlayedFrom();
               if (! trNear (from, 5.0, 0.15)) trNotes.add (String (on ? "Loop on" : "Loop off") + ": played from " + trS (from));
               trStop();
           }
           // the loop stays where it was, and the same with a clip before the loop and one after it
           for (auto [id, start] : std::vector<std::pair<te::EditItemID, double>> { { trClipB, 12.0 }, { trClipLate, 20.0 } })
           {
               trFresh (14.0, 18.0, true);
               auto* c = trClip (id);
               trMouse (*autoCanvas(), trOn (*c, start + 1.1, 0.8f));
               const double from = trPlayedFrom();
               if (! trNear (from, start, 0.15)) trNotes.add ("Loop 14 to 18 s on, the clip at " + trS (start) + ": played from " + trS (from));
               if (! trNear (edit()->getTransport().getLoopRange().getStart().inSeconds(), 14.0)) trNotes.add ("the loop moved");
               trStop();
           }
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("A clip chosen while it plays: Stop, then Play starts at that clip", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, true);
           mc.setInsertMarker (trSecs (4.0));
           invoke (Cmd::playStop); toolsPump (400);
           const double before = pos();
           trMouse (*autoCanvas(), trOn (*trClip (trClipLate), 21.3, 0.8f));
           toolsPump (100);
           if (pos() < before || pos() > before + 1.0) trNotes.add ("the click moved what was playing, to " + trS (pos()));
           invoke (Cmd::playStop); toolsPump (120);
           const double from = trPlayedFrom();
           if (! trNear (from, 20.0, 0.15)) trNotes.add ("played from " + trS (from));
           trStop();
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("A click in a clip's upper half puts the cursor at the place clicked", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, false);
           trMouse (*autoCanvas(), trOn (*trClip (trClipA), 7.0, 0.3f));
           if (! trNear (trCursor(), 7.0, 0.05)) trNotes.add ("the cursor at " + trS (trCursor()));
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("A time selection: the cursor goes to its start; Play and Record start there; Loop does not override it", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, true);
           trMouse (*autoCanvas(), trLane (15.0), { trLane (15.6), trLane (16.4), trLane (17.0) });
           if (! mc.view->timeSelection || ! trNear (mc.view->timeSelection->getStart().inSeconds(), 15.0, 0.07)) trNotes.add ("no selection");
           if (! trNear (trCursor(), 15.0, 0.07)) trNotes.add ("the cursor at " + trS (trCursor()));
           const double from = trPlayedFrom();
           if (! trNear (from, 15.0, 0.2)) trNotes.add ("played from " + trS (from));
           trStop();
           // Shift-click: it reaches to there, from its far end
           trMouse (*autoCanvas(), trLane (19.0), {}, juce::ModifierKeys::shiftModifier);
           if (! mc.view->timeSelection || ! trNear (mc.view->timeSelection->getEnd().inSeconds(), 19.0, 0.07) || ! trNear (mc.view->timeSelection->getStart().inSeconds(), 15.0, 0.07))
               trNotes.add ("Shift-click did not reach");
           // and from the cursor, with no selection
           trFresh (4.0, 8.0, false);
           mc.setInsertMarker (trSecs (15.0));
           trMouse (*autoCanvas(), trLane (17.0), {}, juce::ModifierKeys::shiftModifier);
           if (! mc.view->timeSelection || ! trNear (mc.view->timeSelection->getStart().inSeconds(), 15.0, 0.07) || ! trNear (mc.view->timeSelection->getEnd().inSeconds(), 17.0, 0.07))
               trNotes.add ("Shift-click from the cursor did not select");
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("Play Selection plays it from its start to its end and stops", [this]
       {
           trFresh (4.0, 8.0, true);
           mc.view->timeSelection = te::TimeRange (trSecs (15.0), trSecs (15.6));
           invoke (Cmd::playSelection);
           toolsPump (250);
           trNotes.clear();
           if (! isPlaying() || pos() < 14.9) trNotes.add ("did not play it");
       },
       [this] { if (isPlaying()) trNotes.add ("still playing at " + trS (pos())); trStop(); return trNotes.joinIntoString ("; "); }, 1200);

    S ("Loop is a switch: it moves neither the loop nor the cursor, whatever is selected; Loop Selection puts it on the selection, then is the switch", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, true);
           auto& t = edit()->getTransport();
           mc.selectionManager.selectOnly (trClip (trClipLate));
           auto isAt = [&] (double a, double b) { return trNear (t.getLoopRange().getStart().inSeconds(), a) && trNear (t.getLoopRange().getEnd().inSeconds(), b); };
           invoke (Cmd::loopOnOff); if (t.looping.get() || ! isAt (4.0, 8.0)) trNotes.add ("with a clip selected it did not turn off");
           invoke (Cmd::loopOnOff); if (! t.looping.get() || ! isAt (4.0, 8.0)) trNotes.add ("nor on again where it was");
           invoke (Cmd::loopSelection); if (! t.looping.get() || ! isAt (20.0, 24.0)) trNotes.add ("Loop Selection did not go to the clip");
           invoke (Cmd::loopSelection); if (t.looping.get()) trNotes.add ("Loop Selection again did not turn it off");
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Stop, pressed when stopped already, goes back to the start and changes nothing else", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, true);
           mc.selectionManager.selectOnly (trClip (trClipA));
           mc.setInsertMarker (trSecs (6.0));
           invoke (Cmd::playStop); toolsPump (200);
           invoke (Cmd::stopOnly); toolsPump (60);
           if (! trNear (trCursor(), 6.0)) trNotes.add ("the first Stop moved the cursor to " + trS (trCursor()));
           invoke (Cmd::stopOnly); toolsPump (60);
           if (! trNear (trCursor(), 0.0) || ! trNear (pos(), 0.0)) trNotes.add ("the second did not go to the start");
           if (! mc.selectionManager.isSelected (trClip (trClipA)) || ! trNear (edit()->getTransport().getLoopRange().getStart().inSeconds(), 4.0)) trNotes.add ("it changed something else");
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("The ruler: a click places the cursor, a drag across moves the timeline at any zoom, up and down zooms, Shift selects, a double-click shows the selection", [this]
       {
           trNotes.clear();
           auto* r = trRuler();
           const float y = (float) r->getHeight() > 40 ? 34.0f : (float) r->getHeight() - 4.0f;
           trFresh (4.0, 8.0, false);
           trMouse (*r, { trX (10.0), y });
           if (! trNear (trCursor(), 10.0, 0.07)) trNotes.add ("a click: the cursor at " + trS (trCursor()));
           for (double pps : { 0.6, 30.0, 6000.0 })
           {
               trFresh (4.0, 8.0, false);
               mc.setInsertMarker (trSecs (3.0));
               mc.view->pixelsPerSecond = pps; mc.view->viewStart = 400.0 / pps; mc.view->changed();
               trMouse (*r, { 500.0f, y }, { { 480.0f, y }, { 350.0f, y }, { 200.0f, y } });
               const double moved = (mc.view->viewStart - 400.0 / pps) * pps;
               if (std::abs (moved - 300.0) > 1.5) trNotes.add ("at " + String (pps, 1) + " pixels a second a drag of 300 moved it " + String (moved, 1));
               if (! trNear (trCursor(), 3.0) || mc.view->timeSelection) trNotes.add ("the drag moved the cursor or selected time");
           }
           trFresh (4.0, 8.0, false);
           trMouse (*r, { 300.0f, y }, { { 300.0f, y + 20.0f }, { 300.0f, y + 60.0f } });
           if (mc.view->pixelsPerSecond < 40.0) trNotes.add ("a drag down did not zoom in");
           trFresh (4.0, 8.0, false);
           mc.setInsertMarker (trSecs (2.0));
           trMouse (*r, { trX (10.0), y }, { { trX (12.0), y }, { trX (15.0), y } }, juce::ModifierKeys::shiftModifier);
           if (! mc.view->timeSelection || ! trNear (mc.view->timeSelection->getEnd().inSeconds(), 15.0, 0.07)) trNotes.add ("Shift-drag did not select");
           mc.view->timeSelection = te::TimeRange (trSecs (12.0), trSecs (14.0));
           trMouse (*r, { trX (3.0), y }, {}, 0, 2);
           toolsPump (400);
           const double left = mc.view->viewStart, right = left + (double) autoCanvas()->getWidth() / mc.view->pixelsPerSecond;
           if (left > 12.0 || right < 14.0 || right - left > 2.6) trNotes.add ("a double-click shows " + trS (left) + " to " + trS (right));
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("A click on the loop selects what is in it", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, true);
           trMouse (*trRuler(), { trX (6.0), 6.0f });
           if (! mc.view->timeSelection || ! trNear (mc.view->timeSelection->getStart().inSeconds(), 4.0) || ! trNear (mc.view->timeSelection->getEnd().inSeconds(), 8.0)) trNotes.add ("not selected");
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("The loop clicked, the arrow keys are its: moved by the grid and by its length, longer and shorter, doubled and halved", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, true);
           mc.view->gridIndex = 4; mc.view->triplet = false;           // 1/16: 0.125 s at 120 a minute
           mc.selectionManager.selectOnly (trClip (trClipA));
           trMouse (*trRuler(), { trX (6.0), 6.0f });
           auto isAt = [&] (const char* what, double a, double b)
           {
               const auto l = edit()->getTransport().getLoopRange();
               if (! trNear (l.getStart().inSeconds(), a) || ! trNear (l.getEnd().inSeconds(), b)) trNotes.add (String (what) + ": " + trS (l.getStart().inSeconds()) + " to " + trS (l.getEnd().inSeconds()));
               if (! mc.view->loopChosen() || ! trNear (trCursor(), a)) trNotes.add (String (what) + ": what is selected did not go with it");
           };
           invoke (Cmd::nudgeRight);  isAt ("Right", 4.125, 8.125);
           invoke (Cmd::nudgeLeft);   isAt ("Left", 4.0, 8.0);
           invoke (Cmd::trackAbove);  isAt ("Up", 8.0, 12.0);
           invoke (Cmd::trackBelow);  isAt ("Down", 4.0, 8.0);
           invoke (Cmd::loopLonger);  isAt ("Longer", 4.0, 8.125);
           invoke (Cmd::loopShorter); isAt ("Shorter", 4.0, 8.0);
           invoke (Cmd::loopDouble);  isAt ("Double", 4.0, 12.0);
           invoke (Cmd::loopHalve);   isAt ("Halve", 4.0, 8.0);
           for (int i = 0; i < 8; ++i) invoke (Cmd::loopHalve);
           isAt ("Halved to the grid and no further", 4.0, 4.125);
           if (! trNear (trClip (trClipA)->getPosition().getStart().inSeconds(), 5.0)) trNotes.add ("the clip moved");
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Up and Down step from track to track, the cursor's time kept; Shift with the arrows selects from the cursor, and lets go the same way", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, false);
           mc.view->gridIndex = 4; mc.view->triplet = false;
           auto ts = tracks();
           mc.selectionManager.selectOnly (ts[0]);
           mc.setInsertMarker (trSecs (2.0));
           auto chosen = [&] { juce::String s; for (int i = 0; i < ts.size(); ++i) if (mc.selectionManager.isSelected (ts[i])) s << String (i + 1); return s; };
           auto ranged = [&] { juce::String s; for (int i = 0; i < ts.size(); ++i) if (mc.view->rangeTracks.contains (ts[i]->itemID)) s << String (i + 1); return s; };
           auto want = [&] (const char* what, bool ok) { if (! ok) trNotes.add (String (what) + ": tracks " + chosen() + ", time on " + ranged()
                                                                                + (mc.view->timeSelection ? " " + trS (mc.view->timeSelection->getStart().inSeconds()) + " to " + trS (mc.view->timeSelection->getEnd().inSeconds()) : String())); };
           auto time = [&] (double a, double b) { return mc.view->timeSelection && trNear (mc.view->timeSelection->getStart().inSeconds(), a) && trNear (mc.view->timeSelection->getEnd().inSeconds(), b); };
           invoke (Cmd::trackBelow);  want ("Down", chosen() == "2" && trNear (trCursor(), 2.0));
           invoke (Cmd::trackAbove);  want ("Up", chosen() == "1");
           invoke (Cmd::trackAbove);  want ("Up at the top", chosen() == "1");
           invoke (Cmd::extendDown);  want ("Shift Down", chosen() == "12");
           invoke (Cmd::extendUp);    want ("Shift Up", chosen() == "1");
           invoke (Cmd::trackBelow);
           invoke (Cmd::extendRight); want ("Shift Right", time (2.0, 2.125) && ranged() == "2" && trNear (trCursor(), 2.0));
           invoke (Cmd::extendRight); want ("Shift Right again", time (2.0, 2.25));
           invoke (Cmd::extendDown);  want ("then Shift Down", time (2.0, 2.25) && ranged() == "23");
           invoke (Cmd::extendUp);    want ("then Shift Up", ranged() == "2");
           invoke (Cmd::trackAbove);  want ("then Up", time (2.0, 2.25) && ranged() == "1");
           invoke (Cmd::extendLeft);
           invoke (Cmd::extendLeft);  want ("Shift Left twice", ! mc.view->timeSelection && trNear (trCursor(), 2.0) && chosen() == "1");
           invoke (Cmd::extendLeft);  want ("Shift Left past it", time (1.875, 2.0) && trNear (trCursor(), 1.875));
           invoke (Cmd::nudgeRight);  want ("Right moves what is selected", time (2.0, 2.125));
       }, [this] { mc.view->timeSelection.reset(); mc.view->rangeTracks.clear(); return trNotes.joinIntoString ("; "); }, 100);

    S ("Playing: a click on the ruler or on an empty lane goes on from there, with Loop on too", [this]
       {
           trNotes.clear();
           auto* r = trRuler();
           for (int k = 0; k < 2; ++k)
           {
               trFresh (4.0, 8.0, true);
               mc.setInsertMarker (trSecs (5.0));
               invoke (Cmd::playStop); toolsPump (300);
               if (k == 0) trMouse (*r, { trX (16.0), 34.0f }); else trMouse (*autoCanvas(), trLane (16.0));
               toolsPump (250);
               if (! isPlaying() || pos() < 15.9 || pos() > 17.2) trNotes.add (String (k == 0 ? "the ruler" : "the lane") + ": at " + trS (pos()));
               trStop();
           }
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Follow: an edit by hand while playing pauses it; Stop brings it back", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, false);
           mc.view->follow = true;
           mc.setInsertMarker (trSecs (1.0));
           invoke (Cmd::playStop); toolsPump (300);
           if (! mc.view->isFollowing()) trNotes.add ("not following at first");
           auto* c = trClip (trClipA);
           const auto from = trOn (*c, 6.0, 0.8f);
           trMouse (*autoCanvas(), from, { from.translated (10.0f, 0.0f), from.translated (30.0f, 0.0f) });
           if (mc.view->isFollowing()) trNotes.add ("still following after a clip was moved");
           edit()->getUndoManager().undo();
           trStop();
           invoke (Cmd::playStop); toolsPump (150);
           if (! mc.view->isFollowing()) trNotes.add ("not following again after Stop");
           trStop();
           mc.view->follow = false;
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Recording: nothing on the timeline ends the take: lane, ruler, marker keys, Home, the counter, Loop, a drag of the loop", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, false);
           te::MarkerClip::Ptr m;
           edit()->ensureMarkerTrack();
           edit()->getMarkerManager().createMarker (1, trSecs (18.0), te::TimeDuration(), nullptr);
           for (auto* in : edit()->getAllInputDevices()) { (void) in->setTarget (tracks()[2]->itemID, true, nullptr); in->setRecordingEnabled (tracks()[2]->itemID, true); break; }
           mc.setInsertMarker (trSecs (15.0));
           toolsPump (300);
           invoke (Cmd::record); toolsPump (500);
           if (! edit()->getTransport().isRecording()) { trNotes.add ("it did not record"); return; }
           auto* r = trRuler();
           const std::vector<std::pair<const char*, std::function<void()>>> acts {
               { "a click on a lane", [this] { trMouse (*autoCanvas(), trLane (16.5)); } },
               { "a click on the ruler", [this, r] { trMouse (*r, { trX (3.0), 34.0f }); } },
               { "Next Marker", [this] { invoke (Cmd::nextMarker); } },
               { "Home", [this] { invoke (Cmd::insertMarkerToStart); } },
               { "Loop", [this] { invoke (Cmd::loopOnOff); } },
               { "Loop Selection", [this] { invoke (Cmd::loopSelection); } },
               { "Play Selection", [this] { mc.view->timeSelection = te::TimeRange (trSecs (1.0), trSecs (2.0)); invoke (Cmd::playSelection); mc.view->timeSelection.reset(); } },
               { "a drag of the loop", [this, r] { trMouse (*r, { trX (6.0), 6.0f }, { { trX (9.0), 6.0f }, { trX (12.0), 6.0f } }); } } };
           for (auto& [what, act] : acts)
           {
               const double before = pos(), t0 = juce::Time::getMillisecondCounterHiRes();
               act();
               toolsPump (120);
               const double want = before + (juce::Time::getMillisecondCounterHiRes() - t0) * 0.001;
               if (! edit()->getTransport().isRecording()) { trNotes.add (String (what) + " ended it"); return; }
               // (a slow device falls behind the clock: only a jump back, or ahead of it, is a move)
               if (pos() < before - 0.05 || pos() > want + 0.35) trNotes.add (String (what) + " moved the playhead, from " + trS (before) + " to " + trS (pos()));
           }
           invoke (Cmd::record); toolsPump (400);
           // (a slow device hands over its last block late: a late take is waited for, and said; a lost one is a fault)
           int late = 0;
           for (; late < 60 && tracks()[2]->getClips().isEmpty(); ++late) toolsPump (100);
           if (late > 0) log ("  the take came " + String (late * 100) + " ms late");
           if (tracks()[2]->getClips().isEmpty()) trNotes.add ("no take was kept");
       }, [this] { trStop(); return trNotes.joinIntoString ("; "); }, 300);

    S ("Recording round the loop from a cursor inside it: the first pass from the cursor, then the loop, each on its lane", [this]
       {
           trNotes.clear();
           for (auto* c : tracks()[2]->getClips()) c->removeFromParent();
           trFresh (15.0, 17.0, true);
           mc.setInsertMarker (trSecs (16.0));
           invoke (Cmd::record);
       },
       [this]
       {
           invoke (Cmd::record); toolsPump (500);
           juce::StringArray lanes;
           const int n = tonkori::takes::numLanes (*tracks()[2]);
           for (int l = 1; l <= n; ++l) for (auto* c : tonkori::takes::clipsOnLane (*tracks()[2], l)) lanes.add (String (c->getPosition().getStart().inSeconds(), 1) + " to " + String (c->getPosition().getEnd().inSeconds(), 1));
           trStop(); edit()->getTransport().looping = false;
           log ("  lanes: " + lanes.joinIntoString ("; "));
           return n >= 3 && lanes[0] == "16.0 to 17.0" && lanes[1] == "15.0 to 17.0" ? String() : "lanes: " + lanes.joinIntoString ("; ");
       }, 6200);

    S ("The MIDI editor's Space and ruler are the app's: Play starts at the cursor it placed, and Stop puts the playhead back", [this]
       {
           trNotes.clear();
           trFresh (4.0, 8.0, false);
           auto clip = tracks()[1]->insertMIDIClip ({ trSecs (4.0), trSecs (8.0) }, nullptr);
           if (clip == nullptr) { trNotes.add ("no clip"); return; }
           clip->getSequence().addNote (60, te::BeatPosition::fromBeats (1.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
           mc.openMidiEditor (*clip, 0); toolsPump (400);
           auto* e = mc.currentMidiEditor();
           if (e == nullptr) { trNotes.add ("no editor"); return; }
           auto& s = e->getState();
           const double beat = std::round (s.viewStart + 200.0 / s.pxPerBeat);
           trMouse (e->getRuler(), { (float) ((beat - s.viewStart) * s.pxPerBeat), 16.0f });
           const double want = edit()->tempoSequence.toTime (te::BeatPosition::fromBeats (beat)).inSeconds();
           if (! trNear (trCursor(), want, 0.02)) trNotes.add ("its ruler put the cursor at " + trS (trCursor()) + ", not " + trS (want));
           if (e->keyPressed (juce::KeyPress (juce::KeyPress::spaceKey))) trNotes.add ("the editor keeps Space for itself");
       }, [this] { trStop(); return trNotes.joinIntoString ("; "); }, 200);
}
