#pragma once

#include <JuceHeader.h>
#include "Layouts.h"
#include "RenderGeometry.h"

/*  Tonkori Immersive, phase 6 (Build 54; docs/DESIGN-IMMERSIVE.md): fold-down tables.

    A table takes one layout's channels to a smaller layout's, a gain from each source speaker to each target speaker.
    The monitor folds the output layout down a chain of tables (7.1.4 to 5.1 to 2.0) to monitor it on fewer speakers,
    and plays the result on the output layout's own speakers nearest each target position.

    The documented tables, every gain editable in the monitor section (and kept with the session):

    5.1 to 2.0, ITU-R BS.775-3 table 2 (3/2 to 2/0):
        L = 1.0 L + 0.7071 C + 0.7071 Ls        R = 1.0 R + 0.7071 C + 0.7071 Rs        LFE: left out, as BS.775 does

    7.1.4 to 5.1 (Tonkori's; each folded pair of uncorrelated channels at -3 dB keeps their power):
        L   = 1.0 L   + 0.7071 Ltf (U+045)
        R   = 1.0 R   + 0.7071 Rtf (U-045)
        C   = 1.0 C                              LFE = 1.0 LFE
        Ls  = 0.7071 Lss (M+090) + 0.7071 Lrs (M+135) + 0.7071 Ltr (U+135)
        Rs  = 0.7071 Rss (M-090) + 0.7071 Rrs (M-135) + 0.7071 Rtr (U-135)

    5.1.4 to 5.1 and 7.1 to 5.1, the same rules on the speakers those layouts have:
        5.1.4: L += 0.7071 U+030, R += 0.7071 U-030, Ls += 0.7071 U+110, Rs += 0.7071 U-110
        7.1:   Ls = 0.7071 M+090 + 0.7071 M+135,  Rs = 0.7071 M-090 + 0.7071 M-135

    9.1.4, 9.1.6 and 22.2 to 7.1.4 (Tonkori's, after Build 55), by four rules:
        1. A speaker 7.1.4 has plays on itself at 1.0.
        2. A speaker between two of 7.1.4's in its own layer is split between them by angle at constant power (the sine/cosine
           law), which at the midpoint is 0.7071 to each, as BS.775 splits the centre between L and R.
        3. 22.2's overhead speaker (T+000) is shared among the four upper speakers at 0.5 each (constant power).
        4. A speaker with no layer of its own in 7.1.4 folds into the layer above at -3 dB, as 7.1.4 to 5.1 folds the heights
           into the layer below: 22.2's bottom layer into the middle one at its azimuth (then split by rule 2), and its
           second LFE into LFE1.
        9.1.4: C += 0.7071 M+SC + 0.7071 M-SC,  L += 0.7071 M+SC,  R += 0.7071 M-SC                (M+/-SC at +/-15 degrees)
        9.1.6: L += 0.7071 M+060,  Lss += 0.7071 M+060,  Ltf += 0.7071 U+090,  Ltr += 0.7071 U+090  (and the right side alike)
        22.2:  L   += 0.7071 M+060 + 0.6533 B+045            Lss += 0.7071 M+060 + 0.2706 B+045
               C   += 0.7071 B+000                            Lrs += 0.7071 M+180,  Rrs += 0.7071 M+180
               Ltf += 0.7071 U+000 + 0.7071 U+090 + 0.5 T+000
               Ltr += 0.7071 U+090 + 0.7071 U+180 + 0.5 T+000
               LFE1 += 0.7071 LFE2                            (and the right side alike; 0.6533 and 0.2706 are 0.7071 times
                                                               cos and sin of 22.5 degrees: 45 degrees is a quarter of the way
                                                               from 30 to 90) */

namespace tonkori::immersive::fold
{
    using Matrix = std::vector<std::vector<double>>;      // [target channel][source channel]

    struct Table
    {
        juce::String from, to;                            // preset ids
        Matrix gains;                                     // in the presets' channel orders

