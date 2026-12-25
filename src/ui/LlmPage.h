#pragma once

#include "../llm/Awake.h"
#include <JuceHeader.h>
#include "Theme.h"
#include "../llm/LlmService.h"
#include "../net/Gate.h"

/*  Settings > AI: Tonkori LLM's folder, its models, the copy of each kept on this Mac, and how it behaves beside the
    session. Everything here is a click; the names are Tonkori's (the weights behind them are under Help > Licences). */

namespace tonkori::ui
{
    class LlmPage : public juce::Component, private juce::Timer
    {
    public:
        LlmPage (std::shared_ptr<llm::Service> s, std::function<void()> checkThisMac, std::function<void (bool)> setUnplugged = {})
            : service (std::move (s)), check (std::move (checkThisMac)), switchTo (std::move (setUnplugged))
        {
            setComponentID ("settings.ai");
            auto label = [this] (juce::Label& l, const juce::String& text, float size, juce::Colour c)
            {
                l.setText (text, juce::dontSendNotification);
                l.setFont (font (size));
                l.setColour (juce::Label::textColourId, c);
                l.setJustificationType (juce::Justification::topLeft);
                l.setBorderSize ({});
                l.setMinimumHorizontalScale (1.0f);
                addAndMakeVisible (l);
            };
            label (title, "Tonkori LLM", 17.0f, colours::text);
            title.setFont (fontMedium (17.0f));
            label (about, "The Assistant's own model, on this Mac. In Local it answers any question, and reads the open session when the question is about it. "
                          "Nothing it is asked leaves the Mac.", 12.5f, colours::textDim);
            unplugged.setButtonText ("Unplugged");
            unplugged.setComponentID ("settings.ai.unplugged");
            unplugged.setTooltip ("Nothing in Tonkori opens a connection that leaves this Mac: no Claude, no downloads, no web pages, no Ableton Link. Third-party plug-ins have their own connections, which Tonkori cannot close.");
            unplugged.setToggleState (net::unplugged(), juce::dontSendNotification);
            unplugged.onClick = [this] { if (switchTo) switchTo (unplugged.getToggleState()); else net::setUnplugged (unplugged.getToggleState()); update(); };
            addAndMakeVisible (unplugged);
            label (unpluggedNote, "Nothing leaves this Mac. Tonkori LLM goes on answering. (Plug-ins from other makers have their own connections.)", 12.0f, colours::textDim);
            if (service == nullptr) { label (where, "Not in this copy of Tonkori.", 12.5f, colours::textDim); return; }

            label (folderName, "Folder", 12.5f, colours::textDim);
            label (where, {}, 12.0f, colours::text);
            where.setFont (mono (12.0f));
            choose.setButtonText ("Folder" + dots());
            choose.setComponentID ("settings.ai.folder");
            choose.setTooltip ("The drive, or a folder on it, with Tonkori LLM's model files: at its top, or in a folder called models");
            choose.onClick = [this] { chooseFolder(); };
            addAndMakeVisible (choose);
            haveFile.setButtonText ("I have the file" + dots());
            haveFile.setComponentID ("settings.ai.havefile");
            haveFile.setTooltip ("A model file you downloaded. It is kept only if it is exactly the file Tonkori knows (its SHA-256), and put in the folder with its licence.");
            haveFile.onClick = [this] { chooseFile(); };
            addAndMakeVisible (haveFile);

            for (auto& m : service->list())
                if (m.id == "quick" || m.id == "deep" || m.id == "search")
                {
                    auto* r = rows.add (new Row());
                    r->model = &m;
                    label (r->name, m.name, 13.5f, colours::text);
                    r->name.setFont (fontMedium (13.5f));
                    label (r->use, m.role == llm::Role::search ? "Small. It answers nothing: it finds the library's passages by what they mean, and not only by their words." : m.role == llm::Role::quick ? "Beside a session. Quicker, and lighter on memory." : "When no session is playing. It says more often when it does not know; slower.", 12.0f, colours::textDim);
                    label (r->state, {}, 12.0f, colours::text);
                    r->copy.setButtonText ("Keep a copy on this Mac (" + sizeOf (m) + ")");
                    r->copy.setTooltip ("Loads in seconds instead of minutes, and answers with the drive away. Made in the background, checked, and never if it would leave under 20 GB free. Untick it to remove the copy.");
                    r->copy.setComponentID ("settings.ai.copy." + m.id);
                    r->copy.onClick = [this, r]
                    {
                        const bool on = r->copy.getToggleState();
                        service->change ([&] (llm::Settings& x) { x.keepCopy[r->model->id] = on; });
                        if (on) service->wantCopies();
                        else std::thread ([s = service, m = *r->model] { s->removeCopy (m); }).detach();
                        update();
                    };
                    addAndMakeVisible (r->copy);
                    r->get.setButtonText ("Download (" + sizeOf (m) + ")");
                    r->get.setTooltip ("Into the folder. Stopped or interrupted, it goes on from where it was the next time; kept only if it is exactly the file Tonkori knows.");
                    r->get.setComponentID ("settings.ai.download." + m.id);
                    r->get.onClick = [this, r] { download (*r->model); };
                    addAndMakeVisible (r->get);
                }

            may.setButtonText ("Tonkori LLM may change the session (it always shows a plan first, and each plan is one Undo)");
            may.setComponentID ("settings.ai.maychange");
            may.setTooltip ("In Local. Off: it reads the session, and says how you can do it by hand. A plan first cannot be turned off for a model on this Mac.");
            may.onClick = [this] { service->change ([&] (llm::Settings& x) { x.mayChange = may.getToggleState(); }); };
            addAndMakeVisible (may);
            wait.setButtonText ("A question asked while recording waits for the take to end");
            wait.onClick = [this] { service->change ([&] (llm::Settings& x) { x.waitForTake = wait.getToggleState(); }); };
            addAndMakeVisible (wait);
            label (idleName, "Unload after", 12.5f, colours::textDim);
            for (int m : idles) idle.addItem (m == 0 ? "never for being idle" : juce::String (m) + " idle minutes", m + 1);
            idle.onChange = [this] { service->change ([&] (llm::Settings& x) { x.idleMinutes = idle.getSelectedId() - 1; }); };
            idle.setTooltip ("It gives its memory back after this long unasked. A model read from a slow drive stays until the session needs the memory.");
            addAndMakeVisible (idle);
            label (threadsName, "Processor cores", 12.5f, colours::textDim);
            threads.addItem ("Half the fast ones (" + juce::String (llm::defaultThreads()) + ")", 1);
            for (int n = 1; n <= juce::jmax (1, llm::performanceCores()); ++n) threads.addItem (juce::String (n), n + 1);
            threads.onChange = [this] { service->change ([&] (llm::Settings& x) { x.threads = threads.getSelectedId() - 1; }); };
            threads.setTooltip ("Used when the model is next loaded. It always runs behind the session.");
            addAndMakeVisible (threads);
            checkButton.setButtonText ("Check This Mac" + dots());
            checkButton.setComponentID ("settings.ai.check");
            checkButton.setTooltip ("Loads Quick, asks one question, and writes a short report of what this Mac did");
            checkButton.onClick = [this] { if (check) check(); };
            addAndMakeVisible (checkButton);
            label (note, {}, 12.5f, colours::warn);
            label (claude, "Claude's key, model and daily cap are in the Assistant's window (Window > Assistant), in Advise and Act.", 12.0f, colours::textFaint);

            const auto s2 = service->settings();
            wait.setToggleState (s2.waitForTake, juce::dontSendNotification);
            may.setToggleState (s2.mayChange, juce::dontSendNotification);
            idle.setSelectedId (s2.idleMinutes + 1, juce::dontSendNotification);
            threads.setSelectedId (s2.threads + 1, juce::dontSendNotification);
            update();
            startTimer (700);
        }

