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
    t.add (pd ("AUNBandEQ", "Apple", "AudioUnit", "Effect"));
    // VST2 copies are ignored (not hosted)
    t.add (pd ("FabFilter Pro-Q 3", "FabFilter", "VST", "Effect"));

    tp::Prefs prefs;
    auto lib = tp::build (t, prefs);
    auto find = [&lib] (const juce::String& name) -> const tp::Entry*
    {
        for (auto& e : lib) if (e.name == name) return &e;
        return nullptr;
    };

    check (lib.size() == 18, "Library: one entry per plug-in (" + juce::String ((int) lib.size()) + " from " + juce::String (t.size()) + " scan results)");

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
        { "Decapitator", "Saturation & Colour" }, { "Serum", "Synth" }, { "Battery 4", "Drums & Beats" }, { "AUNBandEQ", "EQ" },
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

    // Exactly the app's path: each AU is opened, prepared and run by a separate helper process
    // (this test binary relaunched with the scan flag), so a crash is contained and reported.
    juce::KnownPluginList list;
    list.setCustomScanner (std::make_unique<tonkori::scan::OutOfProcessScanner>());
    int validated = 0;
    juce::StringArray failed;
    for (auto& id : apple)
    {
        juce::OwnedArray<juce::PluginDescription> types;
        list.scanAndAddFile (id, false, types, *au);
        if (list.getBlacklistedFiles().contains (id)) failed.add (id);
        else ++validated;
    }
    if (! failed.isEmpty()) std::cout << "        failed: " << failed.joinIntoString (", ") << std::endl;
    check (validated >= apple.size() - 2, "Mac: Apple AUs open, prepare and process in the out-of-process helper ("
                                              + juce::String (validated) + "/" + juce::String (apple.size()) + ")");
    juce::Array<juce::PluginDescription> found = list.getTypes();

    auto lib = tonkori::plugins::build (found, {});
    juce::StringArray names;
    for (auto& e : lib) names.add (e.name + " = " + e.category);
    std::cout << "        " << names.joinIntoString (", ") << std::endl;
    bool delay = false, eq = false;
    for (auto& e : lib)
    {
        if (e.name.containsIgnoreCase ("Delay") && e.category == "Delay & Echo") delay = true;
        if (e.name.containsIgnoreCase ("EQ") && e.category == "EQ") eq = true;
    }
    check (! lib.empty() && delay && eq, "Mac: library from real AU scans (" + juce::String ((int) lib.size()) + " entries, AUDelay -> Delay, AUNBandEQ -> EQ)");
}
#endif

//==============================================================================
#include "engine/Meters.h"

/** Runs a mono signal through a meter channel and returns the reading after every sample. */
static std::vector<double> meterTrace (double fs, const std::vector<float>& x, int which)
{
    tonkori::meters::ChannelMeter m;
    m.prepare (fs);
    std::vector<double> out (x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        m.tick (x[i]);
        out[i] = which == 0 ? m.vu() : which == 1 ? m.ppmI() : which == 2 ? m.ppmII() : m.rms();
    }
    return out;
}

static std::vector<float> toneBurst (double fs, double freq, double amp, double onSec, double totalSec)
{
    std::vector<float> x ((size_t) (totalSec * fs), 0.0f);
    const int on = (int) std::round (onSec * fs);
    for (int i = 0; i < on && i < (int) x.size(); ++i) x[(size_t) i] = (float) (amp * std::sin (juce::MathConstants<double>::twoPi * freq * i / fs));
    return x;
}

