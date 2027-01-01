#pragma once
/*  Tonkori Miniatures (Build 64, item 64.2, docs/prompts/BUILD64-MINIATURES.md): the family every Miniature belongs to.

    What every Miniature has, written once here:
    - 64-bit from the first sample in to the last out: processesInDouble() is true; a 32-bit block is widened at its
      edges and the effect renders in double.
    - A serial: a 64-bit number made when the instance is made, kept in the session, shown on the plate. It sets the
      instance's tolerances (each Miniature lists them, with the band each stays inside). Exact, a switch under the
      lid, turns the tolerances off. Recast (a new serial) and Match Serial... are each one step of Edit > Undo.
      Presets never change it.
    - Hands: switches that act while held (the mouse, a key while the window is in front) and that automation can
      write like any other parameter.
    - One face: a stage at the top drawn from the DSP's own numbers on the display's refresh, the hands under it,
      four controls in a row below (how much, what shape, how long, mix, each role in its own colour from the current
      scheme), the plate at the lower right, and the lid: at most six more settings, Recast, Match Serial... and Exact.

    The DSP of each Miniature is in its own header (EarthshineDsp.h, ...), standard C++ doubles with no JUCE. */

#include "Fx64.h"
#include "FxUI.h"
#include "MiniatureCore.h"
#include <random>
#include <set>

namespace tonkori::fx
{
    /** Set by the main window (MainMiniatures.inc): records one step of Edit > Undo for a change that no parameter
        carries (a Miniature's serial). step (p, true) makes the change and step (p, false) takes it back, each time
        with the processor found again by its plug-in in the session. Returns false when the processor is in no open
        session; the caller then makes the change without an undo step. */
    using UndoStep = std::function<void (Processor&, bool redo)>;
    inline std::function<bool (Processor&, const juce::String& name, UndoStep)>& undoStepHook()
    {
        static std::function<bool (Processor&, const juce::String&, UndoStep)> hook;
        return hook;
    }

    /** Set by the main window: puts audio on the timeline as a clip, on the track the processor is on. timeline is
        where it played (seconds), or negative when it did not play with the transport running (the clip then goes at
        the insert marker). Returns a line for the status bar, empty when it could not. */
    inline std::function<juce::String (Processor&, const juce::AudioBuffer<float>& audio, double rate, double timeline, const juce::String& name)>& liftToTimelineHook()
    {
        static std::function<juce::String (Processor&, const juce::AudioBuffer<float>&, double, double, const juce::String&)> hook;
        return hook;
    }

    class Miniature : public Processor
    {
    public:
        /** A thing you hold. key: the computer key that holds it while the window is in front. rest: how long after
            release it is back at rest. sameAfter: whether the output is then the same as if it had never been held
            (false for one whose effect rings on, as a struck spring does). */
        struct Hand
        {
            juce::String id, name, what;
            juce::juce_wchar key = 0;
            double rest = 0.0;
            bool sameAfter = true;
        };

        static constexpr int faceWidth = 760, faceHeight = 440;
        static inline const juce::String category { "Miniatures" };

        Miniature (const Info& i, Layout l) : Processor (i, withFamily (std::move (l)))
        {
            exactP = rawPtr ("exact");
            serialNow.store (freshSerial());
        }

        //==============================================================================
        // What each Miniature says about itself
        /** Its four controls, in role order: how much, what shape, how long, mix. */
        virtual std::array<juce::String, 4> faceIds() const = 0;
        /** The settings under the lid (at most six, Exact among them). */
        virtual juce::StringArray lidIds() const = 0;
        virtual std::vector<Hand> hands() const = 0;
        /** The tolerances the serial sets (scalar ones, each with its band). */
        virtual const std::vector<mini::Tolerance>& tolerances() const = 0;
        /** What else the serial sets that is a pattern rather than a number ("the order Shuffle plays its slices in"). */
        virtual juce::String serialSetsAlso() const { return {}; }

        /** Buttons beside the hands for one-off actions (Palimpsest's Lift to Timeline). Message thread. */
        struct Action { juce::String id, name, tooltip; std::function<void()> run; };
        virtual std::vector<Action> actions() { return {}; }

