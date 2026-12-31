// Included by Robot.inc inside the File menu script. Window > Shared Project against a GitHub of the robot's own
// (tests/SharedHub.h: nothing leaves this machine), and Clip > Spectral Editor with the mouse.
{
    auto shared = [this]() -> tonkori::ui::SharedProjectPanel*
    { return mc.sharedProjectWindow != nullptr ? dynamic_cast<tonkori::ui::SharedProjectPanel*> (mc.sharedProjectWindow->getContentComponent()) : nullptr; };
    auto photograph = [this] (juce::Component& c, const juce::String& name)
    {
        juce::FileOutputStream o (opt.dir.getChildFile (name));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), o); }
    };
    auto audioClip = [this]() -> te::AudioClipBase*
    { for (auto* c : clips()) if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && a->getClipSlot() == nullptr && a->getPosition().getLength().inSeconds() > 0.5 && ! a->getIsReversed()) return a; return nullptr; };

    SP ("Window > Shared Project: connected to a private repository with a token, a project begun in it", [this, shared, photograph]
        {
            sharedHub = std::make_unique<sharedtest::Hub>();
            tonkori::net::setStandIns ({ [this] (const juce::URL& u, const juce::URL::InputStreamOptions& o) { return sharedHub->open (u, o); }, nullptr });
            tonkori::shared::holdTokens (true);
            invoke (Cmd::sharedProject);
            if (auto* p = shared()) { photograph (*p, "shared-connect.png"); p->type ("https://github.com/anna/song", "own"); p->connectNow(); }
        },
        [this, shared]
        {
            auto* p = shared();
            if (p == nullptr) return juce::String ("the window is not open");
            if (p->isBusy()) return juce::String ("still connecting");
            if (! p->isJoined()) { if (auto& b = p->button ("Begin a Project Here"); b.isEnabled()) b.triggerClick(); return "no project yet (" + p->saidText() + ")"; }
            return edit()->state.getProperty ("tkSharedProject").toString() == "anna/song" ? juce::String() : juce::String ("the session does not know its project");
        }, 800, 8000);
    SP ("Shared Project: Deliver Stems renders the selected track and sends it in this person's name", [this, shared, audioClip]
        {
            if (auto* c = audioClip()) mc.selectionManager.selectOnly (c->getTrack());
            if (auto* p = shared()) p->deliverStems();
        },
        [this, shared]
        {
            auto* p = shared();
            if (p == nullptr) return juce::String ("the window closed");
            if (p->isBusy() || p->shown().stems.empty()) return "nothing delivered yet (" + p->saidText() + ")";
            const auto& s = p->shown().stems.front();
            return s.by == "anna" && s.verified() && s.length > 0 && s.lufs > -100.0 && sharedHub->assets.size() == 1 ? juce::String() : "delivered, but by '" + s.by + "', " + juce::String (s.lufs, 1) + " LUFS";
        }, 2500, 30000);
    SP ("Shared Project: somebody asks for something at a place in the song, and approves the stem; Done answers it", [this, shared]
        {
            auto* p = shared();
            if (p == nullptr || p->shown().stems.empty()) return;
            const auto id = p->shown().stems.front().id;
            sharedtest::sh::Store ben ("anna/song", "ben", opt.dir.getChildFile ("ben").getChildFile ("cache"));
            sharedSaid = ben.connect();
            sharedtest::sh::Word w;
            w.stem = id; w.kind = sharedtest::sh::Word::Kind::request; w.text = "A little more of the room at the end?"; w.seconds = 1.5;
            if (sharedSaid.isEmpty()) sharedSaid = ben.say (w);
            w.kind = sharedtest::sh::Word::Kind::approval; w.text = {}; w.seconds = -1.0;
            if (sharedSaid.isEmpty()) sharedSaid = ben.say (w);
            p->lookAgain();
        },
        [this, shared, photograph]
        {
            auto* p = shared();
            if (p == nullptr || sharedSaid.isNotEmpty()) return "Ben could not say it: " + sharedSaid;
            if (p->isBusy()) return juce::String ("still working");
            const auto& s = p->shown().stems.front();
            p->select (s.part);
            const auto open = p->shown().openRequests (s.part);
            if (p->shown().words.size() < 2) return juce::String ("his words have not come");
            if (! open.empty())
            {
                p->selectWord (0);
                photograph (*p, "shared-words.png");
                if (auto& b = p->button ("Done"); b.isEnabled()) b.triggerClick(); else return juce::String ("the request is there, and Done is not to be pressed");
                return juce::String ("saying that it is done");
            }
            const auto* r = p->shown().said (s.id).front();
            return p->wordsShown() == 1 && p->shown().doneBy (*r) != nullptr && p->shown().doneBy (*r)->by == "anna" && p->shown().approvedBy (s.id).contains ("Ben") ? juce::String()
                       : juce::String ("the request is not done by Anna, or Ben's approval is not shown");
        }, 1200, 15000);
    SP ("Shared Project: a stem by somebody else is brought in on a track of its own, with its maker's name; Undo takes it out", [this, shared]
        {
            // Ben delivers from his machine
            const auto d = opt.dir.getChildFile ("ben");
            d.createDirectory();
            sharedtest::sh::Store ben ("anna/song", "ben", d.getChildFile ("cache"));
            const auto f = d.getChildFile ("horns.wav");
            juce::AudioBuffer<float> b (2, 96000);
            for (int i = 0; i < b.getNumSamples(); ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (0.2 * std::sin (0.03 * i)));
            f.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            sharedtest::sh::Outgoing o;
            o.audio = f; o.about.part = "Horns"; o.about.role = "played both of them"; o.about.tempo = tonkori::shared::tempoMark (*edit());
            std::vector<sharedtest::sh::Outgoing> out { o };
            sharedSaid = ben.connect();
            if (sharedSaid.isEmpty()) sharedSaid = ben.deliver (out, "Second chorus only", nullptr);
            tracksBefore = tracks().size();
            if (auto* p = shared()) p->lookAgain();
        },
        [this, shared, photograph]
        {
            auto* p = shared();
            if (p == nullptr || sharedSaid.isNotEmpty()) return "Ben could not deliver: " + sharedSaid;
            if (p->isBusy()) return juce::String ("still working");
            if (tracks().size() == tracksBefore)
            {
                if (p->shown().current ("Horns") == nullptr) return juce::String ("the horns have not come");
                p->select ("Horns");
                photograph (*p, "shared-project.png");
                p->button ("Bring In").triggerClick();
                return juce::String ("bringing it in");
            }
            auto* t = tracks().getLast();
            auto* c = t != nullptr && ! t->getClips().isEmpty() ? t->getClips()[0] : nullptr;
            const bool there = c != nullptr && t->getName() == "Horns" && c->state["tkSharedBy"].toString() == "Ben: played both of them" && std::abs (c->getPosition().getLength().inSeconds() - 2.0) < 1e-3;
            invoke (Cmd::undo);
            const bool out = tracks().size() == tracksBefore;
            mc.sharedProjectWindow->setVisible (false);
            edit()->state.removeProperty ("tkSharedProject", nullptr);
            tonkori::shared::holdTokens (false);
            tonkori::net::setStandIns ({});
            return there && out ? juce::String() : juce::String (there ? "Undo left the track" : "the track or its name is wrong");
        }, 1200, 15000);

    // the Spectral Editor
    auto spectral = [this]() -> tonkori::ui::SpectralEditorPanel*
    { return mc.spectralWindow != nullptr ? dynamic_cast<tonkori::ui::SpectralEditorPanel*> (mc.spectralWindow->getContentComponent()) : nullptr; };
    auto mouse = [] (juce::Component& c, juce::Point<float> at, juce::Point<float> from, bool dragged, juce::ModifierKeys mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier))
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c,
                                 juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, dragged);
    };
    SP ("Clip > Spectral Editor: a box drawn with the mouse, its level set: the clip plays another file, and the recording is as it was", [this, audioClip, spectral, mouse]
        {
            auto* c = audioClip();
            if (c == nullptr) return;
            mc.selectionManager.selectOnly (c);
            spectralBefore = c->getOriginalFile();
            invoke (Cmd::spectralEditor);
            auto* p = spectral();
            if (p == nullptr) return;
            p->setTool (tonkori::ui::SpectralEditorPanel::Tool::box);
            const auto r = p->canvas().toFloat();
            const auto a = r.getRelativePoint (0.2f, 0.3f), b = r.getRelativePoint (0.5f, 0.6f);
            p->mouseDown (mouse (*p, a, a, false));
            for (int i = 1; i <= 8; ++i) p->mouseDrag (mouse (*p, a + (b - a) * ((float) i / 8.0f), a, true));
            p->mouseUp (mouse (*p, b, a, true));
            p->levelSlider().setValue (-48.0, juce::sendNotificationSync);
        },
        [this, audioClip, spectral, photograph]
        {
            auto* p = spectral();
            auto* c = p != nullptr ? p->clip() : nullptr;
            if (c == nullptr) return juce::String ("the editor shows no clip");
            if (mc.spectralKeeper->isWorking()) return juce::String ("still being made");
            const auto list = tonkori::spectral::regions (*c);
            if (list.size() != 1) return "regions: " + juce::String ((int) list.size());
            photograph (*p, "spectral-editor.png");
            const auto& r = list.front();
            return std::abs (r.gainDb + 48.0) < 0.2 && r.t1 > r.t0 && r.f1 > r.f0 * 1.5 && c->getOriginalFile() != spectralBefore && c->getOriginalFile().existsAsFile() && spectralBefore.existsAsFile()
                       ? juce::String() : "the region is " + juce::String (r.gainDb, 1) + " dB, the clip plays " + c->getOriginalFile().getFileName();
        }, 1500, 15000);
    SP ("Spectral Editor: the clip reversed: the box is where its sound is heard now, on the other side of the picture; Undo turns it back", [this, spectral]
        {
            auto* p = spectral();
            auto* c = p != nullptr ? p->clip() : nullptr;
            if (c == nullptr || tonkori::spectral::regions (*c).empty()) return;
            const auto r = tonkori::spectral::regions (*c).front();
            spectralX = p->placeOf (0.5 * (r.t0 + r.t1), std::sqrt (r.f0 * r.f1)).x - (float) p->canvas().getX();
            spectralTurned = -1.0f;
            invoke (Cmd::reverseClip);
        },
        [this, spectral, photograph]
        {
            auto* p = spectral();
            auto* c = p != nullptr ? p->clip() : nullptr;
            if (c == nullptr || tonkori::spectral::regions (*c).empty()) return juce::String ("the editor shows no clip, or no region");
            if (mc.spectralKeeper->isWorking()) return juce::String ("still being turned round");
            const auto r = tonkori::spectral::regions (*c).front();
            const float x = p->placeOf (0.5 * (r.t0 + r.t1), std::sqrt (r.f0 * r.f1)).x - (float) p->canvas().getX(), wide = (float) p->canvas().getWidth();
            if (spectralTurned < 0)
            {
                if (! c->getIsReversed() || std::abs (x - (wide - spectralX)) >= 3.0f) return "the box was at " + juce::String (spectralX, 0) + " of " + juce::String (wide, 0) + " and is at " + juce::String (x, 0);
                photograph (*p, "spectral-reversed.png");
                spectralTurned = x;
                invoke (Cmd::undo);
                return juce::String ("being turned back");
            }
            return ! c->getIsReversed() && std::abs (x - spectralX) < 1.0f ? juce::String() : juce::String ("Undo did not turn the clip back");
        }, 1500, 15000);
    SP ("Spectral Editor: the box dragged to another place, then healed; Edit > Undo takes it all back to the recording", [this, spectral, mouse]
        {
            auto* p = spectral();
            auto* c = p != nullptr ? p->clip() : nullptr;
            if (c == nullptr || tonkori::spectral::regions (*c).empty()) return;
            const auto r = tonkori::spectral::regions (*c).front();
            spectralAt = r.t0;
            const auto a = p->placeOf (0.5 * (r.t0 + r.t1), std::sqrt (r.f0 * r.f1)), b = a.translated (90.0f, -30.0f);
            p->mouseDown (mouse (*p, a, a, false));
            for (int i = 1; i <= 6; ++i) p->mouseDrag (mouse (*p, a + (b - a) * ((float) i / 6.0f), a, true));
            p->mouseUp (mouse (*p, b, a, true));
            p->healButton().setToggleState (true, juce::sendNotificationSync);
        },
        [this, spectral, photograph]
        {
            auto* p = spectral();
            auto* c = p != nullptr ? p->clip() : nullptr;
            if (c == nullptr) return juce::String ("the editor shows no clip");
            if (mc.spectralKeeper->isWorking()) return juce::String ("still being made");
            const auto list = tonkori::spectral::regions (*c);
            const bool moved = list.size() == 1 && list.front().t0 > spectralAt + 0.001 && list.front().heal;
            photograph (*p, "spectral-heal.png");
            for (int i = 0; i < 4; ++i) invoke (Cmd::undo);                      // heal, the move, the level, the box
            mc.spectralKeeper->finish (15000);
            const bool back = tonkori::spectral::regions (*c).empty() && c->getOriginalFile() == spectralBefore;
            mc.spectralWindow->setVisible (false);
            return moved && back ? juce::String() : juce::String (moved ? "Undo: the clip plays " + c->getOriginalFile().getFileName() + " with " + juce::String ((int) tonkori::spectral::regions (*c).size()) + " regions" : "the box did not move, or is not healed");
        }, 1500, 15000);
}
