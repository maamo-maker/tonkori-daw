// Included by EngineSelfTest.cpp. Main line, the owner's asks of 13 Dec (group 130), written before the code:
//  - each tool on the first letter of its name: S Smart, R Range, G Grab, T Trim, F Fade, C Cut, A Audition (and 1-7);
//    no two commands share a key in any shortcut set;
//  - editing many clips at once as Ableton Live does: a trim, a fade or a cut on one selected clip acts on all of them.

namespace toolsmultitest
{
    namespace me = tonkori::multiedit;
    namespace kk = tonkori::keys;

    inline te::TimePosition at (double s) { return te::TimePosition::fromSeconds (s); }

    /** The command table in MainComponent.cpp: each command's name and its keys in the default set. */
    struct Row { juce::String name; std::vector<juce::KeyPress> keys; };

    inline int keyCodeFor (const juce::String& token, bool& known)
    {
        known = true;
        if (token.startsWithChar ('\'')) return (int) token[1];
        static const std::map<juce::String, int> named
        {
            { "spaceKey", juce::KeyPress::spaceKey }, { "returnKey", juce::KeyPress::returnKey }, { "escapeKey", juce::KeyPress::escapeKey },
            { "backspaceKey", juce::KeyPress::backspaceKey }, { "deleteKey", juce::KeyPress::deleteKey }, { "tabKey", juce::KeyPress::tabKey },
            { "leftKey", juce::KeyPress::leftKey }, { "rightKey", juce::KeyPress::rightKey }, { "upKey", juce::KeyPress::upKey },
            { "downKey", juce::KeyPress::downKey }, { "homeKey", juce::KeyPress::homeKey }, { "endKey", juce::KeyPress::endKey },
            { "pageUpKey", juce::KeyPress::pageUpKey }, { "pageDownKey", juce::KeyPress::pageDownKey },
            { "F1Key", juce::KeyPress::F1Key }, { "F2Key", juce::KeyPress::F2Key }, { "F3Key", juce::KeyPress::F3Key }, { "F4Key", juce::KeyPress::F4Key },
            { "F5Key", juce::KeyPress::F5Key }, { "F6Key", juce::KeyPress::F6Key }, { "F7Key", juce::KeyPress::F7Key }, { "F8Key", juce::KeyPress::F8Key },
            { "F9Key", juce::KeyPress::F9Key }, { "F10Key", juce::KeyPress::F10Key }, { "F11Key", juce::KeyPress::F11Key }, { "F12Key", juce::KeyPress::F12Key },
            { "numberPad0", juce::KeyPress::numberPad0 }, { "numberPad1", juce::KeyPress::numberPad1 }, { "numberPad2", juce::KeyPress::numberPad2 },
            { "numberPad3", juce::KeyPress::numberPad3 }, { "numberPad4", juce::KeyPress::numberPad4 }, { "numberPad5", juce::KeyPress::numberPad5 },
            { "numberPad6", juce::KeyPress::numberPad6 }, { "numberPad7", juce::KeyPress::numberPad7 }, { "numberPad8", juce::KeyPress::numberPad8 },
            { "numberPad9", juce::KeyPress::numberPad9 }, { "numberPadAdd", juce::KeyPress::numberPadAdd },
            { "numberPadSubtract", juce::KeyPress::numberPadSubtract }, { "numberPadMultiply", juce::KeyPress::numberPadMultiply },
            { "numberPadDivide", juce::KeyPress::numberPadDivide }, { "numberPadDecimalPoint", juce::KeyPress::numberPadDecimalPoint },
            { "numberPadEquals", juce::KeyPress::numberPadEquals }, { "numberPadDelete", juce::KeyPress::numberPadDelete },
        };
        auto t = token.fromLastOccurrenceOf ("::", false, false);
        if (auto it = named.find (t); it != named.end()) return it->second;
        known = false;
        return 0;
    }

