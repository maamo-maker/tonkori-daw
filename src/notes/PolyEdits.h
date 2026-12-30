#pragma once

#include "notes/Poly.h"

/*  Every voice: the notes found in a clip, with what was changed of each. The edits outlive the notes: finding them again (a
    session opened, the clip divided into its layers or put back into one) gives each edit its note back, and an edit whose note is
    not there is kept, and saved, until it is. (It was thrown away without a word, and the next Save made that lasting: a session
    opened on a Mac without the stem models lost the edits of every layer but one.) No UI, no plug-in code: tested headless. */
namespace tonkori::notes::poly
{
    class PolyEdits
    {
    public:
        /** An edit without its note. */
        struct Waiting
        {
            bool layered = false;            // found in the clip's layers, or in the mix as one
            int layer = 0, pitch = 60;
            double start = 0, shift = 0;
            float gain = 0;
            bool muted = false;
            std::array<float, maxHarm> harm {};
        };

        std::vector<PolyNote> notes;         // each with its layer
        std::vector<float> gains;            // a level per layer
        std::vector<Waiting> waiting;

        /** The notes that were found, in layers or in the mix as one, with the edits there are for them. */
        void found (const std::vector<Analysis>& layers, bool inLayers)
        {
            putAway();
            layered = inLayers;
            notes.clear();
            for (auto& a : layers) for (auto& n : a.notes) notes.push_back (n);
            gains = away[layered ? 1 : 0];
            gains.resize (layers.size(), 0.0f);

            std::vector<Waiting> left;
            for (auto& w : waiting)
            {
                PolyNote* best = nullptr;
                double near = 0.03;                                     // seconds
                if (w.layered == layered)
                    for (auto& n : notes)
                        if (n.layer == w.layer && n.pitch == w.pitch && ! n.edited() && std::abs (n.start - w.start) < near) { best = &n; near = std::abs (n.start - w.start); }
                if (best == nullptr) { left.push_back (w); continue; }
                best->shift = w.shift; best->gainDb = w.gain; best->muted = w.muted; best->harmDb = w.harm;
            }
            waiting = std::move (left);
        }

        /** The edits that wait for notes found as these were (in layers, or in the mix): how many of them are not heard. */
        int unheard() const { return (int) waiting.size(); }

        bool any() const
        {
            for (auto& n : notes) if (n.edited()) return true;
            for (auto g : gains) if (std::abs (g) > 1.0e-4f) return true;
            return ! waiting.empty() || std::any_of (away[0].begin(), away[0].end(), loud) || std::any_of (away[1].begin(), away[1].end(), loud);
        }

        /** Every note as it was found. */
        void reset()
        {
            for (auto& n : notes) { n.shift = 0; n.gainDb = 0; n.harmDb = {}; n.muted = false; }
            std::fill (gains.begin(), gains.end(), 0.0f);
            waiting.clear();
            away[0].clear(); away[1].clear();
        }

        std::unique_ptr<juce::XmlElement> toXml() const
        {
            auto pe = std::make_unique<juce::XmlElement> ("PolyEdits");
            auto all = *this;
            all.putAway();
            pe->setAttribute ("layered", layered);
            for (auto& w : all.waiting)
            {
                auto* e = pe->createNewChildElement ("E");
                e->setAttribute ("layered", w.layered);
                e->setAttribute ("layer", w.layer); e->setAttribute ("pitch", w.pitch); e->setAttribute ("start", w.start);
                e->setAttribute ("shift", w.shift); e->setAttribute ("gain", (double) w.gain); e->setAttribute ("muted", w.muted);
                juce::StringArray h;
                for (auto v : w.harm) h.add (juce::String (v, 2));
                e->setAttribute ("harm", h.joinIntoString (","));
            }
            const auto list = [] (const std::vector<float>& v) { juce::StringArray g; for (auto x : v) g.add (juce::String (x, 2)); return g.joinIntoString (","); };
            pe->setAttribute ("layerGains", list (all.away[layered ? 1 : 0]));
            if (! all.away[layered ? 0 : 1].empty()) pe->setAttribute ("otherGains", list (all.away[layered ? 0 : 1]));
            return pe;
        }

        /** `askedLayers`: how the clip was set, for edits stored before they said themselves what they were made in. */
        void fromXml (const juce::XmlElement& pe, bool askedLayers)
        {
            *this = {};
            const auto list = [&pe] (const char* name)
            {
                std::vector<float> v;
                for (auto& s : juce::StringArray::fromTokens (pe.getStringAttribute (name), ",", "")) v.push_back (s.getFloatValue());
                return v;
            };
            const auto mine = list ("layerGains");
            layered = pe.getBoolAttribute ("layered", mine.empty() ? askedLayers : mine.size() > 1);
            away[layered ? 1 : 0] = mine;
            away[layered ? 0 : 1] = list ("otherGains");
            for (auto* e : pe.getChildWithTagNameIterator ("E"))
            {
                Waiting w { e->getBoolAttribute ("layered", layered), e->getIntAttribute ("layer"), e->getIntAttribute ("pitch"), e->getDoubleAttribute ("start"),
                            e->getDoubleAttribute ("shift"), (float) e->getDoubleAttribute ("gain"), e->getBoolAttribute ("muted"), {} };
                const auto h = juce::StringArray::fromTokens (e->getStringAttribute ("harm"), ",", "");
                for (int i = 0; i < juce::jmin (maxHarm, h.size()); ++i) w.harm[(size_t) i] = h[i].getFloatValue();
                waiting.push_back (w);
            }
        }

    private:
        bool layered = false;
        std::array<std::vector<float>, 2> away;      // the levels of the layers, the mix's [0] and the layers' own [1], while the other is shown

        static bool loud (float g) { return std::abs (g) > 1.0e-4f; }

        /** The notes' edits and the levels, apart from the notes. */
        void putAway()
        {
            for (auto& n : notes)
                if (n.edited()) waiting.push_back ({ layered, n.layer, n.pitch, n.start, n.shift, n.gainDb, n.muted, n.harmDb });
            notes.clear();
            if (! gains.empty()) away[layered ? 1 : 0] = gains;
            gains.clear();
        }
    };
}
