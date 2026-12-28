#pragma once

#include "../ai/AiCore.h"
#include "../ai/AiVoice.h"
#include "../llm/LlmLocal.h"
#include "AnswerParts.h"
#include "../net/Gate.h"
#include "Theme.h"

/*  Window > Assistant: the AI mode (Off, Local, Advise, Act), the key, the model, and the
    conversation. Claude's side runs on a worker thread; tools run on the message thread and
    changes wait for a click on the plan. Closing the window or turning the mode down stops
    an exchange where it stands.

    In Local, Tonkori LLM answers (src/llm/LlmLocal.h): a conversation of its own, with the tools
    that read, never sent anywhere. It looks in the library first; under its last answer are the pages it rests on, and
    what can be done with it (AnswerParts.h). What came from no page and not from the session is marked. */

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
            // Local: Tonkori LLM (none: it is not in this copy), whether a session is open, where its conversation is kept, and Settings > AI
            std::shared_ptr<llm::Service> llm;
            std::function<bool()> sessionOpen;
            std::function<juce::File()> localConversationFile;
            std::function<void()> setUpLocal;
            // its library (none: it answers from memory), and the page of a source, shown beside
            std::shared_ptr<llm::LibraryKeeper> library;
            std::function<void (const llm::Source&)> openSource;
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
            localState.setComponentID ("assistant.local.state");
            localState.setColour (juce::Label::textColourId, colours::textDim);
            localState.setFont (font (12.5f));
            addChildComponent (localState);
            localSetUp.setButtonText ("Set up" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")));
            localSetUp.setComponentID ("assistant.local.setup");
            localSetUp.setTooltip ("Settings > AI: Tonkori LLM's folder and its models");
            localSetUp.onClick = [this] { if (host.setUpLocal) host.setUpLocal(); };
            addChildComponent (localSetUp);
            localModel.setComponentID ("assistant.local.model");
            localModel.setTooltip ("Which model answers. Automatic: Deep when nothing is playing and it fits in memory, otherwise Quick. Deep is slower, and says more often when it does not know.");
            if (host.llm != nullptr)
            {
                localModel.addItem ("Automatic", 1); localIds.add ("auto");
                for (auto& m : host.llm->list()) if (m.id == "quick" || m.id == "deep") { localModel.addItem (m.name, localModel.getNumItems() + 1); localIds.add (m.id); }
            }
            localModel.onChange = [this]
            {
                const int i = localModel.getSelectedItemIndex();
                if (host.llm == nullptr || ! juce::isPositiveAndBelow (i, localIds.size())) return;
                host.llm->change ([&] (llm::Settings& s) { s.model = localIds[i]; });
                host.llm->lookAgain();
            };
            addChildComponent (localModel);
            pulse.tick = [this] { showLocalState(); };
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
            addChildComponent (foot);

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
            input.onReturnKey = [this] { sendOrStop(); };
            input.setComponentID ("assistant.input");
            addAndMakeVisible (input);
            send.onClick = [this] { sendOrStop(); };
            send.setComponentID ("assistant.send");
            talk.setButtonText ("Talk");
            talk.setComponentID ("assistant.talk");
            talk.setTooltip ("Hold to speak, let go to ask (or hold Option Space). Heard on this Mac with the Speech-to-Text model; "
                             "in Local the words stay on it too; in Advise and Act the words leave, never the sound. Right-click to choose the input.");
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
                transcript.clear();
                foot.setVisible (false);
                if (local()) { link->localTalk->clear(); localLog.clear(); localTokens = 0; localSpeed = 0; }
                else
                {
                    link->talk->clear(); logLines.clear();
                    const juce::ScopedLock sl (link->lock); link->used = {}; link->usedUsd = 0.0;
                }
                showCost();
                keepConversation();                                         // a new conversation: the kept one goes
            };
            sent.setButtonText ("What was sent"); sent.setTooltip ("Everything this conversation sent and received, word for word: to Claude in Advise and Act, to Tonkori LLM on this Mac in Local");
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

            if (net::unplugged() && link->settings.mode >= ai::Mode::advise) change ([] (ai::Settings& s) { s.mode = ai::Mode::local; });
            makeConversation();
            readKeptConversation();
            refresh();
            setSize (560, 680);
        }

        ~AssistantPanel() override
        {
            ticker.stopTimer();
            pulse.stopTimer();
            if (listener != nullptr && listeningOn != nullptr) listeningOn->removeAudioCallback (listener.get());
            input.removeKeyListener (&talkKeys);
            removeKeyListener (&talkKeys);
            link->gone = true; link->stop = true;
            if (link->planning) { link->planning = false; if (link->endPlan) link->endPlan(); }        // closed in the middle of a plan: its Undo step ends here
            link->decided.signal();
        }

        //==============================================================================
        ai::Mode mode() const { const juce::ScopedLock sl (link->lock); return link->settings.mode; }

        void setMode (ai::Mode m)
        {
            if (m >= ai::Mode::advise && net::unplugged()) { append ("Tonkori", net::whyNot (net::What::claude)); m = juce::jmin (mode(), ai::Mode::local); }
            const auto was = mode();
            change ([m] (ai::Settings& s) { s.mode = m; });
            if (busy && (m < ai::Mode::advise || (busyLocal && m != ai::Mode::local))) { link->stop = true; link->decided.signal(); }       // turning it down stops what is running
            if (m == ai::Mode::off && was != m && host.llm != nullptr)
                std::thread ([s = host.llm] { s->unload(); }).detach();                         // Off gives its memory back
            refresh();
        }

        /** The switch was turned: on, Advise and Act cannot be chosen, and a mode that was one of them becomes Local. */
        void unpluggedChanged()
        {
            if (net::unplugged() && mode() >= ai::Mode::advise) setMode (ai::Mode::local);
            refresh();
        }

        /** A conversation from the Tonkori LLM window goes on here, in Local. */
        void takeOver (const juce::var& messages, const juce::String& title)
        {
            if (busy || link->localTalk == nullptr) return;
            setMode (ai::Mode::local);
            link->localTalk->setHistory (messages);
            foot.setVisible (false);
            append ("Tonkori", "From the Tonkori LLM window: " + title);
            showHistory (messages, "Tonkori LLM");
            keepConversation();
            refresh();
        }
        AnswerFoot& answerFoot() noexcept { return foot; }

        /** True when a question goes to Tonkori LLM. */
        bool local() const { return mode() == ai::Mode::local && link->localTalk != nullptr; }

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
            switch (ai::voice::routeFor (mode(), h.text, local() && host.llm->seen().setUp))
            {
                case ai::voice::Route::send:    sendText (h.text); break;
                case ai::voice::Route::box:
                    input.setText (h.text, false);
                    append ("Tonkori", "Heard, and left in the box: Tonkori LLM has no model here yet (Settings > AI), and Local sends nothing. Advise and Act ask Claude.");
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
            const bool here = local();
            for (auto* c : std::initializer_list<juce::Component*> { &keyState, &setKey, &removeKey, &model }) c->setVisible (claude);
            localState.setVisible (here); localModel.setVisible (here);
            if (here)
            {
                auto row = keys;
                if (localSetUp.isVisible()) { localSetUp.setBounds (row.removeFromRight (84)); row.removeFromRight (8); }
                localModel.setBounds (row.removeFromRight (180)); row.removeFromRight (8);
                localState.setBounds (row);
            }
            else localSetUp.setVisible (false);
            askFirst.setVisible (mode() == ai::Mode::act);
            setKey.setBounds (keys.removeFromRight (84)); keys.removeFromRight (4);
            removeKey.setBounds (keys.removeFromRight (70)); keys.removeFromRight (8);
            model.setBounds (keys.removeFromRight (180)); keys.removeFromRight (8);
            keyState.setBounds (keys);
            r.removeFromTop (4);
            {
                auto row = r.removeFromTop (22);
                askFirst.setBounds (row.removeFromLeft (170));
                keep.setVisible (claude || here);
                if (here) row = row.withX (askFirst.getX());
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
                const bool shown = (claude || here) && about.isNotEmpty();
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
            cost.setVisible (claude || here);
            cost.setBounds (r.removeFromBottom (claude || here ? 18 : 0));
            r.removeFromBottom (4);
            if (here && foot.isVisible())
            {
                foot.setBounds (r.removeFromBottom (juce::jmin (r.getHeight() / 2, foot.heightFor (r.getWidth()))));
                r.removeFromBottom (6);
            }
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
            std::atomic<bool> stop { false }, gone { false }, approved { false }, sessionIsOpen { false };
            juce::WaitableEvent decided;
            juce::PropertiesFile* props = nullptr;                        // the app's: it outlives every window
            std::function<void (const juce::StringArray&)> beginPlan;
            std::function<void()> endPlan;
            bool planning = false;                                        // a plan's changes are being made; message thread only
            ai::Usage used;                                               // this conversation's tokens, under the lock
            double usedUsd = 0.0;
            std::unique_ptr<ai::Conversation> talk;
            std::unique_ptr<llm::Local> localTalk;                        // Tonkori LLM's, in Local: nothing of it is in Claude's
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
        struct Ticker : public juce::Timer { std::function<void()> tick; void timerCallback() override { if (tick) tick(); } } ticker, pulse;
        // Local: what Tonkori LLM is doing
        juce::Label localState;
        AnswerFoot foot { { [this] (const llm::Source& s) { if (host.openSource) host.openSource (s); },
                            [this] (const juce::String& words, bool correction)
                            {
                                if (host.library == nullptr) return;
                                std::thread ([k = host.library, q = foot.exchange().question, words, correction] { k->librarian->notebook.add (q, words, correction); k->wake(); }).detach();
                            },
                            [this] { if (! busy && local()) ask (foot.exchange().question, true); },
                            [this] { resized(); },
                            [this] (const juce::String& q, const juce::String& right) { if (host.llm != nullptr) std::thread ([s = host.llm, q, right] { llm::exam::addOwn (*s, q, right); }).detach(); } } };
        juce::TextButton localSetUp;
        juce::ComboBox localModel;
        juce::StringArray localIds, localLog;
        juce::String localLine;                                           // while it works: loading, reading the question, thinking
        double localFraction = -1.0, localSpeed = 0;
        int localTokens = 0;
        bool busyLocal = false;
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
            for (int i = 0; i < 4; ++i)
            {
                modes[i]->setToggleState (i == (int) s.mode, juce::dontSendNotification);
                const bool online = i >= (int) ai::Mode::advise;
                modes[i]->setEnabled (! (online && net::unplugged()));
                modes[i]->setTooltip (online && net::unplugged() ? net::whyNot (net::What::claude) : ai::modeBlurb ((ai::Mode) i));
            }
            blurb.setText ((net::unplugged() ? "Unplugged. " : "") + ai::modeBlurb (s.mode), juce::dontSendNotification);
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
            send.setEnabled (busy || s.mode >= ai::Mode::advise || local());
            input.setEnabled (s.mode >= ai::Mode::advise || local());
            input.setTextToShowWhenEmpty (local() ? "Ask anything, or about the session" : "Ask about the session, or say what you want done", colours::textFaint);
            if (local()) { pulse.startTimer (700); showLocalState(); } else pulse.stopTimer();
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
                auto done = std::make_shared<juce::WaitableEvent>();            // (shared: when the window goes, this stops waiting before the message has run)
                juce::MessageManager::callAsync ([w, f, done] { if (auto l2 = w.lock(); l2 != nullptr && ! l2->gone) f (*l2); done->signal(); });
                while (! done->wait (100)) if (l->gone) return;
            };
            ch.beginChanges = [onMessageThread] (const juce::StringArray& plan) { onMessageThread ([plan] (Link& l) { if (l.beginPlan) { l.beginPlan (plan); l.planning = true; } }); };
            ch.endChanges = [onMessageThread] { onMessageThread ([] (Link& l) { l.planning = false; if (l.endPlan) l.endPlan(); }); };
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
            if (host.llm == nullptr) return;

            // Local: Tonkori LLM, on the same worker thread, with the same way to the tools that read
            llm::Local::Host lh;
            lh.runTool = ch.runTool;
            lh.cancelled = [w]
            {
                auto l = w.lock();
                if (l == nullptr || l->stop.load() || l->gone.load()) return true;
                const juce::ScopedLock sl (l->lock);
                return l->settings.mode != ai::Mode::local;                 // read live, as Claude's side reads it
            };
            // the setting read as it is now; the plan is shown as Claude's is, and its changes are one Undo
            lh.mayChange = [s = host.llm] { return s->settings().mayChange; };
            lh.approve = ch.approve;
            lh.beginChanges = ch.beginChanges;
            lh.endChanges = ch.endChanges;
            lh.sessionOpen = [w]
            {
                auto l = w.lock();
                return l != nullptr && l->sessionIsOpen.load();
            };
            lh.say = [w] (const juce::String& who, const juce::String& text)
            {
                juce::MessageManager::callAsync ([w, who, text] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) p->append (who, text); });
            };
            lh.sayPartial = [w] (const juce::String& who, const juce::String& piece, bool starts)
            {
                juce::MessageManager::callAsync ([w, who, piece, starts] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) p->appendPiece (piece, starts, who); });
            };
            lh.status = [w] (const juce::String& line, double fraction)
            {
                juce::MessageManager::callAsync ([w, line, fraction] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) { p->localLine = line; p->localFraction = fraction; p->showLocalState(); } });
            };
            lh.log = [w] (const juce::String& line)
            {
                juce::MessageManager::callAsync ([w, line] { if (auto l = w.lock()) if (auto* p = l->panel.getComponent()) p->logLine (line, true); });
            };
            link->localTalk = std::make_unique<llm::Local> (host.llm, host.tools ? host.tools() : std::vector<ai::Tool>(), lh, host.library != nullptr ? host.library->librarian : nullptr);
        }

        /** The line beside the model's name: what it is doing, or how it stands. */
        void showLocalState()
        {
            if (! local()) return;
            if (host.library != nullptr && isShowing()) host.library->watch (false);
            const auto seen = host.llm->seen();
            const bool setUp = seen.setUp || ! seen.looked;
            const auto dots = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
            juce::String line = localLine;
            if (line.isNotEmpty() && localFraction >= 0.0) line << "  (" << juce::roundToInt (localFraction * 100.0) << " %)";
            if (line.isEmpty())
                line = ! seen.looked ? "Looking for its model" + dots : ! seen.setUp ? juce::String (seen.folder == juce::File() ? "No model yet" : ! seen.connected ? "Its drive is not connected" : "Its model is not in the folder")
                     : seen.loaded.isNotEmpty() ? juce::String ("Ready, on this Mac") : juce::String ("On this Mac; loads when you ask");
            localState.setText (line, juce::dontSendNotification);
            localState.setTooltip (line);
            const int i = localIds.indexOf (host.llm->settings().model);
            if (localModel.getSelectedItemIndex() != i) localModel.setSelectedItemIndex (i, juce::dontSendNotification);
            localModel.setEnabled (! busy);
            if (localSetUp.isVisible() == setUp) { localSetUp.setVisible (! setUp); resized(); }
        }

        void sendOrStop()
        {
            if (busy) { link->stop = true; link->decided.signal(); return; }
            const auto typed = input.getText().trim();
            const bool here = local();
            if (typed.isEmpty() || (mode() < ai::Mode::advise && ! here)) return;
            const auto text = ai::aboutQuestion (about, typed);
            input.clear();
            askAbout ({});                                                // a question is about it once
            ask (text, false);
        }

        /** `longer`: "Think longer" under Tonkori LLM's last answer. */
        void ask (const juce::String& text, bool longer)
        {
            const bool here = local();
            if (foot.isVisible())
            {
                // the pages the last answer rested on stay with it, as words
                for (auto& s : foot.exchange().sources) mark ("[" + juce::String (s.number) + "] " + llm::Librarian::whereWords (s));
                foot.setVisible (false);
            }
            append ("You", longer ? text + "  (think longer)" : text);
            busy = true; busyLocal = here; link->stop = false;
            link->sessionIsOpen = host.sessionOpen && host.sessionOpen();
            refresh();
            if (here)
            {
                std::thread ([l = link, text, longer]
                {
                    const auto o = l->localTalk->ask (text, longer);
                    juce::MessageManager::callAsync ([l, o, text, longer] { if (auto* p = l->panel.getComponent()) p->finishedLocal (o, text, longer); });
                }).detach();
                return;
            }
            std::thread ([l = link, text]
            {
                const auto why = l->talk->ask (text);
                juce::MessageManager::callAsync ([l, why] { if (auto* p = l->panel.getComponent()) p->finished (why); });
            }).detach();
        }

        /** Tonkori LLM has answered, or could not. What did not come from the session says so under it. */
        void finishedLocal (const llm::Local::Outcome& o, const juce::String& text, bool longer)
        {
            localTokens += o.tokens;
            if (o.tokensPerSecond > 0) localSpeed = o.tokensPerSecond;
            localLine = {}; localFraction = -1.0;
            auto e = llm::Exchanged::from (text, o.who, o.answer, o.looked, o.marks, o.notChecked(), o.problem);
            if (const auto words = answers::memoryWords (e); words.isNotEmpty() && ! o.fromSession) mark (words);
            if (e.notice.isNotEmpty()) mark (e.notice);
            if (o.answered && host.library != nullptr)
            {
                e.notChecked = false; e.marks.clear(); e.notice = {};      // said in the conversation already
                foot.show (e, ! longer, o.fromSession);
                foot.setVisible (true);
            }
            host.llm->lookAgain();
            finished (o.problem);
        }

        /** A quiet line under an answer. */
        void mark (const juce::String& text)
        {
            transcript.moveCaretToEnd();
            transcript.setColour (juce::TextEditor::textColourId, colours::textDim);
            transcript.setFont (font (12.0f));
            transcript.insertTextAtCaret ("\n" + text);
            transcript.setFont (font (13.5f));
            transcript.setColour (juce::TextEditor::textColourId, colours::text);
            transcript.moveCaretToEnd();
        }

        void finished (const juce::String& why)
        {
            busy = busyLocal = false;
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
            if (! s.keepWithSession || busy) return;
            if (host.conversationFile) ai::writeConversation (host.conversationFile(), link->talk->history(), s.model);
            if (host.localConversationFile && link->localTalk != nullptr) ai::writeConversation (host.localConversationFile(), link->localTalk->history(), "tonkori-llm");
        }

        /** The conversation kept with this session, shown and gone on with. */
        void readKeptConversation()
        {
            ai::Settings s;
            { const juce::ScopedLock sl (link->lock); s = link->settings; }
            if (! s.keepWithSession) return;
            if (host.conversationFile)
            {
                link->talk->setHistory (ai::readConversation (host.conversationFile()));
                if (link->talk->numMessages() > 0) { append ("Tonkori", "The conversation kept with this session:"); showHistory (link->talk->history(), "Claude"); }
            }
            if (host.localConversationFile && link->localTalk != nullptr)
            {
                link->localTalk->setHistory (ai::readConversation (host.localConversationFile()));
                if (link->localTalk->numMessages() > 0) { append ("Tonkori", "And with Tonkori LLM, on this Mac:"); showHistory (link->localTalk->history(), "Tonkori LLM"); }
            }
        }

        void showHistory (const juce::var& history, const juce::String& who)
        {
            if (auto* list = history.getArray())
                for (auto& m : *list)
                {
                    if (m["content"].isString()) { append (m["role"].toString() == "user" ? "You" : who, m["content"].toString()); continue; }
                    if (m["role"].toString() != "assistant") continue;                  // tool results: what was read, not what was said
                    if (auto* blocks = m["content"].getArray())
                        for (auto& b : *blocks)
                            if (b["type"].toString() == "text" && b["text"].toString().trim().isNotEmpty()) append (who, b["text"].toString());
                }
        }

        /** Words as they are written: a block's first piece starts a new paragraph under who says them. */
        void appendPiece (const juce::String& piece, bool startsBlock, const juce::String& who = "Claude")
        {
            transcript.moveCaretToEnd();
            if (startsBlock)
            {
                transcript.setColour (juce::TextEditor::textColourId, colours::textDim);
                transcript.insertTextAtCaret (juce::String (transcript.isEmpty() ? "" : "\n\n") + who + "\n");
                transcript.setColour (juce::TextEditor::textColourId, colours::text);
            }
            transcript.insertTextAtCaret (piece);
            transcript.moveCaretToEnd();
        }

        /** This conversation's tokens and price, and the day's spend against the cap. */
        void showCost()
        {
            if (local())
            {
                cost.setText ("On this Mac: nothing sent, nothing spent." + (localTokens > 0 ? "  " + juce::String (localTokens) + " tokens written" + (localSpeed > 0 ? ", " + juce::String (localSpeed, 1) + " a second" : juce::String()) : juce::String()),
                              juce::dontSendNotification);
                cost.setColour (juce::Label::textColourId, colours::textDim);
                return;
            }
            ai::Usage u; double usd = 0.0, cap = 0.0;
            { const juce::ScopedLock sl (link->lock); u = link->used; usd = link->usedUsd; cap = link->settings.dailyCapUsd; }
            auto k = [] (juce::int64 n) { return n >= 10000 ? juce::String ((double) n / 1000.0, 1) + "k" : juce::String (n); };
            const double today = ai::spend::today (props);
            cost.setText ("This conversation: " + k (u.input + u.cacheRead + u.cacheWrite) + " tokens in (" + k (u.cacheRead) + " from the cache), " + k (u.output) + " out, "
                              + ai::dollars (usd) + ".  Today: " + ai::dollars (today) + (cap > 0.0 ? " of " + ai::dollars (cap) : juce::String (" (no cap)")),
                          juce::dontSendNotification);
            cost.setColour (juce::Label::textColourId, cap > 0.0 && today >= cap ? colours::warn : colours::textDim);
        }

        void logLine (const juce::String& line, bool here = false)
        {
            auto& lines = here ? localLog : logLines;
            lines.add (line.length() > 60000 ? line.substring (0, 60000) + " ..." : line);
            while (lines.size() > 400) lines.remove (0);
        }

        void showPlan (const juce::StringArray& plan)
        {
            planLines = plan.size();
            planText.setText ((busyLocal ? "Tonkori LLM wants to:\n" : "Claude wants to:\n") + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 ")) + plan.joinIntoString ("\n" + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa2 "))), juce::dontSendNotification);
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
            const auto& lines = local() ? localLog : logLines;
            view->setText (lines.isEmpty() ? juce::String ("Nothing has been sent in this conversation.") : lines.joinIntoString ("\n\n"));
            view->setSize (760, 520);
            juce::DialogWindow::LaunchOptions o;
            o.content.setOwned (view);
            o.dialogTitle = local() ? "What Tonkori LLM was asked on this Mac, and what it answered" : "What was sent to Claude, and what came back";
            o.dialogBackgroundColour = colours::panel;
            o.escapeKeyTriggersCloseButton = true; o.useNativeTitleBar = true; o.resizable = true;
            o.launchAsync();
        }
    };
}