    inline std::vector<Row> commandTable (int& unknownKeys)
    {
        std::vector<Row> rows;
        unknownKeys = 0;
        const auto src = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src/MainComponent.cpp").loadFileAsString();
        for (auto line : juce::StringArray::fromLines (src))
        {
            line = line.trim();
            if (! line.startsWith ("{ Cmd::") || ! line.contains ("\"")) continue;
            Row r;
            r.name = line.fromFirstOccurrenceOf ("\"", false, false).upToFirstOccurrenceOf ("\"", false, false);
            auto rest = line.fromFirstOccurrenceOf ("{", false, false).fromFirstOccurrenceOf ("{", false, false);
            while (rest.contains ("KP ("))
            {
                rest = rest.fromFirstOccurrenceOf ("KP (", false, false);
                // the key may be a quoted character (which can be a comma), so read it apart from the rest
                juce::String token;
                if (rest.startsWithChar ('\'')) token = rest.substring (0, rest.indexOfChar (1, '\'') + 1);
                else token = rest.upToFirstOccurrenceOf (",", false, false).trim();
                auto after = rest.substring (token.length()).fromFirstOccurrenceOf (",", false, false);
                auto modText = after.upToFirstOccurrenceOf (",", false, false);
                int mods = 0;
                if (modText.contains ("cmdKey"))   mods |= juce::ModifierKeys::commandModifier;
                if (modText.contains ("shiftKey")) mods |= juce::ModifierKeys::shiftModifier;
                if (modText.contains ("altKey"))   mods |= juce::ModifierKeys::altModifier;
                if (modText.contains ("ctrlKey"))  mods |= juce::ModifierKeys::ctrlModifier;
                bool known = false;
                const int code = keyCodeFor (token, known);
                if (known) r.keys.push_back (juce::KeyPress (code, juce::ModifierKeys (mods), 0));
                else ++unknownKeys;
                rest = after;
            }
            rows.push_back (r);
        }
        return rows;
    }

    inline juce::File tone (const juce::File& dir, double seconds)
    {
        auto f = dir.getChildFile ("multiedit-" + juce::String (seconds, 1) + ".wav");
        if (f.existsAsFile()) return f;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        if (auto w = std::unique_ptr<juce::AudioFormatWriter> (wav.createWriterFor (os.get(), 48000.0, 1, 24, {}, 0)))
        {
            os.release();
            juce::AudioBuffer<float> b (1, (int) (48000 * seconds));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.25f * std::sin (6.2831853f * 440.0f * (float) i / 48000.0f));
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        return f;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // ---- tool letters ----
        const auto names = tonkori::ui::toolNames();
        const auto letters = tonkori::ui::toolLetters();
        bool first = names.size() == letters.length();
        for (int i = 0; i < names.size() && first; ++i) first = names[i].toUpperCase()[0] == letters[i];
        check (first, "Each tool's letter is the first letter of its name (" + names.joinIntoString (", ") + ": " + letters + ")");
        bool unique = true;
        for (int i = 0; i < letters.length(); ++i) unique = unique && letters.lastIndexOfChar (letters[i]) == i;
        check (unique && names[5] == "Cut" && names[6] == "Audition", "No two tools share a letter: Split is Cut, Scrub is Audition (the owner's choice, 13 Dec)");

        int unknown = 0;
        auto table = commandTable (unknown);
        check (table.size() > 300, "The command table is read (" + juce::String ((int) table.size()) + " commands)");
        check (unknown == 0, "Every key in the command table is understood by this check (" + juce::String (unknown) + " not)");

        const char* toolCommands[] = { "Smart Tool", "Range Tool", "Grab Tool", "Trim Tool", "Fade Tool", "Cut Tool", "Audition Tool" };
        for (int p = 0; p < 4; ++p)
        {
            const auto profile = (kk::Profile) p;
            std::map<juce::String, juce::StringArray> byKey;
            for (auto& r : table)
                for (auto& k : kk::keysFor (profile, r.name, r.keys))
                    byKey[k.getTextDescription().toLowerCase()].addIfNotAlreadyThere (r.name);
            juce::StringArray clashes;
            for (auto& [k, cmds] : byKey)
            {
               #if ! JUCE_MAC
                if (k.contains ("ctrl")) continue;      // off the Mac, Command and Control are one key: the Mac run checks these
               #endif
                if (cmds.size() > 1) clashes.add (k + ": " + cmds.joinIntoString (" / "));
            }
            check (clashes.isEmpty(), "No two commands share a key in the " + kk::profileNames()[p] + " set" + (clashes.isEmpty() ? juce::String() : " (" + clashes.joinIntoString ("; ") + ")"));

            if (profile == kk::Profile::ableton)
                for (int i = 0; i < 7; ++i)
                {
                    bool has = false;
                    for (auto& r : table)
                        if (r.name == toolCommands[i])
                            for (auto& k : kk::keysFor (profile, r.name, r.keys))
                                has = has || (k.getModifiers().getRawFlags() == 0 && juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode()) == letters[i]);
                    check (has, juce::String (toolCommands[i]) + " is on " + juce::String::charToString (letters[i]) + " in the default set");
                }
        }

