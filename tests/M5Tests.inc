// Included by EngineSelfTest.cpp. Build 5 checks: the plug-in library.
//
// The fixture mirrors a real Mac Studio's plug-in folders (Dec 2026): the same plug-in as AU and
// VST3, Waves in four shell versions with Mono/Stereo variants, iZotope AU hooks, UAD Spark,
// Plugin Alliance, Soundtoys, FabFilter, Native Instruments instruments.

#include "plugins/PluginLibrary.h"
#include "PluginScanner.h"

static juce::PluginDescription pd (const juce::String& name, const juce::String& vendor, const juce::String& format,
                                   const juce::String& category, bool instrument = false, const juce::String& version = "1.0",
                                   const juce::String& file = {})
{
    juce::PluginDescription d;
    d.name = name;
    d.descriptiveName = name;
    d.manufacturerName = vendor;
    d.pluginFormatName = format;
    d.category = category;
    d.isInstrument = instrument;
    d.version = version;
    d.fileOrIdentifier = file.isNotEmpty() ? file : format + ":" + vendor + "/" + name + "/" + version;
    d.uniqueId = (name + format + version).hashCode();
    return d;
}

static void pluginLibraryTests()
{
    namespace tp = tonkori::plugins;
    juce::Array<juce::PluginDescription> t;

    // AU + VST3 of the same plug-in, vendor spelled differently
    t.add (pd ("Pro-Q 3", "FabFilter", "AudioUnit", "Effect"));
    t.add (pd ("Pro-Q 3", "FabFilter", "VST3", "Fx|EQ"));
    t.add (pd ("Pro-C 2", "FabFilter", "AudioUnit", "Effect"));
    t.add (pd ("Pro-C 2", "FabFilter", "VST3", "Fx|Dynamics"));
    t.add (pd ("Decapitator", "Soundtoys", "AudioUnit", "Effect"));
    t.add (pd ("Decapitator", "SoundToys", "VST3", "Fx"));
    t.add (pd ("EchoBoy", "Soundtoys", "AudioUnit", "Effect"));
    t.add (pd ("Kontakt 7", "Native Instruments GmbH", "AudioUnit", "Synth", true));
    t.add (pd ("Kontakt 7", "Native Instruments", "VST3", "Instrument|Sampler", true));
    t.add (pd ("Serum", "Xfer Records", "VST3", "Instrument|Synth", true));
    t.add (pd ("Battery 4", "Native Instruments", "VST3", "Instrument", true));
    // iZotope: VST3 bundle + AU hook component
    t.add (pd ("Ozone 12 Equalizer", "iZotope", "VST3", "Fx|EQ"));
    t.add (pd ("Ozone 12 Equalizer", "iZotope, Inc.", "AudioUnit", "Effect"));
    t.add (pd ("RX 10 De-click", "iZotope", "VST3", "Fx"));
    t.add (pd ("Tonal Balance Control 2", "iZotope", "VST3", "Fx|Analyzer"));
    // UAD Spark and Plugin Alliance
    t.add (pd ("UADx Pultec EQP-1A EQ", "Universal Audio (UADx)", "AudioUnit", "Effect"));
    t.add (pd ("UADx Pultec EQP-1A EQ", "Universal Audio (UADx)", "VST3", "Fx"));
    t.add (pd ("UADx Capitol Chambers", "Universal Audio (UADx)", "VST3", "Fx"));
    t.add (pd ("bx_console SSL 4000 E", "Plugin Alliance", "VST3", "Fx"));
    t.add (pd ("SPL IRON", "Plugin Alliance", "VST3", "Fx"));
    t.add (pd ("Melodyne", "Celemony", "VST3", "Fx|Pitch Shift"));
    t.add (pd ("Melodyne", "Celemony", "AudioUnit", "Effect"));
    // Waves: four shell versions, each with Mono and Stereo
    for (auto v : { "13.0", "13.5", "14.12", "15.5" })
    {
        t.add (pd ("C4 Mono", "Waves", "VST3", "Fx", false, v));
        t.add (pd ("C4 Stereo", "Waves", "VST3", "Fx", false, v));
        t.add (pd ("C4 Stereo", "Waves", "AudioUnit", "Effect", false, v));
    }
    t.add (pd ("H-Delay Stereo", "Waves", "VST3", "Fx", false, "14.12"));
    // VST2 copies are ignored (not hosted)
    t.add (pd ("FabFilter Pro-Q 3", "FabFilter", "VST", "Effect"));

    tp::Prefs prefs;
    auto lib = tp::build (t, prefs);
    auto find = [&lib] (const juce::String& name) -> const tp::Entry*
    {
        for (auto& e : lib) if (e.name == name) return &e;
        return nullptr;
    };

    check (lib.size() == 17, "Library: one entry per plug-in (" + juce::String ((int) lib.size()) + " from " + juce::String (t.size()) + " scan results)");

    auto* q = find ("Pro-Q 3");
    check (q != nullptr && q->formats.joinIntoString ("+") == "AU+VST3" && q->preferred.pluginFormatName == "VST3",
           "Library: AU and VST3 merged, VST3 preferred");
    check (q != nullptr && q->category == "EQ", "Library: Pro-Q 3 is EQ (got " + (q ? q->category : "-") + ")");

    auto* dec = find ("Decapitator");
    check (dec != nullptr && dec->formats.size() == 2, "Library: vendor spellings merged (Soundtoys / SoundToys)");

    auto* k = find ("Kontakt 7");
    check (k != nullptr && k->kind == tp::Kind::instrument && k->category == "Sampler" && k->formats.size() == 2,
           "Library: Kontakt 7 is one instrument, Sampler, both formats");

    auto* c4 = find ("C4");
    check (c4 != nullptr && c4->preferred.version == "15.5" && c4->preferred.name == "C4 Stereo",
           "Library: Waves C4 uses the newest shell (15.5) and the Stereo variant");
    check (c4 != nullptr && c4->category == "Dynamics" || (c4 != nullptr && c4->category == "Other effects"),
           "Library: Waves C4 has a category (" + (c4 ? c4->category : "-") + ")");

    auto* oz = find ("Ozone 12 Equalizer");
    check (oz != nullptr && oz->formats.size() == 2, "Library: iZotope AU hook merged with the VST3");

    struct Expect { const char* name; const char* category; };
    const Expect expected[] = {
        { "Pro-C 2", "Dynamics" }, { "EchoBoy", "Delay & Echo" }, { "RX 10 De-click", "Restoration" },
        { "Tonal Balance Control 2", "Metering & Analysis" }, { "UADx Pultec EQP-1A EQ", "EQ" },
        { "UADx Capitol Chambers", "Reverb" }, { "bx_console SSL 4000 E", "Channel Strip & Console" },
        { "SPL IRON", "Dynamics" }, { "Melodyne", "Pitch & Tuning" }, { "H-Delay", "Delay & Echo" },
        { "Decapitator", "Saturation & Colour" }, { "Serum", "Synth" }, { "Battery 4", "Drums & Beats" },
    };
    int right = 0;
    for (auto& x : expected)
    {
        auto* e = find (x.name);
        const bool ok = e != nullptr && e->category == x.category;
        if (! ok) std::cout << "        " << x.name << ": got " << (e ? e->category : juce::String ("missing")) << ", want " << x.category << std::endl;
        right += ok ? 1 : 0;
    }
    check (right == (int) std::size (expected), "Library: categories for well-known plug-ins (" + juce::String (right) + "/" + juce::String ((int) std::size (expected)) + ")");

    // user choices
    prefs.preferredFormat = "AudioUnit";
    prefs.category["fabfilter|proq3"] = "Mastering";
    prefs.favourites.insert ("fabfilter|proq3");
    prefs.format["celemony|melodyne"] = "VST3";
    lib = tp::build (t, prefs);
    q = find ("Pro-Q 3");
    check (q != nullptr && q->preferred.pluginFormatName == "AudioUnit" && q->category == "Mastering" && q->categoryIsUser && q->favourite,
           "Library: preferred format, user category and favourite applied");
    auto* mel = find ("Melodyne");
    check (mel != nullptr && mel->preferred.pluginFormatName == "VST3", "Library: per-plug-in format override (Melodyne stays VST3 for ARA)");

    // prefs survive a save/load
    tp::Prefs back;
    back.fromXml (prefs.toXml().get());
    check (back.preferredFormat == "AudioUnit" && back.category.size() == 1 && back.favourites.count ("fabfilter|proq3") == 1
           && back.format.size() == 1, "Library: preferences round-trip through XML");

    // search
    auto r = tp::search (lib, "fab q", false, false);
    check (! r.empty() && r.front()->name == "Pro-Q 3", "Library: search 'fab q' finds Pro-Q 3 first");
    r = tp::search (lib, "dela", false, false);
    check (r.size() >= 2, "Library: search by category word ('dela' -> " + juce::String ((int) r.size()) + " results)");
    r = tp::search (lib, "", true, false);
    check (r.size() == 3, "Library: instruments-only search lists the 3 instruments");
}