static void meterTests()
{
    namespace tm = tonkori::meters;
    for (double fs : { 48000.0, 96000.0 })
    {
        const juce::String at = " @ " + juce::String (fs / 1000.0, 0) + " kHz";

        // VU: 1 kHz step to the reference level
        {
            auto tr = meterTrace (fs, toneBurst (fs, 1000.0, 0.125893, 2.0, 2.0), 0);   // -18 dBFS
            const double final = tr.back();
            double t99 = -1, peak = 0;
            for (size_t i = 0; i < tr.size(); ++i)
            {
                if (t99 < 0 && tr[i] >= 0.99 * final) t99 = i / fs;
                peak = juce::jmax (peak, tr[i]);
            }
            const double overshoot = (peak / final - 1.0) * 100.0;
            const double readDb = juce::Decibels::gainToDecibels (final);
            std::cout << "        VU" << at << ": 99 % at " << juce::String (t99 * 1000.0, 1) << " ms, overshoot "
                      << juce::String (overshoot, 2) << " %, steady " << juce::String (readDb, 2) << " dBFS" << std::endl;
            check (t99 > 0.27 && t99 < 0.33, "VU rise: 99 % within 300 ms +/- 10 %" + at);
            check (overshoot >= 0.9 && overshoot <= 1.6, "VU overshoot 1-1.5 %" + at);
            check (std::abs (readDb + 18.0) < 0.1, "VU reads a -18 dBFS sine as -18 (0 VU at -18 dBFS alignment)" + at);
        }

        // PPM tone bursts (5 kHz), relative to the steady reading
        auto burstReading = [fs] (int which, double ms)
        {
            const auto steady = meterTrace (fs, toneBurst (fs, 5000.0, 0.5, 0.3, 0.3), which).back();
            const auto tr = meterTrace (fs, toneBurst (fs, 5000.0, 0.5, ms / 1000.0, ms / 1000.0 + 0.08), which);
            return juce::Decibels::gainToDecibels (*std::max_element (tr.begin(), tr.end()) / steady);
        };
        struct Burst { int which; double ms, want, tol; const char* type; };
        const Burst bursts[] = {
            { 1, 10.0, -1.0, 0.5, "Type I" }, { 1, 5.0, -2.0, 0.75, "Type I" }, { 1, 3.0, -4.0, 1.0, "Type I" }, { 1, 0.4, -15.0, 2.0, "Type I" },
            { 2, 10.0, -2.0, 0.5, "Type II" }, { 2, 5.0, -4.0, 0.75, "Type II" }, { 2, 1.5, -9.0, 1.0, "Type II" }, { 2, 0.5, -17.0, 2.0, "Type II" },
        };
        juce::String line;
        bool burstsOk = true;
        for (auto& b : bursts)
        {
            const double got = burstReading (b.which, b.ms);
            line << b.type << " " << b.ms << " ms " << juce::String (got, 2) << " (" << b.want << ")  ";
            burstsOk = burstsOk && std::abs (got - b.want) <= b.tol;
        }
        std::cout << "        PPM" << at << ": " << line << std::endl;
        check (burstsOk, "PPM Type I and II tone-burst readings within 0.5-2 dB of the published figures" + at);

        // PPM return: from steady, time to fall 20 dB (I) / 24 dB (II) after the tone stops
        for (int which : { 1, 2 })
        {
            const double fallDb = which == 1 ? 20.0 : 24.0, want = which == 1 ? 1.7 : 2.8;
            auto x = toneBurst (fs, 5000.0, 0.5, 0.3, 4.0);
            auto tr = meterTrace (fs, x, which);
            const double steady = tr[(size_t) (0.29 * fs)];
            double t = -1;
            for (size_t i = (size_t) (0.3 * fs); i < tr.size(); ++i)
                if (juce::Decibels::gainToDecibels (tr[i] / steady) <= -fallDb) { t = i / fs - 0.3; break; }
            check (std::abs (t - want) <= 0.3, juce::String ("PPM ") + (which == 1 ? "Type I" : "Type II") + " return: "
                                                + juce::String (fallDb, 0) + " dB in " + juce::String (t, 2) + " s (spec "
                                                + juce::String (want, 1) + " +/- 0.3 s)" + at);
        }

        // RMS / K-System: sine-calibrated; pink-ish noise reads lower than its peaks
        {
            const auto tr = meterTrace (fs, toneBurst (fs, 997.0, 0.1, 2.0, 2.0), 3);
            const double db = juce::Decibels::gainToDecibels (tr.back());
            check (std::abs (db + 20.0) < 0.15, "RMS (AES17): a -20 dBFS sine reads -20, i.e. 0 on K-20 (" + juce::String (db, 2) + ")" + at);
        }

        // Correlation and true peak through the stereo core
        {
            tm::MeterCore core;
            core.prepare (fs);
            core.wantTruePeak = true;
            juce::Random rng (5);
            const int n = (int) (3 * fs);   // 10 time constants per condition
            juce::AudioBuffer<float> b (2, n);
            for (int i = 0; i < n; ++i) { const float v = rng.nextFloat() - 0.5f; b.setSample (0, i, v); b.setSample (1, i, v); }
            core.process (b, 0, n);
            const float mono = core.correlation.load();
            for (int i = 0; i < n; ++i) b.setSample (1, i, -b.getSample (0, i));
            core.process (b, 0, n);
            const float inverted = core.correlation.load();
            for (int i = 0; i < n; ++i) b.setSample (1, i, rng.nextFloat() - 0.5f);
            core.process (b, 0, n);
            const float unrelated = core.correlation.load();
            std::cout << "        correlation" << at << ": mono " << juce::String (mono, 3) << ", inverted " << juce::String (inverted, 3)
                      << ", unrelated " << juce::String (unrelated, 3) << std::endl;
            check (mono > 0.99f && inverted < -0.99f && std::abs (unrelated) < 0.1f, "Correlation: +1 mono, -1 inverted, ~0 unrelated" + at);

            // fs/4 sine at 45 degrees: every sample is +/-0.7071 A, the waveform peaks at A (+3.01 dB)
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, (float) (0.5 * std::sin (juce::MathConstants<double>::halfPi * i + juce::MathConstants<double>::pi / 4)));
            core.process (b, 0, n);                       // flush the noise out of the interpolator
            core.takeSamplePeak (0); core.takeTruePeak (0);
            core.process (b, 0, n);
            const double sp = juce::Decibels::gainToDecibels ((double) core.takeSamplePeak (0));
            const double tpk = juce::Decibels::gainToDecibels ((double) core.takeTruePeak (0));
            std::cout << "        inter-sample peak" << at << ": sample " << juce::String (sp, 2) << " dBFS, true " << juce::String (tpk, 2) << " dBTP" << std::endl;
            check (std::abs (sp + 9.03) < 0.05 && std::abs (tpk + 6.02) < 0.3, "True peak finds the +3 dB inter-sample peak a sample meter misses" + at);
        }
    }
}

