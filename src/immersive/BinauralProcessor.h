#pragma once

#include <JuceHeader.h>
#include "fx/FxCore.h"
#include "fx/SpaceDsp.h"
#include "ui/Theme.h"
#include "Binaural.h"

/*  Tonkori Immersive Binaural: the binaural monitor as a Tonkori processor, for the end of the speaker bus (the
    "Tonkori Immersive" track) or any track of a layout's channel count. Its window chooses the HRTF set (the
    shipped TH Koeln KU100, or a personal SOFA file imported with Import Personal HRTF...) and the speaker layout
    (Auto follows the channel count). The ears come out on channels 1 and 2; the other channels are silent. Its
    latency, 128 samples, is reported to the engine's delay compensation.

    Two controls shape what the ears hear (Build 57): Room adds a room to the binaural render, the ears' own signals
    through Tonkori's algorithmic reverb at the level and decay set (a dry HRTF render tends to sit inside the head;
    room reflections help it outside, and set how far away it seems); LFE sets the level of the LFE channels in the
    ears (the delivery renderers leave them out). At their defaults (Room off, LFE 0 dB) the render is as it was. */

namespace tonkori::immersive
{
    inline fx::Info binauralInfo()
    {
        fx::Info i { "immersive.binaural", "Tonkori Immersive Binaural", "Immersive", "Tonkori original",
                     "The speaker bus on headphones: each speaker through the HRTF for its direction (SOFA; TH Koeln's KU100 shipped, your own imported)" };
        i.hasInOut = false;
        i.width = 620; i.height = 300;
        return i;
    }

    inline fx::Layout binauralLayout()
    {
        fx::Layout l;
        l.add (fx::dbParam ("room", "Room", -60.0f, 0.0f, -60.0f));                     // -60 dB: no room
        l.add (fx::floatParam ("roomDecay", "Room decay", fx::logRange (0.1f, 3.0f, 0.5f), 0.4f,
                               [] (float v, int) { return juce::String (v, 2) + " s"; }, "s"));
        l.add (fx::dbParam ("lfe", "LFE in the ears", -60.0f, 10.0f, 0.0f));            // -60 dB: left out
        return l;
    }

    class BinauralProcessor : public fx::Processor
    {
    public:
        BinauralProcessor() : fx::Processor (binauralInfo(), binauralLayout())
        {
            roomDb = rawPtr ("room");
            roomDecay = rawPtr ("roomDecay");
            lfeDb = rawPtr ("lfe");
        }

        /** The room's settings for a decay: the reverb's size grows with it, early reflections a little below the tail,
            the highs dying sooner and the lows a little later, as in rooms (docs/presets/RESEARCH-time-space.md). */
        static fx::space::Fdn::Params roomParams (double decay)
        {
            fx::space::Fdn::Params q;
            q.decay = decay;
            q.size = juce::jlimit (0.3, 2.0, 0.25 + 0.75 * decay);
            q.lowMult = 1.1; q.highMult = 0.55; q.lowCross = 250; q.highCross = 4000;
            q.diffusion = 0.7; q.modulation = 0.15; q.preDelayMs = 0; q.early = 0.5; q.late = 1.0; q.width = 1.0;
            q.lowCut = 80; q.highCut = 10000;
            return q;
        }

        double getTailLengthSeconds() const override
        {
            return roomDb->load() > -59.9f ? (double) roomDecay->load() * 1.3 : 0.0;
        }

        /** The layout an input of this many channels is: 2.0, 5.1, 7.1, 5.1.4, 7.1.4, 9.1.4, 9.1.6 or 22.2. */
        static juce::String layoutForChannels (int n)
        {
            for (auto& l : presets()) if (l.channels() == n) return l.id;
            return "2.0";
        }

        juce::String hrtfName() const
        {
            const auto n = apvts.state.getProperty ("hrtf").toString();
            return n.isNotEmpty() ? n : binaural::Library::shippedName();
        }
        juce::String layoutChoice() const { return apvts.state.getProperty ("layout", "auto").toString(); }
        juce::String layoutInUse() const
        {
            if (layoutChoice() != "auto") return layoutChoice();
            return autoLayout.isNotEmpty() ? autoLayout : layoutForChannels (channels);
        }

        /** What Auto stands for where the layout is known rather than guessed from the channel count (the headphones
            beside the speakers: the session's output layout, a preset's id). Empty: from the channel count. Before
            prepare(). */
        void setAutoLayout (const juce::String& id) { autoLayout = id; }
        juce::String status() const { const juce::SpinLock::ScopedLockType sl (statusLock); return statusText; }

