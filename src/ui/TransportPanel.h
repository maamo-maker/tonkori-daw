#pragma once

#include <JuceHeader.h>
#include "ui/ContextMenu.h"
#include "Theme.h"
#include "Material.h"
#include "ViewState.h"

/*  The floating transport (Window > Floating Transport): a large counter in timecode, bars|beats,
    both, or min:sec, and the transport's buttons. Click the counter for the next display,
    right-click to choose one, double-click to type a position to go to. The text scales with the
    window, so it can be read across a room. */

namespace tonkori::ui
{
    class TransportPanel : public juce::Component, private juce::Timer
    {
    public:
        enum class Display { timecode = 0, barsBeats, both, minSec };

        struct Commands { int toStart, playStop, record, loop, metronome, stop; };

        TransportPanel (ViewState& v, juce::PropertiesFile& p, Commands c, std::function<void (int)> runCommand,
                        std::function<void (te::TimePosition)> locateTo, std::function<juce::String()> syncStatus)
            : vs (v), props (p), cmd (c), run (std::move (runCommand)), locate (std::move (locateTo)), sync (std::move (syncStatus))
        {
            display = (Display) juce::jlimit (0, 3, props.getIntValue ("tkTransportDisplay", (int) Display::both));

            for (auto* l : { &primary, &secondary })
            {
                l->setJustificationType (juce::Justification::centred);
                l->setColour (juce::Label::textColourId, colours::text);
                l->setEditable (false, true, false);
                l->setTooltip ("Click: next display - right-click: choose - double-click: type a position to go to");
                l->addMouseListener (this, false);
                l->onTextChange = [this, l]
                {
                    if (auto t = vs.parse (l->getText())) locate (*t);
                    refresh();
                };
                addAndMakeVisible (*l);
            }
            for (auto* l : { &primaryCaption, &secondaryCaption, &info })
            {
                l->setJustificationType (juce::Justification::centred);
                l->setColour (juce::Label::textColourId, colours::textDim);
                l->setInterceptsMouseClicks (false, false);
                addAndMakeVisible (*l);
            }

            toStart.onClick = [this] { run (cmd.toStart); };
            back.onClick = [this] { step (-1); };
            forward.onClick = [this] { step (1); };
            stop.onClick = [this] { run (cmd.stop); };
            play.onClick = [this] { if (! vs.edit.getTransport().isPlaying()) run (cmd.playStop); };
            rec.onClick = [this] { run (cmd.record); };
            loop.onClick = [this] { run (cmd.loop); };
            click.onClick = [this] { run (cmd.metronome); };
            toStart.setTooltip ("Go to the start");
            back.setTooltip ("Previous bar");
            forward.setTooltip ("Next bar");
            stop.setTooltip ("Stop. Stopped already: back to the start");
            play.setTooltip ("Play");
            rec.setTooltip ("Record");
            loop.setTooltip ("Loop on or off (Loop Selection puts the loop on what is selected)");
            click.setTooltip ("Click (metronome)");
            for (auto* b : buttons())
            {
                b->setComponentID ("transport." + b->getName());
                addAndMakeVisible (*b);
            }

            refresh();
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            material::fill (g, *this, getLocalBounds(), colours::bg, colours::schemeName);
            g.setColour (colours::panel);
            g.fillRoundedRectangle (well.toFloat(), 8.0f);
            g.setColour (colours::line);
            g.drawRoundedRectangle (well.toFloat(), 8.0f, 1.0f);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (8);
            info.setBounds (r.removeFromBottom (18));
            r.removeFromBottom (4);
            auto row = r.removeFromBottom (juce::jlimit (28, 56, r.getHeight() / 4));
            r.removeFromBottom (6);
            well = r;

            const int n = (int) buttons().size();
            const int bw = juce::jmin (row.getHeight() + 14, (row.getWidth() - (n - 1) * 4) / n);
            auto bar = row.withSizeKeepingCentre (bw * n + (n - 1) * 4, row.getHeight());
            for (auto* b : buttons()) { b->setBounds (bar.removeFromLeft (bw)); bar.removeFromLeft (4); }

            auto c = well.reduced (10, 6);
            const bool two = display == Display::both;
            secondary.setVisible (two);
            secondaryCaption.setVisible (two);
            auto top = two ? c.removeFromTop (c.getHeight() * 3 / 5) : c;
            auto layout = [] (juce::Label& caption, juce::Label& value, juce::Rectangle<int> a)
            {
                const int capH = juce::jlimit (11, 18, a.getHeight() / 6);
                caption.setFont (font ((float) capH - 1.0f, true));
                caption.setBounds (a.removeFromTop (capH));
                // as large as fits: height, and width for about 12 monospaced characters
                const float h = juce::jmin ((float) a.getHeight() * 0.86f, (float) a.getWidth() / 7.4f);
                value.setFont (mono (juce::jmax (14.0f, h), true));
                value.setBounds (a);
            };
            layout (primaryCaption, primary, top);
            if (two) layout (secondaryCaption, secondary, c);
            info.setFont (font (12.0f));
        }