//==============================================================================
#include "ui/SpectralColour.h"

static void spectralColourTests (te::Engine& engine, const juce::File& dir)
{
    namespace sp = tonkori::ui::spectral;
    const double fs = 48000.0;
    const double freqs[] = { 45, 90, 250, 700, 1800, 4500, 9000, 15000, 90 };
    const int n = (int) fs * (int) std::size (freqs);
    juce::AudioBuffer<float> b (2, n);
    for (int s = 0; s < (int) std::size (freqs); ++s)
        for (int i = 0; i < (int) fs; ++i)
        {
            const float v = (float) (0.4 * std::sin (juce::MathConstants<double>::twoPi * freqs[s] * i / fs));
            b.setSample (0, s * (int) fs + i, v);
            b.setSample (1, s * (int) fs + i, v);
        }
    auto f = dir.getChildFile ("colours.wav");
    writeWav (f, b, fs, 24);

    sp::Cache cache (engine);
    // (nothing at first: the file is asked for away from the interface, and the answer comes by a message, as the app gets it)
    auto a = cache.get (f);
    for (int i = 0; i < 400 && (a == nullptr || ! a->complete); ++i) { juce::MessageManager::getInstance()->runDispatchLoopUntil (25); a = cache.get (f); }
    const bool finished = a != nullptr && a->complete;
    check (finished, "Colour waveforms: background analysis finishes");
    if (! finished) return;

    juce::String line;
    bool ordered = true;
    double last = -1;
    for (int s = 0; s < 8; ++s)
    {
        const auto* seg = a->at (s + 0.5);
        const double pos = seg ? sp::spectralPosition (*seg) : -1;
        line << juce::String (freqs[s], 0) << " Hz " << juce::String (pos, 2) << "  ";
        ordered = ordered && pos > last && std::abs (pos - s) < 0.75;
        last = pos;
    }
    std::cout << "        band position: " << line << std::endl;
    check (ordered, "Colour waveforms: each tone lands in its own colour region, low to high");

    const auto c45 = sp::colourFor (*a->at (0.5), sp::Mode::comparisonics), c250 = sp::colourFor (*a->at (2.5), sp::Mode::comparisonics);
    check (c45.getBlue() > c45.getRed() && c250.getRed() > c250.getBlue(), "Colour waveforms: sub-bass is blue, lows are red (Samplitude order)");

    auto matches = sp::findSimilar (cache, f, 1.3, 1.6, { f });
    bool foundRepeat = false;
    for (auto& m : matches) if (m.sourceStart > 8.0 && m.sourceEnd < 9.05 && m.score > 80) foundRepeat = true;
    bool wrong = false;
    for (auto& m : matches) if (m.sourceStart > 2.05 && m.sourceEnd < 7.95) wrong = true;
    check (foundRepeat && ! wrong, "Find Similar Sound: the 90 Hz pattern at 1.3 s finds its repeat at 8-9 s and nothing else ("
                                     + juce::String ((int) matches.size()) + " marks)");
}

