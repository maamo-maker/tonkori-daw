// Included by Robot.inc: `--robot feel`. What the hand feels when it drags (editing feel, 3 to 5): on the grid everything
// lands on a line, with Free or Cmd held where it is let go; a clip on the move is shown whole; a line taken gives one tick;
// each step is drawn within a frame.

te::EditItemID feA, feB, feC;
std::vector<double> feFrames;                  // frames a second of each timed drag

/** Where a clip is pressed to be moved: its bar. */
juce::Point<float> feBar (te::Clip& c, double seconds) { return trOn (c, seconds, 0.8f); }
/** Drags from one place to another in small steps, as a hand does; `before` runs with the button still down. */
void feDrag (juce::Component& c, juce::Point<float> from, juce::Point<float> to, int mods = 0, std::function<void()> before = {}, int steps = 12)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    const auto t0 = juce::Time::getCurrentTime();
    auto event = [&] (juce::Point<float> p, int m, bool dragged)
    {
        return juce::MouseEvent (source, p, juce::ModifierKeys (m), juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), from, t0, 1, dragged);
    };
    const int left = juce::ModifierKeys::leftButtonModifier;
    c.mouseDown (event (from, left, false));                 // (the modifier is held once the drag is under way: pressed first, it picks)
    for (int i = 1; i <= steps; ++i) c.mouseDrag (event (from + (to - from) * ((float) i / (float) steps), left | mods, true));
    if (before) before();
    c.mouseUp (event (to, mods, true));
}
double feStart (te::EditItemID id) { auto* c = trClip (id); return c != nullptr ? c->getPosition().getStart().inSeconds() : -1.0; }
double feEnd (te::EditItemID id)   { auto* c = trClip (id); return c != nullptr ? c->getPosition().getEnd().inSeconds() : -1.0; }
void feUndo() { edit()->getUndoManager().undo(); toolsPump (30); }
void feFresh (tui::EditMode mode, double pps = 60.0)
{
    trFresh (4.0, 8.0, false);
    mc.view->mode = mode; mc.view->gridIndex = 4; mc.view->triplet = false; mc.view->pixelsPerSecond = pps; mc.view->viewStart = 0.0; mc.view->changed();
    toolsPump (40);
}