        /** Chooses an HRTF set from the library. False (and the choice as it was) if it can't be loaded. */
        bool chooseHrtf (const juce::String& name)
        {
            binaural::Library lib (binaural::Library::defaultFolder());
            auto l = lib.load (name, rate > 0 ? rate : 48000.0);
            if (! l.ok()) { setStatus (name + " can't be used: " + l.error); return false; }
            apvts.state.setProperty ("hrtf", name, nullptr);
            rebuild (l.set);
            return true;
        }

        void chooseLayout (const juce::String& id)
        {
            apvts.state.setProperty ("layout", id, nullptr);
            rebuild (nullptr);
        }

        //==============================================================================
        void prepare (double r, int maxBlock, int numChannels) override
        {
            rate = r;
            channels = numChannels;
            left.assign ((size_t) std::max (1, maxBlock), 0.0);
            right.assign ((size_t) std::max (1, maxBlock), 0.0);
            room.prepare (r);
            roomSetFor = -1.0f;
            rebuild (nullptr);
        }

        int currentLatency() const override { return binaural::Renderer::partition; }

        void resetState() override
        {
            const juce::SpinLock::ScopedTryLockType tl (swapLock);
            if (tl.isLocked() && active != nullptr) active->reset();
            room.reset();
        }

        bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit end to end
        void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
        void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }

        template<typename T>
        void run (juce::AudioBuffer<T>& io)
        {
            const int n = io.getNumSamples(), ch = io.getNumChannels();
            const juce::SpinLock::ScopedTryLockType tl (swapLock);
            if (! tl.isLocked() || active == nullptr || n > (int) left.size())
            {
                io.clear();
                return;
            }
            // the LFE channels at their level in the ears (unity: untouched)
            const float lfe = lfeDb->load();
            if (std::abs (lfe) > 0.001f)
            {
                const T g = lfe <= -59.9f ? (T) 0 : juce::Decibels::decibelsToGain ((T) lfe);
                const auto mask = lfeMask.load (std::memory_order_relaxed);
                for (int c = 0; c < juce::jmin (ch, 64); ++c)
                    if ((mask >> c) & 1u) io.applyGain (c, 0, n, g);
            }
            active->process (io.getArrayOfReadPointers(), ch, left.data(), right.data(), n);
            // the room: the ears through the reverb, added at the room's level
            const float roomLevel = roomDb->load();
            if (roomLevel > -59.9f)
            {
                const float decay = roomDecay->load();
                if (decay != roomSetFor) { room.set (roomParams (decay)); roomSetFor = decay; }
                const double g = juce::Decibels::decibelsToGain ((double) roomLevel);
                for (int i = 0; i < n; ++i)
                {
                    double wl = 0, wr = 0;
                    room.process (left[(size_t) i], right[(size_t) i], wl, wr);
                    left[(size_t) i] += g * wl;
                    right[(size_t) i] += g * wr;
                }
            }
            else if (roomSetFor >= 0.0f) { room.reset(); roomSetFor = -1.0f; }       // off: the next time on starts clean
            io.clear();
            if (ch > 0) { auto* d = io.getWritePointer (0); for (int i = 0; i < n; ++i) d[i] = (T) left[(size_t) i]; }
            if (ch > 1) { auto* d = io.getWritePointer (1); for (int i = 0; i < n; ++i) d[i] = (T) right[(size_t) i]; }
        }

        void writeExtraState (juce::ValueTree& extra) const override
        {
            extra.setProperty ("hrtf", hrtfName(), nullptr);
            extra.setProperty ("layout", layoutChoice(), nullptr);
        }

        void readExtraState (const juce::ValueTree& extra) override
        {
            if (extra.hasProperty ("hrtf")) apvts.state.setProperty ("hrtf", extra["hrtf"], nullptr);
            if (extra.hasProperty ("layout")) apvts.state.setProperty ("layout", extra["layout"], nullptr);
            if (rate > 0) rebuild (nullptr);
        }

        std::unique_ptr<juce::Component> createPanel() override;

