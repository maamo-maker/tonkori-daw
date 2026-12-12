// Included by EngineSelfTest.cpp. Build 57 (main line): factory presets as data (group 115). Written before the code.
// Every file in resources/presets is checked here, so a lane's new presets are checked the moment they land:
// the file parses; each preset is named by the guide (docs/PRESETS.md), has a category, a description and a basis;
// its values are the plug-in's own parameters, within their ranges; no two presets are the same settings; and each
// one plays a reference programme with nothing non-finite and no runaway gain. Then the loaded preset is remembered,
// "modified" shows when a setting moves, previous and next step through them, and your own presets save, rename and
// delete.

namespace presetlibrarytest
{
    namespace fx = tonkori::fx;

    /** A reference programme: kick-like and snare-like hits, a bass line, a held chord and noise, 4 s at 48 kHz, peaking
        near -6 dBFS. */
    inline juce::AudioBuffer<float> programme (double rate)
    {
        const int n = (int) (rate * 4.0);
        juce::AudioBuffer<float> b (2, n);
        b.clear();
        juce::Random r (57);
        const double pi2 = juce::MathConstants<double>::twoPi;
        for (int i = 0; i < n; ++i)
        {
            const double t = i / rate, beat = std::fmod (t, 0.5);
            double v = 0.0;
            v += 0.5 * std::exp (-beat * 30.0) * std::sin (pi2 * (50.0 + 80.0 * std::exp (-beat * 40.0)) * beat);          // kick
            const double off = std::fmod (t + 0.25, 0.5);
            v += 0.25 * std::exp (-off * 25.0) * (r.nextFloat() * 2.0f - 1.0f);                                                 // snare
            v += 0.15 * std::sin (pi2 * (t < 2.0 ? 55.0 : 73.4) * t);                                                            // bass
            v += 0.05 * (std::sin (pi2 * 261.6 * t) + std::sin (pi2 * 329.6 * t) + std::sin (pi2 * 392.0 * t));                  // chord
            v += 0.01 * (r.nextFloat() * 2.0f - 1.0f);                                                                           // air
            b.setSample (0, i, (float) v);
            b.setSample (1, i, (float) (v * 0.9 + 0.02 * std::sin (pi2 * 523.3 * t)));
        }
        return b;
    }

