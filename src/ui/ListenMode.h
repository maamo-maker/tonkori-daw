#pragma once
// Listen mode: the screen rests so the ears can work (Toyo Ito's "two bodies": the information
// body steps back). Everything is covered by a near-black field with only the position in the
// session, the time and a faint silhouette of where the music is loud. Transport keys still work;
// Esc, the Listen Mode key again, or a click returns to the work.

#include "Theme.h"
#include "Material.h"

namespace tonkori::ui
{
    class ListenOverlay : public juce::Component, private juce::Timer
    {
    public:
        struct Source
        {
            std::function<double()> position, length;   // seconds
            std::function<juce::String()> timecode;
            std::function<bool()> playing;
            std::function<float()> level;                // master level, 0..1 (for the silhouette)
        };

        ListenOverlay (Source s, std::function<void()> close) : src (std::move (s)), onClose (std::move (close))
        {
            setWantsKeyboardFocus (true);
            setOpaque (true);
            history.assign (600, 0.0f);
            startTimerHz (30);
        }

        void paint (juce::Graphics& g) override
        {
            const auto field = juce::Colour (0xff0b0b0a), ink = juce::Colour (0xffe8e4da);
            // the room you listen in: charred formwork with a few points of light (Bruder Klaus)
            if (material::strength() == material::Strength::off) g.fillAll (field);
            else
            {
                g.setColour (field);
                g.fillAll();
                g.setTiledImageFill (material::tile (material::Kind::charred, true, material::Strength::present), 0, 0, 1.0f);
                g.fillAll();
            }
            auto r = getLocalBounds().toFloat();
            const float y = r.getCentreY(), x0 = r.getX() + r.getWidth() * 0.08f, x1 = r.getRight() - r.getWidth() * 0.08f;
            const double len = juce::jmax (1.0, src.length ? src.length() : 1.0), pos = src.position ? src.position() : 0.0;
            const float px = x0 + (float) juce::jlimit (0.0, 1.0, pos / len) * (x1 - x0);

            // silhouette of what has been heard (loudness over the song, very faint)
            juce::Path sil;
            sil.startNewSubPath (x0, y);
            for (size_t i = 0; i < history.size(); ++i)
                sil.lineTo (x0 + (float) i / (float) (history.size() - 1) * (x1 - x0), y - history[i] * 46.0f);
            for (size_t i = history.size(); i-- > 0;)
                sil.lineTo (x0 + (float) i / (float) (history.size() - 1) * (x1 - x0), y + history[i] * 46.0f);
            sil.closeSubPath();
            g.setColour (ink.withAlpha (0.07f));
            g.fillPath (sil);

            g.setColour (ink.withAlpha (0.12f));
            g.drawHorizontalLine ((int) y, x0, x1);
            g.setColour (ink.withAlpha (0.18f));
            g.drawVerticalLine ((int) px, y - 60.0f, y + 60.0f);
            g.setColour (juce::Colour (0xfff3ebda));
            g.fillEllipse (px - 3.0f, y - 3.0f, 6.0f, 6.0f);

            // time and state: dim, but readable (4.7:1 on the field)
            const auto quiet = ink.withAlpha (0.56f);
            g.setColour (quiet);
            g.setFont (mono (17.0f));
            g.drawText (src.timecode ? src.timecode() : juce::String(), r.removeFromBottom (110.0f).removeFromTop (40.0f), juce::Justification::centred);
            g.setFont (font (10.5f, true));
            g.drawText ((src.playing && src.playing()) ? "L I S T E N I N G" : "R E S T I N G", getLocalBounds().toFloat().removeFromBottom (74.0f).removeFromTop (20.0f), juce::Justification::centred);
            g.setFont (font (11.0f));
            g.drawText ("Esc or click to return", getLocalBounds().toFloat().removeFromBottom (44.0f).removeFromTop (18.0f), juce::Justification::centred);
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if (k == juce::KeyPress::escapeKey) { close(); return true; }
            return false;                                           // space and the transport keys pass through
        }

        void mouseUp (const juce::MouseEvent&) override { close(); }

        /** For the robot: where the silhouette stands. */
        float heardAt (double fraction) const { return history[(size_t) juce::jlimit (0, (int) history.size() - 1, (int) (fraction * (double) history.size()))]; }

    private:
        Source src;
        std::function<void()> onClose;
        std::vector<float> history;

        void close() { if (onClose) juce::MessageManager::callAsync ([c = onClose] { c(); }); }

        void timerCallback() override
        {
            if (src.position && src.length && src.level)
            {
                const double len = juce::jmax (1.0, src.length());
                const auto i = (size_t) juce::jlimit (0, (int) history.size() - 1, (int) (src.position() / len * (double) history.size()));
                history[i] = juce::jmax (history[i] * 0.98f, juce::jlimit (0.0f, 1.0f, src.level()));
            }
            repaint();
        }
    };
}