        double get (const juce::String& toLabel, const juce::String& fromLabel) const
        {
            const int t = preset (to).indexOf (toLabel), f = preset (from).indexOf (fromLabel);
            return t >= 0 && f >= 0 ? gains[(size_t) t][(size_t) f] : 0.0;
        }
        bool set (const juce::String& toLabel, const juce::String& fromLabel, double g)
        {
            const int t = preset (to).indexOf (toLabel), f = preset (from).indexOf (fromLabel);
            if (t < 0 || f < 0) return false;
            gains[(size_t) t][(size_t) f] = g;
            return true;
        }
        bool operator== (const Table& o) const { return from == o.from && to == o.to && gains == o.gains; }
    };

    constexpr double minus3dB = 0.70710678118654752;

    inline Table make (const juce::String& from, const juce::String& to, const std::vector<std::tuple<const char*, const char*, double>>& entries)
    {
        Table t;
        t.from = from; t.to = to;
        t.gains.assign ((size_t) preset (to).channels(), std::vector<double> ((size_t) preset (from).channels(), 0.0));
        for (auto& [toLabel, fromLabel, g] : entries) t.set (toLabel, fromLabel, g);
        return t;
    }

    inline Table make (const juce::String& from, const juce::String& to, std::initializer_list<std::tuple<const char*, const char*, double>> entries)
    {
        return make (from, to, std::vector<std::tuple<const char*, const char*, double>> (entries));
    }

    /** Constant-power panning by angle (rule 2): the gain at `az` towards the speaker at `a` (`towardsA`) or at `b`. */
    inline double between (double az, double a, double b, bool towardsA)
    {
        const double p = (az - a) / (b - a) * juce::MathConstants<double>::halfPi;
        return towardsA ? std::cos (p) : std::sin (p);
    }

    /** The entries of a table into 7.1.4: every speaker 7.1.4 has on itself at 1.0 (rule 1), then `rest`. */
    inline std::vector<std::tuple<const char*, const char*, double>> withOwn (const juce::String& from, std::initializer_list<std::tuple<const char*, const char*, double>> rest)
    {
        static const char* own[] { "M+030", "M-030", "M+000", "LFE1", "M+090", "M-090", "M+135", "M-135", "U+045", "U-045", "U+135", "U-135" };
        std::vector<std::tuple<const char*, const char*, double>> out;
        for (auto* l : own) if (preset (from).indexOf (l) >= 0) out.push_back ({ l, l, 1.0 });
        out.insert (out.end(), rest);
        return out;
    }

    /** The documented tables (see above). */
    inline const std::vector<Table>& documented()
    {
        const double k = minus3dB;
        static const std::vector<Table> all {
            make ("5.1", "2.0", { { "M+030", "M+030", 1.0 }, { "M+030", "M+000", k }, { "M+030", "M+110", k },
                                  { "M-030", "M-030", 1.0 }, { "M-030", "M+000", k }, { "M-030", "M-110", k } }),
            make ("7.1.4", "5.1", { { "M+030", "M+030", 1.0 }, { "M+030", "U+045", k },
                                    { "M-030", "M-030", 1.0 }, { "M-030", "U-045", k },
                                    { "M+000", "M+000", 1.0 }, { "LFE1", "LFE1", 1.0 },
                                    { "M+110", "M+090", k }, { "M+110", "M+135", k }, { "M+110", "U+135", k },
                                    { "M-110", "M-090", k }, { "M-110", "M-135", k }, { "M-110", "U-135", k } }),
            make ("5.1.4", "5.1", { { "M+030", "M+030", 1.0 }, { "M+030", "U+030", k }, { "M-030", "M-030", 1.0 }, { "M-030", "U-030", k },
                                    { "M+000", "M+000", 1.0 }, { "LFE1", "LFE1", 1.0 },
                                    { "M+110", "M+110", 1.0 }, { "M+110", "U+110", k }, { "M-110", "M-110", 1.0 }, { "M-110", "U-110", k } }),
            make ("7.1", "5.1", { { "M+030", "M+030", 1.0 }, { "M-030", "M-030", 1.0 }, { "M+000", "M+000", 1.0 }, { "LFE1", "LFE1", 1.0 },
                                  { "M+110", "M+090", k }, { "M+110", "M+135", k }, { "M-110", "M-090", k }, { "M-110", "M-135", k } }),
            make ("9.1.4", "7.1.4", withOwn ("9.1.4", { { "M+000", "M+SC", k }, { "M+030", "M+SC", k }, { "M+000", "M-SC", k }, { "M-030", "M-SC", k } })),
            make ("9.1.6", "7.1.4", withOwn ("9.1.6", { { "M+030", "M+060", k }, { "M+090", "M+060", k }, { "M-030", "M-060", k }, { "M-090", "M-060", k },
                                                        { "U+045", "U+090", k }, { "U+135", "U+090", k }, { "U-045", "U-090", k }, { "U-135", "U-090", k } })),
            make ("22.2", "7.1.4", withOwn ("22.2", { { "M+030", "M+060", k }, { "M+090", "M+060", k }, { "M-030", "M-060", k }, { "M-090", "M-060", k },
                                                      { "M+135", "M+180", k }, { "M-135", "M+180", k },
                                                      { "U+045", "U+000", k }, { "U-045", "U+000", k },
                                                      { "U+045", "U+090", k }, { "U+135", "U+090", k }, { "U-045", "U-090", k }, { "U-135", "U-090", k },
                                                      { "U+135", "U+180", k }, { "U-135", "U+180", k },
                                                      { "U+045", "T+000", 0.5 }, { "U-045", "T+000", 0.5 }, { "U+135", "T+000", 0.5 }, { "U-135", "T+000", 0.5 },
                                                      { "M+000", "B+000", k },
                                                      { "M+030", "B+045", k * between (45, 30, 90, true) }, { "M+090", "B+045", k * between (45, 30, 90, false) },
                                                      { "M-030", "B-045", k * between (45, 30, 90, true) }, { "M-090", "B-045", k * between (45, 30, 90, false) },
                                                      { "LFE1", "LFE2", k } })),
        };
        return all;
    }

