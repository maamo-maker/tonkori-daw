#pragma once

#include <JuceHeader.h>

/*  The plug-in library: what the plug-in menus, the search window and the Plug-in Manager show.

    A Mac with years of installs has the same plug-in two or three times (AU, VST3, VST2),
    Waves shells in several versions, and vendor categories that range from precise
    ("Fx|EQ") to absent. The library turns the raw scan results into one entry per plug-in:

      - AU and VST3 copies of a plug-in are merged; the preferred format is used
        (VST3 by default, since ARA editors such as Melodyne load through VST3), the other
        stays available per plug-in;
      - when several versions exist (Waves 13.0 ... 15.5), only the newest is shown;
      - Waves-style width variants ("C4 Mono", "C4 Stereo") become one entry whose
        stereo variant is used on Tonkori's stereo tracks;
      - every entry gets one clear category (EQ, Dynamics, Reverb ...), from the user's own
        choice if any, else a curated name table, else the VST3 subcategory, else the AU type;
      - favourites, hidden plug-ins, category overrides and recent use are remembered. */

namespace tonkori::plugins
{
    enum class Kind { effect, instrument, midiEffect };

    inline const juce::StringArray& effectCategories()
    {
        static const juce::StringArray c {
            "EQ", "Dynamics", "Reverb", "Delay & Echo", "Modulation", "Saturation & Colour",
            "Filter", "Pitch & Tuning", "Stereo & Space", "Channel Strip & Console", "Amp & Pedal",
            "Restoration", "Mastering", "Metering & Analysis", "Creative & Multi-FX", "Utility", "Other effects" };
        return c;
    }

    inline const juce::StringArray& instrumentCategories()
    {
        static const juce::StringArray c { "Synth", "Sampler", "Drums & Beats", "Piano & Keys", "Guitar & Strings", "Winds & Brass", "Orchestra", "Other instruments" };
        return c;
    }

    //==============================================================================
    namespace detail
    {
        inline juce::String alnum (const juce::String& s)
        {
            juce::String r;
            for (auto c : s.toLowerCase())
                if (juce::CharacterFunctions::isLetterOrDigit (c)) r << juce::String::charToString (c);
            return r;
        }

        /** "Native Instruments GmbH" and "Native Instruments" are the same vendor. */
        inline juce::String vendorKey (const juce::String& vendor)
        {
            auto v = vendor.toLowerCase().trim();
            for (auto suffix : { ", inc.", " inc.", " inc", " gmbh", " ltd.", " ltd", " llc", " corp.", " corporation", " s.a.", " ab", " as" })
                if (v.endsWith (suffix)) v = v.dropLastCharacters ((int) juce::String (suffix).length()).trim();
            const auto first = v.upToFirstOccurrenceOf (" ", false, false);
            return alnum (first.isNotEmpty() ? first : v);
        }

        /** Splits Waves-style width suffixes off a name: "C4 Stereo" -> ("C4", "Stereo"). */
        inline std::pair<juce::String, juce::String> splitVariant (const juce::String& name)
        {
            for (auto suffix : { " Mono/Stereo", " Stereo", " Mono", " (Mono)", " (Stereo)", " (m)", " (s)", " (m->s)" })
                if (name.endsWithIgnoreCase (suffix))
                    return { name.dropLastCharacters ((int) juce::String (suffix).length()).trim(),
                             juce::String (suffix).trim().removeCharacters ("()") };
            return { name, {} };
        }

        inline int compareVersions (const juce::String& a, const juce::String& b)
        {
            auto pa = juce::StringArray::fromTokens (a, ".-_ ", ""), pb = juce::StringArray::fromTokens (b, ".-_ ", "");
            for (int i = 0; i < juce::jmax (pa.size(), pb.size()); ++i)
            {
                const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
                if (x != y) return x < y ? -1 : 1;
            }
            return 0;
        }

        inline int variantRank (const juce::String& v)
        {
            if (v.isEmpty())                         return 3;
            if (v.equalsIgnoreCase ("Stereo"))       return 2;
            if (v.containsIgnoreCase ("Stereo"))     return 1;
            return 0;
        }

        struct Rule { const char* category; std::vector<const char*> words; };