        ~LlmPage() override { if (job != nullptr) job->stop = true; }

        void paint (juce::Graphics& g) override
        {
            for (auto* r : rows)
            {
                g.setColour (colours::panelHi);
                g.fillRoundedRectangle (r->box.toFloat(), (float) measure::gutter);
                g.setColour (colours::line);
                g.drawRoundedRectangle (r->box.toFloat().reduced (0.5f), (float) measure::gutter, 1.0f);
                if (r->fraction >= 0.0)
                {
                    auto foot = r->box.reduced (12, 0).removeFromBottom (5).removeFromTop (2).toFloat();
                    g.setColour (colours::line);  g.fillRect (foot);
                    g.setColour (colours::accent); g.fillRect (foot.withWidth (foot.getWidth() * (float) juce::jlimit (0.0, 1.0, r->fraction)));
                }
            }
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (18, 16);
            title.setBounds (r.removeFromTop (24));
            about.setBounds (r.removeFromTop (juce::jmax (38, (int) std::ceil (fontHeight (12.5f) * 2.4f))));
            r.removeFromTop (4);
            {
                auto line = r.removeFromTop (26);
                unplugged.setBounds (line.removeFromLeft (120).withTrimmedLeft (-4));
                unpluggedNote.setBounds (line.withTrimmedTop (5));
            }
            if (service == nullptr) { where.setBounds (r.removeFromTop (24)); return; }
            r.removeFromTop (6);
            auto row = r.removeFromTop (28);
            folderName.setBounds (row.removeFromLeft (64).withTrimmedTop (6));
            haveFile.setBounds (row.removeFromRight (130)); row.removeFromRight (6);
            choose.setBounds (row.removeFromRight (90)); row.removeFromRight (10);
            where.setBounds (row.withTrimmedTop (6));
            r.removeFromTop (6);
            note.setBounds (r.removeFromTop (juce::jmax (36, (int) std::ceil (fontHeight (12.5f) * 2.4f))));
            r.removeFromTop (6);
            for (auto* m : rows)
            {
                m->box = r.removeFromTop (106);
                r.removeFromTop (10);
                auto b = m->box.reduced (14, 10);
                auto top = b.removeFromTop (22);
                m->get.setBounds (top.removeFromRight (180));
                m->name.setBounds (top);
                m->use.setBounds (b.removeFromTop (20));
                m->state.setBounds (b.removeFromTop (20));
                m->copy.setBounds (b.removeFromTop (22).withTrimmedLeft (-4));
            }
            r.removeFromTop (6);
            may.setBounds (r.removeFromTop (26).withTrimmedLeft (-4));
            wait.setBounds (r.removeFromTop (26).withTrimmedLeft (-4));
            r.removeFromTop (6);
            row = r.removeFromTop (28);
            idleName.setBounds (row.removeFromLeft (110).withTrimmedTop (6));
            idle.setBounds (row.removeFromLeft (190)); row.removeFromLeft (24);
            threadsName.setBounds (row.removeFromLeft (120).withTrimmedTop (6));
            threads.setBounds (row.removeFromLeft (190));
            r.removeFromTop (14);
            checkButton.setBounds (r.removeFromTop (28).removeFromLeft (150));
            r.removeFromTop (12);
            claude.setBounds (r.removeFromTop (22));
        }