    inline Matrix identity (int n)
    {
        Matrix m ((size_t) n, std::vector<double> ((size_t) n, 0.0));
        for (int i = 0; i < n; ++i) m[(size_t) i][(size_t) i] = 1.0;
        return m;
    }

    inline Matrix multiply (const Matrix& a, const Matrix& b)        // a (r x k) . b (k x c)
    {
        const size_t r = a.size(), k = b.size(), c = b.empty() ? 0 : b[0].size();
        Matrix m (r, std::vector<double> (c, 0.0));
        for (size_t i = 0; i < r; ++i)
            for (size_t j = 0; j < k && j < a[i].size(); ++j)
                if (a[i][j] != 0.0) for (size_t x = 0; x < c; ++x) m[i][x] += a[i][j] * b[j][x];
        return m;
    }

    /** The chain of tables from layout `from` down to `to` (fewest steps), or empty when there is none. */
    inline std::vector<const Table*> path (const std::vector<Table>& tables, const juce::String& from, const juce::String& to)
    {
        if (from == to) return {};
        std::vector<std::pair<juce::String, std::vector<const Table*>>> queue { { from, {} } };
        juce::StringArray seen { from };
        for (size_t q = 0; q < queue.size(); ++q)
        {
            const auto [at, via] = queue[q];
            for (auto& t : tables)
            {
                if (t.from != at || seen.contains (t.to)) continue;
                auto next = via;
                next.push_back (&t);
                if (t.to == to) return next;
                seen.add (t.to);
                queue.push_back ({ t.to, next });
            }
        }
        return {};
    }

    /** The product of the chain from `from` to `to`: to's channels x from's. False when no chain reaches `to`. */
    inline bool chain (const std::vector<Table>& tables, const juce::String& from, const juce::String& to, Matrix& out)
    {
        if (from == to) { out = identity (preset (from).channels()); return isPreset (from); }
        const auto p = path (tables, from, to);
        if (p.empty()) return false;
        out = p.front()->gains;
        for (size_t i = 1; i < p.size(); ++i) out = multiply (p[i]->gains, out);
        return true;
    }

    /** The speaker sets an output layout can be monitored on: itself, then every layout its tables reach. */
    inline juce::StringArray reachable (const std::vector<Table>& tables, const juce::String& from)
    {
        juce::StringArray out { from };
        for (int i = 0; i < out.size(); ++i)
            for (auto& t : tables) if (t.from == out[i] && ! out.contains (t.to)) out.add (t.to);
        return out;
    }