        /** Name keywords, most specific first. Matched against the lower-case plug-in name. */
        inline const std::vector<Rule>& effectRules()
        {
            static const std::vector<Rule> r {
                { "Restoration",             { "de-noise", "denoise", "de-click", "declick", "de-clip", "declip", "de-crackle", "de-hum", "dehum",
                                               "de-reverb", "dereverb", "de-plosive", "breath control", "mouth de", "repair", "restor", "noise reduction", "rx 10 spectral editor" } },
                { "Metering & Analysis",     { "meter", "insight", "analy", "tonal balance", "scope", "tuner", "compview", "loudness", "correlat", "spectrum", "prism" } },
                { "Pitch & Tuning",          { "melodyne", "pitch", "alterboy", "auto-tune", "autotune", "harmoni", "vocalign", "revoice", "tune" } },
                { "Mastering",               { "maximizer", "masterdesk", "mastering", "unlimiter", "master rebalance", "stabilizer", "ozone 1", "ozone 9",
                                               "limitless", "match eq", "l1", "l2", "l3" } },
                { "Channel Strip & Console", { "console", "channel", "strip", "preamp", "neutron 4 visual", "trackcontrol", "e-channel", "studio channel", "nectar" } },
                { "Amp & Pedal",             { "amp sim", "guitar amp", "amp legends", "rock amp", "bass amp", "ampeg", "amplifier", "guitar rig", "rockrack", "bassdude", "rocker", "cabinet", "pedal", "screamer", "distorange",
                                               "blackdist", "metal2", "yellowdrive", "shredspread", "megadual", "megasingle", "bx_boom" } },
                { "Reverb",                  { "verb", "plate", "chamber", "raum", "rooms", "room", "hall", "convol", "crystalline", "rc 24", "rc 48",
                                               "pro-r", "spaceblender", "sound city", "hitsville", "space" } },
                { "Delay & Echo",            { "delay", "echo", "tap", "timeless", "replika", "driftmaker", "comeback kid" } },
                { "Dynamics",                { "compress", "comp", "limit", "gate", "expander", "de-ess", "deess", "pro-ds", "trackds", "1176", "1178",
                                               "la-2a", "2a", "fairchild", "distressor", "vari", "mu", "opto", "glue", "kotelnikov", "molotok", "transient",
                                               "leveling", "vsc-2", "vc 76", "vc 160", "supercharger", "dynamics", "aggressor", "iron", "shadow hills",
                                               "multi-max", "max warm", "polymax", "160", "76", "pro-c", "pro-l", "pro-mb", "pro-g", "essence", "ihny", "mcl",
                                               "c1", "c4", "c6", "h-comp", "r-comp", "rcomp", "r-vox", "rvox", "mv2", "cla-76", "cla-2a", "cla-3a",
                                               "puigchild", "kramer pie", "dbx", "api 2500", "rcompressor" } },
                { "EQ",                      { "eq", "pultec", "passive", "gullfoss", "nova", "sieq", "clarity", "w495", "hlf-3c", "meq-5", "eqp",
                                               "pulsetec", "enhanced", "smooth operator", "refinement", "panEQ", "bx_digital", "bx_hybrid", "niveau", "pro-q", "equal", "equick",
                                               "equilibrium", "expurgate", "slickeq", "smarteq", "neq", "pulsar massive", "sculptor", "puigtec", "q10", "f6", "renaissance eq" } },
                { "Filter",                  { "filter", "freak", "volcano", "simplon", "sweep", "subfilter" } },
                { "Modulation",              { "chorus", "phaser", "phase", "flang", "tremol", "vibrato", "panman", "microshift", "phasis", "rotary",
                                               "ensemble", "bluechorus", "mod" } },
                { "Saturation & Colour",     { "satur", "tape", "decapitator", "radiator", "drive", "distort", "crush", "bit", "lofi", "lo-fi", "vhs",
                                               "saturn", "magnetic", "tube", "warmer", "heritage", "hg-2", "valve", "kraftur", "devil-loc", "vsm-3",
                                               "vss-2", "studer", "ampex", "a800", "atr-102", "610", "enhancer", "exciter", "clipper", "sweet spot",
                                               "golden 58", "retro", "fuel", "taip" } },
                { "Stereo & Space",          { "imager", "stereo", "width", "wider", "double ms", "panner", "binaural", "surround", "atmos", "expanse",
                                               "spaced out", "rooms" } },
                { "Creative & Multi-FX",     { "effectrack", "crystallizer", "dualism", "verv", "abjf", "transit",
                                               "pitchfunk", "cymatics", "fx strip", "topline" } },
                { "Utility",                 { "utility", "gain", "trim", "relay", "connect", "monitor", "bx_solo", "test", "oscillator", "rx 10 monitor" } },
            };
            return r;
        }

