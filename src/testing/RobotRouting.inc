// Included by Robot.inc inside the File menu script. Window > Routing with the mouse, Show as a Bus from the menus, and the stem
// of a track that others play into. The rules themselves: self-test group 238.
{
    auto sheet = [this]() -> tonkori::ui::RoutingPanel*
    { return mc.routingWindow != nullptr ? dynamic_cast<tonkori::ui::RoutingPanel*> (mc.routingWindow->getContentComponent()) : nullptr; };
    auto named = [this] (const juce::String& n) -> te::AudioTrack* { for (auto* t : tracks()) if (t->getName() == n) return dynamic_cast<te::AudioTrack*> (t); return nullptr; };
    auto press = [this, sheet, named] (const char* from, const char* to, juce::ModifierKeys mods, int up)
    {
        auto* p = sheet();
        auto* a = named (from);
        auto* b = named (to);
        if (p == nullptr || a == nullptr || b == nullptr) return;
        const auto c = p->cellFor (a->itemID, b->itemID);
        if (c.isEmpty()) return;
        const auto at = c.getCentre().toFloat();
        auto ev = [p, at, mods] (juce::Point<float> where, bool dragged)
        {
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), where, mods.withFlags (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure,
                                     0.0f, 0.0f, 0.0f, 0.0f, p, p, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, dragged);
        };
        p->mouseMove (ev (at, false));
        p->mouseDown (ev (at, false));
        for (int i = 1; i <= std::abs (up); ++i) p->mouseDrag (ev (at.translated (0.0f, up > 0 ? (float) -i : (float) i), true));
        p->mouseUp (ev (at.translated (0.0f, (float) -up), up != 0));
    };

    auto refused = std::make_shared<juce::String>();
    S ("Window > Routing: Option-click plays a track into another that has a clip of its own; a click sends to a third, a drag sets the level; a loop is struck through and refused", [this, sheet, press, refused]
        {
            edit()->getUndoManager().beginNewTransaction ("Robot routing");
            te::AudioClipBase* from = nullptr;
            for (auto* c : clips()) if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && a->getClipSlot() == nullptr) { from = a; break; }
            for (const char* n : { "Route A", "Route B", "Route C" })
                if (auto t = edit()->insertNewAudioTrack (te::TrackInsertPoint (nullptr, te::getAudioTracks (*edit()).getLast()), nullptr))
                {
                    t->setName (n);
                    if (from != nullptr && juce::String (n) != "Route C") t->insertWaveClip (n, from->getCurrentSourceFile(), { { te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, {} }, false);
                }
            if (sheet() == nullptr || ! mc.routingWindow->isVisible()) invoke (Cmd::routingSheet);
            if (auto* p = sheet()) { p->setSize (juce::jmax (760, p->getWidth()), 900); p->readAgain(); }
            press ("Route A", "Route B", juce::ModifierKeys (juce::ModifierKeys::altModifier), 0);
            press ("Route A", "Route C", {}, 0);
            press ("Route A", "Route C", {}, -40);                 // down 40 px: 10 dB
            press ("Route B", "Route A", {}, 0);                   // a loop
            if (auto* p = sheet()) *refused = p->saidText();       // (read now: the real pointer, elsewhere on the screen, may take the words away)
        },
        [this, sheet, named, refused]
        {
            auto* p = sheet();
            auto* a = named ("Route A"); auto* b = named ("Route B"); auto* c = named ("Route C");
            if (p == nullptr || a == nullptr || b == nullptr || c == nullptr) return juce::String ("no sheet or no tracks");
            juce::FileOutputStream o (opt.dir.getChildFile ("routing.png"));
            if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (p->createComponentSnapshot (p->getLocalBounds(), true, 2.0f), o); }
            const auto sends = tonkori::routing::sendsOf (*a);
            if (a->getOutput().getDestinationTrack() != b) return "Route A plays into " + tonkori::routing::currentDestination (*a);
            if (sends.size() != 1 || tonkori::routing::busTrack (*edit(), sends[0].plugin->busNumber.get()) != c || std::abs (sends[0].plugin->getGainDb() + 10.0f) > 0.3f)
                return "its send: " + juce::String ((int) sends.size()) + (sends.empty() ? juce::String() : " at " + juce::String (sends[0].plugin->getGainDb(), 1));
            return p->isStruck (b->itemID, a->itemID) && ! tonkori::routing::receives (*a) && refused->contains ("already reaches") ? juce::String() : "the loop was not refused (" + *refused + ")";
        }, 700);
    S ("Show as a Bus from the track header's menu: the header and the mixer's strip are a bus's, the clip stays; the strip's menu shows it as a track again; Undo and Redo", [this, named]
        {
            auto* c = named ("Route B");
            auto* header = headerOf (c);
            routed = {};
            if (header == nullptr) { routed = "no header"; return; }
            const auto m = rightClick (*header, { 30.0f, 10.0f });
            if (! chooseIn (m, "Show as a Bus")) routed = "no Show as a Bus in the header's menu";
        },
        [this, named]
        {
            auto* b = named ("Route B");
            if (b == nullptr || routed.isNotEmpty()) return routed.isNotEmpty() ? routed : juce::String ("no track");
            if (! tonkori::routing::isBus (*b) || b->getClips().size() != 1) return juce::String ("it is not shown as a bus with its clip");
            juce::Component* strip = nullptr;
            for (auto* s : allById ("mixer.strip")) if (trackIdOf (s) == b->itemID.toString()) strip = s;
            if (strip != nullptr && ! chooseIn (rightClick (*strip, strip->getLocalBounds().getCentre().toFloat()), "Show as a Track")) return juce::String ("no Show as a Track in the strip's menu");
            if (strip == nullptr) { edit()->getUndoManager().undo(); }
            if (tonkori::routing::isBus (*b)) return juce::String ("it is still a bus");
            invoke (Cmd::undo);
            const bool back = strip == nullptr || tonkori::routing::isBus (*b);
            invoke (Cmd::redo);
            return back && ! tonkori::routing::isBus (*b) ? juce::String() : juce::String ("Undo or Redo did not follow");
        }, 700);
    S ("Export Stems of tracks that play into each other: neither is silent, and the second holds both", [this, named]
        {
            routed = {};
            auto* a = named ("Route A"); auto* b = named ("Route B");
            if (a == nullptr || b == nullptr) return;
            auto level = [this] (te::AudioTrack& t, const char* n)
            {
                const auto f = mc.renderRange ({ te::TimePosition(), te::TimePosition::fromSeconds (1.0) }, opt.dir.getChildFile (n), 32, { &t }, false);
                juce::AudioFormatManager fm; fm.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
                if (r == nullptr) return 0.0f;
                juce::AudioBuffer<float> x ((int) r->numChannels, (int) r->lengthInSamples);
                r->read (&x, 0, x.getNumSamples(), 0, true, true);
                return x.getRMSLevel (0, 0, x.getNumSamples());
            };
            const float one = level (*a, "stem-a.wav"), two = level (*b, "stem-b.wav");
            // the same clip on both: what comes out of the second is twice the first
            routed = one > 0.001f && std::abs (two / one - 2.0f) < 0.05f ? juce::String() : "Route A " + juce::String (one, 4) + ", Route B " + juce::String (two, 4);
        },
        [this, sheet, named]
        {
            if (routed.isNotEmpty()) return routed;
            if (mc.routingWindow != nullptr) mc.routingWindow->setVisible (false);
            for (const char* n : { "Route A", "Route B", "Route C" }) if (auto* t = named (n)) edit()->deleteTrack (t);
            return juce::String();
        }, 900);
}