        // ---- many clips at once ----
        {
            auto f = dir.getChildFile ("multiedit.tracktionedit");
            f.deleteFile();
            auto edit = te::createEmptyEdit (engine, f);
            edit->ensureNumberOfAudioTracks (3);
            auto tr = te::getAudioTracks (*edit);
            auto wav = tone (dir, 8.0);
            juce::Array<te::Clip*> clips;
            for (int i = 0; i < 3; ++i)
            {
                // each starts 1 s into its file, so there is room to trim back
                auto c = tr[i]->insertWaveClip ("c" + juce::String (i), wav, { { at (2.0 + i * 0.25), at (5.0 + i * 0.25) }, te::TimeDuration::fromSeconds (1.0) }, false);
                clips.add (c.get());
            }
            auto& um = edit->getUndoManager();

            check (me::targets (*clips[1], clips).size() == 3 && me::targets (*clips[1], clips).getFirst() == clips[1], "A trim on one of three selected clips acts on all three, led by the one grabbed");
            check (me::targets (*clips[1], { clips[0], clips[2] }).size() == 1, "A trim on a clip outside the selection acts on that clip alone");

            um.beginNewTransaction ("Trim");
            auto o = me::capture (clips);
            me::trimStart (o, te::TimeDuration::fromSeconds (0.5));
            bool moved = true;
            for (int i = 0; i < 3; ++i) moved = moved && std::abs (clips[i]->getPosition().getStart().inSeconds() - (2.5 + i * 0.25)) < 1e-6;
            check (moved, "Trimming the start of three clips moves all three starts by the same 0.5 s");
            me::trimStart (o, te::TimeDuration::fromSeconds (-1.5));
            bool limited = true;
            for (int i = 0; i < 3; ++i) limited = limited && std::abs (clips[i]->getPosition().getStart().inSeconds() - (1.0 + i * 0.25)) < 1e-6;
            check (limited, "Trimming back past the start of their audio: each stops where its own audio begins");
            me::trimEnd (o, te::TimeDuration::fromSeconds (-1.0));
            bool ends = true;
            for (int i = 0; i < 3; ++i) ends = ends && std::abs (clips[i]->getPosition().getEnd().inSeconds() - (4.0 + i * 0.25)) < 1e-6;
            check (ends, "Trimming the end of three clips moves all three ends by the same amount");
            um.undo();
            bool back = true;
            for (int i = 0; i < 3; ++i) back = back && std::abs (clips[i]->getPosition().getStart().inSeconds() - (2.0 + i * 0.25)) < 1e-6
                                                    && std::abs (clips[i]->getPosition().getEnd().inSeconds() - (5.0 + i * 0.25)) < 1e-6;
            check (back, "One Undo takes the trim back on all three");

            um.beginNewTransaction ("Fade");
            o = me::capture (clips);
            me::fadeLength (o, true, te::TimeDuration::fromSeconds (0.4), tonkori::FadeSpec());
            bool faded = true;
            for (auto* c : clips) faded = faded && std::abs (dynamic_cast<te::AudioClipBase*> (c)->getFadeIn().inSeconds() - 0.4) < 1e-6;
            check (faded, "A fade dragged on one of three selected clips: all three get the same 0.4 s fade-in");
            auto shape = tonkori::fades::getSpec (*dynamic_cast<te::AudioClipBase*> (clips[0]), true);
            shape.shape = tonkori::FadeSpec::Shape::sCurve;
            me::fadeShape (o, true, shape);
            bool shaped = true;
            for (auto* c : clips) shaped = shaped && tonkori::fades::getSpec (*dynamic_cast<te::AudioClipBase*> (c), true).shape == tonkori::FadeSpec::Shape::sCurve;
            check (shaped, "Option-dragging the fade shapes all three the same");
            um.undo();
            check (dynamic_cast<te::AudioClipBase*> (clips[2])->getFadeIn().inSeconds() < 1e-6, "One Undo takes the fades back");

            um.beginNewTransaction ("Split");
            auto made = me::cut (*edit, clips, at (3.0), &um);
            int count = 0;
            for (auto* t : tr) count += t->getClips().size();
            check (count == 6 && made.size() >= 3, "The Cut tool on one of three selected clips cuts all three at that point (" + juce::String (count) + " clips)");
            um.undo();
            count = 0;
            for (auto* t : tr) count += t->getClips().size();
            check (count == 3, "One Undo puts the three back whole");
        }
    }
}