        /** How high it is with everything on it. */
        int needed() const { return service == nullptr ? 160 : 40 + 38 + 28 + 36 + 42 + rows.size() * 116 + 88 + 60 + 40 + (int) std::ceil (fontHeight (12.5f) * 3.0f); }

        /** The words shown for a model's file (the robot and the tests read them). */
        juce::String stateOf (const juce::String& id) const { for (auto* r : rows) if (r->model->id == id) return r->state.getText(); return {}; }
        juce::String folderShown() const { return where.getText(); }
        juce::String noteShown() const { return note.getText(); }

        void setFolder (const juce::File& f)
        {
            service->change ([&] (llm::Settings& x) { x.folder = f; });
            service->wantCopies();
            service->lookAgain();
            say ({});
            update();
        }

        /** "I have the file…": checked and put in place on a thread of its own. */
        void takeFile (const juce::File& f)
        {
            if (job != nullptr && ! job->done) return;
            job = std::make_shared<Job>();
            haveFile.setButtonText ("Stop");
            std::thread ([s = service, j = job, f, safe = juce::Component::SafePointer<LlmPage> (this)]
            {
                const llm::Awake awake ("Tonkori: a model of Tonkori LLM");
                juce::String id;
                const auto why = s->accept (f, [j] { return j->stop.load(); }, [j] (const juce::String& line, double fraction)
                {
                    const juce::ScopedLock sl (j->lock); j->line = line; j->fraction = fraction;
                }, &id);
                const auto* m = llm::findModel (id, s->list());
                juce::MessageManager::callAsync ([j, why, safe, name = m != nullptr ? m->name : juce::String()]
                {
                    j->done = true;
                    if (safe == nullptr) return;
                    safe->say (why.isEmpty() ? name + " is in place, checked, with its licence." : why, why.isNotEmpty());
                    safe->service->lookAgain();
                    safe->update();
                });
            }).detach();
        }

