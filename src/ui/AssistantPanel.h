#pragma once

#include "../ai/AiCore.h"
#include "../ai/AiVoice.h"
#include "Theme.h"

/*  Window > Assistant: the AI mode (Off, Local, Advise, Act), the key, the model, and the
    conversation. Claude's side runs on a worker thread; tools run on the message thread and
    changes wait for a click on the plan. Closing the window or turning the mode down stops
    an exchange where it stands. */

namespace tonkori::ui
{
    /** Talk: held, it listens; let go, the words go on. Its foot shows the input's level while it listens. */
    class HoldButton : public juce::TextButton
    {
    public:
        std::function<void()> onDown, onUp, onMenu;
        float level = 0.0f;                                              // 0..1 of the bar, while listening
        bool hot = false;                                                // listening

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) { if (onMenu) onMenu(); return; }
            juce::TextButton::mouseDown (e);
            if (isEnabled() && onDown) onDown();
        }
        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu()) return;
            juce::TextButton::mouseUp (e);
            if (onUp) onUp();
        }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            juce::TextButton::paintButton (g, over, down || hot);
            if (! hot) return;
            auto r = getLocalBounds().toFloat().reduced (3.0f, 0.0f);
            auto foot = r.removeFromBottom (2.0f).translated (0.0f, -2.0f);
            g.setColour (colours::textFaint.withAlpha (0.5f));
            g.fillRect (foot);
            g.setColour (colours::accent);
            g.fillRect (foot.withWidth (foot.getWidth() * juce::jlimit (0.0f, 1.0f, level)));
        }
    };

    class AssistantPanel : public juce::Component
    {
    public:
        struct Host
        {
            std::function<std::vector<ai::Tool>()> tools;                 // the DAW's
            std::function<juce::String()> key;                            // the keychain's, unless a test says otherwise
            ai::Transport transport;                                      // HTTPS, unless a test says otherwise
            std::function<void (std::function<void (const juce::String&)>)> measure;     // Local: measure the mix, then call back with the figures
            // Local: a chain for the master, proposed from the mix as measured (for one of the targets), and applied only on request
            std::function<juce::StringArray()> masterTargets;
            std::function<void (int target, std::function<void (const juce::String& text, const juce::StringArray& plan)>)> proposeMaster;
            std::function<void (std::function<void (const juce::String& report)>)> applyMaster;
            // around the changes of one approved plan (the message thread): one Undo step for all of them
            std::function<void (const juce::StringArray& plan)> beginPlan;
            std::function<void()> endPlan;
            // where the conversation is kept beside the open session (none: not kept)
            std::function<juce::File()> conversationFile;
            // voice: the open audio device (its inputs), and the Speech-to-Text model and language chosen in Clip > Speech-to-Text
            std::function<juce::AudioDeviceManager*()> devices;
            std::function<const tonkori::speech::Model*()> speechModel;
            std::function<juce::String()> speechLanguage;
        };

        AssistantPanel (juce::PropertiesFile& p, Host h) : props (p), host (std::move (h)), link (std::make_shared<Link>())
        {
            setComponentID ("assistant.panel");
            link->settings = ai::loadSettings (props);
            link->props = &props;
            link->beginPlan = host.beginPlan;
            link->endPlan = host.endPlan;
            link->panel = this;
            if (! host.key) host.key = [] { return ai::keys::load(); };

            for (int i = 0; i < 4; ++i)
            {
                auto* b = modes.add (new juce::TextButton (ai::modeName ((ai::Mode) i)));
                b->setComponentID ("assistant.mode." + ai::modeName ((ai::Mode) i).toLowerCase());
                b->setClickingTogglesState (true);
                b->setRadioGroupId (4101);
                b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 3 ? juce::Button::ConnectedOnRight : 0));
                b->setTooltip (ai::modeBlurb ((ai::Mode) i));
                b->onClick = [this, i] { if (modes[i]->getToggleState()) setMode ((ai::Mode) i); };
                addAndMakeVisible (b);
            }
            blurb.setColour (juce::Label::textColourId, colours::textDim);
            blurb.setFont (font (12.5f));
            addAndMakeVisible (blurb);

            keyState.setColour (juce::Label::textColourId, colours::textDim);
            keyState.setFont (font (12.5f));
            addAndMakeVisible (keyState);
            setKey.setButtonText ("Set key" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
            setKey.onClick = [this] { askForKey(); };
            removeKey.setButtonText ("Remove");
            removeKey.onClick = [this] { ai::keys::remove(); refresh(); };
            for (auto& m : ai::modelChoices()) model.addItem (m.name, model.getNumItems() + 1);
            model.setEditableText (true);
            model.setTooltip ("The Claude model. Pick one, or type a model's identifier.");
            model.onChange = [this]
            {
                auto id = model.getText().trim();
                for (auto& m : ai::modelChoices()) if (id == m.name) id = m.id;
                change ([&] (ai::Settings& s) { if (id.isNotEmpty()) s.model = id; });
            };
            askFirst.setButtonText ("Ask before changes");
            askFirst.setTooltip ("Show each change as a plan and wait for a click. Removals always ask.");
            askFirst.onClick = [this] { change ([&] (ai::Settings& s) { s.askBeforeChanges = askFirst.getToggleState(); }); };
            capLabel.setText ("Daily cap  US$", juce::dontSendNotification);
            capLabel.setColour (juce::Label::textColourId, colours::textDim);
            capLabel.setFont (font (12.5f));
            capLabel.setJustificationType (juce::Justification::centredRight);
            capEdit.setComponentID ("assistant.cap");
            capEdit.setInputRestrictions (7, "0123456789.");
            capEdit.setTooltip ("Claude is not asked again on a day once that day's answers have cost this much, priced from the tokens each answer reports "
                                "at the published prices. 0 is no cap.");
            capEdit.onReturnKey = capEdit.onFocusLost = [this]
            {
                const double cap = juce::jmax (0.0, capEdit.getText().getDoubleValue());
                change ([cap] (ai::Settings& s) { s.dailyCapUsd = cap; });
                refresh();
            };
            cost.setComponentID ("assistant.cost");
            cost.setColour (juce::Label::textColourId, colours::textDim);
            cost.setFont (font (12.0f));
            keep.setButtonText ("Keep with the session");
            keep.setComponentID ("assistant.keep");
            keep.setTooltip ("Keep this conversation beside the session (as Session.assistant.json), and go on with it the next time. It never holds the key.");
            keep.onClick = [this]
            {
                change ([&] (ai::Settings& s) { s.keepWithSession = keep.getToggleState(); });
                if (keep.getToggleState()) keepConversation();
            };
            aboutLine.setComponentID ("assistant.about");
            aboutLine.setColour (juce::Label::textColourId, colours::text);
            aboutLine.setFont (font (12.5f));
            aboutClear.setButtonText ("Not about it");
            aboutClear.setTooltip ("Ask without naming that part of the session");
            aboutClear.onClick = [this] { askAbout ({}); };
            addChildComponent (aboutLine);
            addChildComponent (aboutClear);
            for (auto* c : std::initializer_list<juce::Component*> { &setKey, &removeKey, &model, &askFirst, &keep, &capLabel, &capEdit, &cost }) addAndMakeVisible (c);

            transcript.setMultiLine (true); transcript.setReadOnly (true); transcript.setScrollbarsShown (true); transcript.setCaretVisible (false);
            transcript.setFont (font (13.5f));
            transcript.setComponentID ("assistant.transcript");
            addAndMakeVisible (transcript);

            planText.setColour (juce::Label::textColourId, colours::text);
            planText.setFont (font (13.0f));
            planText.setJustificationType (juce::Justification::topLeft);
            apply.setButtonText ("Apply"); apply.setComponentID ("assistant.apply");
            deny.setButtonText ("Don't"); deny.setComponentID ("assistant.deny");
            apply.onClick = [this] { decide (true); };
            deny.onClick = [this] { decide (false); };
            for (auto* c : std::initializer_list<juce::Component*> { &planText, &apply, &deny }) addChildComponent (c);

            input.setMultiLine (true); input.setReturnKeyStartsNewLine (false);
            input.setFont (font (13.5f));
            input.setTextToShowWhenEmpty ("Ask about the session, or say what you want done", colours::textFaint);
            input.onReturnKey = [this] { sendOrStop(); };
            input.setComponentID ("assistant.input");
            addAndMakeVisible (input);
            send.onClick = [this] { sendOrStop(); };
            send.setComponentID ("assistant.send");
            talk.setButtonText ("Talk");
            talk.setComponentID ("assistant.talk");
            talk.setTooltip ("Hold to speak, let go to ask (or hold Option Space). Heard on this Mac with the Speech-to-Text model; "
                             "only the words leave, and only in Advise or Act. Right-click to choose the input.");
            talk.onDown = [this] { startListening (false); };
            talk.onUp = [this] { stopListening(); };
            talk.onMenu = [this] { chooseVoiceInput(); };
            addAndMakeVisible (talk);
            talkKeys.panel = this;
            input.addKeyListener (&talkKeys);
            addKeyListener (&talkKeys);
            ticker.tick = [this] { tick(); };
            fresh.setButtonText ("New"); fresh.setTooltip ("Start a new conversation");
            fresh.onClick = [this]
            {
                if (busy) return;
                link->talk->clear(); transcript.clear(); logLines.clear();
                { const juce::ScopedLock sl (link->lock); link->used = {}; link->usedUsd = 0.0; }
                showCost();
                keepConversation();                                         // a new conversation: the kept one goes
            };
            sent.setButtonText ("What was sent"); sent.setTooltip ("Everything this conversation sent to Claude and received, word for word");
            sent.onClick = [this] { showLog(); };
            measure.setComponentID ("assistant.measure");
            measure.setButtonText ("Measure the mix"); measure.setTooltip ("Loudness, true peak, tonal balance and width of the loop or the whole session, measured on this Mac");
            measure.onClick = [this]
            {
                if (! host.measure) return;
                append ("Local", "Measuring" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
                host.measure ([safe = juce::Component::SafePointer<AssistantPanel> (this)] (const juce::String& figures) { if (safe != nullptr) safe->append ("Local", figures); });
            };
            master.setComponentID ("assistant.master");
            master.setButtonText ("Master" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
            master.setTooltip ("Proposes a chain for the master from the mix as measured on this Mac: tone, peaks and level. Nothing changes until you press Apply.");
            master.onClick = [this]
            {
                if (! host.masterTargets || ! host.proposeMaster) return;
                juce::PopupMenu m;
                m.addSectionHeader ("Propose a master for");
                int id = 0;
                for (auto& name : host.masterTargets()) m.addItem (++id, name);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&master),
                                 [safe = juce::Component::SafePointer<AssistantPanel> (this)] (int chosen) { if (safe != nullptr && chosen > 0) safe->proposeMaster (chosen - 1); });
            };
            for (auto* c : std::initializer_list<juce::Component*> { &send, &fresh, &sent, &measure, &master }) addAndMakeVisible (c);

            makeConversation();
            readKeptConversation();
            refresh();
            setSize (560, 680);
        }

        ~AssistantPanel() override
        {
            ticker.stopTimer();
            if (listener != nullptr && listeningOn != nullptr) listeningOn->removeAudioCallback (listener.get());
            input.removeKeyListener (&talkKeys);
            removeKeyListener (&talkKeys);
            link->gone = true; link->stop = true;
            link->decided.signal();
        }

        //==============================================================================
        ai::Mode mode() const { const juce::ScopedLock sl (link->lock); return link->settings.mode; }

        void setMode (ai::Mode m)
        {
            change ([m] (ai::Settings& s) { s.mode = m; });
            if (m < ai::Mode::advise && busy) { link->stop = true; link->decided.signal(); }       // turning it down stops what is running
            refresh();
        }

        // for the robot
        bool isBusy() const noexcept { return busy; }
        bool planShowing() const { return apply.isVisible(); }
        juce::String planWords() const { return planText.getText(); }
        juce::String transcriptText() const { return transcript.getText(); }
        int requestsMade() const { return link->talk->requestsMade(); }
        void sendText (const juce::String& text) { input.setText (text, false); sendOrStop(); }
        juce::String aboutWords() const { return about; }
        juce::String inputText() const { return input.getText(); }
        bool isListening() const noexcept { return listener != nullptr; }
        bool isHearing() const noexcept { return hearing; }

        //==============================================================================
        // voice: hold Talk (or Option Space), speak, let go

        static bool isTalkKey (const juce::KeyPress& k)
        {
            const auto m = k.getModifiers();
            return k.getKeyCode() == juce::KeyPress::spaceKey && m.isAltDown() && ! m.isCommandDown() && ! m.isCtrlDown();
        }

        /** Window > Talk to Claude: by its key, down listens and up sends; from the menu, once listens and again sends. */
        void talkCommand (bool fromKey, bool keyDown)
        {
            if (fromKey) { if (keyDown) startListening (true); else stopListening(); return; }
            if (listener != nullptr) stopListening(); else startListening (false);
        }

        void startListening (bool byKey)
        {
            if (listener != nullptr || hearing) return;
            if (mode() == ai::Mode::off) { append ("Tonkori", "Voice: the Assistant is Off. Choose Local, Advise or Act first."); return; }
            if (busy) return;
            auto* dm = host.devices ? host.devices() : nullptr;
            if (dm == nullptr || dm->getCurrentAudioDevice() == nullptr || dm->getCurrentAudioDevice()->getActiveInputChannels().isZero())
            {
                append ("Tonkori", "Voice: no audio input is open. Choose one in Settings > Audio.");
                return;
            }
            listener = std::make_unique<ai::voice::Listener>();
            listener->setInput (props.getIntValue ("tkAiVoiceInput", 1));
            listeningOn = dm;
            talkingByKey = byKey;
            dm->addAudioCallback (listener.get());
            talk.hot = true;
            talk.setButtonText ("Let go");
            ticker.startTimer (50);
        }

        void stopListening()
        {
            if (listener == nullptr) return;
            ticker.stopTimer();
            if (listeningOn != nullptr) listeningOn->removeAudioCallback (listener.get());
            auto samples = listener->take();
            const auto rate = listener->sampleRate();
            const bool there = listener->inputThere();
            const int which = listener->inputNumber();
            listener = nullptr;
            listeningOn = nullptr;
            talkingByKey = false;
            talk.hot = false; talk.level = 0.0f;
            talk.setButtonText ("Talk");
            if (! there) { append ("Tonkori", "Voice: input " + juce::String (which) + " is not open on this device. Right-click Talk to choose another."); return; }
            hearAudio (std::move (samples), rate);
        }

        /** What was heard, turned into words on this Mac, then sent on by the mode (the robot hands audio straight here). */
        void hearAudio (std::vector<float> samples, double rate)
        {
            if (hearing) return;
            hearing = true;
            talk.setButtonText ("...");
            talk.setEnabled (false);
            const auto* chosen = host.speechModel ? host.speechModel() : nullptr;
            const auto model = chosen != nullptr ? *chosen : tonkori::speech::defaultModel();
            const auto language = host.speechLanguage ? host.speechLanguage() : juce::String ("auto");
            std::thread ([l = link, samples = std::move (samples), rate, model, language]
            {
                const auto h = ai::voice::hear (samples, rate, model, tonkori::speech::modelFolder(), language);
                juce::MessageManager::callAsync ([l, h] { if (auto* p = l->panel.getComponent()) p->heard (h); });
            }).detach();
        }

        void heard (const ai::voice::Heard& h)
        {
            hearing = false;
            talk.setButtonText ("Talk");
            refresh();
            if (h.error.isNotEmpty()) { append ("Tonkori", "Voice: " + h.error); return; }
            switch (ai::voice::routeFor (mode(), h.text))
            {
                case ai::voice::Route::send:    sendText (h.text); break;
                case ai::voice::Route::box:
                    input.setText (h.text, false);
                    append ("Tonkori", "Heard, and left in the box: Local sends nothing. Choose Advise or Act to ask Claude.");
                    break;
                case ai::voice::Route::nothing: break;
            }
        }

        void chooseVoiceInput()
        {
            auto* dm = host.devices ? host.devices() : nullptr;
            auto* d = dm != nullptr ? dm->getCurrentAudioDevice() : nullptr;
            if (d == nullptr) { append ("Tonkori", "Voice: no audio input is open. Choose one in Settings > Audio."); return; }
            const auto names = d->getInputChannelNames();
            const auto active = d->getActiveInputChannels();
            const int chosen = props.getIntValue ("tkAiVoiceInput", 1);
            juce::PopupMenu m;
            m.addSectionHeader ("Talk listens to");
            int n = 0;
            for (int i = 0; i < names.size(); ++i)
                if (active[i]) { ++n; m.addItem (n, names[i], true, n == chosen); }
            if (n == 0) m.addItem (-1, "No input is open", false, false);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&talk),
                             [safe = juce::Component::SafePointer<AssistantPanel> (this)] (int r) { if (safe != nullptr && r > 0) safe->props.setValue ("tkAiVoiceInput", r); });
        }

        /** Ready for a question about one part of the session (named as the tools number it); empty: about nothing in particular. */
        void askAbout (const juce::String& what)
        {
            about = what;
            aboutLine.setText (about.isEmpty() ? juce::String() : "About " + about, juce::dontSendNotification);
            resized();
            input.grabKeyboardFocus();
        }

        /** Local: measures the mix and shows a chain for the master as a plan (Apply carries it out, Don't leaves all as it is). */
        void proposeMaster (int target)
        {
            if (! host.proposeMaster || busy || mode() < ai::Mode::local) return;
            append ("Local", "Measuring" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
            host.proposeMaster (target, [safe = juce::Component::SafePointer<AssistantPanel> (this)] (const juce::String& text, const juce::StringArray& plan)
            {
                if (safe == nullptr) return;
                safe->append ("Local", text);
                if (plan.isEmpty()) return;
                safe->localPlan = true;
                safe->planLines = 1;
                for (auto& line : plan) safe->planLines += juce::jmax (1, (int) std::ceil ((double) line.length() / 72.0));    // long lines wrap
                const auto dot = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 "));
                safe->planText.setText ("For the master, after what is there:\n" + dot + plan.joinIntoString ("\n" + dot), juce::dontSendNotification);
                safe->showPlanControls (true);
            });
        }
        bool localPlanShowing() const { return localPlan && planShowing(); }

        void decide (bool yes)
        {
            if (! planShowing()) return;
            if (localPlan)
            {
                // a plan made on this Mac: nothing is waiting on another thread
                localPlan = false;
                showPlanControls (false);
                if (! yes) { append ("You", "Don't."); return; }
                if (host.applyMaster)
                    host.applyMaster ([safe = juce::Component::SafePointer<AssistantPanel> (this)] (const juce::String& report) { if (safe != nullptr) safe->append ("Local", report); });
                return;
            }
            link->approved = yes;
            showPlanControls (false);
            if (! yes) append ("You", "Don't.");
            link->decided.signal();
        }

        void paint (juce::Graphics& g) override { g.fillAll (colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (12);
            auto top = r.removeFromTop (26);
            const int w = juce::jmin (88, top.getWidth() / 4);
            for (auto* b : modes) b->setBounds (top.removeFromLeft (w));
            r.removeFromTop (4);
            blurb.setBounds (r.removeFromTop (20));
            r.removeFromTop (4);
            auto keys = r.removeFromTop (24);
            const bool claude = mode() >= ai::Mode::advise;
            for (auto* c : std::initializer_list<juce::Component*> { &keyState, &setKey, &removeKey, &model }) c->setVisible (claude);
            askFirst.setVisible (mode() == ai::Mode::act);
            setKey.setBounds (keys.removeFromRight (84)); keys.removeFromRight (4);
            removeKey.setBounds (keys.removeFromRight (70)); keys.removeFromRight (8);
            model.setBounds (keys.removeFromRight (180)); keys.removeFromRight (8);
            keyState.setBounds (keys);
            r.removeFromTop (4);
            {
                auto row = r.removeFromTop (22);
                askFirst.setBounds (row.removeFromLeft (170));
                keep.setVisible (claude);
                keep.setBounds (row.removeFromLeft (180));
                for (auto* c : std::initializer_list<juce::Component*> { &capLabel, &capEdit }) c->setVisible (claude);
                capEdit.setBounds (row.removeFromRight (56));
                capLabel.setBounds (row.removeFromRight (110));
            }
            r.removeFromTop (6);

            auto bottom = r.removeFromBottom (26);
            send.setBounds (bottom.removeFromRight (72)); bottom.removeFromRight (6);
            talk.setVisible (mode() != ai::Mode::off);
            talk.setBounds (bottom.removeFromRight (60)); bottom.removeFromRight (6);
            fresh.setBounds (bottom.removeFromLeft (52)); bottom.removeFromLeft (6);
            sent.setBounds (bottom.removeFromLeft (112)); bottom.removeFromLeft (6);
            measure.setBounds (bottom.removeFromLeft (126)); bottom.removeFromLeft (6);
            master.setBounds (bottom.removeFromLeft (84));
            r.removeFromBottom (6);
            input.setBounds (r.removeFromBottom (64));
            {
                const bool shown = claude && about.isNotEmpty();
                aboutLine.setVisible (shown);
                aboutClear.setVisible (shown);
                if (shown)
                {
                    auto line = r.removeFromBottom (22);
                    aboutClear.setBounds (line.removeFromRight (96));
                    aboutLine.setBounds (line);
                }
            }
            r.removeFromBottom (2);
            cost.setVisible (claude);
            cost.setBounds (r.removeFromBottom (claude ? 18 : 0));
            r.removeFromBottom (4);
            if (planShowing())
            {
                auto plan = r.removeFromBottom (juce::jlimit (64, 240, 34 + 18 * planLines));
                auto buttons = plan.removeFromBottom (26);
                deny.setBounds (buttons.removeFromRight (72)); buttons.removeFromRight (6);
                apply.setBounds (buttons.removeFromRight (72));
                planText.setBounds (plan);
                r.removeFromBottom (6);
            }
            transcript.setBounds (r);
        }

    private:
        /** What the worker thread and the window share; it outlives the window if a request is still in the air. */
        struct Link
        {
            juce::CriticalSection lock;
            ai::Settings settings;
            std::atomic<bool> stop { false }, gone { false }, approved { false };
            juce::WaitableEvent decided;
            juce::PropertiesFile* props = nullptr;                        // the app's: it outlives every window
            std::function<void (const juce::StringArray&)> beginPlan;
            std::function<void()> endPlan;
            ai::Usage used;                                               // this conversation's tokens, under the lock
            double usedUsd = 0.0;
            std::unique_ptr<ai::Conversation> talk;
            juce::Component::SafePointer<AssistantPanel> panel;           // message thread only
        };

        juce::PropertiesFile& props;
        Host host;
        std::shared_ptr<Link> link;
        juce::OwnedArray<juce::TextButton> modes;
        juce::Label blurb, keyState, planText;
        juce::TextButton setKey, removeKey, apply, deny, send, fresh, sent, measure, master;
        juce::ToggleButton askFirst;
        juce::ComboBox model;
        juce::TextEditor transcript, input, capEdit;
        juce::Label capLabel, cost, aboutLine;
        juce::ToggleButton keep;
        juce::TextButton aboutClear;
        HoldButton talk;
        std::unique_ptr<ai::voice::Listener> listener;                    // while Talk is held
        juce::AudioDeviceManager* listeningOn = nullptr;
        bool hearing = false, talkingByKey = false;
        struct Ticker : public juce::Timer { std::function<void()> tick; void timerCallback() override { if (tick) tick(); } } ticker;
        struct TalkKeys : public juce::KeyListener
        {
            AssistantPanel* panel = nullptr;
            bool keyPressed (const juce::KeyPress& k, juce::Component*) override
            {
                if (panel == nullptr || ! isTalkKey (k)) return false;
                panel->startListening (true);                             // held: the repeats find it listening already
                return true;
            }
            bool keyStateChanged (bool, juce::Component*) override
            {
                if (panel == nullptr || ! panel->talkingByKey || juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey)) return false;
                panel->stopListening();
                return true;
            }
        } talkKeys;

        void tick()
        {
            if (listener == nullptr) return;
            talk.level = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (listener->level(), -60.0f) + 60.0f) / 60.0f);
            talk.repaint();
            // the key let go while another window had the keys, or the minute is up
            if ((talkingByKey && ! juce::KeyPress::isKeyCurrentlyDown (juce::KeyPress::spaceKey)) || listener->isFull()) stopListening();
        }
        juce::String about;                                               // what the next question is about (Ask Claude about this)
        juce::StringArray logLines;
        bool busy = false, localPlan = false;
        int planLines = 1;

        void change (const std::function<void (ai::Settings&)>& edit)
        {
            ai::Settings now;
            { const juce::ScopedLock sl (link->lock); edit (link->settings); now = link->settings; }
            ai::saveSettings (props, now);
        }

        void refresh()
        {
            ai::Settings s;
            { const juce::ScopedLock sl (link->lock); s = link->settings; }
            for (int i = 0; i < 4; ++i) modes[i]->setToggleState (i == (int) s.mode, juce::dontSendNotification);
            blurb.setText (ai::modeBlurb (s.mode), juce::dontSendNotification);
            const bool has = s.mode >= ai::Mode::advise && host.key().isNotEmpty();
            keyState.setText (has ? (ai::keys::kept() ? "API key: in the keychain" : "API key: held for this run") : "No API key yet", juce::dontSendNotification);
            removeKey.setEnabled (has);
            juce::String shown = s.model;
            for (auto& m : ai::modelChoices()) if (s.model == m.id) shown = m.name;
            model.setText (shown, juce::dontSendNotification);
            askFirst.setToggleState (s.askBeforeChanges, juce::dontSendNotification);
            keep.setToggleState (s.keepWithSession, juce::dontSendNotification);
            if (! capEdit.hasKeyboardFocus (true)) capEdit.setText (juce::String (s.dailyCapUsd, 2), false);
            showCost();
            send.setButtonText (busy ? "Stop" : "Send");
            send.setEnabled (busy || s.mode >= ai::Mode::advise);
            input.setEnabled (s.mode >= ai::Mode::advise);
            talk.setEnabled (! busy && ! hearing && s.mode != ai::Mode::off);
            measure.setVisible (host.measure != nullptr);
            measure.setEnabled (s.mode >= ai::Mode::local && ! busy);
            master.setVisible (host.proposeMaster != nullptr);
            master.setEnabled (s.mode >= ai::Mode::local && ! busy);
            if (s.mode < ai::Mode::local && localPlan) { localPlan = false; showPlanControls (false); }      // turned off: the proposal goes with it
            resized();
        }

        void makeConversation()
        {
            std::weak_ptr<Link> w = link;
            ai::Conversation::Host ch;
            ch.settings = [w] { if (auto l = w.lock()) { const juce::ScopedLock sl (l->lock); return l->settings; } return ai::Settings(); };
            ch.apiKey = host.key;
            ch.cancelled = [w] { auto l = w.lock(); return l == nullptr || l->stop.load() || l->gone.load(); };
            ch.say = [w] (const juce::String& who, const juce::String& text)
            {
                juce::MessageManager::callAsync ([w, who, text] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) p->append (who, text); });
            };
            ch.sayPartial = [w] (const juce::String& piece, bool startsBlock)
            {
                juce::MessageManager::callAsync ([w, piece, startsBlock] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) p->appendPiece (piece, startsBlock); });
            };
            ch.spent = [w] (const ai::Usage& u, double usd)
            {
                auto l = w.lock();
                if (l == nullptr) return;
                { const juce::ScopedLock sl (l->lock); l->used += u; l->usedUsd += usd; }
                if (l->props != nullptr) ai::spend::add (*l->props, usd);          // PropertySet locks itself
                juce::MessageManager::callAsync ([w] { if (auto l2 = w.lock()) if (auto* p = l2->panel.getComponent()) p->showCost(); });
            };
            ch.refuse = [w]
            {
                auto l = w.lock();
                if (l == nullptr || l->props == nullptr) return juce::String();
                double cap = 0.0;
                { const juce::ScopedLock sl (l->lock); cap = l->settings.dailyCapUsd; }
                return ai::spend::capMessage (cap, ai::spend::today (*l->props));
            };
            auto onMessageThread = [w] (std::function<void (Link&)> f)
            {
                auto l = w.lock();
                if (l == nullptr || l->gone) return;
                juce::WaitableEvent done;
                juce::MessageManager::callAsync ([w, f, &done] { if (auto l2 = w.lock()) f (*l2); done.signal(); });
                while (! done.wait (100)) if (l->gone) return;
            };
            ch.beginChanges = [onMessageThread] (const juce::StringArray& plan) { onMessageThread ([plan] (Link& l) { if (l.beginPlan) l.beginPlan (plan); }); };
            ch.endChanges = [onMessageThread] { onMessageThread ([] (Link& l) { if (l.endPlan) l.endPlan(); }); };
            ch.log = [w] (const juce::String& line)
            {
                juce::MessageManager::callAsync ([w, line] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) p->logLine (line); });
            };
            ch.runTool = [w] (const ai::Tool& t, const juce::var& in, juce::String& error) -> juce::var
            {
                struct Out { juce::var result; juce::String error; juce::WaitableEvent done; };
                auto l = w.lock();
                if (l == nullptr || l->gone) { error = "The Assistant window was closed."; return {}; }
                auto out = std::make_shared<Out>();
                juce::MessageManager::callAsync ([w, out, run = t.run, in]
                {
                    auto l2 = w.lock();
                    if (l2 != nullptr && ! l2->gone && run) out->result = run (in, out->error);
                    else out->error = "The Assistant window was closed.";
                    out->done.signal();
                });
                while (! out->done.wait (100)) if (l->gone) { error = "The Assistant window was closed."; return {}; }
                error = out->error;
                return out->result;
            };
            ch.approve = [w] (const juce::StringArray& plan)
            {
                auto l = w.lock();
                if (l == nullptr || l->gone) return false;
                l->decided.reset(); l->approved = false;
                juce::MessageManager::callAsync ([w, plan] { if (auto l2 = w.lock()) if (auto* p = l2->panel.getComponent()) p->showPlan (plan); });
                while (! l->decided.wait (100)) if (l->stop || l->gone) return false;
                return l->approved.load();
            };
            link->talk = std::make_unique<ai::Conversation> (host.tools ? host.tools() : std::vector<ai::Tool>(), host.transport ? host.transport : ai::httpsTransport(), ch);
        }

        void sendOrStop()
        {
            if (busy) { link->stop = true; link->decided.signal(); return; }
            const auto typed = input.getText().trim();
            if (typed.isEmpty() || mode() < ai::Mode::advise) return;
            const auto text = ai::aboutQuestion (about, typed);
            input.clear();
            askAbout ({});                                                // a question is about it once
            append ("You", text);
            busy = true; link->stop = false;
            refresh();
            std::thread ([l = link, text]
            {
                const auto why = l->talk->ask (text);
                juce::MessageManager::callAsync ([l, why] { if (auto* p = l->panel.getComponent()) p->finished (why); });
            }).detach();
        }

        void finished (const juce::String& why)
        {
            busy = false;
            keepConversation();
            showPlanControls (false);
            if (why.isNotEmpty()) append ("Tonkori", why);
            refresh();
        }

        void append (const juce::String& who, const juce::String& text)
        {
            transcript.moveCaretToEnd();
            transcript.setColour (juce::TextEditor::textColourId, who == "You" ? colours::accent : colours::textDim);
            transcript.insertTextAtCaret ((transcript.isEmpty() ? "" : "\n\n") + who + "\n");
            transcript.setColour (juce::TextEditor::textColourId, colours::text);
            transcript.insertTextAtCaret (text);
            transcript.moveCaretToEnd();
        }

        /** The conversation, written beside the session (when it is kept), after each exchange. */
        void keepConversation()
        {
            ai::Settings s;
            { const juce::ScopedLock sl (link->lock); s = link->settings; }
            if (! s.keepWithSession || ! host.conversationFile || busy) return;
            ai::writeConversation (host.conversationFile(), link->talk->history(), s.model);
        }

        /** The conversation kept with this session, shown and gone on with. */
        void readKeptConversation()
        {
            ai::Settings s;
            { const juce::ScopedLock sl (link->lock); s = link->settings; }
            if (! s.keepWithSession || ! host.conversationFile) return;
            const auto kept = ai::readConversation (host.conversationFile());
            link->talk->setHistory (kept);
            if (link->talk->numMessages() == 0) return;
            append ("Tonkori", "The conversation kept with this session:");
            const auto history = link->talk->history();
            if (auto* list = history.getArray())
                for (auto& m : *list)
                {
                    if (m["content"].isString()) { append (m["role"].toString() == "user" ? "You" : "Claude", m["content"].toString()); continue; }
                    if (m["role"].toString() != "assistant") continue;                  // tool results: what was read, not what was said
                    if (auto* blocks = m["content"].getArray())
                        for (auto& b : *blocks)
                            if (b["type"].toString() == "text" && b["text"].toString().trim().isNotEmpty()) append ("Claude", b["text"].toString());
                }
        }

        /** Claude's words as they are written: a block's first piece starts a new paragraph under "Claude". */
        void appendPiece (const juce::String& piece, bool startsBlock)
        {
            transcript.moveCaretToEnd();
            if (startsBlock)
            {
                transcript.setColour (juce::TextEditor::textColourId, colours::textDim);
                transcript.insertTextAtCaret (juce::String (transcript.isEmpty() ? "" : "\n\n") + "Claude\n");
                transcript.setColour (juce::TextEditor::textColourId, colours::text);
            }
            transcript.insertTextAtCaret (piece);
            transcript.moveCaretToEnd();
        }

        /** This conversation's tokens and price, and the day's spend against the cap. */
        void showCost()
        {
            ai::Usage u; double usd = 0.0, cap = 0.0;
            { const juce::ScopedLock sl (link->lock); u = link->used; usd = link->usedUsd; cap = link->settings.dailyCapUsd; }
            auto k = [] (juce::int64 n) { return n >= 10000 ? juce::String ((double) n / 1000.0, 1) + "k" : juce::String (n); };
            const double today = ai::spend::today (props);
            cost.setText ("This conversation: " + k (u.input + u.cacheRead + u.cacheWrite) + " tokens in (" + k (u.cacheRead) + " from the cache), " + k (u.output) + " out, "
                              + ai::dollars (usd) + ".  Today: " + ai::dollars (today) + (cap > 0.0 ? " of " + ai::dollars (cap) : juce::String (" (no cap)")),
                          juce::dontSendNotification);
            cost.setColour (juce::Label::textColourId, cap > 0.0 && today >= cap ? colours::warn : colours::textDim);
        }

        void logLine (const juce::String& line)
        {
            logLines.add (line.length() > 60000 ? line.substring (0, 60000) + " ..." : line);
            while (logLines.size() > 400) logLines.remove (0);
        }

        void showPlan (const juce::StringArray& plan)
        {
            planLines = plan.size();
            planText.setText ("Claude wants to:\n" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 ")) + plan.joinIntoString ("\n" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 "))), juce::dontSendNotification);
            showPlanControls (true);
        }
        void showPlanControls (bool on)
        {
            for (auto* c : std::initializer_list<juce::Component*> { &planText, &apply, &deny }) c->setVisible (on);
            resized();
        }

        void askForKey()
        {
            auto* aw = new juce::AlertWindow ("Anthropic API key",
                                              "Paste the key from the Anthropic Console. It is kept in this Mac's keychain, sent only to api.anthropic.com, and written to no file.",
                                              juce::MessageBoxIconType::NoIcon, this);
            aw->addTextEditor ("key", {}, {}, true);
            aw->addButton ("Keep", 1, juce::KeyPress (juce::KeyPress::returnKey));
            aw->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
            focusField (*aw, "key");
            aw->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<AssistantPanel> (this), aw] (int r)
            {
                const auto key = aw->getTextEditorContents ("key").trim();
                if (r == 1 && key.isNotEmpty() && safe != nullptr)
                {
                    if (! ai::keys::save (key)) safe->append ("Tonkori", "The keychain did not take the key.");
                    safe->refresh();
                }
            }), true);
        }

        void showLog()
        {
            auto* view = new juce::TextEditor();
            view->setMultiLine (true); view->setReadOnly (true); view->setScrollbarsShown (true);
            view->setFont (mono (12.0f));
            view->setText (logLines.isEmpty() ? juce::String ("Nothing has been sent in this conversation.") : logLines.joinIntoString ("\n\n"));
            view->setSize (760, 520);
            juce::DialogWindow::LaunchOptions o;
            o.content.setOwned (view);
            o.dialogTitle = "What was sent to Claude, and what came back";
            o.dialogBackgroundColour = colours::panel;
            o.escapeKeyTriggersCloseButton = true; o.useNativeTitleBar = true; o.resizable = true;
            o.launchAsync();
        }
    };
}