        inline const std::vector<Rule>& instrumentRules()
        {
            static const std::vector<Rule> r {
                { "Drums & Beats",     { "drum", "battery", "maschine", "beat", "kit", "perc" } },
                { "Piano & Keys",      { "piano", "keys", "organ", "rhodes", "wurli", "clav" } },
                { "Orchestra",         { "orchestra", "symphon", "philharmon" } },
                { "Winds & Brass",     { "woodwind", "flute", "piccolo", "oboe", "cor anglais", "english horn", "french horn", "clarinet", "bassoon", "saxophone", "sax", "trumpet", "trombone", "tuba", "brass" } },
                { "Guitar & Strings",  { "strum", "guitar", "string", "bass" } },
                { "Sampler",           { "kontakt", "sampler", "decentsampler", "labs", "splice", "komplete kontrol", "vaults" } },
                { "Synth",             { "synth", "serum", "massive", "fm8", "absynth", "tal-u-no", "analog lab", "reaktor", "initial analog", "atoms",
                                         "pigments", "diva", "omnisphere", "juno" } },
            };
            return r;
        }

        /** "AUNBandEQ" -> "AUN Band EQ", "TapeEcho" -> "Tape Echo": word boundaries for short keywords. */
        inline juce::String splitCamel (const juce::String& s)
        {
            juce::String r;
            for (int i = 0; i < s.length(); ++i)
            {
                const auto c = s[i];
                if (i > 0 && juce::CharacterFunctions::isUpperCase (c)
                     && (juce::CharacterFunctions::isLowerCase (s[i - 1])
                          || (i + 1 < s.length() && juce::CharacterFunctions::isLowerCase (s[i + 1]) && juce::CharacterFunctions::isUpperCase (s[i - 1]))))
                    r << " ";
                r << juce::String::charToString (c);
            }
            return r;
        }

        inline juce::String matchRules (const juce::String& name, const std::vector<Rule>& rules)
        {
            const auto n = " " + name.toLowerCase() + " " + splitCamel (name).toLowerCase() + " ";
            for (auto& rule : rules)
                for (auto w : rule.words)
                {
                    const juce::String word (w);
                    if (word.length() <= 3)
                    {
                        // short words ("eq", "mu", "2a", "76") must stand alone
                        int i = n.indexOf (word.toLowerCase());
                        while (i >= 0)
                        {
                            const auto before = n[i - 1], after = n[i + word.length()];
                            if (! juce::CharacterFunctions::isLetter (before) && ! juce::CharacterFunctions::isLetter (after))
                                return rule.category;
                            i = n.indexOf (i + 1, word.toLowerCase());
                        }
                    }
                    else if (n.contains (word.toLowerCase()))
                        return rule.category;
                }
            return {};
        }

        inline juce::String fromVst3Subcategory (const juce::String& cat, bool instrument)
        {
            const auto c = cat.toLowerCase();
            if (instrument)
            {
                if (c.contains ("drum"))                          return "Drums & Beats";
                if (c.contains ("piano"))                         return "Piano & Keys";
                if (c.contains ("sampler"))                       return "Sampler";
                if (c.contains ("synth"))                         return "Synth";
                return {};
            }
            struct Map { const char* key; const char* category; };
            static const Map map[] = {
                { "restoration", "Restoration" }, { "analyzer", "Metering & Analysis" }, { "mastering", "Mastering" },
                { "pitch", "Pitch & Tuning" }, { "reverb", "Reverb" }, { "delay", "Delay & Echo" }, { "eq", "EQ" },
                { "dynamics", "Dynamics" }, { "distortion", "Saturation & Colour" }, { "filter", "Filter" },
                { "modulation", "Modulation" }, { "spatial", "Stereo & Space" }, { "surround", "Stereo & Space" },
                { "tools", "Utility" }, { "network", "Utility" }, { "generator", "Utility" },
            };
            const auto parts = juce::StringArray::fromTokens (c, "|", "");
            for (auto& m : map)
                for (auto& p : parts)
                    if (p.trim() == m.key) return m.category;
            return {};
        }
    }

    /** One clear category for a plug-in. */
    inline juce::String inferCategory (const juce::String& name, const juce::String& vendorCategory, bool instrument)
    {
        if (instrument)
        {
            auto c = detail::matchRules (name, detail::instrumentRules());
            if (c.isEmpty()) c = detail::fromVst3Subcategory (vendorCategory, true);
            return c.isNotEmpty() ? c : "Other instruments";
        }
        auto c = detail::matchRules (name, detail::effectRules());
        if (c.isEmpty()) c = detail::fromVst3Subcategory (vendorCategory, false);
        return c.isNotEmpty() ? c : "Other effects";
    }

