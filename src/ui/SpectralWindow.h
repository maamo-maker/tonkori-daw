#pragma once
// Clip > Spectral Editor: the sound of the selected audio clip as a picture, time across and pitch up, and tools to take hold of
// a part of it (spectral/SpectralEdit.h). Draw a box, a stroke, or a span of time; then set its level, or heal it. The regions
// stay on the picture: click one to change it, drag it, take its edge, switch it off, delete it. The clip plays the result as
// soon as it is made, in the session, and every step can be undone.

#include <JuceHeader.h>
#include "../spectral/SpectralEdit.h"
#include "../spectral/Ridge.h"
#include "../notes/NoteRender.h"
#include "SpectralColour.h"
#include "Theme.h"

namespace tonkori::ui
{
    namespace spec = tonkori::spectral;                              // (ui::spectral is the waveforms' colours)

    /** The picture itself: made on a thread of its own for what is in view, and drawn from an image. */
    class SpectralPicture
    {
    public:
        struct Ask
        {
            juce::File file;
            double t0 = 0, t1 = 1, low = 40, high = 20000;
            int w = 0, h = 0, window = 1;
            juce::Colour floor, mid, top;
            bool fine = false;                                       // each tone as thin as it is: what a bin holds is drawn at the pitch it really has
            bool hues = false;                                       // each region of pitch in its own colour, as the waveforms' Frequency colours have it
            bool operator== (const Ask& o) const { return fine == o.fine && hues == o.hues && file == o.file && t0 == o.t0 && t1 == o.t1 && low == o.low && high == o.high && w == o.w && h == o.h && window == o.window && floor == o.floor && top == o.top && mid == o.mid; }
        };
        /** What came of the last look: a picture, or the reason there is none (the window says it in words). */
        enum class Came { nothingYet, drawn, silent, missing, unreadable };
        struct Made { Ask ask; juce::Image image; Came came = Came::nothingYet; };

        explicit SpectralPicture (std::function<void()> onReady) : ready (std::move (onReady)) { thread = std::thread ([this] { run(); }); }
        ~SpectralPicture()
        {
            { const std::lock_guard<std::mutex> g (lock); quit = true; ++serial; }
            wake.notify_all();
            thread.join();
        }

        /** Asks for this view; what there was goes on being drawn, stretched to its place, until it is here. */
        void want (const Ask& a)
        {
            const std::lock_guard<std::mutex> g (lock);
            if (a == wanted && ! again) return;
            again = false;
            wanted = a; ++serial; todo = true;
            wake.notify_all();
        }
        /** The next want() looks again, even at the same view (a file that was away, or still being written, may be there now). */
        void lookAgain() { const std::lock_guard<std::mutex> g (lock); again = true; }
        /** Another clip: the last one's picture is not this one's. */
        void forget() { const std::lock_guard<std::mutex> g (lock); made = {}; again = true; ++serial; }
        Made got() const { const std::lock_guard<std::mutex> g (lock); return made; }
        int asked() const { return serial.load(); }

        /** A pitch's colour at two strengths on this ground: for a sound of middling level, and for a loud one. The hue is the
            waveforms' (SpectralColour.h); it is moved in lightness only as far as it must be to stand out. */
        static std::pair<juce::Colour, juce::Colour> strengths (double hz, juce::Colour floor)
        {
            return { floor.interpolatedWith (spectral::pitchOn (hz, floor, 4.5f), 0.62f), spectral::pitchOn (hz, floor, 6.0f) };
        }

        /** One view, made here and now. */
        static juce::Image make (const Ask& a, juce::AudioFormatManager& fm, const std::function<bool()>& stop, Came& came)
        {
            came = Came::missing;
            if (! a.file.existsAsFile()) return {};
            came = Came::unreadable;
            std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (a.file));
            if (in == nullptr || in->sampleRate <= 0 || in->lengthInSamples <= 0) return {};
            came = Came::nothingYet;
            if (a.w <= 0 || a.h <= 0 || a.t1 <= a.t0) return {};
            bool sound = false;
            const double rate = in->sampleRate;
            const int N = spec::windowFor (rate, a.window), bins = N / 2 + 1, channels = (int) in->numChannels;      // (all of them: a film's or an array's first two may be silent)
            acoustics::Fft fft (N);
            std::vector<double> win ((size_t) N), x ((size_t) N), power ((size_t) bins);
            std::vector<acoustics::cd> spec ((size_t) bins);
            double sum = 0;
            for (int i = 0; i < N; ++i) sum += win[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * i / N);
            // the pitches of each row, from the top down
            std::vector<double> edge ((size_t) a.h + 1);
            for (int y = 0; y <= a.h; ++y) edge[(size_t) y] = a.high * std::pow (a.low / a.high, (double) y / a.h) * N / rate;
            // (32 bits, and written as 32: asked for 24, a Mac gives 32 all the same, and 24-bit pixels in it are see-through)
            juce::Image image (juce::Image::ARGB, a.w, a.h, true);
            juce::Image::BitmapData px (image, juce::Image::BitmapData::writeOnly);
            // the inks, from nothing to loud: one row of them for all pitches, or one for each sixth of an octave or so
            const int kinds = a.hues ? 64 : 1;
            std::vector<std::array<juce::PixelARGB, 256>> inks ((size_t) kinds);
            for (int n = 0; n < kinds; ++n)
            {
                auto mid = a.mid, loud = a.top;
                if (a.hues) std::tie (mid, loud) = strengths (a.high * std::pow (a.low / a.high, (n + 0.5) / kinds), a.floor);
                for (int i = 0; i < 256; ++i)
                {
                    const float k = (float) i / 255.0f;
                    const auto c = k < 0.6f ? a.floor.interpolatedWith (mid, k / 0.6f) : mid.interpolatedWith (loud, (k - 0.6f) / 0.4f);
                    inks[(size_t) n][(size_t) i] = c.withAlpha (1.0f).getPixelARGB();
                }
            }
            std::unique_ptr<spec::SharpFrame> sharp;
            std::vector<double> row;
            if (a.fine) { sharp = std::make_unique<spec::SharpFrame> (N); row.resize ((size_t) a.h); }
            const double rows = a.h / std::log2 (a.high / a.low), thick = juce::jmax (0.6, rows / 12.0 * 0.12);          // (an eighth of a semitone each way)
            juce::AudioBuffer<float> b (juce::jmax (1, (int) in->numChannels), N);
            for (int col = 0; col < a.w; ++col)
            {
                if ((col & 15) == 0 && stop && stop()) return {};
                const double t = a.t0 + (a.t1 - a.t0) * (col + 0.5) / a.w;
                const auto at = (juce::int64) std::llround (t * rate) - N / 2;
                b.clear();
                in->read (&b, 0, N, at, true, true);
                std::fill (power.begin(), power.end(), 0.0);
                std::fill (row.begin(), row.end(), 0.0);
                for (int c = 0; c < channels; ++c)
                {
                    if (b.getMagnitude (c, 0, N) <= 0.0f) continue;
                    sound = true;
                    const float* s = b.getReadPointer (c);
                    if (sharp != nullptr)
                    {
                        sharp->take (s);
                        for (int k = 1; k < bins; ++k)
                        {
                            const double p = sharp->power[(size_t) k], at = sharp->at[(size_t) k] * rate / N;
                            power[(size_t) k] = juce::jmax (power[(size_t) k], p);
                            if (p < 1.0e-10 * sum * sum || at <= a.low * 0.98 || at >= a.high * 1.02) continue;
                            const double y = std::log2 (a.high / at) * rows - 0.5;
                            for (int q = juce::jmax (0, (int) std::ceil (y - 2.0 * thick)); q <= juce::jmin (a.h - 1, (int) (y + 2.0 * thick)); ++q)
                                row[(size_t) q] = juce::jmax (row[(size_t) q], p * std::exp (-1.4 * (q - y) * (q - y) / (thick * thick)));
                        }
                        continue;
                    }
                    for (int i = 0; i < N; ++i) x[(size_t) i] = win[(size_t) i] * (double) s[i];
                    fft.forward (x.data(), spec.data());
                    for (int k = 0; k < bins; ++k) power[(size_t) k] = juce::jmax (power[(size_t) k], std::norm (spec[(size_t) k]));
                }
                for (int y = 0; y < a.h; ++y)
                {
                    const double hi = edge[(size_t) y], lo = edge[(size_t) y + 1];
                    double p = 0;
                    if (hi - lo < 1.0)
                    {
                        const double k = 0.5 * (hi + lo);
                        const int i = juce::jlimit (0, bins - 2, (int) k);
                        p = power[(size_t) i] + (k - i) * (power[(size_t) i + 1] - power[(size_t) i]);
                    }
                    else for (int i = juce::jmax (0, (int) lo); i <= juce::jmin (bins - 1, (int) hi); ++i) p = juce::jmax (p, power[(size_t) i]);
                    if (sharp != nullptr) p = juce::jmax (0.004 * p, row[(size_t) y]);                                           // (what lies around it stays to be seen, 24 dB under)
                    // a full-scale tone is 0 dB; a little more for the high end, where there is less to see
                    const double hz = 0.5 * (hi + lo) * rate / N, dB = 10.0 * std::log10 (4.0 * p / (sum * sum) + 1.0e-14) + 3.0 * juce::jlimit (0.0, 5.0, std::log2 (juce::jmax (1.0, hz / 1000.0)));
                    reinterpret_cast<juce::PixelARGB*> (px.getPixelPointer (col, y))->set (inks[(size_t) (y * kinds / a.h)][(size_t) juce::jlimit (0, 255, (int) ((dB + 110.0) * 255.0 / 95.0))]);
                }
            }
            came = sound ? Came::drawn : Came::silent;
            return image;
        }

