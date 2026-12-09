// Included by EngineSelfTest.cpp. Build 42: a track's name from a dropped file's name.
#include "model/InstrumentNames.h"

namespace namestest
{
    inline void tests()
    {
        struct Case { const char* file; const char* name; };
        const Case cases[] {
            { "KICK_IN_take03", "Kick In" }, { "Kick Out", "Kick Out" }, { "kickIn", "Kick In" }, { "bass drum", "Kick" },
            { "SNR_top", "Snare Top" }, { "Snare Bottom 2", "Snare Bottom" }, { "HH", "Hi-Hat" }, { "hi-hat", "Hi-Hat" },
            { "Tom2", "Tom 2" }, { "floor tom", "Floor Tom" }, { "OH L", "Overhead L" }, { "L_Overhead", "Overhead L" }, { "Room R", "Room R" },
            { "gtr2_amp", "Guitar 2 Amp" }, { "Bass DI", "Bass DI" }, { "BassAmp", "Bass Amp" }, { "Ac Gtr", "Acoustic Guitar" },
            { "Lead Vox comp", "Lead Vocal" }, { "BV_harmony-L", "Backing Vocal" }, { "Vocal_03_final", "Vocal" }, { "Rhodes", "Rhodes" }, { "B3 organ", "Organ" },
            { "Violins I", "Violins" }, { "Vc", "Cello" }, { "Horn 1", "Horn 1" }, { "Decca Tree L", "Tree" }, { "Host", "Host" }, { "DX_scene12", "Dialogue" },
            { "808", "808" }, { "Synth Bass", "Synth Bass" }, { "Pads", "Pads" },
        };
        juce::StringArray bad;
        for (auto& c : cases)
        {
            const auto f = tonkori::names::fromFileName (c.file);
            const auto got = f ? f->name : juce::String ("(nothing)");
            if (got != c.name) bad.add (juce::String (c.file) + " -> " + got);
        }
        check (bad.isEmpty(), "Names: " + juce::String ((int) std::size (cases)) + " file names give their instrument, with mic and side (KICK_IN_take03 is Kick In, gtr2_amp is Guitar 2 Amp)"
                                  + (bad.isEmpty() ? juce::String() : ": " + bad.joinIntoString ("; ")));

        juce::StringArray falsePositives;
        for (auto* n : { "ambient wash", "hatch door", "Session 2026-12-09", "bounce final v3", "sunset", "Untitled", "Interlude" })
            if (auto f = tonkori::names::fromFileName (n)) falsePositives.add (juce::String (n) + " -> " + f->name);
        check (falsePositives.isEmpty(), "Names: whole words only; no instrument read into ambient, hatch, a date or a bounce" + (falsePositives.isEmpty() ? juce::String() : ": " + falsePositives.joinIntoString ("; ")));

        check (tonkori::names::plainName ("sunset_take04_final") == "Sunset" && tonkori::names::plainName ("my-new-idea 2") == "My Idea",
               "Names: with nothing recognised, the question offers a plain name (sunset_take04_final is " + tonkori::names::plainName ("sunset_take04_final") + ")");
        auto kick = tonkori::names::fromFileName ("Kick In"), vox = tonkori::names::fromFileName ("Lead Vocal");
        check (kick && vox && kick->colour == 4 && vox->colour == 7, "Names: the track takes its family's color (drums, voices), as in the templates");
    }
}
