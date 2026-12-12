// Included by EngineSelfTest.cpp after PresetLibraryTests.inc. Build 57 (main line): what the mastering, delivery,
// meter and generator presets say they do, measured (group 119). Written before the presets.
// - Bus Strip: driven 12 dB over, the output stays under the preset's ceiling (true peak where it says so).
// - Loudness Check: the figures in a delivery preset's name are the standard's it selects (or its custom target).
// - Tone and Generator: a named level and frequency are what comes out; an LTC preset runs at the rate it names.
// - Redither: the output sits on the grid of the word length named.
// - Master Shaper: the mono check leaves no sides.
// - Factory chains: about 50, named by the guide, every preset found; added to a track in order before the fader.

namespace presetmaintest
{
    namespace fx = tonkori::fx;
    using presetlibrarytest::programme;
    using presetlibrarytest::play;

    /** Numbers in a name with the word after them ("-14 LUFS", "1 kHz", "16-Bit"): {number, unit}. */
    inline std::vector<std::pair<double, juce::String>> figures (const juce::String& name)
    {
        std::vector<std::pair<double, juce::String>> out;
        juce::StringArray w;
        w.addTokens (name.replace (",", " ").replace ("-Bit", " Bit"), " ", "");
        for (int i = 0; i < w.size(); ++i)
        {
            const auto t = w[i];
            if (t.isEmpty() || ! (juce::CharacterFunctions::isDigit (t[0]) || (t[0] == '-' && t.length() > 1 && juce::CharacterFunctions::isDigit (t[1]))))
                continue;
            if (t.containsChar (':')) { out.push_back ({ t.upToFirstOccurrenceOf (":", false, false).getDoubleValue(), "clock" }); continue; }
            out.push_back ({ t.getDoubleValue(), i + 1 < w.size() ? w[i + 1] : juce::String() });
        }
        return out;
    }