        /** Downloads a model into the folder, on a thread of its own; Stop keeps what came. */
        void download (const llm::Model& m)
        {
            if (job != nullptr && ! job->done) return;
            juce::String no = net::whyNot (net::What::llmModel);
            if (no.isNotEmpty()) { say (no, true); return; }
            job = std::make_shared<Job>();
            haveFile.setButtonText ("Stop");
            std::thread ([s = service, j = job, m, safe = juce::Component::SafePointer<LlmPage> (this)]
            {
                const llm::Awake awake ("Tonkori: a model of Tonkori LLM");
                const auto why = s->download (m, [j] { return j->stop.load(); }, [j] (const juce::String& line, double fraction)
                {
                    const juce::ScopedLock sl (j->lock); j->line = line; j->fraction = fraction;
                });
                juce::MessageManager::callAsync ([j, why, safe, name = m.name]
                {
                    j->done = true;
                    if (safe == nullptr) return;
                    safe->say (why.isEmpty() ? name + " is in place, checked, with its licence." : why == "cancelled" ? juce::String ("Stopped. What came is kept: Download goes on from there.") : why, why.isNotEmpty() && why != "cancelled");
                    safe->service->lookAgain();
                    safe->update();
                });
            }).detach();
        }

    private:
        struct Row
        {
            const llm::Model* model = nullptr;
            juce::Label name, use, state;
            juce::ToggleButton copy;
            juce::TextButton get;
            juce::Rectangle<int> box;
            double fraction = -1.0;
        };
        struct Job
        {
            std::atomic<bool> stop { false }, done { false };
            juce::CriticalSection lock;
            juce::String line;
            double fraction = -1.0;
        };

        std::shared_ptr<llm::Service> service;
        std::function<void()> check;
        std::function<void (bool)> switchTo;
        juce::ToggleButton unplugged;
        juce::Label unpluggedNote;
        juce::Label title, about, folderName, where, idleName, threadsName, note, claude;
        juce::TextButton choose, haveFile, checkButton;
        juce::ToggleButton wait, may;
        juce::ComboBox idle, threads;
        juce::OwnedArray<Row> rows;
        std::unique_ptr<juce::FileChooser> chooser;
        std::shared_ptr<Job> job;
        juce::File lastFolder;
        const std::vector<int> idles { 2, 5, 10, 20, 30, 60, 0 };

        static juce::String dots() { return juce::String::fromUTF8 ("\xe2\x80\xa6"); }
        static juce::String sizeOf (const llm::Model& m) { return m.bytes >= 1000000000 ? llm::gigabytes (m.bytes) : juce::String (m.bytes / 1000000) + " MB"; }
        static float fontHeight (float size) { return font (size).getHeight(); }

