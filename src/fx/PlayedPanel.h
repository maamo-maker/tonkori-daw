#pragma once

#include "FxUI.h"
#include "../net/Fetch.h"

/*  What the windows of the played instruments have in common (the strings', ChelysPanel.cpp; the woodwinds', DonaxPanel.cpp):
    buttons of which one is chosen, the line that says which recordings play and fetches the rest, sections of controls laid out
    side by side, and pictures kept as a JPEG and a mask. */

namespace tonkori::fx::played
{
    namespace col = tonkori::ui::colours;
    using ui::font; using ui::mono;

    /** A picture from its colours and its mask, thinned by the mask already, as an image in memory has them. */
    inline juce::Image masked (const juce::Image& colours, const juce::Image& maskOf)
    {
        const auto colour = colours.convertedToFormat (juce::Image::ARGB), mask = maskOf.convertedToFormat (juce::Image::ARGB);
        if (! colour.isValid() || ! mask.isValid() || colour.getBounds() != mask.getBounds()) return juce::Image (juce::Image::ARGB, 8, 8, true);
        juce::Image out (juce::Image::ARGB, colour.getWidth(), colour.getHeight(), true, juce::SoftwareImageType());
        const juce::Image::BitmapData c (colour, juce::Image::BitmapData::readOnly), m (mask, juce::Image::BitmapData::readOnly); juce::Image::BitmapData to (out, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < to.height; ++y) for (int x = 0; x < to.width; ++x)
        {
            const auto a = m.getPixelColour (x, y).getRed(); const auto q = c.getPixelColour (x, y); auto thin = [a] (juce::uint8 v) { return std::min (v, a); };
            reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y))->setARGB (a, thin (q.getRed()), thin (q.getGreen()), thin (q.getBlue()));
        }
        return out;
    }

    //==============================================================================
    /** The way the air takes through a wind instrument, in steps of four: where, which way is across it, and how far a wave that is drawn
        in it may reach there. */
    struct Way
    {
        struct Spot { juce::Point<float> at, across; float room; };
        static constexpr float step = 4.0f;
        std::vector<juce::Point<float>> at, across; std::vector<float> room;

        float length() const noexcept { return (float) (at.size() - 1) * step; }
        void make (const juce::Point<float>* corners, int numCorners, float reach, float rounded = 70.0f)
        {
            at.clear(); across.clear(); room.clear(); juce::Path p; p.startNewSubPath (corners[0]); for (int i = 1; i < numCorners; ++i) p.lineTo (corners[i]);
            if (numCorners > 2) p = p.createPathWithRoundedCorners (rounded);
            juce::Point<float> last; float over = 0.0f; bool first = true;
            for (juce::PathFlatteningIterator i (p, {}, 0.3f); i.next();)
            {
                if (first) { last = { i.x1, i.y1 }; at.push_back (last); first = false; }
                const juce::Point<float> to (i.x2, i.y2); const float l = last.getDistanceFrom (to); if (l < 1.0e-4f) continue;
                float s = step - over; for (; s <= l; s += step) at.push_back (last + (to - last) * (s / l)); over = l - (s - step); last = to;
            }
            if (at.size() < 2) at.push_back (last + juce::Point<float> (step, 0.0f));
            const int n = (int) at.size() - 1; auto point = [this, n] (int i) { return at[(size_t) juce::jlimit (0, n, i)]; };
            for (int i = 0; i <= n; ++i) { const auto u = point (i + 6) - point (i - 6); across.push_back (juce::Point<float> (-u.y, u.x) / std::max (1.0f, u.getDistanceFromOrigin())); }
            // where it turns, no further than the turn leaves room for; and by steps on either side
            std::vector<float> tight; for (int i = 0; i <= n; ++i) { const auto a = across[(size_t) juce::jmax (0, i - 4)], b = across[(size_t) juce::jmin (n, i + 4)]; tight.push_back (std::min (reach, 0.8f * 8.0f * step / std::max (1.0e-3f, a.getDistanceFrom (b)))); }
            for (int i = 0; i <= n; ++i) { float least = reach; for (int k = -24; k <= 24; ++k) least = std::min (least, tight[(size_t) juce::jlimit (0, n, i + k)] + (float) std::abs (k) * 1.6f); room.push_back (least); }
        }
        Spot along (float s) const noexcept
        {
            const float x = juce::jlimit (0.0f, (float) at.size() - 1.001f, s / step); const auto i = (size_t) x; const float f = x - (float) i;
            return { at[i] + (at[i + 1] - at[i]) * f, across[i] + (across[i + 1] - across[i]) * f, room[i] + (room[i + 1] - room[i]) * f };
        }
    };

    //==============================================================================
    /** One of a row of which one is chosen. */
    class Pick : public juce::Button
    {
    public:
        Pick (const juce::String& name, const juce::String& small) : juce::Button (name), under (small) { setWantsKeyboardFocus (false); }
        void say (const juce::String& s) { if (s != under) { under = s; repaint(); } }
        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f); const bool on = getToggleState(); const auto ground = on ? col::accent : (over || down ? col::panelHi : col::panel); const auto ink = on ? col::onFill (ground) : col::text;
            g.setColour (ground); g.fillRoundedRectangle (r, 4.0f); g.setColour (on ? col::accent : col::line); g.drawRoundedRectangle (r, 4.0f, 1.0f);
            auto c = getLocalBounds().reduced (4, 3); if (under.isNotEmpty()) { g.setColour (on ? ink : col::textDim); g.setFont (mono (9.5f)); g.drawText (under, c.removeFromBottom (12), juce::Justification::centred, false); }
            g.setColour (ink); g.setFont (font (under.isEmpty() ? 13.0f : 11.5f)); g.drawFittedText (getName(), c, juce::Justification::centred, 2, 1.0f);
        }
    private:
        juce::String under;
    };

    /** Which recordings are played, and the way to the full ones. */
    template <typename Shop, typename Which>
    class Recordings : public juce::Component, private juce::Timer
    {
    public:
        using State = typename Shop::State;
        Recordings (const juce::String& id, std::function<Which()> playing, std::function<bool()> full, std::function<juce::String (Which)> name, const juce::String& more) : kind (std::move (playing)), playsFull (std::move (full)), nameOf (std::move (name)), moreWords (more)
        {
            setComponentID (id + ".recordings"); get.setComponentID (id + ".get"); addAndMakeVisible (get); get.onClick = [this] { press(); };
            get.setColour (juce::TextButton::buttonColourId, col::panelHi); get.setColour (juce::TextButton::textColourOffId, col::text); startTimerHz (8); timerCallback();
        }
        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds(); r.removeFromRight (get.getWidth() + 10); g.setColour (wrong ? col::warn : col::textDim); g.setFont (font (12.0f)); g.drawText (line, r.withTrimmedBottom (part >= 0.0 ? 4 : 0), juce::Justification::centredRight, true);
            if (part >= 0.0) { const auto bar = r.removeFromBottom (3).removeFromRight (220).toFloat(); g.setColour (col::line); g.fillRect (bar); g.setColour (col::accent); g.fillRect (bar.withWidth (bar.getWidth() * (float) juce::jlimit (0.0, 1.0, part))); }
        }
        void resized() override { place(); }
    private:
        std::function<Which()> kind; std::function<bool()> playsFull; std::function<juce::String (Which)> nameOf; juce::String moreWords; juce::TextButton get; juce::String line; double part = -1.0; bool wrong = false; State state = State::none;

        void place() { const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (font (12.0f), get.getButtonText())) + 26; get.setBounds (getLocalBounds().removeFromRight (w).reduced (0, 2)); }
        static juce::String size (juce::int64 bytes) { return juce::String (juce::roundToInt ((double) bytes * 1.0e-6)) + " MB"; }
        void press()
        {
            const auto k = kind(); auto& shop = Shop::get();
            if (state == State::waiting || state == State::fetching) shop.cancel (k);
            else if (state == State::here)
            {
                juce::PopupMenu m; m.addItem ("Remove them from this Mac (" + size (recordingsOf (k).unpacked) + "); the small set plays on", [k] { Shop::get().remove (k); });
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (get));
            }
            else if (state != State::checking) shop.fetch (k);
            timerCallback();
        }
        void timerCallback() override
        {
            const auto k = kind(); const auto s = Shop::get().seen (k); const auto name = nameOf (k); juce::String words, button; double p = -1.0; bool bad = false; state = s.state;
            switch (s.state)
            {
                case State::none:     words = "Plays the small set that comes with the app"; button = "Get the full " + name + (recordingsOf (k).bytes > 0 ? ", " + size (recordingsOf (k).bytes) : juce::String()); break;
                case State::waiting:  words = "The full " + name + " is next"; button = "Cancel"; break;
                case State::fetching: words = "Getting the full " + name + ", " + juce::String (juce::roundToInt (s.part * 100.0)) + " %" + (s.secondsLeft >= 0.0 ? ", " + net::timeWords (s.secondsLeft) + " left" : juce::String()); button = "Cancel"; p = s.part; break;
                case State::checking: words = "Checking the full " + name; button = "Wait"; p = 1.0; break;
                case State::here:     words = playsFull() ? "Plays the full recordings" : "The full recordings are here"; button = "Full set"; break;
                case State::failed:   words = s.why; button = "Try again"; bad = true; break;
            }
            if (words == line && p == part && bad == wrong && button == get.getButtonText()) return;
            line = words; part = p; wrong = bad; get.setButtonText (button); get.setEnabled (s.state != State::checking); setTooltipFor (s.state); place(); repaint();
        }
        void setTooltipFor (State s)
        {
            get.setTooltip (s == State::here ? "The full recordings are on this Mac: a menu to remove them" : moreWords + ", fetched once from Tonkori's own releases and kept on this Mac. The small set plays on meanwhile");
        }
    };

    //==============================================================================
    /** Sections of controls, each named `prefix` and its parameter. */
    class Sections : public juce::Component
    {
    protected:
        Sections (Processor& p, const juce::String& idPrefix) : sound (p), prefix (idPrefix) {}

        Processor& sound; juce::String prefix;
        struct Group { std::unique_ptr<ui::Section> box; std::vector<juce::Component*> knobs, low; }; std::vector<Group> groups; juce::OwnedArray<juce::Component> owned;

        void put (const char* id, float v) { if (auto* p = sound.apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture(); } }
        Group& section (const char* title) { groups.reserve (8); groups.push_back ({ std::make_unique<ui::Section> (title), {}, {} }); addAndMakeVisible (*groups.back().box); return groups.back(); }
        void knob (Group& g, const char* id, const char* label, const char* tip, juce::Colour c) { auto* k = new ui::Knob (sound, id, label, c); k->slider.setTooltip (tip); k->setComponentID (prefix + id); owned.add (k); g.knobs.push_back (k); addAndMakeVisible (k); }
        void choice (Group& g, const char* id, const char* tip) { auto* k = new ui::Choice (sound, id); k->setTooltip (tip); k->setComponentID (prefix + id); owned.add (k); g.low.push_back (k); addAndMakeVisible (k); }
        void toggle (Group& g, const char* id, const char* label, const char* tip) { auto* k = new ui::Toggle (sound, id, label); k->setTooltip (tip); k->setComponentID (prefix + id); owned.add (k); g.low.push_back (k); addAndMakeVisible (k); }

        void share (juce::Rectangle<int> r, std::initializer_list<int> which, std::initializer_list<float> parts)
        {
            float all = 0.0f; for (float p : parts) all += p; const float width = (float) (r.getWidth() - 8 * ((int) which.size() - 1)); float at = (float) r.getX(); auto p = parts.begin();
            for (int i : which)
            {
                auto& g = groups[(size_t) i]; const float w = width * *p++ / all; g.box->setBounds (juce::Rectangle<float> (at, (float) r.getY(), w, (float) r.getHeight()).toNearestInt()); at += w + 8.0f;
                auto c = g.box->contentInParent(); ui::CellStyle style; style.knobW = 62; style.knobH = 74; auto low = c.removeFromBottom (24); if (g.low.size() == 1) low = low.withWidth (juce::jmin (low.getWidth(), 190)); ui::layoutCells (c, g.knobs, style); ui::CellStyle under; under.list = 1.5f; under.height = 21; ui::layoutCells (low, g.low, under);
            }
        }
    };
}
