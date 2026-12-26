// Included by EngineSelfTest.cpp after ImmersiveFoldownTests.inc. Tonkori Immersive, group 75 extended (after Build 55):
// the fold-down tables from 9.1.4, 9.1.6 and 22.2 down to 7.1.4 that Build 54 deferred. Written before the tables.
// The expected gains below are the documented ones (src/immersive/FoldDown.h), written out here independently.

namespace immersivefoldwidetest
{
    namespace im = tonkori::immersive;
    namespace fd = tonkori::immersive::fold;
    using immersivefoldtest::makeEdit;
    using immersivefoldtest::monitorOf;
    using immersivefoldtest::run;
    using immersivefoldtest::noise;

    struct Entry { const char* to; const char* from; double gain; };

    inline const fd::Table* find (const juce::String& from, const juce::String& to)
    {
        for (auto& t : fd::documented()) if (t.from == from && t.to == to) return &t;
        return nullptr;
    }

    /** True when `t` holds exactly these gains (within 1e-15) and zero everywhere else; `why` names the first difference. */
    inline bool holds (const fd::Table* t, const juce::String& from, std::initializer_list<Entry> entries, juce::String& why)
    {
        if (t == nullptr) { why = "no table from " + from + " to 7.1.4"; return false; }
        const auto& f = im::preset (from);
        const auto& to = im::preset ("7.1.4");
        fd::Matrix want ((size_t) to.channels(), std::vector<double> ((size_t) f.channels(), 0.0));
        for (auto& e : entries)
        {
            const int r = to.indexOf (e.to), c = f.indexOf (e.from);
            if (r < 0 || c < 0) { why = juce::String ("no speaker ") + (r < 0 ? e.to : e.from); return false; }
            want[(size_t) r][(size_t) c] = e.gain;
        }
        for (int r = 0; r < to.channels(); ++r)
            for (int c = 0; c < f.channels(); ++c)
                if (std::abs (t->gains[(size_t) r][(size_t) c] - want[(size_t) r][(size_t) c]) > 1e-15)
                {
                    why = f.speakers[(size_t) c].label + " to " + to.speakers[(size_t) r].label + ": " + juce::String (t->gains[(size_t) r][(size_t) c], 6)
                          + ", documented " + juce::String (want[(size_t) r][(size_t) c], 6);
                    return false;
                }
        return true;
    }