        void mouseUp (const juce::MouseEvent& e) override
        {
            if (e.eventComponent != &primary && e.eventComponent != &secondary) return;
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                const char* names[] { "Timecode", "Bars | Beats", "Timecode and Bars | Beats", "Minutes:Seconds" };
                for (int i = 0; i < 4; ++i) m.addItem (i + 1, names[i], true, (int) display == i);
                tonkori::ui::showMenu ("transport", m, juce::PopupMenu::Options().withTargetComponent (e.eventComponent),
                                 [safe = juce::Component::SafePointer<TransportPanel> (this)] (int r)
                                 {
                                     if (safe != nullptr && r > 0) safe->setDisplay ((Display) (r - 1));
                                 });
                return;
            }
            if (e.getNumberOfClicks() == 1 && ! e.mouseWasDraggedSinceMouseDown())
                setDisplay ((Display) (((int) display + 1) % 4));
        }

        void setDisplay (Display d)
        {
            display = d;
            props.setValue ("tkTransportDisplay", (int) d);
            resized();
            refresh();
        }

        Display getDisplay() const { return display; }
        juce::String primaryText() const { return primary.getText(); }
        juce::String secondaryText() const { return secondary.isVisible() ? secondary.getText() : juce::String(); }

    private:
        ViewState& vs;
        juce::PropertiesFile& props;
        Commands cmd;
        std::function<void (int)> run;
        std::function<void (te::TimePosition)> locate;
        std::function<juce::String()> sync;
        Display display = Display::both;

        juce::Label primary, secondary, primaryCaption, secondaryCaption, info;
        juce::Rectangle<int> well;

        static void rewind (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, bool forward)
        {
            const float s = juce::jmin (r.getWidth(), r.getHeight());
            auto b = r.withSizeKeepingCentre (s * 1.1f, s * 0.8f);
            juce::Path p;
            const float w = b.getWidth() / 2.0f;
            for (int k = 0; k < 2; ++k)
            {
                const float x = b.getX() + w * (float) k;
                if (forward) p.addTriangle (x, b.getY(), x, b.getBottom(), x + w, b.getCentreY());
                else p.addTriangle (x + w, b.getY(), x + w, b.getBottom(), x, b.getCentreY());
            }
            g.setColour (c);
            g.fillPath (p);
        }

        IconButton toStart { "start", icons::toStart },
                   back { "back", [] (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c) { rewind (g, r, c, false); } },
                   stop { "stop", icons::stop },
                   play { "play", icons::play, colours::play },
                   rec { "rec", icons::record, colours::record },
                   forward { "forward", [] (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c) { rewind (g, r, c, true); } },
                   loop { "loop", icons::loop },
                   click { "click", icons::metronome };

        std::vector<IconButton*> buttons() { return { &toStart, &back, &stop, &play, &rec, &forward, &loop, &click }; }

        te::TimePosition position() const
        {
            auto& t = vs.edit.getTransport();
            return t.isPlaying() ? t.getPosition() : vs.insertMarker;      // stopped: where play would start
        }

        /** The start of the next bar, or of this bar (the previous one if already at its start). */
        void step (int direction)
        {
            auto& ts = vs.edit.tempoSequence;
            const auto pos = position();
            auto bb = ts.toBarsAndBeats (pos);
            int bar = bb.bars;
            const bool onBar = bb.getWholeBeats() == 0 && bb.getFractionalBeats().inBeats() < 1.0e-6;
            if (direction > 0) ++bar;
            else if (onBar) --bar;
            te::tempo::BarsAndBeats target;
            target.bars = juce::jmax (0, bar);
            locate (ts.toTime (target));
        }

        void timerCallback() override { refresh(); }

        void refresh()
        {
            auto& t = vs.edit.getTransport();
            play.setToggleState (t.isPlaying(), juce::dontSendNotification);
            rec.setToggleState (t.isRecording(), juce::dontSendNotification);
            loop.setToggleState (t.looping.get(), juce::dontSendNotification);
            click.setToggleState (vs.edit.clickTrackEnabled.get(), juce::dontSendNotification);

            const auto pos = position();
            const auto tcCaption = "TIMECODE  " + juce::String (tonkori::tc::rateOf (vs.edit).name);
            auto show = [this, pos] (juce::Label& value, juce::Label& caption, TimeFormat f, const juce::String& name)
            {
                if (! value.isBeingEdited()) value.setText (vs.format (pos, f), juce::dontSendNotification);
                caption.setText (name, juce::dontSendNotification);
            };
            switch (display)
            {
                case Display::timecode:  show (primary, primaryCaption, TimeFormat::timecode, tcCaption); break;
                case Display::barsBeats: show (primary, primaryCaption, TimeFormat::barsBeats, "BARS | BEATS"); break;
                case Display::minSec:    show (primary, primaryCaption, TimeFormat::minSec, "MIN:SEC"); break;
                case Display::both:
                    show (primary, primaryCaption, TimeFormat::timecode, tcCaption);
                    show (secondary, secondaryCaption, TimeFormat::barsBeats, "BARS | BEATS");
                    break;
            }
            primary.setColour (juce::Label::textColourId, t.isRecording() ? colours::record : colours::text);

            auto& sig = vs.edit.tempoSequence.getTimeSigAt (pos);
            juce::String line;
            line << juce::String (vs.edit.tempoSequence.getBpmAt (pos), 2) << " bpm   " << sig.numerator.get() << "/" << sig.denominator.get();
            if (sync)
                if (const auto s = sync(); s.isNotEmpty()) line << "   " << s;
            info.setText (line, juce::dontSendNotification);
        }
    };
}
