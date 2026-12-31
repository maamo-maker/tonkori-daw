// Included by Robot.inc inside the File menu script, after RobotNotes.inc. The layers of a clip under it: found (by a stand-in that parts the
// sound by its height, which needs no models), muted and made silent with the mouse and the keys, folded away, put on tracks, and undone.
{
    struct ByHeight : public tonkori::stems::Model
    {
        bool run (const juce::AudioBuffer<float>& in, std::vector<juce::AudioBuffer<float>>& sources, const std::atomic<bool>& stop) const override
        {
            sources.clear();
            for (int s = 0; s < 4; ++s) sources.emplace_back (2, in.getNumSamples());
            for (int ch = 0; ch < 2; ++ch)
            {
                double low[3] {};
                for (int i = 0; i < in.getNumSamples(); ++i)
                {
                    float rest = in.getSample (ch, i);
                    for (int s = 0; s < 3; ++s) { low[s] += (0.01 * (double) (1 << (2 * s))) * (rest - low[s]); sources[(size_t) s].setSample (ch, i, (float) low[s]); rest -= (float) low[s]; }
                    sources[3].setSample (ch, i, rest);
                }
            }
            return ! stop;
        }
    };
    auto song = std::make_shared<te::EditItemID>();
    auto clipOf = [this, song]() -> te::AudioClipBase* { return dynamic_cast<te::AudioClipBase*> (te::findClipForID (*edit(), *song)); };
    auto photograph = [this] (juce::Component& c, const juce::String& name)
    {
        juce::FileOutputStream o (opt.dir.getChildFile (name));
        if (o.openedOk()) { o.setPosition (0); o.truncate(); juce::PNGImageFormat().writeImageToStream (c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f), o); }
    };
    auto canvas = [this]() -> juce::Component*
    {
        std::function<juce::Component* (juce::Component&)> look = [&look] (juce::Component& c) -> juce::Component* { for (auto* k : c.getChildren()) { if (k->getComponentID() == "arrange.canvas") return k; if (auto* x = look (*k)) return x; } return nullptr; };
        return look (*mc.arrange);
    };
    auto press = [] (juce::Component& c, juce::Point<float> a, juce::Point<float> b, int clicks = 1)
    {
        const auto event = [&] (juce::Point<float> at, bool dragged) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure,
                                                                                                0.0f, 0.0f, 0.0f, 0.0f, &c, &c, juce::Time::getCurrentTime(), a, juce::Time::getCurrentTime(), clicks, dragged); };
        c.mouseDown (event (a, false));
        if (a != b) for (int i = 1; i <= 6; ++i) c.mouseDrag (event (a + (b - a) * ((float) i / 6.0f), true));
        c.mouseUp (event (b, a != b));
    };

    SP ("Clip > Layers: the layers of a clip are looked for while the session is worked in, and lie under it; it plays its recording until one is changed", [this, song]
        {
            const double rate = 48000.0;
            juce::AudioBuffer<float> b (2, (int) (6.0 * rate));
            juce::Random r (9);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const double t = i / rate, beat = std::fmod (t, 0.5);
                const float low = 0.35f * (float) (std::sin (6.283185307 * 55.0 * t) * std::exp (-3.0 * beat)), mid = 0.2f * (float) (std::sin (6.283185307 * (220.0 + 110.0 * std::floor (std::fmod (t, 3.0))) * t) * (0.6 + 0.4 * std::sin (2.0 * t))), high = (float) (0.3 * (2.0 * r.nextFloat() - 1.0) * std::exp (-40.0 * std::fmod (t + 0.25, 0.5)));
                b.setSample (0, i, low + mid + high); b.setSample (1, i, low + 0.7f * mid + high);
            }
            const auto f = opt.dir.getChildFile ("Song with layers.wav");
            f.deleteFile();
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
                if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            edit()->getUndoManager().beginNewTransaction ("Song with layers");
            auto track = edit()->insertNewAudioTrack (te::TrackInsertPoint (nullptr, nullptr), nullptr);
            if (track == nullptr) return;
            track->setName ("Song");
            auto c = track->insertWaveClip ("Song with layers", f, { { te::TimePosition::fromSeconds (0.5), te::TimePosition::fromSeconds (6.5) }, {} }, false);
            if (c == nullptr) return;
            *song = c->itemID;
            mc.selectionManager.selectOnly (c.get());
            mc.layerFinder->model = [] (const tonkori::stems::ModelFile&, juce::String&) { return std::make_shared<ByHeight>(); };
            mc.findLayers (0, 0.0);
        },
        [this, clipOf, photograph]
        {
            if (mc.layerFinder->isWorking()) return juce::String ("still looking");
            auto* c = clipOf();
            if (c == nullptr) return juce::String ("the clip is gone");
            photograph (mc, "clip-layers.png");
            const auto l = tonkori::layers::of (*c);
            int shown = 0;
            for (int i = 0; i < 5; ++i) shown += mc.arrange->boundsOfLayer (*c, i).getHeight() > 12;
            return l.all.size() == 5 && shown == 5 && tonkori::spectral::beforeWarp (*c) == opt.dir.getChildFile ("Song with layers.wav") ? juce::String()
                       : juce::String ((int) l.all.size()) + " layers, " + juce::String (shown) + " lanes, playing " + tonkori::spectral::beforeWarp (*c).getFileName();
        }, 1500, 40000);
    SP ("Layers: M on a lane mutes it, a drag across another and Delete make it silent there; the clip plays that; two Undos take it back", [this, clipOf, canvas, press]
        {
            auto* c = clipOf(); auto* k = canvas();
            if (c == nullptr || k == nullptr) return;
            const auto first = mc.arrange->boundsOfLayer (*c, 0).toFloat(), second = mc.arrange->boundsOfLayer (*c, 1).toFloat();
            const auto on = tonkori::ui::LayerLanes::controlsIn (first, (float) k->getWidth());
            press (*k, on.mute.getCentre(), on.mute.getCentre());
            press (*k, { second.getX() + 0.6f * second.getWidth(), second.getCentreY() }, { second.getX() + 0.8f * second.getWidth(), second.getCentreY() });
            invoke (Cmd::deleteSel);
        },
        [this, clipOf, photograph]
        {
            auto* c = clipOf();
            if (c == nullptr) return juce::String ("the clip was deleted");
            if (mc.spectralKeeper->isWorking()) return juce::String ("still being made");
            photograph (mc, "clip-layers-changed.png");
            const auto l = tonkori::layers::of (*c);
            const bool changed = l.all[0].mute && l.all[1].cuts.size() == 1 && l.all[1].cuts[0].gainDb <= -119.0 && std::abs (l.all[1].cuts[0].to - l.all[1].cuts[0].from - 1.2) < 0.3, other = tonkori::spectral::beforeWarp (*c) != opt.dir.getChildFile ("Song with layers.wav");
            for (int i = 0; i < 2; ++i) invoke (Cmd::undo);
            mc.spectralKeeper->finish (15000);
            const bool back = ! tonkori::layers::of (*c).changed() && tonkori::spectral::beforeWarp (*c) == opt.dir.getChildFile ("Song with layers.wav");
            return changed && other && back ? juce::String() : juce::String (changed ? "" : "the lanes did not take it; ") + (other ? "" : "the clip plays its recording; ") + (back ? "" : "Undo did not bring it back");
        }, 1200, 15000);
    SP ("Layers: a double-click on a lane opens its notes under the arrangement; a note moved there is moved in that layer alone; one Undo takes it back", [this, clipOf, canvas, press]
        {
            auto* c = clipOf(); auto* k = canvas();
            if (c == nullptr || k == nullptr) return;
            const auto lane = mc.arrange->boundsOfLayer (*c, 1).toFloat();
            const juce::Point<float> at (lane.getX() + 0.9f * lane.getWidth(), lane.getCentreY());
            press (*k, at, at);
            k->mouseDoubleClick (juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0, 0, 0, 0, k, k, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 2, false));
        },
        [this, clipOf, photograph]
        {
            auto* c = clipOf();
            if (c == nullptr || mc.notesDock == nullptr) return juce::String ("the notes did not open");
            auto& e = mc.notesDock->editor;
            if (e.isLooking()) return juce::String ("still listening");
            photograph (mc, "clip-layer-notes.png");
            const bool right = e.layerShown() == 1 && ! e.all().empty();
            bool moved = false, back = false;
            if (right)
            {
                e.select ({ e.all().front().id });
                e.transpose (2, false);
                mc.spectralKeeper->finish (20000);
                moved = tonkori::layers::of (*c).all[1].notes.isValid() && ! tonkori::notes::listOf (*c).isValid() && tonkori::spectral::beforeWarp (*c) != opt.dir.getChildFile ("Song with layers.wav");
                invoke (Cmd::undo);
                mc.spectralKeeper->finish (20000);
                back = tonkori::spectral::beforeWarp (*c) == opt.dir.getChildFile ("Song with layers.wav");
            }
            mc.closeNotes();
            return right && moved && back ? juce::String() : juce::String (right ? "" : "not that layer's notes; ") + (moved ? "" : "not moved in the layer; ") + (back ? "" : "Undo did not take it back");
        }, 1200, 20000);
    SP ("Notes: Every Voice: the layer's notes found as those of chords, one of them moved, and undone", [this, clipOf]
        {
            auto* c = clipOf();
            if (c == nullptr) return;
            mc.selectionManager.selectOnly (c);
            mc.showNotes();
            if (mc.notesDock != nullptr) { mc.notesDock->editor.showLayer (-1); mc.notesDock->editor.setKind (tonkori::notes::Kind::every); }
        },
        [this, clipOf, photograph]
        {
            auto* c = clipOf();
            if (c == nullptr || mc.notesDock == nullptr) return juce::String ("the notes did not open");
            auto& e = mc.notesDock->editor;
            if (e.isLooking()) return juce::String ("still listening");
            const bool some = e.kindShown() == tonkori::notes::Kind::every && ! e.all().empty() && e.all().front().voice > 0;
            bool moved = false;
            if (some)
            {
                e.select ({ e.all().front().id });
                e.transpose (1, false);
                mc.spectralKeeper->finish (20000);
                moved = tonkori::spectral::beforeWarp (*c) != opt.dir.getChildFile ("Song with layers.wav");
                photograph (mc, "every-voice.png");
                invoke (Cmd::undo);
                mc.spectralKeeper->finish (20000);
            }
            e.setKind (tonkori::notes::Kind::one);
            mc.closeNotes();
            return some && moved ? juce::String() : juce::String (some ? "" : "no notes of every voice; ") + (moved ? "" : "a note was not moved");
        }, 1200, 20000);
    SP ("Clip > Layers again folds them away; Layers to Tracks puts them on tracks in a group, and one Undo brings the clip back", [this, clipOf]
        {
            auto* c = clipOf();
            if (c == nullptr) return;
            mc.selectionManager.selectOnly (c);
            invoke (Cmd::clipLayers);
        },
        [this, clipOf, photograph]
        {
            auto* c = clipOf();
            if (c == nullptr) return juce::String ("the clip is gone");
            const bool folded = mc.arrange->boundsOfLayer (*c, 0).isEmpty();
            const int before = tracks().size();
            mc.selectionManager.selectOnly (c);
            invoke (Cmd::layersToTracks);
            const int made = tracks().size() - before;
            photograph (mc, "clip-layers-on-tracks.png");
            const bool muted = c->isMuted();
            invoke (Cmd::undo);
            const bool back = tracks().size() == before && ! c->isMuted();
            // the track of this script, and its clip
            for (int i = 0; i < 2 && clipOf() != nullptr; ++i) invoke (Cmd::undo);
            return folded && made >= 5 && muted && back ? juce::String() : juce::String (folded ? "" : "the lanes are still open; ") + juce::String (made) + " tracks made" + (muted ? "" : ", the clip is not muted") + (back ? "" : ", Undo left something");
        }, 800, 8000);
}