        void say (const juce::String& s, bool wrong = false)
        {
            note.setColour (juce::Label::textColourId, wrong ? colours::warn : colours::textDim);
            note.setText (s, juce::dontSendNotification);
        }

        /** What the service last saw: this never asks the drive itself. */
        void update()
        {
            unplugged.setToggleState (net::unplugged(), juce::dontSendNotification);
            if (service == nullptr) return;
            for (auto* r : rows)                                     // another model has been put in this one's place (Upgrades)
                if (const auto* now = service->standing (r->model->role); now != nullptr && now != r->model && r->model->role != llm::Role::search && now->id != r->model->id)
                {
                    r->model = now;
                    r->name.setText (now->name, juce::dontSendNotification);
                    r->copy.setButtonText ("Keep a copy on this Mac (" + sizeOf (*now) + ")");
                    r->get.setButtonText ("Download (" + sizeOf (*now) + ")");
                }
            auto seen = service->seen();
            where.setText (! seen.looked ? juce::String() : seen.folder == juce::File() ? juce::String ("None chosen yet")
                               : seen.folder.getFullPathName() + (! seen.connected ? "  (not connected)" : seen.found ? "  (found beside Tonkori)" : ""), juce::dontSendNotification);
            if (seen.folder != juce::File()) lastFolder = seen.folder;
            if (! seen.looked) return;
            const auto s = service->settings();
            const auto loaded = seen.loaded;
            for (auto* r : rows)
            {
                const auto p = seen.places[r->model->id];
                const auto [copy, fraction] = seen.copies[r->model->id];
                auto words = p.usable() ? p.words : p.words.replace ("Settings > AI > ", "").replace (" (Settings > AI)", "").replace ("Settings > AI", "above");
                if (p.kind == llm::Place::Kind::noFolder) words = "Choose the folder first: the drive with the model files.";
                if (copy.isNotEmpty() && copy != p.words) words << (p.usable() ? ".  " : "  ") << copy;
                if (loaded == r->model->id) words << ".  Loaded: " << seen.facts.describe();
                r->state.setText (words, juce::dontSendNotification);
                r->state.setTooltip (words);
                r->state.setColour (juce::Label::textColourId, p.usable() ? colours::text : colours::warn);
                r->copy.setToggleState (s.keepCopy.count (r->model->id) > 0 && s.keepCopy.at (r->model->id), juce::dontSendNotification);
                r->get.setVisible (! p.usable());
                r->get.setEnabled ((job == nullptr || job->done) && ! net::unplugged());
                if (! juce::approximatelyEqual (r->fraction, fraction)) { r->fraction = fraction; repaint (r->box); }
            }
            if (job != nullptr && ! job->done) { const juce::ScopedLock sl (job->lock); say (job->line); }
            haveFile.setButtonText (job != nullptr && ! job->done ? juce::String ("Stop") : "I have the file" + dots());
        }

        void timerCallback() override { if (isShowing()) update(); }

        void chooseFolder()
        {
            const auto from = lastFolder != juce::File() ? lastFolder : juce::File ("/Volumes").isDirectory() ? juce::File ("/Volumes") : juce::File::getSpecialLocation (juce::File::userHomeDirectory);
            chooser = std::make_unique<juce::FileChooser> ("Tonkori LLM's folder: the drive with its model files, or a folder on it", from);
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                                  [safe = juce::Component::SafePointer<LlmPage> (this)] (const juce::FileChooser& c) { if (safe != nullptr && c.getResult().isDirectory()) safe->setFolder (c.getResult()); });
        }
        void chooseFile()
        {
            if (job != nullptr && ! job->done) { job->stop = true; return; }
            chooser = std::make_unique<juce::FileChooser> ("The model file you downloaded", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"), "*.gguf");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe = juce::Component::SafePointer<LlmPage> (this)] (const juce::FileChooser& c) { if (safe != nullptr && c.getResult().existsAsFile()) safe->takeFile (c.getResult()); });
        }
    };
}