    inline void tests (te::Engine& engine)
    {
        const double k = std::sqrt (0.5), c8 = std::cos (juce::MathConstants<double>::pi / 8.0), s8 = std::sin (juce::MathConstants<double>::pi / 8.0);

        // 1. the documented tables, gain for gain
        juce::String why914, why916, why222;
        const bool t914 = holds (find ("9.1.4", "7.1.4"), "9.1.4", {
            { "M+030", "M+030", 1.0 }, { "M-030", "M-030", 1.0 }, { "M+000", "M+000", 1.0 }, { "LFE1", "LFE1", 1.0 },
            { "M+090", "M+090", 1.0 }, { "M-090", "M-090", 1.0 }, { "M+135", "M+135", 1.0 }, { "M-135", "M-135", 1.0 },
            { "U+045", "U+045", 1.0 }, { "U-045", "U-045", 1.0 }, { "U+135", "U+135", 1.0 }, { "U-135", "U-135", 1.0 },
            { "M+000", "M+SC", k }, { "M+030", "M+SC", k }, { "M+000", "M-SC", k }, { "M-030", "M-SC", k } }, why914);
        const bool t916 = holds (find ("9.1.6", "7.1.4"), "9.1.6", {
            { "M+030", "M+030", 1.0 }, { "M-030", "M-030", 1.0 }, { "M+000", "M+000", 1.0 }, { "LFE1", "LFE1", 1.0 },
            { "M+090", "M+090", 1.0 }, { "M-090", "M-090", 1.0 }, { "M+135", "M+135", 1.0 }, { "M-135", "M-135", 1.0 },
            { "U+045", "U+045", 1.0 }, { "U-045", "U-045", 1.0 }, { "U+135", "U+135", 1.0 }, { "U-135", "U-135", 1.0 },
            { "M+030", "M+060", k }, { "M+090", "M+060", k }, { "M-030", "M-060", k }, { "M-090", "M-060", k },
            { "U+045", "U+090", k }, { "U+135", "U+090", k }, { "U-045", "U-090", k }, { "U-135", "U-090", k } }, why916);
        const bool t222 = holds (find ("22.2", "7.1.4"), "22.2", {
            { "M+030", "M+030", 1.0 }, { "M-030", "M-030", 1.0 }, { "M+000", "M+000", 1.0 }, { "LFE1", "LFE1", 1.0 },
            { "M+090", "M+090", 1.0 }, { "M-090", "M-090", 1.0 }, { "M+135", "M+135", 1.0 }, { "M-135", "M-135", 1.0 },
            { "U+045", "U+045", 1.0 }, { "U-045", "U-045", 1.0 }, { "U+135", "U+135", 1.0 }, { "U-135", "U-135", 1.0 },
            { "M+030", "M+060", k }, { "M+090", "M+060", k }, { "M-030", "M-060", k }, { "M-090", "M-060", k },
            { "M+135", "M+180", k }, { "M-135", "M+180", k },
            { "U+045", "U+000", k }, { "U-045", "U+000", k },
            { "U+045", "U+090", k }, { "U+135", "U+090", k }, { "U-045", "U-090", k }, { "U-135", "U-090", k },
            { "U+135", "U+180", k }, { "U-135", "U+180", k },
            { "U+045", "T+000", 0.5 }, { "U-045", "T+000", 0.5 }, { "U+135", "T+000", 0.5 }, { "U-135", "T+000", 0.5 },
            { "M+000", "B+000", k },
            { "M+030", "B+045", k * c8 }, { "M+090", "B+045", k * s8 }, { "M-030", "B-045", k * c8 }, { "M-090", "B-045", k * s8 },
            { "LFE1", "LFE2", k } }, why222);
        check (t914 && t916 && t222,
               "Fold-down to 7.1.4: 9.1.4 (the screen speakers between centre and front), 9.1.6 (the wides and the upper sides) and 22.2 (its extra middle, "
               "upper, top and bottom speakers, and LFE2) as documented"
               + juce::String (t914 ? "" : "; 9.1.4: " + why914) + (t916 ? "" : "; 9.1.6: " + why916) + (t222 ? "" : "; 22.2: " + why222));

        // each source speaker keeps its power (a split at constant power), except what folds a layer down or joins the
        // other LFE, at -3 dB; 22.2's T+000 shares itself among the four upper speakers
        int keptRight = 0, kept = 0;
        juce::String powerOff;
        for (auto from : { "9.1.4", "9.1.6", "22.2" })
            if (auto* t = find (from, "7.1.4"))
            {
                const auto& f = im::preset (from);
                for (int c = 0; c < f.channels(); ++c)
                {
                    double p = 0;
                    for (auto& row : t->gains) p += row[(size_t) c] * row[(size_t) c];
                    const auto& label = f.speakers[(size_t) c].label;
                    const double want = label.startsWith ("B") || label == "LFE2" ? 0.5 : 1.0;
                    ++kept;
                    if (std::abs (p - want) < 1e-12) ++keptRight;
                    else if (powerOff.isEmpty()) powerOff = juce::String (from) + " " + label + ": " + juce::String (p, 6);
                }
            }
        check (kept == 14 + 16 + 24 && keptRight == kept,
               "Fold-down to 7.1.4: every speaker of 9.1.4, 9.1.6 and 22.2 keeps its power (" + juce::String (keptRight) + " of " + juce::String (kept)
               + "), the bottom layer and LFE2 folded at -3 dB" + (powerOff.isEmpty() ? juce::String() : "; first off: " + powerOff));

        // 2. the speaker sets each layout offers, and the chain on the monitor equals the product of the tables within 1e-6
        juce::String sets, chains;
        double worst = 0;
        int tried = 0;
        for (auto from : { juce::String ("9.1.4"), juce::String ("9.1.6"), juce::String ("22.2") })
        {
            auto e = makeEdit (engine, "wide-" + from, from);
            auto* mon = monitorOf (*e);
            if (mon == nullptr) { check (false, "Fold-down from " + from + ": no Monitor"); return; }
            sets << from << ": " << mon->speakerSets().joinIntoString (" ") << "; ";
            const auto host = im::preset (from);
            const auto in = noise (host.channels(), 2048, 75);
            auto* first = find (from, "7.1.4");
            auto* to51 = find ("7.1.4", "5.1");
            auto* to20 = find ("5.1", "2.0");
            if (first == nullptr || to51 == nullptr || to20 == nullptr) { worst = 1.0; continue; }
            for (auto target : { juce::String ("7.1.4"), juce::String ("5.1"), juce::String ("2.0") })
            {
                fd::Matrix expect = first->gains;
                if (target != "7.1.4") expect = fd::multiply (to51->gains, expect);
                if (target == "2.0") expect = fd::multiply (to20->gains, expect);
                mon->setSpeakerSet (target);
                auto buf = in;
                run (*mon, buf);
                const auto& tl = im::preset (target);
                const auto where = fd::placement (tl, host);
                double w = 0;
                std::vector<bool> used ((size_t) host.channels(), false);
                for (int t = 0; t < tl.channels(); ++t)
                {
                    const int h = where[(size_t) t];
                    if (h < 0) { w = 1.0; continue; }
                    used[(size_t) h] = true;
                    for (int i = 0; i < in.getNumSamples(); ++i)
                    {
                        double want = 0;
                        for (int c = 0; c < host.channels(); ++c) want += expect[(size_t) t][(size_t) c] * in.getSample (c, i);
                        w = std::max (w, std::abs (want - buf.getSample (h, i)));
                    }
                }
                for (int h = 0; h < host.channels(); ++h) if (! used[(size_t) h] && buf.getMagnitude (h, 0, buf.getNumSamples()) != 0.0f) w = 1.0;
                worst = std::max (worst, w);
                ++tried;
                chains << from << ">" << target << " ";
            }
            mon->setSpeakerSet ({});
        }
        check (sets == "9.1.4: 9.1.4 7.1.4 5.1 2.0; 9.1.6: 9.1.6 7.1.4 5.1 2.0; 22.2: 22.2 7.1.4 5.1 2.0; ",
               "Monitor speaker sets: 9.1.4, 9.1.6 and 22.2 each offer 7.1.4, 5.1 and 2.0 (" + sets.trim() + ")");
        check (tried == 9 && worst <= 1e-6,
               "Fold-down: 9.1.4, 9.1.6 and 22.2 monitored on 7.1.4, 5.1 and 2.0 equal the product of the documented tables within 1e-6 (worst "
               + juce::String (worst, 9) + "; " + chains.trim() + "), the other speakers silent");

        // 3. heard through the monitor: 22.2's B+045 on 7.1.4 plays on M+030 and M+090 by the documented split
        {
            auto e = makeEdit (engine, "wide-b045", "22.2");
            auto* mon = monitorOf (*e);
            const auto host = im::preset ("22.2");
            if (mon != nullptr)
            {
                mon->setSpeakerSet ("7.1.4");
                juce::AudioBuffer<float> buf (host.channels(), 256);
                buf.clear();
                buf.setSample (host.indexOf ("B+045"), 10, 1.0f);
                run (*mon, buf);
                const float front = buf.getSample (host.indexOf ("M+030"), 10), side = buf.getSample (host.indexOf ("M+090"), 10);
                float elsewhere = 0;
                for (int c = 0; c < host.channels(); ++c)
                    if (c != host.indexOf ("M+030") && c != host.indexOf ("M+090")) elsewhere = std::max (elsewhere, buf.getMagnitude (c, 0, 256));
                check (std::abs (front - (float) (k * c8)) < 1e-6f && std::abs (side - (float) (k * s8)) < 1e-6f && elsewhere == 0.0f,
                       "Fold-down: 22.2's lower left front (B+045), monitored on 7.1.4, plays on M+030 at " + juce::String (front, 4) + " and M+090 at "
                       + juce::String (side, 4) + " (folded at -3 dB, then 45 degrees between 30 and 90 at constant power: 0.6533 and 0.2706), nowhere else");
                mon->setSpeakerSet ({});
            }
            else check (false, "Fold-down from 22.2: no Monitor");
        }
    }
}