        /** The picture: drawn from the DSP's published numbers. seconds: the display's clock. */
        virtual void drawStage (juce::Graphics&, juce::Rectangle<float> area, double seconds) = 0;
        /** A press, drag or release on the stage (0, 1, 2): reels to drag, pads to hold. Return true if taken. */
        virtual bool stageMouse (const juce::MouseEvent&, juce::Rectangle<float>, int phase) { juce::ignoreUnused (phase); return false; }
        /** Whether the hands are drawn on the stage (pads) rather than as a row of buttons under it. */
        virtual bool handsOnStage() const { return false; }
        /** The numbers the picture is drawn from (the tests compare them with what the sound does). */
        virtual std::vector<double> stageNumbers() const = 0;
        /** Its figure is told the same. */
        void tellFigure (std::array<float, 32>& to) const override { const auto v = stageNumbers(); for (size_t k = 0; k < to.size(); ++k) to[k] = k < v.size() ? (float) v[k] : 0.0f; }
        /** How long after a hand is held its effect is first heard: 0 for most; an echo's, a delay later. */
        virtual double handHeardAfter (int index) const { juce::ignoreUnused (index); return 0.0; }
        /** How engaged each hand is now, 0 to 1, as the DSP last saw it. */
        virtual double handActivity (int index) const = 0;

        //==============================================================================
        // The serial
        std::uint64_t serial() const noexcept { return serialNow.load(); }
        bool exact() const noexcept { return exactP->load() > 0.5f; }
        /** The value of tolerance `index` in force: this serial's, or the nominal under Exact. */
        double tolerance (int index) const
        {
            const auto& t = tolerances();
            if (index < 0 || index >= (int) t.size()) return 0.0;
            return exact() ? t[(size_t) index].nominal : mini::toleranceValue (t[(size_t) index], serial(), index);
        }
        /** What the DSP seeds its patterns from: the serial, or one fixed number under Exact (every instance alike). */
        std::uint64_t seed() const noexcept { return exact() ? 0x7E57AB1E5EED0001ull : serial(); }
        /** Changes whenever the serial does (the DSP looks at it each block). */
        std::uint32_t serialEpoch() const noexcept { return epoch.load(); }

        void setSerial (std::uint64_t s)
        {
            serialNow.store (s);
            epoch.fetch_add (1);
        }
        /** A new serial, as one undo step. */
        void recast() { changeSerial (freshSerial(), "Recast " + info.name); }
        /** Another instance's serial, as one undo step. */
        void matchSerial (std::uint64_t s) { changeSerial (s, "Match Serial on " + info.name); }

        static std::uint64_t freshSerial()
        {
            static std::random_device rd;
            static std::atomic<std::uint64_t> counter { 0 };
            std::uint64_t s = ((std::uint64_t) rd() << 32) ^ (std::uint64_t) rd();
            s ^= (std::uint64_t) juce::Time::getHighResolutionTicks() + (counter.fetch_add (1) * 0x9E3779B97F4A7C15ull);
            std::uint64_t m = s;
            return mini::splitmix (m);
        }

