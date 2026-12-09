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

namespace finetest
{
    inline void tests()
    {
        tonkori::ui::FineSlider k;
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setRange (-60.0, 12.0, 0.0);
        k.setValue (-3.0, juce::dontSendNotification);
        k.setSize (60, 60);
        int starts = 0, ends = 0;
        k.onDragStart = [&] { ++starts; };
        k.onDragEnd = [&] { ++ends; };
        auto source = juce::Desktop::getInstance().getMainMouseSource();
        auto drag = [&] (juce::ModifierKeys m, float up)
        {
            const juce::Point<float> from (30, 30), to (30, 30 - up);
            auto ev = [&] (juce::Point<float> p, bool dragged)
            {
                return juce::MouseEvent (source, p, m.withFlags (juce::ModifierKeys::leftButtonModifier), juce::MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                                         &k, &k, juce::Time::getCurrentTime(), from, juce::Time::getCurrentTime(), 1, dragged);
            };
            k.mouseDown (ev (from, false));
            const double afterClick = k.getValue();
            k.mouseDrag (ev (to, true));
            k.mouseUp (ev (to, true));
            return std::pair<double, double> { afterClick, k.getValue() };
        };
        const auto tenth = drag (juce::ModifierKeys (juce::ModifierKeys::altModifier), 40.0f);                                  // 10 steps
        const double after1 = tenth.second;
        const auto hundredth = drag (juce::ModifierKeys (juce::ModifierKeys::altModifier | juce::ModifierKeys::commandModifier), 40.0f);
        check (std::abs (tenth.first + 3.0) < 1e-9 && std::abs (after1 + 2.0) < 1e-9 && std::abs (hundredth.first - after1) < 1e-9 && std::abs (hundredth.second + 1.9) < 1e-9
                   && starts == 2 && ends == 2,
               "Knobs: Option-drag moves in steps of 0.1 (-3.0 up 40 px is " + juce::String (after1, 2) + "), Option-Command-drag in 0.01 (then " + juce::String (hundredth.second, 2)
                   + "); the click itself moves nothing; each drag is one gesture");
        k.setSliderStyle (juce::Slider::LinearVertical);
        k.setRange (0.0, 1.0, 0.1);
        k.setValue (0.5, juce::dontSendNotification);
        const auto coarse = drag (juce::ModifierKeys (juce::ModifierKeys::altModifier | juce::ModifierKeys::commandModifier), 8.0f);    // 2 steps of 0.01, on a control that only takes 0.1
        check (std::abs (coarse.second - 0.5) < 1e-9 || std::abs (coarse.second - 0.6) < 1e-9, "Knobs: a control with its own coarser resolution keeps it");
    }
}