    inline float value (fx::Processor& p, const char* id)
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id));
        return rp == nullptr ? 0.0f : rp->convertFrom0to1 (rp->getValue());
    }

    inline juce::String text (fx::Processor& p, const char* id)
    {
        auto* rp = p.apvts.getParameter (id);
        return rp == nullptr ? juce::String() : rp->getCurrentValueAsText();
    }

    /** Frequency from upward zero crossings over the second half of a buffer's loudest channel. */
    inline double frequency (const juce::AudioBuffer<float>& b, double rate, int& channel)
    {
        channel = 0;
        for (int c = 1; c < b.getNumChannels(); ++c)
            if (b.getMagnitude (c, 0, b.getNumSamples()) > b.getMagnitude (channel, 0, b.getNumSamples())) channel = c;
        const auto* d = b.getReadPointer (channel);
        const int start = b.getNumSamples() / 2;
        int first = -1, last = -1, count = 0;
        double firstAt = 0, lastAt = 0;
        for (int i = start + 1; i < b.getNumSamples(); ++i)
            if (d[i - 1] < 0.0f && d[i] >= 0.0f)
            {
                const double at = (i - 1) + d[i - 1] / (double) (d[i - 1] - d[i]);
                if (first < 0) { first = i; firstAt = at; } else ++count;
                last = i; lastAt = at;
            }
        juce::ignoreUnused (last);
        return count > 0 ? count * rate / (lastAt - firstAt) : 0.0;
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto catalogue = [] (const char* id) { return fx::create (id); };

        // 1. Bus Strip ceilings, driven 12 dB over
        {
            auto p = catalogue ("strip.bus");
            auto hot = programme (rate);
            hot.applyGain (juce::Decibels::decibelsToGain (12.0f));
            juce::StringArray over;
            int measured = 0;
            for (auto& pr : p->factoryPresets())
            {
                p->resetToDefaults();
                p->applyFactoryPreset (pr);
                if (value (*p, "l.on") < 0.5f) continue;
                const float ceiling = value (*p, "l.thr");
                const bool tp = value (*p, "l.tp") > 0.5f;
                auto out = play (*p, hot, rate);
                const double peak = tp ? tonkori::loudness::analyse (out, rate).truePeakDb
                                       : juce::Decibels::gainToDecibels (out.getMagnitude (0, out.getNumSamples()), -200.0f);
                ++measured;
                if (peak > ceiling + (tp ? 0.1 : 0.05))
                    over.add ("\"" + pr.name + "\" " + juce::String (peak, 2) + (tp ? " dBTP" : " dBFS") + " over " + juce::String (ceiling, 1));
                // a ceiling in the name is the one set
                for (auto& f : figures (pr.name))
                    if ((f.second == "dBTP" || f.second == "dBFS") && std::abs (f.first - ceiling) > 0.05)
                        over.add ("\"" + pr.name + "\" names " + juce::String (f.first) + " but sets " + juce::String (ceiling));
            }
            check (measured >= 20 && over.isEmpty(), "Presets, mastering: every Bus Strip preset driven 12 dB over stays under its ceiling, true peak where it says so ("
                                                       + juce::String (measured) + ")" + (over.isEmpty() ? juce::String() : ": " + over.joinIntoString ("; ")));
        }

        // 2. Loudness Check: the figures in the name are the selected standard's, or the custom target's
        {
            auto p = catalogue ("meter.loudness");
            juce::StringArray wrong;
            int named = 0;
            for (auto& pr : p->factoryPresets())
            {
                p->resetToDefaults();
                p->applyFactoryPreset (pr);
                const auto standard = text (*p, "standard");
                for (auto& f : figures (pr.name))
                {
                    if (f.second != "LUFS" && f.second != "LKFS" && f.second != "dBTP" && f.second.isNotEmpty() && ! f.second.startsWith ("S")) continue;
                    ++named;
                    const auto n = juce::String (juce::roundToInt (f.first));
                    bool ok;
                    if (standard.startsWith ("Custom"))
                        ok = std::abs (f.first - (f.second == "dBTP" ? value (*p, "maxTp") : value (*p, "target"))) < 0.05;
                    else
                        ok = standard.contains ("(" + n) || standard.contains (n + " ") || standard.contains (n + ",") || standard.contains (n + ")");
                    if (! ok) wrong.add ("\"" + pr.name + "\" selects " + standard);
                }
            }
            check (named >= 8 && wrong.isEmpty(), "Presets, delivery: each Loudness Check preset's figures are its standard's (" + juce::String (named) + ")"
                                                      + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        }

        // 3. Tone and Generator: level and frequency as named and as set; LTC at the rate named
        {
            juce::StringArray wrong;
            int measured = 0;
            juce::AudioBuffer<float> silence (2, (int) rate);
            silence.clear();
            for (auto id : { "gen.tone", "gen.function" })
            {
                auto p = catalogue (id);
                for (auto& pr : p->factoryPresets())
                {
                    p->resetToDefaults();
                    p->applyFactoryPreset (pr);
                    const bool tone = juce::String (id) == "gen.tone";
                    const int wave = tone ? 0 : (int) value (*p, "wave");
                    for (auto& f : figures (pr.name))
                    {
                        if (f.second == "kHz" && std::abs (f.first * 1000.0 - value (*p, "freq")) > 0.5) wrong.add ("\"" + pr.name + "\" frequency " + juce::String (value (*p, "freq")));
                        if (f.second == "Hz" && pr.name.indexOf ("Hz-") < 0 && std::abs (f.first - value (*p, "freq")) > 0.5) wrong.add ("\"" + pr.name + "\" frequency " + juce::String (value (*p, "freq")));
                        if (f.second == "dBFS" && std::abs (f.first - value (*p, "level")) > 0.05) wrong.add ("\"" + pr.name + "\" level " + juce::String (value (*p, "level")));
                        if (f.second == "fps")
                        {
                            const auto rateText = text (*p, "fps");
                            const bool drop = pr.name.contains (" DF") , nonDrop = pr.name.contains ("NDF");
                            if (! rateText.startsWith (juce::String (f.first).trimCharactersAtEnd ("0").trimCharactersAtEnd (".")) && ! rateText.startsWith (juce::String (f.first, 3)))
                                wrong.add ("\"" + pr.name + "\" runs at " + rateText);
                            if ((drop && ! rateText.contains (" drop")) || (nonDrop && ! rateText.contains ("non-drop"))) wrong.add ("\"" + pr.name + "\" runs at " + rateText);
                        }
                        if (f.second == "clock" && std::abs (f.first - value (*p, "offset")) > 0.01) wrong.add ("\"" + pr.name + "\" starts at hour " + juce::String (value (*p, "offset")));
                    }
                    // a sine, alone: its peak is the level set, its frequency the one set
                    const bool sine = (tone && value (*p, "mode") < 0.5f) || (! tone && wave == 0 && value (*p, "mode") < 0.5f);
                    if (! sine) continue;
                    ++measured;
                    auto out = play (*p, silence, rate);
                    int ch = 0;
                    const double hz = frequency (out, rate, ch);
                    const double peakDb = juce::Decibels::gainToDecibels (out.getMagnitude (ch, out.getNumSamples() / 2, out.getNumSamples() / 2), -200.0f);
                    if (std::abs (hz - value (*p, "freq")) > 0.01 * value (*p, "freq")) wrong.add ("\"" + pr.name + "\" plays " + juce::String (hz, 1) + " Hz");
                    if (std::abs (peakDb - value (*p, "level")) > 0.2) wrong.add ("\"" + pr.name + "\" plays at " + juce::String (peakDb, 2) + " dBFS");
                }
            }
            check (measured >= 10 && wrong.isEmpty(), "Presets, alignment: Tone and Generator presets play the level and frequency they name; LTC runs at the rate named ("
                                                          + juce::String (measured) + " measured)" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        }

        // 4. Redither: the output is on the named word length's grid
        {
            auto p = catalogue ("util.redither");
            auto prog = programme (rate);
            juce::StringArray wrong;
            int measured = 0;
            for (auto& pr : p->factoryPresets())
            {
                p->resetToDefaults();
                p->applyFactoryPreset (pr);
                const int bits = text (*p, "bits").getIntValue();
                for (auto& f : figures (pr.name))
                    if (f.second == "Bit" && juce::roundToInt (f.first) != bits) wrong.add ("\"" + pr.name + "\" is " + juce::String (bits) + " bit");
                auto out = play (*p, prog, rate);
                const double scale = std::pow (2.0, bits - 1);
                double worst = 0.0;
                for (int c = 0; c < out.getNumChannels(); ++c)
                    for (int i = 0; i < out.getNumSamples(); ++i)
                    {
                        const double v = out.getSample (c, i) * scale;
                        worst = juce::jmax (worst, std::abs (v - std::round (v)));
                    }
                ++measured;
                if (worst > 1.0e-3) wrong.add ("\"" + pr.name + "\" is off the " + juce::String (bits) + "-bit grid by " + juce::String (worst, 4) + " steps");
            }
            check (measured >= 8 && wrong.isEmpty(), "Presets, mastering: every Redither preset's output sits on the grid of the word length it names ("
                                                         + juce::String (measured) + ")" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        }

        // 5. Master Shaper's mono check leaves no sides
        {
            auto p = catalogue ("master.shaper");
            bool found = false, mono = false;
            for (auto& pr : p->factoryPresets())
                if (pr.name == "Mono Check")
                {
                    found = true;
                    p->resetToDefaults();
                    p->applyFactoryPreset (pr);
                    auto out = play (*p, programme (rate), rate);
                    float side = 0.0f;
                    for (int i = 0; i < out.getNumSamples(); ++i) side = juce::jmax (side, std::abs (out.getSample (0, i) - out.getSample (1, i)));
                    mono = side < 1.0e-4f * juce::jmax (1.0e-6f, out.getMagnitude (0, out.getNumSamples()));
                }
            check (found && mono, "Presets, mastering: Master Shaper's \"Mono Check\" leaves no sides");
        }

        // 6. factory chains: about 50 whole insert chains; each named by the guide, each processor's preset found; added to
        //    a track before the fader in order, each named with its preset, and taken off again in one Undo
        {
            namespace ch = tonkori::chains;
            const auto& all = ch::factoryChains();
            juce::StringArray wrong, seen;
            for (auto& c : all)
            {
                const auto where = "\"" + c.name + "\"";
                if (auto why = presetlibrarytest::nameProblem (c.name); why.isNotEmpty()) wrong.add (where + ": " + why);
                if (seen.contains (c.name)) wrong.add (where + ": twice");
                seen.add (c.name);
                if (! fx::presetCategories().contains (c.category)) wrong.add (where + ": category " + c.category);
                if (c.description.isEmpty() || c.description.length() > 140 || c.basis.isEmpty()) wrong.add (where + ": description or basis");
                if (c.inserts.empty()) wrong.add (where + ": no processors");
                for (auto& in : c.inserts)
                {
                    auto p = fx::create (in.plugin);
                    bool found = false;
                    if (p != nullptr) for (auto& pr : p->factoryPresets()) if (pr.answersTo (in.preset)) found = true;
                    if (! found) wrong.add (where + ": " + in.plugin + " \"" + in.preset + "\" not found");
                }
            }
            check (ch::problems().isEmpty() && all.size() >= 50 && wrong.isEmpty(),
                   "Factory chains: " + juce::String ((int) all.size()) + " chains (50 at least), each named by the guide, every processor's preset found"
                       + (ch::problems().isEmpty() ? juce::String() : ": " + ch::problems().joinIntoString ("; "))
                       + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        }
        {
            namespace ch = tonkori::chains;
            auto folder = dir.getChildFile ("factory-chains");
            folder.deleteRecursively();
            folder.createDirectory();
            auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Chains.tracktionedit"));
            edit->ensureNumberOfAudioTracks (1);
            auto* t = te::getAudioTracks (*edit).getFirst();
            const ch::Chain* chain = nullptr;
            for (auto& c : ch::factoryChains()) if (c.name == "Master Streaming") chain = &c;
            juce::String why;
            if (chain == nullptr || t == nullptr) why = "no \"Master Streaming\" chain or no track";
            else
            {
                const int before = t->pluginList.size();
                edit->getUndoManager().beginNewTransaction ("Add chain");
                const int added = ch::addToTrack (*t, *chain, &edit->getUndoManager());
                auto plugins = t->pluginList.getPlugins();
                int fader = -1;
                for (int i = 0; i < plugins.size(); ++i) if (dynamic_cast<te::VolumeAndPanPlugin*> (plugins[i].get()) != nullptr) { fader = i; break; }
                if (added != (int) chain->inserts.size() || t->pluginList.size() != before + added) why << added << " added; ";
                int k = 0;
                for (int i = 0; i < plugins.size() && k < (int) chain->inserts.size(); ++i)
                    if (auto* ext = dynamic_cast<te::ExternalPlugin*> (plugins[i].get()))
                        if (auto* fxp = dynamic_cast<fx::Processor*> (ext->getAudioPluginInstance()))
                        {
                            const auto& in = chain->inserts[(size_t) k];
                            if (fxp->info.id != in.plugin) why << "processor " << k << " is " << fxp->info.id << "; ";
                            if (fxp->currentPresetName().isEmpty()) why << fxp->info.id << " has no preset named; ";
                            if (fader >= 0 && i > fader) why << fxp->info.id << " after the fader; ";
                            ++k;
                        }
                if (k != (int) chain->inserts.size()) why << k << " of the chain's processors found; ";
                edit->getUndoManager().undo();
                if (t->pluginList.size() != before) why << "Undo left " << (t->pluginList.size() - before) << " behind; ";
            }
            check (why.isEmpty(), "Factory chains: \"Master Streaming\" goes onto a track before the fader, in order, each processor on its preset; one Undo takes it off"
                                      + (why.isEmpty() ? juce::String() : ": " + why));
        }

        // 7. the main line's family is there in number (docs/PRESETS.md, floors)
        {
            juce::StringArray shortOf;
            const std::pair<const char*, int> floors[] { { "master.shaper", 30 }, { "master.multiband", 30 }, { "master.exciter", 24 }, { "strip.bus", 30 },
                                                         { "util.redither", 8 }, { "gen.tone", 8 }, { "gen.function", 8 }, { "meter.loudness", 8 } };
            for (auto& f : floors)
            {
                auto p = catalogue (f.first);
                const int n = p == nullptr ? 0 : (int) p->factoryPresets().size();
                if (n < f.second) shortOf.add (juce::String (f.first) + " " + juce::String (n) + " of " + juce::String (f.second));
            }
            check (shortOf.isEmpty(), "Presets, mastering: the main line's plug-ins have at least their floor of presets" + (shortOf.isEmpty() ? juce::String() : ": " + shortOf.joinIntoString ("; ")));
        }
    }
}