void buildFeelScript()
{
    using juce::String;
    constexpr int cmd = juce::ModifierKeys::commandModifier, shift = juce::ModifierKeys::shiftModifier;

    S ("New Session", [this] { answer (sessions().getChildFile ("Feel Robot")); invoke (Cmd::newSet); },
       [this] { return current().getFileName().startsWith ("Feel Robot") ? String() : String ("no session"); }, 1500);

    S ("Clips with attacks in them: 2 to 5 s and 8 to 10 s on track 1, 3 to 6 s on track 2", [this]
       {
           auto f = fixtures.getChildFile ("feel.wav");
           f.deleteFile();
           juce::WavAudioFormat wav;
           std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
           if (std::unique_ptr<juce::AudioFormatWriter> w { os != nullptr ? wav.createWriterFor (os.get(), 48000.0, 2, 24, {}, 0) : nullptr })
           {
               os.release();
               juce::AudioBuffer<float> b (2, 48000 * 12);
               juce::Random r (4);
               for (int i = 0; i < b.getNumSamples(); ++i)
                   for (int c = 0; c < 2; ++c) b.setSample (c, i, (r.nextFloat() - 0.5f) * 1.6f * std::exp (-(float) (i % (24000 + (i / 48000) * 1500)) / 4000.0f));
               w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
           }
           edit()->ensureNumberOfAudioTracks (3);
           auto put = [&] (int t, double a, double b) { auto c = tracks()[t]->insertWaveClip ("Hits", f, { { trSecs (a), trSecs (b) }, te::TimeDuration::fromSeconds (1.0) }, false); return c != nullptr ? c->itemID : te::EditItemID(); };
           feA = put (0, 2.0, 5.0); feB = put (0, 8.0, 10.0); feC = put (1, 3.0, 6.0);
           trClipA = feA;
           edit()->getUndoManager().clearUndoHistory();
           feFresh (tui::EditMode::grid);
       },
       [this] { return trClip (feA) != nullptr && trClip (feC) != nullptr ? String() : String ("no clips"); }, 1500);

    S ("Grid: a clip moved lands on the line nearest to it, to the sample, at every value of the grid", [this]
       {
           trNotes.clear();
           for (int k = 0; k < (int) tui::gridDivisions().size(); ++k)
               for (bool triplet : { false, true })
               {
                   feFresh (tui::EditMode::grid);
                   mc.view->gridIndex = k; mc.view->triplet = triplet;
                   const double step = edit()->tempoSequence.toTime (te::BeatPosition::fromBeats (mc.view->gridBeats (trSecs (0.0)).inBeats())).inSeconds();
                   auto* c = trClip (feA);
                   const double raw = 2.0 + 1.30;                       // where the hand lets go
                   feDrag (*autoCanvas(), feBar (*c, 3.0), feBar (*c, 3.0 + 1.30));
                   const double want = std::round (raw / step) * step;
                   // (let go within three pixels of the middle, it stays on the line it was on, the one that is lit)
                   const double toMiddle = (0.5 - std::abs (raw / step - std::round (raw / step))) * step * mc.view->pixelsPerSecond;
                   const double other = want + (raw > want ? step : -step);
                   if (! trNear (feStart (feA), want, 1.0e-5) && ! (toMiddle < 3.2 && trNear (feStart (feA), other, 1.0e-5))) trNotes.add (String (tui::gridDivisions()[(size_t) k].name) + (triplet ? " T" : "") + ": at " + String (feStart (feA), 5) + ", not " + String (want, 5));
                   feUndo();
               }
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Free, chosen in the grid menu, and Cmd held in Grid: a clip lands where it is let go; Cmd held in Free, on the grid; Shift and Cmd put it on a take lane, on the line", [this, cmd, shift]
       {
           trNotes.clear();
           auto boxes = allById ("toolbar.grid");
           auto* box = boxes.isEmpty() ? nullptr : dynamic_cast<juce::ComboBox*> (boxes.getFirst());
           if (box == nullptr) { trNotes.add ("no grid menu"); return; }
           feFresh (tui::EditMode::grid);
           box->setSelectedItemIndex (box->getNumItems() - 1, juce::sendNotificationSync); toolsPump (30);
           if (mc.view->isSnapping() || box->getText() != "Free") trNotes.add ("Free did not turn snap off: " + box->getText());
           feDrag (*autoCanvas(), feBar (*trClip (feA), 3.0), feBar (*trClip (feA), 3.0 + 1.30));
           if (! trNear (feStart (feA), 3.30, 0.02)) trNotes.add ("Free: at " + trS (feStart (feA)));
           feUndo();
           feDrag (*autoCanvas(), feBar (*trClip (feA), 3.0), feBar (*trClip (feA), 3.0 + 1.30), cmd);        // Cmd the other way round
           if (const double steps = feStart (feA) / 0.125; std::abs (steps - std::round (steps)) > 1.0e-4 || steps < 25.0) trNotes.add ("Free, with Cmd: not on the grid, at " + trS (feStart (feA)));
           feUndo();
           box->setSelectedId (3, juce::sendNotificationSync); toolsPump (30);               // 1/4
           if (! mc.view->isSnapping() || mc.view->gridIndex != 2) trNotes.add ("a value did not turn snap on");
           feDrag (*autoCanvas(), feBar (*trClip (feA), 3.0), feBar (*trClip (feA), 3.0 + 1.30), cmd);
           if (! trNear (feStart (feA), 3.30, 0.02)) trNotes.add ("Cmd held: at " + trS (feStart (feA)));
           if (mc.view->freeHeld || ! mc.view->isSnapping()) trNotes.add ("still free after the drag");
           if (tonkori::takes::laneOf (*trClip (feA)) != 0) trNotes.add ("Cmd put it on a take lane");
           feUndo();
           feDrag (*autoCanvas(), feBar (*trClip (feA), 3.0), feBar (*trClip (feA), 3.0 + 6.1), cmd | shift);
           if (! trNear (feStart (feA), 8.0, 1.0e-5) || tonkori::takes::laneOf (*trClip (feA)) == 0) trNotes.add ("Shift and Cmd: at " + trS (feStart (feA)) + ", lane " + String (tonkori::takes::laneOf (*trClip (feA))));
           feUndo();
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("A trim and a fade: on the line in Grid, where they are let go with Cmd", [this, cmd]
       {
           trNotes.clear();
           auto& canvas = *autoCanvas();
           for (int mods : { 0, cmd })
           {
               auto want = [&] (const char* what, double is, double line, double free) { if (! trNear (is, mods == 0 ? line : free, mods == 0 ? 1.0e-5 : 0.02)) trNotes.add (String (what) + (mods == 0 ? " on the grid: " : " with Cmd: ") + trS (is)); };
               feFresh (tui::EditMode::grid);
               mc.view->tool = tui::Tool::trim; mc.view->changed();
               feDrag (canvas, trOn (*trClip (feA), 5.0 - 0.02, 0.5f), trOn (*trClip (feA), 5.0 - 0.02 - 0.71, 0.5f), mods);
               want ("the end trimmed", feEnd (feA), 4.25, 4.29); feUndo();
               feDrag (canvas, trOn (*trClip (feA), 2.0 + 0.02, 0.5f), trOn (*trClip (feA), 2.0 + 0.02 + 0.71, 0.5f), mods);
               want ("the start trimmed", feStart (feA), 2.75, 2.71); feUndo();
               mc.view->tool = tui::Tool::fade; mc.view->changed();
               auto* a = dynamic_cast<te::AudioClipBase*> (trClip (feA));
               const double was = a->getFadeIn().inSeconds();
               const auto from = trOn (*a, 2.0 + was + 0.02, 0.3f);
               feDrag (canvas, from, from.translated (trX (2.0 + 0.71) - trX (2.0 + was), 0.0f), mods);
               want ("a fade in", 2.0 + a->getFadeIn().inSeconds(), 2.75, 2.71); feUndo();
           }
           mc.view->tool = tui::Tool::smart; mc.view->changed();
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Two clips selected, dragged by the second: both go, by the same amount", [this]
       {
           trNotes.clear();
           feFresh (tui::EditMode::grid);
           mc.selectionManager.selectOnly (trClip (feA)); mc.selectionManager.addToSelection (trClip (feC)); toolsPump (30);
           feDrag (*autoCanvas(), feBar (*trClip (feC), 4.0), feBar (*trClip (feC), 5.0));
           if (! trNear (feStart (feC), 4.0, 1.0e-5) || ! trNear (feStart (feA), 3.0, 1.0e-5)) trNotes.add ("at " + trS (feStart (feA)) + " and " + trS (feStart (feC)) + ", not 3 and 4 s");
           feUndo();
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("A clip on the move is shown whole where it would land: its waveform, over the grid of the lane under it", [this]
       {
           trNotes.clear();
           feFresh (tui::EditMode::grid);
           auto* canvas = autoCanvas();
           mc.selectionManager.selectOnly (trClip (feA)); toolsPump (400);            // (its waveform read)
           juce::Rectangle<int> there;
           juce::Image going;
           for (int lane = 0; lane < 2; ++lane)                                     // along its own track, and to the third
           {
               const auto from = feBar (*trClip (feA), 3.0);
               auto to = from.translated (trX (3.5) - trX (0.0), 0.0f);
               if (lane == 1) to.y += 2.0f * (toolsRect (*trClip (feC)).getY() - toolsRect (*trClip (feA)).getY());
               feDrag (*canvas, from, to, 0, [&]
               {
                   const auto r = toolsRect (*trClip (feA));
                   there = r.translated (trX (3.5) - trX (0.0), lane == 1 ? 2.0f * (toolsRect (*trClip (feC)).getY() - r.getY()) : 0.0f).toNearestInt();
                   going = canvas->createComponentSnapshot (there, true, 2.0f);
                   screenshot (lane == 0 ? "feel-move" : "feel-move-track");
               });
               toolsPump (500);
               const auto landed = canvas->createComponentSnapshot (there, true, 2.0f);
               // the picture while it was on the way is the picture once it is there, but for the label and the lit line
               int same = 0, n = 0;
               for (int y = 40; y < landed.getHeight() - 6; y += 2)
                   for (int x = 12; x < landed.getWidth() - 6; x += 2)
                   {
                       const auto p = going.getPixelAt (x, y), q = landed.getPixelAt (x, y);
                       ++n;
                       if (std::abs (p.getRed() - q.getRed()) < 40 && std::abs (p.getGreen() - q.getGreen()) < 40 && std::abs (p.getBlue() - q.getBlue()) < 40) ++same;
                   }
               log ("  " + String (100.0 * same / juce::jmax (1, n), 1) + " % of its pixels are those of the clip once it has landed");
               if (n < 1000 || same < n * 93 / 100) trNotes.add (String (lane == 0 ? "along its track" : "to another track") + ": only " + String (100.0 * same / juce::jmax (1, n), 1) + " % of it");
               feUndo();
           }
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Each line taken gives one tick, a hand that trembles between two gives no second; the line is lit and the grid's value shows by the pointer", [this, cmd]
       {
           trNotes.clear();
           feFresh (tui::EditMode::grid, 160.0);                                     // 1/16: 20 pixels
           auto* canvas = autoCanvas();
           auto* c = trClip (feA);
           const auto from = feBar (*c, 2.5);
           const int before = tonkori::haptics::asked().load();
           int along = 0, tremble = 0;
           String label; std::optional<te::TimePosition> line;
           feDrag (*canvas, from, from.translated (190.0f, 0.0f), 0, [&]                // to the middle between the 9th line and the 10th
           {
               along = tonkori::haptics::asked().load() - before;
               for (int i = 0; i < 20; ++i) feMoveOn (*canvas, from, from.translated (190.0f + (i % 2 == 0 ? 1.5f : -1.5f), 0.0f));
               tremble = tonkori::haptics::asked().load() - before - along;
               label = mc.arrange->dragLabel(); line = mc.arrange->dragLine();
           }, 190);
           if (along != 9 && along != 10) trNotes.add (String (along) + " ticks for nine or ten lines");
           if (tremble > 1) trNotes.add (String (tremble) + " ticks from trembling");
           if (! label.endsWith ("1/16")) trNotes.add ("by the pointer: \"" + label + "\"");
           if (! line || std::abs (std::remainder (line->inSeconds(), 0.125)) > 0.01) trNotes.add ("no line lit");
           if (mc.arrange->dragLabel().isNotEmpty()) trNotes.add ("the label stayed after the drag");
           feUndo();
           feDrag (*canvas, from, from.translated (70.0f, 0.0f), cmd, [&] { label = mc.arrange->dragLabel(); line = mc.arrange->dragLine(); });
           if (! label.endsWith ("Free") || line) trNotes.add ("with Cmd: \"" + label + "\"" + (line ? ", a line lit" : ""));
           feUndo();
       }, [this] { return trNotes.joinIntoString ("; "); }, 100);

    S ("Forty tracks of clips: a move, a trim and a fade are drawn at the screen's pace, stopped and playing", [this]
       {
           trNotes.clear();
           edit()->ensureNumberOfAudioTracks (40);
           auto f = fixtures.getChildFile ("feel.wav");
           for (int t = 3; t < 40; ++t)
               for (int k = 0; k < 6; ++k)
                   tracks()[t]->insertWaveClip ("Hits", f, { { trSecs (k * 3.0 + 0.1 * t), trSecs (k * 3.0 + 0.1 * t + 2.8) }, {} }, false);
           feFresh (tui::EditMode::grid);
           toolsPump (2500);
           auto* canvas = autoCanvas();
           feFrames.clear();
           std::function<void (const char*, tui::Tool, juce::Point<float>, bool)> time = [&] (const char* what, tui::Tool tool, juce::Point<float> from, bool again)
           {
               mc.view->tool = tool; mc.view->changed(); toolsPump (200);
               // a second and a half of dragging as a hand does it, at 120 events a second; what counts is what reaches the
               // screen: how many frames, and how long the longest waits between them are
               feMoveOn (*canvas, from, from, 1);
               const double t0 = juce::Time::getMillisecondCounterHiRes();
               double lastAt = t0, handler = 0.0;
               int drawn = mc.arrange->timesDrawn(), events = 0;
               const int drawnBefore = drawn;
               std::vector<double> gaps;
               for (double now = t0; now - t0 < 1500.0; now = juce::Time::getMillisecondCounterHiRes())
               {
                   if (now - t0 >= events * 8.33)
                   {
                       feMoveOn (*canvas, from, from.translated ((float) ((now - t0) * 0.12), 0.0f));
                       handler += juce::Time::getMillisecondCounterHiRes() - now;
                       ++events;
                   }
                   juce::MessageManager::getInstance()->runDispatchLoopUntil (1);
                   if (const int d = mc.arrange->timesDrawn(); d != drawn) { drawn = d; const double at = juce::Time::getMillisecondCounterHiRes(); gaps.push_back (at - lastAt); lastAt = at; }
               }
               feMoveOn (*canvas, from, from.translated (180.0f, 0.0f), 2);
               std::sort (gaps.begin(), gaps.end());
               const double fps = (drawn - drawnBefore) / 1.5, longest = gaps.empty() ? 1500.0 : gaps[gaps.size() * 95 / 100];
               log ("  " + String (what) + (edit()->getTransport().isPlaying() ? ", playing" : "") + ": " + String (fps, 0) + " frames a second, 95 in 100 within " + String (longest, 1) + " ms; the hand's events "
                    + String (events / 1.5, 0) + " a second, " + String (handler / juce::jmax (1, events), 2) + " ms each");
              #if JUCE_MAC
               const double least = 35.0;             // (the build Mac is shared: one of the six can be slow; the middle one may not be)
              #else
               const double least = 20.0;             // (drawn in software here)
              #endif
               // (the machine itself can stand still for half a second: a slow one is timed once more, and that one counts)
               if (fps < least && ! again) { log ("  once more: " + String (what)); feUndo(); time (what, tool, from, true); return; }
               feFrames.push_back (fps);
               if (fps < least) trNotes.add (String (what) + ": " + String (fps, 0) + " frames a second");
               feUndo();
           };
           // playing, too: what is heard goes on while the hand works
           for (bool playing : { false, true })
           {
           if (playing) { mc.setInsertMarker (trSecs (0.0)); invoke (Cmd::playStop); toolsPump (300); }
           time ("a move", tui::Tool::smart, feBar (*trClip (feA), 3.0), false);
           time ("a trim", tui::Tool::trim, trOn (*trClip (feA), 2.02, 0.5f), false);
           time ("a fade", tui::Tool::fade, trOn (*trClip (feA), 2.02, 0.3f), false);
           if (playing) trStop();
           }
           mc.view->tool = tui::Tool::smart; mc.view->changed();
           std::sort (feFrames.begin(), feFrames.end());
          #if JUCE_MAC
           if (const double middle = (feFrames[2] + feFrames[3]) * 0.5; middle < 50.0) trNotes.add ("the middle of the six: " + String (middle, 0) + " frames a second");
          #endif
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("Over every part of the track headers, the wheel and a slow trackpad scroll the tracks as they do over the lanes, pixel for pixel; nothing there takes it", [this]
       {
           trNotes.clear();
           feFresh (tui::EditMode::grid);
           tonkori::automation::show (*tracks()[0], *tracks()[0]->getVolumePlugin()->volParam, true);
           mc.view->changed(); toolsPump (300);
           auto* canvas = autoCanvas();
           auto* list = allById ("arrange.header").isEmpty() ? nullptr : allById ("arrange.header").getFirst()->getParentComponent();
           if (list == nullptr) { trNotes.add ("no headers"); return; }
           auto source = juce::Desktop::getInstance().getMainMouseSource();
           auto wheel = [&] (juce::Component& c, juce::Point<int> at, float dx, float dy, bool smooth)
           {
               const juce::MouseEvent e (source, at.toFloat(), {}, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), at.toFloat(), juce::Time::getCurrentTime(), 0, false);
               c.mouseWheelMove (e, { dx, dy, false, smooth, false });
           };
           // what a trackpad gives for one pixel is a 512th: a hundred of them, slowly
           auto moved = [&] (juce::Component& c, juce::Point<int> at, bool smooth)
           {
               mc.view->scrollY = 200; mc.view->viewStart = 10.0; mc.view->changed();
               for (int i = 0; i < (smooth ? 100 : 1); ++i) wheel (c, at, 0.0f, smooth ? -1.0f / 512.0f : -0.25f, smooth);
               const int down = mc.view->scrollY - 200;
               for (int i = 0; i < (smooth ? 100 : 1); ++i) wheel (c, at, smooth ? -1.0f / 512.0f : -0.25f, 0.0f, smooth);
               return std::pair (down, juce::roundToInt ((mc.view->viewStart - 10.0) * mc.view->pixelsPerSecond));
           };
           const auto lanes = moved (*canvas, { 200, 300 }, true), lanesNotch = moved (*canvas, { 200, 300 }, false);
           if (lanes != std::pair (100, 100)) trNotes.add ("over the lanes a hundred pixels of the hand move " + String (lanes.first) + " down and " + String (lanes.second) + " across");
           int places = 0;
           std::set<String> bad;
           for (int y = 2; y < juce::jmin (list->getHeight(), 420); y += 9)
               for (int x = 3; x < list->getWidth(); x += 14)
               {
                   mc.view->scrollY = 200; mc.view->changed(); toolsPump (0);
                   auto* c = list->getComponentAt (juce::Point<int> (x, y));
                   if (c == nullptr) continue;
                   ++places;
                   const auto at = c->getLocalPoint (list, juce::Point<int> (x, y));
                   if (moved (*c, at, true) != lanes || moved (*c, at, false) != lanesNotch) bad.insert (juce::String (typeid (*c).name()) + " " + c->getComponentID() + c->getName());
               }
           log ("  " + String (places) + " places tried");
           for (auto& b : bad) trNotes.add ("it is taken by " + b);
           if (places < 200) trNotes.add ("only " + String (places) + " places");
           mc.view->scrollY = 0; mc.view->viewStart = 0.0;
           tonkori::automation::show (*tracks()[0], *tracks()[0]->getVolumePlugin()->volParam, false);
           mc.view->changed();
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("The MIDI editor: a note moved lands on the line; with Cmd, or Free in its grid menu, where it is let go", [this, cmd]
       {
           trNotes.clear();
           feFresh (tui::EditMode::grid);
           auto clip = tracks()[2]->insertMIDIClip ({ trSecs (0.0), trSecs (8.0) }, nullptr);
           if (clip == nullptr) { trNotes.add ("no clip"); return; }
           auto* n = clip->getSequence().addNote (60, te::BeatPosition::fromBeats (2.0), te::BeatDuration::fromBeats (1.0), 100, 0, nullptr);
           mc.openMidiEditor (*clip, 0); toolsPump (500);
           auto* e = mc.currentMidiEditor();
           if (e == nullptr) { trNotes.add ("no editor"); return; }
           auto& s = e->getState();
           s.gridIndex = 2; s.snap = true; s.pxPerBeat = 80.0; s.viewStart = 0.0; s.changed(); toolsPump (60);
           auto& grid = e->getGrid();
           const double step = s.grid();
           auto by = [&] (int mods)
           {
               const auto at = grid.noteRect (n).getCentre();
               feDrag (grid, at, at.translated ((float) (80.0 * step * 1.3), 0.0f), mods);
               const double is = n->getStartBeat().inBeats();
               feUndo();
               return is;
           };
           if (const double b = by (0); ! trNear (b, 2.0 + step, 1.0e-5)) trNotes.add ("on the grid: beat " + String (b, 4));
           if (const double b = by (cmd); ! trNear (b, 2.0 + step * 1.3, 0.02)) trNotes.add ("with Cmd: beat " + String (b, 4));
           auto boxes = allById ("midi.grid");
           if (auto* box = boxes.isEmpty() ? nullptr : dynamic_cast<juce::ComboBox*> (boxes.getFirst()))
           {
               box->setSelectedItemIndex (box->getNumItems() - 1, juce::sendNotificationSync);
               if (s.snap) trNotes.add ("Free left Snap on");
               if (const double b = by (0); ! trNear (b, 2.0 + step * 1.3, 0.02)) trNotes.add ("Free: beat " + String (b, 4));
               box->setSelectedItemIndex (2, juce::sendNotificationSync);
               if (! s.snap || s.gridIndex != 2) trNotes.add ("a value did not turn Snap on");
           }
           else trNotes.add ("no grid menu in the MIDI editor");
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("Session Notes: opened from the menu, over the arrangement; what is typed is a change of the session, and Save keeps it with the window's place", [this]
       {
           trNotes.clear();
           mc.saveCurrentEdit(); toolsPump (200);
           invoke (Cmd::sessionNotes); toolsPump (400);
           auto* page = fePage();
           if (page == nullptr) { trNotes.add ("no window"); return; }
           if (edit()->hasChangedSinceSaved()) trNotes.add ("opening it changed the session");
           auto* window = page->getTopLevelComponent();
           window->setBounds (333, 222, 444, 555); toolsPump (50);
           page->lines (tonkori::sessionnotes::Style::title);
           for (auto c : { 'L', 'a', 'k', 'e' }) page->keyPressed (juce::KeyPress (c, 0, (juce::juce_wchar) c));
           page->keyPressed (juce::KeyPress (juce::KeyPress::returnKey, 0, '\r'));
           page->insertTextAtCaret ("the engine cold");
           toolsPump (700);
           if (! edit()->hasChangedSinceSaved()) trNotes.add ("the words did not mark the session as changed");
           if (edit()->getUndoManager().canUndo() && edit()->getUndoManager().getUndoDescription().containsIgnoreCase ("note")) trNotes.add ("the words are in the session's Undo");
           mc.saveCurrentEdit(); toolsPump (200);
           const auto saved = tonkori::session::editFile (*edit()).loadFileAsString();
           if (! saved.contains ("TKNOTES") || ! saved.contains ("the engine cold")) trNotes.add ("not in the file");
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);

    S ("The session opened again: its notes are open where they were, with their words; closed, they stay closed", [this]
       {
           trNotes.clear();
           const auto f = tonkori::session::editFile (*edit());
           mc.loadEdit (f); toolsPump (1200);
           auto* page = fePage();
           if (page == nullptr) { trNotes.add ("the window did not come back"); return; }
           if (page->get().toMarks() != "# Lake\nthe engine cold") trNotes.add ("the words: " + page->get().toMarks());
           const auto b = page->getTopLevelComponent()->getBounds();
           if (std::abs (b.getX() - 333) > 40 || std::abs (b.getWidth() - 444) > 4 || std::abs (b.getHeight() - 555) > 4) trNotes.add ("its place: " + b.toString());
           invoke (Cmd::sessionNotes); toolsPump (200);
           if (fePage() != nullptr) trNotes.add ("the command did not close it");
           mc.saveCurrentEdit(); mc.loadEdit (f); toolsPump (1200);
           if (fePage() != nullptr) trNotes.add ("closed, it came back open");
       }, [this] { return trNotes.joinIntoString ("; "); }, 200);
}

/** The page of the Session Notes window, while it is open. */
tui::NotesPage* fePage()
{
    for (int i = juce::TopLevelWindow::getNumTopLevelWindows(); --i >= 0;)
        if (auto* w = juce::TopLevelWindow::getTopLevelWindow (i); w->getName() == "Session Notes" && w->isVisible())
            if (auto* d = dynamic_cast<juce::DocumentWindow*> (w)) if (auto* p = dynamic_cast<tui::SessionNotesPad*> (d->getContentComponent())) return &p->getPage();
    return nullptr;
}

/** One more event of a drag that began at `from`: a move (0), its press (1) or its release (2). */
void feMoveOn (juce::Component& c, juce::Point<float> from, juce::Point<float> to, int which = 0)
{
    auto source = juce::Desktop::getInstance().getMainMouseSource();
    const int left = juce::ModifierKeys::leftButtonModifier;
    const juce::MouseEvent e (source, to, juce::ModifierKeys (which == 2 ? 0 : left), juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                              juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, which != 1);
    if (which == 1) c.mouseDown (e); else if (which == 2) c.mouseUp (e); else c.mouseDrag (e);
}
