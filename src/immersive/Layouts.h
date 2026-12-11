#pragma once

#include <JuceHeader.h>
#include <vector>

/*  Tonkori Immersive: speaker layouts (phase 1, Build 53; docs/DESIGN-IMMERSIVE.md).

    Positions follow ITU-R BS.2051 and the ADM (BS.2076): azimuth in degrees, 0 straight ahead and positive to the
    left; elevation in degrees, positive up; distance 1 on the speaker sphere. The presets carry BS.2051's labels,
    positions and channel order as EAR (the BS.2127 reference) lists them; 9.1.6 is Tonkori's own (7.1.4's speakers,
    then the wides M+-060 and the side heights U+-090). A custom layout takes any speaker count and positions. The
    output layout's speakers also carry their monitor calibration: trim, delay and mute. */

namespace tonkori::immersive
{
    struct Speaker
    {
        juce::String label;
        double azimuth = 0, elevation = 0, distance = 1;
        bool lfe = false;
        float trimDb = 0;           // calibration (the monitor stage)
        double delayMs = 0;
        bool muted = false;
        // an ADM DirectSpeakers channel's bounds (BS.2076: a position with bound="min" and "max"), used by BS.2127's
        // direct-speakers path to find a speaker inside them; unbounded, each range is the position itself
        bool bounded = false;
        double azimuthMin = 0, azimuthMax = 0, elevationMin = 0, elevationMax = 0, distanceMin = 1, distanceMax = 1;

        double azMin() const   { return bounded ? azimuthMin : azimuth; }
        double azMax() const   { return bounded ? azimuthMax : azimuth; }
        double elMin() const   { return bounded ? elevationMin : elevation; }
        double elMax() const   { return bounded ? elevationMax : elevation; }
        double distMin() const { return bounded ? distanceMin : distance; }
        double distMax() const { return bounded ? distanceMax : distance; }

        bool operator== (const Speaker& o) const
        {
            return label == o.label && azimuth == o.azimuth && elevation == o.elevation && distance == o.distance && lfe == o.lfe
                   && trimDb == o.trimDb && delayMs == o.delayMs && muted == o.muted && bounded == o.bounded
                   && (! bounded || (azimuthMin == o.azimuthMin && azimuthMax == o.azimuthMax && elevationMin == o.elevationMin
                                     && elevationMax == o.elevationMax && distanceMin == o.distanceMin && distanceMax == o.distanceMax));
        }
    };

    inline const juce::Identifier layoutType ("TKLAYOUT"), speakerType ("TKSPEAKER");

    struct Layout
    {
        juce::String id, name, bs2051;      // bs2051: the system's name ("4+7+0"), empty for Tonkori's own and custom ones
        std::vector<Speaker> speakers;

        int channels() const { return (int) speakers.size(); }
        int indexOf (const juce::String& label) const
        {
            for (size_t i = 0; i < speakers.size(); ++i) if (speakers[i].label == label) return (int) i;
            return -1;
        }
        bool operator== (const Layout& o) const { return id == o.id && name == o.name && bs2051 == o.bs2051 && speakers == o.speakers; }
        bool operator!= (const Layout& o) const { return ! (*this == o); }

        juce::ValueTree toState() const
        {
            juce::ValueTree v (layoutType);
            v.setProperty ("id", id, nullptr);
            v.setProperty ("name", name, nullptr);
            if (bs2051.isNotEmpty()) v.setProperty ("bs2051", bs2051, nullptr);
            for (auto& s : speakers)
            {
                juce::ValueTree sp (speakerType);
                sp.setProperty ("label", s.label, nullptr);
                sp.setProperty ("az", s.azimuth, nullptr);
                sp.setProperty ("el", s.elevation, nullptr);
                if (s.distance != 1.0) sp.setProperty ("dist", s.distance, nullptr);
                if (s.lfe) sp.setProperty ("lfe", true, nullptr);
                if (s.trimDb != 0.0f) sp.setProperty ("trim", s.trimDb, nullptr);
                if (s.delayMs != 0.0) sp.setProperty ("delay", s.delayMs, nullptr);
                if (s.muted) sp.setProperty ("mute", true, nullptr);
                if (s.bounded)
                    sp.setProperty ("bounds", juce::StringArray { juce::String (s.azimuthMin), juce::String (s.azimuthMax), juce::String (s.elevationMin),
                                                                  juce::String (s.elevationMax), juce::String (s.distanceMin), juce::String (s.distanceMax) }.joinIntoString (" "), nullptr);
                v.appendChild (sp, nullptr);
            }
            return v;
        }