//==============================================================================
#include "model/SourceDest.h"

/** Source-destination edits, checked sample by sample on the rendered destination track. */
static void sourceDestTests (te::Engine& engine, const juce::File& dir)
{
    namespace sd = tonkori::srcdest;
    const double rate = 48000.0;
    auto srcFile = writeNoise (dir, "sd-source", rate, 10.0, 11, 0.5f);
    auto dstFile = writeNoise (dir, "sd-master", rate, 10.0, 12, 0.5f);
    double r = 0;
    const auto src = readAll (srcFile, r), dst = readAll (dstFile, r);

    auto setup = [&] (const juce::String& name)
    {
        auto e = newEdit (engine, dir, name, 2);
        auto tracks = te::getAudioTracks (*e);
        tracks[0]->insertWaveClip ("take", srcFile, { { 0_tp, te::TimePosition::fromSeconds (10.0) }, {} }, false);
        tracks[1]->insertWaveClip ("master", dstFile, { { 0_tp, te::TimePosition::fromSeconds (10.0) }, {} }, false);
        return e;
    };
    auto points = [] (te::Edit& e)
    {
        sd::Points p;
        auto tracks = te::getAudioTracks (e);
        p.srcTracks.add (tracks[0]->itemID);
        p.dstTracks.add (tracks[1]->itemID);
        return p;
    };
    const int xf = (int) (0.005 * rate);   // half of the 10 ms crossfade around each splice

    // 3-point overwrite: source 2-3 s -> destination at 5 s
    {
        auto e = setup ("sd-3pt");
        auto p = points (*e);
        p.srcIn = 2.0; p.srcOut = 3.0; p.dstIn = 5.0;
        auto plan = sd::perform (*e, p, sd::Mode::overwrite, 0.010);
        auto out = renderTracks (engine, *e, { te::getAudioTracks (*e)[1] }, dir.getChildFile ("sd-3pt.wav"), rate, 10.0);
        juce::AudioBuffer<float> expect (dst);
        for (int c = 0; c < 2; ++c) expect.copyFrom (c, (int) (5.0 * rate), src, c, (int) (2.0 * rate), (int) rate);
        const double inside = maxAbsDiff (out, expect, (int) (5.0 * rate) + xf, (int) (6.0 * rate) - xf);
        const double before = maxAbsDiff (out, expect, 0, (int) (5.0 * rate) - xf);
        const double after = maxAbsDiff (out, expect, (int) (6.0 * rate) + xf, (int) (10.0 * rate));
        std::cout << "        " << plan.kind << ": inside " << dbStr (inside) << ", before " << dbStr (before) << ", after " << dbStr (after) << std::endl;
        check (plan.ok && inside < 1e-5 && before < 1e-5 && after < 1e-5, "Source-destination 3-point overwrite: source 2-3 s lands exactly at 5-6 s, the rest untouched");
        check (p.dstIn.has_value() && std::abs (*p.dstIn - 6.0) < 1e-9 && ! p.srcIn, "Source-destination: Destination In moves to the end of the edit for the next one");
    }

    // backtimed 3-point: source 2-3 s ending at destination 8 s
    {
        auto e = setup ("sd-back");
        auto p = points (*e);
        p.srcIn = 2.0; p.srcOut = 3.0; p.dstOut = 8.0;
        auto plan = sd::perform (*e, p, sd::Mode::overwrite, 0.010);
        auto out = renderTracks (engine, *e, { te::getAudioTracks (*e)[1] }, dir.getChildFile ("sd-back.wav"), rate, 10.0);
        juce::AudioBuffer<float> expect (dst);
        for (int c = 0; c < 2; ++c) expect.copyFrom (c, (int) (7.0 * rate), src, c, (int) (2.0 * rate), (int) rate);
        check (plan.ok && plan.kind.contains ("backtimed") && maxAbsDiff (out, expect, (int) (7.0 * rate) + xf, (int) (8.0 * rate) - xf) < 1e-5,
               "Source-destination backtimed 3-point: the edit ends exactly at Destination Out");
    }

    // insert: room opens, later material moves by the edit length
    {
        auto e = setup ("sd-ins");
        auto p = points (*e);
        p.srcIn = 2.0; p.srcOut = 3.0; p.dstIn = 5.0;
        auto plan = sd::perform (*e, p, sd::Mode::insert, 0.010);
        auto out = renderTracks (engine, *e, { te::getAudioTracks (*e)[1] }, dir.getChildFile ("sd-ins.wav"), rate, 11.0);
        juce::AudioBuffer<float> expect (2, (int) (11.0 * rate));
        for (int c = 0; c < 2; ++c)
        {
            expect.copyFrom (c, 0, dst, c, 0, (int) (5.0 * rate));
            expect.copyFrom (c, (int) (5.0 * rate), src, c, (int) (2.0 * rate), (int) rate);
            expect.copyFrom (c, (int) (6.0 * rate), dst, c, (int) (5.0 * rate), (int) (5.0 * rate));
        }
        const double d = juce::jmax (maxAbsDiff (out, expect, 0, (int) (5.0 * rate) - xf), maxAbsDiff (out, expect, (int) (5.0 * rate) + xf, (int) (6.0 * rate) - xf),
                                     maxAbsDiff (out, expect, (int) (6.0 * rate) + xf, (int) (11.0 * rate) - 64));
        check (plan.ok && d < 1e-5, "Source-destination insert: source placed at 5 s, the master after it pushed back 1 s (" + dbStr (d) + ")");
    }

    // 4-point fit: 1 s of source into 1.25 s of destination
    {
        auto e = setup ("sd-fit");
        auto p = points (*e);
        p.srcIn = 2.0; p.srcOut = 3.0; p.dstIn = 5.0; p.dstOut = 6.25;
        auto plan = sd::perform (*e, p, sd::Mode::overwrite, 0.010);
        double copied = 0;
        for (auto* c : te::getAudioTracks (*e)[1]->getClips())
            if (std::abs (c->getPosition().getStart().inSeconds() - 5.0) < 0.006) copied = c->getPosition().getLength().inSeconds();
        check (plan.ok && std::abs (plan.stretch - 1.25) < 1e-9 && copied > 1.24 && copied < 1.27,
               "Source-destination 4-point fit: the source is stretched to fill the destination (" + juce::String (copied, 3) + " s)");
    }

    // 2-point and errors
    {
        auto e = setup ("sd-2pt");
        auto p = points (*e);
        p.srcIn = 8.0; p.dstIn = 1.0;
        auto plan = sd::resolve (*e, p);
        check (plan.ok && plan.kind == "2-point" && std::abs (plan.dstOut - 3.0) < 1e-6, "Source-destination 2-point: source to the end of its material (8-10 s -> 1-3 s)");
        sd::Points bad;
        bad.srcIn = 1.0;
        check (! sd::resolve (*e, bad).ok, "Source-destination: incomplete points are refused with a message");
    }
}