    private:
        std::function<void()> ready;
        mutable std::mutex lock;
        std::condition_variable wake;
        std::thread thread;
        Ask wanted;
        Made made;
        bool todo = false, quit = false, again = false;
        std::atomic<int> serial { 0 };
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        void run()
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            for (;;)
            {
                Ask a; int mine;
                {
                    std::unique_lock<std::mutex> g (lock);
                    wake.wait (g, [this] { return todo || quit; });
                    if (quit) return;
                    a = wanted; todo = false; mine = serial.load();
                }
                // a coarse one first, at once, a finer one, then the whole
                for (int part : { 24, 6, 1 })
                {
                    auto q = a;
                    q.w = juce::jmax (1, a.w / part);
                    Came came = Came::nothingYet;
                    auto image = make (q, fm, [&] { return serial.load() != mine; }, came);
                    if (serial.load() != mine) break;
                    { const std::lock_guard<std::mutex> g (lock); if (serial.load() != mine) break; made = { a, image, came }; }
                    std::weak_ptr<bool> here (alive);
                    juce::MessageManager::callAsync ([this, here] { if (! here.expired() && ready) ready(); });
                    if (! image.isValid()) break;
                }
            }
        }
    };

    //==============================================================================
    class SpectralEditorPanel : public juce::Component, private juce::Timer
    {
    public:
        struct Hooks
        {
            std::function<te::Edit*()> edit;
            std::function<te::AudioClipBase*()> selectedClip;                // the audio clip selected in the arrangement
            std::function<spec::Keeper*()> keeper;
            std::function<double()> playhead;                                // in the session, in seconds
            std::function<void (double)> locate;
            std::function<juce::String (double)> timeText;
            std::function<bool()> inColours;                                 // as the window was left (with none: in colours)
            std::function<void (bool)> keepColours;
        };
        enum class Tool { box, stroke, span };

        explicit SpectralEditorPanel (Hooks h) : hooks (std::move (h)), picture ([this] { repaint (canvas()); })
        {
            setComponentID ("spectral.panel");
            for (auto* b : { &box, &stroke, &span })
            {
                addAndMakeVisible (b);
                b->setClickingTogglesState (true);
                b->setRadioGroupId (0x5e01);
            }
            box.setToggleState (true, juce::dontSendNotification);
            box.setTooltip ("Draw a box: a stretch of time and a range of pitch");
            stroke.setTooltip ("Paint over a sound: a squeak, a note, a line that moves. It takes the line of the tone under it, where one stands out (Cmd as you let go: as it was drawn)");
            addAndMakeVisible (known);
            known.setClickingTogglesState (true); known.setWantsKeyboardFocus (false);
            known.setComponentID ("spectral.notes");
            known.setTooltip ("The notes that were sung or played, over their sound. Double-click one: a region along it, with its harmonics");
            known.onClick = [this] { showNotes (known.getToggleState()); };
            span.setTooltip ("Drag over a stretch of time, every pitch of it");
            for (auto* b : { &heal, &off, &before }) { addAndMakeVisible (b); b->setClickingTogglesState (true); }
            heal.setTooltip ("What stands out in the region comes down to what is around it");
            off.setTooltip ("The region does nothing until it is switched on again");
            before.setTooltip ("Shows the recording as it was. What you hear does not change");
            addAndMakeVisible (tint);
            tint.setClickingTogglesState (true);
            tint.setToggleState (hooks.inColours == nullptr || hooks.inColours(), juce::dontSendNotification);
            tint.setTooltip ("Each region of pitch in the colour it has on the waveforms: blue for sub-bass, magenta, red, orange, yellow, green, cyan, white for air. Off: the scheme's own ink");
            tint.onClick = [this] { if (hooks.keepColours) hooks.keepColours (tint.getToggleState()); look(); repaint(); };
            addAndMakeVisible (remove);
            addAndMakeVisible (level);
            level.setSliderStyle (juce::Slider::LinearHorizontal);
            level.setTextBoxStyle (juce::Slider::TextBoxRight, false, 74, 22);
            level.setRange (-60.0, 24.0, 0.1);
            level.setSkewFactorFromMidPoint (-12.0);
            level.setDoubleClickReturnValue (true, -24.0);
            level.setValue (-24.0, juce::dontSendNotification);
            level.textFromValueFunction = [] (double v) { return v <= -59.95 ? juce::String ("silence") : (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; };
            level.valueFromTextFunction = [] (const juce::String& t) { return t.containsIgnoreCase ("sil") || t.containsIgnoreCase ("inf") ? -60.0 : t.getDoubleValue(); };
            level.updateText();
            for (auto* c : { &harmonics, &window }) addAndMakeVisible (c);
            for (int n : { 1, 2, 3, 4, 6, 8, 12, 16, 24 }) harmonics.addItem (n == 1 ? juce::String ("Itself only") : "With " + juce::String (n - 1) + (n == 2 ? " harmonic" : " harmonics"), n);
            harmonics.setSelectedId (1, juce::dontSendNotification);
            harmonics.setTooltip ("The same region again at two, three, four... times its pitch");
            window.addItem ("Sharp in time", 1); window.addItem ("Balanced", 2); window.addItem ("Sharp in pitch", 3);
            window.setSelectedId (2, juce::dontSendNotification);
            window.setTooltip ("How the spectrum is taken: shorter for clicks and attacks, longer for tones close together");

            level.onDragStart = [this] { begin ("Spectral Level"); dragging = true; };
            level.onDragEnd = [this] { dragging = false; };
            level.onValueChange = [this] { change ([this] (juce::ValueTree& t, juce::UndoManager* um) { t.removeProperty (spec::healProp, um); t.setProperty (spec::gainProp, gainNow(), um); }, "Spectral Level", ! dragging); };
            heal.onClick = [this] { change ([this] (juce::ValueTree& t, juce::UndoManager* um) { if (heal.getToggleState()) { t.setProperty (spec::healProp, true, um); } else { t.removeProperty (spec::healProp, um); t.setProperty (spec::gainProp, gainNow(), um); } }, "Heal"); show(); };
            off.onClick = [this] { change ([this] (juce::ValueTree& t, juce::UndoManager* um) { t.setProperty (spec::onProp, ! off.getToggleState(), um); }, "Spectral Region Off"); };
            harmonics.onChange = [this] { change ([this] (juce::ValueTree& t, juce::UndoManager* um) { t.setProperty (spec::harmonicsProp, harmonics.getSelectedId(), um); }, "Harmonics"); };
            window.onChange = [this] { if (auto* c = clip()) if (auto l = spec::listOf (*c); l.isValid()) { begin ("Spectral Window"); l.setProperty (spec::windowProp, window.getSelectedId() - 1, &c->edit.getUndoManager()); } look(); };
            before.onClick = [this] { look(); };
            remove.onClick = [this] { deleteChosen(); };
            setWantsKeyboardFocus (true);
            setSize (980, 560);
            startTimerHz (20);
            follow();
        }

        ~SpectralEditorPanel() override { stopLooking(); }

        /** The notes of the recording, over its sound. */
        void showNotes (bool on)
        {
            known.setToggleState (on, juce::dontSendNotification);
            if (! on) { stopLooking(); sung.clear(); over = -1; }
            sungIn = juce::File(); sungAs.clear();
            findNotes(); repaint();
        }
        struct Sung { std::vector<std::pair<double, double>> line; juce::String name; notes::Note note; };        // in the recording's time, in Hz
        const std::vector<Sung>& notesShown() const { return sung; }
        /** A region along a note as it was sung, with its harmonics. */
        void takeNote (int i)
        {
            auto* c = clip();
            if (c == nullptr || ! juce::isPositiveAndBelow (i, (int) sung.size())) return;
            auto r = spec::alongNote (sung[(size_t) i].line);
            r.gainDb = gainNow(); r.heal = heal.getToggleState();
            begin ("Note as a Spectral Region");
            choose (spec::add (*c, r, &c->edit.getUndoManager()));
            repaint();
        }
        /** The one just made elsewhere (the notes' editor), to go on with. */
        void chooseLast() { if (auto* c = clip()) if (auto l = spec::listOf (*c); l.getNumChildren() > 0) { choose (l.getChild (l.getNumChildren() - 1)); repaint(); } }

        // (for the robot)
        void setTool (Tool t) { (t == Tool::box ? box : t == Tool::stroke ? stroke : span).setToggleState (true, juce::sendNotification); }
        juce::Rectangle<int> canvas() const { return getLocalBounds().withTrimmedTop (toolbarHeight + rulerHeight).withTrimmedLeft (axisWidth).withTrimmedBottom (footHeight); }
        juce::Point<float> placeOf (double fileSeconds, double hz) const { return { xOf (fileSeconds), yOf (hz) }; }
        te::AudioClipBase* clip() const
        {
            auto* e = hooks.edit ? hooks.edit() : nullptr;
            return e != nullptr && shown.isValid() ? dynamic_cast<te::AudioClipBase*> (te::findClipForID (*e, shown)) : nullptr;
        }
        juce::ValueTree chosenRegion() const { return chosen; }
        juce::Slider& levelSlider() { return level; }
        juce::Button& healButton() { return heal; }
        juce::Button& colourButton() { return tint; }
        /** How much of the canvas is something other than its floor (0 to 1): whether there is a picture to see. */
        double drawnPart()
        {
            const auto shot = createComponentSnapshot (canvas(), false, 1.0f);
            const juce::Image::BitmapData px (shot, juce::Image::BitmapData::readOnly);
            int some = 0, all = 0;
            for (int y = 2; y < px.height - 2; y += 3)
                for (int x = 2; x < px.width - 2; x += 3) { ++all; some += std::abs (px.getPixelColour (x, y).getBrightness() - colours::lane.getBrightness()) > 0.05f; }
            return all > 0 ? (double) some / all : 0.0;
        }
        int asked() const { return picture.asked(); }
        /** The file whose sound is asked for. */
        juce::File fileShown() const { auto* c = clip(); return c != nullptr ? sound (*c) : juce::File(); }
        /** Why the canvas has no picture in it; empty when it has. A window with nothing in it, and no word why, looks broken. */
        juce::String said() const
        {
            auto* c = clip();
            if (c == nullptr) return {};
            const auto m = picture.got();
            const auto name = sound (*c).getFileName();
            switch (m.came)
            {
                case SpectralPicture::Came::drawn:      return {};
                case SpectralPicture::Came::silent:     return "This part of the recording is silent";
                case SpectralPicture::Came::missing:    return name + " is not where the session left it. Is its disk connected?";
                case SpectralPicture::Came::unreadable: return name + " could not be read";
                default:                                return "Drawing the sound...";
            }
        }
        /** The clip that was clicked, whichever others are selected with it; the selection leads again once it changes. */
        void showClip (te::AudioClipBase& c)
        {
            if (auto* sel = hooks.selectedClip ? hooks.selectedClip() : nullptr) lastSelected = sel->itemID;
            turnTo (c);
        }

        void resized() override
        {
            known.setBounds (juce::Rectangle<int> (0, toolbarHeight, axisWidth, rulerHeight).reduced (2, 1));
            auto r = getLocalBounds().removeFromTop (toolbarHeight).reduced (10, 7);
            for (auto* b : { &box, &stroke, &span }) { b->setBounds (r.removeFromLeft (58)); r.removeFromLeft (2); }
            r.removeFromLeft (12);
            level.setBounds (r.removeFromLeft (190)); r.removeFromLeft (6);
            heal.setBounds (r.removeFromLeft (52)); r.removeFromLeft (6);
            harmonics.setBounds (r.removeFromLeft (134)); r.removeFromLeft (6);
            off.setBounds (r.removeFromLeft (44)); r.removeFromLeft (4);
            remove.setBounds (r.removeFromLeft (62));
            before.setBounds (r.removeFromRight (70)); r.removeFromRight (6);
            tint.setBounds (r.removeFromRight (66)); r.removeFromRight (6);
            window.setBounds (r.removeFromRight (118));
            look();
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (colours::panel);
            const auto c = canvas();
            g.setColour (colours::lane);
            g.fillRect (c);
            auto* cl = clip();
            const auto why = cl == nullptr ? juce::String ("Select an audio clip in the arrangement") : spec::whyNot (*cl);
            if (cl != nullptr)
            {
                juce::Graphics::ScopedSaveState s (g);
                g.reduceClipRegion (c);
                if (const auto m = picture.got(); m.image.isValid() && m.ask.file == (before.getToggleState() ? spec::originalOf (*cl) : m.ask.file))
                {
                    // where that view lies in this one: while a new one is made, the old one moves with the hand
                    const auto x0 = xOf (m.ask.t0), x1 = xOf (m.ask.t1), y0 = yOf (m.ask.high), y1 = yOf (m.ask.low);
                    g.setImageResamplingQuality (juce::Graphics::mediumResamplingQuality);
                    // (of a reversed clip x1 is on the left: the picture is turned round with it)
                    g.drawImageTransformed (m.image, juce::AffineTransform::scale ((x1 - x0) / (float) m.image.getWidth(), (y1 - y0) / (float) m.image.getHeight()).translated (x0, y0));
                }
                paintNotes (g);
                paintRegions (g, *cl);
                if (hooks.playhead)
                {
                    const float x = xOf (fileTime (*cl, hooks.playhead()));
                    if (x >= (float) c.getX() && x <= (float) c.getRight()) { g.setColour (colours::playhead); g.fillRect (x - 0.5f, (float) c.getY(), 1.0f, (float) c.getHeight()); }
                }
            }
            paintAxes (g, cl);
            if (const auto words = why.isNotEmpty() ? why : said(); words.isNotEmpty())
            {
                g.setColour (cl == nullptr || why.isEmpty() ? colours::textDim : colours::warn);
                g.setFont (font (14.0f));
                g.drawFittedText (words, c.reduced (24, 0), juce::Justification::centred, 3);
            }
            // the foot: what is under the mouse, and what is being made
            auto f = getLocalBounds().removeFromBottom (footHeight).reduced (10, 0);
            g.setFont (mono (11.5f));
            g.setColour (colours::textDim);
            if (cl != nullptr && pointer) g.drawText (hertz (hzAt (pointer->y)) + "   " + noteName (hzAt (pointer->y)) + "   " + timeAt (*cl, pointer->x), f, juce::Justification::centredLeft);
            if (auto* k = hooks.keeper ? hooks.keeper() : nullptr; k != nullptr && k->isWorking())
                g.drawText ("Making it  " + juce::String (juce::roundToInt (k->progress() * 100)) + " %", f, juce::Justification::centredRight);
        }

        //==============================================================================
        void mouseMove (const juce::MouseEvent& m) override
        {
            pointer = canvas().contains (m.getPosition()) ? std::optional<juce::Point<float>> (m.position) : std::nullopt;
            auto* c = clip();
            const auto h = c != nullptr && pointer ? hit (*c, m.position) : Hit();
            setMouseCursor (! pointer ? juce::MouseCursor::NormalCursor : h.edge == Edge::left || h.edge == Edge::right ? juce::MouseCursor::LeftRightResizeCursor
                            : h.edge == Edge::top || h.edge == Edge::bottom ? juce::MouseCursor::UpDownResizeCursor : h.edge == Edge::inside && h.region == chosen ? juce::MouseCursor::DraggingHandCursor
                            : juce::MouseCursor::CrosshairCursor);
            if (const int now = pointer ? noteAt (m.position) : -1; now != over) { over = now; repaint (canvas()); }
            repaint (getLocalBounds().removeFromBottom (footHeight));
        }
        void mouseExit (const juce::MouseEvent&) override { pointer.reset(); if (over >= 0) { over = -1; repaint (canvas()); } repaint (getLocalBounds().removeFromBottom (footHeight)); }

        void mouseDown (const juce::MouseEvent& m) override
        {
            grabKeyboardFocus();
            auto* c = clip();
            if (c == nullptr) return;
            if (rulerArea().contains (m.getPosition())) { if (hooks.locate) hooks.locate (sessionTime (*c, secondsAt (m.position.x))); return; }
            if (! canvas().contains (m.getPosition()) || spec::whyNot (*c).isNotEmpty()) return;
            const auto h = m.mods.isAltDown() ? Hit() : hit (*c, m.position);              // (Option: draw here all the same)
            if (h.region.isValid() && (h.region == chosen || ! m.mods.isPopupMenu()))
            {
                choose (h.region);
                if (h.region.isValid()) { held = h; heldRegion = spec::fromState (h.region); heldAt = m.position; }
                if (m.mods.isPopupMenu()) { held = {}; menu(); }
                return;
            }
            if (m.mods.isPopupMenu()) return;
            choose ({});
            spec::Region r;
            r.gainDb = gainNow(); r.heal = heal.getToggleState(); r.harmonics = juce::jmax (1, harmonics.getSelectedId());
            const double t = secondsAt (m.position.x), f = hzAt (m.position.y);
            if (tool() == Tool::stroke)
            {
                r.stroke = { { t, f } };
                r.width = strokeSeconds(); r.octaves = strokeOctaves();
                r.measure();
            }
            else { r.t0 = r.t1 = t; r.f0 = tool() == Tool::span ? 0.0 : f; r.f1 = tool() == Tool::span ? 1.0e6 : f; }
            drawing = r; heldAt = m.position;
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& m) override
        {
            pointer = m.position;
            auto* c = clip();
            if (c == nullptr) return;
            const auto p = m.position.withX (juce::jlimit ((float) canvas().getX(), (float) canvas().getRight(), m.position.x)).withY (juce::jlimit ((float) canvas().getY(), (float) canvas().getBottom(), m.position.y));
            if (drawing)
            {
                if (drawing->isStroke())
                {
                    const auto [lt, lf] = drawing->stroke.back();
                    if (placeOf (lt, lf).getDistanceFrom (p) >= 3.0f && drawing->stroke.size() < 2000) { drawing->stroke.push_back ({ secondsAt (p.x), hzAt (p.y) }); drawing->measure(); }
                }
                else
                {
                    const double a = secondsAt (heldAt.x), b = secondsAt (p.x);
                    drawing->t0 = juce::jmin (a, b); drawing->t1 = juce::jmax (a, b);
                    if (tool() == Tool::box) { const double u = hzAt (heldAt.y), v = hzAt (p.y); drawing->f0 = juce::jmin (u, v); drawing->f1 = juce::jmax (u, v); }
                }
                repaint();
                return;
            }
            if (held.region.isValid() && (moved || heldAt.getDistanceFrom (p) > 3.0f))
            {
                moved = true;
                auto r = heldRegion;
                const double dt = secondsAt (p.x) - secondsAt (heldAt.x), k = hzAt (p.y) / hzAt (heldAt.y);
                const bool spanned = r.f0 <= 0.5;
                if (held.edge == Edge::inside)
                {
                    const double by = juce::jmax (-r.t0, dt);
                    r.t0 += by; r.t1 += by;
                    if (! spanned) { r.f0 *= k; r.f1 *= k; }
                    for (auto& [t, f] : r.stroke) { t += by; f *= k; }
                }
                else if (held.edge == Edge::left)   r.t0 = juce::jlimit (0.0, r.t1 - 0.001, r.t0 + dt);
                else if (held.edge == Edge::right)  r.t1 = juce::jmax (r.t0 + 0.001, r.t1 + dt);
                else if (held.edge == Edge::top)    r.f1 = juce::jmax (r.f0 * 1.01, r.f1 * k);
                else if (held.edge == Edge::bottom) r.f0 = juce::jmin (r.f1 / 1.01, r.f0 * k);
                moving = r;
                repaint();
            }
        }

        void mouseUp (const juce::MouseEvent& m) override
        {
            auto* c = clip();
            if (c != nullptr && drawing)
            {
                auto r = *drawing;
                if (r.stroke.size() > 1 && ! m.mods.isCommandDown())
                    if (const std::unique_ptr<juce::AudioFormatReader> in { c->edit.engine.getAudioFileFormatManager().readFormatManager.createReaderFor (sound (*c)) })
                    { r.stroke = spec::attract (r.stroke, juce::jlimit (1.0 / 12.0, 0.5, 1.5 * r.octaves), *in, window.getSelectedId() - 1); r.measure(); }
                const bool enough = r.isStroke() ? true : tool() == Tool::span ? heldAt.getDistanceFrom (m.position) > 3.0f : std::abs (m.position.x - heldAt.x) > 3.0f && std::abs (m.position.y - heldAt.y) > 3.0f;
                if (enough)
                {
                    begin (r.heal ? "Heal" : "Spectral Region");
                    choose (spec::add (*c, r, &c->edit.getUndoManager()));
                    if (window.getSelectedId() != 2) spec::listOf (*c).setProperty (spec::windowProp, window.getSelectedId() - 1, &c->edit.getUndoManager());
                }
            }
            if (c != nullptr && moved && moving && held.region.isValid())
            {
                begin ("Move Spectral Region");
                const auto s = spec::toState (*moving);
                for (auto& p : { spec::boxProp, spec::strokeProp }) if (s.hasProperty (p)) held.region.setProperty (p, s[p], &c->edit.getUndoManager());
            }
            drawing.reset(); moving.reset(); moved = false; held = {};
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& m) override
        {
            auto* c = clip();
            if (c == nullptr || ! canvas().contains (m.getPosition())) return;
            // (over a note its line is what is meant, also when the first click of the two left a dot there)
            if (const int i = noteAt (m.position); i >= 0) { drawing.reset(); takeNote (i); return; }
            if (! hit (*c, m.position).region.isValid()) whole();
        }

        void mouseWheelMove (const juce::MouseEvent& m, const juce::MouseWheelDetails& w) override
        {
            if (clip() == nullptr) return;
            if (m.mods.isCommandDown() || m.mods.isCtrlDown())
            {
                const double k = std::exp2 (-w.deltaY * 2.0);
                if (m.position.x < (float) canvas().getX() || m.mods.isAltDown())
                {
                    // over the axis, or with Option: the pitch
                    const double at = std::log2 (hzAt (m.position.y));
                    low = juce::jlimit (15.0, 5000.0, std::exp2 (at + (std::log2 (low) - at) * k)); high = juce::jlimit (low * 2.0, top(), std::exp2 (at + (std::log2 (high) - at) * k));
                }
                else
                {
                    const double at = secondsAt (m.position.x), span2 = juce::jlimit (0.02, juce::jmax (0.02, to - from), (v1 - v0) * k), part = (at - v0) / juce::jmax (1.0e-9, v1 - v0);
                    v0 = juce::jlimit (from, juce::jmax (from, to - span2), at - part * span2); v1 = v0 + span2;
                }
            }
            else
            {
                const double by = -(std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY) * (v1 - v0) * (flipped ? -0.6 : 0.6), span2 = v1 - v0;
                v0 = juce::jlimit (from, juce::jmax (from, to - span2), v0 + by); v1 = v0 + span2;
            }
            look(); repaint();
        }

        bool keyPressed (const juce::KeyPress& k) override
        {
            if ((k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey) && chosen.isValid()) { deleteChosen(); return true; }
            if (k == juce::KeyPress::escapeKey && (chosen.isValid() || drawing)) { drawing.reset(); choose ({}); return true; }
            return false;
        }

    private:
        static constexpr int toolbarHeight = 40, rulerHeight = 20, axisWidth = 46, footHeight = 22;
        enum class Edge { none, inside, left, right, top, bottom };
        struct Hit { juce::ValueTree region; Edge edge = Edge::none; };

        Hooks hooks;
        SpectralPicture picture;
        te::EditItemID shown, lastSelected;
        int since = 0;                                              // ticks since a file that is away was looked for
        juce::File showing;
        // The picture lies in the recording's time (before the clip's warp), from left to right as it is heard: a reversed clip's runs backwards
        double from = 0, to = 1;                                     // the clip's part of its recording, in seconds of it
        bool flipped = false;
        juce::String warp;
        double v0 = 0, v1 = 1, low = 40, high = 20000;               // what is in view
        juce::ValueTree chosen;
        std::optional<spec::Region> drawing, moving;
        spec::Region heldRegion;
        Hit held;
        juce::Point<float> heldAt;
        std::optional<juce::Point<float>> pointer;
        bool moved = false, dragging = false, wasWorking = false;
        float lastHead = -1.0f;
        juce::String scheme;
        juce::TextButton box { "Box" }, stroke { "Stroke" }, span { "Time" }, heal { "Heal" }, off { "Off" }, before { "Before" }, remove { "Delete" }, tint { "Colours" }, known { "Notes" };
        std::vector<Sung> sung;
        juce::File sungIn;                                           // the notes shown are this file's,
        juce::String sungAs;                                         // corrected as the clip's list has them
        int over = -1;
        std::thread looker;
        std::atomic<bool> stopIt { false };
        bool looking = false;
        int lookedFor = 0;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        /** The sound the regions are drawn on. (What notes that are edited make of it comes after them: drawn on that, a region would catch the
            place a note was moved to, where it is not yet.) */
        juce::File sound (te::AudioClipBase& c) const
        {
            if (before.getToggleState()) return spec::originalOf (c);
            return notes::anyEdited (notes::listOf (c)) ? spec::underNotes (c) : spec::beforeWarp (c);
        }

        void stopLooking() { stopIt = true; if (looker.joinable()) looker.join(); looking = false; }

        void findNotes()
        {
            auto* c = clip();
            auto* k = hooks.keeper ? hooks.keeper() : nullptr;
            if (c == nullptr || k == nullptr || ! known.getToggleState()) return;
            const auto f = spec::underNotes (*c);
            const auto l = notes::listOf (*c);
            const bool has = l.isValid() && spec::isCurrent (*c);
            const auto as = has ? notes::markOf (l) : juce::String ("found");
            if (f == sungIn && as == sungAs) return;
            const auto kind = has ? notes::kindIn (l) : k->finder().get (f, notes::Kind::one) == nullptr && k->finder().get (f, notes::Kind::every) != nullptr ? notes::Kind::every : notes::Kind::one;
            if (const auto found = k->finder().get (f, kind))
            {
                sungIn = f; sungAs = as; sung.clear(); over = -1;
                const auto list = has ? notes::notesFor (l, found.get()) : found->notes;
                for (auto n : list)
                {
                    if (n.copy) continue;
                    n.resetEdits();
                    Sung s { {}, juce::MidiMessage::getMidiNoteName ((int) std::lround (n.centre), true, true, 4), n };
                    for (auto& [t, p] : notes::simplified (notes::lineOf (found->all.analysis, n, { n.start, n.end }), 0.03)) s.line.push_back ({ t, notes::midiToHz (p) });
                    if (s.line.size() > 1) sung.push_back (std::move (s));
                }
                repaint();
                return;
            }
            if (looking) return;
            stopLooking();
            looking = true; stopIt = false;
            auto* finder = &k->finder();
            std::weak_ptr<bool> here (alive);
            const int mine = ++lookedFor;
            looker = std::thread ([this, here, finder, f, kind, mine]
            {
                const auto what = finder->find (f, [this] { return ! stopIt.load(); }, {}, kind);
                juce::MessageManager::callAsync ([this, here, what, mine, f] { if (here.expired() || mine != lookedFor) return; looking = false; if (what == nullptr) { sungIn = f; sungAs = "found"; } else findNotes(); });
            });
        }

        int noteAt (juce::Point<float> p) const
        {
            for (size_t i = 0; i < sung.size(); ++i)
            {
                const auto& l = sung[i].line;
                const double t = secondsAt (p.x);
                if (t < l.front().first || t > l.back().first) continue;
                for (size_t k = 0; k + 1 < l.size(); ++k)
                    if (t <= l[k + 1].first)
                    {
                        const double w = (t - l[k].first) / juce::jmax (1.0e-9, l[k + 1].first - l[k].first);
                        if (std::abs (yOf (l[k].second + w * (l[k + 1].second - l[k].second)) - p.y) <= 5.0f) return (int) i;
                        break;
                    }
            }
            return -1;
        }

        void paintNotes (juce::Graphics& g)
        {
            const auto c = canvas().toFloat();
            const auto ink = colours::inkOn (colours::text, colours::lane, 9.0f);
            for (size_t i = 0; i < sung.size(); ++i)
            {
                const auto& l = sung[i].line;
                if (l.back().first < v0 || l.front().first > v1) continue;
                const int most = (int) i == over ? 24 : 1;
                for (int h = 1; h <= most; ++h)
                {
                    juce::Path p;
                    bool any = false, first = true;
                    for (auto& [t, f] : l) { const auto q = placeOf (t, f * h); any = any || q.y >= c.getY(); if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
                    if (! any) break;
                    if (h == 1) { g.setColour (colours::lane.withAlpha (0.6f)); g.strokePath (p, juce::PathStrokeType (3.0f)); }
                    g.setColour (ink.withAlpha (h == 1 ? 0.95f : 0.4f));
                    g.strokePath (p, juce::PathStrokeType (h == 1 && (int) i == over ? 1.6f : 1.0f));
                }
                const auto a = placeOf (l.front().first, l.front().second), b = placeOf (l.back().first, l.back().second);
                if (std::abs (b.x - a.x) < 24.0f) continue;
                g.setFont (mono (10.5f));
                const juce::Rectangle<float> place (juce::jmax (c.getX(), juce::jmin (a.x, b.x)) + 1.0f, (flipped ? b.y : a.y) + 4.0f, juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), sung[i].name) + 5.0f, 12.0f);
                g.setColour (colours::lane.withAlpha (0.7f)); g.fillRoundedRectangle (place, 2.0f);
                g.setColour (ink); g.drawText (sung[i].name, place, juce::Justification::centred, false);
            }
        }
        juce::Slider level;
        juce::ComboBox harmonics, window;

        Tool tool() const { return stroke.getToggleState() ? Tool::stroke : span.getToggleState() ? Tool::span : Tool::box; }
        double gainNow() const { return level.getValue() <= -59.95 ? -200.0 : level.getValue(); }
        juce::Rectangle<int> rulerArea() const { return getLocalBounds().withTrimmedTop (toolbarHeight).removeFromTop (rulerHeight).withTrimmedLeft (axisWidth); }
        double top() const { auto* c = clip(); const auto r = c != nullptr ? c->getWaveInfo().sampleRate : 0.0; return r > 0 ? r * 0.5 : 24000.0; }

        float xOf (double t) const      { const auto c = canvas().toFloat(); const auto k = (float) ((t - v0) / juce::jmax (1.0e-9, v1 - v0)); return c.getX() + (flipped ? 1.0f - k : k) * c.getWidth(); }
        double secondsAt (float x) const { const auto c = canvas().toFloat(); const double k = (double) ((x - c.getX()) / juce::jmax (1.0f, c.getWidth())); return v0 + (flipped ? 1.0 - k : k) * (v1 - v0); }
        float yOf (double hz) const     { const auto c = canvas().toFloat(); return c.getBottom() - (float) (std::log2 (juce::jlimit (1.0, 1.0e6, hz) / low) / std::log2 (high / low)) * c.getHeight(); }
        double hzAt (float y) const     { const auto c = canvas().toFloat(); return low * std::pow (high / low, (double) ((c.getBottom() - y) / juce::jmax (1.0f, c.getHeight()))); }
        /** A stroke is as thick as it looks: 9 points each way. */
        double strokeSeconds() const    { return 9.0 * (v1 - v0) / juce::jmax (1, canvas().getWidth()); }
        double strokeOctaves() const    { return 9.0 * std::log2 (high / low) / juce::jmax (1, canvas().getHeight()); }

        static double speedOf (const te::AudioClipBase& c) { return juce::jmax (1.0e-6, c.getSpeedRatio()); }
        static double fileTime (te::AudioClipBase& c, double session)  { return spec::TimeMap (c).toRecording (session); }
        static double sessionTime (te::AudioClipBase& c, double file)  { return spec::TimeMap (c).toSession (file); }
        juce::String timeAt (te::AudioClipBase& c, float x) const { const double t = sessionTime (c, secondsAt (x)); return hooks.timeText ? hooks.timeText (t) : juce::String (t, 3) + " s"; }

        static juce::String hertz (double f) { return f >= 1000.0 ? juce::String (f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
        static juce::String noteName (double f)
        {
            const double n = 69.0 + 12.0 * std::log2 (f / 440.0);
            const int k = juce::roundToInt (n), cents = juce::roundToInt ((n - k) * 100.0);
            return juce::MidiMessage::getMidiNoteName (k, true, true, 4) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents));
        }

        void begin (const juce::String& name) { if (auto* e = hooks.edit ? hooks.edit() : nullptr) e->getUndoManager().beginNewTransaction (name); }

        void change (std::function<void (juce::ValueTree&, juce::UndoManager*)> what, const juce::String& name, bool own = true)
        {
            auto* c = clip();
            if (c == nullptr || ! chosen.isValid() || ! chosen.getParent().isValid()) return;
            if (own) begin (name);
            what (chosen, &c->edit.getUndoManager());
            repaint();
        }

        void deleteChosen()
        {
            auto* c = clip();
            if (c == nullptr || ! chosen.getParent().isValid()) return;
            begin ("Delete Spectral Region");
            auto list = chosen.getParent();
            list.removeChild (chosen, &c->edit.getUndoManager());
            choose ({});
        }

        void choose (juce::ValueTree t) { chosen = t; show(); repaint(); }

        /** The tools say what the chosen region is (and with none, what the next one will be). */
        void show()
        {
            if (chosen.isValid())
            {
                const auto r = spec::fromState (chosen);
                heal.setToggleState (r.heal, juce::dontSendNotification);
                if (! r.heal) level.setValue (juce::jmax (-60.0, r.gainDb), juce::dontSendNotification);
                harmonics.setSelectedId (r.harmonics, juce::dontSendNotification);
                off.setToggleState (! r.on, juce::dontSendNotification);
            }
            else off.setToggleState (false, juce::dontSendNotification);
            off.setEnabled (chosen.isValid()); remove.setEnabled (chosen.isValid());
            level.setEnabled (! heal.getToggleState());
        }

        void menu()
        {
            juce::PopupMenu m;
            const auto r = spec::fromState (chosen);
            m.addItem ("Heal", true, r.heal, [this] { heal.setToggleState (! heal.getToggleState(), juce::sendNotification); });
            m.addItem ("Silence", true, ! r.heal && r.gainDb <= -120, [this] { heal.setToggleState (false, juce::dontSendNotification); level.setEnabled (true); level.setValue (-60.0, juce::sendNotificationSync); });
            m.addItem (r.on ? "Switch Off" : "Switch On", [this] { off.setToggleState (! off.getToggleState(), juce::sendNotification); });
            m.addSeparator();
            m.addItem ("Delete", [this] { deleteChosen(); });
            m.showMenuAsync (juce::PopupMenu::Options());
        }

        Hit hit (te::AudioClipBase& c, juce::Point<float> p) const
        {
            auto list = spec::listOf (c);
            // the chosen one first, then from the newest to the oldest
            for (int pass = 0; pass < 2; ++pass)
                for (int i = list.getNumChildren(); --i >= 0;)
                {
                    auto t = list.getChild (i);
                    if ((pass == 0) != (t == chosen)) continue;
                    const auto r = spec::fromState (t);
                    if (r.isStroke())
                    {
                        if (r.at (secondsAt (p.x), hzAt (p.y)) > 0.0) return { t, Edge::inside };
                        continue;
                    }
                    const auto b = boxOf (r);
                    if (! b.expanded (4.0f).contains (p)) continue;
                    if (t == chosen)
                    {
                        if (std::abs (p.x - b.getX()) <= 4.0f) return { t, Edge::left };
                        if (std::abs (p.x - b.getRight()) <= 4.0f) return { t, Edge::right };
                        if (r.f0 > 0.5 && std::abs (p.y - b.getY()) <= 4.0f) return { t, Edge::top };
                        if (r.f0 > 0.5 && std::abs (p.y - b.getBottom()) <= 4.0f) return { t, Edge::bottom };
                    }
                    if (b.contains (p)) return { t, Edge::inside };
                }
            return {};
        }

        juce::Rectangle<float> boxOf (const spec::Region& r, int harmonic = 1) const
        {
            const auto c = canvas().toFloat();
            const float x0 = xOf (r.t0), x1 = xOf (r.t1), y0 = r.f1 >= 1.0e5 ? c.getY() : yOf (r.f1 * harmonic), y1 = r.f0 <= 0.5 ? c.getBottom() : yOf (r.f0 * harmonic);
            return { juce::jmin (x0, x1), y0, std::abs (x1 - x0), y1 - y0 };
        }

        void paintRegions (juce::Graphics& g, te::AudioClipBase& c)
        {
            auto draw = [&] (const spec::Region& r, bool isChosen)
            {
                const auto line = ! r.on ? colours::textFaint : colours::inkOn (r.heal ? colours::play : r.gainDb > 0 ? colours::warn : colours::text, colours::lane, 8.0f);      // (as strong as each other: a green box on a green sound was lost)
                const int most = juce::jmax (1, r.harmonics);
                for (int h = 1; h <= most; ++h)
                {
                    const float strength = h == 1 ? 1.0f : 0.45f;
                    if (r.isStroke())
                    {
                        juce::Path p;
                        bool first = true;
                        for (auto& [t, f] : r.stroke) { const auto q = placeOf (t, f * h); if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
                        if (r.stroke.size() == 1) p.lineTo (placeOf (r.stroke[0].first, r.stroke[0].second * h).translated (0.5f, 0.0f));
                        const float thick = juce::jmax (2.0f, 2.0f * (float) (r.width / juce::jmax (1.0e-9, v1 - v0)) * (float) canvas().getWidth());
                        g.setColour (line.withAlpha ((isChosen ? 0.34f : 0.2f) * strength));
                        g.strokePath (p, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                        g.setColour (line.withAlpha (strength)); g.strokePath (p, juce::PathStrokeType (isChosen ? 1.5f : 1.0f));
                    }
                    else
                    {
                        const auto b = boxOf (r, h);
                        if (b.getBottom() < (float) canvas().getY()) break;
                        g.setColour (line.withAlpha ((isChosen ? 0.16f : 0.08f) * strength)); g.fillRect (b);
                        if (h == 1) { g.setColour (colours::lane.withAlpha (0.55f)); g.drawRect (b.expanded (1.0f), 1.0f); }         // (an edge of the ground: a line reads over any colour)
                        g.setColour (line.withAlpha ((isChosen ? 1.0f : 0.8f) * strength)); g.drawRect (b, isChosen ? 1.5f : 1.0f);
                    }
                }
                // what it does, by its corner
                const auto at = r.isStroke() ? placeOf (r.stroke[0].first, r.stroke[0].second).translated (6.0f, -18.0f) : boxOf (r).getTopLeft().translated (4.0f, 2.0f);
                g.setFont (mono (11.0f));
                const auto text = ! r.on ? juce::String ("off") : r.heal ? juce::String ("heal") : r.gainDb <= -120 ? juce::String ("silence") : (r.gainDb > 0 ? "+" : "") + juce::String (r.gainDb, 1);
                if (isChosen || r.isStroke() || boxOf (r).getWidth() > 34.0f) {
                    const auto place = juce::Rectangle<float> (at.x, juce::jmax ((float) canvas().getY() + 1.0f, at.y), juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 8.0f, 14.0f);
                    g.setColour (colours::lane.withAlpha (0.86f)); g.fillRoundedRectangle (place, 2.0f);
                    g.setColour (colours::inkOn (line, colours::lane, 4.5f)); g.drawText (text, place, juce::Justification::centred, false);
                }
            };
            for (auto t : spec::listOf (c))
                if (! (moving && t == held.region)) draw (spec::fromState (t), t == chosen);
            if (moving) draw (*moving, true);
            if (drawing) draw (*drawing, true);
        }

        void paintAxes (juce::Graphics& g, te::AudioClipBase* c)
        {
            const auto area = canvas().toFloat();
            g.setFont (mono (10.5f));
            for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0, 40000.0 })
            {
                const float y = yOf (f);
                if (y < area.getY() + 6 || y > area.getBottom() - 4) continue;
                g.setColour (colours::textFaint);
                g.drawText (f >= 1000 ? juce::String (juce::roundToInt (f / 1000)) + "k" : juce::String (juce::roundToInt (f)), juce::Rectangle<float> (0, y - 7, (float) axisWidth - 8, 14), juce::Justification::centredRight);
                g.setColour (colours::lineStrong); g.fillRect (area.getX() - 5, y - 0.5f, 5.0f, 1.0f);
            }
            // the key to the colours: each pitch's own, down the scale, as strong as a loud sound has it
            if (tint.getToggleState())
                for (float y = area.getY(); y < area.getBottom(); y += 1.0f) { g.setColour (SpectralPicture::strengths (hzAt (y + 0.5f), colours::lane).second); g.fillRect (area.getX() - 4.0f, y, 3.0f, 1.0f); }
            if (c == nullptr) return;
            // the ruler: seconds of the session, at a step that leaves room for its numbers
            const double perPixel = (v1 - v0) / juce::jmax (1.0f, area.getWidth()) / speedOf (*c);
            double step = 0.01;
            for (double s : { 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 30.0, 60.0, 300.0, 600.0 }) { step = s; if (s / perPixel >= 76.0) break; }
            const spec::TimeMap map (*c);
            const double e0 = map.toSession (v0), e1 = map.toSession (v1), a = juce::jmin (e0, e1), b = juce::jmax (e0, e1);
            for (double t = std::ceil (a / step) * step; t < b; t += step)
            {
                const float x = xOf (map.toRecording (t));
                g.setColour (colours::lineStrong); g.fillRect (x - 0.5f, area.getY() - 5, 1.0f, 5.0f);
                g.setColour (colours::textFaint);
                const int m = (int) ((t + 1.0e-6) / 60.0);
                g.drawText (juce::String (m) + ":" + (step < 1.0 ? juce::String (t - m * 60, step < 0.1 ? 2 : 1) : juce::String (juce::roundToInt (t - m * 60))).paddedLeft ('0', step < 0.1 ? 5 : step < 1.0 ? 4 : 2), juce::Rectangle<float> (x + 3, area.getY() - (float) rulerHeight, 70, (float) rulerHeight - 4), juce::Justification::centredLeft);
            }
        }

        void whole() { v0 = from; v1 = juce::jmax (from + 0.02, to); look(); repaint(); }

        /** Asks for the picture of what is in view. */
        void look()
        {
            auto* c = clip();
            const auto a = canvas();
            if (c == nullptr || a.isEmpty()) return;
            const float scale = juce::jlimit (1.0f, 2.0f, (float) juce::Component::getApproximateScaleFactorForComponent (this) * (float) (getPeer() != nullptr ? getPeer()->getPlatformScaleFactor() : 1.0));
            picture.want ({ sound (*c), v0, v1, low, high, (int) (a.getWidth() * scale), (int) (a.getHeight() * scale), window.getSelectedId() - 1,
                            colours::lane, colours::textFaint.interpolatedWith (colours::lane, 0.15f), colours::text, false, tint.getToggleState() });
        }

        /** The clip selected in the arrangement is the one shown. */
        void follow()
        {
            auto* sel = hooks.selectedClip ? hooks.selectedClip() : nullptr;
            if (sel != nullptr && (sel->itemID != lastSelected || clip() == nullptr)) { lastSelected = sel->itemID; turnTo (*sel); }
        }
        void turnTo (te::AudioClipBase& c)
        {
            if (c.itemID == shown) return;
            shown = c.itemID; choose ({}); drawing.reset(); held = {};
            picture.forget();
            stopLooking(); sung.clear(); over = -1; sungIn = juce::File(); sungAs.clear();
            extent (c);
            high = juce::jmin (20000.0, top()); low = 40;
            if (const auto l = spec::listOf (c); l.isValid()) window.setSelectedId (juce::jlimit (0, 2, (int) l.getProperty (spec::windowProp, 1)) + 1, juce::dontSendNotification);
            whole();
        }
        void extent (te::AudioClipBase& c)
        {
            const auto p = c.getPosition();
            const spec::TimeMap map (c);
            const double k = map.speed;
            double a, b;
            if (c.isLooping()) { const auto l = c.getLoopRange(); a = map.fromPlayed (l.getStart().inSeconds() * k); b = map.fromPlayed (l.getEnd().inSeconds() * k); }
            else { a = map.toRecording (p.getStart().inSeconds()); b = map.toRecording (p.getEnd().inSeconds()); }
            from = juce::jmax (0.0, juce::jmin (a, b)); to = juce::jmax (a, b);
            flipped = map.reversed;
            const double all = te::AudioFile (c.edit.engine, spec::beforeWarp (c)).getLength();
            if (all > 0) to = juce::jmin (to, all);
            if (to <= from) to = from + 0.02;
        }

        void timerCallback() override
        {
            if (! isShowing()) return;
            follow();
            auto* c = clip();
            if (c == nullptr) { if (shown.isValid()) { shown = {}; choose ({}); } return; }
            if (chosen.isValid() && ! chosen.getParent().isValid()) choose ({});             // (undone)
            // trimmed since, or playing another file now, or the scheme changed: look again
            const double wasFrom = from, wasTo = to;
            const bool wasFlipped = flipped;
            extent (*c);
            if (from != wasFrom || to != wasTo || flipped != wasFlipped) whole();
            if (const auto w = c->state.getProperty (tempo::warpProp).toString(); w != warp) { warp = w; repaint(); }     // (its times are others now)
            findNotes();
            const auto f = spec::beforeWarp (*c);
            if (f != showing || scheme != colours::schemeName) { showing = f; scheme = colours::schemeName; look(); repaint(); }
            // a recording that was away, or not written yet, is looked for again once a second
            if (const auto came = picture.got().came; (came == SpectralPicture::Came::missing || came == SpectralPicture::Came::unreadable) && ++since >= 20) { since = 0; picture.lookAgain(); look(); }
            const float x = hooks.playhead ? xOf (fileTime (*c, hooks.playhead())) : -1.0f;
            if (std::abs (x - lastHead) > 0.25f)
            {
                for (float p : { lastHead, x }) repaint (juce::Rectangle<float> (p - 2.0f, (float) canvas().getY(), 4.0f, (float) canvas().getHeight()).toNearestInt());
                lastHead = x;
            }
            if (auto* k = hooks.keeper ? hooks.keeper() : nullptr; k != nullptr && (k->isWorking() || wasWorking)) { wasWorking = k->isWorking(); repaint (getLocalBounds().removeFromBottom (footHeight)); }
        }
    };
}
