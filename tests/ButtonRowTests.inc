// Included by EngineSelfTest.cpp. Two faults from the owner's Mac, 27 Dec (group 232). A crash: a click on Transform in the MIDI
// editor's panel switched Notes off, which ran Notes' own action, which built the panel again while the framework was still
// reading the panel's list of children. And a freeze of 16 s: drawing a waveform asked the disk about its file, and the
// session's disk had gone to sleep.

#include "midi/MidiEditor.h"
#include "ui/SpectralColour.h"

namespace buttonrowtest
{
    inline void pump (int ms = 1) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }
    /** As the mouse does it: through the button's own click, which switches the others of its row off. */
    inline void click (juce::Button& b) { b.triggerClick(); pump (10); }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        // ---- the framework: a button switched off by another may take components out of the panel, or delete them
        {
            juce::Component panel;
            juce::OwnedArray<juce::Component> extras;
            auto* before = extras.add (new juce::Component());
            panel.addAndMakeVisible (before);
            juce::TextButton a ("A"), b ("B"), c ("C");
            for (auto* x : { &a, &b, &c }) { x->setClickingTogglesState (true); x->setRadioGroupId (9); panel.addAndMakeVisible (x); }
            a.setToggleState (true, juce::dontSendNotification);
            int off = 0;
            a.onClick = [&] { if (! a.getToggleState() && ++off == 1) { b.setRadioGroupId (0); b.setToggleState (true, juce::dontSendNotification); b.setRadioGroupId (9, juce::dontSendNotification); extras.clear(); } };
            // (now A and B are both on: C has to switch both off, though A's action moves B along in the list)
            c.setToggleState (true, juce::sendNotification);
            check (c.getToggleState() && ! a.getToggleState() && ! b.getToggleState(), "A row of buttons: one whose action takes a component out of the panel, and the rest of the row is still switched off");

            // and one whose action deletes much of the panel, others of its own row too, and makes it again
            juce::OwnedArray<juce::Component> made;
            auto fill = [&]
            {
                made.clear();
                for (int i = 0; i < 40; ++i)
                {
                    auto* x = made.add (i % 2 == 0 ? new juce::Component() : static_cast<juce::Component*> (new juce::TextButton ("x")));
                    if (auto* t = dynamic_cast<juce::TextButton*> (x)) { t->setClickingTogglesState (true); t->setRadioGroupId (9); }
                    panel.addAndMakeVisible (x);
                }
            };
            fill();
            a.onClick = b.onClick = c.onClick = fill;
            int right = 0;
            for (int i = 0; i < 60; ++i) { auto& x = i % 3 == 0 ? a : i % 3 == 1 ? b : c; click (x); right += x.getToggleState() && (a.getToggleState() + b.getToggleState() + c.getToggleState()) == 1; }
            check (right == 60, "A row of buttons: each click builds the panel again, 60 clicks, one button on after each (" + juce::String (right) + ")");
        }

        // ---- the MIDI editor's panel, clicked
        {
            auto edit = te::createEmptyEdit (engine, dir.getChildFile ("button-row.tki"));
            edit->ensureNumberOfAudioTracks (1);
            te::MidiClip::Ptr clip = te::getAudioTracks (*edit).getFirst()->insertMIDIClip ({ te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, nullptr);
            for (int i = 0; i < 8; ++i) clip->getSequence().addNote (60 + i, te::BeatPosition::fromBeats (i), te::BeatDuration::fromBeats (1.0), 90, 0, nullptr);
            tonkori::midiedit::MidiEditor editor (*clip, tonkori::midiedit::View::piano);
            editor.setSize (1240, 680);
            editor.setVisible (true);
            auto& panel = editor.getPanel();
            auto tab = [&] (const juce::String& name) -> juce::Button* { for (auto* c : panel.getChildren()) if (auto* b = dynamic_cast<juce::Button*> (c)) if (b->getButtonText() == name) return b; return nullptr; };
            int right = 0, most = 0, clicks = 0;
            for (int round = 0; round < 20; ++round)
                for (auto [name, which] : std::vector<std::pair<const char*, int>> { { "Transform", 1 }, { "Notes", 0 }, { "Generate", 2 }, { "Transform", 1 }, { "Generate", 2 }, { "Notes", 0 } })
                {
                    auto* b = tab (name);
                    if (b == nullptr) continue;
                    const int built = panel.timesBuilt;
                    click (*b);
                    ++clicks;
                    most = juce::jmax (most, panel.timesBuilt - built);
                    right += panel.getTab() == which && b->getToggleState();
                }
            check (clicks == 120 && right == 120, "MIDI editor's panel: Notes, Transform and Generate clicked 120 times, each shown (" + juce::String (right) + " of " + juce::String (clicks) + ")");
            check (most == 1, "MIDI editor's panel: a click builds it once, for the page clicked, not for the page it leaves too (at most " + juce::String (most) + ")");
        }

        // ---- a waveform's colours, its file on a disk that sleeps
        {
            namespace sp = tonkori::ui::spectral;
            const auto file = dir.getChildFile ("sleeper.wav");
            juce::AudioBuffer<float> tone (1, 48000);
            for (int i = 0; i < tone.getNumSamples(); ++i) tone.setSample (0, i, 0.3f * std::sin ((float) i * 0.05f));
            writeWav (file, tone, 48000.0, 24);
            sp::Cache cache (engine);
            std::atomic<int> asked { 0 }, onThisThread { 0 };
            std::atomic<juce::int64> stamp { 1 };
            const auto here = juce::Thread::getCurrentThreadId();
            cache.stampOf = [&] (const juce::File&) { ++asked; if (juce::Thread::getCurrentThreadId() == here) ++onThisThread; juce::Thread::sleep (300); return stamp.load(); };
            double longest = 0.0;
            auto get = [&] { const auto t = juce::Time::getMillisecondCounterHiRes(); auto a = cache.get (file); longest = std::max (longest, juce::Time::getMillisecondCounterHiRes() - t); return a; };
            auto until = [&] (std::function<bool()> done) { for (int i = 0; i < 400 && ! done(); ++i) pump (10); return done(); };
            for (int i = 0; i < 50; ++i) get();
            check (onThisThread == 0 && longest < 50.0, "Waveform colours: drawing never waits for the disk (50 times, the longest " + juce::String (longest, 1) + " ms, with a disk that takes 300 ms to answer)");
            check (until ([&] { auto a = get(); return a != nullptr && a->complete; }), "Waveform colours: they come once the disk has answered");
            const auto first = get();
            check (asked == 1, "Waveform colours: the disk is asked once, not at every draw (" + juce::String (asked.load()) + ")");
            stamp = 2; cache.askAgainAfterMs = 0.0;
            check (until ([&] { auto a = get(); return a != nullptr && a != first && a->complete; }), "Waveform colours: a file that changed is read again, the old colours shown meanwhile");
            stamp = 0;
            check (until ([&] { return get() == nullptr; }), "Waveform colours: none for a file that is gone");
            check (onThisThread == 0, "Waveform colours: and none of it on the interface's thread");
        }
    }
}