        static Layout fromState (const juce::ValueTree& v)
        {
            Layout l;
            l.id = v["id"].toString();
            l.name = v["name"].toString();
            l.bs2051 = v["bs2051"].toString();
            for (const auto& sp : v)
            {
                if (! sp.hasType (speakerType)) continue;
                Speaker s;
                s.label = sp["label"].toString();
                s.azimuth = (double) sp["az"];
                s.elevation = (double) sp["el"];
                s.distance = (double) sp.getProperty ("dist", 1.0);
                s.lfe = (bool) sp.getProperty ("lfe", false);
                s.trimDb = (float) (double) sp.getProperty ("trim", 0.0);
                s.delayMs = (double) sp.getProperty ("delay", 0.0);
                s.muted = (bool) sp.getProperty ("mute", false);
                if (sp.hasProperty ("bounds"))
                {
                    juce::StringArray b;
                    b.addTokens (sp["bounds"].toString(), " ", {});
                    if (b.size() == 6)
                    {
                        s.bounded = true;
                        s.azimuthMin = b[0].getDoubleValue(); s.azimuthMax = b[1].getDoubleValue();
                        s.elevationMin = b[2].getDoubleValue(); s.elevationMax = b[3].getDoubleValue();
                        s.distanceMin = b[4].getDoubleValue(); s.distanceMax = b[5].getDoubleValue();
                    }
                }
                l.speakers.push_back (s);
            }
            return l;
        }
    };

    namespace detail
    {
        struct S { const char* label; double az, el; bool lfe; };
        inline Layout make (const char* id, const char* bs2051, std::initializer_list<S> list)
        {
            Layout l;
            l.id = id; l.name = id; l.bs2051 = bs2051;
            for (auto& s : list) { Speaker sp; sp.label = s.label; sp.azimuth = s.az; sp.elevation = s.el; sp.lfe = s.lfe; l.speakers.push_back (sp); }
            return l;
        }
    }

    /** The eight presets: 2.0, 5.1, 7.1, 5.1.4, 7.1.4, 9.1.4, 9.1.6 and 22.2. */
    inline const std::vector<Layout>& presets()
    {
        using detail::make;
        static const std::vector<Layout> all {
            make ("2.0", "0+2+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false } }),
            make ("5.1", "0+5+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                    { "M+110", 110, 0, false }, { "M-110", -110, 0, false } }),
            make ("7.1", "0+7+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                    { "M+090", 90, 0, false }, { "M-090", -90, 0, false }, { "M+135", 135, 0, false }, { "M-135", -135, 0, false } }),
            make ("5.1.4", "4+5+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+110", 110, 0, false }, { "M-110", -110, 0, false }, { "U+030", 30, 30, false }, { "U-030", -30, 30, false },
                                      { "U+110", 110, 30, false }, { "U-110", -110, 30, false } }),
            make ("7.1.4", "4+7+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+090", 90, 0, false }, { "M-090", -90, 0, false }, { "M+135", 135, 0, false }, { "M-135", -135, 0, false },
                                      { "U+045", 45, 30, false }, { "U-045", -45, 30, false }, { "U+135", 135, 30, false }, { "U-135", -135, 30, false } }),
            make ("9.1.4", "4+9+0", { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+090", 90, 0, false }, { "M-090", -90, 0, false }, { "M+135", 135, 0, false }, { "M-135", -135, 0, false },
                                      { "U+045", 45, 30, false }, { "U-045", -45, 30, false }, { "U+135", 135, 30, false }, { "U-135", -135, 30, false },
                                      { "M+SC", 15, 0, false }, { "M-SC", -15, 0, false } }),
            make ("9.1.6", "",      { { "M+030", 30, 0, false }, { "M-030", -30, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+090", 90, 0, false }, { "M-090", -90, 0, false }, { "M+135", 135, 0, false }, { "M-135", -135, 0, false },
                                      { "U+045", 45, 30, false }, { "U-045", -45, 30, false }, { "U+135", 135, 30, false }, { "U-135", -135, 30, false },
                                      { "M+060", 60, 0, false }, { "M-060", -60, 0, false }, { "U+090", 90, 30, false }, { "U-090", -90, 30, false } }),
            make ("22.2", "9+10+3", { { "M+060", 60, 0, false }, { "M-060", -60, 0, false }, { "M+000", 0, 0, false }, { "LFE1", 45, -30, true },
                                      { "M+135", 135, 0, false }, { "M-135", -135, 0, false }, { "M+030", 30, 0, false }, { "M-030", -30, 0, false },
                                      { "M+180", 180, 0, false }, { "LFE2", -45, -30, true }, { "M+090", 90, 0, false }, { "M-090", -90, 0, false },
                                      { "U+045", 45, 30, false }, { "U-045", -45, 30, false }, { "U+000", 0, 30, false }, { "T+000", 0, 90, false },
                                      { "U+135", 135, 30, false }, { "U-135", -135, 30, false }, { "U+090", 90, 30, false }, { "U-090", -90, 30, false },
                                      { "U+180", 180, 30, false }, { "B+000", 0, -30, false }, { "B+045", 45, -30, false }, { "B-045", -45, -30, false } }),
        };
        return all;
    }

    /** A preset by its id ("7.1.4"); the 2.0 preset when there is none. */
    inline const Layout& preset (const juce::String& id)
    {
        for (auto& l : presets()) if (l.id == id) return l;
        return presets().front();
    }

    inline bool isPreset (const juce::String& id)
    {
        for (auto& l : presets()) if (l.id == id) return true;
        return false;
    }
}