#if JUCE_MAC
/** On a Mac: scan Apple's own Audio Units through the same helper code path the app uses
    (open, prepare, process one block), then build the library from the real descriptions. */
static void macAudioUnitScanTests()
{
    juce::AudioPluginFormatManager fm;
    juce::addDefaultFormatsToManager (fm);
    juce::AudioPluginFormat* au = nullptr;
    for (auto* f : fm.getFormats()) if (f->getName() == "AudioUnit") au = f;
    check (au != nullptr, "Mac: Audio Unit hosting is built in");
    if (au == nullptr) return;

    const auto ids = au->searchPathsForPlugins ({}, true, false);
    juce::StringArray apple;
    for (auto& id : ids) if (id.endsWithIgnoreCase (",appl") && id.contains ("aufx")) apple.add (id);
    std::cout << "        " << ids.size() << " Audio Units on this machine, " << apple.size() << " Apple effects" << std::endl;
    check (apple.size() >= 5, "Mac: Apple's Audio Unit effects are found");

    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory);
    juce::Array<juce::PluginDescription> found;
    int validated = 0;
    for (auto& id : apple)
    {
        const auto out = dir.getChildFile ("tk-au-" + juce::String (validated) + ".xml");
        const int code = tonkori::scan::runChildScan ({ "app", tonkori::scan::flag, "AudioUnit", id, out.getFullPathName() });
        if (code == 0)
        {
            ++validated;
            if (auto xml = juce::parseXML (out))
                for (auto* e : xml->getChildIterator())
                {
                    juce::PluginDescription d;
                    if (d.loadFromXml (*e)) found.add (d);
                }
        }
        out.deleteFile();
    }
    check (validated == apple.size(), "Mac: every Apple AU opens, prepares and processes in the scan helper ("
                                          + juce::String (validated) + "/" + juce::String (apple.size()) + ")");

    auto lib = tonkori::plugins::build (found, {});
    bool delay = false, eq = false;
    for (auto& e : lib)
    {
        if (e.name.containsIgnoreCase ("Delay") && e.category == "Delay & Echo") delay = true;
        if (e.name.containsIgnoreCase ("EQ") && e.category == "EQ") eq = true;
    }
    check (! lib.empty() && delay && eq, "Mac: library from real AU scans (" + juce::String ((int) lib.size()) + " entries, AUDelay -> Delay, AUNBandEQ -> EQ)");
}
#endif