    //==============================================================================
    struct Entry
    {
        juce::String key;              // stable identity: vendor + name
        juce::String name, vendor, category, vendorCategory;
        Kind kind = Kind::effect;
        juce::PluginDescription preferred;                  // the description that gets inserted
        juce::Array<juce::PluginDescription> alternatives;  // other formats / widths, newest version each
        juce::StringArray formats;                          // "AU", "VST3"
        juce::String version;
        bool favourite = false, hidden = false, categoryIsUser = false;
        int uses = 0;

        juce::String formatsText() const    { return formats.joinIntoString (" + "); }
        juce::String display() const        { return name + "  -  " + vendor; }
    };

    inline juce::String shortFormat (const juce::String& f)
    {
        if (f == "AudioUnit") return "AU";
        return f;
    }

    //==============================================================================
    /** User choices that survive rescans. */
    struct Prefs
    {
        juce::String preferredFormat = "VST3";              // "VST3" or "AudioUnit"
        std::map<juce::String, juce::String> category;      // key -> category
        std::map<juce::String, juce::String> format;        // key -> forced format
        std::set<juce::String> favourites, hidden;
        std::map<juce::String, int> uses;
        juce::StringArray recent;                           // most recent first

        std::unique_ptr<juce::XmlElement> toXml() const
        {
            auto x = std::make_unique<juce::XmlElement> ("TKPLUGINLIB");
            x->setAttribute ("preferredFormat", preferredFormat);
            x->setAttribute ("recent", recent.joinIntoString ("\n"));
            std::set<juce::String> keys (favourites.begin(), favourites.end());
            keys.insert (hidden.begin(), hidden.end());
            for (auto& [k, v] : category) keys.insert (k);
            for (auto& [k, v] : format)   keys.insert (k);
            for (auto& [k, v] : uses)     keys.insert (k);
            for (auto& k : keys)
            {
                auto* e = x->createNewChildElement ("P");
                e->setAttribute ("key", k);
                if (favourites.count (k)) e->setAttribute ("fav", 1);
                if (hidden.count (k))     e->setAttribute ("hidden", 1);
                if (auto it = category.find (k); it != category.end()) e->setAttribute ("cat", it->second);
                if (auto it = format.find (k); it != format.end())     e->setAttribute ("fmt", it->second);
                if (auto it = uses.find (k); it != uses.end())         e->setAttribute ("uses", it->second);
            }
            return x;
        }

        void fromXml (const juce::XmlElement* x)
        {
            *this = {};
            if (x == nullptr) return;
            preferredFormat = x->getStringAttribute ("preferredFormat", "VST3");
            recent = juce::StringArray::fromLines (x->getStringAttribute ("recent"));
            recent.removeEmptyStrings();
            for (auto* e : x->getChildWithTagNameIterator ("P"))
            {
                const auto k = e->getStringAttribute ("key");
                if (e->getBoolAttribute ("fav"))    favourites.insert (k);
                if (e->getBoolAttribute ("hidden")) hidden.insert (k);
                if (e->hasAttribute ("cat"))        category[k] = e->getStringAttribute ("cat");
                if (e->hasAttribute ("fmt"))        format[k] = e->getStringAttribute ("fmt");
                if (e->hasAttribute ("uses"))       uses[k] = e->getIntAttribute ("uses");
            }
        }

        void noteUsed (const juce::String& key)
        {
            ++uses[key];
            recent.removeString (key);
            recent.insert (0, key);
            while (recent.size() > 10) recent.remove (recent.size() - 1);
        }
    };