    inline juce::AudioBuffer<float> play (fx::Processor& p, const juce::AudioBuffer<float>& in, double rate, int block = 512)
    {
        const int ch = in.getNumChannels(), n = in.getNumSamples();
        p.setRateAndBufferSizeDetails (rate, block);
        p.prepareToPlay (rate, block);
        juce::AudioBuffer<float> out (ch, n);
        juce::AudioBuffer<float> io (juce::jmax (ch, juce::jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels())), block);
        juce::MidiBuffer midi;
        for (int s = 0; s < n; s += block)
        {
            const int len = juce::jmin (block, n - s);
            juce::AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), len);
            view.clear();
            for (int c = 0; c < ch; ++c) view.copyFrom (c, 0, in, c, s, len);
            p.processBlock (view, midi);
            for (int c = 0; c < ch; ++c) out.copyFrom (c, s, view, c, 0, len);
        }
        p.releaseResources();
        return out;
    }

    /** The naming guide's rules (docs/PRESETS.md): the reason a name breaks them, or empty. */
    inline juce::String nameProblem (const juce::String& name)
    {
        if (name.isEmpty()) return "empty";
        if (name.length() > 28) return "longer than 28 characters";
        if (name != name.trim() || name.contains ("  ")) return "extra spaces";
        static const juce::StringArray small { "a", "an", "and", "the", "of", "on", "in", "to", "for", "at", "by", "with", "from", "or", "vs", "not" };
        static const juce::StringArray units { "dB", "dBFS", "dBTP", "dBu", "kHz", "Hz", "ms", "s", "fps", "x", "m", "cm", "mm", "ft" };
        juce::StringArray words;
        words.addTokens (name, " ", "");
        for (int i = 0; i < words.size(); ++i)
        {
            const auto w = words[i];
            const auto c = w[0];
            if (juce::CharacterFunctions::isLowerCase (c) && ! (i > 0 && small.contains (w)) && ! units.contains (w))
                return "\"" + w + "\" is not in Title Case";
        }
        // no people, brands, model numbers or console names; no hype
        static const juce::StringArray banned { "Pro", "Ultimate", "Magic", "Secret", "Legendary", "Famous",
                                                "SSL", "Neve", "API", "Fairchild", "Pultec", "LA-2A", "LA2A", "1176", "Lexicon", "Bricasti", "EMT",
                                                "Abbey", "Waves", "UAD", "Universal", "iZotope", "Ozone", "Neutron", "Nectar", "FabFilter", "Avid",
                                                "Eventide", "TC", "Manley", "Tube-Tech", "Teletronix", "Urei", "Shadow", "Dangerous", "Sontec",
                                                "Lord-Alge", "CLA", "Calbi", "Brauer", "Katz", "Massenburg", "Scheps", "Puig", "Swedien", "Ludwig",
                                                "Grundman", "Wyner", "Serban", "Ghenea", "Albini", "Lillywhite", "Spector", "Martin", "Emerick",
                                                "Dolby", "Atmos", "THX", "Netflix", "Spotify", "Apple", "YouTube", "Amazon", "Tidal", "Sony",
                                                "Pyramix", "Merging", "Altiverb", "Valhalla", "Soundtoys", "Roland", "Yamaha", "Korg", "Moog" };
        for (auto& w : words) if (banned.contains (w.removeCharacters (",.:;"))) return "\"" + w + "\" names a person, a brand or a model, or is hype";
        return {};
    }

    inline void tests (const juce::File& dir)
    {
        juce::ignoreUnused (dir);
        const double rate = 48000.0;

        // 1. every file parses
        const auto problems = fx::presetFileProblems();
        check (problems.isEmpty(), "Presets: every file in resources/presets parses (" + juce::String (fx::presetFileIds().size()) + " files)"
                                       + (problems.isEmpty() ? juce::String() : ": " + problems.joinIntoString ("; ")));

        // 2. every file is a plug-in's
        juce::StringArray ids;
        for (auto& e : fx::catalogue()) ids.add (e.info.id);
        juce::StringArray strays;
        for (auto& id : fx::presetFileIds()) if (! ids.contains (id)) strays.add (id);
        check (strays.isEmpty(), "Presets: every file names a built-in plug-in" + (strays.isEmpty() ? juce::String() : " (not one: " + strays.joinIntoString (", ") + ")"));

        // 3. each plug-in's presets: names, categories, descriptions, values, distinct settings, and how they play
        const auto prog = programme (rate);
        const float inPeak = prog.getMagnitude (0, prog.getNumSamples());
        int total = 0, plugins = 0;
        juce::StringArray nameErrors, fieldErrors, valueErrors, sameErrors, playErrors, counts;
        for (auto& e : fx::catalogue())
        {
            auto p = e.create();
            auto presets = p->factoryPresets();
            if (presets.empty()) { counts.add (e.info.id + " 0"); continue; }
            ++plugins;
            total += (int) presets.size();
            counts.add (e.info.id + " " + juce::String ((int) presets.size()));
            juce::StringArray seen;
            std::vector<std::map<juce::String, float>> settings;
            for (auto& pr : presets)
            {
                const auto where = e.info.id + " \"" + pr.name + "\"";
                if (auto why = nameProblem (pr.name); why.isNotEmpty()) nameErrors.add (where + ": " + why);
                if (seen.contains (pr.name)) nameErrors.add (where + ": twice");
                seen.add (pr.name);
                if (! fx::presetCategories().contains (pr.category)) fieldErrors.add (where + ": category \"" + pr.category + "\"");
                if (pr.description.isEmpty() || pr.description.length() > 140) fieldErrors.add (where + ": description " + (pr.description.isEmpty() ? "missing" : "over 140 characters"));
                if (pr.basis.isEmpty()) fieldErrors.add (where + ": no basis");
                for (auto& kv : pr.values)
                {
                    auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p->apvts.getParameter (kv.first));
                    if (rp == nullptr) { valueErrors.add (where + ": no parameter \"" + kv.first + "\""); continue; }
                    const auto range = rp->getNormalisableRange();
                    if (kv.second < range.start - 1.0e-4f * std::abs (range.start) - 1.0e-6f || kv.second > range.end + 1.0e-4f * std::abs (range.end) + 1.0e-6f)
                        valueErrors.add (where + ": " + kv.first + " = " + juce::String (kv.second) + " outside " + juce::String (range.start) + " to " + juce::String (range.end));
                }
                for (size_t k = 0; k < settings.size(); ++k)
                    if (settings[k] == pr.values) sameErrors.add (where + ": the same settings as \"" + presets[k].name + "\"");
                settings.push_back (pr.values);

                // how it plays: finite, and no runaway gain (generators, tests and creative tools may be louder)
                p->resetToDefaults();
                p->applyFactoryPreset (pr);
                auto out = play (*p, prog, rate);
                bool finite = true;
                for (int c = 0; c < out.getNumChannels() && finite; ++c)
                    for (int i = 0; i < out.getNumSamples(); ++i) if (! std::isfinite (out.getSample (c, i))) { finite = false; break; }
                const float outPeak = out.getMagnitude (0, out.getNumSamples());
                const bool loudAllowed = e.info.id.startsWith ("gen.") || pr.category == "Creative" || pr.category == "Test & Alignment";
                if (! finite) playErrors.add (where + ": non-finite output");
                else if (! loudAllowed && outPeak > inPeak * juce::Decibels::decibelsToGain (18.0f))
                    playErrors.add (where + ": peak " + juce::String (juce::Decibels::gainToDecibels (outPeak / inPeak), 1) + " dB above the input");
            }
        }
        check (nameErrors.isEmpty(), "Presets: every name follows the guide (Title Case, 28 characters at most, no person, brand, model or hype, none twice)"
                                         + (nameErrors.isEmpty() ? juce::String() : ": " + nameErrors.joinIntoString ("; ")));
        check (fieldErrors.isEmpty(), "Presets: every preset has a category from the list, a description of 140 characters at most, and a basis"
                                          + (fieldErrors.isEmpty() ? juce::String() : ": " + fieldErrors.joinIntoString ("; ")));
        check (valueErrors.isEmpty(), "Presets: every value is one of its plug-in's parameters, within its range"
                                          + (valueErrors.isEmpty() ? juce::String() : ": " + valueErrors.joinIntoString ("; ")));
        check (sameErrors.isEmpty(), "Presets: no two presets of a plug-in are the same settings" + (sameErrors.isEmpty() ? juce::String() : ": " + sameErrors.joinIntoString ("; ")));
        check (playErrors.isEmpty(), "Presets: every preset plays 4 s of a reference programme, finite, within 18 dB of the input's peak (generators, tests and creative ones aside)"
                                         + (playErrors.isEmpty() ? juce::String() : ": " + playErrors.joinIntoString ("; ")));
        std::cout << "        " << total << " factory presets on " << plugins << " plug-ins: " << counts.joinIntoString (", ") << std::endl;

        // 4. former names still find their preset (templates and saved work use them)
        {
            auto comp = fx::catalogue();
            bool found = false;
            for (auto& e : comp)
                if (e.info.id == "dyn.compressor")
                    for (auto& pr : e.create()->factoryPresets())
                        if (pr.answersTo ("Mix bus: 2 dB of glue") && pr.name == "Glue the Bus 2 dB") found = true;
            check (found, "Presets: a preset answers to its former name (\"Mix bus: 2 dB of glue\" is \"Glue the Bus 2 dB\")");

            // every session template's insert finds the preset it names
            juce::StringArray missing;
            int named = 0;
            auto look = [&] (const tonkori::templates::Insert& in)
            {
                if (in.preset == nullptr) return;
                ++named;
                auto p = fx::create (in.id);
                bool ok = false;
                if (p != nullptr) for (auto& pr : p->factoryPresets()) if (pr.answersTo (in.preset)) ok = true;
                if (! ok) missing.addIfNotAlreadyThere (juce::String (in.id) + " \"" + in.preset + "\"");
            };
            for (auto& t : tonkori::templates::all())
            {
                for (auto& b : t.buses) for (auto& in : b.inserts) look (in);
                for (auto& tr : t.tracks) for (auto& in : tr.inserts) look (in);
                for (auto& in : t.master) look (in);
            }
            check (named > 0 && missing.isEmpty(), "Presets: every session template's processor finds the preset it names (" + juce::String (named) + ")"
                                                       + (missing.isEmpty() ? juce::String() : ": " + missing.joinIntoString ("; ")));
        }

        // 5. the loaded preset is remembered, "modified" shows when a setting moves, previous and next step through them
        for (auto& e : fx::catalogue())
        {
            if (e.info.id != "fx.reverb") continue;
            auto p = e.create();
            auto presets = p->factoryPresets();
            if (presets.size() < 3) { check (false, "Presets: Reverb has fewer than three presets"); break; }
            p->applyFactoryPreset (presets[1]);
            const bool named = p->currentPresetName() == presets[1].name && ! p->currentPresetModified();
            auto* any = dynamic_cast<juce::RangedAudioParameter*> (p->apvts.getParameter ("mix"));
            if (any != nullptr) any->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, any->getValue() + 0.2f));
            const bool modified = p->currentPresetModified();
            p->stepPreset (+1);
            const bool next = p->currentPresetName() == presets[2].name && ! p->currentPresetModified();
            p->stepPreset (-1);
            p->stepPreset (-1);
            const bool previous = p->currentPresetName() == presets[0].name;
            p->stepPreset (-1);
            const auto wrapped = p->currentPresetName();
            juce::MemoryBlock state;
            p->getStateInformation (state);
            auto again = e.create();
            again->setStateInformation (state.getData(), (int) state.getSize());
            const bool kept = again->currentPresetName() == wrapped && ! again->currentPresetModified();
            check (named && modified && next && previous && wrapped.isNotEmpty() && kept,
                   "Presets: the loaded preset is named; a moved setting marks it modified; next and previous step through, wrapping round; the session keeps the name (\""
                       + wrapped + "\")");

            // yours: save with a description, it is listed after the factory set; rename; delete
            const auto folder = p->userPresetFolder();
            folder.deleteRecursively();
            p->applyFactoryPreset (presets[0]);
            const bool saved = p->saveUserPreset ("Test Room Mine", "a test of saving");
            auto entries = p->allPresetEntries();
            const bool listed = ! entries.empty() && ! entries.back().factory && entries.back().name == "Test Room Mine" && entries.back().description == "a test of saving";
            const bool renamed = p->renameUserPreset (p->userPresetFile ("Test Room Mine"), "Test Room Renamed") && p->userPresetFile ("Test Room Renamed").existsAsFile()
                                 && ! p->userPresetFile ("Test Room Mine").exists() && p->currentPresetName() == "Test Room Renamed";
            const bool loaded = p->loadUserPreset (p->userPresetFile ("Test Room Renamed")) && p->currentPresetName() == "Test Room Renamed";
            const bool deleted = p->deleteUserPreset (p->userPresetFile ("Test Room Renamed")) && p->userPresetFiles().isEmpty();
            check (saved && listed && renamed && loaded && deleted, "Presets: yours save with a line about them, are listed after the factory set, rename and delete");
            folder.deleteRecursively();
        }
    }
}
