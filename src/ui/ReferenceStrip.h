#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../engine/ReferenceAB.h"

/*  Window > Reference Strip (Build 52): a reference recording beside the mix. Load one, then A (the mix) or B (the
    reference) at the monitor, with the reference's loudness matched to the mix's (engine/ReferenceAB.h). The offset
    lines the reference up with the session: it starts at that session time. The session keeps the file, the offset
    and the match setting. */

namespace tonkori::ui
{
    class ReferencePanel : public juce::Component, private juce::Timer
    {
    public:
        struct Host
        {
            std::function<reference::Player*()> player;
            std::function<void()> load;                       // asks for a file
            std::function<double()> mixLufs;
            std::function<double()> getOffset;
            std::function<void (double)> setOffset;
            std::function<void (bool)> setMatching;
        };

        explicit ReferencePanel (Host h) : host (std::move (h))
        {
            setComponentID ("reference.strip");
            title.setFont (font (13.0f, true));
            title.setColour (juce::Label::textColourId, colours::text);
            addAndMakeVisible (title);
            for (auto* l : { &refInfo, &mixInfo, &gainInfo })
            {
                l->setFont (mono (12.0f));
                l->setColour (juce::Label::textColourId, colours::textDim);
                addAndMakeVisible (*l);
            }
            loadB.setButtonText ("Load Reference...");
            loadB.onClick = [this] { if (host.load) host.load(); };
            addAndMakeVisible (loadB);
            a.setButtonText ("A  Mix");
            b.setButtonText ("B  Reference");
            for (auto* x : { &a, &b })
            {
                x->setClickingTogglesState (true);
                x->setRadioGroupId (52007);
                x->setColour (juce::TextButton::buttonOnColourId, colours::accent);
                addAndMakeVisible (*x);
            }
            a.setToggleState (true, juce::dontSendNotification);
            a.onClick = [this] { if (auto* p = player()) p->listenB = false; };
            b.onClick = [this] { if (auto* p = player()) p->listenB = true; };
            match.setButtonText ("Match loudness");
            match.setToggleState (true, juce::dontSendNotification);
            match.onClick = [this] { if (host.setMatching) host.setMatching (match.getToggleState()); };
            addAndMakeVisible (match);
            offsetL.setText ("Starts at session time (s)", juce::dontSendNotification);
            offsetL.setColour (juce::Label::textColourId, colours::textDim);
            addAndMakeVisible (offsetL);
            offset.setInputRestrictions (10, "0123456789.");
            offset.setText (juce::String (host.getOffset ? host.getOffset() : 0.0, 2), false);
            offset.onReturnKey = offset.onFocusLost = [this] { if (host.setOffset) host.setOffset (offset.getText().getDoubleValue()); };
            addAndMakeVisible (offset);
            refresh();
            startTimerHz (5);
            setSize (360, 250);
        }

        void setB (bool on) { (on ? b : a).setToggleState (true, juce::sendNotification); }
        void refresh() { timerCallback(); }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (26);
            loadB.setBounds (top.removeFromRight (130));
            title.setBounds (top);
            r.removeFromTop (6);
            refInfo.setBounds (r.removeFromTop (20));
            mixInfo.setBounds (r.removeFromTop (20));
            gainInfo.setBounds (r.removeFromTop (20));
            r.removeFromTop (8);
            auto ab = r.removeFromTop (40);
            a.setBounds (ab.removeFromLeft (ab.getWidth() / 2).reduced (2, 0));
            b.setBounds (ab.reduced (2, 0));
            r.removeFromTop (8);
            match.setBounds (r.removeFromTop (24));
            auto off = r.removeFromTop (26);
            offsetL.setBounds (off.removeFromLeft (190));
            offset.setBounds (off.removeFromLeft (90));
        }

    private:
        Host host;
        juce::Label title, refInfo, mixInfo, gainInfo, offsetL;
        juce::TextButton loadB, a, b;
        juce::ToggleButton match;
        juce::TextEditor offset;

        reference::Player* player() { return host.player ? host.player() : nullptr; }

        static juce::String lufs (double v) { return std::isfinite (v) ? juce::String (v, 1) + " LUFS" : juce::String ("-"); }

        void timerCallback() override
        {
            auto* p = player();
            auto t = p != nullptr ? p->getTrack() : nullptr;
            title.setText (t != nullptr ? t->name : "No reference", juce::dontSendNotification);
            refInfo.setText (t != nullptr ? "Reference  " + lufs (t->lufs) + "   " + juce::String (t->seconds(), 1) + " s" : "Load a recording to compare the mix with.", juce::dontSendNotification);
            const double mix = host.mixLufs ? host.mixLufs() : -std::numeric_limits<double>::infinity();
            mixInfo.setText ("Mix        " + lufs (mix) + (std::isfinite (mix) ? "" : "  (play the session to measure)"), juce::dontSendNotification);
            const float g = p != nullptr ? p->gainDb.load() : 0.0f;
            gainInfo.setText (p != nullptr && p->matching.load() && t != nullptr ? "Reference  " + juce::String (g >= 0 ? "+" : "") + juce::String (g, 1) + " dB to match" : juce::String(),
                              juce::dontSendNotification);
            a.setEnabled (t != nullptr);
            b.setEnabled (t != nullptr);
            if (p != nullptr && p->listenB.load() != b.getToggleState()) (p->listenB.load() ? b : a).setToggleState (true, juce::dontSendNotification);
        }
    };
}