    //==============================================================================
    /** Builds the entry list from the scanned descriptions. Pure: no engine, no files. */
    inline std::vector<Entry> build (const juce::Array<juce::PluginDescription>& types, const Prefs& prefs)
    {
        struct Group
        {
            juce::String name, vendor, vendorCategory;
            bool instrument = false, midiFx = false;
            // per format: best description (newest version, preferred width)
            std::map<juce::String, juce::PluginDescription> byFormat;
            std::map<juce::String, int> rank;
        };

        std::map<juce::String, Group> groups;
        for (auto& d : types)
        {
            if (d.pluginFormatName != "VST3" && d.pluginFormatName != "AudioUnit" && d.pluginFormatName != "Tonkori") continue;   // VST2 is not hosted
            if (d.name.containsIgnoreCase ("WaveShell") || d.name.isEmpty()) continue;
            const auto [base, variant] = detail::splitVariant (d.name);
            const auto key = detail::vendorKey (d.manufacturerName) + "|" + detail::alnum (base);
            auto& g = groups[key];
            if (g.name.isEmpty()) { g.name = base; g.vendor = d.manufacturerName.trim(); }
            g.instrument = g.instrument || d.isInstrument;
            g.midiFx = g.midiFx || d.category.containsIgnoreCase ("MIDI");
            if (d.pluginFormatName == "VST3" && d.category.isNotEmpty()) g.vendorCategory = d.category;
            if (g.vendorCategory.isEmpty()) g.vendorCategory = d.category;

            // newest version wins; within a version, the stereo variant wins
            const int r = detail::variantRank (variant);
            auto it = g.byFormat.find (d.pluginFormatName);
            if (it == g.byFormat.end())
            {
                g.byFormat[d.pluginFormatName] = d;
                g.rank[d.pluginFormatName] = r;
            }
            else
            {
                const int v = detail::compareVersions (d.version, it->second.version);
                if (v > 0 || (v == 0 && r > g.rank[d.pluginFormatName]))
                {
                    it->second = d;
                    g.rank[d.pluginFormatName] = r;
                }
            }
        }

        std::vector<Entry> out;
        out.reserve (groups.size());
        for (auto& [key, g] : groups)
        {
            Entry e;
            e.key = key;
            e.name = g.name;
            e.vendor = g.vendor;
            e.vendorCategory = g.vendorCategory;
            e.kind = g.instrument ? Kind::instrument : (g.midiFx ? Kind::midiEffect : Kind::effect);

            auto forced = prefs.format.find (key);
            const auto want = forced != prefs.format.end() ? forced->second : prefs.preferredFormat;
            if (auto it = g.byFormat.find (want); it != g.byFormat.end()) e.preferred = it->second;
            else if (auto vst3 = g.byFormat.find ("VST3"); vst3 != g.byFormat.end()) e.preferred = vst3->second;
            else e.preferred = g.byFormat.begin()->second;

            for (auto& [fmt, d] : g.byFormat)
            {
                e.formats.add (shortFormat (fmt));
                if (fmt != e.preferred.pluginFormatName) e.alternatives.add (d);
            }
            e.formats.sort (true);
            e.version = e.preferred.version;

            if (auto it = prefs.category.find (key); it != prefs.category.end()) { e.category = it->second; e.categoryIsUser = true; }
            else if (e.preferred.pluginFormatName == "Tonkori" && effectCategories().contains (e.preferred.category)) e.category = e.preferred.category;
            else e.category = inferCategory (e.name, e.vendorCategory, e.kind == Kind::instrument);

            e.favourite = prefs.favourites.count (key) > 0;
            e.hidden = prefs.hidden.count (key) > 0;
            if (auto it = prefs.uses.find (key); it != prefs.uses.end()) e.uses = it->second;
            out.push_back (std::move (e));
        }

        std::sort (out.begin(), out.end(), [] (const Entry& a, const Entry& b)
        {
            return a.name.compareNatural (b.name) < 0;
        });
        return out;
    }

    /** Case-insensitive match on every word: "fab q" finds "Pro-Q 3 - FabFilter". */
    inline bool matches (const Entry& e, const juce::String& query)
    {
        // for Tonkori's built-ins, the descriptive name too: a long name in full, and the names it had before
        const auto extra = e.preferred.fileOrIdentifier.startsWith ("tonkori:") ? " " + e.preferred.descriptiveName : juce::String();
        const auto hay = (e.name + " " + e.vendor + " " + e.category + " " + e.formatsText() + extra).toLowerCase();
        for (auto& w : juce::StringArray::fromTokens (query.toLowerCase(), " ", ""))
            if (w.isNotEmpty() && ! hay.contains (w)) return false;
        return true;
    }

    /** Search order: name starts with the query, then favourites, then most used, then A-Z. */
    inline std::vector<const Entry*> search (const std::vector<Entry>& all, const juce::String& query, bool instrumentsOnly, bool includeHidden)
    {
        std::vector<const Entry*> r;
        for (auto& e : all)
            if ((includeHidden || ! e.hidden) && (! instrumentsOnly || e.kind == Kind::instrument) && matches (e, query))
                r.push_back (&e);
        const auto q = query.trim().toLowerCase();
        std::stable_sort (r.begin(), r.end(), [&] (const Entry* a, const Entry* b)
        {
            const bool sa = q.isNotEmpty() && a->name.toLowerCase().startsWith (q), sb = q.isNotEmpty() && b->name.toLowerCase().startsWith (q);
            if (sa != sb) return sa;
            if (a->favourite != b->favourite) return a->favourite;
            if (a->uses != b->uses) return a->uses > b->uses;
            return a->name.compareNatural (b->name) < 0;
        });
        return r;
    }
}