    /** Where each of `target`'s channels plays on the `host` layout's speakers: its LFE on an LFE, every other channel on
        the nearest host speaker by direction, each host speaker used once (-1: nowhere). */
    inline std::vector<int> placement (const Layout& target, const Layout& host)
    {
        std::vector<int> out ((size_t) target.channels(), -1);
        std::vector<bool> used ((size_t) host.channels(), false);
        // exact labels first, so a speaker both layouts share is always itself
        for (int t = 0; t < target.channels(); ++t)
        {
            const int h = host.indexOf (target.speakers[(size_t) t].label);
            if (h >= 0 && ! used[(size_t) h] && host.speakers[(size_t) h].lfe == target.speakers[(size_t) t].lfe) { out[(size_t) t] = h; used[(size_t) h] = true; }
        }
        for (int t = 0; t < target.channels(); ++t)
        {
            if (out[(size_t) t] >= 0) continue;
            const auto& ts = target.speakers[(size_t) t];
            const auto dir = render::cart (ts.azimuth, ts.elevation, 1.0);
            int best = -1;
            double bestDot = -2.0;
            for (int h = 0; h < host.channels(); ++h)
            {
                const auto& hs = host.speakers[(size_t) h];
                if (used[(size_t) h] || hs.lfe != ts.lfe) continue;
                const double d = ts.lfe ? 1.0 : render::dot (dir, render::cart (hs.azimuth, hs.elevation, 1.0));
                if (d > bestDot) { bestDot = d; best = h; }
            }
            if (best >= 0) { out[(size_t) t] = best; used[(size_t) best] = true; }
        }
        return out;
    }

    /** The monitor's matrix on the host's channels: the chain to `target`, placed on the host's speakers. */
    inline bool monitorMatrix (const std::vector<Table>& tables, const Layout& host, const juce::String& target, Matrix& out)
    {
        Matrix c;
        if (! isPreset (target) || ! chain (tables, host.id, target, c)) return false;
        const auto place = placement (preset (target), host);
        out.assign ((size_t) host.channels(), std::vector<double> ((size_t) host.channels(), 0.0));
        for (size_t t = 0; t < place.size(); ++t)
            if (place[t] >= 0) out[(size_t) place[t]] = c[t];
        return true;
    }

    //==============================================================================
    inline const juce::Identifier tablesType ("TKFOLDTABLES"), tableType ("TKFOLDTABLE"), gainType ("TKFOLDGAIN");

    /** The tables kept with the session (the monitor's state), the documented ones where none is kept. */
    inline std::vector<Table> fromState (const juce::ValueTree& monitorState)
    {
        auto tables = documented();
        const auto root = monitorState.getChildWithName (tablesType);
        for (const auto& t : root)
        {
            if (! t.hasType (tableType)) continue;
            for (auto& x : tables)
                if (x.from == t["from"].toString() && x.to == t["to"].toString())
                    for (const auto& g : t)
                        if (g.hasType (gainType)) x.set (g["to"].toString(), g["from"].toString(), (double) g["gain"]);
        }
        return tables;
    }

    /** One gain of one table, kept with the session (undoable through `um`). */
    inline void setGain (juce::ValueTree monitorState, const juce::String& from, const juce::String& to, const juce::String& toLabel,
                         const juce::String& fromLabel, double gain, juce::UndoManager* um)
    {
        auto root = monitorState.getChildWithName (tablesType);
        if (! root.isValid()) { root = juce::ValueTree (tablesType); monitorState.appendChild (root, um); }
        juce::ValueTree table;
        for (const auto& t : root) if (t.hasType (tableType) && t["from"].toString() == from && t["to"].toString() == to) table = t;
        if (! table.isValid())
        {
            table = juce::ValueTree (tableType);
            table.setProperty ("from", from, nullptr);
            table.setProperty ("to", to, nullptr);
            root.appendChild (table, um);
        }
        for (auto g : table)
            if (g["to"].toString() == toLabel && g["from"].toString() == fromLabel) { g.setProperty ("gain", gain, um); return; }
        juce::ValueTree g (gainType);
        g.setProperty ("to", toLabel, nullptr);
        g.setProperty ("from", fromLabel, nullptr);
        g.setProperty ("gain", gain, nullptr);
        table.appendChild (g, um);
    }

    /** Back to the documented tables. */
    inline void resetTables (juce::ValueTree monitorState, juce::UndoManager* um)
    {
        auto root = monitorState.getChildWithName (tablesType);
        if (root.isValid()) monitorState.removeChild (root, um);
    }
}
