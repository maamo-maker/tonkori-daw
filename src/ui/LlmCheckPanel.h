#pragma once

#include <JuceHeader.h>
#include "Theme.h"
#include "../llm/LlmCheck.h"

/*  Help > Tonkori LLM > Check This Mac: loads Quick, asks one fixed question, and shows (and writes down) what this Mac
    did. The report is a text file in the drive's exam folder, to read here, copy, or show in the Finder. */

namespace tonkori::ui
{
    class LlmCheckPanel : public juce::Component, private juce::Timer
    {
    public:
        LlmCheckPanel (std::shared_ptr<llm::Service> s, juce::String buildName, std::shared_ptr<llm::Librarian> l = {}) : service (std::move (s)), library (std::move (l)), build (std::move (buildName)), work (std::make_shared<Work>())
        {
            setComponentID ("llm.check");
            line.setFont (font (13.0f));
            line.setColour (juce::Label::textColourId, colours::text);
            line.setText ("Loads Quick, asks it one question, searches each shelf of the library twice, and writes down what this Mac did. The first time, every byte of its file is checked, which takes a minute or more from a spinning drive.", juce::dontSendNotification);
            line.setJustificationType (juce::Justification::topLeft);
            line.setMinimumHorizontalScale (1.0f);
            addAndMakeVisible (line);
            text.setMultiLine (true); text.setReadOnly (true); text.setScrollbarsShown (true); text.setCaretVisible (false);
            text.setFont (mono (12.5f));
            addAndMakeVisible (text);
            go.setButtonText ("Check"); go.setComponentID ("llm.check.go");
            go.onClick = [this] { if (running()) work->stop = true; else run(); };
            copy.setButtonText ("Copy");
            copy.onClick = [this] { juce::SystemClipboard::copyTextToClipboard (text.getText()); };
            reveal.setButtonText ("Show the file");
            reveal.onClick = [this] { file.revealToUser(); };
            for (auto* b : { &go, &copy, &reveal }) addAndMakeVisible (b);
            copy.setEnabled (false); reveal.setEnabled (false);
            setSize (680, 560);
        }
        ~LlmCheckPanel() override { work->stop = true; }

        bool running() const { return work->running; }
        juce::String reportText() const { return text.getText(); }

        void run()
        {
            if (service == nullptr || running()) return;
            work = std::make_shared<Work>();
            work->running = true;
            go.setButtonText ("Stop");
            text.clear();
            startTimer (120);
            std::thread ([s = service, lib = library, w = work, b = build, safe = juce::Component::SafePointer<LlmCheckPanel> (this)]
            {
                const auto r = llm::checkThisMac (*s, b, [w] { return w->stop.load(); }, [w] (const juce::String& l, double f) { const juce::ScopedLock sl (w->lock); w->line = l; w->fraction = f; }, lib.get());
                juce::MessageManager::callAsync ([r, w, safe] { w->running = false; if (safe != nullptr) safe->finished (r); });
            }).detach();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            if (! running()) return;
            auto bar = getLocalBounds().reduced (14).removeFromTop (54).removeFromBottom (2).toFloat();
            g.setColour (colours::line); g.fillRect (bar);
            if (fraction >= 0.0) { g.setColour (colours::accent); g.fillRect (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, fraction))); }
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            line.setBounds (r.removeFromTop (50)); r.removeFromTop (12);
            auto foot = r.removeFromBottom (28); r.removeFromBottom (8);
            go.setBounds (foot.removeFromRight (90)); foot.removeFromRight (6);
            copy.setBounds (foot.removeFromLeft (80)); foot.removeFromLeft (6);
            reveal.setBounds (foot.removeFromLeft (120));
            text.setBounds (r);
        }

    private:
        struct Work
        {
            std::atomic<bool> stop { false }, running { false };
            juce::CriticalSection lock;
            juce::String line;
            double fraction = -1.0;
        };
        std::shared_ptr<llm::Service> service;
        std::shared_ptr<llm::Librarian> library;
        juce::String build;
        std::shared_ptr<Work> work;
        juce::Label line;
        juce::TextEditor text;
        juce::TextButton go, copy, reveal;
        juce::File file;
        double fraction = -1.0;

        void timerCallback() override
        {
            const juce::ScopedLock sl (work->lock);
            if (work->line.isNotEmpty()) line.setText (work->line, juce::dontSendNotification);
            fraction = work->fraction;
            repaint (getLocalBounds().removeFromTop (80));
        }
        void finished (const llm::Report& r)
        {
            stopTimer();
            go.setButtonText ("Check again");
            file = r.file;
            text.setText (r.text, false);
            line.setText (r.problem == "Stopped." ? juce::String ("Stopped.") : r.file == juce::File() ? "Not finished: " + r.problem
                          : "Done" + (r.problem.isNotEmpty() ? ", with a problem: " + r.problem : juce::String (".")) + "  The report is " + r.file.getFileName() + ", in the folder \"" + r.file.getParentDirectory().getFileName() + "\".", juce::dontSendNotification);
            copy.setEnabled (r.text.isNotEmpty()); reveal.setEnabled (r.file.existsAsFile());
            repaint();
        }
    };
}