//==============================================================================
#include "engine/BackgroundRecorder.h"

/** Background recording: a known signal goes in block by block, as from a device; it must come
    back sample-exact from the segments, across segment boundaries, and old segments must go. */
static void backgroundRecorderTests (const juce::File& dir)
{
    namespace bg = tonkori::bgrec;
    const double rate = 48000.0;
    const int chans = 4, block = 512;
    bg::Recorder rec;
    bg::Recorder::Settings s;
    s.folder = dir.getChildFile ("Background");
    s.mirrorFolder = dir.getChildFile ("Background mirror");
    s.segmentSeconds = 0.5;
    s.minutesToKeep = 1.5 / 60.0;     // keep 1.5 s
    rec.prepare (rate, chans);

    auto value = [] (int ch, juce::int64 i) { return (float) (0.5 * std::sin (0.001 * (double) i * (ch + 1)) + 0.001 * ch); };
    std::vector<std::vector<float>> data ((size_t) chans, std::vector<float> ((size_t) block));
    std::vector<const float*> ptrs ((size_t) chans);
    juce::int64 n = 0;

    // half a second before recording starts: counted, not written
    for (; n < (juce::int64) (0.5 * rate); n += block)
    {
        for (int c = 0; c < chans; ++c) { for (int i = 0; i < block; ++i) data[(size_t) c][(size_t) i] = value (c, n + i); ptrs[(size_t) c] = data[(size_t) c].data(); }
        rec.process (ptrs.data(), chans, block);
    }
    rec.startRecording (s);
    const auto startedAt = n;
    for (; n < startedAt + (juce::int64) (3.0 * rate); n += block)
    {
        for (int c = 0; c < chans; ++c) { for (int i = 0; i < block; ++i) data[(size_t) c][(size_t) i] = value (c, n + i); ptrs[(size_t) c] = data[(size_t) c].data(); }
        rec.process (ptrs.data(), chans, block);
        if ((n / block) % 8 == 0) juce::Thread::sleep (1);   // roughly real-time-ish pacing for the writer
    }
    rec.flushNow();

    // the last second of channels 2 and 0, across segment boundaries
    const auto from = n - (juce::int64) rate;
    auto back = rec.read (from, (int) rate, { 2, 0 });
    double err = 0;
    for (int i = 0; i < (int) rate; ++i)
    {
        err = juce::jmax (err, (double) std::abs (back.getSample (0, i) - value (2, from + i)));
        err = juce::jmax (err, (double) std::abs (back.getSample (1, i) - value (0, from + i)));
    }
    const auto segs = rec.getSegments();
    std::cout << "        " << segs.size() << " segments kept, overruns " << rec.overruns() << ", read-back max error " << err << std::endl;
    check (err == 0.0, "Background recording: the last second of any inputs reads back sample-exact (32-bit float)");
    check (segs.size() <= 5 && segs.front().startSample > startedAt, "Background recording: segments outside the window are deleted");
    rec.stopRecording();

    int mirrored = 0;
    for (auto& sg : rec.getSegments()) if (sg.mirror.existsAsFile() && sg.mirror.getSize() == sg.file.getSize()) ++mirrored;
    check (mirrored == (int) rec.getSegments().size(), "Background recording: every segment is mirrored to the second folder, same size");
}
