// Included by Robot.inc in the menus robot's script. Build 67, branch 2: the desk, in the app. The mixer floats; three
// bands (tracks on top, buses in the middle, the main output at the bottom); every strip's parts at their sizes; the
// displays where they may be; a playing track's meter before its fader and the main output's after it; a strip and a
// band folded and opened; Wide, Fold inserts and Fold sends; Track > Pan Law and its undo; whole pixels at 150 percent;
// the desk in every colour scheme, a picture of each.
{
    namespace dk = tonkori::ui::desk;
    auto deskOf = [this]() -> juce::Component* { return mc.mixer != nullptr ? mc.mixer->deskComponent() : nullptr; };
    auto bandOf = [] (juce::Component* c) -> juce::String
    {
        for (auto* p = c != nullptr ? c->getParentComponent() : nullptr; p != nullptr; p = p->getParentComponent())
            for (auto* k : p->getChildren())
                if (k->getComponentID().startsWith ("mixer.band.")) return k->getComponentID().fromFirstOccurrenceOf ("mixer.band.", false, false);
        return {};
    };
    auto stripFor = [this] (te::Track* t) -> juce::Component*
    {
        if (t == nullptr) return nullptr;
        for (auto* s : allById ("mixer.strip")) if (s->getProperties()["track"].toString() == t->itemID.toString()) return s;
        return nullptr;
    };
    auto mainStrip = [deskOf]() -> juce::Component*
    {
        std::function<juce::Component* (juce::Component*)> find = [&] (juce::Component* c) -> juce::Component*
        {
            if (c == nullptr) return nullptr;
            if (c->getProperties()["mainOutput"]) return c;
            for (auto* k : c->getChildren()) if (auto* f = find (k)) return f;
            return nullptr;
        };
        return find (deskOf());
    };
    auto childOf = [] (juce::Component* strip, std::function<bool (juce::Component&)> test) -> juce::Component*
    {
        if (strip != nullptr) for (auto* k : strip->getChildren()) if (test (*k)) return k;
        return nullptr;
    };
    auto meterOf = [childOf] (juce::Component* strip) { return dynamic_cast<dk::MeterView*> (childOf (strip, [] (juce::Component& k) { return dynamic_cast<dk::MeterView*> (&k) != nullptr; })); };
    auto faderOf = [childOf] (juce::Component* strip) { return dynamic_cast<juce::Slider*> (childOf (strip, [] (juce::Component& k) { return k.getProperties().contains ("tkFader"); })); };
    auto buttonIn = [] (juce::Component* root, const juce::String& id) { return findButtonIn (root, id); };
    struct DeskState { float meterBefore = -120.0f; juce::Array<float> faders; juce::Array<int> points; bool wasWriting = false; int width = 0, height = 0; };
    auto st = std::make_shared<DeskState>();

    S ("Mixer desk: a bus added; the mixer floating, the Classic Console off, the layout as it comes", [this]
       {
           if (mc.view && mc.view->consoleView) invoke (Cmd::classicConsole);
           // whatever an earlier run left in the settings: nothing folded, normal width, plain RMS, overs of 3
           for (auto* key : { "tkDeskFoldTracks", "tkDeskFoldBuses", "tkDeskFoldOutputs", "tkDeskWide", "tkDeskFoldInserts", "tkDeskFoldSends", "tkDeskRmsPlus3" })
               mc.props().setValue (key, false);
           mc.props().setValue ("tkDeskOverSamples", 3);
           if (mc.mixer != nullptr)
           {
               for (int o = 0; o <= 6; ++o) mc.mixer->setDeskOption (o, false);
               mc.mixer->setDeskOverSamples (3);
           }
           for (auto* t : tracks()) t->state.removeProperty ("tkDeskFolded", nullptr);
           invoke (Cmd::insertBus);
           mc.props().setValue ("tkMixerDocked", false);
           if (mc.view && ! mc.view->showMixer) invoke (Cmd::toggleMixer); else mc.placeMixer();
           if (mc.mixerWindow != nullptr) mc.mixerWindow->setSize (1400, 1040);
           // the steps below were written for that window; on a shorter screen (the build Mac's) the window stops at the
           // screen, and the desk would fold its buses and outputs for room: the robot gives the desk the room instead,
           // and a band the master strip's steps opened by hand is let go (Build 70)
           if (mc.mixer != nullptr) { mc.mixer->deskBandsAsTheyCome(); mc.mixer->setDeskRoomForRobot (1040); }
       },
       [this, deskOf]
       {
           report.add ("NOTE  Mixer desk: " + mixerWhere());
           return deskOf() != nullptr && deskOf()->isShowing() ? juce::String() : juce::String ("no desk showing");
       }, 1200);

    S ("Mixer desk: tracks on top, the bus in the middle, the main output at the bottom", [] {},
       [this, st, bandOf, stripFor, mainStrip]
       {
           juce::String why;
           int y[3] { -1, -1, -1 };
           for (auto* t : tracks())
           {
               auto* s = stripFor (t);
               if (s == nullptr) { if (! tonkori::groups::mixerTracks (*edit()).contains (t)) continue; why << t->getName() << " has no strip; "; continue; }
               const auto want = tonkori::routing::isBus (*t) ? "buses" : "tracks";
               if (bandOf (s) != want) why << t->getName() << " is in the " << bandOf (s) << " band; ";
               y[tonkori::routing::isBus (*t) ? 1 : 0] = s->getScreenY();
           }
           auto* m = mainStrip();
           if (m == nullptr || bandOf (m) != "outputs") why << "the main output is not in the outputs band; ";
           else y[2] = m->getScreenY();
           if (! (y[0] < y[1] && y[1] < y[2])) why << "the bands are not tracks, buses, outputs from the top (" << y[0] << ", " << y[1] << ", " << y[2] << "); ";
           return why;
       }, 300);

    S ("Mixer desk: every strip's parts at their sizes (64 wide; fader cap overhang 12; pan 28; pills 56 x 18; meter two 4-point bars)", [] {},
       [this, st, stripFor, faderOf, meterOf, childOf]
       {
           juce::String why;
           for (auto* t : tracks())
           {
               auto* s = stripFor (t);
               if (s == nullptr) continue;
               if (s->getWidth() != 64) { why << t->getName() << " is " << s->getWidth() << " wide; "; continue; }
               auto* f = faderOf (s);
               auto* m = meterOf (s);
               auto* pan = dynamic_cast<juce::Slider*> (childOf (s, [] (juce::Component& k) { auto* sl = dynamic_cast<juce::Slider*> (&k); return sl != nullptr && sl->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag; }));
               if (f == nullptr || m == nullptr || pan == nullptr) { why << t->getName() << " lacks a part; "; continue; }
               if (f->getHeight() - 12 < 64 || f->getWidth() != 20) why << t->getName() << "'s fader is " << f->getWidth() << " x " << f->getHeight() << "; ";
               if (pan->getWidth() != 28 || pan->getHeight() != 28) why << t->getName() << "'s pan is " << pan->getWidth() << "; ";
               if (m->getWidth() != 2 * 4 + 1 + 2) why << t->getName() << "'s meter is " << m->getWidth() << " wide; ";
               int halves = 0;
               for (auto* k : s->getChildren())
                   if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->isVisible() && b->getWidth() == 28 && b->getHeight() == 18) ++halves;
               if (halves < (tonkori::routing::isBus (*t) ? 2 : 4)) why << t->getName() << " has " << halves << " pill halves; ";
           }
           return why;
       }, 300);

    S ("Mixer desk: one display in the top bar, the sidebar and the Control Room; none on a strip, none takes a click", [] {},
       [deskOf]
       {
           auto* d = deskOf();
           if (d == nullptr) return juce::String ("no desk");
           int displays = 0;
           std::function<void (juce::Component&)> count = [&] (juce::Component& c) { if (dk::isDisplay (c)) ++displays; for (auto* k : c.getChildren()) count (*k); };
           count (*d);
           const auto problems = dk::displayRuleProblems (*d);
           return problems.isEmpty() && displays == 3 ? juce::String() : juce::String (displays) + " displays; " + problems.joinIntoString ("; ");
       }, 300);

    S ("Mixer desk: playing, track 1's meter listens before its fader (its fader down to -inf, the meter holds)", [this, st, stripFor, meterOf]
       {
           playLooping();
           // the faders move while the session plays: with Automation Write on (an earlier run may leave it so)
           // that would be recorded, and the session's mix changed for every step after these
           auto& arm = edit()->getAutomationRecordManager();
           st->wasWriting = arm.isWritingAutomation();
           arm.setWritingAutomation (false);
           if (auto* m = meterOf (stripFor (tracks().isEmpty() ? nullptr : tracks().getFirst()))) st->meterBefore = m->display.barDb[0];
           st->faders.clear();
           st->points.clear();
           for (auto* t : tracks()) if (auto* vp = t->getVolumePlugin()) { st->faders.add (vp->getVolumeDb()); st->points.add (vp->volParam->getCurve().getNumPoints()); }
           if (auto* vp = tracks().getFirst()->getVolumePlugin()) vp->setVolumeDb (-100.0f);
       },
       [this, st, stripFor, meterOf]
       {
           auto* m = meterOf (stripFor (tracks().getFirst()));
           if (m == nullptr) return juce::String ("no meter on track 1");
           const float now = m->display.barDb[0];
           return now > -60.0f && std::abs (now - st->meterBefore) < 3.0f ? juce::String()
                : "track 1's meter read " + juce::String (st->meterBefore, 1) + " dB, then " + juce::String (now, 1) + " dB with its fader at -inf";
       }, 900);

    S ("Mixer desk: the main output's meter listens after the faders (every track down, the output falls silent); the faders back, nothing recorded", [this]
       {
           for (auto* t : tracks()) if (auto* vp = t->getVolumePlugin()) vp->setVolumeDb (-100.0f);
       },
       [this, st, mainStrip, meterOf]
       {
           auto* m = meterOf (mainStrip());
           const float now = m != nullptr ? m->display.barDb[0] : 0.0f;
           int i = 0;
           juce::String left;
           for (auto* t : tracks()) if (auto* vp = t->getVolumePlugin())
           {
               if (i < st->faders.size()) vp->setVolumeDb (st->faders[i]);
               if (i < st->points.size() && vp->volParam->getCurve().getNumPoints() != st->points[i]) left << t->getName() << " has new automation; ";
               ++i;
           }
           edit()->getAutomationRecordManager().setWritingAutomation (st->wasWriting);
           if (left.isNotEmpty()) return left;
           return m != nullptr && now < -60.0f ? juce::String() : "the main output still reads " + juce::String (now, 1) + " dB";
       }, 1100);

    S ("Mixer desk: track 1's strip folds to its meter (20 wide) and opens again", [this, st, stripFor, buttonIn]
       {
           if (auto* b = buttonIn (stripFor (tracks().getFirst()), "mixer.fold")) b->triggerClick();
       },
       [this, st, stripFor, buttonIn]
       {
           auto* s = stripFor (tracks().getFirst());
           const int folded = s != nullptr ? s->getWidth() : -1;
           if (auto* b = buttonIn (s, "mixer.fold")) b->triggerClick();
           return folded == 20 ? juce::String() : "folded, it is " + juce::String (folded) + " wide";
       }, 600);
    S ("Mixer desk: ... and is 64 wide again", [] {},
       [this, st, stripFor] { auto* s = stripFor (tracks().getFirst()); return s != nullptr && s->getWidth() == 64 ? juce::String() : juce::String ("not open again"); }, 600);

    S ("Mixer desk: the buses band folds to a row of meters and opens again", [deskOf, buttonIn, this, st, stripFor]
       {
           st->height = 0;
           for (auto* t : tracks()) if (tonkori::routing::isBus (*t)) if (auto* s = stripFor (t)) st->height = s->getHeight();
           if (auto* b = buttonIn (deskOf(), "mixer.band.buses")) b->triggerClick();
       },
       [this, st, deskOf, buttonIn, stripFor]
       {
           int h = -1;
           for (auto* t : tracks()) if (tonkori::routing::isBus (*t)) if (auto* s = stripFor (t)) h = s->getHeight();
           // (at once, not triggerClick(): that is a message for later, and the next step may begin before it: run 455 found the
           // band still folded by hand, and every click after it did the opposite of what was asked)
           if (auto* b = dynamic_cast<juce::Button*> (buttonIn (deskOf(), "mixer.band.buses")); b != nullptr && b->onClick) b->onClick();
           return h > 0 && h <= dk::sizes::foldedBandHeight && st->height > h ? juce::String() : "the bus strip was " + juce::String (st->height) + " high, folded " + juce::String (h);
       }, 700);

    // ---- in a short window: a band folded by hand opens with one click on its Fold, and the menu opens a band folded
    // for room (Build 70, the owner's yes of 16 Dec: before, the first click showed nothing and the menu could not open
    // it). The desk is planned shorter, so the bands fold for room on any screen
    auto busWidth = [this, stripFor]
    {
        for (auto* t : tracks()) if (tonkori::routing::isBus (*t)) if (auto* s = stripFor (t)) return s->getWidth();
        return -1;
    };
    auto shortRoom = std::make_shared<int> (0);
    auto tickedBefore = std::make_shared<bool> (false);
    S ("Mixer desk, planned shorter: the buses band folds for room; one click on its Fold opens it", [this, deskOf, buttonIn, busWidth, shortRoom]
       {
           *shortRoom = 0;
           if (mc.mixer == nullptr) return;
           mc.mixer->deskBandsAsTheyCome();
           for (int h = 1040; h >= 560; h -= 10)
           {
               mc.mixer->setDeskRoomForRobot (h);
               if (busWidth() == dk::sizes::stripFolded) { *shortRoom = h; break; }
           }
           if (*shortRoom > 0) if (auto* b = buttonIn (deskOf(), "mixer.band.buses")) b->triggerClick();
       },
       [busWidth, shortRoom]
       {
           if (*shortRoom == 0) return juce::String ("no desk from 1040 down to 560 points tall folds the buses band for room");
           return busWidth() == dk::sizes::stripNormal ? juce::String()
                : "planned " + juce::String (*shortRoom) + " tall, the bus strip is " + juce::String (busWidth()) + " wide after the click";
       }, 700);
    S ("Mixer desk, planned shorter: another click folds the buses band by hand", [deskOf, buttonIn] { if (auto* b = buttonIn (deskOf(), "mixer.band.buses")) b->triggerClick(); },
       [this, busWidth]
       {
           return busWidth() == dk::sizes::stripFolded && mc.props().getBoolValue ("tkDeskFoldBuses", false) ? juce::String()
                : "the bus strip is " + juce::String (busWidth()) + " wide, folded by hand " + (mc.props().getBoolValue ("tkDeskFoldBuses", false) ? "yes" : "no");
       }, 700);
    S ("Mixer desk, planned shorter: one more click opens it again (it took two before Build 70)", [deskOf, buttonIn] { if (auto* b = buttonIn (deskOf(), "mixer.band.buses")) b->triggerClick(); },
       [this, busWidth]
       {
           return busWidth() == dk::sizes::stripNormal && ! mc.props().getBoolValue ("tkDeskFoldBuses", false) ? juce::String()
                : "the bus strip is " + juce::String (busWidth()) + " wide, folded by hand " + (mc.props().getBoolValue ("tkDeskFoldBuses", false) ? "yes" : "no");
       }, 700);
    S ("Mixer desk, planned shorter: Window > Fold the Buses Band is ticked while the band is folded for room, and choosing it opens it", [this, busWidth, tickedBefore]
       {
           *tickedBefore = false;
           if (mc.mixer == nullptr) return;
           mc.mixer->deskBandsAsTheyCome();                          // let go: it folds for room again
           *tickedBefore = busWidth() == dk::sizes::stripFolded && mc.mixer->deskOption (1);
           invoke (Cmd::deskFoldBuses);
       },
       [this, busWidth, tickedBefore]
       {
           if (! *tickedBefore) return juce::String ("the menu did not show the band folded for room as folded");
           return busWidth() == dk::sizes::stripNormal && ! mc.props().getBoolValue ("tkDeskFoldBuses", false) ? juce::String()
                : "after the menu, the bus strip is " + juce::String (busWidth()) + " wide";
       }, 700);
    S ("Mixer desk: planned 1040 tall again, the bands as they come", [this]
       {
           if (mc.mixer != nullptr) { mc.mixer->deskBandsAsTheyCome(); mc.mixer->setDeskRoomForRobot (1040); }
       },
       [busWidth] { return busWidth() == dk::sizes::stripNormal ? juce::String() : "the bus strip is " + juce::String (busWidth()) + " wide"; }, 500);

    // the pan knob sits under the inserts: folded to one line, they take three rows (54 points) less
    auto panOf = [childOf] (juce::Component* strip)
    {
        return childOf (strip, [] (juce::Component& k) { auto* sl = dynamic_cast<juce::Slider*> (&k); return sl != nullptr && sl->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag; });
    };
    S ("Mixer desk: Wide makes the strips 88 wide; Fold inserts folds them to one line; both back", [deskOf, buttonIn, this, st, stripFor, panOf]
       {
           if (auto* k = panOf (stripFor (tracks().getFirst()))) st->height = k->getY();
           if (auto* b = buttonIn (deskOf(), "mixer.wide")) b->triggerClick();
           if (auto* b = buttonIn (deskOf(), "mixer.foldInserts")) b->triggerClick();
       },
       [this, st, deskOf, buttonIn, stripFor, panOf]
       {
           auto* s = stripFor (tracks().getFirst());
           auto* k = panOf (s);
           const int w = s != nullptr ? s->getWidth() : -1, y = k != nullptr ? k->getY() : -1;
           if (auto* b = buttonIn (deskOf(), "mixer.wide")) b->triggerClick();
           if (auto* b = buttonIn (deskOf(), "mixer.foldInserts")) b->triggerClick();
           return w == 88 && y == st->height - 3 * 18 ? juce::String() : "wide " + juce::String (w) + ", the pan knob from " + juce::String (st->height) + " to " + juce::String (y);
       }, 700);

    S ("Track > Pan Law > -3 dB centre sets every track; Edit > Undo puts linear back", [this] { invoke (Cmd::deskPanMinus3); },
       [this]
       {
           juce::String why;
           for (auto* t : tracks()) if (auto* vp = t->getVolumePlugin()) if (vp->getPanLaw() != te::PanLaw3dBCenter) why << t->getName() << " is not on -3 dB; ";
           invoke (Cmd::undo);
           for (auto* t : tracks()) if (auto* vp = t->getVolumePlugin()) if (vp->getPanLaw() != te::PanLawLinear) why << t->getName() << " did not go back to linear; ";
           return why;
       }, 500);

    S ("Mixer desk: drawn on whole pixels at 150 percent (track 1's fader slot, read back)", [] {},
       [this, st, stripFor, faderOf]
       {
           auto* s = stripFor (tracks().getFirst());
           auto* f = faderOf (s);
           if (s == nullptr || f == nullptr) return juce::String ("no strip");
           const auto img = s->createComponentSnapshot (s->getLocalBounds(), true, 1.5f);
           const auto& p = dk::current();
           const std::vector<juce::Colour> flat { dk::band (p), dk::stripGround (p, true), dk::well (p) };
           const int row = juce::roundToInt ((f->getBottom() - 6 - (f->getHeight() - 12) * 0.08f) * 1.5f);
           const int x0 = juce::roundToInt ((f->getX() + 10 - 2 - 3) * 1.5f), x1 = juce::roundToInt ((f->getX() + 10 + 2 + 3) * 1.5f);
           int blends = 0;
           for (int x = x0; x <= x1; ++x)
           {
               const auto c = img.getPixelAt (x, row);
               bool ok = c.getAlpha() == 0;                     // the band shows through where the strip draws nothing
               if (c.getAlpha() != 0 && c.getAlpha() != 255) { ++blends; continue; }
               for (auto& k : flat) ok = ok || (std::abs (c.getRed() - k.getRed()) <= 1 && std::abs (c.getGreen() - k.getGreen()) <= 1 && std::abs (c.getBlue() - k.getBlue()) <= 1);
               if (! ok) ++blends;
           }
           return blends == 0 ? juce::String() : juce::String (blends) + " pixels blended at the slot's edges";
       }, 300);

    // ---- the top bar holds the mixer's name and its display, nothing else (found by the owner: a "Full view" there
    // looked like a button and did nothing)
    S ("Mixer desk: the top bar shows the mixer's name and the display, and nothing that looks like a button and does nothing", [] {},
       [this, deskOf]
       {
           auto* d = deskOf();
           if (d == nullptr || ! d->isShowing()) return juce::String ("no mixer on screen");
           juce::Component* bar = nullptr;
           for (auto* c : d->getChildren()) if (c->getProperties()["deskRegion"].toString() == "top bar") bar = c;
           if (bar == nullptr) return juce::String ("no top bar");
           int displayLeft = bar->getWidth();
           for (auto* c : bar->getChildren()) if (tonkori::ui::desk::isDisplay (*c)) displayLeft = std::min (displayLeft, c->getX());
           const auto area = bar->getBounds().withTrimmedLeft (70).withWidth (std::max (0, displayLeft - 70 - 4)).withTrimmedBottom (2);
           if (area.getWidth() < 40) return "the top bar has no room between its name and the display (" + juce::String (area.getWidth()) + " points)";
           const auto img = d->createComponentSnapshot (area, true, 1.0f);
           const auto ground = dk::ground (dk::current());
           int marks = 0;
           for (int y = 0; y < img.getHeight(); ++y)
               for (int x = 0; x < img.getWidth(); ++x)
               {
                   const auto c = img.getPixelAt (x, y);
                   if (std::abs (c.getRed() - ground.getRed()) + std::abs (c.getGreen() - ground.getGreen()) + std::abs (c.getBlue() - ground.getBlue()) > 12) ++marks;
               }
           return marks == 0 ? juce::String() : juce::String (marks) + " pixels drawn between the name and the display";
       }, 300);

    // ---- Window > Text Size grows the whole desk (found by the owner: at Largest its text stayed small)
    auto textBefore = std::make_shared<int> (1);
    S ("Mixer desk: Window > Text Size > Largest grows the desk by half: a 64-point strip shows 96 points wide", [this, textBefore]
       {
           *textBefore = mc.getTextSizeStep();
           mc.setTextSizeStep (3);
       },
       [this, deskOf, stripFor]
       {
           auto* d = deskOf();
           if (d == nullptr || ! d->isShowing()) return juce::String ("no mixer on screen");
           auto* s = stripFor (tracks().isEmpty() ? nullptr : tracks().getFirst());
           if (s == nullptr) return juce::String ("no strip for the first track");
           const auto onScreen = s->getScreenBounds().getWidth();
           const auto design = s->getWidth();
           const float tx = d->getTransform().mat00;
           if (std::abs (tx - 1.5f) > 0.001f) return "the desk is drawn at " + juce::String (tx, 2) + " times";
           if (std::abs (onScreen - juce::roundToInt (design * 1.5f)) > 1) return "the strip is " + juce::String (design) + " points, " + juce::String (onScreen) + " on screen";
           // and it still fills the mixer: no gap at the right or the bottom
           auto* m = d->getParentComponent();
           const auto covered = d->getBoundsInParent();
           if (m != nullptr && (covered.getRight() < m->getWidth() - 1 || covered.getBottom() < m->getHeight() - 1))
               return "the desk covers " + covered.toString() + " of " + m->getLocalBounds().toString();
           return juce::String();
       }, 900);
    S ("Mixer desk: the text size back as it was; the desk drawn as designed again", [this, textBefore] { mc.setTextSizeStep (*textBefore); },
       [this, deskOf, textBefore]
       {
           auto* d = deskOf();
           if (d == nullptr) return juce::String ("no mixer");
           const float want = dk::growthFor (*textBefore);
           return std::abs (d->getTransform().mat00 - want) < 0.001f ? juce::String() : "the desk is drawn at " + juce::String (d->getTransform().mat00, 2) + " times";
       }, 900);

    // ---- every scheme: the desk takes each one's colours the moment it is chosen (Settings > Appearance), the
    // display keeps its azure (black on a lighter panel in Signal), nothing stays behind from the scheme before
    auto themeBefore = std::make_shared<juce::String>();
    S ("Mixer desk: the colour scheme as the owner had it, kept for the end", [this, themeBefore] { *themeBefore = mc.getTheme(); }, [] { return juce::String(); }, 100);
    juce::String previousName;
    for (auto& scheme : tonkori::ui::palettes())
    {
        const juce::String name (scheme.name), before (previousName);
        previousName = name;
        S ("Mixer desk in the " + name + " scheme: its band, its state colours, the azure display; a picture", [this, name] { mc.setTheme (name); },
           [this, deskOf, stripFor, name, before]
           {
               auto* d = deskOf();
               if (d == nullptr || ! d->isShowing()) return juce::String ("no mixer on screen");
               const auto& p = dk::current();
               if (juce::String (p.name) != name) return "the scheme is " + juce::String (p.name);
               const auto img = d->createComponentSnapshot (d->getLocalBounds(), true, 1.0f);
               {
                   juce::FileOutputStream o (opt.dir.getChildFile ("mixer-scheme-" + name.toLowerCase().replaceCharacter (' ', '-') + ".png"));
                   if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (img, o); }
               }
               const auto bandNow = dk::band (p);
               const auto* old = tonkori::ui::findPalette (before);
               const auto bandBefore = old != nullptr ? dk::band (*old) : bandNow;
               const bool signal = dk::isSignal (p);
               int bandPixels = 0, stalePixels = 0, azurePixels = 0, signalPixels = 0;
               for (int y = 0; y < img.getHeight(); y += 2)
                   for (int x = 0; x < img.getWidth(); x += 2)
                   {
                       const auto c = img.getPixelAt (x, y);
                       const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
                       if (c == bandNow.withAlpha (c.getAlpha()) && c.getAlpha() == 255) ++bandPixels;
                       else if (bandBefore != bandNow && c.getAlpha() == 255 && c == bandBefore) ++stalePixels;
                       if (r >= 0x37 && r <= 0x5a && g >= 0x84 && g <= 0xa2 && b >= 0xf0) ++azurePixels;     // the lit panel, top to bottom
                       if (c == tonkori::ui::desk::azure::signalPanel()) ++signalPixels;
                   }
               const int all = (img.getWidth() / 2) * (img.getHeight() / 2);
               juce::String why;
               if (bandPixels < all / 20) why << "the band's ground covers " << bandPixels << " of " << all << " pixels; ";
               if (stalePixels > all / 200) why << stalePixels << " pixels still in " << before << "'s band; ";
               if (signal ? signalPixels < 300 : azurePixels < 300) why << "the display's panel shows on " << (signal ? signalPixels : azurePixels) << " pixels; ";
               if (signal && azurePixels > 30) why << "Signal still shows the lit azure panel; ";
               // the bus strip's colour bar (its name tile's top three points) is the scheme's bus hue
               te::Track* bus = nullptr;
               for (auto* t : tracks()) if (tonkori::routing::isBus (*t)) { bus = t; break; }
               if (auto* s = stripFor (bus))
               {
                   const auto strip = s->createComponentSnapshot (s->getLocalBounds(), true, 1.0f);
                   const auto want = dk::hue (dk::Role::busBand, p);
                   int bar = 0;
                   for (int y = 0; y < juce::jmin (12, strip.getHeight()); ++y)
                       for (int x = 0; x < strip.getWidth(); ++x)
                           if (strip.getPixelAt (x, y) == want) ++bar;
                   if (bar < 60) why << "the bus strip's colour bar shows " << bar << " pixels of " << want.toDisplayString (false) << "; ";
               }
               else why << "no bus strip; ";
               return why;
           }, 700);
    }
    S ("Mixer desk: the owner's colour scheme back", [this, themeBefore] { if (themeBefore->isNotEmpty()) mc.setTheme (*themeBefore); },
       [this, themeBefore] { return themeBefore->isEmpty() || mc.getTheme() == *themeBefore ? juce::String() : "the scheme is " + mc.getTheme(); }, 300);
}