        //==============================================================================
        // Hands
        int handIndex (const juce::String& id) const
        {
            const auto h = hands();
            for (size_t i = 0; i < h.size(); ++i) if (h[i].id == id) return (int) i;
            return -1;
        }
        /** Holds or lets go of a hand, as a person does: one gesture from press to release, so automation that is
            recording writes the whole hold. */
        void hold (const juce::String& id, bool down)
        {
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id));
            if (rp == nullptr) return;
            if (down)
            {
                if (rp->getValue() > 0.5f) return;
                rp->beginChangeGesture();
                rp->setValueNotifyingHost (1.0f);
                gestureOpen.insert (id);
            }
            else
            {
                if (rp->getValue() < 0.5f && gestureOpen.count (id) == 0) return;
                rp->setValueNotifyingHost (0.0f);
                if (gestureOpen.erase (id) > 0) rp->endChangeGesture();
            }
        }
        bool held (const juce::String& id) const
        {
            if (auto* a = liveValue (apvts, id)) return a->load() > 0.5f;
            return false;
        }

        /** MIDI notes hold the hands (the instrument path, stage 2): middle C (note 60) holds the first hand, the C
            sharp above it the second, and so on up. Held while the note is, as a held key; all notes off lets go.
            On an instrument, notes play instead. */
        static constexpr int firstHandNote = 60;
        virtual bool notesHoldHands() const { return true; }
        bool handsAnswerMidi() const override { return notesHoldHands(); }
        /** Whether a MIDI note holds hand `index` now (audio thread). Each Miniature reads it with its hand's switch. */
        bool midiHolds (int index) const noexcept { return index >= 0 && index < (int) midiHeld.size() && midiHeld[(size_t) index]; }

        //==============================================================================
        bool processesInDouble() const override { return true; }
        void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>* key) override
        {
            takeHandsFromMidi();
            widen.run (io, key, [this] (juce::AudioBuffer<double>& d, const juce::AudioBuffer<double>*) { render (d); });
        }
        void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { takeHandsFromMidi(); render (io); }

        void prepare (double r, int maxBlock, int ch) override
        {
            numCh = juce::jmin (ch, maxChannels);
            widen.prepare (numCh, 1, maxBlock);
            prepareMiniature (r, maxBlock, numCh);
        }

        /** The host's reset (a render starting, the transport jumping): the DSP back to where it starts, so the same
            serial renders the same file every time. */
        void reset() override { midiHeld.fill (false); resetState(); }

        void writeExtraState (juce::ValueTree& t) const override
        {
            t.setProperty ("serial", juce::String (mini::serialText (serial())), nullptr);
            writeMore (t);
        }
        void readExtraState (const juce::ValueTree& t) override
        {
            std::uint64_t s = 0;
            if (t.hasProperty ("serial") && mini::parseSerial (t["serial"].toString().toStdString(), s)) setSerial (s);
            readMore (t);
        }

        std::unique_ptr<juce::Component> createPanel() override;

        /** The tempo from the host (120 BPM without one). Audio thread safe. */
        double bpm() const
        {
            if (auto* ph = getPlayHead())
                if (auto pos = ph->getPosition())
                    if (auto b = pos->getBpm()) return *b > 1.0 ? *b : 120.0;
            return 120.0;
        }

    protected:
        virtual void prepareMiniature (double rate, int maxBlock, int channels) = 0;
        virtual void render (juce::AudioBuffer<double>&) = 0;
        virtual void writeMore (juce::ValueTree&) const {}
        virtual void readMore (const juce::ValueTree&) {}

        int numCh = 2;

        static Layout withFamily (Layout l)
        {
            l.add (boolParam ("exact", "Exact", false));
            return l;
        }

    private:
        std::atomic<float>* exactP = nullptr;
        std::atomic<std::uint64_t> serialNow { 0 };
        std::atomic<std::uint32_t> epoch { 1 };
        std::set<juce::String> gestureOpen;
        Widen widen;
        std::array<bool, 16> midiHeld {};      // as many as Noctiluca has pads

        /** The block's notes onto the hands, before the block renders (hands act per block, as a held key does). */
        void takeHandsFromMidi() noexcept
        {
            if (! notesHoldHands()) return;
            if (auto* midi = blockMidi())
                for (const auto meta : *midi)
                {
                    const auto m = meta.getMessage();
                    if (m.isAllNotesOff() || m.isAllSoundOff()) { midiHeld.fill (false); continue; }
                    if (! m.isNoteOnOrOff()) continue;
                    const int i = m.getNoteNumber() - firstHandNote;
                    if (i >= 0 && i < (int) midiHeld.size()) midiHeld[(size_t) i] = m.isNoteOn();
                }
        }

        void changeSerial (std::uint64_t to, const juce::String& name)
        {
            const auto from = serial();
            if (from == to) return;
            UndoStep step = [from, to] (Processor& p, bool redo)
            {
                if (auto* m = dynamic_cast<Miniature*> (&p)) m->setSerial (redo ? to : from);
            };
            auto& hook = undoStepHook();
            if (! (hook && hook (*this, name, step))) step (*this, true);
        }
    };

    //==============================================================================
    namespace miniui
    {
        namespace col = tonkori::ui::colours;

        /** The colour of each control position's role, from the current scheme: how much, what shape, how long, mix. */
        inline juce::Colour roleColour (int role)
        {
            switch (role)
            {
                case 0:  return col::trackColour (1);    // how much
                case 1:  return col::trackColour (0);    // what shape
                case 2:  return col::trackColour (2);    // how long
                default: return col::text;               // mix: ink
            }
        }

        /** The stage: the Miniature's picture, redrawn on the display's refresh. */
        class Stage : public juce::Component
        {
        public:
            explicit Stage (Miniature& m) : mini (m), vblank (this, [this] (double t) { clock = t; repaint(); })
            {
                setOpaque (true);
                setComponentID ("mini.stage");
            }
            void paint (juce::Graphics& g) override
            {
                g.fillAll (col::lane);
                mini.drawStage (g, getLocalBounds().toFloat(), clock);
                g.setColour (col::line);
                g.drawRect (getLocalBounds(), 1);
            }
            void mouseDown (const juce::MouseEvent& e) override { mini.stageMouse (e, getLocalBounds().toFloat(), 0); }
            void mouseDrag (const juce::MouseEvent& e) override { mini.stageMouse (e, getLocalBounds().toFloat(), 1); }
            void mouseUp (const juce::MouseEvent& e) override   { mini.stageMouse (e, getLocalBounds().toFloat(), 2); }
            double clock = 0.0;
        private:
            Miniature& mini;
            juce::VBlankAttachment vblank;
        };

        /** A hand: held while the mouse is down; Shift-click latches it (Shift-click again lets go). */
        class HandButton : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
        {
        public:
            HandButton (Miniature& m, const Miniature::Hand& h, int index) : mini (m), hand (h), idx (index)
            {
                setComponentID ("mini.hand." + h.id);
                setTooltip (h.what + (h.key != 0 ? juce::String ("  (hold ") + juce::String::charToString (h.key).toUpperCase() + ")" : juce::String()) + "  Shift-click latches it.");
                startTimerHz (30);
            }
            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (1.5f);
                const float lit = (float) juce::jlimit (0.0, 1.0, juce::jmax (mini.handActivity (idx), mini.held (hand.id) ? 1.0 : 0.0));
                g.setColour (col::panelHi.interpolatedWith (col::text, 0.85f * lit));
                g.fillRoundedRectangle (r, 5.0f);
                g.setColour (latched ? col::text : col::lineStrong);
                g.drawRoundedRectangle (r, 5.0f, latched ? 1.6f : 1.0f);
                g.setColour (lit > 0.5f ? col::bg : col::textDim);
                g.setFont (tonkori::ui::font (12.0f, true));
                g.drawText (hand.name, r.toNearestInt(), juce::Justification::centred);
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                if (e.mods.isShiftDown())
                {
                    latched = ! latched;
                    mini.hold (hand.id, latched);
                }
                else if (! latched) mini.hold (hand.id, true);
                repaint();
            }
            void mouseUp (const juce::MouseEvent&) override
            {
                if (! latched) mini.hold (hand.id, false);
                repaint();
            }
            const Miniature::Hand hand;
        private:
            Miniature& mini;
            int idx;
            bool latched = false;
            void timerCallback() override { repaint(); }
        };

        /** The plate: the serial, engraved. A click copies it. */
        class Plate : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
        {
        public:
            explicit Plate (Miniature& m) : mini (m)
            {
                setComponentID ("mini.plate");
                setTooltip ("This instance's serial. Click to copy it; Match Serial... under the lid takes one.");
                startTimerHz (4);
            }
            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat().reduced (1.0f);
                g.setColour (col::panelHi);
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (col::lineStrong);
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
                for (auto c : { r.getTopLeft() + juce::Point<float> (6, 6), r.getTopRight() + juce::Point<float> (-6, 6),
                                r.getBottomLeft() + juce::Point<float> (6, -6), r.getBottomRight() + juce::Point<float> (-6, -6) })
                    g.fillEllipse (juce::Rectangle<float> (3.0f, 3.0f).withCentre (c));
                auto t = r.reduced (14.0f, 6.0f);
                g.setColour (col::textFaint);
                g.setFont (tonkori::ui::font (10.0f, true));
                g.drawText ("TONKORI  " + mini.info.name.toUpperCase() + (mini.exact() ? "  EXACT" : ""), t.removeFromTop (14.0f).toNearestInt(), juce::Justification::centredLeft);
                g.setColour (mini.exact() ? col::textDim : col::text);
                g.setFont (tonkori::ui::mono (13.0f));
                g.drawText ("No. " + juce::String (mini::serialText (mini.serial())), t.toNearestInt(), juce::Justification::centredLeft);
            }
            void mouseUp (const juce::MouseEvent&) override { juce::SystemClipboard::copyTextToClipboard (juce::String (mini::serialText (mini.serial()))); }
        private:
            Miniature& mini;
            void timerCallback() override { repaint(); }
        };

        /** The face: stage, hands, the four controls, the plate, and the lid. */
        class Face : public juce::Component
        {
        public:
            explicit Face (Miniature& m) : mini (m), stage (m), plate (m)
            {
                setComponentID ("mini.face");
                setWantsKeyboardFocus (true);
                addAndMakeVisible (stage);
                const auto hs = m.hands();
                if (! m.handsOnStage())
                    for (size_t i = 0; i < hs.size(); ++i) addAndMakeVisible (handButtons.add (new HandButton (m, hs[i], (int) i)));
                for (auto& a : m.actions())
                {
                    auto* b = actionButtons.add (new juce::TextButton (a.name));
                    b->setComponentID ("mini.action." + a.id);
                    b->setTooltip (a.tooltip);
                    b->setColour (juce::TextButton::buttonColourId, col::panelHi);
                    b->setColour (juce::TextButton::textColourOffId, col::text);
                    auto run = a.run;
                    b->onClick = [run] { if (run) run(); };
                    addAndMakeVisible (b);
                }
                const auto ids = m.faceIds();
                for (int i = 0; i < 4; ++i)
                {
                    auto* p = m.apvts.getParameter (ids[(size_t) i]);
                    auto* k = knobs.add (new ui::Knob (m, ids[(size_t) i], p != nullptr ? p->getName (24) : ids[(size_t) i], roleColour (i)));
                    k->setComponentID ("mini.face." + ids[(size_t) i]);
                    addAndMakeVisible (k);
                }
                addAndMakeVisible (plate);

                lidButton.setButtonText ("Under the Lid");
                lidButton.setComponentID ("mini.lid");
                lidButton.setColour (juce::TextButton::buttonColourId, col::panelHi);
                lidButton.setColour (juce::TextButton::textColourOffId, col::textDim);
                lidButton.onClick = [this] { setLidOpen (! lidOpen); };
                addAndMakeVisible (lidButton);

                // under the lid
                for (auto& id : m.lidIds())
                {
                    auto* p = m.apvts.getParameter (id);
                    juce::Component* c = nullptr;
                    if (dynamic_cast<juce::AudioParameterBool*> (p) != nullptr) c = lidItems.add (new ui::Toggle (m, id, p->getName (32)));
                    else if (dynamic_cast<juce::AudioParameterChoice*> (p) != nullptr) c = lidItems.add (new ui::Choice (m, id));
                    else if (p != nullptr) c = lidItems.add (new ui::Knob (m, id, p->getName (24)));
                    if (c != nullptr)
                    {
                        c->setComponentID ("mini.lid." + id);
                        if (auto* p2 = m.apvts.getParameter (id); p2 != nullptr && dynamic_cast<juce::ComboBox*> (c) != nullptr)
                            c->setTitle (p2->getName (32));
                        addChildComponent (c);
                    }
                }
                recastButton.setButtonText ("Recast");
                recastButton.setComponentID ("mini.recast");
                recastButton.setTooltip ("A new serial for this instance: its tolerances change, by a little. Edit > Undo brings the old one back.");
                recastButton.onClick = [this] { mini.recast(); refreshLid(); };
                matchButton.setButtonText ("Match Serial...");
                matchButton.setComponentID ("mini.match");
                matchButton.setTooltip ("Type another instance's serial to make this one sound as it does.");
                matchButton.onClick = [this] { askForSerial(); };
                for (auto* b : { &recastButton, &matchButton })
                {
                    b->setColour (juce::TextButton::buttonColourId, col::panelHi);
                    b->setColour (juce::TextButton::textColourOffId, col::text);
                    addChildComponent (b);
                }
                for (auto* l : { &lidText, &lidList[0], &lidList[1] })
                {
                    l->setJustificationType (juce::Justification::topLeft);
                    l->setFont (tonkori::ui::font (12.0f));
                    l->setColour (juce::Label::textColourId, col::textDim);
                    addChildComponent (l);
                }
                refreshLid();
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                const int stageH = mini.handsOnStage() && actionButtons.isEmpty() ? 300 : 262;
                stage.setBounds (r.removeFromTop (stageH));
                if (! handButtons.isEmpty() || ! actionButtons.isEmpty())
                {
                    r.removeFromTop (6);
                    auto row = r.removeFromTop (30);
                    for (int i = actionButtons.size(); --i >= 0;) actionButtons[i]->setBounds (row.removeFromRight (150).reduced (3, 0));
                    if (! handButtons.isEmpty())
                    {
                        const int w = juce::jmin (130, row.getWidth() / handButtons.size());
                        for (auto* b : handButtons) b->setBounds (row.removeFromLeft (w).reduced (3, 0));
                    }
                }
                r.removeFromTop (8);
                auto bottom = r;
                auto plateArea = bottom.removeFromRight (230);
                lidButton.setBounds (plateArea.removeFromTop (24).reduced (2, 0));
                plateArea.removeFromTop (6);
                plate.setBounds (plateArea.withHeight (juce::jmin (plateArea.getHeight(), 52)));
                bottom.removeFromRight (10);
                const int cell = bottom.getWidth() / 4;
                for (auto* k : knobs) k->setBounds (bottom.removeFromLeft (cell).withSizeKeepingCentre (juce::jmin (cell, 96), juce::jmin (bottom.getHeight(), 92)));

                // the lid covers the stage and the hands
                auto lid = getLocalBounds().reduced (10).withHeight (stage.getBottom() - 10 + (handButtons.isEmpty() && actionButtons.isEmpty() ? 0 : 36));
                lidArea = lid;
                auto items = lid.reduced (12).withTrimmedTop (24);
                auto row = items.removeFromTop (96);
                const int iw = row.getWidth() / juce::jmax (1, juce::jmax (6, lidItems.size()));
                for (auto* c : lidItems)
                {
                    auto cellR = row.removeFromLeft (iw);
                    if (dynamic_cast<juce::Button*> (c) != nullptr || dynamic_cast<juce::ComboBox*> (c) != nullptr) c->setBounds (cellR.withSizeKeepingCentre (iw - 10, 24));
                    else c->setBounds (cellR.withSizeKeepingCentre (juce::jmin (iw, 90), 90));
                }
                items.removeFromTop (10);
                auto buttons = items.removeFromTop (26);
                recastButton.setBounds (buttons.removeFromLeft (110));
                buttons.removeFromLeft (8);
                matchButton.setBounds (buttons.removeFromLeft (140));
                items.removeFromTop (8);
                // its number, then its parts: side by side when there are more than six (Cantoria's twelve ran out of the lid, over the knobs)
                lidText.setBounds (items.removeFromTop (20));
                lidList[0].setBounds (mini.tolerances().size() > 6 ? items.removeFromLeft (items.getWidth() / 2) : items);
                lidList[1].setBounds (items);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (col::bg);
                if (lidOpen)
                {
                    auto r = lidArea.toFloat();
                    g.setColour (col::panel);
                    g.fillRoundedRectangle (r, 6.0f);
                    g.setColour (col::line);
                    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
                    g.setColour (col::textDim);
                    g.setFont (tonkori::ui::font (11.0f, true));
                    g.drawText ("UNDER THE LID", lidArea.reduced (12, 6).removeFromTop (16), juce::Justification::centredLeft);
                }
            }

            bool keyPressed (const juce::KeyPress& k) override
            {
                const auto c = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());
                if (c == 0 || k.getModifiers().isCommandDown()) return false;
                bool taken = false;
                for (auto& h : mini.hands())
                    if (h.key != 0 && juce::CharacterFunctions::toLowerCase (h.key) == c)
                    {
                        if (! keyHeld.contains (h.id)) { keyHeld.add (h.id); keyCodes.add (k.getKeyCode()); mini.hold (h.id, true); }
                        taken = true;
                    }
                return taken;
            }
            bool keyStateChanged (bool isKeyDown) override
            {
                if (isKeyDown) return false;
                for (int i = keyHeld.size(); --i >= 0;)
                    if (! juce::KeyPress::isKeyCurrentlyDown (keyCodes[i]))
                    {
                        mini.hold (keyHeld[i], false);
                        keyHeld.remove (i);
                        keyCodes.remove (i);
                    }
                return false;
            }

            void setLidOpen (bool open)
            {
                lidOpen = open;
                lidButton.setButtonText (open ? "Close the Lid" : "Under the Lid");
                stage.setVisible (! open);
                for (auto* b : handButtons) b->setVisible (! open);
                for (auto* b : actionButtons) b->setVisible (! open);
                for (auto* c : lidItems) c->setVisible (open);
                recastButton.setVisible (open);
                matchButton.setVisible (open);
                lidText.setVisible (open); lidList[0].setVisible (open); lidList[1].setVisible (open && mini.tolerances().size() > 6);
                refreshLid();
                repaint();
            }
            bool isLidOpen() const { return lidOpen; }

            int lidCount() const { return lidItems.size(); }

        private:
            Miniature& mini;
            Stage stage;
            Plate plate;
            juce::OwnedArray<HandButton> handButtons;
            juce::OwnedArray<juce::TextButton> actionButtons;
            juce::OwnedArray<ui::Knob> knobs;
            juce::OwnedArray<juce::Component> lidItems;
            juce::TextButton lidButton, recastButton, matchButton;
            juce::Label lidText, lidList[2];
            juce::Rectangle<int> lidArea;
            bool lidOpen = false;
            juce::StringArray keyHeld;
            juce::Array<int> keyCodes;

            void refreshLid()
            {
                juce::String s;
                s << "This instance, No. " << mini::serialText (mini.serial()) << (mini.exact() ? "  (Exact: the stated values, as every instance)" : "");
                lidText.setText (s, juce::dontSendNotification);
                const auto& t = mini.tolerances();
                const size_t half = t.size() > 6 ? (t.size() + 1) / 2 : t.size();
                juce::String parts[2];
                for (size_t i = 0; i < t.size(); ++i)
                {
                    const double v = mini.tolerance ((int) i);
                    parts[i < half ? 0 : 1] << t[i].name << ": " << juce::String (v, std::abs (v) < 10.0 ? 3 : 1) << " " << t[i].unit
                      << "  (" << (t[i].relative ? juce::String (t[i].nominal, 3) + " " + t[i].unit + " within " + juce::String (t[i].band * 100.0, 1) + " %"
                                                  : juce::String (t[i].nominal, 2) + " within " + juce::String (t[i].band, 2) + " " + t[i].unit) << ")\n";
                }
                if (mini.serialSetsAlso().isNotEmpty()) parts[0] << "The serial also sets " << mini.serialSetsAlso() << ".";
                for (int k = 0; k < 2; ++k) lidList[k].setText (parts[k], juce::dontSendNotification);
            }

            void askForSerial()
            {
                auto* w = new juce::AlertWindow ("Match Serial", "Type the serial of the instance this one should sound like (sixteen digits, 0 to 9 and A to F).",
                                                 juce::MessageBoxIconType::NoIcon, this);
                w->addTextEditor ("serial", juce::String (mini::serialText (mini.serial())), "Serial");
                w->addButton ("Match", 1, juce::KeyPress (juce::KeyPress::returnKey));
                w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
                juce::Component::SafePointer<Face> safe (this);
                w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result)
                {
                    if (safe == nullptr || result != 1) return;
                    std::uint64_t s = 0;
                    if (mini::parseSerial (w->getTextEditorContents ("serial").toStdString(), s)) { safe->mini.matchSerial (s); safe->refreshLid(); }
                    else juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Match Serial",
                                                                 "That is not a serial: it takes sixteen digits, 0 to 9 and A to F (dashes and spaces are fine).");
                }), true);
            }
        };
    }

    inline std::unique_ptr<juce::Component> Miniature::createPanel() { return std::make_unique<miniui::Face> (*this); }
}