    private:
        std::atomic<float>* roomDb = nullptr;
        std::atomic<float>* roomDecay = nullptr;
        std::atomic<float>* lfeDb = nullptr;
        fx::space::Fdn room;
        float roomSetFor = -1.0f;
        std::atomic<juce::uint64> lfeMask { 0 };
        double rate = 0;
        int channels = 2;
        juce::String autoLayout;
        std::vector<double> left, right;     // the ears, in 64-bit
        std::unique_ptr<binaural::Renderer> active;
        juce::SpinLock swapLock;
        mutable juce::SpinLock statusLock;
        juce::String statusText;

        void setStatus (const juce::String& s) { const juce::SpinLock::ScopedLockType sl (statusLock); statusText = s; }

        /** A new renderer for the current set and layout, swapped in whole (the audio thread never waits). */
        void rebuild (std::shared_ptr<const binaural::HrtfSet> set)
        {
            if (rate <= 0) return;
            if (set == nullptr)
            {
                binaural::Library lib (binaural::Library::defaultFolder());
                auto l = lib.load (hrtfName(), rate);
                if (! l.ok())
                {
                    setStatus (hrtfName() + " can't be used (" + l.error + "): the shipped set plays instead");
                    l = binaural::loadShipped (rate);
                }
                set = l.set;
            }
            auto r = std::make_unique<binaural::Renderer>();
            const auto& layout = preset (layoutInUse());
            juce::uint64 mask = 0;
            for (size_t i = 0; i < layout.speakers.size() && i < 64; ++i) if (layout.speakers[i].lfe) mask |= (juce::uint64) 1 << i;
            lfeMask.store (mask);
            if (set == nullptr || r->prepare (layout, *set, rate).failed()) { setStatus ("No HRTF set could be loaded"); r = nullptr; }
            else setStatus (set->name + ": " + juce::String (set->directions) + " directions, " + juce::String (set->length()) + " taps at "
                            + juce::String (rate / 1000.0, 1) + " kHz. Licence: " + set->licence + ". Layout " + layout.id + ", latency "
                            + juce::String (binaural::Renderer::partition) + " samples.");
            {
                const juce::SpinLock::ScopedLockType sl (swapLock);
                std::swap (active, r);
            }
            r = nullptr;                                           // the old one goes here, off the audio thread
        }
    };

    //==============================================================================
    /** The processor's panel (in Tonkori's processor window): the HRTF set, Import Personal HRTF..., the layout. */
    class BinauralPanel : public juce::Component, private juce::Timer
    {
    public:
        explicit BinauralPanel (BinauralProcessor& p) : proc (p)
        {
            setComponentID ("binaural.panel");
            for (auto* l : { &hrtfLabel, &layoutLabel, &roomLabel, &decayLabel, &lfeLabel, &outLabel })
            {
                addAndMakeVisible (l);
                l->setColour (juce::Label::textColourId, ui::colours::textDim);
            }
            hrtfLabel.setText ("HRTF set", juce::dontSendNotification);
            layoutLabel.setText ("Speakers", juce::dontSendNotification);
            roomLabel.setText ("Room", juce::dontSendNotification);
            decayLabel.setText ("Room decay", juce::dontSendNotification);
            lfeLabel.setText ("LFE in the ears", juce::dontSendNotification);
            outLabel.setText ("Output", juce::dontSendNotification);
            for (auto* sl : { &roomSlider, &decaySlider, &lfeSlider, &outSlider })
            {
                sl->setSliderStyle (juce::Slider::LinearHorizontal);
                sl->setTextBoxStyle (juce::Slider::TextBoxRight, false, 80, 22);
                addAndMakeVisible (sl);
            }
            roomSlider.setComponentID ("binaural.room");
            decaySlider.setComponentID ("binaural.roomDecay");
            lfeSlider.setComponentID ("binaural.lfe");
            outSlider.setComponentID ("binaural.out");
            outSlider.setTooltip ("The ears' level. Both speakers of a pair reach each ear, and the HRTF adds gain in the bass: a full-level mix can render "
                                  "about 10 dB over full scale, so the presets bring it down");
            roomSlider.setTooltip ("A room around the render: off at -60 dB. More room sounds further away and more outside the head");
            lfeSlider.setTooltip ("The LFE channels' level in the ears; -60 dB leaves them out, as the delivery renderers do");
            attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (proc.apvts, "room", roomSlider));
            attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (proc.apvts, "roomDecay", decaySlider));
            attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (proc.apvts, "lfe", lfeSlider));
            attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (proc.apvts, "out", outSlider));
            addAndMakeVisible (hrtf);
            hrtf.onChange = [this]
            {
                const auto name = hrtf.getText();
                if (name.isNotEmpty() && name != proc.hrtfName() && ! proc.chooseHrtf (name)) fill();
            };
            addAndMakeVisible (layout);
            layout.addItem ("Auto (from the channel count)", 1);
            int id = 2;
            for (auto& l : presets()) layout.addItem (l.id, id++);
            layout.onChange = [this]
            {
                const int i = layout.getSelectedId();
                proc.chooseLayout (i <= 1 ? juce::String ("auto") : presets()[(size_t) (i - 2)].id);
            };
            addAndMakeVisible (importButton);
            importButton.onClick = [this] { importPersonal(); };
            addAndMakeVisible (info);
            info.setColour (juce::Label::textColourId, ui::colours::text);
            info.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (credit);
            credit.setColour (juce::Label::textColourId, ui::colours::textFaint);
            credit.setJustificationType (juce::Justification::topLeft);
            credit.setText ("Shipped HRTF set: Neumann KU100 far-field HRIRs, B. Bernschuetz, TH Koeln (CC BY-SA 3.0). SOFA reading: libmysofa (BSD-3-Clause).",
                            juce::dontSendNotification);
            fill();
            setSize (600, 364);
            startTimerHz (2);
        }

        void paint (juce::Graphics& g) override { g.fillAll (ui::colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            auto row = r.removeFromTop (28);
            hrtfLabel.setBounds (row.removeFromLeft (90));
            importButton.setBounds (row.removeFromRight (190));
            row.removeFromRight (8);
            hrtf.setBounds (row);
            r.removeFromTop (8);
            row = r.removeFromTop (28);
            layoutLabel.setBounds (row.removeFromLeft (90));
            layout.setBounds (row.removeFromLeft (260));
            for (auto [label, slider] : { std::pair<juce::Label*, juce::Slider*> { &roomLabel, &roomSlider }, { &decayLabel, &decaySlider }, { &lfeLabel, &lfeSlider }, { &outLabel, &outSlider } })
            {
                r.removeFromTop (6);
                row = r.removeFromTop (28);
                label->setBounds (row.removeFromLeft (110));
                slider->setBounds (row.removeFromLeft (360));
            }
            r.removeFromTop (10);
            credit.setBounds (r.removeFromBottom (36));
            info.setBounds (r);
        }

    private:
        BinauralProcessor& proc;
        juce::Label hrtfLabel, layoutLabel, roomLabel, decayLabel, lfeLabel, outLabel, info, credit;
        juce::ComboBox hrtf, layout;
        juce::Slider roomSlider, decaySlider, lfeSlider, outSlider;
        juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attachments;
        juce::TextButton importButton { "Import Personal HRTF..." };
        std::unique_ptr<juce::FileChooser> chooser;

        void fill()
        {
            hrtf.clear (juce::dontSendNotification);
            binaural::Library lib (binaural::Library::defaultFolder());
            int id = 1;
            for (auto& n : lib.names()) hrtf.addItem (n, id++);
            hrtf.setText (proc.hrtfName(), juce::dontSendNotification);
            const auto choice = proc.layoutChoice();
            int sel = 1;
            for (size_t i = 0; i < presets().size(); ++i) if (presets()[i].id == choice) sel = (int) i + 2;
            layout.setSelectedId (sel, juce::dontSendNotification);
            info.setText (proc.status(), juce::dontSendNotification);
        }

        void timerCallback() override { info.setText (proc.status(), juce::dontSendNotification); }

        void importPersonal()
        {
            chooser = std::make_unique<juce::FileChooser> ("Choose a SOFA file (your own HRTF)", juce::File(), "*.sofa");
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [safe = juce::Component::SafePointer<BinauralPanel> (this)] (const juce::FileChooser& fc)
            {
                if (safe == nullptr || fc.getResult() == juce::File()) return;
                const auto f = fc.getResult();
                binaural::Library lib (binaural::Library::defaultFolder());
                const auto r = lib.import (f);
                if (r.failed())
                {
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "This HRTF can't be used", r.getErrorMessage());
                    return;
                }
                safe->proc.chooseHrtf (binaural::Library::nameFor (f));
                safe->fill();
            });
        }
    };

    inline std::unique_ptr<juce::Component> BinauralProcessor::createPanel() { return std::make_unique<BinauralPanel> (*this); }

    inline std::unique_ptr<fx::Processor> makeBinaural() { return std::make_unique<BinauralProcessor>(); }
}
